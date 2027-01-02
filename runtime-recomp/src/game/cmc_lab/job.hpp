#pragma once
#include "workspace.hpp"
#include "../mods/legacy_mod_format.hpp"
#include "creator_process.hpp"
#include <array>
#include <atomic>
#include <future>
#include <memory>

namespace dkr::cmc_lab {
struct JobResult {
    files::path folder;
    Json report;
};

inline Json package_summary(const files::path& folder, const std::string& digest) {
    // A job starts empty. Use only the inspected receipt beside its generated
    // source, never an absolute path supplied by the draft or child process.
    for (const auto& entry : files::directory_iterator(folder)) {
        if (!files::is_directory(entry.symlink_status()))
            continue;
        auto receipt = entry.path() / "receipt.json";
        if (!files::is_regular_file(files::symlink_status(receipt)))
            continue;
        auto raw = read_plain(receipt, 8 * 1024 * 1024);
        auto value = Json::parse(raw.begin(), raw.end());
        const auto& pkg = value.at("package");
        require(value.at("status") == "inspected" && pkg.at("sha256").get<std::string>() == digest,
                "This SDK report belongs to another build.");
        const auto& mod = pkg.at("manifest");
        const auto& engine = pkg.at("metadata");
        Json preview = {{"id", mod.at("id")},
                        {"name", mod.at("display_name")},
                        {"version", mod.at("version")},
                        {"authors", mod.at("authors")},
                        {"minimumVersion", mod.at("minimum_recomp_version")},
                        {"online", engine.at("online")},
                        {"bytes", pkg.at("bytes")},
                        {"sha256", digest},
                        {"development", engine.value("development", false)},
                        {"dependencies", engine.value("requires", Json::object())},
                        {"revisions", engine.at("revisions")}};
        require(preview.at("authors").is_array() && preview.at("revisions").is_array(), "Inspect the SDK metadata.");
        return preview;
    }
    throw std::runtime_error("Missing SDK package receipt.");
}

inline files::path interpreter(const files::path& installed) {
    if (!installed.is_absolute())
        return {};
#ifdef _WIN32
    auto python = installed / "tools" / "python" / "python.exe";
#elif defined(__linux__)
    auto python = installed / "tools" / "python" / "bin" / "python3.12";
#else
    return {};
#endif
#if defined(_WIN32) || defined(__linux__)
    std::error_code ec;
    for (const auto& component : {installed / "launcher.py", python}) {
        if (!files::is_regular_file(files::symlink_status(component, ec)) || ec)
            return {};
        auto resolved = files::canonical(component, ec);
        if (ec || resolved != component)
            return {};
    }
    return python;
#endif
}

inline files::path job_folder(const files::path& home) {
    auto folder = files::canonical(home);
    for (const char* part : {"cmc-lab", "jobs"}) {
        folder /= part;
        files::create_directory(folder);
        require(files::is_directory(files::symlink_status(folder)) && files::canonical(folder) == folder,
                "Use local folders for creator jobs.");
    }
    folder /= new_identity();
    require(files::create_directory(folder), "Could not reserve a new creator job.");
    return folder;
}

struct Job {
    std::shared_ptr<std::atomic_bool> cancelled = std::make_shared<std::atomic_bool>(false);
    std::future<JobResult> pending;
    ~Job() {
        cancelled->store(true);
    }

    void begin(const Workspace& lab, const std::string& action, const Json& visual = nullptr) {
        require(lab.active() && !lab.doc.changed, "Save your changes before running this action.");
        require(!pending.valid(), "Wait for the current job to finish.");
        auto binary = interpreter(lab.assets);
        require(!binary.empty(), "Install the signed creator tools to run SDK checks.");
        auto key = path_string(lab.doc.location.stem());
        require(lab.doc.location == workspace_file(lab.home, key), "Save a local copy first.");
        auto folder = job_folder(lab.home);
        if (action == "visual") {
            const auto text = visual.dump();
            require(text.size() <= 4096, "Choose one visual target and one project asset.");
            const Raw empty;
            const Raw payload(text.begin(), text.end());
            auto valid = [](const files::path& candidate, Raw& raw) {
                try {
                    raw = read_plain(candidate, 4096);
                    return Json::accept(raw.begin(), raw.end());
                } catch (const std::exception&) {
                    return false;
                }
            };
            std::string error;
            require(storage::write_atomic(folder / "visual.json", payload, valid, error, &empty),
                    "Could not save this visual export request.");
        }
        cancelled->store(false);
        pending = std::async(std::launch::async, [binary, folder, action, key, root = lab.assets, home = lab.home,
                                                  file = lab.doc.location, expected = lab.doc.saved,
                                                  cancel = cancelled]() {
            require(read_plain(file, max_document) == expected, "Draft changed. Reopen before checking.");
            auto result = run_creator(binary, root, home, folder, action, key, *cancel);
            require(!cancel->load(), "Creator job cancelled.");
            require(result.outcome == mods::WorkerOutcome::Completed || result.outcome == mods::WorkerOutcome::Failed,
                    "Creator job stopped. Check local tools and project size.");
            auto bytes = read_plain(folder / "result.json", 2 * 1024 * 1024);
            auto report = Json::parse(bytes.begin(), bytes.end());
            require(report.is_object(), "Cannot read the SDK result.");
            require(read_plain(file, max_document) == expected, "Saved draft changed. Reopen it and check again.");
            if (report.at("status") == "visual") {
                require(action == "visual" && result.exit_code == 0 && report.at("file") == "visual.dkrassets",
                        "The SDK did not inspect a visual pack.");
                const auto bytes = read_plain(folder / "visual.dkrassets", 128 * mods::MiB);
                require(bytes.size() == report.at("bytes").get<size_t>() &&
                            mods::sha256(bytes) == report.at("sha256").get<std::string>(),
                        "The visual pack changed after inspection.");
            } else if (report.at("status") == "inspected") {
                auto name = key + ".nrm";
                require(action == "build" && result.exit_code == 0 && report.at("file").get<std::string>() == name,
                        "Expected the current build package.");
                require(mods::sha256(read_plain(folder / name, mods::MaxArchive)) ==
                            report.at("sha256").get<std::string>(),
                        "Package changed after SDK inspection.");
                report["listing"] = package_summary(folder, report.at("sha256").get<std::string>());
            } else
                require(result.exit_code == 0 || report.at("status") == "failed", "The SDK process did not finish.");
            return JobResult{folder, std::move(report)};
        });
    }
};
} // namespace dkr::cmc_lab
