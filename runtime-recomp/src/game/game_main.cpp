#include "session_content/policy.hpp"
#include "cmc_lab/test_profile.hpp"
#include "track_lab/included_archive.hpp"
#include "mods/magic_code_game_world.hpp"
#include "mods/online_game_pak.hpp"
#include "library_ui/online_invite.hpp"
#include "crash_reports/reporting.hpp"
#include "crash_reports/native_context.hpp"
#include "online_stability/process_services.hpp"
#include "diagnostics/runtime_log_handles.hpp"
#include "vehicle_lighting/check.hpp"
#include "build_contract.hpp"
#include "diagnostics.hpp"
#include "rollback_policy.hpp"
#include "lobby/invite_handoff.hpp"
#include "party_link.hpp"
#include "online_presentation/test_receive_delay.hpp"
#include "custom_records.hpp"
#include "shared_saves.hpp"
#include "game_registration.hpp"
#include "revision_addresses.hpp"
#include "rendering/null_renderer.hpp"
#include "rev_a_asset_mutex.hpp"
#include "runtime_magic_codes.hpp"
#include "runtime_platform.hpp"
#include "modern_camera.hpp"
#include "visual_assets/catalogue.hpp"
#include "textures/runtime_texture_packs.hpp"
#include "runtime_portable.hpp"
#include "updates/update_service.hpp"
#include "updates/update_process.hpp"
#include "runtime_netplay.hpp"
#include "eight_humans/runtime.hpp"
#include "rendering/software_pacing.hpp"
#include "netplay/rollback_check.hpp"
#include "runtime_support.hpp"
#include "diagnostics/runtime_log_archive.hpp"
#include "save_manager.hpp"
#include "runtime_save_routing.hpp"
#include "diagnostics/startup_performance.hpp"
#include "time_trial/session.hpp"
#include "virtual_pak.hpp"
#include "runtime_legacy_mods.hpp"
#include "runtime_code_mods.hpp"
#include "soundtrack/library.hpp"
#include "soundtrack/runtime.hpp"
#include "mods/online_mod_runtime.hpp"
#include "host_task_lifetime.hpp"
#include "crash_reports/signal_safe_text.hpp"
#if !defined(__ANDROID__) && !defined(__APPLE__)
#include "android_pipeline_cache.hpp"
#endif
#include "launcher/launcher_recovery_policy.hpp"
#include "performance_trace.hpp"
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
#include "replay_probe_capture.hpp"
#include "netplay/check_names.hpp"
#include "netplay/experimental_runtime.hpp"
#include "netplay/session_chat/chat.hpp"
#include "netplay/peer_relay/transport.hpp"
#include "netplay/session_chat/settings.hpp"
#include "netplay/session_links/qualification.hpp"
#include <cwchar>
#endif
#include "graphics_health.hpp"
#if defined(__ANDROID__)
#include "../android/android_platform.hpp"
#endif
#if defined(DKR_IOS)
#include "../ios/ios_platform.hpp"
#include <cstdlib>
#endif
#if DKR_LEGACY_QUALIFICATION
#include "legacy_runtime_qualification.hpp"
#endif
#if DKR_RUNTIME_HAS_RT64
#include "custom_tracks.hpp"
#include "track_lab/race_sprite.hpp"
#include "launcher/application_layout.hpp"
#include "rendering/graphics_launch.hpp"
#include "runtime_enhancements.hpp"
#include "rt64_renderer.hpp"
#include "textures/runtime_texture_packs.hpp"
#include "runtime_ui.hpp"
#include "achievements.hpp"
#include "camera/camera_runtime.hpp"
#include "runtime_hud_layout.hpp"
#include <SDL.h>
#if defined(_M_X64)
#include <intrin.h>
#elif defined(__x86_64__)
#include <cpuid.h>
#endif
#endif

#include "librecomp/game.hpp"
#include "librecomp/rsp.hpp"
#include "ultramodern/config.hpp"
#include "ultramodern/ultramodern.hpp"

#include <atomic>
#include <chrono>
#include <cinttypes>
#include <cstdlib>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <limits>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <csignal>
#include <cerrno>
#if defined(__linux__) && !defined(__ANDROID__)
#include <execinfo.h>
#endif
#if defined(__APPLE__)
#include <execinfo.h>
#include <pthread.h>
#endif
#include <unistd.h>
#endif

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <shellapi.h>
#include <DbgHelp.h>
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
#include "netplay/experimental_arguments.hpp"
#endif
#endif

extern RspUcodeFunc dkrAspMain;

namespace {

#ifdef _WIN32
std::atomic_flag g_crash_filter_active = ATOMIC_FLAG_INIT;
std::filesystem::path g_crash_directory;
#endif

bool CommitProfiledSave(const std::filesystem::path& path, const std::vector<char>& bytes) {
    using namespace dkr::runtime::performance_trace;
    using dkr::runtime::saves::CommitOutcome;
    Scope commit_cost(Region::LocalSaveCommit, bytes.size());
    CommitOutcome outcome = CommitOutcome::Rejected;
    const bool accepted = dkr::runtime::saves::commit_runtime_save(path, bytes, &outcome);
    switch (outcome) {
    case CommitOutcome::Written:
        commit_cost.set_save_outcome("written");
        break;
    case CommitOutcome::Deferred:
        commit_cost.set_save_outcome("deferred");
        break;
    case CommitOutcome::Suppressed:
        commit_cost.set_save_outcome("suppressed");
        break;
    case CommitOutcome::Rejected:
        commit_cost.set_save_outcome("rejected");
        break;
    }
    return accepted;
}

bool ConfigurePersistentRuntimeLog(const std::filesystem::path& config_directory) {
    if (!dkr::runtime::support::diagnostic_logging_enabled()) {
        return true;
    }
    std::error_code error;
    const std::filesystem::path& log_directory = dkr::runtime::support::log_directory();
    std::filesystem::create_directories(log_directory, error);
    if (error) {
        return false;
    }
    const bool rotated = dkr::runtime::support::history::rotate(log_directory);
    const std::filesystem::path current =
        rotated ? log_directory / "runtime.log" : dkr::online_performance::fallback_log(log_directory);
    if (current.empty())
        return false;
#ifdef _WIN32
    FILE* stream = nullptr;
    if (_wfreopen_s(&stream, current.c_str(), L"w", stderr) != 0 || stream == nullptr) {
        return false;
    }
#else
    if (std::freopen(current.c_str(), "w", stderr) == nullptr) {
        return false;
    }
#endif
    dkr::online_performance::protect_log(stderr);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    if (!rotated) {
        dkr::runtime::support::history::prune(log_directory / "history");
        std::fprintf(stderr, "[boot][logging] current log busy; separate instance log=%s\n", current.string().c_str());
    }
#if defined(__ANDROID__) || defined(DKR_IOS)
    // RT64 writes GPU/driver identification to stdout. Keep it in the same
    // private log as startup errors so phone users can export both together.
    dup2(STDERR_FILENO, STDOUT_FILENO);
#endif
    std::fprintf(stderr, "[boot] DKR-R %s persistent runtime log\n", DKR_RELEASE_VERSION);
    dkr::crash_reports::refresh_native_context(true);
    return true;
}

std::filesystem::path DefaultConfigDirectory(const char* executable_argument) {
    (void)executable_argument;
    const auto& executable_directory = dkr::runtime::portable::application_directory();
    if (dkr::runtime::portable::enabled_at_startup()) {
        return executable_directory / "dkr-runtime-data";
    }
#if defined(DKR_IOS)
    // Files-visible sandbox, not the signed bundle.
    return dkr::runtime::ios::documents_directory() / "DKR-R";
#endif
#if defined(_WIN32)
    if (const char* app_data = std::getenv("APPDATA"); app_data != nullptr && *app_data != '\0') {
        return std::filesystem::path(app_data) / "DKRPort";
    }
#else
    if (const char* xdg_config = std::getenv("XDG_CONFIG_HOME"); xdg_config != nullptr && *xdg_config != '\0') {
        return std::filesystem::path(xdg_config) / "dkr-port";
    }
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        return std::filesystem::path(home) / ".config" / "dkr-port";
    }
#endif
    return executable_directory / "dkr-runtime-data";
}

std::vector<std::filesystem::path> RecoverySaveLocations(const char* executable_argument) {
    // Read-only, bounded discovery of the known legacy locations. In particular
    // do not search the user's home directory or every previous download folder.
    std::vector<std::filesystem::path> roots;
    std::error_code ec;
    const auto executable = std::filesystem::absolute(std::filesystem::u8path(executable_argument), ec);
    if (!ec)
        roots.push_back(executable.parent_path() / "dkr-runtime-data");
    roots.push_back(dkr::runtime::portable::application_directory() / "dkr-runtime-data");
#if defined(_WIN32)
    if (const char* app_data = std::getenv("APPDATA"); app_data && *app_data)
        roots.emplace_back(std::filesystem::path(app_data) / "DKRPort");
#else
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        roots.emplace_back(std::filesystem::path(xdg) / "dkr-port");
    if (const char* user_home = std::getenv("HOME"); user_home && *user_home)
        roots.emplace_back(std::filesystem::path(user_home) / ".config" / "dkr-port");
    if (const char* app_image = std::getenv("APPIMAGE"); app_image && *app_image)
        roots.emplace_back(std::filesystem::path(app_image).parent_path() / "dkr-runtime-data");
#endif
    const auto working = std::filesystem::current_path(ec);
    if (!ec)
        roots.push_back(working); // only known save subdirectories are scanned
    return roots;
}

RspExitReason EmptyAudioTask(std::uint8_t*, std::uint32_t) {
    return RspExitReason::Broke;
}

RspUcodeFunc* GetRspMicrocode(const OSTask* task) {
    if (task->t.type == M_AUDTASK && task->t.ucode == dkr::runtime::revision_addresses::current().AspMainTextStart) {
        // DKR can submit a zero-command audio frame when the host-reported AI
        // queue already satisfies the synthesizer's requested frame size. The
        // original scheduler treats that as completed work; entering the ABI
        // dispatcher with a zero-byte list would DMA and execute stale memory.
        if (task->t.data_size == 0) {
            return EmptyAudioTask;
        }
        return +[](std::uint8_t* rdram, std::uint32_t ucode_address) { return dkrAspMain(rdram, ucode_address); };
    }
    std::fprintf(stderr,
                 "[boot][rsp] unsupported task type=%u flags=0x%08X "
                 "ucode=0x%08X ucode_size=%u ucode_data=0x%08X data=0x%08X data_size=%u\n",
                 task->t.type, task->t.flags, task->t.ucode, task->t.ucode_size, task->t.ucode_data, task->t.data_ptr,
                 task->t.data_size);
    return nullptr;
}

std::mutex runtime_error_mutex;
std::string runtime_error_text;

void MessageBox(const char* message) {
    std::fprintf(stderr, "[boot][runtime-error] %s\n", message);
    {
        std::scoped_lock lock(runtime_error_mutex);
        if (runtime_error_text.empty())
            runtime_error_text = message;
    }
#if defined(__ANDROID__)
    const auto failure = dkr::runtime::graphics_health::failure.load();
    if (failure == 0)
        dkr::runtime::android::report_graphics_failure(message);
#endif
}

std::string GetThreadName(const OSThread* thread) {
    return "DKR-" + std::to_string(thread->id);
}

#ifdef _WIN32
void WriteWindowsMinidump(EXCEPTION_POINTERS* exception) {
    if (!dkr::runtime::support::crash_dumps_enabled() || g_crash_directory.empty()) {
        return;
    }
    SYSTEMTIME time{};
    GetSystemTime(&time);
    wchar_t name[96]{};
    swprintf_s(name, L"DKR-R-crash-%04u%02u%02u-%02u%02u%02u.dmp", time.wYear, time.wMonth, time.wDay, time.wHour,
               time.wMinute, time.wSecond);
    const std::filesystem::path path = g_crash_directory / name;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }
    MINIDUMP_EXCEPTION_INFORMATION information{};
    information.ThreadId = GetCurrentThreadId();
    information.ExceptionPointers = exception;
    information.ClientPointers = FALSE;
    const BOOL written =
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, MiniDumpWithIndirectlyReferencedMemory,
                          exception != nullptr ? &information : nullptr, nullptr, nullptr);
    CloseHandle(file);
    std::fprintf(stderr, "[boot][crash] minidump=%ls status=%s\n", path.c_str(), written ? "written" : "failed");
}

LONG WINAPI RuntimeCrashFilter(EXCEPTION_POINTERS* exception) {
    if (g_crash_filter_active.test_and_set()) {
        Sleep(5000);
        return EXCEPTION_EXECUTE_HANDLER;
    }
    HANDLE process = GetCurrentProcess();
    SymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME | SYMOPT_LOAD_LINES);
    SymInitialize(process, nullptr, TRUE);

    const DWORD64 fault_address = reinterpret_cast<DWORD64>(exception->ExceptionRecord->ExceptionAddress);
    std::fprintf(stderr, "[boot][crash] exception=0x%08lX address=0x%016llX\n",
                 exception->ExceptionRecord->ExceptionCode, static_cast<unsigned long long>(fault_address));
    WriteWindowsMinidump(exception);
    if (exception->ExceptionRecord->NumberParameters >= 2U) {
        const ULONG_PTR operation = exception->ExceptionRecord->ExceptionInformation[0];
        const char* operation_name = operation == 0U   ? "read"
                                     : operation == 1U ? "write"
                                     : operation == 8U ? "execute"
                                                       : "unknown";
        std::fprintf(stderr,
                     "[boot][crash] memory-operation=%s(%llu) "
                     "memory-address=0x%016llX\n",
                     operation_name, static_cast<unsigned long long>(operation),
                     static_cast<unsigned long long>(exception->ExceptionRecord->ExceptionInformation[1]));
    }
    dkr::crash_reports::print_native_frame(fault_address, 0);
    std::fprintf(stderr,
                 "[boot][crash] registers rcx=0x%016llX rdx=0x%016llX "
                 "r8=0x%016llX r9=0x%016llX rsp=0x%016llX\n",
                 static_cast<unsigned long long>(exception->ContextRecord->Rcx),
                 static_cast<unsigned long long>(exception->ContextRecord->Rdx),
                 static_cast<unsigned long long>(exception->ContextRecord->R8),
                 static_cast<unsigned long long>(exception->ContextRecord->R9),
                 static_cast<unsigned long long>(exception->ContextRecord->Rsp));
    std::fprintf(stderr,
                 "[boot][crash] registers rax=0x%016llX rbx=0x%016llX "
                 "rbp=0x%016llX rsi=0x%016llX rdi=0x%016llX\n",
                 static_cast<unsigned long long>(exception->ContextRecord->Rax),
                 static_cast<unsigned long long>(exception->ContextRecord->Rbx),
                 static_cast<unsigned long long>(exception->ContextRecord->Rbp),
                 static_cast<unsigned long long>(exception->ContextRecord->Rsi),
                 static_cast<unsigned long long>(exception->ContextRecord->Rdi));
    std::fprintf(stderr,
                 "[boot][crash] registers r10=0x%016llX r11=0x%016llX "
                 "r12=0x%016llX r13=0x%016llX r14=0x%016llX "
                 "r15=0x%016llX rip=0x%016llX\n",
                 static_cast<unsigned long long>(exception->ContextRecord->R10),
                 static_cast<unsigned long long>(exception->ContextRecord->R11),
                 static_cast<unsigned long long>(exception->ContextRecord->R12),
                 static_cast<unsigned long long>(exception->ContextRecord->R13),
                 static_cast<unsigned long long>(exception->ContextRecord->R14),
                 static_cast<unsigned long long>(exception->ContextRecord->R15),
                 static_cast<unsigned long long>(exception->ContextRecord->Rip));

    CONTEXT context = *exception->ContextRecord;
    STACKFRAME64 frame{};
    frame.AddrPC.Offset = context.Rip;
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrFrame.Offset = context.Rbp;
    frame.AddrFrame.Mode = AddrModeFlat;
    frame.AddrStack.Offset = context.Rsp;
    frame.AddrStack.Mode = AddrModeFlat;

    alignas(SYMBOL_INFO) unsigned char symbol_storage[sizeof(SYMBOL_INFO) + MAX_SYM_NAME]{};
    auto* symbol = reinterpret_cast<SYMBOL_INFO*>(symbol_storage);
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = MAX_SYM_NAME;

    for (unsigned index = 0; index < 32; ++index) {
        if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, GetCurrentThread(), &frame, &context, nullptr,
                         SymFunctionTableAccess64, SymGetModuleBase64, nullptr) ||
            frame.AddrPC.Offset == 0) {
            break;
        }
        DWORD64 displacement = 0;
        dkr::crash_reports::print_native_frame(frame.AddrPC.Offset, index + 1);
        if (SymFromAddr(process, frame.AddrPC.Offset, &displacement, symbol)) {
            std::fprintf(stderr, "[boot][crash] #%u %s+0x%llX\n", index, symbol->Name,
                         static_cast<unsigned long long>(displacement));
        } else {
            std::fprintf(stderr, "[boot][crash] #%u 0x%016llX\n", index,
                         static_cast<unsigned long long>(frame.AddrPC.Offset));
        }
        IMAGEHLP_LINE64 line{};
        line.SizeOfStruct = sizeof(line);
        DWORD line_displacement = 0;
        if (SymGetLineFromAddr64(process, frame.AddrPC.Offset, &line_displacement, &line)) {
            std::fprintf(stderr, "[boot][crash]     %s:%lu+0x%lX\n", line.FileName, line.LineNumber, line_displacement);
        }
    }
    SymCleanup(process);
    return EXCEPTION_EXECUTE_HANDLER;
}

