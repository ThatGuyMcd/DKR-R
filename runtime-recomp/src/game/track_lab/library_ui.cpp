#include "../lab_ui.hpp"
#include "track_lab/library_ui.hpp"
#include "track_lab/project.hpp"
#include "mod_store/mod_store.hpp"
#include "imgui/imgui.h"
#include "updates/update_core.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <set>

namespace dkr::track_lab {
namespace {
using namespace dkr::store;
namespace ui = ImGui;
constexpr ImVec4 gold{1, .79f, .36f, 1}, mint{.40f, .91f, .78f, 1}, soft{.73f, .84f, .90f, 1};
enum class View { Listing, Confirm, Mine, Review };
struct Form {
    std::string owner, project, listing, selected, receipt, revision_of, warning;
    std::uint64_t session{};
    std::filesystem::path zip;
    std::array<char, 101> title{}, credits{};
    std::array<char, 512> contributors{};
    std::array<char, 1001> description{};
    std::array<char, 513> requirements{}, message{};
    std::array<char, 33> version{};
    std::array<bool, 3> checks{};
    View page{};
    bool consent{}, publish_confirm{}, capitals{};
    std::string keyboard;
    int image_index{};
    std::set<std::string> inspected;
    Json base;
};
struct Test {
    std::string request, owner, digest;
    std::uint64_t session{}, revision{};
    std::filesystem::path file;
    bool ran{};
};
Form form;
Test trial;
template <size_t N> void set(std::array<char, N>& field, const std::string& str) {
    const auto n = std::min(str.size(), N - 1);
    auto count = n;
    while (count && count < str.size() && (static_cast<unsigned char>(str[count]) & 0xC0) == 0x80)
        --count;
    std::copy_n(str.data(), count, field.data());
    field[count] = '\0';
}
void banner(ImVec4 color, const std::string& str) {
    ui::PushStyleColor(ImGuiCol_Text, color);
    ui::TextWrapped("%s", str.c_str());
    ui::PopStyleColor();
}
bool button(const char* label, bool primary = false, bool enabled = true) {
    ui::BeginDisabled(!enabled);
    if (primary) {
        ui::PushStyleColor(ImGuiCol_Button, gold);
        ui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{1, .88f, .53f, 1});
        ui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{.99f, .67f, .21f, 1});
        ui::PushStyleColor(ImGuiCol_Text, ImVec4{.05f, .14f, .20f, 1});
    }
    bool pressed = ui::Button(label, {-1, ui::GetFrameHeight() * 1.14f});
    if (primary)
        ui::PopStyleColor(4);
    ui::EndDisabled();
    return pressed;
}
template <size_t N> void field(const char* name, std::array<char, N>& buf, bool large = false) {
    ui::PushID(name);
    ui::TextUnformatted(name);
    ui::SetNextItemWidth(std::max(35.f, ui::GetContentRegionAvail().x - ui::CalcTextSize("Keys").x -
                                            ui::GetStyle().FramePadding.x * 2 - ui::GetStyle().ItemSpacing.x));
    if (large)
        ui::InputTextMultiline("##edit", buf.data(), N, {0, ui::GetFrameHeight() * 2.35f});
    else
        ui::InputText("##edit", buf.data(), N);
    ui::SameLine();
    if (ui::Button("Keys")) {
        form.keyboard = buf.data();
        ui::OpenPopup("letters");
    }
    if (ui::IsPopupOpen("letters")) {
        const auto size = ui::GetMainViewport()->WorkSize;
        ui::SetNextWindowSize({std::min(size.x * .92F, 590.F), std::min(size.y * .88F, 440.F)}, ImGuiCond_Appearing);
    }
    if (dkr::lab_ui::begin_modal("letters", ImGuiWindowFlags_NoSavedSettings, "Keyboard")) {
        ui::TextUnformatted(name);
        ui::PushTextWrapPos(ui::GetCursorPosX() + ui::GetFontSize() * 21);
        ui::TextUnformatted(form.keyboard.c_str());
        ui::PopTextWrapPos();
        const std::string chars =
            form.capitals ? "1234567890QWERTYUIOPASDFGHJKL-ZXCVBNM_.," : "1234567890qwertyuiopasdfghjkl-zxcvbnm_.,";
        const float key_width =
            std::max(1.F, (ui::GetContentRegionAvail().x - 9.F * ui::GetStyle().ItemSpacing.x) / 10.F);
        for (size_t i = 0; i < chars.size(); ++i) {
            if (i % 10 != 0)
                ui::SameLine();
            char key[] = {chars[i], 0};
            if (ui::Button(key, {key_width, 0}) && form.keyboard.size() + 1 < N)
                form.keyboard += key;
        }
        if (ui::Button("Aa"))
            form.capitals = !form.capitals;
        ui::SameLine();
        if (ui::Button("Space") && form.keyboard.size() + 1 < N)
            form.keyboard += " ";
        ui::SameLine();
        if (ui::Button("Backspace") && !form.keyboard.empty()) {
            auto i = form.keyboard.size() - 1;
            while (i && (static_cast<unsigned char>(form.keyboard[i]) & 0xC0) == 0x80)
                --i;
            form.keyboard.resize(i);
        }
        if (ui::Button("Clear"))
            form.keyboard.clear();
        ui::SameLine();
        if (ui::Button("Cancel") || ui::IsKeyPressed(ImGuiKey_Escape, false) ||
            ui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))
            ui::CloseCurrentPopup();
        ui::SameLine();
        if (ui::Button("Done")) {
            set(buf, form.keyboard);
            ui::CloseCurrentPopup();
        }
        ui::EndPopup();
    }
    ui::PopID();
}
void choose(View v) {
    form.page = v;
    form.selected.clear();
    form.consent = false;
    form.publish_confirm = false;
    form.message.fill(0);
    form.checks.fill(false);
    form.image_index = 0;
    form.inspected.clear();
    form.warning.clear();
}
std::string target(const Snapshot& s) {
    for (const auto& item : *s.items)
        if (!form.listing.empty() && text(item, "id") == form.listing)
            return text(item, "title");
    return form.listing.empty() ? "New listing" : "Unavailable listing";
}
Json listing(const Project& p) {
    Json value{{"title", form.title.data()},
               {"description", form.description.data()},
               {"credits", form.credits.data()},
               {"requirements", form.requirements.data()},
               {"version", form.version.data()},
               {"permission", form.consent},
               {"trackId", p.id},
               {"mode", p.mode}};
    if (!form.listing.empty())
        value["listingId"] = form.listing;
    std::string contributors = form.contributors.data();
    value["contributors"] = Json::array();
    for (size_t at = contributors.find_first_not_of(" ,"); at != std::string::npos;) {
        auto next = contributors.find_first_of(" ,", at);
        value["contributors"].push_back(contributors.substr(at, next - at));
        if (next == std::string::npos)
            break;
        at = contributors.find_first_not_of(" ,", next);
    }
    if (!form.revision_of.empty()) {
        value["requestId"] = form.revision_of;
        value["revision"] = form.base.at("revision");
        value["sha256"] = form.base.at("sha256");
    }
    return value;
}
void course_card(const Project& p) {
    // The cover uses the draft's actual centreline in plan view.
    auto* draw = ui::GetWindowDrawList();
    const ImVec2 pos = ui::GetCursorScreenPos();
    const float w = ui::GetContentRegionAvail().x, h = ui::GetFontSize() * 4.7f;
    if (w < 160.f)
        return;
    const ImVec2 end{pos.x + w, pos.y + h};
    ui::Dummy({w, h});
    if (!ui::IsItemVisible())
        return;
    draw->AddRectFilledMultiColor(pos, end, IM_COL32(12, 60, 75, 255), IM_COL32(7, 113, 160, 255),
                                  IM_COL32(23, 68, 86, 255), IM_COL32(12, 34, 54, 255));
    draw->PushClipRect(pos, end, true);
    for (float i = 0; i < 1.02f; i += .25f) {
        draw->AddLine({pos.x + i * w, pos.y}, {pos.x + i * w - .12f * w, end.y}, IM_COL32(79, 157, 178, 62));
        draw->AddLine({pos.x, pos.y + i * h}, {end.x, pos.y + i * h}, IM_COL32(79, 157, 178, 62));
    }
    if (p.samples.size() > 2) {
        const float mapWidth = w * .36f;
        auto lo = p.samples.front().pos, hi = lo;
        for (const auto& pt : p.samples) {
            lo.x = std::min(lo.x, pt.pos.x);
            lo.z = std::min(lo.z, pt.pos.z);
            hi.x = std::max(hi.x, pt.pos.x);
            hi.z = std::max(hi.z, pt.pos.z);
        }
        float scale = std::min((mapWidth - 12) / std::max(hi.x - lo.x, 1.f), (h - 21) / std::max(hi.z - lo.z, 1.f));
        std::vector<ImVec2> road;
        auto stride = std::max(size_t(1), p.samples.size() / 160);
        for (size_t i = 0; i < p.samples.size(); i += stride) {
            auto pt = p.samples[i].pos;
            road.emplace_back(end.x - .5f * mapWidth + (pt.x - .5f * (hi.x + lo.x)) * scale,
                              pos.y + .5f * h + (pt.z - .5f * (hi.z + lo.z)) * scale);
        }
        draw->AddPolyline(road.data(), int(road.size()), IM_COL32(4, 34, 52, 255), ImDrawFlags_Closed, 7.f);
        draw->AddPolyline(road.data(), int(road.size()), IM_COL32(140, 240, 220, 255), ImDrawFlags_Closed, 3.f);
        draw->AddCircleFilled(road.front(), 5.f, IM_COL32(255, 182, 66, 255));
    }
    draw->PushClipRect(pos, {pos.x + w * .64f, end.y}, true);
    std::string detail = p.mode == "race"      ? "RACE   /   " + std::to_string(p.laps) + " LAPS"
                         : p.mode == "eggs"    ? "EGG COLLECTION"
                         : p.mode == "bananas" ? "BANANA BANKING"
                                               : "BATTLE";
    draw->AddText({pos.x + 13, pos.y + h * .15f}, IM_COL32(254, 211, 111, 255), detail.c_str());
    draw->AddText(ui::GetFont(), ui::GetFontSize() * 1.38f, {pos.x + 12, pos.y + h * .46f}, IM_COL32_WHITE,
                  p.name.c_str());
    draw->PopClipRect();
    draw->PopClipRect();
}
void show_artwork(const std::vector<laboratory::Artwork>& pages) {
    using Art = laboratory::Artwork;
    const auto count = int(pages.size());
    if (count == 0)
        return;
    form.image_index = std::clamp(form.image_index, 0, count - 1);
    if (ui::Button("< Previous"))
        form.image_index = (form.image_index + count - 1) % count;
    ui::SameLine();
    if (ui::Button("Next >"))
        form.image_index = (form.image_index + 1) % count;
    ui::SameLine();
    ui::Text("HD %d / %d", form.image_index + 1, count);
    const auto& image = pages[form.image_index];
    const auto size = std::min(ui::GetContentRegionAvail().x, ui::GetFontSize() * 9);
    const auto ratio = std::min(size / image.width, size / image.height);
    const auto w = ratio * image.width, h = ratio * image.height;
    const ImVec2 s = ui::GetCursorScreenPos();
    ui::Dummy({w, h});
    if (ui::IsItemVisible()) {
        auto* draw = ui::GetWindowDrawList();
        for (int y = 0; y < Art::side; y++)
            for (int x = 0; x < Art::side; x++) {
                auto& color = image.pixels[y * Art::side + x];
                draw->AddRectFilled(
                    {std::floor(s.x + w * x / Art::side), std::floor(s.y + h * y / Art::side)},
                    {std::floor(s.x + w * (x + 1) / Art::side), std::floor(s.y + h * (y + 1) / Art::side)},
                    IM_COL32(color[0], color[1], color[2], color[3]));
            }
        form.inspected.insert(image.identity);
    }
    ui::TextWrapped("%d x %d   /   %s", image.width, image.height, image.identity.c_str());
}
void vehicle_summary(int mask, int primary) {
    if (mask < 1 || mask > 7 || primary < 0 || primary > 2 || !(mask & (1 << primary)))
        return;
    std::string list;
    for (int i = 0; i < 3; ++i) {
        if (!(mask & (1 << i)))
            continue;
        if (!list.empty())
            list += ", ";
        list += vehicle_name(i);
        if (i == primary)
            list += " (default)";
    }
    ui::TextWrapped("Vehicles   /   %s", list.c_str());
}
void creator(const Project& p, const Snapshot& s, bool have_zip, bool rail) {
    course_card(p);
    vehicle_summary(p.vehicles, p.defaultVehicle);
    const bool confirming = form.page == View::Confirm;
    if (confirming) {
        banner(gold, form.title.data());
        ui::TextWrapped("%s", form.description.data());
        ui::Separator();
        ui::TextWrapped("Credits · %s", form.credits.data());
        ui::TextWrapped("Version %s · %s", form.version.data(), target(s).c_str());
        if (form.requirements[0])
            ui::TextWrapped("Requires %s", form.requirements.data());
        ui::Separator();
        banner(mint, "Private request");
        ui::TextWrapped(
            "Only you and eligible administrators can see this submission. A different admin will test it before publication.");
        ui::TextWrapped(
            "Your ZIP includes the exported track files. Project history, game ROM and account details stay on your device.");
        ui::Checkbox("I can share this work. Credits are complete.", &form.consent);
        if (rail)
            return;
        ui::BeginDisabled(s.lab.busy || !have_zip || !laboratory::valid_listing(listing(p)));
        if (button("Submit to Mod Library", true)) {
            service().track_lab_action("submit", listing(p), form.zip);
            form.consent = false;
            form.receipt.clear();
        }
        ui::EndDisabled();
        if (button("Back to listing"))
            choose(View::Listing);
        return;
    }
    banner(gold, form.revision_of.empty() ? "Prepare a listing" : "Revise this request");
    if (!form.revision_of.empty()) {
        banner(soft, text(form.base, "message"));
        if (button("Start a separate request")) {
            form.revision_of.clear();
            form.base = nullptr;
            form.listing.clear();
        }
    }
    field("Track name", form.title);
    if (form.revision_of.empty() && ui::BeginCombo("Release", target(s).c_str())) {
        if (ui::Selectable("New listing", form.listing.empty()))
            form.listing.clear();
        for (const auto& item : *s.items) {
            if (text(item, "category") != "tracks")
                continue;
            const auto key = text(item, "id");
            ui::PushID(key.c_str());
            if (ui::Selectable(text(item, "title").c_str(), form.listing == key))
                form.listing = key;
            ui::PopID();
        }
        ui::EndCombo();
    }
    field("Version", form.version);
    field("Description and changes", form.description, true);
    field("Creator credits", form.credits);
    if (ui::TreeNode("Requirements and collaborators")) {
        field("Requirements (optional)", form.requirements);
        field("Contributor account IDs (comma-separated)", form.contributors);
        ui::TreePop();
    }
    auto preview = listing(p);
    preview["permission"] = true;
    if (!have_zip)
        banner(gold, "Run Check, then export this track in Test before submitting.");
    else if (!laboratory::valid_listing(preview))
        banner(soft, "Add a title, version, description and credits to continue.");
    if (!rail && button("Review request", true, have_zip && !s.lab.busy && laboratory::valid_listing(preview)))
        choose(View::Confirm);
}
std::string friendly(const std::string& state) {
    if (state == "changes")
        return "Changes requested";
    if (state == "pending")
        return "Awaiting review";
    if (state == "reviewing")
        return "In review";
    if (state == "approved")
        return "Approved";
    if (state == "publishing")
        return "Publishing in progress";
    if (state == "published")
        return "Published";
    if (state == "rejected")
        return "Rejected";
    if (state == "withdrawn")
        return "Withdrawn";
    return "Unknown";
}
void inbox(const Project& p, const Snapshot& s, const std::function<void(const std::filesystem::path&)>& start_test) {
    const auto& lab = s.lab;
    const bool mine = form.page == View::Mine;
    banner(gold, mine ? "My requests" : "Independent review");
    if (button("Refresh requests", false, !lab.busy))
        service().track_lab_action("list");
    if (!lab.requests) {
        banner(
            soft,
            "Refresh to see private requests. Existing public releases remain available while an update is being reviewed.");
        return;
    }
    const Json* picked = nullptr;
    bool any = false;
    for (const auto& item : *lab.requests) {
        if (!item.is_object() || !item.contains("revision") || !item.at("revision").is_number_unsigned() ||
            !laboratory::identifier(text(item, "id")) || !laboratory::digest(text(item, "sha256")) ||
            (text(item, "owner") == lab.account) != mine)
            continue;
        any = true;
        const auto key = text(item, "id");
        ui::PushID(key.c_str());
        if (ui::Selectable((text(item, "title") + "   /   " + friendly(text(item, "state"))).c_str(),
                           form.selected == key)) {
            choose(form.page);
            form.selected = key;
        }
        if (form.selected == key)
            picked = &item;
        ui::PopID();
    }
    if (!any)
        banner(soft, mine ? "No submissions yet." : "No eligible requests.");
    if (!picked)
        return;
    const auto& row = *picked;
    const auto key = text(row, "id"), digest = text(row, "sha256");
    const auto revision = row.at("revision").get<std::uint64_t>();
    ui::Separator();
    banner(mint, text(row, "title") + "  /  " + text(row, "version"));
    ui::TextWrapped("Request %s   ·   Revision %llu", key.c_str(), static_cast<unsigned long long>(revision));
    const auto mode = text(row, "mode");
    if (valid_mode(mode))
        ui::TextWrapped("Mode   /   %s", mode_name(mode));
    if (row.contains("vehicles") && row.at("vehicles").is_number_unsigned() && row.contains("defaultVehicle") &&
        row.at("defaultVehicle").is_number_unsigned())
        vehicle_summary(row.at("vehicles").get<int>(), row.at("defaultVehicle").get<int>());
    ui::TextWrapped("%s", text(row, "description").c_str());
    ui::TextWrapped("Credits · %s", text(row, "credits").c_str());
    if (!text(row, "requirements").empty())
        ui::TextWrapped("Requires %s", text(row, "requirements").c_str());
    if (!text(row, "listingId").empty())
        ui::TextWrapped("Updates %s", text(row, "listingId").c_str());
    else
        ui::TextUnformatted("New listing");
    if (!text(row, "message").empty())
        banner(gold, text(row, "message"));
    if (ui::TreeNode("Package details")) {
        ui::TextWrapped("Track ID · %s", text(row, "trackId").c_str());
        ui::TextWrapped("SHA-256 · %s", digest.c_str());
        ui::TreePop();
    }
    const auto can = [&](const char* a) {
        if (!mine && !laboratory::reviewer(s.user, lab.account))
            return false;
        if (std::string_view(a) == "publish" && !laboratory::administrator(s.user, lab.account))
            return false;
        return laboratory::may_act(row, lab.account, a);
    };
    auto act = [&](const char* operation) {
        Json input{{"requestId", key}, {"revision", revision}, {"sha256", digest}, {"message", form.message.data()}};
        if (std::string_view(operation) == "approve") {
            input["testPassed"] = trial.ran;
            input["checks"] = form.checks;
        }
        service().track_lab_action(operation, std::move(input));
    };
    ui::BeginDisabled(lab.busy);
    if (can("revise")) {
        if (text(row, "trackId") != p.id)
            banner(soft, "Open this track's original project to submit an update.");
        else if (button("Prepare a revision", true)) {
            choose(View::Listing);
            form.base = row;
            form.revision_of = key;
            form.listing = text(row, "listingId");
            set(form.title, text(row, "title"));
            set(form.description, text(row, "description"));
            set(form.credits, text(row, "credits"));
            set(form.requirements, text(row, "requirements"));
            set(form.version, text(row, "version"));
            set(form.contributors, text(row, "contributorIds"));
        }
    }
    if (can("withdraw") && button("Withdraw request"))
        ui::OpenPopup("Withdraw this revision?");
    constexpr const char* withdraw = "Withdraw this revision?";
    if (ui::IsPopupOpen(withdraw)) {
        const auto* vp = ui::GetMainViewport();
        ui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, {.5F, .5F});
        ui::SetNextWindowSize({std::min(640.F, vp->WorkSize.x - 32.F), 0.F});
    }
    if (dkr::lab_ui::begin_modal(withdraw, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ui::TextWrapped("Remove this revision from review? Your local copy will be kept.");
        ui::Spacing();
        const bool keep =
            ui::Button("Keep revision", {160.F, 42.F}) || ui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
        if (ui::IsWindowAppearing())
            ui::SetItemDefaultFocus();
        if (keep || !can("withdraw"))
            ui::CloseCurrentPopup();
        if (ui::GetContentRegionAvail().x > 320.F)
            ui::SameLine(ui::GetCursorPosX() + ui::GetContentRegionAvail().x - 150.F);
        ui::PushStyleColor(ImGuiCol_Button, {.52F, .20F, .09F, 1.F});
        const bool submit = ui::Button("Withdraw", {150.F, 42.F});
        ui::PopStyleColor();
        if (submit && !keep && can("withdraw")) {
            act("withdraw");
            ui::CloseCurrentPopup();
        }
        ui::EndPopup();
    }
    if (can("claim") && button("Start review", true))
        act("claim");
    if (can("download")) {
        const bool downloaded = lab.download_request == key && lab.download_digest == digest &&
                                lab.download_revision == revision && !lab.download_zip.empty();
        const bool played = trial.owner == lab.account && trial.session == lab.session && trial.request == key &&
                            trial.digest == digest && trial.revision == revision && trial.ran;
        if (!downloaded) {
            if (button("Download private build", true))
                act("download");
        } else if (button("Test this exact build", true, bool(start_test))) {
            try {
                if (dkr::updates::hash_file(lab.download_zip, laboratory::upload_limit) != digest)
                    form.warning = "The test file changed. Refresh and download it again.";
                else {
                    trial = {key, lab.account, digest, lab.session, revision, lab.download_zip, false};
                    form.checks.fill(false);
                    start_test(lab.download_zip);
                }
            } catch (const std::exception&) {
                form.warning = "Could not open this private test. Download the build again.";
            }
        }
        const auto hd = row.value("hdCount", 0u);
        banner(played ? mint : soft,
               played ? "Returned from the reviewed build" : "Test the exact revision before approval.");
        banner(soft, "The private drive uses base textures only.");
        if (hd) {
            banner(gold, "Inspect the matching HD artwork separately before approval.");
            if (downloaded && lab.artwork)
                show_artwork(*lab.artwork);
        }
        const bool inspected = !hd || (downloaded && lab.artwork && form.inspected.size() == hd);
        ui::Checkbox("Driving, AI and scoring verified", &form.checks[0]);
        ui::Checkbox("Files, art, music and credits checked", &form.checks[1]);
        ui::Checkbox("Listing and requirements match", &form.checks[2]);
        field("Reply to the creator", form.message, true);
        if (button("Ask for changes", false, form.message.front() != 0))
            act("changes");
        if (button("Reject with explanation", false, form.message.front() != 0))
            act("reject");
        if (button("Approve for listing", true,
                   played && inspected && form.checks[0] && form.checks[1] && form.checks[2]))
            act("approve");
    }
    if (can("publish")) {
        banner(soft, "Only the reviewed archive will be published. Existing versions remain in release history.");
        ui::Checkbox("Make this exact build public", &form.publish_confirm);
        if (button("Publish in Mod Library", true, form.publish_confirm)) {
            form.publish_confirm = false;
            act("publish");
        }
    }
    ui::EndDisabled();
}
} // namespace
void library_test_returned(const std::filesystem::path& zip, bool success) {
    const auto snapshot = store::service().view();
    if (trial.session != snapshot->lab.session || trial.owner != snapshot->lab.account ||
        !store::laboratory::reviewer(snapshot->user, trial.owner)) {
        trial = {};
        return;
    }
    trial.ran = success && !zip.empty() && zip == trial.file;
}
void clear_library_state() {
    trial = {};
    form = {};
}
void draw_library(const Project& p, const std::filesystem::path& zip_path,
                  std::function<void(const std::filesystem::path&)> start_test) {
    auto snapshot = store::service().view();
    if (!store::track_lab_access(*snapshot)) {
        trial = {};
        form = {};
        banner(gold, "Local project");
        ui::TextWrapped(
            "Keep editing and testing offline. Sign in with Discord in the launcher to send a mod request.");
        return;
    }
    if (offline_only(p)) {
        clear_library_state();
        ui::Text("%s   /   Offline only", mode_name(p.mode));
        ui::TextWrapped(
            "Use Test to build a local ZIP and drive it here. To share this layout, copy the project and choose a race or mini-game.");
        return;
    }
    const auto& lab = snapshot->lab;
    const bool staff = store::laboratory::reviewer(snapshot->user, lab.account);
    if (!staff) {
        trial = {};
        if (form.page == View::Review)
            form = {};
    }
    if (form.session != lab.session || form.owner != lab.account || form.project != p.id) {
        form = {};
        form.owner = lab.account;
        form.session = lab.session;
        form.project = p.id;
        form.receipt = lab.receipt;
        set(form.title, p.name);
        set(form.credits, p.author);
        set(form.version, "1.0.0");
        set(form.description, p.description);
        if (trial.session == lab.session && trial.owner == lab.account && !trial.request.empty()) {
            form.page = View::Review;
            form.selected = trial.request;
        } else
            trial = {};
    }
    if (form.zip != zip_path) {
        form.zip = zip_path;
        form.consent = false;
        if (form.page == View::Confirm)
            form.page = View::Listing;
    }
    if (!lab.receipt.empty() && form.receipt != lab.receipt && !lab.busy && lab.error.empty()) {
        choose(View::Mine);
        form.selected = form.receipt = lab.receipt;
        form.revision_of.clear();
        form.base = nullptr;
    }
    std::error_code ec;
    const bool have_zip = !zip_path.empty() && std::filesystem::is_regular_file(zip_path, ec);
    const auto width = ui::GetContentRegionAvail().x;
    const bool compact = width < ui::GetFontSize() * 39;
    const bool writing = form.page == View::Listing || form.page == View::Confirm;
    const bool rail = writing && width >= ui::GetFontSize() * 51;
    ui::PushID("TrackLabLibrary");
    ui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6);
    ui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8);
    ui::PushStyleColor(ImGuiCol_ChildBg, ImVec4{.055f, .145f, .195f, .92f});
    ui::BeginChild("Share navigation",
                   compact ? ImVec2{0, ui::GetFrameHeight() * 5.4f} : ImVec2{std::clamp(width * .19f, 145.f, 276.f), 0},
                   ImGuiChildFlags_Border, ImGuiWindowFlags_NavFlattened);
    banner(gold, "MOD LIBRARY");
    if (button("Mod request", form.page == View::Listing || form.page == View::Confirm))
        choose(View::Listing);
    if (button("My requests", form.page == View::Mine)) {
        choose(View::Mine);
        service().track_lab_action("list");
    }
    if (staff && button("Staff review", form.page == View::Review)) {
        choose(View::Review);
        service().track_lab_action("list");
    }
    if (!compact) {
        ui::Separator();
        banner(mint, "Private review");
        banner(soft, "A moderator or admin must test and approve your track before an admin can publish it.");
        if (have_zip) {
            ui::Separator();
            auto name = zip_path.filename().u8string();
            const auto size = std::filesystem::file_size(zip_path, ec);
            if (!ec)
                ui::TextWrapped("%s · %.2f MiB", reinterpret_cast<const char*>(name.c_str()), double(size) / 1048576.);
        }
    }
    ui::EndChild();
    if (!compact)
        ui::SameLine();
    const float rail_width = rail ? std::clamp(width * .234f, 190.f, 324.f) : 0;
    ui::BeginChild("Share workspace", {rail ? -rail_width - ui::GetStyle().ItemSpacing.x : 0.f, 0},
                   ImGuiChildFlags_Border, ImGuiWindowFlags_NavFlattened);
    if (!lab.status.empty())
        banner(mint, lab.status);
    if (!lab.error.empty())
        banner(gold, lab.error);
    if (!form.warning.empty())
        banner(gold, form.warning);
    if (lab.busy && lab.total) {
        ui::ProgressBar(float(lab.transferred) / float(lab.total));
        if (button("Pause transfer"))
            service().pause_track_lab();
    }
    if (form.page == View::Listing || form.page == View::Confirm)
        creator(p, *snapshot, have_zip, rail);
    else
        inbox(p, *snapshot, start_test);
    ui::EndChild();
    if (rail) {
        ui::SameLine();
        ui::BeginChild("Release check", {0, 0}, ImGuiChildFlags_Border, ImGuiWindowFlags_NavFlattened);
        banner(gold, "RELEASE CHECK");
        auto preview = listing(p);
        preview["permission"] = true;
        const bool filled = store::laboratory::valid_listing(preview);
        banner(have_zip ? mint : soft, have_zip ? "ZIP ready" : "Build your ZIP first");
        banner(filled ? mint : soft, filled ? "Listing complete" : "Complete the listing");
        ui::Separator();
        ui::TextWrapped("%zu materials", p.tiles.size());
        auto hd = std::count_if(p.tiles.begin(), p.tiles.end(), [](const Tile& tile) { return !tile.hdPath.empty(); });
        if (hd)
            ui::TextWrapped("%zu HD replacements", size_t(hd));
        ui::TextWrapped("%zu objects", p.objects.size());
        ui::TextUnformatted(p.music.empty() ? "Game music" : "Custom soundtrack");
        ui::Separator();
        banner(soft, form.listing.empty() ? "Your draft stays private until an administrator publishes it."
                                          : "Players keep the current release during review.");
        if (form.page == View::Listing) {
            if (button("Review request", true, have_zip && !lab.busy && filled))
                choose(View::Confirm);
        } else if (form.page == View::Confirm) {
            if (button("Send mod request", true, have_zip && !lab.busy && filled && form.consent)) {
                store::service().track_lab_action("submit", listing(p), form.zip);
                form.consent = false;
                form.receipt.clear();
            }
            if (button("Back to listing"))
                choose(View::Listing);
        }
        ui::EndChild();
    }
    ui::PopStyleColor();
    ui::PopStyleVar(2);
    ui::PopID();
}
} // namespace dkr::track_lab
