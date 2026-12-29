#pragma once

#include <string>
#include <string_view>

namespace dkr::runtime::ui {
// Submit at the control and paint once after the last popup. The text may come
// from a temporary translation, an import path or a live download.
struct Tooltip {
    ImGuiContext* context = nullptr;
    int frame = -1;
    int popup_depth = 0;
    ImGuiID target = 0;
    ImVec2 min{}, max{};
    std::string text;
    double since = 0;
    bool dismissed = false;
    bool pointer = false;
};

inline thread_local Tooltip tooltip;

inline bool tooltip_target() {
    return ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) ||
           (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
}

inline void show_tooltip(std::string_view text, ImVec2 lo, ImVec2 hi) {
    auto& tip = tooltip;
    auto* context = ImGui::GetCurrentContext();
    const int frame = ImGui::GetFrameCount();
    const bool active = ImGui::IsItemActive();
    const bool pointer = ImGui::IsWindowHovered() && (ImGui::IsMouseHoveringRect(lo, hi) ||
                                                       (lo.x == hi.x && lo.y == hi.y));
    if (text.empty() || (tip.frame == frame && tip.context == context && tip.pointer && !pointer))
        return;
    const ImGuiID id =
        ImGui::GetItemID() ? ImGui::GetItemID() : ImHashStr(text.data(), text.size(), ImGui::GetCurrentWindow()->ID);
    const int depth = context->BeginPopupStack.Size;
    if (tip.context != context || tip.frame < frame - 1 || tip.frame > frame || tip.target != id ||
        tip.popup_depth != depth) {
        tip.since = ImGui::GetTime();
        tip.dismissed = false;
    }
    tip.context = context;
    tip.frame = frame;
    tip.target = id;
    tip.min = lo;
    tip.max = hi;
    tip.text.assign(text);
    tip.popup_depth = depth;
    tip.pointer = pointer;
    if (active)
        tip.since = ImGui::GetTime() - 1.0; // Live seek feedback follows the drag.
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        tip.dismissed = true;
}

inline void show_tooltip(std::string_view text) {
    ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
    // Custom-drawn badges and connection labels have no item of their own.
    if (!ImGui::IsMouseHoveringRect(lo, hi) && !ImGui::IsItemFocused() && !ImGui::IsItemActive() &&
        ImGui::IsMousePosValid())
        lo = hi = ImGui::GetMousePos();
    show_tooltip(text, lo, hi);
}
} // namespace dkr::runtime::ui
