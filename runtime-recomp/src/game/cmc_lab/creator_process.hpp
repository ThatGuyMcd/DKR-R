#pragma once
#include "workspace.hpp"
#include "../mods/legacy_mod_process.hpp"
#include <array>
#include <atomic>
#include <chrono>
#include <optional>

#ifdef _WIN32
#include <windows.h>
#endif

namespace dkr::cmc_lab {
#ifdef _WIN32
namespace creator_job {
struct Handle {
    HANDLE native;
    Handle(HANDLE value) : native(value) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() {
        if (native)
            CloseHandle(native);
    }
};

// All arguments below are fixed tokens, validated IDs or absolute paths.
// A Win32 path cannot contain a quote. Double a trailing slash before the
// closing quote so profiles in the root of a volume are handled correctly.
inline std::wstring argument(const files::path& path) {
    auto s = path.native();
    require(!s.empty() && s.find_first_of(L"\"\r\n") == std::wstring::npos && s.find(L'\0') == s.npos,
            "Invalid creator path.");
    size_t tail = 0;
    while (tail < s.size() && s[s.size() - tail - 1] == L'\\')
        ++tail;
    return L"\"" + s + std::wstring(tail, L'\\') + L"\"";
}
} // namespace creator_job
#endif

inline mods::WorkerResult run_creator(const files::path& binary, const files::path& root, const files::path& home,
                                      const files::path& folder, const std::string& action, const std::string& key,
                                      const std::atomic_bool& cancelled) {
    using namespace std::chrono;
    require(action == "check" || action == "source" || action == "build" || action == "visual",
            "Choose an editor action.");
    const std::array<files::path, 9> args{"-I",   "-B", "-X", "utf8",           root / "launcher.py",
                                          action, home, key,  folder.filename()};
    auto timeout = action == "build" ? minutes(4) : minutes(1);
    if (cancelled.load())
        return {mods::WorkerOutcome::Cancelled, 0};
#ifdef _WIN32
    // The mod importer is intentionally single-process. Creator jobs need a
    // compiler, linker and inspector. Keep the entire tree in a separate job.
    using namespace creator_job;
    Handle group{CreateJobObjectW(nullptr, nullptr)};
    require(group.native != nullptr, "Cannot reserve an offline creator job.");
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION policy{};
    policy.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_ACTIVE_PROCESS |
                                              JOB_OBJECT_LIMIT_JOB_MEMORY | JOB_OBJECT_LIMIT_JOB_TIME;
    policy.BasicLimitInformation.ActiveProcessLimit = 16;
    policy.JobMemoryLimit = 2048ull * 1024 * 1024;
    policy.BasicLimitInformation.PerJobUserTimeLimit.QuadPart = 240ll * 10000000;
    require(SetInformationJobObject(group.native, JobObjectExtendedLimitInformation, &policy, sizeof(policy)) != FALSE,
            "Cannot limit the compiler job.");
    auto command = argument(binary);
    for (const auto& arg : args)
        command += L" " + argument(arg);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION proc{};
    require(CreateProcessW(binary.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                           nullptr, root.c_str(), &startup, &proc) != FALSE,
            "Cannot start the installed creator tools.");
    Handle process{proc.hProcess}, thread{proc.hThread};
    if (!AssignProcessToJobObject(group.native, process.native) || ResumeThread(thread.native) == DWORD(-1)) {
        TerminateProcess(process.native, 1);
        WaitForSingleObject(process.native, 5000);
        throw std::runtime_error("Could not supervise the compiler job.");
    }
    auto deadline = steady_clock::now() + timeout;
    while (true) {
        auto state = WaitForSingleObject(process.native, 40);
        if (state == WAIT_OBJECT_0) {
            DWORD code{};
            require(GetExitCodeProcess(process.native, &code) != FALSE, "No creator tool exit status.");
            return {code ? mods::WorkerOutcome::Failed : mods::WorkerOutcome::Completed, static_cast<unsigned>(code)};
        }
        require(state == WAIT_TIMEOUT, "Cannot read the compiler status.");
        if (cancelled.load() || steady_clock::now() >= deadline) {
            TerminateJobObject(group.native, 1);
            WaitForSingleObject(process.native, 5000);
            return {cancelled.load() ? mods::WorkerOutcome::Cancelled : mods::WorkerOutcome::TimedOut, 0};
        }
    }
#else
    // The SDK compiler owns a separate session on Unix. Give its cancellation
    // monitor time to reap the linker before the outer process group closes.
    auto deadline = steady_clock::now() + timeout;
    auto stop = folder / "cancel";
    std::optional<steady_clock::time_point> stopping;
    return mods::run_bounded_process(
        binary, args,
        [&] {
            if (!stopping && (cancelled.load() || steady_clock::now() >= deadline)) {
                stopping = steady_clock::now();
                std::error_code ec;
                files::create_directory(stop, ec);
            }
            return !stopping || steady_clock::now() - *stopping < seconds(5);
        },
        timeout + seconds(7));
#endif
}
} // namespace dkr::cmc_lab
