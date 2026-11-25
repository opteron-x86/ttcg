#include "App.h"
#include "CardName.h"
#include "Surface.h"
#include <chrono>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <numbers>
#include <imgui_internal.h>
#ifdef _WIN32
#include <windows.h>
#endif

namespace preview {
namespace {
// A theme's colours before its skin.json is read, and all it has when that file is missing.
struct ThemePalette {
    std::string_view id;
    Palette palette;
};
constexpr ThemePalette themes[]{
    {"tessera", {rgb(0x131e19), rgb(0xe7dec6), rgb(0xafa991), rgb(0xd0b474), rgb(0x586044, 130), rgb(0x4c5237), true}},
    {"oathvein", {rgb(0x161616), rgb(0xe9e6dd), rgb(0xa3a19c), rgb(0xe9e6dd), rgb(0xe9e6dd, 46), rgb(0x8f3229), true}},
    {"veldun", {rgb(0x151612), rgb(0xece8d9), rgb(0xb4b3a5), rgb(0xbeb18a), rgb(0x938d77, 165), rgb(0x625b43), true}},
    {"norden", {rgb(0x101315), rgb(0xe9e6dd), rgb(0xb4b8bb), rgb(0xd2d5d4), rgb(0xa9b0b3, 135), rgb(0x464f55), true}},
    {"untarnished",
     {rgb(0x0b0b0b), rgb(0xf2f2f2), rgb(0xa8a8a8), rgb(0xffffff), rgb(0xffffff, 48), rgb(0x3d3d3d), true}},
    {"edge", {rgb(0x161613), rgb(0xe6e1d3), rgb(0xa39e8f), rgb(0xc9b47a), rgb(0xc9b47a, 64), rgb(0x5a4f2e), true}},
    {"deardiary", {rgb(0x0c0c0c), rgb(0xefefef), rgb(0xa9a9a9), rgb(0xe6e6e6), rgb(0xffffff, 42), rgb(0x3b3b3b), true}},
    {"nordic", {rgb(0x060606), rgb(0xececec), rgb(0x8e8e8e), rgb(0xd6d6d6), rgb(0xffffff, 48), rgb(0x3a3a3a), true}},
    {"outlander", {rgb(0x0c0c0e), rgb(0xf2efe8), rgb(0xa9a8a4), rgb(0xffffff), rgb(0xffffff, 56), rgb(0x3f4a66), true}},
    {"skyrim", {rgb(0x000000), rgb(0xffffff), rgb(0xa8a8a8), rgb(0xffffff), rgb(0xffffff, 89), rgb(0x4a4a4a), true}},
    {"diarypaper",
     {rgb(0xb4a698), rgb(0x231a14), rgb(0x463a31), rgb(0x6e2a1c), rgb(0x3a261c, 89), rgb(0x8f7d6c), false}},
    {"woodpaper",
     {rgb(0x8f866a), rgb(0x1d150d), rgb(0x33281a), rgb(0x5a2f14), rgb(0x2e1d0e, 102), rgb(0x6f6247), false}},
};
ImU32 rarity(const CardView& card) { return rgb(rarityPigment(card.rarity)); }
std::string groups(const CardView& card) {
    std::string out;
    for (unsigned i = 0; i < ttcg::creatureGroups.size(); ++i)
        if (card.groups & (1ull << i)) {
            if (!out.empty()) out += " / ";
            out += ttcg::creatureGroups[i];
        }
    return out;
}
std::string affinities(const CardView& card) {
    std::string out;
    const char* labels[]{"Strength", "Intelligence", "Willpower", "Agility", "Endurance"};
    for (int i = 0; i < 5; ++i)
        if (card.affinityMask & (1u << i)) {
            if (!out.empty()) out += " / ";
            out += labels[i];
        }
    return out.empty() ? "No affinity" : out;
}
// Every theme a player can choose has a row.
constexpr bool themesHavePalettes() {
    for (const auto& theme : ttcg::interfaceThemes) {
        bool found = theme.retired;
        for (const auto& entry : themes) found |= entry.id == theme.id;
        if (!found) return false;
    }
    return true;
}
static_assert(themesHavePalettes());
}
const Palette& App::builtInPalette(int index) {
    const auto id = ttcg::interfaceThemes[ttcg::interfaceThemeIndex(index)].id;
    for (const auto& entry : themes)
        if (entry.id == id) return entry.palette;
    return themes[0].palette;
}
const Palette& App::palette() const { return skins[theme].loaded ? skins[theme].palette : builtInPalette(theme); }
ImFont* App::font() const { return preferredFont ? preferredFont : palette().sans ? sans : serif; }
App::App(Renderer& r, const Options& o) : renderer(r), options(o), assets(r, o.tesseraRoot) {
    theme = ttcg::interfaceThemeIndex(o.theme);
    loadSkins();
    screen = o.screen;
    inspecting = o.inspect;
    yaw = o.yaw;
    turnTarget = yaw;
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    // Navigation.cpp chooses where the focus moves from every item ImGui reports.
    GImGui->TestEngineHookItems = true;
    locale.load(o.tesseraRoot, "auto", "ENGLISH");
    const auto loadFont = [&](const char* file, float sizeScale = 1.f) {
        const auto path =
            (o.hosted ? o.tesseraRoot / "TesseraUI/fonts" / file : o.previewRoot / "assets/fonts" / file).u8string();
        ImFontConfig config;
        config.ExtraSizeScale = sizeScale;
        return io.Fonts->AddFontFromFileTTF(reinterpret_cast<const char*>(path.c_str()), 24, &config);
    };
    const auto symbolFallback = [&] {
        const auto path = (o.hosted ? o.tesseraRoot / "TesseraUI/fonts/LiberationSans-Regular.ttf"
                                    : o.previewRoot / "assets/fonts/LiberationSans-Regular.ttf")
                              .u8string();
        ImFontConfig config;
        config.MergeMode = true;
        io.Fonts->AddFontFromFileTTF(reinterpret_cast<const char*>(path.c_str()), 24, &config);
    };
    serif = loadFont("LiberationSerif-Regular.ttf");
    if (serif) mergeScriptFallbackFonts();
    sans = loadFont("LiberationSans-Regular.ttf");
    if (sans) mergeScriptFallbackFonts();
    bold = loadFont("LiberationSerif-Bold.ttf");
    if (bold) mergeScriptFallbackFonts();
    // Jost's generous vertical metrics otherwise make it much smaller than
    // Lato or the system fonts at the same nominal control height.
    jost = loadFont("Jost-Regular.ttf", 1.2f);
    if (jost) {
        symbolFallback();
        mergeScriptFallbackFonts();
    }
    jostBold = loadFont("Jost-Bold.ttf", 1.2f);
    if (jostBold) mergeScriptFallbackFonts();
    lato = loadFont("Lato-Regular.ttf");
    if (lato) {
        symbolFallback();
        mergeScriptFallbackFonts();
    }
    if (!serif || !sans || !bold || !jost || !jostBold || !lato) throw std::runtime_error("Tessera fonts are missing");
    selected = findCard("Assembled Sanitizer");
    visible = filter.results();
}
void App::mergeScriptFallbackFonts() {
    auto& io = ImGui::GetIO();
    const auto merge = [&](const std::filesystem::path& path) {
        std::error_code ec;
        if (path.empty() || !std::filesystem::is_regular_file(path, ec)) return false;
        const auto utf8 = path.u8string();
        ImFontConfig config;
        config.MergeMode = true;
        return io.Fonts->AddFontFromFileTTF(reinterpret_cast<const char*>(utf8.c_str()), 24, &config) != nullptr;
    };
    merge(locale.fontPath());
#ifdef _WIN32
    wchar_t windows[32768]{};
    const auto n = GetWindowsDirectoryW(windows, 32768);
    if (n && n < 32768) {
        const auto fonts = std::filesystem::path(windows) / "Fonts";
        merge(fonts / "segoeui.ttf");
        if (!merge(fonts / "YuGothR.ttc")) merge(fonts / "meiryo.ttc");
        merge(fonts / "msyh.ttc");
        merge(fonts / "msjh.ttc");
        merge(fonts / "malgun.ttf");
    }
#endif
}
void App::applyCardLocalization(std::vector<CardView>& cards) const {
    for (auto& c : cards) {
        if (c.englishName.empty()) c.englishName = c.name;
        c.name = std::string(locale.cardName(c.key, c.englishName));
    }
}
App::~App() {
    for (auto texture : boardSurfaces)
        if (texture.id) renderer.release(texture);
    for (auto& s : skins)
        if (s.shadeTexture.id) renderer.release(s.shadeTexture);
}
void App::surface(ImVec2 at, ImVec2 size, bool main) {
    // A painted frame and its shadow reach past the rectangle they surround, and a
    // dialog's own clip rectangle stops short of the outline a flat ground draws on its edge.
    const auto* piece = skinPiece(main ? "window" : "panel");
    const float reach = 1 + (piece ? (piece->inset + piece->pad) * piece->scale * skinUnit() : 0);
    auto* d = ImGui::GetWindowDrawList();
    if (!main) d->PushClipRect(at - ImVec2(reach, reach), at + size + ImVec2(reach, reach), false);
    skinPanel(at, size, main ? 1.f : .62f, IM_COL32_WHITE, main ? "window" : "panel");
    if (!main) d->PopClipRect();
}
void App::boardSurface(int material, ImVec2 at, ImVec2 size) {
    if (material == 0) material = ttcg::interfaceThemes[theme].boardSurface;
    auto& texture = boardSurfaces[std::clamp(material, 1, 7) - 1];
    if (!texture.id) {
        const auto pixels = boardPixels(material, 512, 512);
        texture = renderer.upload(pixels.data(), 512, 512);
    }
    ImGui::GetWindowDrawList()->AddImage(texture.id, at, at + size);
}
void App::popupSurface() {
    const auto at = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
    // A torn edge reaches past the dialog's own clip rectangle.
    auto* d = ImGui::GetWindowDrawList();
    d->PushClipRectFullScreen();
    skinPanel(at, size, .62f);
    d->PopClipRect();
}
void App::controlBorder(ImVec2 at, ImVec2 size, ImU32 colour) {
    const auto end = at + size;
    // Controls rest on a hairline instead of sitting in a box.
    skinRule(ImVec2(at.x, end.y - 1), ImVec2(end.x, end.y - 1), ((colour >> 24) & 255) > 100 ? 1.f : .55f);
}
void App::text(ImVec2 at, const std::string& value, float size, ImU32 colour, float wrap, bool centre) {
    const float pixels = std::max(size, AlbumLayout::smallestText) * scale;
    if (centre) at.x -= font()->CalcTextSizeA(pixels, 1e5f, wrap, value.c_str()).x * .5f;
    ImGui::GetWindowDrawList()->AddText(font(), pixels, at, colour, value.c_str(), nullptr, wrap);
}
std::string App::fitted(const std::string& value, float size, float width) const {
    const float pixels = std::max(size, AlbumLayout::smallestText) * scale;
    const auto wide = [&](const std::string& s) { return font()->CalcTextSizeA(pixels, 1e5f, 0, s.c_str()).x; };
    if (wide(value) <= width) return value;
    auto cut = value;
    while (!cut.empty()) {
        // Drop one whole UTF-8 character, then any space left hanging.
        while (!cut.empty() && (static_cast<unsigned char>(cut.back()) & 0xC0) == 0x80) cut.pop_back();
        if (!cut.empty()) cut.pop_back();
        while (!cut.empty() && cut.back() == ' ') cut.pop_back();
        if (wide(cut + "…") <= width) break;
    }
    return cut + "…";
}
bool App::backPressed() const {
    if (heldBeforeFrame || comboBeforeFrame) return false;
    return ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
}
void App::resume() {
    // The menu closed with something held. A drag begun before it closed would
    // otherwise still be live, and could finish on the first click after reopening.
    ImGui::ClearActiveID();
    ImGui::ClearDragDrop();
}
void App::textRight(ImVec2 at, const std::string& value, float size, ImU32 colour) {
    size = std::max(size, AlbumLayout::smallestText);
    text(at - ImVec2(font()->CalcTextSizeA(size * scale, 1e5f, 0, value.c_str()).x, 0), value, size, colour);
}
float App::choiceWidth(const std::vector<std::string>& choices) const {
    float width = 0;
    for (const auto& choice : choices) width = std::max(width, ImGui::CalcTextSize(choice.c_str()).x);
    return width + 2 * ImGui::GetStyle().FramePadding.x + ImGui::GetFrameHeight();
}
bool App::select(const char* id, int& value, const std::vector<std::string>& choices, float width) {
    if (choices.empty()) return false;
    const auto at = ImGui::GetCursorScreenPos();
    const float height = ImGui::GetFrameHeight();
    ImGui::SetNextItemWidth(width);
    // Popups need their own padding: the absolute-layout root has none.
    const ImVec2 padding = ImVec2(12, 9) * scale;
    float longest = 0;
    for (const auto& choice : choices) longest = std::max(longest, ImGui::CalcTextSize(choice.c_str()).x);
    ImGui::SetNextWindowSizeConstraints(
        ImVec2(std::max(width, longest + 2 * padding.x + ImGui::GetStyle().ScrollbarSize), 0),
        ImVec2(FLT_MAX, std::min(ImGui::GetIO().DisplaySize.y * .75f,
                                 14 * (ImGui::GetTextLineHeight() + 14 * scale) + 2 * padding.y)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, padding);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0, .5f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0);
    bool changed = false;
    const std::string widgetID = std::string_view(id).starts_with("##") ? id : std::string("##") + id;
    if (ImGui::BeginCombo(widgetID.c_str(), choices[std::clamp(value, 0, int(choices.size()) - 1)].c_str(),
                          ImGuiComboFlags_HeightLarge)) {
        for (int i = 0; i < int(choices.size()); ++i) {
            if (ImGui::Selectable(choices[i].c_str(), value == i, 0,
                                  ImVec2(0, ImGui::GetTextLineHeight() + 14 * scale))) {
                value = i;
                changed = true;
            }
            if (value == i) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::PopStyleVar();
    controlBorder(at, ImVec2(width, height), palette().line);
    ImGui::PopStyleVar(3);
    return changed;
}
bool App::sectionTab(const char* id, const std::string& title, ImVec2 at, ImVec2 size, bool active) {
    ImGui::SetCursorScreenPos(at);
    const bool hit = ImGui::InvisibleButton(id, size, ImGuiButtonFlags_EnableNav);
    auto* d = ImGui::GetWindowDrawList();
    const bool hover = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
    // A skin frames the current tab with its own bracket; without one, a hairline.
    const ImVec2 from = at - ImVec2(10, 0) * scale, extent = size + ImVec2(20, 0) * scale;
    if (active) {
        if (!skinBand("tab", from, extent))
            skinRule(ImVec2(at.x, at.y + size.y - 2 * scale), ImVec2(at.x + size.x, at.y + size.y - 2 * scale));
    } else if (hover && !skinBand("tab", from, extent, IM_COL32(255, 255, 255, 90))) {
        d->AddRectFilled(from, from + extent, alpha(palette().selection, .45f));
        skinRule(ImVec2(at.x, at.y + size.y - 2 * scale), ImVec2(at.x + size.x, at.y + size.y - 2 * scale));
    }
    const auto measure = font()->CalcTextSizeA(18 * scale, 1e5f, 0, title.c_str());
    text(at + (size - measure) * .5f, title, 18,
         active  ? palette().ink
         : hover ? alpha(palette().ink, .85f)
                 : alpha(palette().muted, .8f));
    return hit;
}
void App::line(ImVec2 a, ImVec2 b, ImU32 colour) {
    ImGui::GetWindowDrawList()->AddLine(a, b, colour ? colour : palette().line, 1);
}
void App::itemTooltip(const std::string& label) {
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) && !(ImGui::IsItemFocused() && ImGui::GetIO().NavVisible))
        return;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10, 8) * scale);
    ImGui::SetTooltip("%s", label.c_str());
    ImGui::PopStyleVar();
}
bool App::button(const char* id, const char* label, ImVec2 at, ImVec2 size, bool active, bool enabled) {
    ImGui::SetCursorScreenPos(at);
    ImGui::BeginDisabled(!enabled);
    const bool pressed = ImGui::InvisibleButton(id, size, ImGuiButtonFlags_EnableNav);
    const bool hover = ImGui::IsItemHovered(), focused = ImGui::IsItemFocused() && ImGui::GetIO().NavVisible;
    ImGui::EndDisabled();
    auto* draw = ImGui::GetWindowDrawList();
    // The skin's band marks the primary or hovered action; idle ones sit on a hairline.
    if (active || hover || focused) {
        const auto tint = IM_COL32(255, 255, 255, active && (hover || focused) ? 255 : active ? 215 : 150);
        bool drawn = false;
        for (int pass = 0; pass < (active ? 2 : 1); ++pass) drawn = skinBand("selector", at, size, tint);
        if (!drawn && skin().ruleSelector)
            skinRule(ImVec2(at.x, at.y + size.y - 1), ImVec2(at.x + size.x, at.y + size.y - 1), 1.7f);
        else if (!drawn)
            draw->AddRectFilled(at, at + size, alpha(palette().selection, active ? .7f : .4f));
    } else
        skinRule(ImVec2(at.x, at.y + size.y - 1), ImVec2(at.x + size.x, at.y + size.y - 1), enabled ? .6f : .25f);
    const ImVec2 measure = font()->CalcTextSizeA(18 * scale, 1e5f, 0, label);
    text(at + ImVec2((size.x - measure.x) * .5f, (size.y - measure.y) * .5f), label, 18,
         !enabled                     ? alpha(palette().muted, .45f)
         : active || hover || focused ? palette().ink
                                      : alpha(palette().ink, .86f));
    return pressed && enabled;
}
bool App::action(const char* label) {
    const auto at = ImGui::GetCursorScreenPos();
    const ImVec2 size(font()->CalcTextSizeA(18 * scale, 1e5f, 0, label).x + 36 * scale, 38 * scale);
    // Inside ImGui::BeginDisabled the label dims with the button.
    return button(label, label, at, size, false, !(GImGui->CurrentItemFlags & ImGuiItemFlags_Disabled));
}
void App::style() {
    auto& s = ImGui::GetStyle();
    const auto& p = palette();
    s.WindowPadding = ImVec2(0, 0);
    s.FramePadding = ImVec2(12 * scale, 10 * scale);
    s.ItemSpacing = ImVec2(12 * scale, 12 * scale);
    s.FrameRounding = 2;
    s.FrameBorderSize = 1;
    s.ScrollbarSize = 8 * scale;
    s.ScrollbarRounding = 2;
    s.ChildBorderSize = 0;
    s.PopupRounding = 2;
    s.PopupBorderSize = std::max(1.f, scale);
    s.FrameRounding = s.PopupRounding = s.ScrollbarRounding = 0;
    s.Colors[ImGuiCol_Text] = ImGui::ColorConvertU32ToFloat4(p.ink);
    s.Colors[ImGuiCol_TextDisabled] = ImGui::ColorConvertU32ToFloat4(p.muted);
    s.Colors[ImGuiCol_FrameBg] = ImGui::ColorConvertU32ToFloat4(IM_COL32(0, 0, 0, 70));
    s.Colors[ImGuiCol_FrameBgHovered] = ImGui::ColorConvertU32ToFloat4(p.selection);
    s.Colors[ImGuiCol_FrameBgActive] = ImGui::ColorConvertU32ToFloat4(p.selection);
    s.Colors[ImGuiCol_Border] = ImGui::ColorConvertU32ToFloat4(p.line);
    s.Colors[ImGuiCol_Header] = ImGui::ColorConvertU32ToFloat4(p.selection);
    s.Colors[ImGuiCol_HeaderHovered] = ImGui::ColorConvertU32ToFloat4(p.selection);
    s.Colors[ImGuiCol_HeaderActive] = ImGui::ColorConvertU32ToFloat4(p.selection);
    s.Colors[ImGuiCol_Button] = ImGui::ColorConvertU32ToFloat4(IM_COL32(0, 0, 0, 70));
    s.Colors[ImGuiCol_ButtonHovered] = ImGui::ColorConvertU32ToFloat4(p.selection);
    s.Colors[ImGuiCol_ButtonActive] = ImGui::ColorConvertU32ToFloat4(p.selection);
    s.Colors[ImGuiCol_PopupBg] = ImGui::ColorConvertU32ToFloat4(p.background);
    s.Colors[ImGuiCol_DragDropTarget] = ImGui::ColorConvertU32ToFloat4(p.accent);
    s.Colors[ImGuiCol_NavCursor] = ImGui::ColorConvertU32ToFloat4(p.accent);
    s.Colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, .68f);
    s.Colors[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    s.Colors[ImGuiCol_ScrollbarGrab] = ImGui::ColorConvertU32ToFloat4(alpha(p.accent, .65f));
    s.Colors[ImGuiCol_ScrollbarGrabHovered] = ImGui::ColorConvertU32ToFloat4(p.accent);
    s.Colors[ImGuiCol_ScrollbarGrabActive] = ImGui::ColorConvertU32ToFloat4(p.accent);
    s.Colors[ImGuiCol_SliderGrab] = ImGui::ColorConvertU32ToFloat4(p.accent);
    s.Colors[ImGuiCol_SliderGrabActive] = ImGui::ColorConvertU32ToFloat4(p.accent);
}
ImU32 App::controlColour(int owner, bool forText) const {
    return rgb(matchAppearance.colour(owner, forText && lightGround()));
}
void App::controlFrame(ImVec2 at, ImVec2 size, int owner) {
    if (owner < 0) return;
    auto* d = ImGui::GetWindowDrawList();
    const auto& look = matchAppearance;
    const ImU32 colour = alpha(controlColour(owner), look.borderOpacity);
    const float weight = look.borderWidth * scale;
    if (weight > 0 && look.borderOpacity > 0) {
        if (look.borderStyle == 0 || look.borderStyle == 4) {
            d->AddRect(at, at + size, colour, 1, 0, weight);
            if (look.borderStyle == 4) {
                const float inset = weight + 2 * scale;
                d->AddRect(at + ImVec2(inset, inset), at + size - ImVec2(inset, inset),
                           alpha(colour, look.borderOpacity * .35f), 0, 0, std::max(.7f * scale, weight * .65f));
                const float arm = std::min(size.x * .16f, 10 * scale), thick = weight * 2;
                for (int corner : {0, 1}) {
                    const auto p = at + (corner ? size : ImVec2(0, 0));
                    const auto a = p - (corner ? ImVec2(arm, thick) : ImVec2(0, 0)),
                               b = p + (corner ? ImVec2(0, 0) : ImVec2(arm, thick));
                    const auto c = p - (corner ? ImVec2(thick, arm) : ImVec2(0, 0)),
                               e = p + (corner ? ImVec2(0, 0) : ImVec2(thick, arm));
                    d->AddRectFilled(a, b, colour);
                    d->AddRectFilled(c, e, colour);
                }
            }
        } else if (look.borderStyle == 1) {
            d->AddRect(at, at + size, colour, 1, 0, weight);
            const float inset = weight + 2.5f * scale;
            d->AddRect(at + ImVec2(inset, inset), at + size - ImVec2(inset, inset), colour, 1, 0,
                       std::max(.7f * scale, weight * .65f));
        } else if (look.borderStyle == 2) {
            const float cut = std::min(size.x * .09f, 12 * scale);
            const ImVec2 points[]{at + ImVec2(cut, 0),
                                  at + ImVec2(size.x - cut, 0),
                                  at + ImVec2(size.x, cut),
                                  at + ImVec2(size.x, size.y - cut),
                                  at + ImVec2(size.x - cut, size.y),
                                  at + ImVec2(cut, size.y),
                                  at + ImVec2(0, size.y - cut),
                                  at + ImVec2(0, cut)};
            d->AddPolyline(points, 8, colour, ImDrawFlags_Closed, weight);
        } else {
            const float arm = std::min(size.x * .22f, 32 * scale);
            for (int x = 0; x < 2; ++x)
                for (int y = 0; y < 2; ++y) {
                    const auto corner = at + ImVec2(x * size.x, y * size.y);
                    const ImVec2 points[]{corner + ImVec2((x ? -1 : 1) * arm, 0), corner,
                                          corner + ImVec2(0, (y ? -1 : 1) * arm)};
                    d->AddPolyline(points, 3, colour, 0, weight);
                }
        }
    }
    if (look.marker) {
        const float unit = size.x / 180.f, r = 4.8f * unit;
        const auto p = at + ImVec2(12 * unit, size.y - 12 * unit);
        d->AddCircleFilled(p, 8 * unit, IM_COL32(12, 18, 18, 230), 20);
        const ImVec2 diamond[]{p + ImVec2(0, -r), p + ImVec2(r, 0), p + ImVec2(0, r), p + ImVec2(-r, 0)};
        if (owner == 0)
            d->AddConvexPolyFilled(diamond, 4, controlColour(owner));
        else
            d->AddPolyline(diamond, 4, controlColour(owner), ImDrawFlags_Closed, 1.4f * unit);
    }
}
void App::chosenOutline(ImVec2 at, ImVec2 size) {
    auto* d = ImGui::GetWindowDrawList();
    d->AddRect(at - ImVec2(6, 6) * scale, at + size + ImVec2(6, 6) * scale, alpha(palette().selection, .55f), 0, 0,
               4 * scale);
    d->AddRect(at - ImVec2(3, 3) * scale, at + size + ImVec2(3, 3) * scale, palette().ink, 0, 0, 1.5f * scale);
}
void App::card(int index, ImVec2 at, ImVec2 size, bool chosen, bool foil, int owner, int slot, bool large,
               CardContext context, int modifier) {
    const auto& c = collection.cards[index];
    auto* d = ImGui::GetWindowDrawList();
    auto texture = assets.get(large ? c.art : c.thumbnail);
    const bool treated = matchAppearance.treats(owner, context);
    if ((foil || treated) && texture.id) {
        // Per-card phase offset + subtle cursor parallax break lockstep grid shimmer.
        const float phase = float(index % 97) * .6180339f + float(slot % 29) * .37f;
        const float t = float(ImGui::GetTime()) + phase;
        float lx = .5f + std::sin(t * .32f) * .36f, ly = .5f + std::cos(t * .21f) * .27f;
        if (!foilLightSet && ImGui::IsMousePosValid()) {
            const auto mp = ImGui::GetMousePos();
            if (mp.x >= at.x && mp.x <= at.x + size.x && mp.y >= at.y && mp.y <= at.y + size.y) {
                lx = std::clamp((mp.x - at.x) / std::max(1.f, size.x), .08f, .92f);
                ly = std::clamp((mp.y - at.y) / std::max(1.f, size.y), .08f, .92f);
            }
        }
        texture = renderer.material(texture, slot, foilLightSet ? foilLight.x : lx, foilLightSet ? foilLight.y : ly,
                                    foil ? face.foilStrength : 0, treated ? matchAppearance.treatment : 0,
                                    matchAppearance.strength);
    }
    if (!face.legacy()) {
        framedCard(c, texture, at, size, chosen, owner, modifier);
        return;
    }
    d->AddRectFilled(at + ImVec2(3, 5), at + size + ImVec2(3, 5), rgb(0x000000, 55), 2);
    d->AddRectFilled(at, at + size, rgb(0x151515), 2);
    if (texture.id) {
        const float ratio = float(texture.width) / texture.height, target = size.x / size.y;
        ImVec2 uv0(0, 0), uv1(1, 1);
        if (ratio > target) {
            const float crop = target / ratio;
            uv0.x = (1 - crop) * .5f;
            uv1.x = uv0.x + crop;
        } else {
            const float crop = ratio / target;
            uv0.y = (1 - crop) * .4f;
            uv1.y = uv0.y + crop;
        }
        artImage(texture, at, at + size, uv0, uv1);
    }
    const float unit = size.x / 180.f;
    if ((face.names || face.groups) && face.nameplate != 2) drawCardShade(d, at, size, 0x0a0a0a);
    if (owner >= 0 && face.names) {
        // The nameplate carries the owner's colour, so control reads without relying on the outline.
        const ImVec2 top = at + ImVec2(0, size.y * .805f), end = at + ImVec2(size.x, size.y * .96f);
        d->AddRectFilled(top, end, IM_COL32(8, 8, 8, 150));
        d->AddRectFilled(top, end, alpha(controlColour(owner), owner == 0 ? .20f : .42f));
        d->AddRectFilled(top, ImVec2(end.x, top.y + std::max(1.f, 1.6f * unit)), alpha(controlColour(owner), .9f));
    }
    if (owner >= 0)
        controlFrame(at, size, owner);
    else
        d->AddRect(at, at + size, alpha(palette().accent, .25f), 0, 0, 1.2f * scale);
    if (chosen) chosenOutline(at, size);
    const float digitSize = 29 * unit;
    const ImU32 digitInk = modifier > 0 ? rgb(0x9ee08c) : modifier < 0 ? rgb(0xf09284) : rgb(0xf4eedb);
    const auto number = [&](int side, ImVec2 pos) {
        const int eff = std::clamp(c.sides[side] + modifier, 1, 10);
        std::string value = eff == 10 ? "A" : std::to_string(eff);
        auto* f = cardValueFont ? cardValueFont : bold;
        ImVec2 extent = f->CalcTextSizeA(digitSize, 1e5f, 0, value.c_str());
        pos -= extent * .5f;
        if (face.shadow > 0) {
            const ImVec2 shadow = pos + ImVec2(0, face.shadowOffset * unit);
            const float radius = face.shadowBlur * unit;
            if (radius > .05f)
                for (int i = 0; i < 12; ++i) {
                    const float angle = i * std::numbers::pi_v<float> / 6;
                    d->AddText(f, digitSize, shadow + ImVec2(std::cos(angle), std::sin(angle)) * radius * .65f,
                               rgb(0x000000, unsigned(face.shadow * 30)), value.c_str());
                }
            d->AddText(f, digitSize, shadow, rgb(0x000000, unsigned(face.shadow * (radius > .05f ? 165 : 255))),
                       value.c_str());
        }
        if (face.stroke > 0)
            for (int i = 0; i < 8; ++i) {
                float a = float(i) * std::numbers::pi_v<float> / 4;
                d->AddText(f, digitSize, pos + ImVec2(std::cos(a), std::sin(a)) * face.stroke * unit,
                           rgb(0x101815, 210), value.c_str());
            }
        // Jost and Lato are bundled in regular weight only; thicken their numerals so they hold against artwork.
        if (f == jost || f == lato)
            for (float shift : {-.55f, .55f})
                d->AddText(f, digitSize, pos + ImVec2(shift * unit, 0), digitInk, value.c_str());
        d->AddText(f, digitSize, pos, digitInk, value.c_str());
    };
    for (int side = 0; side < 4; ++side) number(side, at + valueAnchor(side, size));
    const ImVec2 badge = at + ImVec2(face.classic ? size.x * .55f : 17 * unit, 19 * unit);
    const auto pigment = c.rarity == "Rare"        ? std::array<unsigned, 2>{0x08718c, 0x062e3c}
                         : c.rarity == "Epic"      ? std::array<unsigned, 2>{0x612480, 0x260c38}
                         : c.rarity == "Legendary" ? std::array<unsigned, 2>{0x826024, 0x362506}
                                                   : std::array<unsigned, 2>{0x515744, 0x1f2921};
    d->AddCircleFilled(badge, 11 * unit, rgb(0x0c1512, 230));
    d->AddCircleFilled(badge, 9.5f * unit, rgb(pigment[0]));
    d->AddCircleFilled(badge + ImVec2(0, 2) * unit, 7.5f * unit, rgb(pigment[1]));
    d->AddCircle(badge, 10 * unit, rarity(c), 32, 1.1f * unit);
    d->AddCircle(badge, 7.8f * unit, alpha(rarity(c), .55f), 32, .55f * unit);
    auto* tierFont = font();
    auto tier = tierFont->CalcTextSizeA(10 * unit, 1e5f, 0, tierNumeral(c.tier));
    d->AddText(tierFont, 10 * unit, badge - tier * .5f, rarity(c), tierNumeral(c.tier));
    int offset = 0;
    for (int i = 0; i < 5; ++i)
        if (c.affinityMask & (1u << i)) {
            const ImVec2 p = at + ImVec2(size.x - (22 + offset * 18) * unit, 10 * unit);
            auto icon = assets.get("../icons/affinity-" + std::to_string(i) + ".png");
            d->AddImage(icon.id, p, p + ImVec2(17, 17) * unit);
            ++offset;
        }
    if (face.names || face.groups)
        drawCardName(d, cardNameFont ? cardNameFont : serif, at, size, face.names ? c.name : "", face.nameplate,
                     face.lettering, scale, face.groups ? groups(c) : "", 0x0c0c0c);
}
}
