#pragma once

#include <array>
#include <cstddef>
#include <cstring>
#include <random>
#include <string>
#include <string_view>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__linux__) && !defined(__ANDROID__)
#include <cerrno>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace dkr::lab_agent {

inline std::string token() {
    constexpr char hex[] = "0123456789abcdef";
    std::random_device entropy;
    std::string result;
    for (int i = 0; i < 4; ++i) {
        const auto word = entropy();
        for (int bit = 0; bit < 32; bit += 4)
            result += hex[(word >> bit) & 15];
    }
    return result;
}

// A ticket consists of an endpoint name and an independent single-use key.
// Message boundaries are preserved. No background thread, port or persistent file.
class Channel {
#if defined(_WIN32)
    HANDLE pipe = INVALID_HANDLE_VALUE;
    bool connected = false;
#elif defined(__linux__) && !defined(__ANDROID__)
    int listener = -1, peer = -1;
#endif
  public:
    static constexpr int limit = 4096;
    Channel() = default;
    Channel(const Channel&) = delete;
    Channel& operator=(const Channel&) = delete;
    ~Channel() {
        close();
    }
    void close() {
#if defined(_WIN32)
        if (pipe != INVALID_HANDLE_VALUE) {
            CloseHandle(pipe);
            pipe = INVALID_HANDLE_VALUE;
        }
        connected = false;
#elif defined(__linux__) && !defined(__ANDROID__)
        if (peer >= 0)
            ::close(peer);
        if (listener >= 0)
            ::close(listener);
        peer = listener = -1;
#endif
    }
    bool open(const std::string& id) {
        close();
#if defined(_WIN32)
        const std::string name = "\\\\.\\pipe\\dkrr-lab-" + id;
        pipe = CreateNamedPipeA(name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_NOWAIT | PIPE_REJECT_REMOTE_CLIENTS, 1,
                                limit, limit, 0, nullptr);
        return pipe != INVALID_HANDLE_VALUE;
#elif defined(__linux__) && !defined(__ANDROID__)
        listener = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        if (listener < 0)
            return false;
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        const std::string name = "dkrr-lab-" + id;
        if (name.size() >= sizeof(address.sun_path))
            return false;
        std::memcpy(address.sun_path + 1, name.data(), name.size());
        return !::bind(listener, reinterpret_cast<sockaddr*>(&address),
                       socklen_t(offsetof(sockaddr_un, sun_path) + 1 + name.size())) &&
               !::listen(listener, 1);
#else
        (void)id;
        return false;
#endif
    }
    // False means the channel must be revoked, including truncation or disconnect.
    bool poll(std::string& data) {
        data.clear();
        std::array<char, limit> buffer;
#if defined(_WIN32)
        if (!connected) {
            if (!ConnectNamedPipe(pipe, nullptr)) {
                auto error = GetLastError();
                if (error != ERROR_PIPE_CONNECTED)
                    return error == ERROR_PIPE_LISTENING;
            }
            connected = true;
        }
        DWORD available = 0, count = 0;
        if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr))
            return false;
        if (!available)
            return true;
        if (available > limit || !ReadFile(pipe, buffer.data(), limit, &count, nullptr) || !count)
            return false;
        data.assign(buffer.data(), count);
        return true;
#elif defined(__linux__) && !defined(__ANDROID__)
        if (peer < 0) {
            peer = ::accept4(listener, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
            if (peer < 0)
                return errno == EAGAIN || errno == EINTR;
            ::close(listener);
            listener = -1;
            ucred credentials{};
            socklen_t length = sizeof(credentials);
            if (getsockopt(peer, SOL_SOCKET, SO_PEERCRED, &credentials, &length) || credentials.uid != geteuid())
                return false;
        }
        const auto count = recv(peer, buffer.data(), buffer.size(), MSG_TRUNC);
        if (count < 0)
            return errno == EAGAIN || errno == EINTR;
        if (!count || count > limit)
            return false;
        data.assign(buffer.data(), size_t(count));
        return true;
#else
        return false;
#endif
    }
    bool send(std::string_view message) {
        if (message.empty() || message.size() > limit)
            return false;
#if defined(_WIN32)
        DWORD written = 0;
        return WriteFile(pipe, message.data(), DWORD(message.size()), &written, nullptr) && written == message.size();
#elif defined(__linux__) && !defined(__ANDROID__)
        return ::send(peer, message.data(), message.size(), MSG_NOSIGNAL) == ssize_t(message.size());
#else
        return false;
#endif
    }
};
} // namespace dkr::lab_agent
