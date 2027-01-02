#pragma once

#include <filesystem>
#include <string>

namespace dkr::cmc_lab {

// The launcher owns availability. The editor submits a closed package only
// after the user chooses Test. A request is not an approval to run code.
struct TestRequest {
    std::filesystem::path package;
    std::string sha256;
    // Set only by the affirmative action on the trust prompt. Never persist.
    std::string confirmed_sha256;

    bool confirmed() const {
        return sha256.size() == 64 && confirmed_sha256 == sha256;
    }
};

enum class TestState { Preparing, Running, Exited, Failed };

struct TestReport {
    TestState state = TestState::Failed;
    std::string diagnostic;
    bool cleaned = false;
};

// Scoped to the launcher thread. Never use this UI hint as authorization.
inline thread_local bool test_ready = false;
inline void set_test_available(bool ready) {
    test_ready = ready;
}
inline bool test_available() {
    return test_ready;
}

} // namespace dkr::cmc_lab
