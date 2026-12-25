#pragma once
#include <json/json.hpp>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#if defined(_WIN32)
#include <Windows.h>
#elif defined(__linux__) || defined(__APPLE__)
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#endif

namespace dkr::presence {
// One small local Discord IPC connection. Never pass profile data, account
// credentials or a private lobby code to Discord.
class Pipe {
#if defined(_WIN32)
    HANDLE pipe = INVALID_HANDLE_VALUE;
    bool transfer(bool write, void* data, DWORD count) {
        OVERLAPPED job{};
        job.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!job.hEvent)
            return false;
        DWORD done = 0;
        bool ok = write ? WriteFile(pipe, data, count, &done, &job) : ReadFile(pipe, data, count, &done, &job);
        if (!ok && GetLastError() == ERROR_IO_PENDING) {
            if (WaitForSingleObject(job.hEvent, 500) != WAIT_OBJECT_0)
                CancelIoEx(pipe, &job);
            ok = GetOverlappedResult(pipe, &job, &done, TRUE);
        }
        CloseHandle(job.hEvent);
        return ok && done == count;
    }
#elif defined(__linux__) || defined(__APPLE__)
    int fd = -1;
#endif
    std::string received;

  public:
    ~Pipe() {
        close();
    }
    void close() {
#if defined(_WIN32)
        if (pipe != INVALID_HANDLE_VALUE)
            CloseHandle(pipe);
        pipe = INVALID_HANDLE_VALUE;
#elif defined(__linux__) || defined(__APPLE__)
        if (fd >= 0)
            ::close(fd);
        fd = -1;
#endif
        received.clear();
    }
    bool connect() {
        close();
        for (unsigned i = 0; i < 10; ++i) {
            const auto name = "discord-ipc-" + std::to_string(i);
#if defined(_WIN32)
            pipe =
                CreateFileA(("\\\\.\\pipe\\" + name).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                            FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
            if (pipe != INVALID_HANDLE_VALUE)
                return true;
#elif defined(__linux__) || defined(__APPLE__)
            const char* dir = std::getenv("XDG_RUNTIME_DIR");
            if (!dir)
                dir = std::getenv("TMPDIR");
            const auto path = std::string(dir ? dir : "/tmp") + "/" + name;
            sockaddr_un address{};
            if (path.size() >= sizeof(address.sun_path))
                continue;
            address.sun_family = AF_UNIX;
            std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
            fd = socket(AF_UNIX, SOCK_STREAM, 0);
            if (fd < 0)
                return false;
            fcntl(fd, F_SETFD, FD_CLOEXEC);
            fcntl(fd, F_SETFL, O_NONBLOCK);
#if defined(__APPLE__)
            int on = 1;
            setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif
            if (::connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0)
                return true;
            close();
#endif
        }
        return false;
    }
    bool send(unsigned op, const std::string& json) {
        if (json.size() > 65536)
            return false;
        std::string wire(8, '\0');
        wire[0] = char(op);
        for (unsigned i = 0; i < 4; i++)
            wire[4 + i] = char(json.size() >> (8 * i));
        wire += json;
#if defined(_WIN32)
        return transfer(true, wire.data(), static_cast<DWORD>(wire.size()));
#elif defined(__linux__) || defined(__APPLE__)
        return ::send(fd, wire.data(), wire.size(),
#ifdef MSG_NOSIGNAL
                      MSG_NOSIGNAL
#else
                      0
#endif
                      ) == static_cast<ssize_t>(wire.size());
#else
        return false;
#endif
    }
    bool pump(bool& ready, bool& confirmed) {
        char bytes[4096];
#if defined(_WIN32)
        DWORD count = 0;
        if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &count, nullptr))
            return false;
        count = std::min<DWORD>(count, sizeof(bytes));
        if (count && !transfer(false, bytes, count))
            return false;
#elif defined(__linux__) || defined(__APPLE__)
        auto count = recv(fd, bytes, sizeof(bytes), 0);
        if (count == 0)
            return false;
        if (count < 0)
            return errno == EWOULDBLOCK || errno == EAGAIN || errno == EINTR;
#else
        const int count = 0;
#endif
        received.append(bytes, std::size_t(count));
        while (received.size() >= 8) {
            std::uint32_t op = 0, n = 0;
            for (unsigned i = 0; i < 4; i++) {
                op |= std::uint32_t(std::uint8_t(received[i])) << (8 * i);
                n |= std::uint32_t(std::uint8_t(received[i + 4])) << (8 * i);
            }
            if (n > 65536 || op == 2)
                return false;
            if (received.size() < n + 8)
                break;
            const auto body = received.substr(8, n);
            received.erase(0, n + 8);
            if (op == 3) {
                if (!send(4, body))
                    return false;
                continue;
            }
            if (op != 1)
                continue;
            auto msg = nlohmann::json::parse(body, nullptr, false);
            if (!msg.is_object() || msg["evt"] == "ERROR")
                return false;
            if (msg["evt"] == "READY")
                ready = true;
            if (msg["cmd"] == "SET_ACTIVITY")
                confirmed = true;
        }
        return true;
    }
};
class Client {
    using Json = nlohmann::json;
    std::mutex lock;
    std::string id, detail;
    std::atomic<bool> active = false;
    std::jthread thread;
    void run(std::stop_token stop) {
        using namespace std::chrono_literals;
        using Clock = std::chrono::steady_clock;
        Pipe pipe;
        std::string sent, app;
        bool ready = false, confirmed = false;
        auto next = Clock::time_point{}, deadline = next;
        unsigned serial = 0;
        while (!stop.stop_requested()) {
            std::this_thread::sleep_for(200ms);
            std::string expected, status;
            {
                std::lock_guard guard(lock);
                expected = id;
                status = detail;
            }
            if (expected != app) {
                pipe.close();
                app.clear();
                active = false;
                if (expected.empty() || Clock::now() < next)
                    continue;
                next = Clock::now() + 15s;
                if (!pipe.connect() || !pipe.send(0, Json{{"v", 1}, {"client_id", expected}}.dump()))
                    continue;
                app = expected;
                sent.clear();
                ready = confirmed = false;
                deadline = Clock::now() + 6s;
            }
            if (app.empty())
                continue;
            if (!pipe.pump(ready, confirmed) || (!confirmed && Clock::now() > deadline)) {
                pipe.close();
                app.clear();
                active = false;
                next = Clock::now() + 15s;
                continue;
            }
            if (ready && sent != status && (sent.empty() || Clock::now() >= next)) {
#if defined(_WIN32)
                const auto pid = GetCurrentProcessId();
#elif defined(__linux__) || defined(__APPLE__)
                const auto pid = getpid();
#else
                const auto pid = 0;
#endif
                Json args = {{"pid", pid},
                             {"activity", {{"details", status}, {"state", "Diddy Kong Racing Recompiled"}}}};
                if (!pipe.send(
                        1, Json{{"cmd", "SET_ACTIVITY"}, {"args", args}, {"nonce", std::to_string(++serial)}}.dump())) {
                    pipe.close();
                    app.clear();
                    active = false;
                    continue;
                }
                sent = status;
                confirmed = false;
                next = Clock::now() + 5s;
                deadline = Clock::now() + 6s;
            }
            active = confirmed;
        }
    }

  public:
    bool connected() const {
        return active.load();
    }
    void update(std::string app, std::string status) {
        if (app.size() < 16 || app.size() > 21 || app.find_first_not_of("0123456789") != app.npos)
            app.clear();
        std::lock_guard guard(lock);
        if (id == app && detail == status)
            return;
        id = std::move(app);
        detail = std::move(status);
        if (!id.empty() && !thread.joinable()) {
            try {
                thread = std::jthread([this](std::stop_token stop) {
                    try {
                        run(stop);
                    } catch (...) {
                        active = false;
                    }
                });
            } catch (const std::system_error&) {
                id.clear();
            }
        }
    }
};
inline Client client;
} // namespace dkr::presence