#else

void RuntimeSignalHandler(int signal_number, siginfo_t* information, void* context) {
#if defined(__linux__) && !defined(__ANDROID__)
    dkr::crash_reports::fatal_signal(signal_number, information, context);
#else
    (void)context;
    // Only async-signal-safe calls from here on: preformatted buffers and write(2).
    // backtrace() and backtrace_symbols_fd() are the usual accepted exceptions on Apple.
    namespace text = dkr::crash_reports::signal_safe;
    char line[256];
    constexpr std::size_t capacity = sizeof line - 1;
    std::size_t size = text::append_text(line, 0, capacity, "[boot][crash] signal=");
    size = text::append_number(line, size, capacity, static_cast<std::uint64_t>(signal_number), 10);
    if (information != nullptr) {
        size = text::append_text(line, size, capacity, " memory-address=0x");
        size = text::append_number(line, size, capacity, reinterpret_cast<std::uintptr_t>(information->si_addr), 16);
    }
#if defined(__APPLE__)
    std::uint64_t thread_id = 0;
    pthread_threadid_np(nullptr, &thread_id);
    size = text::append_text(line, size, capacity, " thread=");
    size = text::append_number(line, size, capacity, thread_id, 10);
    size = text::append_text(line, size, capacity, pthread_main_np() != 0 ? " main=1" : " main=0");
    char name[32] = {};
    if (pthread_getname_np(pthread_self(), name, sizeof name) == 0 && name[0] != '\0') {
        size = text::append_text(line, size, capacity, " thread-name=");
        size = text::append_name(line, size, capacity, name, sizeof name - 1);
    }
#endif
    line[size++] = '\n';
    (void)!write(STDERR_FILENO, line, size);
#if defined(__APPLE__)
    // Innermost frame first, signal handler frames included. Names only: no
    // image paths, so nothing here carries a user name.
    static const char header[] = "[boot][crash] backtrace follows (image, address, symbol + offset)\n";
    (void)!write(STDERR_FILENO, header, sizeof header - 1);
    void* frames[64];
    const int count = backtrace(frames, 64);
    if (count > 0)
        backtrace_symbols_fd(frames, count, STDERR_FILENO);
#endif
    _exit(128 + signal_number);
#endif
}

void InstallRuntimeSignalHandlers() {
    struct sigaction action {};
    action.sa_sigaction = RuntimeSignalHandler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESETHAND | SA_SIGINFO;
    for (const int signal_number : {SIGSEGV, SIGABRT, SIGFPE, SIGILL}) {
        sigaction(signal_number, &action, nullptr);
    }
}

#endif

struct LaunchOptions {
    std::filesystem::path rom_path;
    std::filesystem::path config_directory;
    std::string lab_digest, course_digest, course_identity;
    unsigned timeout_seconds = 0;
    bool online_host = false;
    std::string online_join;
    dkr::runtime::time_trial::Mode time_trial = dkr::runtime::time_trial::Mode::None;
    std::filesystem::path replay_path;
    std::filesystem::path ghost_replay;
    std::filesystem::path ghost_export;
    enum class Scenery { Default, Legacy, Detail };
    Scenery adventure_scenery = Scenery::Default;
    // Developer prototype, off by default (eight_humans/policy.hpp).
    dkr::runtime::eight_humans::Mode eight_humans = dkr::runtime::eight_humans::Mode::Off;
    std::string time_trial_track;
    std::filesystem::path time_trial_map;
    dkr::runtime::time_trial::Adventure adventure = dkr::runtime::time_trial::Adventure::None;
    unsigned time_trial_racer = dkr::runtime::time_trial::kDiddy;
    const dkr::runtime::time_trial::Course* time_trial_course = &dkr::runtime::time_trial::kCourses.front();
    dkr::runtime::time_trial::Vehicle time_trial_vehicle = dkr::runtime::time_trial::Vehicle::Car;
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
    std::filesystem::path bootstrap_output;
    std::filesystem::path owned_check_invite;
    bool owned_check_host = false;
    unsigned owned_check_players = 2;
#endif
};

bool ParseLaunchOptions(int argc, char** argv, LaunchOptions& options, std::string& error) {
    // A Lab child has exactly one purpose. No positional fallbacks, network,
    // trial, bootstrap or alternate launch modes can be combined with it.
    const bool bundled = argc > 1 && std::string_view(argv[1]) == "--track-lab-race";
    if (bundled || (argc > 1 && std::string_view(argv[1]) == "--cmc-lab-test")) {
        if (argc != (bundled ? 8 : 7) || (bundled && std::string_view(argv[7]).size() != 64) ||
            std::string_view(argv[3]) != "--config" || std::string_view(argv[5]) != "--rom") {
            error = "Invalid CMC Lab launch arguments.";
            return false;
        }
        options.lab_digest = argv[2];
        if (bundled)
            options.course_digest = argv[7];
        try {
            options.config_directory = dkr::mods::utf8_path(argv[4]);
            options.rom_path = dkr::mods::utf8_path(argv[6]);
            if (!options.rom_path.is_absolute()) {
                error = "Select a supported local ROM before testing.";
                return false;
            }
            dkr::cmc_lab::TestProfile::verify_launch(options.config_directory, options.lab_digest, DKR_RELEASE_VERSION,
                                                     bundled);
        } catch (const std::exception&) {
            error = "CMC Lab could not verify this test. Review the build again.";
            return false;
        }
        return true;
    }
    unsigned positional_index = 0;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument = argv[index];
        auto require_value = [&](const char* option) -> const char* {
            if (index + 1 >= argc) {
                error = std::string(option) + " requires a value.";
                return nullptr;
            }
            return argv[++index];
        };

        if (argument == "--rom") {
            const char* value = require_value("--rom");
            if (value == nullptr) {
                return false;
            }
            options.rom_path = std::filesystem::u8path(value);
        } else if (argument == "--config") {
            const char* value = require_value("--config");
            if (value == nullptr) {
                return false;
            }
            options.config_directory = std::filesystem::u8path(value);
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
        } else if (argument == "--rollback-bootstrap-output") {
            const char* value = require_value("--rollback-bootstrap-output");
            if (!value)
                return false;
            options.bootstrap_output = std::filesystem::u8path(value);
        } else if (argument == "--self-test-owned-host" || argument == "--self-test-owned-join") {
            const char* value = require_value(argv[index]);
            if (!value)
                return false;
            if (!options.owned_check_invite.empty()) {
                error = "Only one owned check role is allowed.";
                return false;
            }
            options.owned_check_host = argument == "--self-test-owned-host";
            options.owned_check_invite = std::filesystem::u8path(value);
        } else if (argument == "--self-test-owned-players") {
            const char* value = require_value("--self-test-owned-players");
            if (!value)
                return false;
            if (value[0] < '2' || value[0] > '8' || value[1]) {
                error = "Owned check requires 2 to 8 players.";
                return false;
            }
            options.owned_check_players = unsigned(value[0] - '0');
#endif
        } else if (argument == "--verify-adventure-legacy-scenery" || argument == "--verify-adventure-detail") {
            using Scenery = decltype(options.adventure_scenery);
            if (options.adventure_scenery != Scenery::Default) {
                error = "Select one Full Game verification profile.";
                return false;
            }
            options.adventure_scenery = argument == "--verify-adventure-detail" ? Scenery::Detail : Scenery::Legacy;
        } else if (argument == "--experimental-eight-humans") {
            const char* value = require_value("--experimental-eight-humans");
            if (!value)
                return false;
            const auto mode = dkr::runtime::eight_humans::parse_mode(value);
            if (!mode) {
                error = "--experimental-eight-humans requires off, scripted or all.";
                return false;
            }
            options.eight_humans = *mode;
        } else if (argument == "--adventure-category") {
            const char* value = require_value("--adventure-category");
            if (!value)
                return false;
            options.adventure = dkr::runtime::time_trial::adventure_for(value);
            if (options.adventure == dkr::runtime::time_trial::Adventure::None) {
                error = "Choose any-percent, 100-percent or all-trophy-races.";
                return false;
            }
        } else if (argument == "--time-trial-track" || argument == "--time-trial-map") {
            const char* value = require_value(argv[index]);
            if (!value)
                return false;
            if (argument == "--time-trial-track")
                options.time_trial_track = value;
            else
                options.time_trial_map = std::filesystem::u8path(value);
        } else if (argument == "--time-trial-ghost") {
            const char* value = require_value("--time-trial-ghost");
            if (!value)
                return false;
            options.ghost_replay = std::filesystem::u8path(value);
        } else if (argument == "--export-time-trial-ghost") {
            const char* value = require_value("--export-time-trial-ghost");
            if (!value)
                return false;
            options.ghost_export = std::filesystem::u8path(value);
        } else if (argument == "--time-trial-course") {
            const char* value = require_value("--time-trial-course");
            if (!value)
                return false;
            options.time_trial_course = dkr::runtime::time_trial::course_for(value);
            if (!options.time_trial_course) {
                error = "Choose a supported retail Time Trial course.";
                return false;
            }
        } else if (argument == "--time-trial-vehicle") {
            const char* value = require_value("--time-trial-vehicle");
            if (!value)
                return false;
            namespace trial = dkr::runtime::time_trial;
            const auto found = std::find(trial::kVehicleIds.begin(), trial::kVehicleIds.end(), std::string_view(value));
            if (found == trial::kVehicleIds.end()) {
                error = "Time Trial vehicle must be car, hovercraft or plane.";
                return false;
            }
            options.time_trial_vehicle = static_cast<trial::Vehicle>(found - trial::kVehicleIds.begin());
        } else if (argument == "--time-trial-racer") {
            const char* value = require_value("--time-trial-racer");
            if (!value)
                return false;
            if (value[0] < '0' || value[0] > '9' || value[1]) {
                error = "Time Trial racer must be an ID from 0 to 9.";
                return false;
            }
            options.time_trial_racer = unsigned(value[0] - '0');
        } else if (argument == "--record-time-trial" || argument == "--self-test-time-trial" ||
                   argument == "--verify-time-trial" || argument == "--watch-time-trial") {
            using dkr::runtime::time_trial::Mode;
            const char* value = require_value(argv[index]);
            if (!value)
                return false;
            if (options.time_trial != Mode::None) {
                error = "Select one Time Trial action.";
                return false;
            }
            options.time_trial = argument == "--record-time-trial"      ? Mode::Record
                                 : argument == "--self-test-time-trial" ? Mode::SelfTest
                                 : argument == "--verify-time-trial"    ? Mode::Verify
                                                                        : Mode::Watch;
            options.replay_path = std::filesystem::u8path(value);
        } else if (argument == "--timeout") {
            const char* value = require_value("--timeout");
            if (value == nullptr) {
                return false;
            }
            try {
                const unsigned long parsed = std::stoul(value);
                if (parsed > std::numeric_limits<unsigned>::max()) {
                    throw std::out_of_range("timeout");
                }
                options.timeout_seconds = static_cast<unsigned>(parsed);
            } catch (...) {
                error = "--timeout requires a non-negative whole number.";
                return false;
            }
        } else if (argument == "--online-invite") {
            if (argc != 3 || index != 1 || (options.online_join = dkr::library_ui::invites::parse(argv[2])).empty()) {
                error = "Invalid or expired invitation. Ask for a new link.";
                return false;
            }
            ++index;
        } else if (argument == "--online-host") {
            options.online_host = true;
        } else if (argument == "--online-join") {
            const char* value = require_value("--online-join");
            if (value == nullptr) {
                return false;
            }
            if (!options.online_join.empty() || options.online_host || std::string_view(value).size() != 5) {
                error = "Supply one five-character Quick Join code.";
                return false;
            }
            options.online_join = value;
        } else if (argument.starts_with("--")) {
            error = "Unknown DKR-R option: " + std::string(argument);
            return false;
        } else {
            // Preserve the original positional invocation for developer and
            // diagnostic scripts: ROM, config directory, optional timeout.
            if (positional_index == 0U) {
                options.rom_path = std::filesystem::u8path(argv[index]);
            } else if (positional_index == 1U) {
                options.config_directory = std::filesystem::u8path(argv[index]);
            } else if (positional_index == 2U) {
                try {
                    const unsigned long parsed = std::stoul(argv[index]);
                    if (parsed > std::numeric_limits<unsigned>::max()) {
                        throw std::out_of_range("timeout");
                    }
                    options.timeout_seconds = static_cast<unsigned>(parsed);
                } catch (...) {
                    error = "The timeout must be a non-negative whole number.";
                    return false;
                }
            } else {
                error = "Too many positional arguments.";
                return false;
            }
            ++positional_index;
        }
    }
    if (options.config_directory.empty()) {
        options.config_directory = DefaultConfigDirectory(argv[0]);
    }
    return true;
}

