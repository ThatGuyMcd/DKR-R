#pragma once

#include "test_session.hpp"
#include <mutex>
#include <optional>
#include <thread>

namespace dkr::cmc_lab {

// Owned by the launcher. Start and poll on the UI thread. Filesystem work and
// waiting for the isolated runtime must never block controller input.
class TestRunner {
  public:
    bool busy() const {
        return worker_.joinable();
    }
    void start(std::filesystem::path home, std::filesystem::path rom, TestRequest request);
    std::optional<TestReport> poll();

  private:
    void notify(TestReport report);
    void run(std::stop_token stop, const std::filesystem::path& home, const std::filesystem::path& rom,
             const TestRequest& request);
    std::mutex mutex_;
    std::optional<TestReport> latest_;
    std::jthread worker_; // Stop and join before destroying the mailbox.
};
} // namespace dkr::cmc_lab
