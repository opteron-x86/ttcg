#include "App.h"
#include "NavItems.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>

// Directional focus for the D-pad, the left stick and the arrow keys.
//
// ImGui's own scoring narrows the focused control to a line through its centre and
// treats anything diagonal as straight ahead, so on these layouts the D-pad skipped
// the square above for a card in the hand, and could not reach the deck slots or the
// shop's Buy button. Moves are chosen here instead, by the rules Android's
// FocusFinder uses: a control that overlaps the focused one across the direction of
// travel wins, and otherwise the nearest along the way with little sideways offset.
namespace preview {
namespace {
struct Box {
    float l, t, r, b;
    explicit Box(const ImRect& rect) : l(rect.Min.x), t(rect.Min.y), r(rect.Max.x), b(rect.Max.y) {}
    float cx() const { return (l + r) * .5f; }
    float cy() const { return (t + b) * .5f; }
};
bool vertical(ImGuiDir dir) { return dir == ImGuiDir_Up || dir == ImGuiDir_Down; }
// Further along the direction, and not merely overlapping it.
bool candidate(ImGuiDir dir, const Box& s, const Box& d) {
    switch (dir) {
        case ImGuiDir_Left: return (s.r > d.r || s.l >= d.r) && s.l > d.l;
        case ImGuiDir_Right: return (s.l < d.l || s.r <= d.l) && s.r < d.r;
        case ImGuiDir_Up: return (s.b > d.b || s.t >= d.b) && s.t > d.t;
        default: return (s.t < d.t || s.b <= d.t) && s.b < d.b;
    }
}
bool inBeam(ImGuiDir dir, const Box& s, const Box& d) {
    return vertical(dir) ? d.r > s.l && d.l < s.r : d.b > s.t && d.t < s.b;
}
bool beyond(ImGuiDir dir, const Box& s, const Box& d) {
    switch (dir) {
        case ImGuiDir_Left: return s.l >= d.r;
        case ImGuiDir_Right: return s.r <= d.l;
        case ImGuiDir_Up: return s.t >= d.b;
        default: return s.b <= d.t;
    }
}
float major(ImGuiDir dir, const Box& s, const Box& d) {
    const float raw = dir == ImGuiDir_Left    ? s.l - d.r
                      : dir == ImGuiDir_Right ? d.l - s.r
                      : dir == ImGuiDir_Up    ? s.t - d.b
                                              : d.t - s.b;
    return std::max(0.f, raw);
}
float farEdge(ImGuiDir dir, const Box& s, const Box& d) {
    const float raw = dir == ImGuiDir_Left    ? s.l - d.l
                      : dir == ImGuiDir_Right ? d.r - s.r
                      : dir == ImGuiDir_Up    ? s.t - d.t
                                              : d.b - s.b;
    return std::max(1.f, raw);
}
float minor(ImGuiDir dir, const Box& s, const Box& d) {
    return vertical(dir) ? std::abs(s.cx() - d.cx()) : std::abs(s.cy() - d.cy());
}
// Whether `a`, lying in the focused control's beam, beats `b`, which doesn't.
bool beamBeats(ImGuiDir dir, const Box& s, const Box& a, const Box& b) {
    if (inBeam(dir, s, b) || !inBeam(dir, s, a)) return false;
    if (!beyond(dir, s, b) || !vertical(dir)) return true;
    // Panels stand side by side here, so a control straight below wins over one off to
    // the side unless that one is a good deal nearer.
    return major(dir, s, a) < 2 * farEdge(dir, s, b);
}
float weighted(ImGuiDir dir, const Box& s, const Box& d) {
    const float m = major(dir, s, d), n = minor(dir, s, d);
    return 13 * m * m + n * n;
}
// How far a control lies off to the side of the focused one, edge to edge.
float sideways(ImGuiDir dir, const Box& s, const Box& d) {
    return vertical(dir) ? std::max({0.f, d.l - s.r, s.l - d.r}) : std::max({0.f, d.t - s.b, s.t - d.b});
}
// Within 45 degrees of the direction, measured between the nearest edges.
bool ahead(ImGuiDir dir, const Box& s, const Box& d) { return sideways(dir, s, d) <= major(dir, s, d); }
bool better(ImGuiDir dir, const Box& s, const Box& a, const Box* b) {
    if (!candidate(dir, s, a)) return false;
    // Off to the side, a control counts only once it is wholly past the focused one: the
    // end of a list is the end, not a jump into the list beside it.
    if (!inBeam(dir, s, a) && !beyond(dir, s, a)) return false;
    if (!b) return true;
    if (beamBeats(dir, s, a, *b)) return true;
    if (beamBeats(dir, s, *b, a)) return false;
    if (ahead(dir, s, a) != ahead(dir, s, *b)) return ahead(dir, s, a);
    return weighted(dir, s, a) < weighted(dir, s, *b);
}
ImGuiWindow* navigationRoot() {
    auto& g = *GImGui;
    // An open popup or dialog keeps the focus inside it.
    for (int i = g.OpenPopupStack.Size - 1; i >= 0; --i)
        if (auto* popup = g.OpenPopupStack[i].Window; popup && popup->Active) return popup->RootWindowForNav;
    if (auto* main = ImGui::FindWindowByName("Tessera"); main && main->Active) return main->RootWindowForNav;
    return g.NavWindow ? g.NavWindow->RootWindowForNav : nullptr;
}
bool scrollable(ImGuiWindow* w, ImGuiDir dir) {
    switch (dir) {
        case ImGuiDir_Up: return w->Scroll.y > .5f;
        case ImGuiDir_Down: return w->Scroll.y < w->ScrollMax.y - .5f;
        case ImGuiDir_Left: return w->Scroll.x > .5f;
        default: return w->Scroll.x < w->ScrollMax.x - .5f;
    }
}
}
void App::focusItem(const nav::Item& item, bool reveal) {
    auto& g = *GImGui;
    if (g.NavWindow != item.window) ImGui::FocusWindow(item.window);
    ImGui::SetNavID(item.id, ImGuiNavLayer_Main, item.focusScope, ImGui::WindowRectAbsToRel(item.window, item.rect));
    ImGui::SetNavCursorVisible(true);
    g.NavHighlightItemUnderNav = true;
    // Keep a margin from the edge, where card grids fade out.
    if (reveal && (item.window->ScrollMax.x > 0 || item.window->ScrollMax.y > 0)) {
        ImRect wanted = item.rect;
        wanted.Expand(ImVec2(0, 24 * scale));
        ImGui::ScrollToRectEx(item.window, wanted,
                              ImGuiScrollFlags_KeepVisibleEdgeX | ImGuiScrollFlags_KeepVisibleEdgeY);
    }
}
bool App::moveFocus(ImGuiDir dir) {
    auto& g = *GImGui;
    auto* root = navigationRoot();
    if (!root) return false;
    const nav::Item* source = nullptr;
    for (const auto& item : lastItems)
        if (item.id == g.NavId && item.focusable && item.window->RootWindowForNav == root) source = &item;
    // A card a long way out of sight in a grid is not drawn at all; ImGui remembers where it was.
    nav::Item remembered;
    if (!source && g.NavId && g.NavWindow && g.NavWindow->RootWindowForNav == root) {
        remembered.id = g.NavId;
        remembered.window = g.NavWindow;
        remembered.rect = ImGui::WindowRectRelToAbs(g.NavWindow, g.NavWindow->NavRectRel[ImGuiNavLayer_Main]);
        remembered.clip = g.NavWindow->ClipRect;
        source = &remembered;
    }
    if (!source) return false;
    ImRect from = source->rect;
    // After the right stick has scrolled the focus out of sight, carry on from the edge that shows.
    if (!from.Overlaps(source->clip)) {
        const auto& c = source->clip;
        from.Min.y = std::clamp(from.Min.y, c.Min.y, c.Max.y);
        from.Max.y = std::clamp(from.Max.y, c.Min.y, c.Max.y);
        from.Min.x = std::clamp(from.Min.x, c.Min.x, c.Max.x);
        from.Max.x = std::clamp(from.Max.x, c.Min.x, c.Max.x);
    }
    const Box s(from);
    const nav::Item *any = nullptr, *same = nullptr, *anchor = nullptr;
    std::optional<Box> anyBox, sameBox, anchorBox;
    // The title and tabs are reached by going up; sideways moves stay on the page.
    auto* main = ImGui::FindWindowByName("Tessera");
    const bool page = !vertical(dir) && root == main && (source->window != main || from.Min.y >= bodyTop);
    for (const auto& item : lastItems) {
        if (!item.focusable || item.id == source->id || item.window->RootWindowForNav != root) continue;
        if (page && item.rect.Max.y <= bodyTop) continue;
        ImRect rect = item.rect;
        if (item.window == source->window) {
            // Out of sight further along the same list is fine: it scrolls into view. Across
            // the list only what shows counts.
            const bool along = vertical(dir) ? item.window->ScrollMax.y > 0 : item.window->ScrollMax.x > 0;
            if (!along && !rect.Overlaps(item.clip)) continue;
        } else if (!rect.Overlaps(item.clip))
            continue;
        else
            rect.ClipWithFull(item.clip);
        const Box box(rect);
        if (better(dir, s, box, anyBox ? &*anyBox : nullptr)) any = &item, anyBox = box;
        if (item.window == source->window && better(dir, s, box, sameBox ? &*sameBox : nullptr))
            same = &item, sameBox = box;
        if (!vertical(dir) && std::find(lastAnchors.begin(), lastAnchors.end(), item.id) != lastAnchors.end() &&
            candidate(dir, s, box) && beyond(dir, s, box) && better(dir, s, box, anchorBox ? &*anchorBox : nullptr))
            anchor = &item, anchorBox = box;
    }
    // Into a side list from the page beside it, go to the list's chosen entry rather than
    // whichever entry is level with the focus.
    if (anchor && any && any != anchor && anchor->window == any->window && anchor->window != source->window &&
        anyBox->r > anchorBox->l && anyBox->l < anchorBox->r)
        any = anchor, anyBox = anchorBox;
    // Up and down never skip a nearer row of the same list: a control on its own at the far
    // side of a list of right-aligned rows would otherwise be passed over.
    const auto nearerRow = [&](const nav::Item* chosen, const std::optional<Box>& box, bool sameWindow) {
        if (!chosen || !vertical(dir) || !(source->window->Flags & ImGuiWindowFlags_ChildWindow)) return chosen;
        const float slack = from.GetHeight() * .5f;
        if (inBeam(dir, s, *box) && beyond(dir, s, *box)) {
            const float reach = major(dir, s, *box);
            const nav::Item* row = nullptr;
            std::optional<Box> rowBox;
            for (const auto& item : lastItems) {
                if (!item.focusable || item.id == source->id || item.window->RootWindowForNav != root) continue;
                if (sameWindow && item.window != source->window) continue;
                ImRect rect = item.rect;
                if (item.window != source->window) {
                    if (!rect.Overlaps(item.clip)) continue;
                    rect.ClipWithFull(item.clip);
                }
                const Box b(rect);
                if (!beyond(dir, s, b) || major(dir, s, b) + slack >= reach) continue;
                if (!row || major(dir, s, b) < major(dir, s, *rowBox) - slack ||
                    (std::abs(major(dir, s, b) - major(dir, s, *rowBox)) <= slack &&
                     minor(dir, s, b) < minor(dir, s, *rowBox)))
                    row = &item, rowBox = b;
            }
            if (row) return row;
        }
        return chosen;
    };
    any = nearerRow(any, anyBox, true);
    same = nearerRow(same, sameBox, true);
    // Inside a scrolling list or grid the next row comes first, even before it has been drawn.
    auto* list = source->window;
    const bool scrolls = vertical(dir) ? list->ScrollMax.y > 0 : list->ScrollMax.x > 0;
    if (scrolls && same) {
        focusItem(*same, true);
        return true;
    }
    if (scrolls && scrollable(list, dir)) {
        const float step = vertical(dir) ? source->rect.GetHeight() : source->rect.GetWidth();
        if (vertical(dir))
            ImGui::SetScrollY(list, list->Scroll.y + (dir == ImGuiDir_Up ? -step : step));
        else
            ImGui::SetScrollX(list, list->Scroll.x + (dir == ImGuiDir_Left ? -step : step));
        pendingMove = dir;
        return true;
    }
    if (!any) return true;
    focusItem(*any, true);
    return true;
}
std::string App::describe(ImGuiID id) const {
    if (!id) return "nothing";
    for (const auto& item : lastItems)
        if (item.id == id) {
            const auto name = item.label.substr(0, item.label.find("##"));
            return (name.empty() ? item.label : name) + " (" + item.window->Name + " " +
                   std::to_string(int(item.rect.Min.x)) + "," + std::to_string(int(item.rect.Min.y)) + ")";
        }
    char hex[16];
    std::snprintf(hex, sizeof(hex), "%08X", id);
    return std::string("item ") + hex + " (not drawn)";
}
void App::beginNavigation() {
    auto& g = *GImGui;
    lastItems.swap(nav::items());
    nav::items().clear();
    lastAnchors.swap(anchors);
    anchors.clear();
    defaultFocus = 0;
    const bool free = g.ActiveId == 0 && !g.DragDropActive && !g.IO.WantTextInput && !navigationPaused();
    // Repeats at ImGui's own navigation rate while held.
    const auto pressed = [](ImGuiKey key) {
        return ImGui::IsKeyPressed(key, ImGuiInputFlags(ImGuiInputFlags_Repeat) | ImGuiInputFlags_RepeatRateNavMove);
    };
    ImGuiDir dir = ImGuiDir_None;
    if (pressed(ImGuiKey_GamepadDpadUp) || pressed(ImGuiKey_UpArrow)) dir = ImGuiDir_Up;
    if (pressed(ImGuiKey_GamepadDpadDown) || pressed(ImGuiKey_DownArrow)) dir = ImGuiDir_Down;
    if (pressed(ImGuiKey_GamepadDpadLeft) || pressed(ImGuiKey_LeftArrow)) dir = ImGuiDir_Left;
    if (pressed(ImGuiKey_GamepadDpadRight) || pressed(ImGuiKey_RightArrow)) dir = ImGuiDir_Right;
    if (dir == ImGuiDir_None && pendingMove != ImGuiDir_None) {
        dir = pendingMove;
        ++pendingFrames;
    } else
        pendingFrames = 0;
    pendingMove = ImGuiDir_None;
    if (navLog) {
        static constexpr const char* names[]{"Left", "Right", "Up", "Down"};
        for (int i = 0; i < 4; ++i)
            if (const bool down = ImGui::IsKeyDown(ImGuiKey(ImGuiKey_GamepadDpadLeft + i)); down != navHeld[i]) {
                navHeld[i] = down;
                navLog(std::string("Pad ") + names[i] + (down ? " held" : " released") + " on " + describe(g.NavId));
            }
        if (dir != ImGuiDir_None && !free)
            navLog(std::string("Move ignored: ") + (g.ActiveId ? "active " + describe(g.ActiveId) + " " : "") +
                   (g.DragDropActive ? "dragging " : "") + (g.IO.WantTextInput ? "typing " : "") +
                   (navigationPaused() ? "paused" : ""));
    }
    if (!free || dir == ImGuiDir_None || pendingFrames > 30) return;
    const auto from = g.NavId;
    const bool moved = moveFocus(dir);
    if (navLog && pendingMove == ImGuiDir_None) {
        static constexpr const char* names[]{"Left", "Right", "Up", "Down"};
        navLog(std::string(names[dir]) + " from " + describe(from) + " to " +
               (g.NavId == from ? "nowhere" : describe(g.NavId)));
    }
    if (!moved) focusMissing = 2; // Nothing focused yet: start where a page begins.
}
void App::endNavigation() {
    auto& g = *GImGui;
    const auto& items = nav::items();
    auto* root = navigationRoot();
    // ImGui would move the focus by its own rules, and use Y and X for text entry and
    // window switching; the presses are left to it only while a control is in use.
    const ImGuiID owner = ImHashStr("##tessera-navigation");
    if (g.ActiveId == 0 && !g.DragDropActive && !g.IO.WantTextInput)
        for (auto key :
             {ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadDpadRight,
              ImGuiKey_UpArrow, ImGuiKey_DownArrow, ImGuiKey_LeftArrow, ImGuiKey_RightArrow, ImGuiKey_GamepadLStickUp,
              ImGuiKey_GamepadLStickDown, ImGuiKey_GamepadLStickLeft, ImGuiKey_GamepadLStickRight})
            ImGui::SetKeyOwner(key, owner);
    ImGui::SetKeyOwner(ImGuiKey_GamepadFaceUp, owner);
    ImGui::SetKeyOwner(ImGuiKey_GamepadFaceLeft, owner);
    if (!root) return;
    // With a controller something always has the focus. When the focused control goes
    // away (a new tab, a played card, a closed dialog) the page's first control takes it.
    const bool present = std::any_of(items.begin(), items.end(), [&](const nav::Item& item) {
        return item.id == g.NavId && item.focusable && item.window->RootWindowForNav == root;
    });
    if (padPrompts && g.ActiveId == 0 && !g.DragDropActive && !present)
        ++focusMissing;
    else if (present)
        focusMissing = 0;
    if (padPrompts && present && !g.NavCursorVisible && g.ActiveId == 0) ImGui::SetNavCursorVisible(true);
    if (focusMissing < 2) return;
    focusMissing = 0;
    const nav::Item* best = nullptr;
    for (const auto& item : items) {
        if (!item.focusable || item.window->RootWindowForNav != root || !item.rect.Overlaps(item.clip)) continue;
        if (item.id == defaultFocus) {
            best = &item;
            break;
        }
        // Below the title and tabs, read like a page: by rows, then left to right.
        if (root == ImGui::FindWindowByName("Tessera") && item.rect.Min.y < bodyTop) continue;
        if (!best || item.rect.Min.y < best->rect.Min.y - 8 * scale ||
            (std::abs(item.rect.Min.y - best->rect.Min.y) <= 8 * scale && item.rect.Min.x < best->rect.Min.x))
            best = &item;
    }
    if (best) {
        if (navLog) {
            const auto label = best->label.substr(0, best->label.find("##"));
            navLog("Focus on " + describe(g.NavId) + " went away; now on " + (label.empty() ? best->label : label) +
                   (best->id == defaultFocus ? " (the page's start)" : ""));
        }
        focusItem(*best, true);
    }
}
void App::padScroll() {
    if (!padPrompts || inspecting) return;
    auto& g = *GImGui;
    const auto value = [](ImGuiKey key) { return ImGui::GetKeyData(key)->AnalogValue; };
    const float y = value(ImGuiKey_GamepadRStickDown) - value(ImGuiKey_GamepadRStickUp);
    if (std::abs(y) < .01f) return;
    auto* root = navigationRoot();
    if (!root) return;
    // The list that holds the focus, or else the largest list showing.
    ImGuiWindow* list = nullptr;
    for (auto* w = g.NavWindow; w && w->RootWindowForNav == root; w = w->ParentWindow)
        if (w->ScrollMax.y > 0) {
            list = w;
            break;
        }
    if (!list)
        for (auto* w : g.Windows)
            if (w->Active && w->RootWindowForNav == root && w->ScrollMax.y > 0 &&
                (!list || w->Size.x * w->Size.y > list->Size.x * list->Size.y))
                list = w;
    if (!list) return;
    ImGui::SetScrollY(
        list, std::clamp(list->Scroll.y + y * std::abs(y) * 1400 * scale * g.IO.DeltaTime, 0.f, list->ScrollMax.y));
}
}