bool PrepareCanonicalRomPath(std::filesystem::path& rom_path, dkr::runtime::rom::Identity& identity,
                             const std::filesystem::path& config_directory, std::string& error) {
    if (identity.byte_order == dkr::runtime::rom::ByteOrder::BigEndian) {
        return true;
    }
    std::filesystem::path canonical_path;
    if (!dkr::runtime::rom::materialize_canonical(rom_path, identity, config_directory / "rom-cache", canonical_path,
                                                  error)) {
        return false;
    }
    rom_path = canonical_path;
    identity = dkr::runtime::rom::inspect(rom_path);
    if (!identity.supported() || identity.byte_order != dkr::runtime::rom::ByteOrder::BigEndian) {
        error = "The prepared ROM cache did not retain the selected revision.";
        return false;
    }
    std::fprintf(stderr, "[boot][rom] normalised selected ROM into the local big-endian cache\n");
    error.clear();
    return true;
}

} // namespace

bool RelaunchApplication(int argc, char** argv) {
#if defined(DKR_IOS)
    (void)argc;
    (void)argv;
    // The sandbox rejects execv. main() exits and the icon starts a new process.
    std::fprintf(stderr, "[boot][restart] quitting so the icon can start a new process\n");
    return true;
#elif defined(_WIN32)
    try {
        auto executable = dkr::updates::application_executable();
        auto root = dkr::updates::application_directory();
        auto launcher = root / "DKR-R.exe";
        if (!std::filesystem::is_regular_file(launcher))
            launcher = executable;
        std::vector<std::string> arguments;
        for (int i = 1; i < argc; ++i)
            arguments.emplace_back(argv[i]);
        dkr::updates::Child next(launcher, arguments, root);
        return true;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "[boot][restart] %s\n", error.what());
        return false;
    }
#else
    if (argc <= 0 || argv == nullptr || argv[0] == nullptr) {
        return false;
    }
    std::error_code error;
    const std::filesystem::path executable = std::filesystem::absolute(std::filesystem::u8path(argv[0]), error);
    const std::string executable_utf8 = error ? std::string(argv[0]) : executable.string();
    execv(executable_utf8.c_str(), argv);
    std::fprintf(stderr, "[boot][restart] execv failed: errno=%d\n", errno);
    return false;
#endif
}

