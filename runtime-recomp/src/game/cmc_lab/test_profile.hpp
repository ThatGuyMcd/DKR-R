#pragma once

#include "test_session.hpp"
#include <string_view>

namespace dkr::cmc_lab {

// Blocking operations for the launcher worker. A profile owns only a directory
// it created itself. Keep it alive until the child has actually exited.
class TestProfile {
  public:
    explicit TestProfile(const std::filesystem::path& home);
    TestProfile(const TestProfile&) = delete;
    TestProfile& operator=(const TestProfile&) = delete;
    ~TestProfile();

    struct Review {
        std::string name, version, digest;
    };
    Review stage(const TestRequest& request, std::string_view host_version);
    void enable_after_confirmation(std::string_view confirmed_digest);
    // Called by the new runtime before it initializes any profile services.
    // Reuse the launcher's existing approval. Never grant one in the child.
    static void verify_launch(const std::filesystem::path& profile, std::string_view digest,
                              std::string_view host_version, bool course = false);
    bool cleanup() noexcept;
    void preserve() noexcept {
        directory_.clear();
    }
    const std::filesystem::path& directory() const {
        return directory_;
    }

  private:
    std::filesystem::path home_, directory_;
    std::string host_version_, staged_digest_;
};

} // namespace dkr::cmc_lab
