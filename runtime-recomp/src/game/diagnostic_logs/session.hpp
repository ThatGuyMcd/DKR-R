#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <future>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace dkr::diagnostics {
struct Entry {
    std::string name, label;
    std::filesystem::path path;
    std::uintmax_t size;
    std::filesystem::file_time_type modified;
    bool selected = false;
};
struct Log {
    std::string name, text;
    unsigned omitted = 0;
    bool cropped = false;
};
struct Report {
    std::vector<Log> logs;
    std::string version, platform, request_id, body;
};
struct Response {
    unsigned status = 0;
    std::string json;
};
using Account = std::optional<unsigned>;
using Transport = std::function<Response(const Report&, unsigned, std::stop_token, std::atomic<unsigned>&)>;
enum class Stage { Closed, Listing, Select, Reading, Preview, Confirm, Sending, Failed, Sent };
struct Outcome {
    Stage stage;
    std::string message;
    bool retry = false;
};
std::vector<Entry> discover(const std::filesystem::path& root);
Report prepare(const std::filesystem::path& root, const std::vector<Entry>& files, std::string version,
               std::string platform, std::stop_token stop = {});
Outcome interpret(const Response& response, bool cancelled);

// One active dialog. Only the selected, immutable preview can leave the process.
class Session {
  public:
    Stage stage = Stage::Closed;
    std::vector<Entry> entries;
    Report preview;
    std::string message;
    bool retry = false;
    bool cancelling = false;
    std::atomic<unsigned> progress{0};
    void open(std::filesystem::path directory, Account account);
    bool toggle(std::size_t i);
    bool selected() const;
    void review(std::string version, std::string platform);
    void confirm(Account account);
    void send(Account account, Transport post);
    void back();
    void poll(Account account);
    bool busy() const;
    bool bound(Account account) const;
    void close();

  private:
    struct Result {
        Outcome outcome;
        std::vector<Entry> files;
        Report report;
    };
    std::filesystem::path root;
    Account owner;
    bool stale = false;
    std::future<Result> result;
    std::jthread worker;
    void start(Stage s, std::function<Result(std::stop_token)> job);
};
} // namespace dkr::diagnostics