int DkrMain(int argc, char** argv) {
#if DKR_RUNTIME_HAS_RT64
    if (argc == 4 && std::string_view(argv[1]) == dkr::runtime::graphics_launch::probe_argument) {
#if defined(_WIN32)
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#endif
        return dkr::runtime::graphics_launch::run_probe(argv[2], std::filesystem::u8path(argv[3]));
    }
#endif
    dkr::updates::remember_arguments(argc, argv);
#if !defined(__ANDROID__) && !defined(DKR_IOS)
    // Hold a shared lock for normal play, including multiple local instances.
    // The external updater must obtain exclusive access before any replacement.
    std::unique_ptr<dkr::updates::InstallLock> application_update_lock;
    dkr::online_stability::ProcessServices process_services([] {
        // Leave the session here, while WebRTC and the CRT are intact. Left to
        // ~DirectSession (a namespace-scope object) the departure pump runs
        // during static destruction, after libdatachannel's own statics are gone.
        dkr::runtime::netplay::session().disconnect("The racer application closed.");
        dkr::crash_reports::shutdown();
        dkr::online_stability::retire_store_http();
        dkr::online::shutdown_account();
    });
    try {
        auto executable = dkr::updates::application_executable();
#if defined(__APPLE__)
        auto install_root = executable.parent_path().parent_path().parent_path();
        if (install_root.extension() == ".app")
            application_update_lock =
                std::make_unique<dkr::updates::InstallLock>(install_root.parent_path(), 5000, true);
#else
        auto install_root = dkr::updates::application_directory();
        if (std::filesystem::is_regular_file(install_root / "assets/updates/install.json") || std::getenv("APPIMAGE"))
            application_update_lock = std::make_unique<dkr::updates::InstallLock>(install_root, 5000, true);
#endif
    } catch (const std::exception& error) {
        std::fprintf(stderr, "[updates][startup-lock] %s\n", error.what());
        return 6;
    }
#endif
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
#if defined(DKR_IOS)
    dkr::runtime::ios::configure_session();
    dkr::runtime::ios::prepare_storage();
#endif
    dkr::runtime::portable::configure(argv[0]);
#if defined(__ANDROID__)
    std::set_terminate([] {
        // Preserve the exception's cause in the user-exportable log, then let
        // Android capture the native tombstone through its own signal handler.
        try {
            if (const auto failure = std::current_exception())
                std::rethrow_exception(failure);
            std::fprintf(stderr, "[boot][android] terminate without an active exception\n");
        } catch (const std::exception& error) {
            std::fprintf(stderr, "[boot][android] unhandled exception: %s\n", error.what());
        } catch (...) {
            std::fprintf(stderr, "[boot][android] unhandled non-standard exception\n");
        }
        std::fflush(stderr);
        std::abort();
    });
#endif
    dkr::runtime::startup_performance::mark("process-entry");
    std::fprintf(stderr, "[lobby-stability][build] version=%s contract=%s\n", DKR_RELEASE_VERSION,
                 DKR_LOBBY_STABILITY_CONTRACT);
#if defined(_WIN32)
    SetUnhandledExceptionFilter(RuntimeCrashFilter);
    if (argc == 4 && std::string_view(argv[1]) == "--self-test-install-layout") {
        const auto expected = std::filesystem::u8path(argv[2]);
        const auto& root = dkr::runtime::portable::application_directory();
        std::error_code error;
        bool passed = std::filesystem::equivalent(root, expected, error) && !error;
        const bool portable_expected = std::string_view(argv[3]) == "on";
        passed = passed && (std::string_view(argv[3]) == "on" || std::string_view(argv[3]) == "off") &&
                 dkr::runtime::portable::enabled_at_startup() == portable_expected &&
                 dkr::runtime::portable::marker_path() == root / "portable.txt";
        if (portable_expected)
            passed = passed && DefaultConfigDirectory(argv[0]) == root / "dkr-runtime-data";
        for (const auto* file :
             {"DKR-R.exe", "libexec/dkr-r/DKR-R-Runtime.exe", "libexec/dkr-r/DKR-R-ModWorker.exe",
              "libexec/dkr-r/DKR-R-Updater.exe", "libexec/dkr-r/DKR-R-InputHost.exe",
              "assets/ui/Icons/DKR-R-Spinning-Icon.png", "assets/ui/Backgrounds/DKR-R-Launcher-Background.png",
              "assets/ui/CustomTrackBackgrounds/rt64.json", "assets/controllers/gamecontrollerdb.txt"})
            passed = passed && std::filesystem::is_regular_file(root / file);
        std::fprintf(stderr,
                     "[test][install-layout] %s: public root, private runtime, assets, helpers and portable route\n",
                     passed ? "PASS" : "FAILED");
        return passed ? 0 : 1;
    }
#endif

    if (argc >= 2 && std::string_view(argv[1]) == "--self-test-pak") {
        const std::filesystem::path test_directory =
            argc >= 3 ? std::filesystem::u8path(argv[2]) : DefaultConfigDirectory(argv[0]) / "pak-self-test";
        std::string error;
        if (!dkr::runtime::pak::self_test(test_directory, error)) {
            std::fprintf(stderr, "[test][pak] FAILED: %s\n", error.c_str());
            return 1;
        }
        std::fprintf(stderr, "[test][pak] PASS: round-trip and backup recovery\n");
        return 0;
    }

#if DKR_RUNTIME_HAS_RT64
    if (argc >= 3 && std::string_view(argv[1]) == "--self-test-hud-settings") {
        const bool passed = dkr::runtime::hud::self_test_basic_settings(std::filesystem::u8path(argv[2]));
        std::fprintf(stderr,
                     "[test][hud-settings] %s: preset switching, restart, custom suppression and save failure\n",
                     passed ? "PASS" : "FAILED");
        return passed ? 0 : 1;
    }
    if (argc == 3 && std::string_view(argv[1]) == "--self-test-settings") {
        const bool written = dkr::runtime::ui::self_test_settings(std::filesystem::u8path(argv[2]));
        std::fprintf(stderr, "[test][settings] %s: settings file loaded and written back\n",
                     written ? "PASS" : "FAILED");
        return written ? 0 : 1;
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--self-test-input-switch") {
        const std::filesystem::path test_directory =
            argc >= 3 ? std::filesystem::u8path(argv[2]) : DefaultConfigDirectory(argv[0]) / "input-switch-self-test";
        std::filesystem::create_directories(test_directory);
        dkr::runtime::platform::configure_input(test_directory);
        dkr::runtime::platform::set_requested_input_backend(dkr::runtime::platform::InputBackend::SDL2Compatibility);
        if (!dkr::runtime::platform::initialise()) {
            std::fprintf(stderr, "[test][input-switch] FAILED: platform initialization\n");
            return 1;
        }
        constexpr Uint32 kInvariantSubsystems = SDL_INIT_VIDEO | SDL_INIT_AUDIO;
        constexpr Uint32 kControllerSubsystems = SDL_INIT_GAMECONTROLLER | SDL_INIT_HAPTIC | SDL_INIT_SENSOR;
        const auto fail = [](const char* reason) {
            std::fprintf(stderr, "[test][input-switch] FAILED: %s (%s)\n", reason,
                         dkr::runtime::platform::input_backend_detail().c_str());
            dkr::runtime::platform::shutdown();
            return 1;
        };
        const auto wait_for_backend = [](auto expected) {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            do {
                dkr::runtime::platform::pump_input_backend_events();
                if (dkr::runtime::platform::active_input_backend() == expected &&
                    !dkr::runtime::platform::input_backend_switch_pending()) {
                    return true;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            } while (std::chrono::steady_clock::now() < deadline);
            return false;
        };
        for (int cycle = 0; cycle < 2; ++cycle) {
            dkr::runtime::platform::set_requested_input_backend(dkr::runtime::platform::InputBackend::SDL3Native);
            if (!wait_for_backend(dkr::runtime::platform::InputBackend::SDL3Native)) {
                return fail("SDL2 to SDL3 handover");
            }
            if ((SDL_WasInit(kInvariantSubsystems) & kInvariantSubsystems) != kInvariantSubsystems) {
                return fail("video or audio subsystem changed during SDL3 handover");
            }
            if ((SDL_WasInit(kControllerSubsystems) & kControllerSubsystems) != 0U) {
                return fail("SDL2 retained controller subsystem ownership");
            }

            dkr::runtime::platform::set_requested_input_backend(
                dkr::runtime::platform::InputBackend::SDL2Compatibility);
            if (!wait_for_backend(dkr::runtime::platform::InputBackend::SDL2Compatibility)) {
                return fail("SDL3 to SDL2 handover");
            }
            if ((SDL_WasInit(kInvariantSubsystems) & kInvariantSubsystems) != kInvariantSubsystems) {
                return fail("video or audio subsystem changed during SDL2 handover");
            }
            if ((SDL_WasInit(kControllerSubsystems) & kControllerSubsystems) != kControllerSubsystems) {
                return fail("SDL2 controller subsystems were not restored");
            }
        }
        dkr::runtime::platform::shutdown();
        std::fprintf(stderr, "[test][input-switch] PASS: two live round trips\n");
        return 0;
    }
#endif

#if DKR_RUNTIME_HAS_RT64
    if (argc == 4 && std::string_view(argv[1]) == "--self-test-rice-pack") {
        const std::filesystem::path source = std::filesystem::u8path(argv[2]);
        const std::filesystem::path test_directory = std::filesystem::u8path(argv[3]);
        dkr::runtime::texture_packs::configure(test_directory);
        std::string status;
        if (!dkr::runtime::texture_packs::import_archive(source, status)) {
            std::fprintf(stderr, "[test][rice] FAILED: %s\n", status.c_str());
            return 1;
        }
        const auto packs = dkr::runtime::texture_packs::snapshot();
        if (packs.size() != 1 || !packs.front().compatible ||
            packs.front().format != dkr::runtime::texture_packs::Format::RiceRt64) {
            std::fprintf(stderr, "[test][rice] FAILED: converted pack did not validate natively.\n");
            return 1;
        }
        const std::string pack_id = packs.front().id;
        const std::filesystem::path managed_path = packs.front().path;
        if (!dkr::runtime::texture_packs::set_hidden(pack_id, true, status) ||
            !dkr::runtime::texture_packs::snapshot().empty()) {
            std::fprintf(stderr, "[test][rice] FAILED: hide-from-list lifecycle failed: %s\n", status.c_str());
            return 1;
        }
        const auto hidden_packs = dkr::runtime::texture_packs::snapshot(true);
        if (hidden_packs.size() != 1 || !hidden_packs.front().hidden) {
            std::fprintf(stderr, "[test][rice] FAILED: hidden pack was not retained for restoration.\n");
            return 1;
        }
        if (!dkr::runtime::texture_packs::set_hidden(pack_id, false, status) ||
            dkr::runtime::texture_packs::snapshot().size() != 1) {
            std::fprintf(stderr, "[test][rice] FAILED: restore-to-list lifecycle failed: %s\n", status.c_str());
            return 1;
        }
        if (!dkr::runtime::texture_packs::delete_managed(pack_id, status) ||
            !dkr::runtime::texture_packs::snapshot(true).empty() || std::filesystem::exists(managed_path)) {
            std::fprintf(stderr, "[test][rice] FAILED: permanent managed deletion failed: %s\n", status.c_str());
            return 1;
        }
        std::fprintf(stderr, "[test][rice] PASS: import, hide, restore and permanent deletion\n");
        return 0;
    }
#endif

    LaunchOptions launch{};
    std::string rom_error;
    if (!ParseLaunchOptions(argc, argv, launch, rom_error)) {
        std::fprintf(stderr,
                     "Usage: DKR-R [rom.z64] [config-directory] [timeout-seconds]\n"
                     "       DKR-R --rom <path> [--config <path>] [--timeout <seconds>]\n"
                     "[boot][arguments] %s\n",
                     rom_error.c_str());
        return 2;
    }
#if DKR_RUNTIME_HAS_RT64 && (defined(__x86_64__) || defined(_M_X64))
    // The generated x86-64 RSP calls the SIMD vector implementation before
    // there is a game frame. Check its actual CPU requirements before boot.
#if defined(_M_X64)
    int features[4]{};
    __cpuid(features, 1);
    const bool has_ssse3 = (features[2] & (1 << 9)) != 0;
#else
    unsigned eax, ebx, ecx, edx;
    const bool has_ssse3 = __get_cpuid(1, &eax, &ebx, &ecx, &edx) && (ecx & bit_SSSE3);
#endif
    if (!has_ssse3 || SDL_HasSSE41() != SDL_TRUE) {
        constexpr auto message =
            "This x64 build requires CPU support for SSSE3 and SSE4.1 to run the Nintendo 64 signal processor.";
        std::fprintf(stderr, "[boot][cpu] %s\n", message);
        if (launch.rom_path.empty() &&
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "DKR-R CPU compatibility", message, nullptr) == 0)
            return dkr::runtime::layout::native_graphics_error_shown;
        return 5;
    }
#endif
    std::filesystem::path& rom_path = launch.rom_path;
    std::filesystem::path launcher_rom_path = rom_path;
    std::shared_ptr<const dkr::mods::PreparedModLaunch> prepared_mods;
    // Resolve an explicitly selected profile root once. Descendant save paths
    // remain subject to the no-link policy; ordinary Android storage aliases
    // and portable roots must not accidentally select another profile later.
    const std::filesystem::path config_directory = std::filesystem::weakly_canonical(launch.config_directory);
    if (argc == 3 && std::string_view(argv[1]) == "--online-invite" &&
        dkr::library_ui::invites::forward(config_directory, argv[2]))
        return 0;
    const unsigned timeout_seconds = launch.timeout_seconds;
    dkr::runtime::eight_humans::configure(launch.eight_humans);
    namespace time_trial = dkr::runtime::time_trial;
    if (launch.adventure != time_trial::Adventure::None && launch.time_trial != time_trial::Mode::Record) {
        std::fprintf(stderr, "[adventure] --adventure-category requires --record-time-trial.\n");
        return 2;
    }
    if (!launch.ghost_export.empty() && launch.time_trial != time_trial::Mode::Verify) {
        std::fprintf(stderr, "[ghost] Export requires --verify-time-trial.\n");
        return 2;
    }
    if (!launch.ghost_replay.empty() &&
        ((launch.time_trial != time_trial::Mode::Record && launch.time_trial != time_trial::Mode::SelfTest) ||
         launch.adventure != time_trial::Adventure::None || !launch.time_trial_track.empty())) {
        std::fprintf(stderr,
                     "[ghost] Select a practice recording. The ghost replay supplies the course and vehicle.\n");
        return 2;
    }
    if (launch.time_trial != time_trial::Mode::None) {
        const auto start_trial = [&] {
            if (!launch.ghost_replay.empty())
                return time_trial::start_ghost(launch.ghost_replay, launch.replay_path, rom_error,
                                               launch.time_trial_racer, launch.time_trial, launch.time_trial_map);
            return time_trial::start(launch.time_trial, launch.replay_path, rom_error, nullptr, launch.time_trial_racer,
                                     *launch.time_trial_course, launch.time_trial_vehicle, launch.adventure,
                                     launch.time_trial_track, launch.time_trial_map, launch.ghost_export);
        };
        if (rom_path.empty() || launch.config_directory.empty() || !config_directory.is_absolute() ||
            std::filesystem::exists(config_directory) || !start_trial()) {
            std::fprintf(stderr, "[time-trial] Requires a ROM, new absolute profile and absolute replay path. %s\n",
                         rom_error.c_str());
            return 2;
        }
    }
    using Scenery = decltype(launch.adventure_scenery);
    if (launch.adventure_scenery != Scenery::Default && !time_trial::supports_legacy_scenery_verification()) {
        std::fprintf(stderr, "[adventure] Scenery profiles require Full Game verification with the v7 rules.\n");
        return 2;
    }
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
    const bool rollback_bootstrap = !launch.bootstrap_output.empty();
    const bool owned_check = !launch.owned_check_invite.empty();
    if (time_trial::active() && (rollback_bootstrap || owned_check)) {
        std::fprintf(stderr, "[time-trial] Time Trial accepts only an offline session.\n");
        return 2;
    }
    if (owned_check && (rollback_bootstrap || rom_path.empty() || !config_directory.is_absolute() ||
                        std::filesystem::exists(config_directory) || !launch.owned_check_invite.is_absolute() ||
                        timeout_seconds < 20 || timeout_seconds > 600)) {
        std::fprintf(
            stderr,
            "[rollback][check] Requires a ROM, NEW absolute profile, absolute invitation file, and a 20-600 second timeout.\n");
        return 2;
    }
    if (rollback_bootstrap) {
        // Reject BEFORE any config/save/profile writes. Only a fresh directory
        // beside the requested image is accepted, never a normal user profile.
        if (rom_path.empty() || !config_directory.is_absolute() || std::filesystem::exists(config_directory) ||
            launch.bootstrap_output.lexically_normal().parent_path() != config_directory.lexically_normal() ||
            !dkr_experimental_bootstrap_arm(launch.bootstrap_output, rom_error)) {
            std::fprintf(stderr, "[rollback-test][prepare] Refusing nonisolated bootstrap directory: %s\n",
                         rom_error.c_str());
            return 2;
        }
    }
#endif
    std::filesystem::create_directories(config_directory);
#if !defined(__ANDROID__) && !defined(__APPLE__)
    // Give normal runtimes a private cache root. The early graphics probe
    // returns before this point and does not read or write player cache files.
    if (const char* setting = std::getenv("DKR_VULKAN_PIPELINE_CACHE"); !setting || std::string_view(setting) != "0") {
        dkr::runtime::android_pipeline_cache::directory = config_directory / "pipeline-cache" / "desktop-v1";
    }
#endif
    {
        dkr::runtime::startup_performance::ScopedPhase phase("support-configure");
        dkr::runtime::support::configure(config_directory);
    }
    bool log_configured = ConfigurePersistentRuntimeLog(config_directory);
    if (!log_configured) {
        std::fprintf(stderr, "[boot][log] could not create the persistent runtime log\n");
    }
    dkr::runtime::startup_performance::mark("persistent-log-ready");
    dkr::crash_reports::start(config_directory, DKR_RELEASE_VERSION);
    if (launch.time_trial != time_trial::Mode::None || !launch.lab_digest.empty()) {
        // Trials and Lab tests use disposable profiles. Managed jobs have no user
        // to answer this dialog, and render jobs must capture only the game.
        dkr::crash_reports::choose(false, false);
    }
    {
        dkr::runtime::startup_performance::ScopedPhase phase("rom-identity-cache-configure");
        dkr::runtime::rom::configure_identity_cache(config_directory);
    }
#if defined(_WIN32)
    g_crash_directory = dkr::runtime::support::crash_dump_directory();
    if (dkr::runtime::support::crash_dumps_enabled()) {
        std::error_code crash_directory_error;
        std::filesystem::create_directories(g_crash_directory, crash_directory_error);
        if (crash_directory_error) {
            g_crash_directory.clear();
        }
    }
#endif
#if !defined(_WIN32) && !defined(__ANDROID__)
    InstallRuntimeSignalHandlers();
#endif
    // Android keeps its own fatal-signal handler: replacing it with _exit
    // suppresses the native tombstone available through ApplicationExitInfo.

    dkr::runtime::rom::Identity rom_identity{};
    bool rom_identified = false;
    if (!rom_path.empty()) {
        if (!dkr::runtime::ValidateRomForLauncher(rom_path, rom_identity, rom_error)) {
            std::fprintf(stderr, "[boot][rom] %s\n", rom_error.c_str());
            return 3;
        }
        if (!PrepareCanonicalRomPath(rom_path, rom_identity, config_directory, rom_error)) {
            std::fprintf(stderr, "[boot][rom] %s\n", rom_error.c_str());
            return 3;
        }
        rom_identified = true;
    }

    {
        dkr::runtime::startup_performance::ScopedPhase phase("pak-save-input-configure");
        dkr::runtime::pak::configure(config_directory);
        dkr::runtime::saves::configure(config_directory);
        if (!time_trial::active() && launch.lab_digest.empty())
            dkr::runtime::saves::configure_recovery_locations(RecoverySaveLocations(argv[0]));
        dkr::runtime::platform::configure_input(config_directory);
#if DKR_RUNTIME_HAS_RT64
        // Custom tracks are user content beside the other imported assets, so
        // they live in the configuration directory rather than next to the
        // executable. Scanning here keeps the registry populated before the
        // first asset table load reaches the Patch Pipeline hooks.
        //
        // Deliberately not "mods": librecomp owns that directory for its own
        // .nrm mod format and reports "Mod is missing a mod.json" for anything
        // else it finds there, which would surface as an error for every user
        // who installs a track.
        dkr::runtime::custom_tracks::scan(config_directory / "custom-tracks");
#endif
    }

    {
        dkr::runtime::startup_performance::ScopedPhase phase("platform-initialise");
        if (!dkr::runtime::platform::initialise()) {
#if DKR_RUNTIME_HAS_RT64
            if (argc == 1 && dkr::runtime::graphics_launch::show_native_warning(
                                 std::string("The Launcher could not start the display system.\n") + SDL_GetError()))
                return dkr::runtime::layout::native_graphics_error_shown;
#endif
            return 4;
        }
    }
    // N64ModernRuntime intentionally leaves its process-wide graphics options
    // value-initialized for applications with a settings frontend. Supply
    // parity-first defaults here so RT64 does not silently remain at 320x240.
    ultramodern::renderer::GraphicsConfig graphics_config{};
    graphics_config.developer_mode = false;
    graphics_config.res_option = ultramodern::renderer::Resolution::Auto;
    graphics_config.wm_option = ultramodern::renderer::WindowMode::Windowed;
    graphics_config.hr_option = ultramodern::renderer::HUDRatioMode::Original;
    graphics_config.api_option = ultramodern::renderer::GraphicsApi::Auto;
    graphics_config.ar_option = ultramodern::renderer::AspectRatio::Original;
    graphics_config.msaa_option = ultramodern::renderer::Antialiasing::None;
    graphics_config.rr_option = ultramodern::renderer::RefreshRate::Original;
    graphics_config.hpfb_option = ultramodern::renderer::HighPrecisionFramebuffer::Auto;
    graphics_config.rr_manual_value = 30;
    graphics_config.ds_option = 1;
#if defined(__ANDROID__)
    // First-run mobile budget. ui::configure below restores saved settings.
    graphics_config.res_option = ultramodern::renderer::Resolution::Original2x;
    graphics_config.hpfb_option = ultramodern::renderer::HighPrecisionFramebuffer::Off;
#endif
    ultramodern::renderer::set_graphics_config(graphics_config);

#if DKR_RUNTIME_HAS_RT64
    {
        dkr::runtime::startup_performance::ScopedPhase phase("ui-configure");
        dkr::runtime::ui::configure(config_directory, !launch.lab_digest.empty());
    }
    if (launch.online_host || !launch.online_join.empty()) {
        // Launcher only: the same CREATE LOBBY / REQUEST TO JOIN a player would press.
        if (!launch.rom_path.empty() || (launch.online_host && !launch.online_join.empty()) ||
            !dkr::runtime::ui::queue_online_launch(launch.online_host, launch.online_join))
            std::fprintf(stderr, "[online][launch] ignored: use --online-host or --online-join <code> "
                                 "(a valid five-character Quick Join code), without a ROM\n");
    }
    if (launch.adventure_scenery != Scenery::Default) {
#if defined(__linux__) && !defined(__ANDROID__)
        // In an isolated v7 retry, automatic CPU fallback switches the game
        // to Accurate after the requested Modern scenery was installed.
        // Keep the Linux verifier on Vulkan like the offline export path,
        // including Mesa software Vulkan. Do not change ordinary play.
        if (launch.time_trial == time_trial::Mode::Verify) {
            auto legacy_config = ultramodern::renderer::get_graphics_config();
            if (legacy_config.api_option == ultramodern::renderer::GraphicsApi::Auto) {
                legacy_config.api_option = ultramodern::renderer::GraphicsApi::Vulkan;
                ultramodern::renderer::set_graphics_config(legacy_config);
            }
        }
#endif
        // Early v7 recordings didn't identify the guest scenery settings. Reproduce the
        // extended scenery profile in the isolated verifier without changing its video mode.
        namespace enh = dkr::runtime::enhancements;
        enh::set_presentation_profile(enh::PresentationProfile::Modern);
        if (launch.adventure_scenery == Scenery::Detail) {
            // The local highest-detail model selector can affect guest state.
            // Keep the authored distances of the default Modern profile.
            enh::set_maximum_detail_enabled(true);
            enh::set_extended_culling_enabled(true);
            std::fprintf(stderr, "[adventure] Verifying with Maximum Detail.\n");
        } else {
            enh::set_view_distance_multiplier(6);
            enh::set_keep_hub_scenery_enabled(true);
            enh::set_keep_track_scenery_enabled(true);
            enh::set_keep_minigame_scenery_enabled(true);
            enh::set_scenery_retention_mode(enh::SceneryRetentionMode::FullForwardView);
            enh::set_animated_scenery_distance_multiplier(enh::kMaximumAnimatedSceneryMultiplier);
            enh::set_billboard_effect_distance_multiplier(enh::kMaximumBillboardEffectMultiplier);
            enh::set_water_lava_detail_multiplier(enh::kMaximumWaterLavaDetailMultiplier);
            std::fprintf(stderr, "[adventure] Verifying with legacy extended scenery.\n");
        }
    }
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
    if (rollback_bootstrap) {
        dkr::runtime::enhancements::set_presentation_profile(dkr::runtime::enhancements::PresentationProfile::Accurate);
        graphics_config.res_option = ultramodern::renderer::Resolution::Original2x;
        graphics_config.api_option = ultramodern::renderer::GraphicsApi::Vulkan;
        ultramodern::renderer::set_graphics_config(graphics_config);
        dkr::runtime::platform::set_master_volume(0.0F);
    }
#endif
    dkr::runtime::ui::reset_lifecycle_request();
    const auto window_started_at = dkr::runtime::startup_performance::Clock::now();
    auto window_handle = dkr::runtime::platform::create_window();
    dkr::runtime::startup_performance::report("window-create", window_started_at);
#if defined(_WIN32) || defined(__APPLE__)
    if (window_handle.window == nullptr) {
#else
    if (window_handle == nullptr) {
#endif
        std::fprintf(stderr, "[boot][window] failed to create the DKR-R window\n");
        const bool shown = argc == 1 && dkr::runtime::graphics_launch::show_native_warning(
                                            std::string("The Launcher could not create a window.\n") + SDL_GetError());
        dkr::runtime::platform::shutdown();
        return shown ? dkr::runtime::layout::native_graphics_error_shown : 4;
    }
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
    if (owned_check) {
        dkr::online_presentation::test_fixture::jointventure_check.store(true);
        auto& online = dkr::runtime::netplay::session();
        // A host without mods can open its signalling socket during configuration.
        const auto* local_signal = std::getenv("DKR_OWNED_CHECK_LOCAL_SIGNAL");
        if (local_signal && std::string_view(local_signal) == "1")
            dkr::online_presentation::test_receive_delay::loopback_signaling.store(true);
        if (!dkr::runtime::ui::configure_owned_online_check(rom_identity, rom_path, launch.owned_check_host,
                                                            launch.owned_check_players, rom_error)) {
            std::fprintf(stderr, "[rollback][check] %s\n", rom_error.c_str());
            dkr::runtime::platform::shutdown();
            return 5;
        }
        dkr::runtime::netplay::links::HandoverQualification handover_check(owned_check);
        auto start_retry_at = std::chrono::steady_clock::time_point{};
        bool joined = launch.owned_check_host, invitation_written = false, ready = false, started = false,
             accepted = false;
        bool connection_test_requested = false, connection_tested = false;
        auto connection_test_deadline = std::chrono::steady_clock::now();
        // DKR_OWNED_CHECK_CHAT=1: once the lobby chat is up each peer sends one fixed message
        // and logs what it receives; the host waits for the exchange before starting the race.
        // DKR_OWNED_CHECK_CHAT=off does the same with the host's chat switched off (expect no
        // chat packets and no received lines).
        const char* chat_check = std::getenv("DKR_OWNED_CHECK_CHAT");
        const bool check_chat =
            chat_check && (std::string_view(chat_check) == "1" || std::string_view(chat_check) == "off");
        const bool chat_off = check_chat && std::string_view(chat_check) == "off";
        if (chat_off && launch.owned_check_host)
            dkr::chat::host_enabled = false;
        // DKR_OWNED_CHECK_PROXY=1 / force: this process (never the saved settings) lets the host
        // hand out relay routes and joiners volunteer to relay; force also makes the host prefer
        // a fresh proxy route over the direct one. Relaying needs three racers.
        if (const char* proxy_check = std::getenv("DKR_OWNED_CHECK_PROXY");
            proxy_check && (std::string_view(proxy_check) == "1" || std::string_view(proxy_check) == "force")) {
            if (launch.owned_check_host)
                dkr::relay::host_enabled = true;
            else
                dkr::relay::volunteer_enabled = true;
            online.set_check_force_proxy(std::string_view(proxy_check) == "force");
            std::fprintf(stderr, "[check][proxy] %s role=%s\n", proxy_check,
                         launch.owned_check_host ? "host" : "joiner");
        }
        bool chat_sent = false;
        std::set<std::uint64_t> chat_seen;
        unsigned chat_received = 0;
        const auto chat_started = std::chrono::steady_clock::now();
        std::optional<std::chrono::steady_clock::time_point> chat_release;
        auto report_at = std::chrono::steady_clock::now();
        // Isolated regression check for a party authority without a controller.
        const auto* observe = std::getenv("DKR_OWNED_CHECK_OBSERVER_HOST");
        const bool observer_host = launch.owned_check_host && observe && std::string_view(observe) == "1";
        const auto deadline =
            std::chrono::steady_clock::now() + std::chrono::seconds(std::getenv("DKR_OWNED_CHECK_CHARACTERS_DIR") ? 600
                                                                    : handover_check.enabled() || observer_host   ? 180
                                                                                                                  : 60);
        while (std::chrono::steady_clock::now() < deadline && !accepted) {
            dkr::runtime::vehicles::lighting::pump_owned_check();
            dkr::runtime::platform::pump_window_events(nullptr);
            const auto state = online.view();
            std::string handover_error;
            const bool handover_ready = handover_check.pulse(&online, handover_error);
            if (!handover_error.empty()) {
                rom_error = handover_error;
                break;
            }
            if (std::chrono::steady_clock::now() >= report_at) {
                std::fprintf(stderr, "[rollback][check] lobby state=%d local=%u status=%s\n", int(state.state),
                             unsigned(state.local_slot), state.status.c_str());
                report_at = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            }
            if (state.state == dkr::runtime::netplay::ConnectionState::Failed) {
                rom_error = state.status;
                break;
            }
            if (launch.owned_check_host && !invitation_written &&
                dkr::runtime::netplay::valid_quick_join_code(state.invite)) {
                if (observer_host) {
                    namespace watch = dkr::runtime::spectators;
                    const auto host = watch::party_link_view(&online);
                    if (!host.enabled || !host.host ||
                        !watch::party_waiting_role(&online, host.local, false, rom_error)) {
                        if (rom_error.empty())
                            rom_error = "A non-racing authority requires a Rollback party.";
                        break;
                    }
                    auto hub = watch::party_link(&online);
                    std::scoped_lock lock(hub->mutex);
                    hub->host_routes_only = true;
                    std::fprintf(stderr, "[party][qualification] host-controller=none routing=host-only\n");
                }
                std::ofstream file(launch.owned_check_invite, std::ios::trunc);
                file << state.invite;
                file.close();
                if (!file) {
                    rom_error = "Cannot write the isolated invitation.";
                    break;
                }
                invitation_written = true;
            }
            if (!joined) {
                std::ifstream file(launch.owned_check_invite);
                std::string invitation;
                file >> invitation;
                if (dkr::runtime::netplay::valid_quick_join_code(invitation)) {
                    const std::string name = dkr::runtime::netplay::check_names::choose();
                    std::fprintf(stderr, "[check][name] %s\n", name.c_str());
                    if (!online.join(invitation, name, rom_error))
                        break;
                    joined = true;
                }
            }
            if (check_chat) {
                const auto channel = dkr::chat::channel(&online);
                const auto view = channel->view();
                if (!chat_sent && view.active && view.known && view.members.size() > 1) {
                    chat_sent = true;
                    const char* role = launch.owned_check_host ? "host" : "joiner";
                    const std::string text =
                        launch.owned_check_host ? "check-chat from the host" : "check-chat from the joiner";
                    std::string chat_error;
                    if (channel->send(text, chat_error))
                        std::fprintf(stderr, "[check][chat] sent role=%s text=\"%s\"\n", role, text.c_str());
                    else
                        std::fprintf(stderr, "[check][chat] send-refused role=%s error=\"%s\"\n", role,
                                     chat_error.c_str());
                }
                for (const auto& message : view.messages)
                    if (message.author != view.local && chat_seen.insert(message.id).second) {
                        ++chat_received;
                        std::fprintf(stderr, "[check][chat] received from=%s text=\"%s\"\n",
                                     view.host ? "joiner" : "host", message.text.c_str());
                    }
                // The host starts the race once it has the joiner's message (or, with chat off,
                // has tried to send), plus a moment for its own message to arrive; or after 25 s.
                if (launch.owned_check_host && !chat_release && chat_sent && (chat_off || chat_received > 0))
                    chat_release = std::chrono::steady_clock::now() + std::chrono::seconds(3);
                if (launch.owned_check_host && !chat_release &&
                    std::chrono::steady_clock::now() - chat_started >= std::chrono::seconds(25))
                    chat_release = std::chrono::steady_clock::now();
            }
            if (state.host)
                for (const auto& pending : state.pending_joins)
                    if (!online.approve_join(pending.request_id, rom_error))
                        break;
            // Roster/save admission can clear Ready after the first call.
            ready = observer_host ||
                    (state.local_slot < state.room.players.size() && state.room.players[state.local_slot].ready);
            if (!ready && (state.state == dkr::runtime::netplay::ConnectionState::Hosting ||
                           state.state == dkr::runtime::netplay::ConnectionState::Lobby)) {
                ready = online.set_ready(true, rom_error);
            }
            if (state.host && ready && handover_ready &&
                state.state == dkr::runtime::netplay::ConnectionState::Hosting && !state.launch_countdown_active &&
                state.launch_stage == dkr::runtime::netplay::LaunchStage::Idle &&
                (!started || std::chrono::steady_clock::now() >= start_retry_at)) {
                unsigned occupants = 0;
                bool all_ready = true;
                for (const auto& racer : state.room.players)
                    if (racer.occupied) {
                        ++occupants;
                        all_ready = all_ready && racer.ready;
                    }
                if (occupants == launch.owned_check_players && all_ready) {
                    // DKR_OWNED_CHECK_CONNECTION_TEST=1: run the Rollback connection check in the
                    // full lobby (the host's Connection panel button) before starting the race.
                    const char* connection_test = std::getenv("DKR_OWNED_CHECK_CONNECTION_TEST");
                    if (connection_test && std::string_view(connection_test) == "1" && !connection_tested) {
                        if (!connection_test_requested) {
                            std::string test_error;
                            connection_test_requested = online.request_connection_test(test_error);
                            connection_test_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
                            if (!connection_test_requested) {
                                std::fprintf(stderr, "[check][connection-test] refused: %s\n", test_error.c_str());
                                connection_tested = true;
                            }
                        } else {
                            const auto result = dkr::runtime::rollback_check::snapshot(&online);
                            if (result.complete || std::chrono::steady_clock::now() >= connection_test_deadline) {
                                std::fprintf(stderr,
                                             "[check][connection-test] complete=%u party=%u rows=%zu status=%s\n",
                                             unsigned(result.complete), unsigned(result.party), result.rows.size(),
                                             result.status.c_str());
                                for (const auto& row : result.rows)
                                    std::fprintf(stderr,
                                                 "[check][connection-test] peer=%s supported=%u sent=%u replies=%u "
                                                 "p95=%.1f errors=%u\n",
                                                 row.name.c_str(), unsigned(row.supported), row.sent, row.replies,
                                                 row.p95, row.errors);
                                connection_tested = true;
                            }
                        }
                    }
                    const bool chat_ready =
                        !check_chat || (chat_release && std::chrono::steady_clock::now() >= *chat_release);
                    if (chat_ready &&
                        (connection_tested || !(connection_test && std::string_view(connection_test) == "1"))) {
                        started = online.request_start(rom_error);
                        start_retry_at = std::chrono::steady_clock::now() + std::chrono::seconds(1);
                    }
                }
            }
            accepted = online.consume_launch_request();
            if (!accepted)
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        if (!accepted) {
            std::fprintf(stderr, "[rollback][check] normal lobby launch failed: %s\n", rom_error.c_str());
            online.disconnect();
            dkr::runtime::platform::shutdown();
            return 5;
        }
        std::fprintf(stderr, "[rollback][check] normal Quick Join/countdown accepted; owners=%u\n",
                     launch.owned_check_players);
    }
#endif
    if (rom_path.empty()) {
        dkr::session_content::end();
        const auto startup =
            dkr::runtime::ui::run_startup_screen(static_cast<SDL_Window*>(dkr::runtime::platform::sdl_window()));
        if (!startup.start_game) {
            dkr::runtime::platform::shutdown();
            if (startup.lifecycle_request == dkr::runtime::ui::LifecycleRequest::Restart) {
                return RelaunchApplication(argc, argv) ? 0 : 6;
            }
            return 0;
        }
        rom_path = startup.rom_path;
        launcher_rom_path = startup.launcher_rom_path;
        prepared_mods = startup.mods;
        rom_identified = false;
    }
#else
    const ultramodern::renderer::WindowHandle window_handle{};
    if (rom_path.empty()) {
        std::fprintf(stderr, "The diagnostic runtime requires a ROM path.\n");
        dkr::runtime::platform::shutdown();
        return 2;
    }
#endif

    if (!rom_identified && !dkr::runtime::ValidateRomForLauncher(rom_path, rom_identity, rom_error)) {
        std::fprintf(stderr, "[boot][rom] %s\n", rom_error.c_str());
        dkr::runtime::platform::shutdown();
        return 3;
    }
    if (!rom_identified && !PrepareCanonicalRomPath(rom_path, rom_identity, config_directory, rom_error)) {
        std::fprintf(stderr, "[boot][rom] %s\n", rom_error.c_str());
        dkr::runtime::platform::shutdown();
        return 3;
    }
    if (!log_configured && !ConfigurePersistentRuntimeLog(config_directory)) {
        std::fprintf(stderr, "[boot][log] could not create the persistent runtime log\n");
    }
#if DKR_RUNTIME_HAS_RT64
    if (!rom_identified) {
        window_handle = dkr::runtime::platform::prepare_window_for_game();
#if defined(_WIN32) || defined(__APPLE__)
        if (window_handle.window == nullptr) {
#else
        if (window_handle == nullptr) {
#endif
            std::fprintf(stderr, "[boot][window] failed to prepare the game renderer window\n");
            dkr::runtime::platform::shutdown();
            return 4;
        }
    }
#endif

    if (!dkr::runtime::rom::supports_online_and_speedrunning(rom_identity.revision) &&
        (launch.time_trial != time_trial::Mode::None || launch.adventure != time_trial::Adventure::None ||
         dkr::runtime::netplay::session().active())) {
        std::fprintf(stderr, "[boot][rom] Select a US v1.0 or US v1.1 ROM for Online or Speedrunning.\n");
        dkr::runtime::platform::shutdown();
        return 3;
    }
    if (!launch.course_digest.empty()) {
        try {
            namespace tracks = dkr::runtime::custom_tracks;
            const auto bytes = dkr::mods::read_file(config_directory / "course.zip", dkr::mods::MaxArchive);
            const auto review = tracks::inspect_included_archive(
                bytes, DKR_RELEASE_VERSION, dkr::mods::online::asset_revision(rom_identity.revision),
                dkr::mods::code::GameWorld::policy().modules);
            std::string pins;
            for (const auto& entry : review.codes)
                pins += entry.digest;
            if (review.archive_digest != launch.course_digest || pins != launch.lab_digest ||
                review.code_identity.empty() ||
                !tracks::begin_included_preview(bytes, config_directory / "preview", rom_error))
                throw dkr::mods::Error("Course or code changed after review. " + rom_error);
            launch.course_identity = review.code_identity;
            tracks::arm_included_race();
        } catch (const std::exception& e) {
            std::fprintf(stderr, "[track-lab] %s\n", e.what());
            dkr::runtime::platform::shutdown();
            return 3;
        }
    }
    if (!dkr::runtime::RegisterGame(config_directory, rom_identity.revision, rom_error)) {
        std::fprintf(stderr, "[boot][rom] %s\n", rom_error.c_str());
        dkr::runtime::platform::shutdown();
        return 3;
    }
    const dkr::runtime::rom::Revision registered_revision = rom_identity.revision;
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
    if (rollback_bootstrap && !dkr::runtime::netplay::experimental::runtime_available(registered_revision)) {
        std::fprintf(stderr, "[rollback-test] No linked replay engine for this validated revision.\n");
        dkr::runtime::platform::shutdown();
        return 3;
    }
#endif
    dkr::runtime::startup_performance::mark("game-registered");
    std::fprintf(stderr, "[boot][rom] validated and registered\n");

    const recomp::rsp::callbacks_t rsp_callbacks{.get_rsp_microcode = GetRspMicrocode};
    const ultramodern::renderer::callbacks_t renderer_callbacks{
#if DKR_RUNTIME_HAS_RT64
        .create_render_context = dkr::runtime::CreateRT64Renderer};
#else
        .create_render_context = dkr::runtime::CreateDiagnosticRenderer};
#endif
    const ultramodern::audio_callbacks_t audio_callbacks{
        .queue_samples = dkr::runtime::platform::queue_audio,
        .get_frames_remaining = dkr::runtime::platform::audio_frames_remaining,
        .set_frequency = dkr::runtime::platform::set_audio_frequency,
        .external_work_allowed = []() { return dkr::runtime::netplay::external_side_effects_allowed(); },
    };
    ultramodern::input::callbacks_t input_callbacks{
        .poll_input = dkr::runtime::platform::poll_input,
        .frame_boundary = dkr::runtime::netplay::on_frame_boundary,
        .physical_poll_allowed = []() { return dkr::runtime::netplay::physical_input_poll_allowed(); },
        .get_input =
            +[](int port, std::uint16_t* buttons, float* x, float* y) {
                if (!time_trial::replaying())
                    return dkr::runtime::platform::get_input(port, buttons, x, y);
                *buttons = 0;
                *x = *y = 0.0F;
                return port == 0;
            },
        .set_rumble = dkr::runtime::platform::set_rumble,
        .get_connected_device_info = dkr::runtime::platform::get_connected_device_info,
    };
    // Offline self-test only (DKR_CHECK_MIRROR_PORTS=2..4): ports 2 to N are
    // plugged in and mirror port 1, so one keyboard can join and drive local
    // split screen (screenshots of "Full detail in split screen"). Never while
    // a netplay session is active.
    static const int mirror_ports = [] {
        const char* value = std::getenv("DKR_CHECK_MIRROR_PORTS");
        return value && value[0] >= '2' && value[0] <= '4' && !value[1] ? value[0] - '0' : 0;
    }();
    if (mirror_ports && !dkr::runtime::netplay::session().active()) {
        std::fprintf(stderr, "[check][split-screen] ports 1 to %d mirror port 1\n", mirror_ports);
        input_callbacks.get_input = +[](int port, std::uint16_t* buttons, float* x, float* y) {
            if (dkr::runtime::netplay::session().active() || port < 0 || port >= mirror_ports)
                return dkr::runtime::platform::get_input(port, buttons, x, y);
            return dkr::runtime::platform::get_input(0, buttons, x, y);
        };
        input_callbacks.get_connected_device_info = +[](int port) {
            if (dkr::runtime::netplay::session().active() || port < 0 || port >= mirror_ports)
                return dkr::runtime::platform::get_connected_device_info(port);
            return dkr::runtime::platform::get_connected_device_info(0);
        };
    }
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
    if (rollback_bootstrap) {
        input_callbacks.poll_input = +[]() {};
        input_callbacks.get_input = +[](int port, std::uint16_t* buttons, float* x, float* y) {
            *buttons = 0;
            *x = *y = 0.0F;
            return port >= 0 && port < 2;
        };
        input_callbacks.set_rumble = +[](int, bool) {};
        input_callbacks.get_connected_device_info = +[](int port) {
            return ultramodern::input::connected_device_info_t{
                port >= 0 && port < 2 ? ultramodern::input::Device::Controller : ultramodern::input::Device::None,
                ultramodern::input::Pak::None};
        };
    }
#endif
    const ultramodern::renderer::callbacks_t unused_renderer_callbacks = renderer_callbacks;
    (void)unused_renderer_callbacks;
    // SDL's window event queue is serviced explicitly on DkrMain's thread
    // below. Do not rely on librecomp's optional update callback: that path is
    // not consistently serviced by every pinned runtime configuration and can
    // leave Escape, window close and Exit to Desktop unresponsive.
    const ultramodern::gfx_callbacks_t gfx_callbacks{};
    const ultramodern::events::callbacks_t events_callbacks{
        .authored_simulation_pacing_scale_milli_callback =
            []() { return dkr::runtime::netplay::authored_simulation_pacing_scale_milli(); },
        .presentation_allowed_callback =
            []() {
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
                if (dkr_experimental_bootstrap_active())
                    return dkr::lobby_stability::bootstrap_audio_worker_allowed();
#endif
                return dkr::runtime::netplay::external_side_effects_allowed();
            },
        .fast_replay_callback = []() { return time_trial::preparing_practice(time_trial::practice_phase()); }};
    const ultramodern::error_handling::callbacks_t error_callbacks{.message_box = MessageBox};
    const ultramodern::threads::callbacks_t thread_callbacks{.get_game_thread_name = GetThreadName};

    recomp::Configuration configuration{
        .project_version = {.major = 1, .minor = 0, .patch = 0, .suffix = DKR_RELEASE_VERSION},
        .window_handle = window_handle,
        .rsp_callbacks = rsp_callbacks,
        .renderer_callbacks = renderer_callbacks,
        .audio_callbacks = audio_callbacks,
        .input_callbacks = input_callbacks,
        .gfx_callbacks = gfx_callbacks,
        .events_callbacks = events_callbacks,
        .save_write_allowed_callback =
            []() {
                if (dkr::runtime::time_trial::active())
                    return false;
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
                if (dkr_experimental_bootstrap_active())
                    return false;
#endif
                return dkr::runtime::saves::runtime_save_writes_allowed() &&
                       dkr::runtime::netplay::external_side_effects_allowed();
            },
        .error_handling_callbacks = error_callbacks,
        .threads_callbacks = thread_callbacks,
        // DKR's scheduler interrupt queue can briefly be full while the VI and
        // audio managers are active. SP/DP completion edges must be retained
        // until the scheduler accepts them or gfxtask_wait can block forever.
        // Immutable snapshots protect display lists. The host-task lifetime
        // hook separately prevents the retail hardware watchdog from retiring
        // work still queued/executing or awaiting guest completion delivery.
        .message_queue_control = {.requeue_sp = true, .requeue_dp = true},
    };

    for (;;) {
#if DKR_RUNTIME_HAS_RT64
        dkr::runtime::ui::reset_lifecycle_request();
#endif
        if (!dkr::runtime::SelectRom(rom_path, rom_error)) {
            std::fprintf(stderr, "[boot][rom] %s\n", rom_error.c_str());
            dkr::runtime::platform::shutdown();
            return 3;
        }
        dkr::runtime::startup_performance::mark("runtime-rom-selected");

        // The application can return to its launcher and start another fresh
        // emulated DKR session without restarting the process. Reset only the
        // per-session Magic Code state before the new RDRAM is created.
        // A lobby's accepted manifest, not later overlay preferences, owns
        // the simulation selection on every peer.
        const bool online_content = dkr::runtime::netplay::session().active();
#if DKR_RUNTIME_HAS_RT64
        // Artwork is local to the private renderer decoder in every session.
        // Peers and replay readers retain identical course references.
        const bool local_art = !rom_path.empty() && dkr::runtime::rom::inspect(rom_path).supported();
        dkr::track_lab::begin_race_sprites(local_art ? rom_path : std::filesystem::path{});
#endif
        const bool content_enabled =
            !time_trial::active() &&
            (online_content && dkr::runtime::netplay::session().view().host ? dkr::session_content::host_enabled.load()
             : prepared_mods                                                ? prepared_mods->content_enabled
                             : dkr::session_content::next_enabled.load());
        dkr::crash_reports::Gameplay quiet_reports;
        dkr::session_content::Session content_session(content_enabled, online_content);
        dkr::session_content::Preparation content_preparation(content_enabled);
        std::fprintf(stderr, "[mods][session] enabled=%u online=%u; selections preserved\n", unsigned(content_enabled),
                     unsigned(online_content));
        std::optional<std::uint32_t> online_magic_codes;
        if (dkr::runtime::netplay::session().active()) {
            online_magic_codes =
                static_cast<std::uint32_t>(dkr::runtime::netplay::session().view().room.manifest.magic_codes_hash);
        }
        dkr::runtime::magic_codes::begin_game_session(time_trial::active() ? std::optional<std::uint32_t>{0}
                                                                           : online_magic_codes);
        dkr::runtime::netplay::reset_runtime_state();
        dkr::runtime::software_pacing::reset();
        dkr::runtime::rev_a_asset_mutex::reset_statistics();
        dkr::runtime::legacy::begin_session(nullptr);
        dkr::runtime::soundtrack::end_session();
        dkr::runtime::code_mods::reset();
        dkr::visual::active.store(nullptr);
        dkr::runtime::camera::reset();
        bool selecting_save_owner = false;
        std::shared_ptr<const dkr::mods::online::RuntimeResources> online_mods;
        try {
            selecting_save_owner = true; // resource admission failures also return safely to the launcher
            // Launcher preparation already ran on a worker with a progress
            // modal. Explicit command-line launches validate here instead.
            if (!prepared_mods)
                prepared_mods = dkr::mods::prepare_mod_launch(
                    config_directory, rom_path, dkr::runtime::netplay::session().active(),
                    [](const char* stage) { std::fprintf(stderr, "[legacy][launch] %s\n", stage); });
            if (!launch.course_identity.empty() &&
                (!prepared_mods->code || prepared_mods->code->identity != launch.course_identity || !content_enabled ||
                 dkr::runtime::netplay::session().active()))
                throw dkr::mods::Error("The reviewed course settings do not match the offline session.");
            bool modified = !prepared_mods->fingerprint.empty() || dkr::runtime::magic_codes::launch_mask() != 0 ||
                            dkr::runtime::custom_tracks::enabled_count() != 0;
            for (const auto& pack : dkr::runtime::texture_packs::snapshot())
                modified |= pack.enabled && pack.compatible;
            dkr::session_content::running_modded = content_enabled && modified;
            if (prepared_mods->session && dkr::runtime::netplay::session().active())
                throw dkr::mods::Error("Offline custom assets cannot enter an online runtime.");
            if (dkr::runtime::netplay::session().active()) {
#if DKR_RUNTIME_HAS_RT64
                online_mods = dkr::runtime::ui::online_mod_resources();
#endif
                if (online_mods)
                    dkr::runtime::legacy::begin_online(online_mods);
                else
                    dkr::runtime::legacy::begin_prepared(prepared_mods);
            } else
                dkr::runtime::legacy::begin_prepared(prepared_mods);
            const auto online_save = dkr::runtime::netplay::session().runtime_view();
            const auto code_set = online_mods ? online_mods->code() : prepared_mods->code;
            if (!launch.lab_digest.empty() &&
                (online_content || online_save.active || online_mods || !code_set ||
                 (launch.course_digest.empty()
                      ? code_set->ordered.size() != 1 || code_set->ordered.front()->digest != launch.lab_digest
                      : code_set->ordered.size() != launch.lab_digest.size() / 64 ||
                            code_set->identity != launch.course_identity)))
                throw dkr::mods::Error("CMC Lab could not load the approved package in an offline session.");
#if DKR_RUNTIME_HAS_RT64
            if (content_enabled && !online_content && !online_save.active && !time_trial::active() && !online_mods)
                dkr::visual::active.store(prepared_mods->visuals);
            dkr::runtime::texture_packs::request_reload();
#endif
            dkr::runtime::achievements::begin(
                online_save.active, 0, code_set && !code_set->ordered.empty(),
                dkr::runtime::spectators::party_enabled(&dkr::runtime::netplay::session()) ||
                    (code_set && std::any_of(code_set->ordered.begin(), code_set->ordered.end(),
                                             [](const auto& p) { return p->development; })));
            if (code_set && !code_set->ordered.empty() && online_save.active &&
                (!online_save.launch_descriptor ||
                 online_save.launch_descriptor->synchronization !=
                     dkr::runtime::netplay::SynchronizationMode::ExperimentalRollback))
                throw dkr::mods::Error("Custom Magic Codes require the owned Rollback engine online.");
            dkr::runtime::camera::begin(
                config_directory, DKR_RELEASE_VERSION, registered_revision, online_save.active,
                code_set && std::any_of(code_set->ordered.begin(), code_set->ordered.end(), [](const auto& p) {
                    return p->api == 2 && p->modules.contains("presentation2");
                }));
            dkr::runtime::code_mods::begin(code_set, registered_revision,
                                           online_save.launch_descriptor ? online_save.launch_descriptor->match_id
                                                                         : 0x444B52434F444531ULL,
                                           online_save.active, !online_mods && !time_trial::active());
            namespace soundtrack = dkr::runtime::soundtrack;
            auto soundtrack_mode = soundtrack::SessionMode::Disabled;
            if (!online_save.active && !time_trial::active() && code_set) {
                const auto mod = std::ranges::find_if(code_set->ordered, [](const auto& package) {
                    return package->id == soundtrack::PackageId && package->modules.contains(soundtrack::Capability);
                });
                if (mod != code_set->ordered.end()) {
                    soundtrack_mode = soundtrack::SessionMode::TrackSelect;
                    if ((*mod)->modules.contains(soundtrack::AdventureCapability)) {
                        soundtrack_mode = soundtrack::SessionMode::Adventure;
                        if ((*mod)->modules.contains(soundtrack::HubsCapability))
                            soundtrack_mode = (*mod)->modules.contains(soundtrack::BossesCapability)
                                                  ? soundtrack::SessionMode::AdventureBosses
                                                  : soundtrack::SessionMode::AdventureHubs;
                    }
                }
            }
            soundtrack::begin_session(config_directory, soundtrack_mode);
            const bool development_code = code_set && std::any_of(code_set->ordered.begin(), code_set->ordered.end(),
                                                                  [](const auto& p) { return p->development; });
            const bool development_session =
                online_save.active ? (online_save.launch_descriptor && online_save.launch_descriptor->development)
                                   : development_code;
            if (development_code && online_save.active && !development_session)
                throw dkr::mods::Error("Enable Development lobby before using development code mods online.");
            const auto developer_folder =
                development_session
                    ? std::filesystem::path("development") /
                          (code_set ? code_set->identity.substr(0, 24)
                                    : "online-" + std::to_string(online_save.launch_descriptor->match_id))
                    : prepared_mods->save_subfolder;
            const auto developer_paks = development_session ? config_directory / "saves" / developer_folder / "paks"
                                                            : prepared_mods->pak_directory;
            if (development_session && !online_save.active &&
                !dkr::runtime::saves::shared::prepare_development(config_directory, developer_folder, rom_error))
                throw dkr::mods::Error(rom_error);
            selecting_save_owner = true;
            if (time_trial::active()) {
                int replay_width = 0, replay_height = 0;
#if DKR_RUNTIME_HAS_RT64
                if (auto* window = static_cast<SDL_Window*>(dkr::runtime::platform::sdl_window()))
                    SDL_GetWindowSize(window, &replay_width, &replay_height);
#endif
                time_trial::bind_graphics(replay_width, replay_height);
                using dkr::runtime::saves::ReplaySave;
                const auto seed = time_trial::uses_completed_adventure_save()       ? ReplaySave::CompletedAdventure
                                  : time_trial::uses_uninitialised_adventure_save() ? ReplaySave::MissingAdventure
                                                                                    : ReplaySave::Blank;
                if (!dkr::runtime::saves::prepare_time_trial_save_context(rom_error, seed))
                    throw dkr::mods::Error(rom_error);
                ultramodern::set_save_storage_callbacks({dkr::runtime::saves::runtime_save_path,
                                                         dkr::runtime::saves::load_runtime_save, CommitProfiledSave});
                dkr::runtime::pak::begin_session_directory({});
                if (!dkr::runtime::saves::records::begin_memory({}, rom_error))
                    throw dkr::mods::Error(rom_error);
            } else if (dkr::runtime::spectators::party_enabled(&dkr::runtime::netplay::session())) {
                auto party = dkr::runtime::spectators::party_link(&dkr::runtime::netplay::session());
                std::vector<std::uint8_t> seed, shared_records;
                bool owns_save = false;
                {
                    std::scoped_lock lock(party->mutex);
                    seed = party->seed;
                    shared_records = party->links.save_records;
                    owns_save = party->links.save_owner == party->local;
                }
                if (seed.size() != 512)
                    throw dkr::mods::Error("Party bootstrap is missing its verified save seed.");
                dkr::runtime::spectators::party_bootstrap_seed(seed);
                ultramodern::set_save_storage_callbacks({dkr::runtime::spectators::party_bootstrap_path,
                                                         dkr::runtime::spectators::party_bootstrap_load,
                                                         dkr::runtime::spectators::party_bootstrap_write});
                dkr::runtime::pak::begin_session_directory({});
                std::filesystem::path records;
                if (owns_save && shared_records.empty()) {
                    std::vector<std::uint8_t> active;
                    std::filesystem::path owner;
                    if (!dkr::runtime::saves::read_online_adventure(true, online_save.launch_descriptor->match_id,
                                                                    active, owner, rom_error) ||
                        active != seed)
                        throw dkr::mods::Error("The host online seed changed during party boot: " + rom_error);
                    records = owner.parent_path() / "custom-records-v1.bin";
                    if (!dkr::runtime::saves::records::begin(records, false, rom_error))
                        throw dkr::mods::Error(rom_error);
                    shared_records = dkr::runtime::saves::records::seed();
                    std::scoped_lock lock(party->mutex);
                    party->links.save_records = shared_records;
                }
                if (!dkr::runtime::saves::records::begin_memory(shared_records, rom_error))
                    throw dkr::mods::Error(rom_error);
            } else {
                dkr::runtime::spectators::party_bootstrap_seed({});
                if (!dkr::runtime::saves::prepare_runtime_save_context(
                        config_directory, developer_folder, developer_paks, online_save.active, online_save.host,
                        online_save.launch_descriptor ? online_save.launch_descriptor->match_id : 0,
                        online_save.online_save_hash, rom_error, development_session))
                    throw dkr::mods::Error(rom_error);
                {
                    const auto path = dkr::runtime::saves::runtime_save_path();
                    const auto utf8 = path.generic_u8string();
                    std::fprintf(stderr, "[save][selected] owner=%s path=%s progress=%s\n",
                                 online_save.active    ? "online"
                                 : development_session ? "development"
                                 : content_enabled     ? "modded"
                                                       : "vanilla",
                                 std::string(utf8.begin(), utf8.end()).c_str(),
                                 dkr::runtime::saves::shared::describe(path).c_str());
                }
                ultramodern::set_save_storage_callbacks({dkr::runtime::saves::runtime_save_path,
                                                         dkr::runtime::saves::load_runtime_save, CommitProfiledSave});
                dkr::runtime::pak::begin_session_directory(dkr::runtime::saves::runtime_pak_directory());
                const auto records_directory = online_save.active
                                                   ? dkr::runtime::saves::runtime_save_path().parent_path()
                                                   : config_directory / "saves";
                if (!dkr::runtime::saves::records::begin(
                        development_session ? std::filesystem::path{} : records_directory / "custom-records-v1.bin",
                        !development_session && (!online_save.active || online_save.host), rom_error))
                    throw dkr::mods::Error(rom_error);
            }
        } catch (const std::exception& error) {
            std::fprintf(stderr, "[legacy][launch] %s\n", error.what());
            if (time_trial::active())
                time_trial::retire();
#if DKR_RUNTIME_HAS_RT64
            if (selecting_save_owner) {
                // No guest producer exists yet. A locked/invalid route is a
                // recoverable refusal, never permission to open an offline fallback.
                dkr::runtime::pak::begin_session_directory({});
                {
                    std::string records_error;
                    if (!dkr::runtime::saves::records::finish(records_error)) {
                        std::fprintf(stderr, "[save][custom-records] %s\n", records_error.c_str());
#if DKR_RUNTIME_HAS_RT64
                        dkr::runtime::ui::report_mod_error(records_error);
#endif
                    }
                }
                dkr::runtime::saves::retire_runtime_save_context();
                dkr::runtime::legacy::begin_session(nullptr);
                dkr::runtime::soundtrack::end_session();
                dkr::runtime::code_mods::reset();
                dkr::visual::active.store(nullptr);
                dkr::runtime::camera::reset();
                prepared_mods.reset();
                if (dkr::runtime::netplay::session().active())
                    dkr::runtime::netplay::session().fail_runtime_start(std::string("Save protection: ") +
                                                                        error.what());
                dkr::runtime::ui::report_mod_error(std::string("Save protection: ") + error.what());
                dkr::session_content::end();
                if (!launch.lab_digest.empty()) {
                    dkr::runtime::platform::shutdown();
                    return 5;
                }
                const auto startup = dkr::runtime::ui::run_startup_screen(
                    static_cast<SDL_Window*>(dkr::runtime::platform::sdl_window()), launcher_rom_path);
                if (!startup.start_game) {
                    dkr::runtime::platform::shutdown();
                    return startup.lifecycle_request == dkr::runtime::ui::LifecycleRequest::Restart
                               ? (RelaunchApplication(argc, argv) ? 0 : 6)
                               : 0;
                }
                dkr::runtime::rom::Identity next_identity{};
                auto next_rom = startup.rom_path;
                if (!dkr::runtime::ValidateRomForLauncher(next_rom, next_identity, rom_error) ||
                    !PrepareCanonicalRomPath(next_rom, next_identity, config_directory, rom_error)) {
                    std::fprintf(stderr, "[boot][rom] %s\n", rom_error.c_str());
                    dkr::runtime::platform::shutdown();
                    return 3;
                }
                if (next_identity.revision != registered_revision) {
                    dkr::runtime::platform::shutdown();
                    return RelaunchApplication(argc, argv) ? 0 : 6;
                }
                rom_path = std::move(next_rom);
                launcher_rom_path = startup.launcher_rom_path;
                rom_identity = next_identity;
                prepared_mods = startup.mods;
                window_handle = dkr::runtime::platform::prepare_window_for_game();
#if defined(_WIN32) || defined(__APPLE__)
                if (!window_handle.window) {
#else
                if (!window_handle) {
#endif
                    dkr::runtime::platform::shutdown();
                    return 4;
                }
                configuration.window_handle = window_handle;
                continue;
            }
#endif
            dkr::runtime::platform::shutdown();
            return 4;
        }
#if DKR_LEGACY_QUALIFICATION
        if (const char* recipe = std::getenv("DKR_LEGACY_QUALIFICATION_RECIPE")) {
            if (dkr::runtime::netplay::session().active()) {
                std::fprintf(stderr, "[legacy][qualification] Refusing to modify an online session.\n");
                return 4;
            }
            try {
                dkr::runtime::legacy::configure_qualification(rom_path, std::filesystem::u8path(recipe));
            } catch (const std::exception& error) {
                std::fprintf(stderr, "[legacy][qualification] preparation failed: %s\n", error.what());
                return 4;
            }
        }
#endif
#if defined(DKR_WATER_QUALIFICATION)
        if (std::getenv("DKR_WATER_TEST_MAP") && dkr::runtime::netplay::session().active()) {
            std::fprintf(stderr, "[water][qualification] Refusing an online session.\n");
            return 4;
        }
#endif
        std::fprintf(stderr, "[boot] runtime initialized; waiting for first safe VI state\n");
        dkr::runtime::invites::game_running(true);
        std::atomic<bool> runtime_finished{false};
        dkr::runtime::graphics_health::reset();
#if defined(__ANDROID__)
        dkr::runtime::graphics_health::resource_failure_reporter.store(
            +[](dkr::runtime::graphics_health::Stage stage, std::int32_t result) {
                char message[192];
                std::snprintf(
                    message, sizeof(message),
                    "Renderer stopped safely at %s (Vulkan result %d). Export logs here, then close and reopen DKR-R.",
                    dkr::runtime::graphics_health::stage_name(stage), result);
                std::fprintf(stderr, "[android][graphics] %s\n", message);
                std::fflush(stderr);
                dkr::runtime::android::report_graphics_failure(message);
            });
        bool graphics_failure_reported = false;
#endif
        std::exception_ptr runtime_failure;
        {
            std::scoped_lock lock(runtime_error_mutex);
            runtime_error_text.clear();
        }
        bool return_from_owned = false;
        bool owned_failed = false;
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
        auto* admitted_lobby = &dkr::runtime::netplay::session();
        const auto owned_descriptor = admitted_lobby->launch_descriptor();
        const bool owned_launch =
            owned_descriptor &&
            owned_descriptor->synchronization == dkr::runtime::netplay::SynchronizationMode::ExperimentalRollback;
        std::unique_ptr<dkr::runtime::netplay::DirectSession> local_bootstrap_session;
        std::optional<dkr::runtime::pak::OfficialBootPak> official_boot_pak;
        auto session_configuration = configuration;
        if (owned_launch) {
            const auto initial_online = admitted_lobby->runtime_view();
            if (!dkr::runtime::netplay::experimental::runtime_available(registered_revision) ||
                !dkr_experimental_bootstrap_arm_memory(owned_descriptor->player_count, initial_online.host,
                                                       owned_descriptor->match_id, initial_online.online_save_hash,
                                                       rom_error)) {
                admitted_lobby->fail_runtime_start(
                    rom_error.empty() ? "This ROM does not have an owned rollback payload." : rom_error);
                dkr::runtime::platform::shutdown();
                return 5;
            }
            std::fprintf(
                stderr,
                "[lobby-start][bootstrap] match=%llu local=%u players=%u resources=%s event=begin-retail-bootstrap\n",
                static_cast<unsigned long long>(owned_descriptor->match_id), unsigned(initial_online.local_slot),
                unsigned(owned_descriptor->player_count), online_mods ? online_mods->fingerprint().c_str() : "stock");
            if (owned_descriptor->game_select_owner != 0)
                official_boot_pak.emplace();
            dkr::lobby_stability::begin_bootstrap(owned_descriptor->match_id);
            local_bootstrap_session = std::make_unique<dkr::runtime::netplay::DirectSession>();
            dkr::runtime::netplay::bind_external_session(local_bootstrap_session.get());
            // This short session parks before INTRO, before any display list.
            // Run the real VI clock and start_game on its first safe update
            // without creating and immediately tearing down a second graphics
            // device and texture workers. The owned renderer starts only after
            // quiescence. Keep the ordinary renderer on all other launches.
            session_configuration.renderer_callbacks.create_render_context = dkr::runtime::CreateDiagnosticRenderer;
            std::fprintf(stderr, "[lobby-start][bootstrap] presentation=deferred-until-handoff\n");
            // Local construction has neutral virtual controls. It may neither
            // accept network inputs nor write the user's single-player save.
            session_configuration.input_callbacks.poll_input = +[]() {};
            session_configuration.input_callbacks.get_input =
                +[](int port, std::uint16_t* buttons, float* x, float* y) {
                    *buttons = 0;
                    *x = *y = 0;
                    return port >= 0 && port < dkr_experimental_bootstrap_players();
                };
            session_configuration.input_callbacks.set_rumble = +[](int, bool) {};
            session_configuration.input_callbacks.get_connected_device_info = +[](int port) {
                return ultramodern::input::connected_device_info_t{
                    port >= 0 && port < dkr_experimental_bootstrap_players() ? ultramodern::input::Device::Controller
                                                                             : ultramodern::input::Device::None,
                    ultramodern::input::Pak::None};
            };
            session_configuration.audio_callbacks.queue_samples = +[](std::int16_t*, std::size_t) {};
        }
#else
        const auto& session_configuration = configuration;
#endif
#if defined(__ANDROID__)
        const auto report_gpu_failure = [&] {
            const auto gpu_failure = dkr::runtime::graphics_health::failure.load(std::memory_order_relaxed);
            if (gpu_failure == 0 || graphics_failure_reported)
                return;
            graphics_failure_reported = true;
            char message[192];
            std::snprintf(
                message, sizeof(message),
                "Vulkan failure: %s (result %d). Rendering has stopped. Export logs using this dialog, then close and reopen DKR-R.",
                dkr::runtime::graphics_health::stage_name(
                    static_cast<dkr::runtime::graphics_health::Stage>(gpu_failure >> 32)),
                static_cast<std::int32_t>(gpu_failure));
            std::fprintf(stderr, "[android][graphics] %s\n", message);
            dkr::runtime::android::report_graphics_failure(message);
            // A terminal allocation failure retains resources on the faulting
            // worker. Joining it here would also freeze SDL. Android's native
            // failure dialog provides export/explicit close without a GPU.
            if (!dkr::runtime::graphics_health::resource_quarantined.load(std::memory_order_acquire))
                ultramodern::quit();
        };
#endif
        std::thread runtime_thread([&] {
            try {
                recomp::start(session_configuration);
            } catch (...) {
                runtime_failure = std::current_exception();
            }
            runtime_finished.store(true, std::memory_order_release);
        });
        dkr::runtime::startup_performance::mark("runtime-thread-started");

        const auto runtime_started_at = std::chrono::steady_clock::now();
#if defined(__ANDROID__)
        bool startup_wait_reported = false;
#endif
        bool timeout_requested = false;
#if !defined(__ANDROID__)
        std::string graphics_error;
#endif
        auto next_task_check = runtime_started_at;
        unsigned task_stalls_reported = 0;
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
        auto next_bootstrap_check = runtime_started_at + std::chrono::seconds(5);
#endif
        while (!runtime_finished.load(std::memory_order_acquire)) {
            const auto task_check_now = std::chrono::steady_clock::now();
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
            if (owned_launch && task_check_now >= next_bootstrap_check) {
                next_bootstrap_check = task_check_now + std::chrono::seconds(15);
                std::fprintf(stderr, "[lobby-start][bootstrap] match=%llu waiting=%s elapsed-ms=%lld\n",
                             static_cast<unsigned long long>(owned_descriptor->match_id),
                             dkr_experimental_bootstrap_stage(),
                             static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                                        task_check_now - runtime_started_at)
                                                        .count()));
            }
#endif
            if (task_check_now >= next_task_check && task_stalls_reported < 8) {
                next_task_check = task_check_now + std::chrono::milliseconds(250);
                dkr::runtime::host_tasks::Task stalled;
                if (dkr::runtime::host_tasks::registry.take_stall(stalled, task_check_now)) {
                    char message[256];
                    std::snprintf(message, sizeof(message),
                                  "Task %llu (%08X, type=%u) has made no progress for 15 seconds at %s (pending=%u). "
                                  "It may still finish. No completion has been forced.",
                                  static_cast<unsigned long long>(stalled.token.generation), stalled.token.address,
                                  stalled.type, dkr::runtime::host_tasks::stage_name(stalled.stage), stalled.pending);
                    std::fprintf(stderr, "[host-task][stall] %s\n", message);
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
                    if (owned_launch)
                        std::fprintf(
                            stderr,
                            "[lobby-start][bootstrap] match=%llu bootstrap-active=%u elapsed-ms=%lld task-type=%u task-generation=%llu stage=%s\n",
                            static_cast<unsigned long long>(owned_descriptor->match_id),
                            unsigned(dkr_experimental_bootstrap_active()),
                            static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                                       task_check_now - runtime_started_at)
                                                       .count()),
                            stalled.type, static_cast<unsigned long long>(stalled.token.generation),
                            dkr::runtime::host_tasks::stage_name(stalled.stage));
#endif
#if defined(__ANDROID__)
                    if (task_stalls_reported == 0)
                        dkr::runtime::android::report_task_stall(message);
#endif
                    ++task_stalls_reported;
                }
            }
#if defined(__ANDROID__)
            report_gpu_failure();
            // An initialization fence can stall before the first guest task
            // exists. Diagnose that wait independently; never fake completion,
            // reuse its resources or kill the process on a timeout.
            if (!startup_wait_reported && !dkr::runtime::graphics_health::failed() &&
                !dkr::runtime::graphics_health::first_presentation.load() &&
                task_check_now - runtime_started_at >= std::chrono::seconds(15)) {
                startup_wait_reported = true;
                constexpr auto message = "No game frame has been presented after 15 seconds. "
                                         "The renderer may still be initializing or waiting for the GPU. "
                                         "You can keep waiting or export logs; no GPU work has been cancelled.";
                std::fprintf(stderr, "[android][startup-wait] %s\n", message);
                dkr::runtime::android::report_task_stall(message);
            }
#endif
#if !defined(__ANDROID__)
            if (const auto failure = dkr::runtime::graphics_health::failure.load(); failure && graphics_error.empty()) {
                char message[192];
                std::snprintf(
                    message, sizeof(message),
                    "Rendering stopped at %s (0x%08lX). Restart with fewer texture packs or lower resolution.",
                    dkr::runtime::graphics_health::stage_name(
                        static_cast<dkr::runtime::graphics_health::Stage>(failure >> 32)),
                    static_cast<unsigned long>(static_cast<std::uint32_t>(failure)));
                graphics_error = message;
                std::fprintf(stderr, "[graphics][runtime] %s\n", message);
                ultramodern::quit();
            }
#endif
#if DKR_RUNTIME_HAS_RT64
            // The SDL video subsystem and native window were created on this
            // thread. Keep all window/input event pumping here for Windows,
            // X11 and Wayland compatibility while the recompiler owns its
            // worker.
            dkr::runtime::platform::pump_window_events(nullptr);
            dkr::runtime::ui::show_run_return_cover();
            dkr::runtime::service_online_wait_presentation();
#endif
            if (!timeout_requested && timeout_seconds != 0 &&
                std::chrono::steady_clock::now() - runtime_started_at >= std::chrono::seconds(timeout_seconds)) {
#if DKR_RUNTIME_HAS_RT64
                std::fprintf(stderr, "[boot][watchdog] completed-f3ddkr-tasks=%llu\n",
                             static_cast<unsigned long long>(dkr::runtime::completed_f3ddkr_task_count()));
#endif
                std::fprintf(stderr, "[boot][watchdog] stopping after %u seconds\n", timeout_seconds);
                timeout_requested = true;
                ultramodern::quit();
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        runtime_thread.join();
#if !defined(__ANDROID__)
        if (!graphics_error.empty() && !runtime_failure)
            runtime_failure = std::make_exception_ptr(std::runtime_error(graphics_error));
#endif
#if DKR_RUNTIME_HAS_RT64
        if (time_trial::active() && !time_trial::preparing_ghost() && !time_trial::takeover_pending())
            dkr::runtime::ui::show_run_return_cover(true);
#endif
        dkr::runtime::modern_camera::reset_session();
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
        if (owned_launch) {
            dkr::runtime::netplay::bind_external_session(admitted_lobby);
            local_bootstrap_session.reset();
            dkr::lobby_stability::end_bootstrap();
            auto bootstrap = dkr_experimental_bootstrap_take_state();
            official_boot_pak.reset();
            std::fprintf(
                stderr,
                "[lobby-start][bootstrap] match=%llu event=retail-bootstrap-ended elapsed-ms=%lld memory-bytes=%zu error=%s\n",
                static_cast<unsigned long long>(owned_descriptor->match_id),
                static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                           std::chrono::steady_clock::now() - runtime_started_at)
                                           .count()),
                bootstrap.memory.size(), bootstrap.error.c_str());
            if (runtime_failure == nullptr &&
                dkr::runtime::ui::lifecycle_request() != dkr::runtime::ui::LifecycleRequest::StopGame) {
                std::string owned_error;
                bool owned_ok = false;
                try {
                    if (!bootstrap.error.empty())
                        throw std::runtime_error("Online bootstrap capture failed: " + bootstrap.error);
                    if (bootstrap.memory.empty()) {
                        const auto mod_error = dkr::runtime::legacy::failure();
                        throw std::runtime_error(
                            mod_error.empty()
                                ? "Retail startup did not reach its safe handoff. No checkpoint or rollback session was started; retry from the lobby."
                                : "Retail startup stopped before its safe handoff: " + mod_error);
                    }
                    auto mod_bootstrap =
                        online_mods ? dkr::runtime::legacy::online_bootstrap_checkpoint() : dkr::mods::Bytes{};
                    owned_ok = dkr::runtime::netplay::experimental::run_runtime(
                        window_handle, rom_path, std::move(bootstrap.memory), *admitted_lobby, *owned_descriptor,
                        timeout_seconds, owned_error, owned_check, online_mods, std::move(mod_bootstrap),
                        std::move(bootstrap.code));
                } catch (const std::exception& exception) {
                    owned_error = exception.what();
                } catch (...) {
                    owned_error = "The owned runtime could not start safely.";
                }
                if (!owned_ok) {
                    owned_failed = true;
                    std::fprintf(stderr, "[rollback][owned] %s\n", owned_error.c_str());
                    admitted_lobby->fail_runtime_start(owned_error);
                    dkr::runtime::ui::report_mod_error("Online play stopped safely: " + owned_error);
                }
            }
            return_from_owned = true;
        }
#endif
#if defined(__ANDROID__)
        // Setup can finish with an error before the event loop observes it.
        report_gpu_failure();
#endif
        dkr::runtime::pak::begin_session_directory({});
        const auto save_failure = dkr::runtime::saves::runtime_save_failure();
        std::string invite_records_failure;
        {
            std::string records_error;
            if (!dkr::runtime::saves::records::finish(records_error)) {
                invite_records_failure = records_error;
                std::fprintf(stderr, "[save][custom-records] %s\n", records_error.c_str());
#if DKR_RUNTIME_HAS_RT64
                dkr::runtime::ui::report_mod_error(records_error);
#endif
            }
        }
        dkr::runtime::saves::retire_runtime_save_context();
        dkr::runtime::invites::game_running(false);
#if DKR_RUNTIME_HAS_RT64
        if (!save_failure.empty())
            dkr::runtime::ui::report_mod_error("Save protection: " + save_failure);
#endif
        prepared_mods.reset();
        auto mod_failure = dkr::runtime::legacy::failure();
        const auto code_failure = dkr::runtime::code_mods::failure();
        if (!code_failure.empty()) {
            if (!mod_failure.empty())
                mod_failure += "; ";
            mod_failure += code_failure;
        }
        dkr::runtime::soundtrack::end_session();
        dkr::runtime::code_mods::reset();
        dkr::visual::active.store(nullptr);
        dkr::runtime::camera::reset();
        dkr::runtime::legacy::begin_session(nullptr);
        if (registered_revision == dkr::runtime::rom::Revision::UsV80) {
            const auto mutex_stats = dkr::runtime::rev_a_asset_mutex::statistics();
            std::fprintf(stderr,
                         "[perf][v1.1-asset-mutex] fast=%" PRIu64 "/%" PRIu64 " scheduler=%" PRIu64 "/%" PRIu64 "\n",
                         mutex_stats.fast_acquires, mutex_stats.fast_releases, mutex_stats.scheduler_acquires,
                         mutex_stats.scheduler_releases);
        }
#if DKR_RUNTIME_HAS_RT64
        const auto lifecycle_request = dkr::runtime::ui::lifecycle_request();
#endif
        std::string startup_error;
        if (runtime_failure != nullptr) {
            {
                std::scoped_lock lock(runtime_error_mutex);
                startup_error = std::move(runtime_error_text);
            }
            try {
                std::rethrow_exception(runtime_failure);
            } catch (const std::exception& error) {
                std::fprintf(stderr, "[boot] runtime failed: %s\n", error.what());
                if (startup_error.empty())
                    startup_error = error.what();
            } catch (...) {
                std::fprintf(stderr, "[boot] runtime failed with an unknown exception\n");
                if (startup_error.empty())
                    startup_error = "The game stopped with an unknown startup error.";
            }
#if DKR_RUNTIME_HAS_RT64
            if (dkr::runtime::graphics_launch::desktop && launch.rom_path.empty()) {
                dkr::runtime::ui::report_graphics_launch_error(startup_error);
                if (dkr::runtime::netplay::session().active())
                    dkr::runtime::netplay::session().fail_runtime_start(startup_error);
            } else
#endif
            {
                dkr::runtime::platform::shutdown();
                return 5;
            }
        }
        if (!launch.lab_digest.empty()) {
            const bool ok =
                startup_error.empty() && mod_failure.empty() && save_failure.empty() && invite_records_failure.empty();
            dkr::session_content::end();
            dkr::runtime::platform::shutdown();
            return ok ? 0 : 5;
        }
        const bool return_from_time_trial = time_trial::active();
        if (runtime_failure == nullptr && time_trial::takeover_pending()) {
            std::string practice_error;
            if (time_trial::advance_takeover(practice_error)) {
                dkr::session_content::end();
                continue;
            }
            startup_error = std::move(practice_error);
        }
        if (time_trial::preparing_ghost() && time_trial::advance_ghost()) {
            dkr::session_content::end();
            continue;
        }
        if (return_from_time_trial)
            time_trial::finish_interrupted_recording();
        if (launch.time_trial == time_trial::Mode::Verify || launch.time_trial == time_trial::Mode::SelfTest ||
            time_trial::exporting_video() || launch.adventure != time_trial::Adventure::None) {
            const int status = time_trial::status();
            time_trial::retire();
            dkr::runtime::platform::shutdown();
            return status;
        }
        if (return_from_time_trial)
            time_trial::retire();
#if DKR_RUNTIME_HAS_RT64
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
        if (owned_check) {
            dkr::runtime::platform::shutdown();
            return owned_failed ? 5 : 0;
        }
#endif
        if (!startup_error.empty() || return_from_time_trial ||
            lifecycle_request == dkr::runtime::ui::LifecycleRequest::StopGame || !mod_failure.empty() ||
            !save_failure.empty() ||
            (return_from_owned && lifecycle_request == dkr::runtime::ui::LifecycleRequest::None)) {
            if (!mod_failure.empty())
                dkr::runtime::ui::report_mod_error("Custom content stopped safely: " + mod_failure);
            std::fprintf(stderr, "[boot][stop] game stopped; returning to launcher\n");
            dkr::runtime::invites::finish_return(
                !save_failure.empty()             ? save_failure
                : !invite_records_failure.empty() ? invite_records_failure
                : !mod_failure.empty()            ? mod_failure
                : owned_failed
                    ? std::string("The previous online game did not finish safely. Review its error before joining.")
                    : std::string{});
            dkr::runtime::ui::reset_lifecycle_request();
            const bool software_launcher_return =
                return_from_time_trial || !startup_error.empty() ||
                dkr::runtime::launcher_surface_recovery(
                    owned_failed, return_from_owned, !mod_failure.empty() || !save_failure.empty(),
                    lifecycle_request == dkr::runtime::ui::LifecycleRequest::StopGame);
            dkr::session_content::end();
            const auto startup =
                dkr::runtime::ui::run_startup_screen(static_cast<SDL_Window*>(dkr::runtime::platform::sdl_window()),
                                                     launcher_rom_path, software_launcher_return);
            if (!startup.start_game) {
                dkr::runtime::platform::shutdown();
                if (startup.lifecycle_request == dkr::runtime::ui::LifecycleRequest::Restart) {
                    return RelaunchApplication(argc, argv) ? 0 : 6;
                }
                std::fprintf(stderr, "[boot] launcher closed cleanly\n");
                return 0;
            }

            dkr::runtime::rom::Identity next_identity{};
            std::filesystem::path next_rom_path = startup.rom_path;
            if (!dkr::runtime::ValidateRomForLauncher(next_rom_path, next_identity, rom_error) ||
                !PrepareCanonicalRomPath(next_rom_path, next_identity, config_directory, rom_error)) {
                std::fprintf(stderr, "[boot][rom] %s\n", rom_error.c_str());
                dkr::runtime::platform::shutdown();
                return 3;
            }
            if (next_identity.revision != registered_revision) {
                std::fprintf(stderr, "[boot][rom] changing ROM revisions requires a clean "
                                     "runtime relaunch\n");
                dkr::runtime::platform::shutdown();
                return RelaunchApplication(argc, argv) ? 0 : 6;
            }
            rom_path = std::move(next_rom_path);
            launcher_rom_path = startup.launcher_rom_path;
            prepared_mods = startup.mods;
            rom_identity = next_identity;
            // The return launcher may have replaced the native window. No
            // previous runtime is alive: refresh BOTH the owned renderer handle
            // and the normal bootstrap configuration before the next launch.
            window_handle = dkr::runtime::platform::prepare_window_for_game();
#if defined(_WIN32) || defined(__APPLE__)
            if (window_handle.window == nullptr) {
#else
            if (window_handle == nullptr) {
#endif
                std::fprintf(stderr, "[boot][window] failed to prepare the next game window\n");
                dkr::runtime::platform::shutdown();
                return 4;
            }
            configuration.window_handle = window_handle;
            std::fprintf(stderr, "[boot][start] launching a new game session\n");
            continue;
        }
        if (lifecycle_request == dkr::runtime::ui::LifecycleRequest::Restart) {
            dkr::runtime::platform::shutdown();
            std::fprintf(stderr, "[boot][restart] relaunching DKR-R\n");
            return RelaunchApplication(argc, argv) ? 0 : 6;
        }
#endif
        dkr::runtime::platform::shutdown();
        std::fprintf(stderr, "[boot] runtime stopped cleanly\n");
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
        if (rollback_bootstrap && !dkr_experimental_bootstrap_completed())
            return 5;
#endif
        return 0;
    }
}

