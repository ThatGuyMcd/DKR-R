#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace dkr::runtime::renderer_benchmark {

class Trace {
  public:
    Trace() {
        const char* path = std::getenv("DKR_RENDER_BENCHMARK_TRACE");
        if (path != nullptr && path[0] != '\0')
            file_ = std::fopen(path, "wb");
        if (file_ != nullptr) {
            std::setvbuf(file_, buffer_.data(), _IOFBF, buffer_.size());
            std::fputs("event,steady_ns,id,dependency,value0,value1,value2,value3\n", file_);
        }
    }

    ~Trace() {
        if (file_ != nullptr)
            std::fclose(file_);
    }

    std::FILE* file() const {
        return file_;
    }

    Trace(const Trace&) = delete;
    Trace& operator=(const Trace&) = delete;

  private:
    std::array<char, 64 * 1024> buffer_{};
    std::FILE* file_ = nullptr;
};

inline std::FILE* output() {
    static Trace trace;
    return trace.file();
}

inline std::uint64_t timestamp_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

inline void record(const char* event, std::uint64_t id, std::uint64_t dependency, std::uint64_t value0 = 0,
                   std::uint64_t value1 = 0, std::uint64_t value2 = 0, std::uint64_t value3 = 0) {
    if (auto* out = output())
        std::fprintf(out, "%s,%llu,%llu,%llu,%llu,%llu,%llu,%llu\n", event,
                     static_cast<unsigned long long>(timestamp_ns()), static_cast<unsigned long long>(id),
                     static_cast<unsigned long long>(dependency), static_cast<unsigned long long>(value0),
                     static_cast<unsigned long long>(value1), static_cast<unsigned long long>(value2),
                     static_cast<unsigned long long>(value3));
}

} // namespace dkr::runtime::renderer_benchmark
