#pragma once

#include "../lab_ui.hpp"
#include "included_session.hpp"
#include "imgui/imgui.h"
#include <optional>
#include <utility>

namespace dkr::runtime::custom_tracks {
// Draw at the same launcher ID scope each frame. Only pass the inspection
// result for the currently selected offline course. Cancel on route changes.
class IncludedConsent {
  public:
    enum class Result { Idle, Pending, Cancelled, Approved };

    void open(CourseReview review, std::string revision) {
        cancel();
        std::set<std::string> distinct;
        if (review.codes.empty() || review.codes.size() > dkr::track_lab::included::MaxCodes || review.id.empty() ||
            revision.empty())
            return;
        for (const auto& code : review.codes)
            if (code.digest.size() != 64 || !distinct.insert(code.digest).second)
                return;
        pending.emplace(CourseConsent{std::move(review), std::move(revision), {}});
        opening = true;
    }

    bool active() const {
        return pending.has_value();
    }
    void cancel() {
        pending.reset();
        approved.reset();
        opening = acknowledged = false;
    }
    std::optional<CourseConsent> take() {
        return std::exchange(approved, std::nullopt);
    }

    Result draw() {
        constexpr auto title = "Review included Magic Codes###track-included-consent";
        if (!pending && !ImGui::IsPopupOpen(title))
            return Result::Idle;
        const bool first = std::exchange(opening, false);
        if (first)
            ImGui::OpenPopup(title);
        const auto* vp = ImGui::GetMainViewport();
        const float unit = ImGui::GetFontSize();
        const float width = std::min(43.F * unit, vp->WorkSize.x * .94F);
        const float height = std::min(34.F * unit, vp->WorkSize.y * .93F);
        ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, {.5F, .5F});
        ImGui::SetNextWindowSize({width, height}, ImGuiCond_Always);
        if (!dkr::lab_ui::begin_modal(title, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                                 ImGuiWindowFlags_NoSavedSettings)) {
            if (ImGui::IsPopupOpen(title))
                return Result::Pending;
            cancel();
            return Result::Cancelled;
        }
        const bool back =
            ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
        Result result = Result::Pending;
        if (!pending || back) {
            result = Result::Cancelled;
        } else {
            const auto& shown = pending->shown;
            const float button = ImGui::GetFrameHeight() + .5F * unit;
            const float gap = ImGui::GetStyle().ItemSpacing.y;
            const bool stack = ImGui::GetContentRegionAvail().x < 22.F * unit;
            const float footer = (stack ? 2.F : 1.F) * (button + gap);
            if (first)
                ImGui::SetNextWindowScroll({0, 0});
            if (ImGui::BeginChild("##included-review", {0, -footer}, ImGuiChildFlags_Border,
                                  ImGuiWindowFlags_NavFlattened)) {
                ImGui::TextWrapped("Course %s (%s)", shown.id.c_str(), pending->revision.c_str());
                ImGui::TextWrapped("This is executable mod code. It can change gameplay and game memory. "
                                   "Only approve code from an author you trust.");
                ImGui::TextWrapped("Course ZIP SHA-256  %s", shown.archive_digest.c_str());
                for (const auto& code : shown.codes) {
                    ImGui::Separator();
                    ImGui::PushID(code.digest.c_str());
                    ImGui::TextWrapped("%s  v%s  (API %u)", code.id.c_str(), code.version.c_str(), code.api);
                    ImGui::TextWrapped("SHA-256  %s", code.digest.c_str());
                    const auto settings = "Settings  " + code.settings.dump(-1, ' ', true);
                    ImGui::PushTextWrapPos(0.F);
                    ImGui::TextUnformatted(settings.data(), settings.data() + settings.size());
                    ImGui::PopTextWrapPos();
                    bool trust = pending->accepted_digests.contains(code.digest);
                    if (ImGui::Checkbox("I trust this code", &trust)) {
                        acknowledged = false;
                        if (trust)
                            pending->accepted_digests.insert(code.digest);
                        else
                            pending->accepted_digests.erase(code.digest);
                    }
                    ImGui::PopID();
                }
                ImGui::Separator();
                ImGui::TextWrapped("Your usual Magic Codes will be restored when you leave this race.");
                ImGui::BeginDisabled(!all_checked());
                ImGui::Checkbox("One offline race only", &acknowledged);
                ImGui::EndDisabled();
            }
            ImGui::EndChild();
            const float space = ImGui::GetContentRegionAvail().x;
            const float half = (space - ImGui::GetStyle().ItemSpacing.x) * .5F;
            const ImVec2 size{stack ? space : half, button};
            if (first)
                ImGui::SetKeyboardFocusHere();
            if (ImGui::Button("Cancel", size))
                result = Result::Cancelled;
            if (first)
                ImGui::SetItemDefaultFocus();
            if (!stack)
                ImGui::SameLine();
            const bool allow = !first && all_checked() && acknowledged && result == Result::Pending;
            ImGui::BeginDisabled(!allow);
            if (ImGui::Button("Approve and race", size) && allow)
                result = Result::Approved;
            ImGui::EndDisabled();
        }
        if (result != Result::Pending) {
            ImGui::CloseCurrentPopup();
            if (result == Result::Approved) {
                approved = std::move(pending);
                pending.reset();
                acknowledged = false;
            } else {
                cancel();
            }
        }
        ImGui::EndPopup();
        return result;
    }

  private:
    bool all_checked() const {
        return pending->accepted_digests.size() == pending->shown.codes.size();
    }
    std::optional<CourseConsent> pending, approved;
    bool opening = false, acknowledged = false;
};
} // namespace dkr::runtime::custom_tracks
