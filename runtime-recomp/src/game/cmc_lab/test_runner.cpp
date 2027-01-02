#include "test_runner.hpp"
#include "test_profile.hpp"
#include "../mods/online_mod_bundle.hpp"
#include "../updates/update_process.hpp"
#include <algorithm>
#include <fstream>
#include <sstream>
#include <utility>

namespace dkr::cmc_lab {
namespace {
// Keep only the latest local mod diagnostics. Never pass the full runtime
// log back to the editor, copy a profile or carry output into a later test.
std::string diagnostics(const std::filesystem::path& dir) {
    const auto log = dir / "logs" / "runtime.log";
    if (!std::filesystem::exists(log))
        return {};
    mods::online::check_storage(log, false);
    std::ifstream in(log, std::ios::binary | std::ios::ate);
    const auto end = static_cast<std::streamoff>(in.tellg());
    if (end <= 0)
        return {};
    const auto length = std::min<std::streamoff>(end, 65536);
    in.seekg(end - length);
    std::string text(static_cast<std::size_t>(length), '\0');
    in.read(text.data(), length);
    std::istringstream lines(text);
    std::string line, out;
    if (length < end)
        std::getline(lines, line);
    while (std::getline(lines, line)) {
        if (!line.starts_with("[custom-magic-codes][") && !line.starts_with("[legacy][launch]"))
            continue;
        if (line.size() > 512)
            line.resize(512);
        for (auto& c : line)
            if (static_cast<unsigned char>(c) < 32 || c == 127)
                c = ' ';
        while (out.size() + line.size() + 1 > 2048)
            out.erase(0, out.find('\n', 1));
        out += '\n';
        out += line;
    }
    return out;
}
} // namespace

void TestRunner::start(std::filesystem::path home, std::filesystem::path rom, TestRequest request) {
    if (busy())
        return;
    if (!test_available() || !request.confirmed() || !rom.is_absolute()) {
        notify({TestState::Failed, "Select a local ROM and confirm this build for offline testing.", true});
        return;
    }
    notify({TestState::Preparing, "Checking the package in a fresh profile."});
    try {
        worker_ = std::jthread([this, home = std::move(home), rom = std::move(rom),
                                request = std::move(request)](std::stop_token stop) { run(stop, home, rom, request); });
    } catch (const std::exception&) {
        notify({TestState::Failed, "Could not start the test worker.", true});
    }
}

void TestRunner::notify(TestReport report) {
    std::lock_guard lock(mutex_);
    latest_ = std::move(report);
}

std::optional<TestReport> TestRunner::poll() {
    std::optional<TestReport> report;
    {
        std::lock_guard lock(mutex_);
        report = std::exchange(latest_, std::nullopt);
    }
    if (report && (report->state == TestState::Exited || report->state == TestState::Failed) && busy())
        worker_.join();
    return report;
}

void TestRunner::run(std::stop_token stop, const std::filesystem::path& home, const std::filesystem::path& rom,
                     const TestRequest& request) {
    TestReport result;
    std::optional<TestProfile> profile;
    try {
        profile.emplace(home);
        const auto review = profile->stage(request, DKR_RELEASE_VERSION);
        if (stop.stop_requested())
            return;
        profile->enable_after_confirmation(request.confirmed_sha256);
        const auto& dir = profile->directory();
        updates::Child child(
            updates::application_executable(),
            {"--cmc-lab-test", review.digest, "--config", updates::path_utf8(dir), "--rom", updates::path_utf8(rom)},
            updates::application_directory());
        notify({TestState::Running, "Testing offline. Stop the game to return to CMC Lab."});
        int status = -1;
        try {
            while ((status = child.wait(100)) < 0) {
                if (stop.stop_requested()) {
                    child.terminate();
                    return;
                }
            }
        } catch (const std::exception&) {
            // Never remove files that a process may still be using.
            profile->preserve();
            notify({TestState::Failed, "Could not confirm that the test stopped. Its profile has been kept."});
            return;
        }
        result.state = status == 0 ? TestState::Exited : TestState::Failed;
        result.diagnostic = status == 0 ? "Test finished." : "Test stopped with code " + std::to_string(status) + ".";
        result.diagnostic += diagnostics(dir);
    } catch (const mods::Error& error) {
        result.diagnostic = error.what();
    } catch (const std::exception&) {
        result.diagnostic = "Could not start or read the isolated test. Check the build, ROM and free storage.";
    }
    result.cleaned = !profile || profile->cleanup();
    if (!result.cleaned)
        result.diagnostic += "\nThe temporary profile could not be removed.";
    notify(std::move(result));
}
} // namespace dkr::cmc_lab
