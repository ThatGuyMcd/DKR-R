#pragma once

#ifndef IMGUI_VERSION
#include "imgui.h"
#endif

#include <string_view>

namespace dkr::runtime::ui {

// The Launcher and Overlay shells draw their own edges and use zero window
// padding. Give separate dialogs a surface of their own at Begin time.
class ScopedDialogStyle {
  public:
    explicit ScopedDialogStyle(ImVec2 padding = {18.0F, 14.0F}, float rounding = 16.0F) {
        constexpr ImVec4 surface{0.047F, 0.188F, 0.275F, 1.0F};
        constexpr ImVec4 title = surface;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, padding);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, rounding);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, rounding);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0F);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 1.0F);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, surface);
        ImGui::PushStyleColor(ImGuiCol_PopupBg, surface);
        ImGui::PushStyleColor(ImGuiCol_TitleBg, title);
        ImGui::PushStyleColor(ImGuiCol_TitleBgActive, title);
        ImGui::PushStyleColor(ImGuiCol_TitleBgCollapsed, title);
        ImGui::PushStyleColor(ImGuiCol_Border, {0.208F, 0.459F, 0.541F, 1.0F});
    }

    ~ScopedDialogStyle() {
        ImGui::PopStyleColor(6);
        ImGui::PopStyleVar(5);
    }

    ScopedDialogStyle(const ScopedDialogStyle&) = delete;
    ScopedDialogStyle& operator=(const ScopedDialogStyle&) = delete;
};

// Editor prompts can also run without the launcher's font atlas. Draw the
// frame with the active font and keep their popup IDs and input scopes intact.
inline bool editor_prompt(std::string_view name) {
    return name == "HUD changes" || name == "Use global size everywhere?" || name == "Copy this group?" ||
           name == "Reset this group?" || name == "Reset this scenario?" || name == "Delete this preset?" ||
           name == "Replace saved preset?" || name == "Reset HUD settings?" || name == "Take camera ownership" ||
           name == "Confirm action" || name == "Confirm console action" || name == "Play recorded commands" ||
           name == "Tools shortcut settings";
}

inline void editor_heading(const char* name) {
    const auto p = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    if (width >= ImGui::CalcTextSize(name).x + 66.F) {
        auto* draw = ImGui::GetWindowDrawList();
        for (int i = 0; i < 8; ++i) {
            const float x = p.x + width - 48.F + i * 6.F;
            const float y = p.y + ImGui::GetFontSize() * .5F - (i % 2 ? 6.F : 0.F);
            draw->AddRectFilled({x, y}, {x + 6.F, y + 6.F}, IM_COL32(255, 190, 73, 255));
        }
    }
    ImGui::TextColored({1.F, .94F, .76F, 1.F}, "%s", name);
    ImGui::Spacing();
}

inline bool begin_dialog_modal(const char* name, bool* open, ImGuiWindowFlags flags, ImVec2 padding = {18.0F, 14.0F}) {
    if (!ImGui::IsPopupOpen(name))
        return ImGui::BeginPopupModal(name, open, flags);
    if (!open && editor_prompt(name)) {
        const auto* vp = ImGui::GetMainViewport();
        const float w = vp->WorkSize.x > 664.F ? 640.F : vp->WorkSize.x > 24.F ? vp->WorkSize.x - 24.F : 1.F;
        ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, {.5F, .5F});
        ImGui::SetNextWindowSizeConstraints({w, 0.F}, {w, vp->WorkSize.y - 24.F});
        const ScopedDialogStyle compact({26.F, 24.F});
        if (!ImGui::BeginPopupModal(name, nullptr,
                                    flags | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                                        ImGuiWindowFlags_NoSavedSettings))
            return false;
        editor_heading(name);
        return true;
    }
    const ScopedDialogStyle style(padding);
    return ImGui::BeginPopupModal(name, open, flags);
}

inline bool begin_dialog_window(const char* name, bool* open, ImGuiWindowFlags flags) {
    const ScopedDialogStyle style;
    return ImGui::Begin(name, open, flags);
}

inline bool begin_dialog_popup(const char* name, ImGuiWindowFlags flags = 0) {
    if (!ImGui::IsPopupOpen(name))
        return ImGui::BeginPopup(name, flags);
    const ScopedDialogStyle style({14.0F, 12.0F}, 12.0F);
    return ImGui::BeginPopup(name, flags);
}

inline bool begin_dialog_tooltip() {
    const ScopedDialogStyle style({12.0F, 8.0F}, 10.0F);
    return ImGui::BeginTooltip();
}

} // namespace dkr::runtime::ui
