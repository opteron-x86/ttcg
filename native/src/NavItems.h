#pragma once
#include <imgui_internal.h>
#include <functional>
#include <string>
#include <vector>

// Every item ImGui submits, recorded through its item hook so the interface can choose
// where the D-pad goes itself. Built into each copy of ImGui with IMGUI_ENABLE_TEST_ENGINE.
namespace preview::nav {
struct Item {
    ImGuiID id = 0;
    ImRect rect, clip; // In screen space; `clip` is the part of the window that shows.
    ImGuiWindow* window = nullptr;
    ImGuiID focusScope = 0;
    bool focusable = false; // Reachable by navigation: not disabled, not NoNav.
    std::string label;      // Only kept while `trace` is set.
};
// The items of the frame being drawn, in submission order.
std::vector<Item>& items();
// Keep each item's label, for a log of where the focus goes.
inline bool trace = false;
// Tests watch items and labels as they are submitted.
inline std::function<void(ImGuiContext*, ImGuiID, const ImRect&, const ImGuiLastItemData*)> addObserver;
inline std::function<void(ImGuiID, const char*)> labelObserver;
}
