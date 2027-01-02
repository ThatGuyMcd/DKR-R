#pragma once

#include "../lab_ui.hpp"
#include "cmc_lab/workspace.hpp"
#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"
#include "runtime_ui.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>

namespace dkr::cmc_lab {

// Keep the editor independent of the launcher's private ImGui helpers. All
// sizes below refer to the same 1340 × 840 paddock area used by Track Lab.
class LauncherStyle {
    static constexpr ImVec4 mint{.23f, .89f, .77f, 1.f};
    static constexpr ImVec4 gold{1.f, .77f, .31f, 1.f};
    static constexpr ImVec4 ink{.05f, .14f, .2f, 1.f};
    static constexpr ImVec4 action{.07f, .235f, .315f, 1.f};
    static constexpr ImVec4 hover{.08f, .42f, .48f, 1.f};

    static float em(float n) {
        return n * ImGui::GetFontSize();
    }

    static void section(const char* text) {
        ImGui::TextColored(mint, "%s", text);
        ImGui::Separator();
    }

    static bool primary(const char* label, float width) {
        ImGui::PushStyleColor(ImGuiCol_Button, gold);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{1, .88f, .53f, 1});
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{.99f, .67f, .21f, 1});
        ImGui::PushStyleColor(ImGuiCol_Text, ink);
        const bool pressed = ImGui::Button(label, {width, ImGui::GetFrameHeight() * 1.14f});
        ImGui::PopStyleColor(4);
        return pressed;
    }

    static bool row(const char* text, bool selected, float height, float width) {
        const auto start = ImGui::GetCursorScreenPos();
        const auto inset = em(.75f);
        ImGui::PushStyleColor(ImGuiCol_Button, selected ? ImVec4{.08f, .32f, .32f, 1} : action);
        const bool pressed = ImGui::Button("##choice", {width, height});
        ImGui::PopStyleColor();
        if (!ImGui::IsItemVisible())
            return pressed;
        const auto end = ImGui::GetItemRectMax();
        auto* draw = ImGui::GetWindowDrawList();
        if (selected)
            draw->AddRectFilled({start.x, start.y + 3}, {start.x + em(.22f), end.y - 3}, ImGui::GetColorU32(mint));
        const float y = start.y + (height - em(1)) * .5f;
        const float limit = std::max(start.x + inset, end.x - em(2));
        draw->PushClipRect({start.x, start.y}, {limit, end.y}, true);
        draw->AddText({start.x + inset, y}, ImGui::GetColorU32(ImGuiCol_Text), text);
        draw->PopClipRect();
        if (ImGui::CalcTextSize(text).x > limit - start.x - inset && (ImGui::IsItemHovered() || ImGui::IsItemFocused()))
            ImGui::SetTooltip("%s", text);
        const ImVec2 mid{end.x - inset, start.y + height * .5f};
        const auto colour = ImGui::GetColorU32(selected ? gold : mint);
        if (selected) {
            draw->AddLine({mid.x - em(.61f), mid.y}, {mid.x - em(.38f), mid.y + em(.21f)}, colour, 2.f);
            draw->AddLine({mid.x - em(.38f), mid.y + em(.21f)}, {mid.x, mid.y - em(.22f)}, colour, 2.f);
        } else {
            draw->AddLine({mid.x - em(.25f), mid.y - em(.25f)}, mid, colour, 2.f);
            draw->AddLine(mid, {mid.x - em(.25f), mid.y + em(.25f)}, colour, 2.f);
        }
        return pressed;
    }

  public:
    LauncherStyle() {
        // A scrollbar depends on the previous frame's content. Including it in
        // the font scale can make a nearly full editor alternate between sizes.
        const auto size = ImGui::GetWindowSize();
        const auto padding = ImGui::GetStyle().WindowPadding;
        const float s =
            std::clamp(std::min((size.x - 2 * padding.x) / 1340.f, (size.y - 2 * padding.y) / 840.f), .68f, 1.24f);
        dkr::lab_ui::push(s);
        ImGui::BeginChild("##CmcLabArea", {}, true, ImGuiWindowFlags_NavFlattened);
        // ImGui retains the child's scale across frames. Measure its base font,
        // never the size we applied last frame, just as Track Lab does.
        ImGui::SetWindowFontScale(1.f);
        ImGui::SetWindowFontScale(std::clamp(19 * s / ImGui::GetFontSize(), .48f, 1.36f));
    }

    LauncherStyle(const LauncherStyle&) = delete;
    LauncherStyle& operator=(const LauncherStyle&) = delete;

    ~LauncherStyle() {
        ImGui::EndChild();
        dkr::lab_ui::pop();
    }

    struct ProjectChoice {
        bool refresh = false;
        std::optional<std::size_t> open;
        std::optional<std::size_t> copy;
        bool create = false;
    };

    template <class Editor> static ProjectChoice library(Editor& editor) {
        ProjectChoice choice;
        const float width = ImGui::GetContentRegionAvail().x;
        const float gap = ImGui::GetStyle().ItemSpacing.x;
        const bool stacked = width < em(43);
        const float sidebar = stacked ? 0.f : std::floor((width - gap) * .39f);
        const float list_height = stacked ? std::max(em(8), ImGui::GetContentRegionAvail().y * .34f) : 0.f;
        ImGui::BeginChild("library", {sidebar, list_height}, true, ImGuiWindowFlags_NavFlattened);
        section("Project library");
        ImGui::TextDisabled("%d saved locally", int(editor.lab.library.size()));
        if (editor.lab.library.empty())
            ImGui::TextWrapped(
                "New here? Choose Starting Bananas, create the project and open Blocks to see how a race starts.");
        for (std::size_t i = 0; i < editor.lab.library.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            const auto id = path_string(editor.lab.library[i].stem());
            const float available = ImGui::GetContentRegionAvail().x;
            const float copy_width = ImGui::CalcTextSize("Copy draft").x + em(1.6f);
            const bool paired = available > copy_width + gap + em(8);
            const float height = ImGui::GetFrameHeight() * 1.24f;
            if (row(id.c_str(), false, height, paired ? available - copy_width - gap : available))
                choice.open = i;
            if (paired)
                ImGui::SameLine(0, gap);
            if (ImGui::Button("Copy draft", {paired ? copy_width : -1.f, height}))
                choice.copy = i;
            ImGui::PopID();
        }
        choice.refresh = ImGui::Button("Refresh list", {-1, 0});
        ImGui::EndChild();
        if (!stacked)
            ImGui::SameLine(0, gap);

        ImGui::BeginChild("starters", {}, true, ImGuiWindowFlags_NavFlattened);
        section("1. Name your mod");
        const auto input = [&](const char* id, const char* label, auto& buffer) {
            ImGui::PushID(id);
            ImGui::TextUnformatted(label);
            const float pad_width =
                ImGui::CalcTextSize("Type with controller").x + ImGui::GetStyle().FramePadding.x * 2;
            const bool beside = ImGui::GetContentRegionAvail().x > pad_width + gap + em(11);
            ImGui::SetNextItemWidth(beside ? ImGui::GetContentRegionAvail().x - pad_width - gap : -1.f);
            ImGui::InputText("##value", buffer, sizeof(buffer));
            if (beside)
                ImGui::SameLine(0, gap);
            editor.type_text(label, buffer, sizeof(buffer));
            ImGui::PopID();
        };
        input("name", "Project name", editor.title);
        input("key", "Unique mod ID (example: banana_boost)", editor.key);
        ImGui::Spacing();
        section("2. Choose a starter   /   SDK 2.2");
        ImGui::Checkbox("Show C source projects (edit main.c)", &editor.show_examples);
        const auto height = ImGui::GetFrameHeight();
        const float pick_height = std::max(height * 2.6f, ImGui::GetContentRegionAvail().y - height * 1.14f -
                                                              ImGui::GetStyle().ItemSpacing.y);
        ImGui::BeginChild("##templates", {0, pick_height}, false, ImGuiWindowFlags_NavFlattened);
        const float panel_width = ImGui::GetContentRegionAvail().x;
        const int columns = panel_width >= em(30) ? 2 : 1;
        const float cell = std::floor((panel_width - gap * (columns - 1)) / columns);
        int slot = 0;
        auto pick = [&](std::size_t index, std::string name, const char* example) {
            const bool code = name.starts_with("SDK source");
            const bool billboard = code && name.find("billboard plus plus") != std::string::npos;
            if (code && !billboard && !editor.show_examples && editor.sample != index)
                return;
            const auto separator = name.find("   /   SDK");
            if (separator != std::string::npos)
                name.resize(separator);
            if (billboard)
                name = "Billboard++";
            if (slot++ % columns)
                ImGui::SameLine(0, gap);
            ImGui::PushID(static_cast<int>(index));
            const bool selected = editor.sample == index;
            const auto origin = ImGui::GetCursorScreenPos();
            const float card_height = em(5.4f);
            ImGui::PushStyleColor(ImGuiCol_Button, selected ? ImVec4{.055f, .335f, .34f, 1} : action);
            if (ImGui::Button("##template", {cell, card_height}))
                editor.sample = index;
            ImGui::PopStyleColor();
            const auto end = ImGui::GetItemRectMax();
            const auto accent = ImGui::GetColorU32(selected ? gold : mint);
            auto* draw = ImGui::GetWindowDrawList();
            draw->PushClipRect(origin, end, true);
            draw->AddRectFilled({origin.x, origin.y + 3}, {origin.x + em(.22f), end.y - 3}, accent);
            const float inset = em(.76f);
            const auto line = [&](float row, ImU32 colour, const char* text) {
                const ImVec2 at{origin.x + inset, origin.y + em(row)};
                draw->AddText(ImGui::GetFont(), em(1), at, colour, text, nullptr, cell - 2 * inset);
            };
            line(.55f, accent, selected ? "SELECTED" : code ? "SOURCE" : index ? "TEMPLATE" : "EMPTY");
            line(1.94f, ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
            if (!code || billboard)
                line(3.27f, IM_COL32(193, 222, 228, 255), billboard ? "Source / Offline Modern only" : example);
            draw->PopClipRect();
            if (ImGui::IsItemHovered() || ImGui::IsItemFocused())
                ImGui::SetTooltip("%s", name.c_str());
            ImGui::PopID();
        };
        auto bananas = std::find_if(editor.lab.starters.begin(), editor.lab.starters.end(),
                                    [](const auto& item) { return item.second.starts_with("Starting Bananas"); });
        if (bananas != editor.lab.starters.end())
            pick(1 + static_cast<std::size_t>(bananas - editor.lab.starters.begin()), bananas->second,
                 "Set the starting banana count.");
        const auto artwork = std::find_if(editor.lab.starters.begin(), editor.lab.starters.end(), [](const auto& item) {
            return item.second.starts_with("SDK source") &&
                   item.second.find("billboard plus plus") != std::string::npos;
        });
        if (artwork != editor.lab.starters.end())
            pick(1 + static_cast<std::size_t>(artwork - editor.lab.starters.begin()), artwork->second, "");
        pick(0, "Start from scratch   /   SDK 2.2", "Build your own graph.");
        for (std::size_t i = 0; i < editor.lab.starters.size(); ++i) {
            const auto& name = editor.lab.starters[i].second;
            const char* hint = "Start with working blocks.";
            if (editor.lab.starters.begin() + i == bananas || editor.lab.starters.begin() + i == artwork)
                continue;
            if (name.starts_with("HUD Text"))
                hint = "Show text during a race.";
            else if (name.starts_with("Racer Tuning"))
                hint = "Adjust how racers handle.";
            else if (name.starts_with("Analogue"))
                hint = "Try variable throttle input.";
            else if (name.starts_with("Race Practice"))
                hint = "Explore race practice controls.";
            else if (name.starts_with("Blank Project"))
                hint = "Start with a clean graph.";
            pick(i + 1, name, hint);
        }
        ImGui::EndChild();
        choice.create = primary("3. Create project", -1);
        ImGui::EndChild();
        return choice;
    }

    struct Heading {
        bool save = false;
        bool back = false;
    };

    static bool back_pressed() {
        return !dkr::runtime::ui::text_keyboard_open() && !ImGui::GetIO().WantTextInput && !ImGui::IsAnyItemActive() &&
               (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false));
    }

    static Heading heading(bool active, const std::string& project, bool dirty) {
        Heading result;
        const char* back = active ? "Close project" : "Back to launcher";
        const float gap = ImGui::GetStyle().ItemSpacing.x;
        const float width = ImGui::GetContentRegionAvail().x;
        const float back_width = ImGui::CalcTextSize(back).x + em(2);
        const float save_width = active ? ImGui::CalcTextSize("Save").x + em(2) + gap : 0;
        const auto pos = ImGui::GetCursorScreenPos();
        const float height = ImGui::GetFrameHeight() * 1.14f;
        auto* draw = ImGui::GetWindowDrawList();
        const float mark = em(1.44f);
        const auto font = dkr::lab_ui::title_font ? dkr::lab_ui::title_font : ImGui::GetFont();
        const float name_width = font->CalcTextSizeA(mark, 10000.f, 0.f, "CMC LAB").x;
        draw->AddText(font, mark, {pos.x, pos.y + (height - mark) * .5f}, ImGui::GetColorU32(gold), "CMC LAB");
        const float start = name_width + em(1.3f);
        const float right = width - back_width - save_width;
        const bool separate = active && right < start + em(13);
        if (!active || separate)
            ImGui::Dummy({name_width, height});
        else {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + start);
            const float label_space = right - start - gap;
            const char* state = dirty ? "Unsaved" : "Saved";
            const float state_width = ImGui::CalcTextSize(state).x;
            draw->AddLine({pos.x + start - em(.65f), pos.y + 3}, {pos.x + start - em(.65f), pos.y + height - 3},
                          ImGui::GetColorU32(ImGuiCol_Border), 2);
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(dirty ? gold : mint, "%s", state);
            ImGui::SameLine();
            const float available = std::max(1.f, label_space - state_width - gap);
            const auto at = ImGui::GetCursorScreenPos();
            draw->PushClipRect(at, {at.x + available, at.y + height}, true);
            draw->AddText({at.x, at.y + (height - em(1)) * .5f}, ImGui::GetColorU32(ImGuiCol_Text), project.c_str());
            draw->PopClipRect();
            ImGui::Dummy({available, height});
            if (ImGui::IsItemHovered() && ImGui::CalcTextSize(project.c_str()).x > available)
                ImGui::SetTooltip("%s", project.c_str());
        }
        if (right > name_width + gap)
            ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - back_width - save_width);
        if (active) {
            result.save = primary("Save", save_width - gap);
            ImGui::SameLine();
        }
        result.back = ImGui::Button(back, {back_width, height}) || back_pressed();
        if (separate) {
            ImGui::TextColored(dirty ? gold : mint, "%s", dirty ? "Unsaved" : "Saved");
            ImGui::SameLine();
            ImGui::TextWrapped("%s", project.c_str());
        }
        ImGui::Separator();
        return result;
    }

    template <std::size_t N> static int tabs(const char* const (&pages)[N], int current) {
        const auto resume = ImGui::GetID("##return-to-page");
        const bool restore = ImGui::GetStateStorage()->GetBool(resume);
        if (restore)
            ImGui::GetStateStorage()->SetBool(resume, false);
        const float gap = ImGui::GetStyle().ItemSpacing.x;
        float minimum = 0;
        for (std::size_t i = 1; i < N; ++i)
            minimum = std::max(minimum, ImGui::CalcTextSize(pages[i]).x + em(1.8f));
        const float width = ImGui::GetContentRegionAvail().x;
        const int columns = std::max(1, std::min(int(N) - 1, int((width + gap) / (minimum + gap))));
        const float cell = std::floor((width + gap) / columns - gap);
        for (int i = 1; i < int(N); ++i) {
            if ((i - 1) % columns)
                ImGui::SameLine();
            const bool selected = i == current;
            if (selected && restore)
                ImGui::SetKeyboardFocusHere();
            if (dkr::lab_ui::tab(pages[i], selected, cell, ImGui::GetFrameHeight() * 1.16f))
                current = i;
        }
        return current;
    }

    enum class Choice { None, Keep, Save, Discard };

    static Choice unsaved() {
        auto* parent = ImGui::GetStateStorage();
        const auto resume = ImGui::GetID("##return-to-page");
        constexpr const char* prompt = "Keep unsaved changes?###cmc-unsaved";
        if (!ImGui::IsPopupOpen(prompt))
            ImGui::OpenPopup(prompt);
        const auto* view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
        ImGui::SetNextWindowSize({std::min(em(37), view->WorkSize.x - 32.f), 0});
        Choice choice = Choice::None;
        if (dkr::lab_ui::begin_modal(prompt, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
            ImGui::TextWrapped("Save your work before closing this project?");
            ImGui::Separator();
            const bool opening = ImGui::IsWindowAppearing();
            // Back may be the first controller input after using the mouse.
            // Dear ImGui otherwise leaves the first Confirm press invisible.
            if (opening) {
                ImGui::GetCurrentContext()->NavDisableHighlight = false;
                ImGui::SetKeyboardFocusHere();
            }
            if (ImGui::Button("Keep editing", {-1, 0}) || back_pressed())
                choice = Choice::Keep;
            ImGui::SetItemDefaultFocus();
            if (ImGui::Button("Save and close", {-1, 0}))
                choice = Choice::Save;
            if (ImGui::Button("Discard changes", {-1, 0}))
                choice = Choice::Discard;
            if (opening)
                choice = Choice::None;
            if (choice == Choice::Keep)
                parent->SetBool(resume, true);
            if (choice != Choice::None)
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        return choice;
    }
};

} // namespace dkr::cmc_lab
