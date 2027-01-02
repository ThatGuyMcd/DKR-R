// Library access stays on the background worker. A project never supplies a local path.
using CodeList = std::vector<mods::code::LibraryItem>;
std::future<CodeList> pendingCodes;
CodeList availableCodes;
std::string codeNotice;
fs::path codeHome() const {
    return data / "mods" / "custom-magic-codes";
}
void includedPanel() {
    heading("Included Magic Codes");
    if (button("Review and race a bundled ZIP", false, 0))
        browse(5);
    info("One offline race in a temporary profile. Choose a ZIP and review the required code first.", gold);
    info(
        "Only include code you may redistribute. Import a CMC Lab build through Installed Mods and review it there first.");
    if (pendingCodes.valid() && pendingCodes.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try {
            availableCodes = pendingCodes.get();
            codeNotice = availableCodes.empty() ? "No eligible approved local codes."
                                                : "Check the versions and settings before exporting.";
        } catch (const std::exception& e) {
            codeNotice = e.what();
        }
    }
    if (!pendingCodes.valid() && button("Refresh approved codes", false, 0)) {
        availableCodes.clear();
        codeNotice = "Checking local packages...";
        pendingCodes = std::async(std::launch::async, [root = codeHome()] {
            auto rows = mods::code::Library(root, DKR_RELEASE_VERSION).scan();
            std::erase_if(rows, [](const auto& row) { return !included::eligible(row); });
            return rows;
        });
    }
    if (!codeNotice.empty())
        info(codeNotice);
    bool ready = !pendingCodes.valid();
    for (size_t i = 0; i < p.includedCodes.size(); ++i) {
        const auto& code = p.includedCodes[i];
        ui::PushID(int(i));
        auto item = std::find_if(availableCodes.begin(), availableCodes.end(), [&](const auto& row) {
            return row.digest == code.digest && row.settings.dump() == code.settings;
        });
        if (item == availableCodes.end()) {
            ready = false;
            info("Refresh to verify this selection. If unavailable or changed, remove and add it again.", gold);
        } else
            info(item->name + "  " + item->version + "  " + item->compatibility, mint);
        info("SHA-256 " + code.digest);
        info("Settings " + code.settings);
        bool remove = button("Remove from track", false, 0);
        ui::PopID();
        if (remove) {
            record("Remove included code");
            p.includedCodes.erase(p.includedCodes.begin() + i);
            return;
        }
    }
    if (p.includedCodes.size() < included::MaxCodes) {
        for (const auto& row : availableCodes) {
            if (std::any_of(p.includedCodes.begin(), p.includedCodes.end(),
                            [&](const auto& s) { return s.digest == row.digest; }))
                continue;
            ui::PushID(row.digest.c_str());
            info(row.name + "  " + row.version + "  " + row.compatibility);
            bool add = button("Include in track", false, 0);
            ui::PopID();
            if (add) {
                auto values = row.settings.dump();
                if (values.size() > 65536) {
                    codeNotice = "Settings are too large for this project.";
                    return;
                }
                record("Include Magic Code");
                p.includedCodes.push_back({row.digest, std::move(values)});
                return;
            }
        }
    }
    if (!p.includedCodes.empty()) {
        info(
            "Export checks both US revisions and dependencies. No code is enabled. Submission is unavailable for this ZIP.");
        if (ready && !tasks.building() && button("Export private ZIP with executable codes", false, 0)) {
            auto context = std::make_shared<included::ExportContext>();
            context->library = codeHome();
            context->version = DKR_RELEASE_VERSION;
            context->modules = mods::code::GameWorld::policy().modules;
            build(false, context);
        }
    }
    ui::Separator();
}
