#pragma once
#include "imgui/imgui.h"

namespace dkr::lab_ui {
// The launcher supplies its real modal renderer, including typography, title
// graphics and dimming. Keep the project editor independent of launcher globals.
using ModalRenderer = bool (*)(const char*, ImGuiWindowFlags, bool, const char*);
inline ModalRenderer modal_renderer = nullptr;
inline bool begin_modal(const char* name, ImGuiWindowFlags flags, const char* caption = nullptr) {
    if (!modal_renderer)
        return ImGui::BeginPopupModal(name, nullptr, flags);
    return modal_renderer(name, flags, false, caption);
}
inline bool (*draw_tab)(const char*, bool, float, float) = nullptr;
inline ImFont* title_font = nullptr;
inline bool tab(const char* text, bool active, float width, float height) {
    return draw_tab ? draw_tab(text, active, width, height) : ImGui::Button(text, {width, height});
}
inline void push(float s) {
    constexpr auto action = IM_COL32(22, 46, 60, 255);
    constexpr auto hover = IM_COL32(36, 67, 83, 255);
    constexpr auto mint = IM_COL32(52, 213, 179, 255);
    constexpr auto gold = IM_COL32(255, 193, 90, 255);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14 * s);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 9 * s);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {9 * s, 7 * s});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {7 * s, 6 * s});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {14 * s, 10 * s});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(16, 41, 55, 252));
    ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(52, 80, 94, 255));
    ImGui::PushStyleColor(ImGuiCol_Button, action);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{.10f, .50f, .46f, 1});
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4{.025f, .091f, .135f, 1});
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4{.065f, .29f, .37f, 1});
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, hover);
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4{.08f, .32f, .32f, 1});
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, hover);
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, hover);
    ImGui::PushStyleColor(ImGuiCol_CheckMark, mint);
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, mint);
    ImGui::PushStyleColor(ImGuiCol_NavHighlight, gold);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(12, 48, 70, 255));
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4{.005f, .036f, .062f, .72f});
    ImGui::PushStyleColor(ImGuiCol_Separator, IM_COL32(38, 82, 103, 255));
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(234, 243, 245, 255));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.F);
}
inline void pop() {
    ImGui::PopStyleColor(18);
    ImGui::PopStyleVar(6);
}
} // namespace dkr::lab_ui
