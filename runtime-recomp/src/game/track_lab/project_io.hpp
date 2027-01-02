#pragma once
#include "export.hpp"
#include "workshop.hpp"
#include <condition_variable>
#include <exception>
#include <list>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

namespace dkr::track_lab {
// One writer owns all disk operations. The editor only supplies snapshots and
// matches completed writes against its current document revision.
class ProjectIo {
  public:
    struct Result {
        bool exporting{}, success{};
        std::uint64_t revision{};
        std::filesystem::path path;
        std::string message;
    };
    ProjectIo() : worker([this] { run(); }) {}
    ~ProjectIo() {
        {
            std::lock_guard lock(mutex);
            closing = true;
        }
        ready.notify_one();
        worker.join();
    }

    void save(const Project& project, std::filesystem::path file, std::uint64_t revision) {
        enqueue(project, {false, false, revision, std::move(file), {}});
    }
    bool build(const Project& project, std::filesystem::path outDir, std::uint64_t revision,
               std::shared_ptr<const included::ExportContext> context = {}) {
        return !outDir.empty() && enqueue(project, {true, false, revision, std::move(outDir), {}}, std::move(context));
    }
    bool saving() const {
        std::lock_guard lock(mutex);
        return saves != 0;
    }
    bool building() const {
        std::lock_guard lock(mutex);
        return exports != 0;
    }
    std::vector<Result> poll() {
        std::vector<Result> results;
        std::lock_guard lock(mutex);
        results.reserve(finished.size());
        for (auto& job : finished)
            results.push_back(std::move(job.result));
        finished.clear();
        return results;
    }

  private:
    struct Job {
        std::unique_ptr<const Project> snapshot;
        Result result;
        std::shared_ptr<const included::ExportContext> codes;
    };
    mutable std::mutex mutex;
    std::condition_variable ready;
    std::list<Job> pending, finished;
    std::size_t saves{}, exports{};
    bool closing{};
    std::thread worker;

    bool enqueue(const Project& project, Result result, std::shared_ptr<const included::ExportContext> codes = {}) {
        Job job{std::make_unique<const Project>(project), std::move(result), std::move(codes)};
        {
            std::lock_guard lock(mutex);
            if (closing)
                return false;
            // Coalesce only pending saves after the last export. Move the newest
            // version to the back so other files still complete in submission order.
            if (!job.result.exporting) {
                for (auto it = pending.end(); it != pending.begin();) {
                    --it;
                    if (it->result.exporting)
                        break;
                    if (it->result.path == job.result.path) {
                        std::swap(*it, job);
                        pending.splice(pending.end(), pending, it);
                        return true;
                    }
                }
            }
            pending.push_back(std::move(job));
            ++(pending.back().result.exporting ? exports : saves);
        }
        ready.notify_one();
        return true;
    }
    void run() {
        for (;;) {
            std::list<Job> active;
            {
                std::unique_lock lock(mutex);
                ready.wait(lock, [&] { return closing || !pending.empty(); });
                if (pending.empty())
                    return;
                active.splice(active.end(), pending, pending.begin());
            }
            auto& job = active.front();
            auto& result = job.result;
            try {
                if (result.path.empty()) {
                    result.message = "Choose a project file.";
                } else if (result.exporting) {
                    auto zip = result.path / (job.snapshot->id + ".zip");
                    if (export_track(*job.snapshot, result.path, result.message, job.codes.get())) {
                        result.path = std::move(zip);
                        result.message = "Built " + job.snapshot->name;
                        result.success = true;
                    }
                } else {
                    result.success = save_project(*job.snapshot, result.path, result.message);
                }
            } catch (const std::exception& e) {
                result.message = e.what();
            }
            job.snapshot.reset();
            std::lock_guard lock(mutex);
            --(result.exporting ? exports : saves);
            finished.splice(finished.end(), active);
        }
    }
};
} // namespace dkr::track_lab