#if defined(_WIN32)
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    // Update relaunches retain Unicode ROM/profile arguments on all backends.
    int count = 0;
    auto** wide = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!wide)
        return 2;
    std::vector<std::string> text;
    for (int i = 0; i < count; ++i) {
        int n = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, nullptr, 0, nullptr, nullptr);
        std::string value(n, '\0');
        WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, value.data(), n, nullptr, nullptr);
        value.pop_back();
        text.push_back(std::move(value));
    }
    LocalFree(wide);
    std::vector<char*> arguments;
    for (auto& value : text)
        arguments.push_back(value.data());
    const int status = DkrMain(count, arguments.data());
    const auto& classic = dkr::runtime::classic::pending;
    if (!status && !classic.empty()) {
        try {
            const auto lobby = std::to_string(dkr::runtime::classic::lobby);
            dkr::updates::Child next(classic, {"--classic-lobby", lobby}, classic.parent_path(), false, true);
        } catch (const std::exception& error) {
            std::fprintf(stderr, "[classic] %s\n", error.what());
            return 6;
        }
    }
    return status;
}
#else
int main(int argc, char** argv) {
    const int status = DkrMain(argc, argv);
#if defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
    const auto& classic = dkr::runtime::classic::pending;
    if (!status && !classic.empty()) {
        // Replace this process to keep the outer AppImage mounted until
        // Classic exits, including when started with extract-and-run.
        const auto root = classic.parent_path().parent_path().parent_path();
        unsetenv("DKR_UPDATE_TOKEN");
        unsetenv("DKR_UPDATE_DATA");
        if (setenv("APPDIR", root.c_str(), 1) != 0 || chdir(root.c_str()) != 0)
            return 6;
        const auto lobby = std::to_string(dkr::runtime::classic::lobby);
        execl(classic.c_str(), classic.c_str(), "--classic-lobby", lobby.c_str(), static_cast<char*>(nullptr));
        std::perror("[classic] launch");
        return 6;
    }
#endif
#if defined(DKR_IOS)
    // UIKit's postFinishLaunch ignores this status and does not exit.
    std::exit(status);
#endif
    return status;
}
#endif
