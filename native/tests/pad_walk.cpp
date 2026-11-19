// Walks every screen with the D-pad, as a player with only a controller would. Fails when
// a control can't be reached, when nothing has the focus, or when a press goes somewhere
// other than where the layout says it should. `--report` prints every move.
#include "GameTestAccess.h"
#include "../skse/MenuInput.h"
#include <imgui_internal.h>
#include <array>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <optional>
#include <queue>
#include <set>
namespace {
struct Hit {
    ImGuiID id;
    ImRect bounds;
    std::string label, window;
    bool nav;
    float scroll;
};
std::vector<Hit> hits;
struct Renderer : preview::Renderer {
    ImTextureID id = 10;
    preview::Texture upload(const unsigned char*, int w, int h) override {
        return {id++, w, h, std::uint64_t(w) * h * 4};
    }
    void release(preview::Texture) override {}
    preview::Texture material(preview::Texture t, int, float, float, float, int, float) override { return t; }
    const char* name() const override { return "headless"; }
};
enum Dir { Up, Down, Left, Right };
struct Scenario {
    std::string name, fixture, page;
    // Clicked with the mouse once the screen has settled, to open a dialog or list.
    std::string open;
};
struct Walk {
    std::map<ImGuiID, Hit> all;
    std::map<ImGuiID, std::array<ImGuiID, 4>> moves;
    std::set<ImGuiID> reached;
    ImGuiID open = 0, stickFrom = 0, stickTo = 0;
    bool outline = false;
};
}
int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "pad_walk ROOT FIXTURES [--report] [scenario]\n";
        return 2;
    }
    bool report = false;
    std::string only;
    ImVec2 display{1600, 1000};
    for (int i = 3; i < argc; ++i)
        if (std::string_view(argv[i]) == "--report")
            report = true;
        else if (std::string_view(argv[i]) == "--size" && i + 1 < argc)
            std::sscanf(argv[++i], "%fx%f", &display.x, &display.y);
        else
            only = argv[i];
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.DisplaySize = display;
    io.DeltaTime = 1.f / 60;
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad | ImGuiBackendFlags_RendererHasTextures;
    GImGui->TestEngineHookItems = true;
    preview::nav::addObserver = [](ImGuiContext* ctx, ImGuiID id, const ImRect& rect, const ImGuiLastItemData* data) {
        const bool nav = data && !(data->ItemFlags & (ImGuiItemFlags_NoNav | ImGuiItemFlags_Disabled));
        auto* w = ctx->CurrentWindow;
        hits.push_back({id, rect, {}, w ? w->Name : "", nav, w ? w->Scroll.y : 0});
    };
    preview::nav::labelObserver = [](ImGuiID id, const char* label) {
        for (auto i = hits.rbegin(); i != hits.rend(); ++i)
            if (i->id == id) {
                i->label = label;
                break;
            }
    };
    Renderer renderer;
    preview::Options o;
    o.tesseraRoot = argv[1];
    o.previewRoot = o.tesseraRoot / "native";
    std::vector<std::string> failures;
    {
        preview::GameApp app(renderer, o);
        std::vector<std::string> commands;
        app.connect([&](const std::string& c) { commands.push_back(c); });
        preview::skyrim::MenuInput input;
        const auto frame = [&] {
            hits.clear();
            app.inputDevice(input.controller());
            app.prepareFrame();
            ImGui::NewFrame();
            app.draw();
            ImGui::Render();
            for (auto* texture : ImGui::GetPlatformIO().Textures) {
                if (texture->Status == ImTextureStatus_WantCreate) {
                    texture->SetTexID(renderer.id++);
                    texture->SetStatus(ImTextureStatus_OK);
                } else if (texture->Status == ImTextureStatus_WantUpdates)
                    texture->SetStatus(ImTextureStatus_OK);
                else if (texture->Status == ImTextureStatus_WantDestroy) {
                    texture->SetTexID(ImTextureID_Invalid);
                    texture->SetStatus(ImTextureStatus_Destroyed);
                }
            }
        };
        const ImGuiKey keys[]{ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadDpadLeft,
                              ImGuiKey_GamepadDpadRight};
        const auto press = [&](ImGuiKey key) {
            input.gamepad(key, 1);
            frame();
            input.gamepad(key, 0);
            frame();
            frame();
        };
        const auto load = [&](const Scenario& s) {
            app.reset();
            commands.clear();
            std::ifstream in(std::filesystem::path(argv[2]) / (s.fixture + ".json"));
            preview::Json snapshot;
            in >> snapshot;
            app.receive(snapshot.dump());
            o.page = s.page;
            preview::GameTestAccess::page(app, o);
            io.ClearInputKeys();
            io.ClearEventsQueue();
            io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
            input.reset(true);
            // Let entrance animations finish, as a player would.
            for (int i = 0; i < 180; ++i) frame();
            if (s.open.empty()) return;
            const auto target = std::find_if(hits.begin(), hits.end(), [&](const Hit& h) {
                const auto* window = ImGui::FindWindowByName(h.window.c_str());
                return h.label == s.open || (window && h.id == ImHashStr(s.open.c_str(), 0, window->ID));
            });
            if (target == hits.end()) throw std::runtime_error(s.name + ": nothing to click called " + s.open);
            io.AddMousePosEvent(target->bounds.GetCenter().x, target->bounds.GetCenter().y);
            frame();
            io.AddMouseButtonEvent(0, true);
            frame();
            io.AddMouseButtonEvent(0, false);
            frame();
            // Then over to the pad.
            io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
            input.reset(true);
            for (int i = 0; i < 60; ++i) frame();
        };
        const auto focusOn = [&](const Hit& h) {
            auto* window = ImGui::FindWindowByName(h.window.c_str());
            if (!window) return false;
            // A grid draws only the rows in sight: scroll back to where the item was seen.
            if (std::abs(window->Scroll.y - h.scroll) > .5f) {
                ImGui::SetScrollY(window, h.scroll);
                frame();
                frame();
            }
            ImGui::FocusWindow(window);
            ImGui::SetFocusID(h.id, window);
            for (const auto& c : hits)
                if (c.id == h.id) {
                    window->NavRectRel[0] = ImGui::WindowRectAbsToRel(window, c.bounds);
                    ImGui::ScrollToRectEx(window, c.bounds, ImGuiScrollFlags_KeepVisibleEdgeY);
                }
            GImGui->NavCursorVisible = true;
            frame();
            frame();
            return true;
        };
        const auto walk = [&](const Scenario& s) {
            Walk w;
            load(s);
            w.open = GImGui->NavId;
            w.outline = GImGui->NavCursorVisible &&
                        std::any_of(hits.begin(), hits.end(), [&](const Hit& h) { return h.id == GImGui->NavId; });
            // The left stick steps like the D-pad.
            w.stickFrom = GImGui->NavId;
            for (const auto [x, y] : {std::pair{0.f, -.9f}, std::pair{.9f, 0.f}}) {
                input.stick(true, x, y);
                frame();
                input.stick(true, 0, 0);
                frame();
                frame();
                w.stickTo = GImGui->NavId;
                if (w.stickTo != w.stickFrom) break;
            }
            // Everything the pad could focus in the window or dialog in front.
            ImGuiWindow* root = nullptr;
            for (int i = GImGui->OpenPopupStack.Size - 1; i >= 0 && !root; --i)
                if (auto* popup = GImGui->OpenPopupStack[i].Window; popup && popup->Active)
                    root = popup->RootWindowForNav;
            if (!root) root = ImGui::FindWindowByName("Tessera")->RootWindowForNav;
            for (const auto& h : hits)
                if (auto* window = ImGui::FindWindowByName(h.window.c_str());
                    h.nav && window && window->RootWindowForNav == root)
                    w.all.emplace(h.id, h);
            const auto state = app.snapshot();
            std::queue<ImGuiID> todo;
            if (w.all.count(GImGui->NavId)) {
                todo.push(GImGui->NavId);
                w.reached.insert(GImGui->NavId);
            }
            while (!todo.empty()) {
                const auto at = todo.front();
                todo.pop();
                auto& out = w.moves[at];
                for (int d = 0; d < 4; ++d) {
                    if (!focusOn(w.all.at(at))) break;
                    press(keys[d]);
                    out[d] = GImGui->NavId;
                    if (w.all.count(out[d]) && w.reached.insert(out[d]).second) todo.push(out[d]);
                    // Moving the focus may preview a play; start over from the same screen.
                    if (!commands.empty() || app.snapshot() != state) load(s);
                }
            }
            return w;
        };
        const auto short_ = [&](const Walk& w, ImGuiID id) -> std::string {
            const auto found = w.all.find(id);
            if (found == w.all.end()) return id ? "?" : "none";
            const auto& h = found->second;
            auto window = h.window.substr(h.window.rfind('/') + 1);
            if (const auto mark = window.rfind('_'); mark != std::string::npos) window.erase(mark);
            return window + ":" + (h.label.empty() ? "?" : h.label);
        };
        // A control by its label: the one furthest in `toward`, then nearest the middle of the other axis.
        const auto pick = [&](const Walk& w, const std::string& label, std::function<float(const ImRect&)> score) {
            ImGuiID best = 0;
            float value = 0;
            for (const auto& [id, h] : w.all)
                if (h.label == label && (!best || score(h.bounds) < value)) best = id, value = score(h.bounds);
            return best;
        };
        struct Expect {
            const char* scenario;
            const char* from;
            std::function<float(const ImRect&)> where;
            Dir dir;
            std::function<bool(const std::string&)> to;
            const char* why;
        };
        const auto leftmost = [](const ImRect& r) { return r.Min.x * 1000 + r.Min.y; };
        const auto topLeft = [](const ImRect& r) { return r.Min.y * 1000 + r.Min.x; };
        const auto rightmost = [](const ImRect& r) { return -r.Min.x * 1000 + r.Min.y; };
        const auto lowest = [](const ImRect& r) { return -r.Min.y * 1000 + r.Min.x; };
        const auto is = [](std::string label) {
            return [label](const std::string& s) { return s.ends_with(":" + label); };
        };
        const auto starts = [](std::string label) {
            return [label](const std::string& s) { return s.substr(s.find(':') + 1).starts_with(label); };
        };
        const std::vector<Expect> expectations{
            {"buy", "shop-preview", topLeft, Down, is("trade"), "Down from the shop's card reaches Buy"},
            {"sell", "shop-preview", topLeft, Down, is("trade"), "Down from the shop's card reaches Sell"},
            {"decks", "card", leftmost, Left, is("slot"), "the deck grid's first column leads left to the slots"},
            {"cards", "selected-art", topLeft, Down, is("deck-card"), "Down from the card's art reaches Use in deck"},
            {"opening", "hand", topLeft, Down, is("hand"), "Down in the hand stays in the hand"},
            {"opening", "square", lowest, Up, is("square"), "Up on the board stays on the board"},
            {"opening", "square", topLeft, Down, is("square"), "Down on the board stays on the board"},
            {"lobby", "play", topLeft, Up, is("rule"), "Up from Play reaches the rules above it"},
            {"lobby", "setup-card", rightmost, Right, is("rule"), "Right from the deck reaches the rules"},
            {"appearance", "##board-texture", topLeft, Left, is("Appearance"),
             "Left from a setting returns to its section"},
            {"journal", "player1", topLeft, Left, starts("hold"), "Left from a player returns to the holds"},
            {"journal", "hold1", topLeft, Right, [](const std::string& s) { return !s.starts_with("Tessera:Cards"); },
             "Right from the hold list stays out of the tabs"},
        };
        const std::vector<Scenario> scenarios{
            {"cards", "album", "cards"},
            {"decks", "album", "decks"},
            {"journal", "album", "journal"},
            {"rules", "album", "rules"},
            {"tournaments", "tournaments", "tournaments"},
            {"appearance", "album", "appearance"},
            {"match-appearance", "album", "match-appearance"},
            {"controls", "album", "controls"},
            {"gameplay", "album", "gameplay"},
            {"developer", "album", "developer"},
            {"buy", "shop", "buy"},
            {"sell", "shop", "sell"},
            {"buyback", "shop", "buyback"},
            {"lobby", "lobby", ""},
            {"tournament-lobby", "tournament-lobby", ""},
            {"match", "match", ""},
            {"opening", "opening", ""},
            {"trade", "trade", ""},
            {"pack", "pack", ""},
            {"interrupted", "interrupted", "cards"},
            {"dropdown", "album", "appearance", "##theme"},
            {"inspector", "album", "cards", "selected-art"},
            {"confirm", "album", "developer", "Clear collection"},
            {"new-deck", "album", "decks", "new-deck"},
        };
        for (const auto& s : scenarios) {
            if (!only.empty() && s.name != only) continue;
            const auto w = walk(s);
            const auto fail = [&](const std::string& what) { failures.push_back(s.name + ": " + what); };
            if (!w.open || !w.outline) fail("nothing visibly has the focus when the screen opens");
            if (w.stickFrom == w.stickTo) fail("the left stick did not move the focus");
            for (const auto& [id, h] : w.all)
                if (!w.reached.count(id))
                    fail("the D-pad can't reach " + short_(w, id) + " at " + std::to_string(int(h.bounds.Min.x)) + "," +
                         std::to_string(int(h.bounds.Min.y)));
            for (const auto& e : expectations) {
                if (e.scenario != s.name) continue;
                const auto from = pick(w, e.from, e.where);
                const auto found = w.moves.find(from);
                const auto to = found == w.moves.end() ? 0 : found->second[e.dir];
                if (!from || !e.to(short_(w, to)))
                    fail(std::string(e.why) + " (went to " + (from ? short_(w, to) : "missing " + std::string(e.from)) +
                         ")");
            }
            if (report) {
                std::cout << "\n=== " << s.name << " ===\nopens on " << short_(w, w.open) << ", left stick to "
                          << short_(w, w.stickTo) << "; " << w.reached.size() << " of " << w.all.size() << " reached\n";
                for (const auto& [id, h] : w.all) {
                    std::cout << (w.reached.count(id) ? "  " : "X ") << short_(w, id) << " @" << int(h.bounds.Min.x)
                              << "," << int(h.bounds.Min.y);
                    if (const auto m = w.moves.find(id); m != w.moves.end())
                        for (int d = 0; d < 4; ++d)
                            std::cout << ' ' << "UDLR"[d] << '='
                                      << (m->second[d] == id ? std::string(".") : short_(w, m->second[d]));
                    std::cout << '\n';
                }
            }
        }
        // Pressing A, B or Y and coming back: the focus must return to the page and keep moving.
        const auto focused = [&] {
            const auto at = std::find_if(hits.begin(), hits.end(), [](const Hit& h) { return h.id == GImGui->NavId; });
            if (at == hits.end()) return std::string(GImGui->NavId ? "?" : "none");
            auto window = at->window.substr(at->window.rfind('/') + 1);
            if (const auto mark = window.rfind('_'); mark != std::string::npos) window.erase(mark);
            return window + ":" + (at->label.empty() ? "?" : at->label) + "@" + std::to_string(int(at->bounds.Min.x));
        };
        struct Journey {
            const char* scenario;
            const char* from;
            std::function<float(const ImRect&)> where;
            std::vector<ImGuiKey> keys;
            std::function<bool(const std::string&)> end;
            const char* why;
        };
        const ImGuiKey A = ImGuiKey_GamepadFaceDown, B = ImGuiKey_GamepadFaceRight, Y = ImGuiKey_GamepadFaceUp,
                       R = ImGuiKey_GamepadDpadRight;
        const std::vector<Journey> journeys{
            {"lobby", "setup-card", leftmost, {A, B, R}, starts("setup-card"), "A, B, Right on the first deck card"},
            {"lobby", "setup-card", leftmost, {Y, B, R}, starts("setup-card"), "Y, B, Right on the first deck card"},
            {"lobby",
             "setup-card",
             leftmost,
             {A, R, R, B, R},
             starts("setup-card"),
             "moving about the card viewer, then B and Right"},
            {"opening", "hand", topLeft, {A, R}, starts("hand"), "A on a hand card, then Right along the hand"},
        };
        if (report) app.traceNavigation([](const std::string& line) { std::cout << "  pad: " << line << '\n'; });
        for (const auto& j : journeys) {
            if (!only.empty() && j.scenario != only) continue;
            const auto s = *std::find_if(scenarios.begin(), scenarios.end(),
                                         [&](const Scenario& c) { return c.name == j.scenario; });
            load(s);
            std::optional<Hit> from;
            for (const auto& h : hits)
                if (h.nav && h.label == j.from && (!from || j.where(h.bounds) < j.where(from->bounds))) from = h;
            if (!from) {
                failures.push_back(s.name + ": nothing called " + j.from);
                continue;
            }
            focusOn(*from);
            std::string trace = focused();
            for (const auto key : j.keys) {
                // Held for a tenth of a second, as a thumb does.
                input.gamepad(key, 1);
                for (int i = 0; i < 6; ++i) frame();
                input.gamepad(key, 0);
                for (int i = 0; i < 30; ++i) frame();
                trace += " -> " + focused();
            }
            if (report) std::cout << "\n=== " << s.name << " journey ===\n" << trace << '\n';
            if (!j.end(focused())) failures.push_back(s.name + ": " + j.why + " (" + trace + ")");
        }
    }
    ImGui::DestroyContext();
    for (const auto& f : failures) std::cerr << "FAIL: " << f << '\n';
    return failures.empty() ? 0 : 1;
}
