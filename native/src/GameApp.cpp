#include "GameApp.h"
#include "Announcements.h"
#include "CardName.h"
#include <imgui_internal.h>
#include <fstream>
#include <cmath>
#include <numbers>
#include <cstdio>
#ifdef _WIN32
#include <windows.h>
#endif
namespace preview {
GameApp::GameApp(Renderer& r, const Options& options) : App(r, options) {
    loadRulesReference();
    interfaceFonts = {nullptr, serif, serif, sans, sans};
    nameFonts = interfaceFonts;
    valueFonts = {nullptr, bold, bold, sans, sans};
#ifdef _WIN32
    wchar_t windows[32768]{};
    const auto n = GetWindowsDirectoryW(windows, 32768);
    if (n && n < 32768) {
        const auto fonts = std::filesystem::path(windows) / "Fonts";
        const char* regular[]{"", "georgia.ttf", "times.ttf", "arial.ttf", "verdana.ttf"};
        const char* strong[]{"", "georgiab.ttf", "timesbd.ttf", "arialbd.ttf", "verdanab.ttf"};
        for (unsigned i = 1; i < 5; ++i) {
            auto p = fonts / regular[i];
            if (std::filesystem::is_regular_file(p)) {
                interfaceFonts[i] = nameFonts[i] = ImGui::GetIO().Fonts->AddFontFromFileTTF(p.string().c_str(), 24);
                if (interfaceFonts[i]) mergeScriptFallbackFonts();
            }
            p = fonts / strong[i];
            if (std::filesystem::is_regular_file(p)) {
                valueFonts[i] = ImGui::GetIO().Fonts->AddFontFromFileTTF(p.string().c_str(), 24);
                if (valueFonts[i]) mergeScriptFallbackFonts();
            }
        }
    }
#endif
    collection.connected = true;
    collection.ready = false;
    visible.clear();
}
void GameApp::loadRulesReference() {
    const auto rulesPath =
        locale.rulesPath().empty() ? options.tesseraRoot / "TesseraUI/rules.json" : locale.rulesPath();
    std::ifstream file(rulesPath);
    if (!file || !(file >> reference)) {
        std::ifstream fallback(options.tesseraRoot / "TesseraUI/rules.json");
        if (!fallback || !(fallback >> reference)) throw std::runtime_error("TesseraUI/rules.json is missing");
    }
}
void GameApp::syncLocale() {
    const auto& s = member(state, "settings");
    const std::string req = label(s, "language", "auto");
    const std::string sky = label(s, "skyrimLanguage", "ENGLISH");
    if (req == loadedLocaleRequest && sky == loadedSkyrimLanguage) return;
    loadedLocaleRequest = req;
    loadedSkyrimLanguage = sky;
    locale.load(options.tesseraRoot, req, sky);
    loadRulesReference();
    applyCardLocalization(collection.cards);
    filterDirty = true;
}
void GameApp::reset() {
    previewOwner = 1;
    previewCapturedAt = -1;
    state = Json{};
    sourceReady = false;
    pendingCommand = false;
    ruleAnswerPending = false;
    collection.revealID = 0;
    collection.revealed.clear();
    inspecting = false;
    showTableDetails = false;
    showRuleReference = false;
    confirmationTitle.clear();
    groupChoices.clear();
    groupHand = -1;
    presentation = {};
    demoPresentation = {};
    demoAnimation = {};
    demoIdentity.clear();
    demoSelected = false;
    selectedHand = -1;
    deckDialog.clear();
    renamingDeck = focusDeckName = false;
    inspectionList.clear();
    inspectionModifier = 0;
    trade = {};
    resetPopups = true;
    escapeRequested = false;
    seenEvents.clear();
    seenReveal = 0;
    dismissedReveal = 0;
}
void GameApp::receive(std::string_view raw) {
    Json next = Json::parse(raw);
    auto nextAlbum = albumFromGame(next);
    const bool changed =
        !sourceReady || next.at("session") != state.at("session") || next.at("revision") != state.at("revision");
    const bool newSession = !sourceReady || next.at("session") != state.at("session");
    const auto previousID =
        selected >= 0 && selected < int(collection.cards.size()) ? collection.cards[selected].id : 0;
    const auto previousDeck = collection.activeDeck;
    if (changed) {
        inspecting = false;
        showTableDetails = false;
        showRuleReference = false;
        groupChoices.clear();
        groupHand = -1;
        confirmationTitle.clear();
        selectedHand = -1;
        pendingCommand = false;
        ruleAnswerPending = false;
        resetPopups = true;
    }
    if (changed && label(next, "screen") == "lesson") {
        demoSelected = false;
        selectedHand = -1;
    }
    if (newSession) {
        claimMask = 0;
        trade = {};
        wager = std::max(0, number(member(next, "collection"), "fixedWager"));
    }
    if (sourceReady && number(next, "cardBackVersion") != number(state, "cardBackVersion")) assets.invalidateBacks();
    const Json previousState = changed ? state : Json{};
    state = std::move(next);
    collection = std::move(nextAlbum);
    syncLocale();
    applyCardLocalization(collection.cards);
    sourceReady = true;
    pendingCommand = false;
    selected = collection.index(previousID);
    if (selected < 0) selected = 0;
    if (previousDeck != collection.activeDeck) deckSlot = -1;
    if (selectedPack >= 0 && collection.packs[selectedPack] < 1) selectedPack = -1;
    if (collection.revealID == dismissedReveal) {
        collection.revealID = 0;
        collection.revealed.clear();
    } else if (collection.revealID && collection.revealID != seenReveal) {
        seenReveal = collection.revealID;
        revealedAt = ImGui::GetTime();
        tab = 0;
        resetPopups = true;
    }
    if (label(state, "albumSection") == "tournaments") tab = 4;
    if (label(state, "screen") == "lobby" && label(state, "phase") == "ready") {
        const int fixed = number(member(state, "collection"), "fixedWager", -1);
        wager = std::clamp(fixed < 0 ? wager : fixed, 0, number(member(state, "collection"), "maxWager"));
    }
    presentation.begin(state, ImGui::GetTime(), previousState);
    applySettings();
    filterDirty = true;
    refreshFilter();
}
void GameApp::applySettings() {
    const auto& c = member(state, "settings");
    theme = ttcg::interfaceThemeIndex(number(c, "theme"));
    keyPromptStyle = std::clamp(number(c, "keyPrompts"), 0, 2);
    face.classic = number(c, "rankLayout") == 1;
    face.frame = std::clamp(number(c, "cardFrame"), 0, 2);
    face.names = flag(c, "showCardNames", true);
    face.groups = flag(c, "showCardGroups");
    face.nameplate = number(c, "nameplateStyle");
    face.lettering = number(c, "nameCase");
    face.shadow = number(c, "rankShadowOpacity", 100) / 100.f;
    face.stroke = flag(c, "rankStroke") ? number(c, "rankStrokeWeight", 10) / 10.f : 0;
    face.grain = number(c, "boardTexture", 10) / 100.f;
    face.shadowBlur = float(number(c, "rankShadowBlur", 2));
    face.shadowOffset = float(number(c, "rankShadowOffset", 1));
    matchAppearance.treatment = std::clamp(number(c, "opponentTreatment"), 0, 3);
    matchAppearance.scope = std::clamp(number(c, "opponentScope", 2), 0, 2);
    matchAppearance.strength = std::clamp(number(c, "opponentStrength", 100), 0, 100) / 100.f;
    matchAppearance.palette = std::clamp(number(c, "controlPalette"), 0, 4);
    matchAppearance.playerColour = std::clamp(number(c, "playerColour", 0x87c4dd), 0, 0xffffff);
    matchAppearance.opponentColour = std::clamp(number(c, "opponentColour", 0xdf9585), 0, 0xffffff);
    matchAppearance.borderStyle = std::clamp(number(c, "controlBorderStyle"), 0, 4);
    matchAppearance.borderWidth = std::clamp(number(c, "controlBorderWidth", 12), 0, 40) / 10.f;
    matchAppearance.borderOpacity = std::clamp(number(c, "controlBorderOpacity", 100), 0, 100) / 100.f;
    matchAppearance.marker = flag(c, "controlMarker");
    // A skin names its own typeface.
    ImFont* skinFont = skin().font == "lato"    ? lato
                       : skin().font == "serif" ? serif
                       : skin().font == "sans"  ? sans
                                                : jost;
    // Choice 0 follows the skin; 1 to 4 are the fonts the player can pick.
    const auto chosenFont = [&](const char* setting, const std::array<ImFont*, 5>& fonts, ImFont* skinChoice) {
        const int choice = std::clamp(number(c, setting), 0, 4);
        return choice ? fonts[choice] : skinChoice;
    };
    preferredFont = chosenFont("interfaceFont", interfaceFonts, skinFont);
    cardNameFont = chosenFont("cardNameFont", nameFonts, skinFont);
    cardValueFont = chosenFont("cardValueFont", valueFonts, skinFont);
    // Unless the player picked colours, the card face follows the skin.
    if (!number(c, "nameCase")) face.lettering = 1;
    // Light artwork swallows unstroked numerals.
    if (!flag(c, "rankStroke")) face.stroke = 1;
    if (matchAppearance.palette == 0 && skin().player && skin().opponent) {
        matchAppearance.palette = 4;
        matchAppearance.playerColour = skin().player;
        matchAppearance.opponentColour = skin().opponent;
    }
    if (number(c, "controlBorderWidth", 12) == 12) matchAppearance.borderWidth = 1.8f;
    customBack = label(state, "cardBack", "backs/mosaic.webp");
}
void GameApp::send(std::string_view verb, std::string args, bool exclusive) {
    if (!sourceReady || !submit || (exclusive && pendingCommand)) return;
    const auto command = std::string(verb) + " " + std::to_string(state.at("session").get<std::uint64_t>()) + " " +
                         std::to_string(state.at("revision").get<std::uint64_t>()) + (args.empty() ? "" : " " + args);
    submit(command);
    if (exclusive) {
        pendingCommand = true;
        collection.busy = true;
        sentAt = ImGui::GetTime();
    }
}
void GameApp::request(Json command) {
    const auto action = label(command, "action");
    if (action == "dismiss-pack") {
        dismissedReveal = collection.revealID;
        collection.revealID = 0;
        collection.revealed.clear();
        resetPopups = true;
        return;
    }
    if (action == "open-pack") {
        send(number(command, "kind") ? "tournament" : "open-pack", number(command, "kind") ? "pack 0" : "");
        return;
    }
    if (action == "deck") {
        std::string args;
        for (auto id : command.at("cards").get<ttcg::Hand>()) {
            if (!args.empty()) args += ' ';
            const auto i = collection.index(id);
            args += std::to_string(i < 0 ? -1 : i + (ttcg::isFoil(id) ? int(collection.cards.size()) : 0));
        }
        send("deck", args);
        return;
    }
    send("deck-manage",
         action + " " + std::to_string(command.value("deckID", collection.activeDeck)) + " " + label(command, "name"));
}
void GameApp::captureKey(unsigned scan, unsigned modifiers) {
    const auto name = label(member(state, "settings"), "capturing");
    if (name.empty()) return;
    if (scan == 1) {
        send("binding", "cancel");
        return;
    }
    const auto value = scan | modifiers;
    if (ttcg::validHotkey(value)) send("binding", "set " + name + " " + std::to_string(value));
}
void GameApp::confirm(std::string title, std::string copy, std::string verb, std::string args, std::string action) {
    confirmationTitle = std::move(title);
    confirmationCopy = std::move(copy);
    confirmationVerb = std::move(verb);
    confirmationArgs = std::move(args);
    confirmationLabel = std::move(action);
    confirmSession = state.at("session");
    confirmRevision = state.at("revision");
}
void GameApp::confirmation() {
    if (confirmationTitle.empty()) return;
    if (!ImGui::IsPopupOpen("Confirm")) ImGui::OpenPopup("Confirm");
    ImGui::SetNextWindowPos(ImGui::GetIO().DisplaySize * .5f, ImGuiCond_Always, ImVec2(.5f, .5f));
    ImGui::SetNextWindowSize(ImVec2(550 * scale, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(30, 28) * scale);
    if (ImGui::BeginPopupModal("Confirm", nullptr,
                               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | popupFlags())) {
        popupSurface();
        textBlock(confirmationTitle, 490 * scale, 26, palette().accent);
        if (!confirmationCopy.empty()) {
            ImGui::Dummy(ImVec2(0, 14 * scale));
            textBlock(confirmationCopy, 490 * scale);
        }
        ImGui::Dummy(ImVec2(0, 24 * scale));
        auto p = ImGui::GetCursorScreenPos();
        if (button("cancel", trc("common.cancel", "Cancel"), p, ImVec2(160, 40) * scale) || backPressed()) {
            confirmationTitle.clear();
            ImGui::CloseCurrentPopup();
        }
        if (button("confirm", confirmationLabel.c_str(), p + ImVec2(270, 0) * scale, ImVec2(220, 40) * scale, true,
                   !pendingCommand)) {
            if (confirmSession == state.at("session") && confirmRevision == state.at("revision"))
                send(confirmationVerb, confirmationArgs);
            confirmationTitle.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}
void GameApp::textBlock(const std::string& value, float width, float pixels, ImU32 colour) {
    const auto at = ImGui::GetCursorScreenPos();
    const auto h = font()->CalcTextSizeA(pixels * scale, 1e6f, width, value.c_str()).y;
    text(at, value, pixels, colour ? colour : palette().muted, width);
    ImGui::Dummy(ImVec2(width, h));
}
bool GameApp::chapter(const std::string& id, const std::string& title, ImVec2 at, ImVec2 size, bool active,
                      const std::string& detail, float trailing, int marker) {
    ImGui::SetCursorScreenPos(at);
    const bool hit = ImGui::InvisibleButton(id.c_str(), size, ImGuiButtonFlags_EnableNav);
    // Leaving the page sideways returns to the chosen entry of its list.
    if (active) navAnchor();
    auto* d = ImGui::GetWindowDrawList();
    const bool hover = ImGui::IsItemHovered() || ImGui::IsItemFocused();
    if (active || hover) {
        const auto colour = palette().selection;
        d->AddRectFilledMultiColor(at, at + size, (colour & 0xffffff) | ((active ? 105u : 65u) << 24),
                                   colour & 0xffffff, colour & 0xffffff,
                                   (colour & 0xffffff) | ((active ? 105u : 65u) << 24));
        d->AddLine(at, at + ImVec2(0, size.y), active ? palette().accent : palette().line, active ? 2 : 1);
    }
    const float inset = (marker ? 30 : 12) * scale;
    if (marker) {
        const auto centre = at + ImVec2(17, detail.empty() ? 22 : 17) * scale;
        if (marker == 1) {
            std::array<ImVec2, 10> points;
            for (int i = 0; i < 10; ++i) {
                const float angle = i * std::numbers::pi_v<float> / 5 - std::numbers::pi_v<float> / 2,
                            r = (i % 2 ? 2.7f : 6.5f) * scale;
                points[i] = centre + ImVec2(std::cos(angle), std::sin(angle)) * r;
            }
            for (int i = 0; i < 10; ++i)
                d->AddTriangleFilled(centre, points[i], points[(i + 1) % 10], palette().accent);
        } else
            d->AddCircleFilled(centre, 2.5f * scale, palette().accent);
    }
    text(at + ImVec2(inset, (detail.empty() ? 12 : 7) * scale), title, palette().sans ? 17 : 19,
         active ? palette().accent : palette().ink, size.x - inset - 12 * scale - trailing);
    if (!detail.empty()) text(at + ImVec2(12, 37) * scale, detail, 15, palette().muted, size.x - 24 * scale);
    return hit;
}
bool GameApp::combo(const char* id, const char* label, int& value, const std::vector<std::string>& choices,
                    float width) {
    const auto at = ImGui::GetCursorScreenPos();
    text(at + ImVec2(0, 8 * scale), label, 18, palette().ink);
    ImGui::SetCursorScreenPos(at + ImVec2(width * .55f, 0));
    const bool changed = select(id, value, choices, width * .45f);
    ImGui::SetCursorScreenPos(at + ImVec2(0, 58 * scale));
    ImGui::Dummy(ImVec2(width, 0));
    return changed;
}
void GameApp::inspectCard(int display, bool meta, int modifier) {
    if (display < 0 || display >= int(collection.cards.size() * 2)) return;
    selected = display % int(collection.cards.size());
    selectedFoil = display >= int(collection.cards.size());
    selectedPack = -1;
    inspecting = true;
    showTableDetails = meta;
    inspectionModifier = modifier;
    inspectionList.clear();
    if (collection.revealID) {
        for (auto id : collection.revealed) {
            const auto index = collection.index(id);
            if (index >= 0) inspectionList.push_back(index + (ttcg::isFoil(id) ? collection.cards.size() : 0));
        }
    } else if (label(state, "screen") == "album" && tab <= 1)
        inspectionList = visible;
    yaw = pitch = turnTarget = 0;
}
float GameApp::factRows(const CardView& c, ImVec2 at, float width, bool draw, bool compact) {
    const ImU32 rarity = rarityInk(c.rarity);
    struct Row {
        const char* name;
        std::string value;
        ImU32 colour;
        unsigned icons = 0;
    };
    std::vector<Row> rows;
    rows.push_back({trc("card.fact.rarity", "Rarity"),
                    std::string(locale.rarity(c.rarity)) + (selectedFoil ? " · " + trs("card.foil", "Foil") : ""),
                    rarity});
    if (!compact) rows.push_back({trc("card.fact.tier", "Tier"), tierNumeral(c.tier), palette().ink});
    std::string group;
    for (unsigned i = 0; i < ttcg::creatureGroups.size(); ++i)
        if (c.groups & (1ull << i))
            group += (group.empty() ? "" : ", ") + std::string(locale.group(ttcg::creatureGroups[i]));
    if (!group.empty()) rows.push_back({trc("card.fact.group", "Group"), group, palette().ink});
    std::string affinity;
    for (int a = 0; a < 5; ++a)
        if (c.affinityMask & (1u << a))
            affinity += (affinity.empty() ? "" : ", ") + std::string(locale.affinity(ttcg::attributeNames[a]));
    rows.push_back({trc("card.fact.affinity", "Affinity"),
                    affinity.empty() ? trs("affinity.neutral", "Neutral") : affinity,
                    affinity.empty() ? palette().muted : palette().ink, c.affinityMask});
    rows.push_back({trc("card.fact.power", "Power"), std::to_string(cardPower(c)), palette().ink});
    if (!c.set.empty() && !compact) rows.push_back({trc("card.fact.set", "Set"), c.set, palette().ink});
    if (collection.connected) {
        const int other = c.owned[selectedFoil ? 0 : 1];
        rows.push_back(
            {trc("card.fact.owned", "Owned"),
             std::to_string(c.owned[selectedFoil ? 1 : 0]) +
                 (other ? " · " + std::to_string(other) + " " +
                              (selectedFoil ? trs("card.standardLower", "standard") : trs("card.foilLower", "foil"))
                        : ""),
             skin().value});
    }
    if (c.unique)
        rows.push_back(
            {trc("card.fact.unique", "Unique"), trs("card.fact.onePerDeck", "One per deck"), palette().muted});
    if (inspectionModifier && inspecting)
        rows.push_back({trc("card.fact.onSquare", "On this square"),
                        trFmt("card.fact.modifierAllSides", "{delta} to all sides",
                              {{"delta", std::string(inspectionModifier > 0 ? "+" : "−") +
                                             std::to_string(std::abs(inspectionModifier))}}),
                        palette().accent});
    const float rowHeight = 31 * scale;
    auto* d = ImGui::GetWindowDrawList();
    float y = at.y;
    for (const auto& row : rows) {
        if (draw) {
            textCaps(ImVec2(at.x, y + 9 * scale), row.name, 12.5f, palette().muted, 1.2f);
            const float room = width - capsWidth(row.name, 12.5f, 1.2f) - 14 * scale;
            float icons = 0;
            for (int a = 0; a < 5; ++a)
                if (row.icons & (1u << a)) icons += 23 * scale;
            // Shrink a long value as far as the smallest text allowed, then shorten it:
            // drawn smaller than it was measured, it ran into the label.
            const float natural = font()->CalcTextSizeA(18 * scale, 1e5f, 0, row.value.c_str()).x;
            const float pixels =
                std::clamp(17.f * (room - icons) / std::max(1.f, natural), AlbumLayout::smallestText, 17.f);
            const auto value = fitted(row.value, pixels, room - icons);
            const float measured = font()->CalcTextSizeA(pixels * scale, 1e5f, 0, value.c_str()).x;
            float x = at.x + width - measured;
            text(ImVec2(x, y + (31 - pixels * 1.3f) * .5f * scale), value, pixels, row.colour);
            for (int a = 4; a >= 0; --a)
                if (row.icons & (1u << a)) {
                    x -= 23 * scale;
                    const auto image = assets.get("../icons/affinity-" + std::to_string(a) + ".png");
                    d->AddImage(image.id, ImVec2(x, y + 6 * scale), ImVec2(x + 19 * scale, y + 25 * scale));
                }
            if (&row != &rows.back())
                d->AddLine(ImVec2(at.x, y + rowHeight - 1), ImVec2(at.x + width, y + rowHeight - 1),
                           fade(palette().line, .55f));
        }
        y += rowHeight;
    }
    return y - at.y;
}
float GameApp::metadata(const CardView& c, ImVec2 at, float width, bool draw) {
    float y = at.y;
    if (draw) text(ImVec2(at.x, y), c.name, 26, palette().ink, width);
    y += font()->CalcTextSizeA(26 * scale, 1e6f, width, c.name.c_str()).y + 12 * scale;
    if (draw) skinRule(ImVec2(at.x, y), ImVec2(at.x + width, y), .7f);
    y += 8 * scale;
    y += factRows(c, ImVec2(at.x, y), width, draw);
    return y - at.y;
}
void GameApp::displayCard(int display, ImVec2 at, ImVec2 size, bool chosen, int owner, int slot, int modifier,
                          bool large, CardContext context) {
    if (display == -2) {
        auto back = assets.get(customBack);
        ImGui::GetWindowDrawList()->AddImage(back.id, at, at + size);
        controlFrame(at, size, owner);
        return;
    }
    if (display < 0 || display >= int(collection.cards.size() * 2)) return;
    card(display % int(collection.cards.size()), at, size, chosen, display >= int(collection.cards.size()), owner, slot,
         large, context, modifier);
    if (modifier) {
        // Compact framed +/- pill badge in the upper-left clear of medallions, keeping printed delta obvious for Same/Plus.
        const auto t = (modifier > 0 ? "+" : "−") + std::to_string(std::abs(modifier));
        const float pixels = std::max(12.f, size.x * .115f);
        const auto extent = bold->CalcTextSizeA(pixels, 1e5f, 0, t.c_str());
        const ImVec2 pad(6 * size.x / 180.f, 3 * size.x / 180.f);
        const ImVec2 box(extent.x + pad.x * 2, extent.y + pad.y * 2);
        const auto p = at + ImVec2(10 * size.x / 180.f, 10 * size.x / 180.f);
        const ImU32 tone = modifier > 0 ? IM_COL32(158, 224, 140, 255) : IM_COL32(240, 146, 132, 255);
        auto* d = ImGui::GetWindowDrawList();
        d->AddRectFilled(p, p + box, IM_COL32(10, 12, 12, 220), box.y * .45f);
        d->AddRect(p, p + box, fade(tone, .85f), box.y * .45f, 0, std::max(1.f, size.x / 140.f));
        d->AddText(bold, pixels, p + pad, tone, t.c_str());
    }
}
float GameApp::ruleChips(ImVec2 at, float width, unsigned flags, int trade, bool casual, bool interactive,
                         const Json* changes, bool centred, bool explained) {
    struct Chip {
        std::string name;
        int rule = -1, trade = -1;
        bool active = true;
        const Json* change = nullptr;
    };
    std::vector<Chip> chips;
    for (auto [bit, name] : ruleNames)
        if (flags & bit) chips.push_back({name, int(bit)});
    if (casual)
        chips.push_back({"Casual"});
    else if (trade >= 0)
        chips.push_back({tradeName(trade), -1, trade});
    if (changes && changes->is_array())
        for (const auto& change : *changes) {
            const bool active = flag(change, "active");
            const int rule = number(change, "rule", -1), changedTrade = number(change, "trade", -1);
            auto found = std::find_if(chips.begin(), chips.end(), [&](const auto& chip) {
                return (rule >= 0 && chip.rule == rule) || (changedTrade >= 0 && chip.trade == changedTrade);
            });
            if (found != chips.end() && active)
                found->change = &change;
            else if (found == chips.end() && !active) {
                const auto name = rule >= 0 ? rulesLabel(rule, false) : tradeName(changedTrade);
                if (!name.empty()) chips.push_back({name, rule, changedTrade, false, &change});
            }
        }
    // The trade rule decides which cards change hands, so it is named apart from the rules of play.
    const auto rulePageId = [](int bit) -> const char* {
        switch (bit) {
            case 1: return "same";
            case 2: return "plus";
            case 4: return "reverse";
            case 16: return "open";
            case 32: return "affinity";
            case 64: return "threeopen";
            case 128: return "legion";
            case 256: return "decimation";
            case 512: return "order";
            case 1024: return "chaos";
            case 2048: return "fallenace";
            case 4096: return "suddenDeath";
            case 8192: return "samewall";
            case 16384: return "swap";
            case 32768: return "ascension";
            case 65536: return "descension";
            case 131072: return "dominion";
            default: return "";
        }
    };
    const auto caption = [&](const Chip& chip) {
        std::string displayName = chip.trade >= 0         ? std::string(locale.tradeName(chip.name))
                                  : chip.name == "Casual" ? trs("rule.casual", "Casual")
                                                          : std::string(locale.ruleName(chip.name));
        return std::string(chip.change ? (chip.active ? "+ " : "− ") : "") +
               (chip.trade >= 0 ? trs("rule.tradePrefix", "Trade: ") : "") + displayName;
    };
    std::vector<float> widths, rows{0};
    for (const auto& chip : chips) {
        const auto shown = caption(chip);
        const float w = font()->CalcTextSizeA(18 * scale, 1e5f, 0, shown.c_str()).x + 20 * scale;
        widths.push_back(w);
        if (rows.back() > 0 && rows.back() + w > width) rows.push_back(0);
        rows.back() += w;
    }
    unsigned row = 0;
    float x = at.x, y = at.y;
    int index = 0;
    if (centred) x += (width - rows[0]) * .5f;
    for (const auto& chip : chips) {
        const auto& name = chip.name;
        const std::string shown = caption(chip);
        std::string help, chapterID = "trade";
        const std::string wantID = chip.rule >= 0 ? rulePageId(chip.rule) : "";
        for (const auto& page : reference.at("pages"))
            if ((!wantID.empty() && label(page, "id") == wantID) || label(page, "title") == name) {
                help = label(page, "copy");
                chapterID = label(page, "id");
                break;
            }
        const auto& trades = reference.at("trades");
        if (chip.trade >= 0 && chip.trade < int(trades.size()))
            help = label(trades[chip.trade], "copy");
        else
            for (const auto& page : trades)
                if (label(page, "title") == name) help = label(page, "copy");
        if (name == "Casual") help = trs("rule.casualHelp", "Games with children have no card trades or gold wagers.");
        bool hit = false;
        if (explained) {
            // One rule to a row, with the sentence that says what it does.
            auto summary = help;
            if (const auto stop = summary.find(". "); stop != std::string::npos) summary.erase(stop + 1);
            const float lines = font()->CalcTextSizeA(15 * scale, 1e5f, width - 4 * scale, summary.c_str()).y;
            const float rowHeight = 30 * scale + lines + 12 * scale;
            ImGui::PushID(index++);
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            hit = ImGui::InvisibleButton("rule", ImVec2(width, rowHeight - 6 * scale), ImGuiButtonFlags_EnableNav);
            const bool lit = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
            if (lit)
                ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(x - 8 * scale, y),
                                                          ImVec2(x + width, y + rowHeight - 6 * scale),
                                                          fade(palette().selection, .35f));
            const auto ink = chip.change && chip.active ? palette().accent : palette().ink;
            text(ImVec2(x, y + 3 * scale), shown, 21, ink);
            if (!chip.active) {
                const float w = font()->CalcTextSizeA(21 * scale, 1e5f, 0, shown.c_str()).x;
                line(ImVec2(x, y + 16 * scale), ImVec2(x + w, y + 16 * scale), ink);
            }
            text(ImVec2(x, y + 30 * scale), summary, 15, palette().muted, width - 4 * scale);
            y += rowHeight;
        } else {
            const auto w = widths[index];
            if (x + w > at.x + width + .5f && x > at.x) {
                ++row;
                x = at.x + (centred ? (width - rows[row]) * .5f : 0);
                y += 34 * scale;
            }
            ImGui::PushID(index++);
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            hit = ImGui::InvisibleButton("rule", ImVec2(w - 4 * scale, 28 * scale), ImGuiButtonFlags_EnableNav);
            const bool lit = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
            const bool isTrade = chip.trade >= 0 || name == "Casual";
            auto* d = ImGui::GetWindowDrawList();
            const ImVec2 pillEnd(x + w - 4 * scale, y + 28 * scale);
            d->AddRectFilled(ImVec2(x, y), pillEnd,
                             fade(isTrade ? palette().accent : palette().selection, lit ? .34f : .16f), 14 * scale);
            d->AddRect(ImVec2(x, y), pillEnd, fade(isTrade ? palette().accent : palette().line, lit ? .9f : .5f),
                       14 * scale, 0, std::max(1.f, scale));
            const auto ink = chip.change && chip.active ? palette().accent
                             : isTrade                  ? palette().accent
                                                        : fade(palette().ink, .92f);
            text(ImVec2(x + 8 * scale, y + 4 * scale), shown, 18, ink);
            if (!chip.active)
                line(ImVec2(x + 26 * scale, y + 14 * scale), ImVec2(x + w - 12 * scale, y + 14 * scale), ink);
        }
        if (chip.change)
            help += "\n\n" + (chip.active ? trFmt("rule.protectedUntil", "Protected from removal until {date}.",
                                                  {{"date", label(*chip.change, "until")}})
                                          : trFmt("rule.cannotReturnUntil", "Cannot return until {date}.",
                                                  {{"date", label(*chip.change, "until")}}));
        if (!explained && (ImGui::IsItemHovered() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible))) {
            ImGui::BeginTooltip();
            textBlock(help, 350 * scale, 18, palette().ink);
            ImGui::EndTooltip();
        }
        if (hit && interactive && !presentation.pending(state) && !pendingCommand && !flag(state, "thinking")) {
            topic = chapterID;
            demoStep = 0;
            demoSelected = false;
            showRuleReference = true;
        }
        if (!explained) x += widths[index - 1];
        ImGui::PopID();
    }
    return y - at.y + (explained ? 0 : 32 * scale);
}
const Json* GameApp::tournament(unsigned id) const {
    for (const auto& e : arrayMember(member(member(state, "collection"), "tournaments"), "events"))
        if (number(e, "id") == int(id)) return &e;
    return nullptr;
}
void GameApp::closeView() {
    if (capturing()) {
        send("binding", "cancel");
        return;
    }
    if (!confirmationTitle.empty()) {
        confirmationTitle.clear();
        resetPopups = true;
        return;
    }
    if (inspecting) {
        inspecting = false;
        resetPopups = true;
        return;
    }
    if (showRuleReference) {
        showRuleReference = false;
        resetPopups = true;
        return;
    }
    if (collection.revealID) {
        dismissedReveal = collection.revealID;
        collection.revealID = 0;
        collection.revealed.clear();
        resetPopups = true;
        return;
    }
    if (groupHand >= 0) {
        groupHand = -1;
        groupChoices.clear();
        resetPopups = true;
        return;
    }
    const auto& c = member(state, "collection");
    if (const auto* e = tournament(number(c, "tournamentID")); e && number(*e, "foilUpgrades") > 0) {
        confirm(trs("confirm.leaveFoils.title", "Leave unused foil upgrades?"),
                trs("confirm.leaveFoils.body", "They will be lost."), "tournament",
                "leave " + std::to_string(number(*e, "id")), trs("common.leave", "Leave"));
        return;
    }
    if (label(state, "phase") == "match") {
        confirm(trs("confirm.leaveGame.title", "Leave this game?"),
                number(c, "tournamentID") ? trs("confirm.leaveGame.tournament", "This ends your tournament run.")
                : flag(c, "practice")     ? trs("confirm.leaveGame.practice", "End this practice game?")
                                          : trs("confirm.leaveGame.standard",
                                                "The game counts as a loss. Its trade rule and wager still apply."),
                "forfeit", {}, trs("common.leave", "Leave"));
        return;
    }
    if (flag(c, "staked") || flag(c, "paying")) return;
    if (label(state, "screen") == "album" && flag(state, "matchContext")) {
        send("browse", "lobby");
        return;
    }
    send("close");
}
GameApp::FooterPrompts GameApp::footerPrompts() const {
    if (capturing()) return {trc("common.cancel", "Cancel"), nullptr, false};
    const auto page = label(state, "screen"), phase = label(state, "phase");
    if (page == "album" && phase == "ready")
        return {flag(state, "matchContext") ? trc("common.back", "Back") : trc("common.close", "Close"),
                trc("prompt.select", "Select"),
                tab == 0 || tab == 1,
                tab == 1 ? "Enter" : nullptr,
                "360_X",
                tab == 1 ? trc("prompt.addToDeck", "Add to deck") : nullptr};
    if (page == "shop") return {trc("common.close", "Close"), trc("prompt.select", "Select"), true};
    if (page == "lesson") return {trc("common.close", "Close"), trc("prompt.select", "Select"), false};
    if (phase == "ready") return {trc("common.close", "Close"), trc("prompt.select", "Select"), true};
    if (phase == "match") return {trc("common.leave", "Leave"), trc("prompt.playCard", "Play card"), true};
    return {trc("common.close", "Close"), trc("prompt.select", "Select"), false};
}
void GameApp::header(ImVec2 at, ImVec2 size) {
    // A skin titles the window with its own band, or a hairline; closing lives in the prompt bar.
    const float k = skinUnit(), bandHeight = std::min(108 * k, 50 * scale), drop = titleDrop();
    if (!skinBand("title", ImVec2(frameAt.x, frameAt.y + 2 * k), ImVec2(frameSize.x, bandHeight))) {
        const float y = frameAt.y + bandHeight + 4 * scale + drop;
        skinRule(ImVec2(at.x, y), ImVec2(at.x + size.x, y), .5f);
        if (skin().ornament) {
            // Skyrim's own dividers carry a small diamond at their middle.
            auto* d = ImGui::GetWindowDrawList();
            const ImVec2 centre(at.x + size.x * .5f, y + std::max(1.f, std::round(2.1f * k)) * .5f);
            const auto diamond = [&](float r, ImU32 colour, float line) {
                const ImVec2 points[]{centre + ImVec2(0, -r), centre + ImVec2(r, 0), centre + ImVec2(0, r),
                                      centre + ImVec2(-r, 0)};
                if (line > 0)
                    d->AddPolyline(points, 4, colour, ImDrawFlags_Closed, line);
                else
                    d->AddConvexPolyFilled(points, 4, colour);
            };
            diamond(7 * scale, (palette().background & 0xffffff) | 0xff000000, 0);
            diamond(6 * scale, (palette().accent & 0xffffff) | 0xb0000000, std::max(1.f, 1.2f * scale));
            diamond(2.2f * scale, (palette().accent & 0xffffff) | 0xd0000000, 0);
        }
    }
    if (const auto sigil = skinArt("sigil"); sigil.id) {
        const float w = 300 * scale, h = w * sigil.height / sigil.width;
        ImGui::GetWindowDrawList()->AddImage(sigil.id, ImVec2(frameAt.x + frameSize.x - w - 20 * scale, frameAt.y),
                                             ImVec2(frameAt.x + frameSize.x - 20 * scale, frameAt.y + h), ImVec2(0, 0),
                                             ImVec2(1, 1),
                                             IM_COL32(255, 255, 255, int(255 * skinPiece("sigil")->opacity)));
    }
    textCaps(ImVec2(at.x, frameAt.y + 2 * k + (bandHeight - 26 * scale) * .5f + drop), "Tessera", 26, palette().ink, 3);
    if (flag(state, "musicAvailable") && (flag(state, "matchContext") || label(state, "screen") == "lobby"))
        if (button("music", flag(state, "musicEnabled") ? "♪" : "♪ ×", at + ImVec2(size.x - 45 * scale, -3 * scale),
                   ImVec2(45, 36) * scale))
            send("music", flag(state, "musicEnabled") ? "0" : "1", false);
}
void GameApp::prepareFrame() {
    // ImGui dismisses non-modal popups in NewFrame. Remember that B/Escape
    // belongs to the popup so the same press cannot also close Tessera.
    popupBeforeFrame = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    // The same goes for whatever else that press ends in NewFrame: a slider being
    // adjusted, a card in mid-drag, a dropdown open inside a dialog. A text field
    // is left out, because Esc there cancels the dialog that holds it.
    const auto& g = *GImGui;
    heldBeforeFrame = (g.ActiveId != 0 && !g.IO.WantTextInput) || g.DragDropActive;
    comboBeforeFrame = !g.OpenPopupStack.empty() && g.OpenPopupStack.back().Window &&
                       !(g.OpenPopupStack.back().Window->Flags & ImGuiWindowFlags_Modal);
}

void GameApp::draw() {
    beginNavigation();
    drawFrame();
    padScroll();
    endNavigation();
}
void GameApp::drawFrame() {
    if (resetPopups) {
        if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
            ImGui::ClosePopupToLevel(0, true);
        resetPopups = false;
    }
    assets.beginFrame();
    dragPreviewDrawn = false;
    // Esc or B cancels what was held. ImGui lets go of the control itself, but a drag
    // lives until the button is released and would still land where it is dropped.
    if (heldBeforeFrame &&
        (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)))
        ImGui::ClearDragDrop();
    if (!sourceReady) return;
    applySettings();
    const auto display = ImGui::GetIO().DisplaySize;
    const int percent = number(member(state, "settings"), "windowSize", 90);
    // A skin's painted frame is drawn around the window, so the window gives up that much room.
    const auto* painted = skinPiece("window");
    const float around = painted ? painted->pad * painted->scale * skinUnit() : 0;
    const ImVec2 room = display - ImVec2(around, around) * 2;
    scale = std::min(room.x / 1400, room.y / 920) * (percent / 100.f);
    frameSize = percent == 100 ? room : ImVec2(1400, 920) * scale;
    frameAt = (display - frameSize) * .5f;
    style();
    ImGui::PushFont(font(), 18 * scale);
    if ((pendingCommand || ruleAnswerPending) && ImGui::GetTime() - sentAt > 5) {
        pendingCommand = false;
        ruleAnswerPending = false;
        collection.busy = false;
        collection.notice = "The action did not finish. You can try again.";
    }
    if (ruleRequestModal()) {
        ImGui::PopFont();
        tickPresentation();
        return;
    }
    skinBackdrop();
    trackInputDevice();
    ImGui::SetNextWindowPos(frameAt);
    ImGui::SetNextWindowSize(frameSize);
    ImGui::Begin("Tessera", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoScrollbar);
    auto* d = ImGui::GetWindowDrawList();
    // The skin's torn panel edge extends past the frame.
    const float reach = std::max(40.f, painted ? (painted->pad + painted->inset) * painted->scale : 0.f);
    const ImVec2 bleed = ImVec2(reach, reach) * skinUnit();
    d->PushClipRect(frameAt - bleed, frameAt + frameSize + bleed, false);
    surface(frameAt, frameSize, true);
    d->PopClipRect();
    const auto at = frameAt + ImVec2(28, 21) * scale;
    const float width = frameSize.x - 56 * scale;
    header(at, ImVec2(width, 46 * scale));
    const bool back = escapeRequested || backPressed();
    escapeRequested = false;
    if (back && !popupBeforeFrame && !ImGui::GetIO().WantTextInput &&
        !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
        closeView();
    ImVec2 body = at + ImVec2(0, 70 * scale), size(width, frameSize.y - 116 * scale);
    bodyTop = body.y;
    const auto page = label(state, "screen"), phase = label(state, "phase");
    // The skin keeps a strip along the bottom for key prompts.
    const float promptBar = 30 * scale;
    size.y -= promptBar;
    if (page == "album" && phase == "ready") {
        // The tabs share the title's row, so every page keeps the height a second bar would take.
        static const char* tabIDs[]{"Cards", "Decks", "Journal", "Rules", "Tournaments", "Settings"};
        const std::string tabNames[]{trs("nav.cards", "Cards"),
                                     trs("nav.decks", "Decks"),
                                     trs("nav.journal", "Journal"),
                                     trs("nav.rules", "Rules"),
                                     trs("nav.tournaments", "Tournaments"),
                                     trs("nav.settings", "Settings")};
        const int order[]{0, 1, 2, 4, 3, 5};
        const float k = skinUnit(), band = std::min(108 * k, 50 * scale);
        const float tabHeight = 40 * scale, tabY = frameAt.y + 2 * k + (band - tabHeight) * .5f + titleDrop();
        float x = at.x + capsWidth("Tessera", 26, 3) + 54 * scale;
        // Not while a hotkey is being chosen: Q and E are keys it may be given.
        const bool free = !popupBeforeFrame && !ImGui::GetIO().WantTextInput && !inspecting && !capturing() &&
                          !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
        // Bumpers, or Q and E, step through the tabs.
        int step = 0;
        if (free) {
            if (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false) || ImGui::IsKeyPressed(ImGuiKey_Q, false)) step = -1;
            if (ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false) || ImGui::IsKeyPressed(ImGuiKey_E, false)) step = 1;
        }
        if (step) {
            int position = 0;
            for (int i = 0; i < 6; ++i)
                if (order[i] == tab) position = i;
            tab = order[(position + step + 6) % 6];
            selectedPack = -1;
        }
        x += keyPrompt("Q", "360_LB", "", ImVec2(x, tabY + 5 * scale)) + 2 * scale;
        for (int i : order) {
            std::string name;
            if (palette().sans) {
                const char* p = tabNames[i].c_str();
                const char* end = p + tabNames[i].size();
                while (p < end) {
                    unsigned c = 0;
                    const int used = ImTextCharFromUtf8(&c, p, end);
                    if (!used) break;
                    p += used;
                    char utf8[5]{};
                    ImTextCharToUtf8(utf8, nameUpper(c));
                    name += utf8;
                }
            } else
                name = tabNames[i];
            const float w =
                font()->CalcTextSizeA((palette().sans ? 18 : 24) * scale, 1e5f, 0, name.c_str()).x + 12 * scale;
            if (sectionTab(tabIDs[i], name, ImVec2(x, tabY), ImVec2(w, tabHeight), tab == i)) {
                tab = i;
                selectedPack = -1;
            }
            x += w + 24 * scale;
        }
        keyPrompt("E", "360_RB", "", ImVec2(x - 6 * scale, tabY + 5 * scale));
        if (flag(state, "matchContext") &&
            button("return", trc("nav.returnToGame", "Return to game"),
                   ImVec2(at.x + width - 215 * scale, tabY + scale), ImVec2(160, 38) * scale))
            send("browse", "lobby");
        const auto& interrupted = member(state, "interruptedMatch");
        if (!interrupted.is_null() && !interrupted.empty()) {
            // The offer and its answers sit together, clear of the page's own totals on the right.
            const bool finished = flag(interrupted, "finished");
            const auto offer = finished ? trFmt("interrupted.finished", "Your game with {opponent} has ended.",
                                                {{"opponent", label(interrupted, "opponent")}})
                                        : trFmt("interrupted.resume", "Resume your game with {opponent}.",
                                                {{"opponent", label(interrupted, "opponent")}});
            text(body + ImVec2(0, 3 * scale), offer, 18, palette().accent);
            float x = font()->CalcTextSizeA(18 * scale, 1e5f, 0, offer.c_str()).x + 26 * scale;
            if (flag(interrupted, "canResume")) {
                if (button("resume",
                           finished ? trc("interrupted.collect", "Collect") : trc("interrupted.resumeBtn", "Resume"),
                           body + ImVec2(x, -5 * scale), ImVec2(105, 35) * scale, true))
                    send("interrupted", "resume");
                x += 117 * scale;
            }
            if (!finished && button("abandon", trc("common.forfeit", "Forfeit"), body + ImVec2(x, -5 * scale),
                                    ImVec2(105, 35) * scale))
                confirm(trs("confirm.forfeit.title", "Forfeit this game?"),
                        trs("confirm.forfeit.body", "The trade rule and wager still apply."), "interrupted", "forfeit",
                        trs("common.forfeit", "Forfeit"));
            body.y += 47 * scale;
            size.y -= 47 * scale;
        }
        screen = tab == 1 ? 3 : tab == 5 ? 2 : 0;
        if (tab == 0)
            nativeAlbum(body, size);
        else if (tab == 1)
            nativeDecks(body, size);
        else if (tab == 2)
            journal(body, size);
        else if (tab == 3)
            rules(body, size);
        else if (tab == 4)
            tournaments(body, size);
        else
            settings(body, size);
    } else if (page == "shop")
        shop(body, size);
    else if (page == "lesson")
        lessonPanel(body, size);
    else if (phase == "ready")
        lobby(body, size);
    else
        matchPanel(body, size);
    auto notice = !collection.notice.empty() ? collection.notice : label(member(state, "settings"), "interfaceNotice");
    if (notice.empty() && page == "album") {
        const auto missing = join(arrayMember(member(state, "collection"), "missingSets"), ", ");
        if (!missing.empty())
            notice = "Cards unavailable from " + missing +
                     ". Reinstall the expansion, or remove these cards in Settings > Gameplay.";
        else if (!arrayMember(state, "expansionErrors").empty())
            notice = "An expansion could not be loaded. See TTCG.log.";
    }
    {
        // Modal dialogs own their controls; don't advertise actions on the dimmed screen behind them.
        const float y = frameAt.y + frameSize.y - 50 * scale;
        skinRule(ImVec2(at.x, y - 9 * scale), ImVec2(at.x + width, y - 9 * scale), .4f);
        float x = at.x;
        if (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
            const auto prompts = footerPrompts();
            bool leave = false;
            x += keyPrompt("Esc", "360_B", prompts.back, ImVec2(x, y), &leave) + 26 * scale;
            if (leave) closeView();
            if (prompts.action) x += keyPrompt("Mouse1", "360_A", prompts.action, ImVec2(x, y)) + 26 * scale;
            if (prompts.inspect) x += keyPrompt("Mouse2", "360_Y", "Inspect", ImVec2(x, y)) + 26 * scale;
            if (prompts.extra)
                x += keyPrompt(prompts.extraKey, prompts.extraPad, prompts.extra, ImVec2(x, y)) + 26 * scale;
        }
        if (!notice.empty())
            text(ImVec2(x + 10 * scale, y + 6 * scale), notice, 15, skin().notice, at.x + width - x - 10 * scale);
    }
    ImGui::End();
    deckModal();
    packModal();
    rulesModal();
    groupModal();
    resultModal();
    tournamentOutcome();
    confirmation();
    if (!collection.revealID) nativeInspector();
    ImGui::PopFont();
    tickPresentation();
}

}
