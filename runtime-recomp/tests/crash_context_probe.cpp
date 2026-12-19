#include "crash_reports/native_context.hpp"
#include <csignal>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dbghelp.h>
#endif
#if defined(__linux__) && !defined(__ANDROID__)
#include <fcntl.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <ucontext.h>
#include <unistd.h>
#endif
int main(int argc, char** argv) {
#ifdef _WIN32
    if (!SymInitialize(GetCurrentProcess(), nullptr, TRUE))
        return 2;
#endif
    dkr::crash_reports::refresh_native_context(true);
    dkr::crash_reports::print_native_frame(reinterpret_cast<std::uintptr_t>(&main), 1);
#ifdef _WIN32
    dkr::crash_reports::print_native_frame(
        reinterpret_cast<std::uintptr_t>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetCurrentProcessId")), 2);
    SymCleanup(GetCurrentProcess());
#endif
#if defined(__linux__) && !defined(__ANDROID__)
#if defined(__x86_64__) || defined(__aarch64__)
    if (argc == 3) {
        // Neither test mapping is executed. Present a synthetic interrupted
        // context after the normal ELF snapshot, including a bad SP case.
        const int fd = open(argv[2], O_RDONLY);
        if (fd < 0)
            return 2;
        const auto* file = mmap(nullptr, 4096, PROT_READ, MAP_PRIVATE, fd, 0);
        close(fd);
        if (file == MAP_FAILED)
            return 3;
        dkr::crash_reports::print_native_frame(reinterpret_cast<std::uintptr_t>(file) + 8, 2);
        const auto* region = mmap(nullptr, 4096, PROT_READ | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (region == MAP_FAILED)
            return 4;
        const auto pc = reinterpret_cast<std::uintptr_t>(region) + 16;
        static int data;
        std::uintptr_t stack[64] = {0x12345678, reinterpret_cast<std::uintptr_t>(&data),
                                    reinterpret_cast<std::uintptr_t>(&main)};
        const auto sp = argv[1][0] == 'a' ? reinterpret_cast<std::uintptr_t>(stack) : std::uintptr_t{0x1000};
        ucontext_t context{};
#if defined(__x86_64__)
        context.uc_mcontext.gregs[REG_RIP] = pc;
        context.uc_mcontext.gregs[REG_RSP] = sp;
#elif defined(__aarch64__)
        context.uc_mcontext.pc = pc;
        context.uc_mcontext.sp = sp;
#endif
        siginfo_t info{};
        info.si_code = SEGV_MAPERR;
        prctl(PR_SET_NAME, "renderer/\n", 0, 0, 0);
        dkr::crash_reports::fatal_signal(SIGSEGV, &info, &context);
    }
#endif
    if (argc > 1) {
        struct sigaction action {};
        action.sa_sigaction = [](int signal, siginfo_t* info, void* context) {
            dkr::crash_reports::fatal_signal(signal, info, context);
        };
        sigemptyset(&action.sa_mask);
        action.sa_flags = SA_SIGINFO;
        sigaction(SIGSEGV, &action, nullptr);
        raise(SIGSEGV);
    }
#else
    (void)argc;
#endif
    (void)argv;
}
