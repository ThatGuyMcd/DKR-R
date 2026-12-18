#pragma once

#include <functional>
#include <mutex>
#include <thread>
#include <utility>

namespace dkr::library_ui {
// One picker owns the import scratch directory until its UI completion is
// consumed. A native dialog may outlive the window's close request.
class DialogJobs {
  public:
    using Completion = std::function<void()>;

    bool busy() {
        std::scoped_lock lock(state_);
        return running_ || bool(finish_);
    }

    bool start(std::function<Completion()> work) {
        std::scoped_lock owner(owner_);
        {
            std::scoped_lock lock(state_);
            if (closed_ || running_ || finish_)
                return false;
            running_ = true;
        }
        if (worker_.joinable())
            worker_.join();
        try {
            worker_ = std::jthread([this, work = std::move(work)] {
                auto done = work();
                std::scoped_lock lock(state_);
                finish_ = std::move(done);
                running_ = false;
            });
        } catch (...) {
            std::scoped_lock lock(state_);
            running_ = false;
            return false;
        }
        return true;
    }

    void pump() {
        Completion done;
        {
            std::scoped_lock lock(state_);
            if (!closed_)
                done = std::exchange(finish_, {});
        }
        if (done)
            done();
    }

    // No worker takes owner_. Do not hold state_ while joining. The worker
    // can finish an atomic install even when the launcher is closing.
    void close() {
        std::scoped_lock owner(owner_);
        {
            std::scoped_lock lock(state_);
            closed_ = true;
        }
        if (worker_.joinable())
            worker_.join();
        std::scoped_lock lock(state_);
        finish_ = {};
    }

    void reopen() {
        std::scoped_lock owner(owner_);
        std::scoped_lock lock(state_);
        closed_ = false;
    }

  private:
    std::mutex owner_, state_;
    bool running_ = false, closed_ = false;
    Completion finish_;
    std::jthread worker_;
};
} // namespace dkr::library_ui
