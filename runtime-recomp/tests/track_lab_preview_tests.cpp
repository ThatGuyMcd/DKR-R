#include "track_lab/export.hpp"
#include "track_lab/workshop.hpp"
#include "custom_tracks.hpp"
#include "temporary_directory.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
namespace tracks = dkr::runtime::custom_tracks;
using namespace dkr::track_lab;

int main() {
    TemporaryDirectory root("dkrr-editor-handoff");
    auto dir = root.path();
    auto installed = dir / "custom-tracks", watch = dir / "working";
    fs::create_directories(installed);
    fs::create_directories(watch);
    std::string error;
    auto check = [&](bool ok, int line) {
        if (!ok) {
            std::cerr << "Lab handoff failed at " << line << " " << error << "\n";
            std::exit(1);
        }
    };
    auto course = starter(0, "same-id");
    course.name = "Installed";
    check(export_track(course, installed, error), __LINE__);
    course.name = "Revision two";
    course.vehicles = 5;
    check(export_track(course, dir / "requests", error), __LINE__);
    tracks::scan(installed);
    tracks::set_working_directory(watch);
    tracks::arm_track_override("previous");
    tracks::set_auto_boot(false);
    auto zip = dir / "requests" / "same-id.zip";
    check(!tracks::begin_lab_preview(dir / "invalid.zip", dir / "invalid", error), __LINE__);
    check(!tracks::lab_preview_active() && !fs::exists(dir / "invalid"), __LINE__);
    check(!tracks::begin_lab_preview(zip, installed, error), __LINE__);
    check(fs::exists(installed / "same-id.dkrmap"), __LINE__);
    check(tracks::begin_lab_preview(zip, dir / "candidate", error), __LINE__);
    check(tracks::lab_preview_active() && tracks::tracks().size() == 1, __LINE__);
    check(tracks::tracks().at(0).name == "Revision two", __LINE__);
    check(tracks::armed_track_id() == "same-id" && tracks::auto_boot_enabled(), __LINE__);
    tracks::scan(installed);
    check(tracks::tracks().at(0).name == "Revision two", __LINE__);
    check(tracks::consume_auto_boot() && !tracks::consume_auto_boot(), __LINE__);
    check(tracks::end_lab_preview(), __LINE__);
    check(!tracks::lab_preview_active() && tracks::tracks().at(0).name == "Installed", __LINE__);
    check(tracks::armed_track_id() == "previous" && !tracks::auto_boot_enabled(), __LINE__);
    check(tracks::working_directory() == watch, __LINE__);
    check(tracks::begin_lab_preview(zip, dir / "cancelled", error), __LINE__);
    check(!tracks::end_lab_preview() && tracks::tracks().at(0).name == "Installed", __LINE__);
    auto selected = [&](int vehicle, int mask) {
        auto content = tracks::tracks();
        check(content.size() == 1, __LINE__);
        for (const auto& entry : content.front().entries) {
            if (entry.section != tracks::Section::LevelHeaders)
                continue;
            check(entry.bytes.at(0x4d) == vehicle && entry.bytes.at(0x4e) == mask, __LINE__);
            return;
        }
        check(false, __LINE__);
    };
    for (int vehicle : {-2, 1, 3, 32}) {
        check(!tracks::begin_lab_preview(zip, dir / "denied", error, vehicle), __LINE__);
        check(!fs::exists(dir / "denied") && !tracks::lab_preview_active(), __LINE__);
        selected(0, 1);
    }
    check(tracks::begin_lab_preview(zip, dir / "fly", error, 2), __LINE__);
    selected(2, 5);
    tracks::scan(installed);
    selected(2, 5);
    check(tracks::consume_auto_boot() && tracks::end_lab_preview(), __LINE__);
    selected(0, 1);
    check(tracks::begin_lab_preview(zip, dir / "review", error), __LINE__);
    selected(0, 5);
    check(!tracks::end_lab_preview() && tracks::working_directory() == watch, __LINE__);
    for (auto mode : {"boss", "hub"}) {
        course.id = mode;
        check(change_mode(course, mode, error), __LINE__);
        check(export_track(course, dir / "requests", error), __LINE__);
        const auto file = dir / "requests" / (course.id + ".zip");
        check(!tracks::begin_lab_preview(file, dir / "deny-local", error, 0), __LINE__);
        check(tracks::begin_lab_preview(file, dir / mode, error), __LINE__);
        check(tracks::consume_auto_boot() && tracks::end_lab_preview(), __LINE__);
        selected(0, 1);
    }
    std::cout << "Isolated test override, detector, cancel and restore passed\n";
}
