#include "NavItems.h"

namespace preview::nav {
std::vector<Item>& items() {
    static std::vector<Item> list;
    return list;
}
}
void ImGuiTestEngineHook_ItemAdd(ImGuiContext* ctx, ImGuiID id, const ImRect& rect, const ImGuiLastItemData* data) {
    using namespace preview::nav;
    if (!id || !ctx->CurrentWindow) return;
    auto* window = ctx->CurrentWindow;
    const bool focusable = data && !(data->ItemFlags & (ImGuiItemFlags_NoNav | ImGuiItemFlags_Disabled)) &&
                           !(window->Flags & ImGuiWindowFlags_NoNavInputs) &&
                           window->DC.NavLayerCurrent == ImGuiNavLayer_Main;
    items().push_back({id, rect, window->ClipRect, window, ctx->CurrentFocusScopeId, focusable});
    if (addObserver) addObserver(ctx, id, rect, data);
}
void ImGuiTestEngineHook_ItemInfo(ImGuiContext*, ImGuiID id, const char* label, ImGuiItemStatusFlags) {
    using namespace preview::nav;
    if (trace && label && !items().empty() && items().back().id == id) items().back().label = label;
    if (labelObserver) labelObserver(id, label);
}
void ImGuiTestEngineHook_Log(ImGuiContext*, const char*, ...) {}
const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*, ImGuiID) { return ""; }
