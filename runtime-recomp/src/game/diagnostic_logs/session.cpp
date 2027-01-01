#include "session.hpp"
#include "diagnostics/runtime_log_archive.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <ctime>
#include <fstream>
#include <json/json.hpp>
#include <random>
#include <stdexcept>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace dkr::diagnostics {
namespace {
namespace fs = std::filesystem;
using namespace std::string_view_literals;
using Json = nlohmann::json;
struct SelectionError : std::runtime_error {
    using std::runtime_error::runtime_error;
};
constexpr std::size_t Window = 256 * 1024;
constexpr std::size_t MaxLog = 65536;

bool direct(const fs::path& p, fs::file_type type) {
    std::error_code ec;
    if (fs::symlink_status(p, ec).type() != type || ec)
        return false;
    if (type == fs::file_type::regular && (fs::hard_link_count(p, ec) != 1 || ec))
        return false;
#ifdef _WIN32
    const auto attrs = GetFileAttributesW(p.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT))
        return false;
#endif
    const auto real = fs::canonical(p, ec);
    return !ec && real == fs::absolute(p).lexically_normal();
}

std::string read_tail(const Entry& entry, bool& cropped) {
    const auto unavailable = [] {
        return SelectionError("This log changed or is in use. Reopen Support or choose the previous session.");
    };
    if (!direct(entry.path.parent_path(), fs::file_type::directory) || !direct(entry.path, fs::file_type::regular))
        throw unavailable();
    std::string data(std::min<std::uintmax_t>(Window, entry.size), '\0');
    const auto offset = entry.size - data.size();
    cropped = offset != 0;
#ifdef _WIN32
    struct File {
        HANDLE h;
        ~File() {
            if (h != INVALID_HANDLE_VALUE)
                CloseHandle(h);
        }
    } file{CreateFileW(entry.path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                       nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
    BY_HANDLE_FILE_INFORMATION info{};
    LARGE_INTEGER at{};
    at.QuadPart = static_cast<LONGLONG>(offset);
    DWORD got = 0;
    if (file.h == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(file.h, &info) || info.nNumberOfLinks != 1 ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
        !SetFilePointerEx(file.h, at, nullptr, FILE_BEGIN) ||
        !ReadFile(file.h, data.data(), static_cast<DWORD>(data.size()), &got, nullptr) || got != data.size())
        throw unavailable();
#else
    struct File {
        int fd;
        ~File() {
            if (fd >= 0)
                ::close(fd);
        }
    } parent{::open(entry.path.parent_path().c_str(), O_RDONLY | O_CLOEXEC | O_DIRECTORY | O_NOFOLLOW)};
    if (parent.fd < 0)
        throw unavailable();
    File file{::openat(parent.fd, entry.path.filename().c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW)};
    struct stat info {};
    if (file.fd < 0 || ::fstat(file.fd, &info) || !S_ISREG(info.st_mode) || info.st_nlink != 1 ||
        ::pread(file.fd, data.data(), data.size(), static_cast<off_t>(offset)) != static_cast<ssize_t>(data.size()))
        throw unavailable();
#endif
    if (cropped) {
        const auto newline = data.find('\n');
        data.erase(0, newline == data.npos ? data.size() : newline + 1);
    }
    return data;
}

// Free-form log values can include arbitrary names and secrets. Only emit known
// event labels, bounded technical counters and fixed terms, never raw text.
std::string event(std::string_view line) {
    if (line.empty() || line.size() > 2048 || line.find('\0') != line.npos)
        return {};
    std::string lower(line);
    for (auto& c : lower)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    line = lower;
    // Make support test reports unmistakable. Never pass through free-form text.
    if (line == "[launcher] synthetic diagnostic test" || line == "[launcher] synthetic diagnostic test\r")
        return "[launcher] synthetic diagnostic test";
    for (auto forbidden :
         {"chat",      "message=",      "nickname",   "username", "account", "cookie",   "token",  "invite",
          "password",  "authorization", "credential", "bearer",   "ticket",  "webhook",  "secret", "session_id",
          "room code", "room_code",     "lobby code", "[dm]",     "discord", "email",    "@",      "://",
          "/home/",    "/users/",       "path=",      "ip=",      "private", "passcode", "pin="})
        if (line.find(forbidden) != line.npos)
            return {};
    static constexpr std::string_view topics[]{
        "boot",         "renderer", "render",      "graphics",        "visual-assets",
        "textures",     "texture",  "assets",      "vulkan",          "d3d12",
        "rt64",         "video",    "audio",       "input",           "controller",
        "gamepad",      "online",   "netplay",     "lobby",           "party",
        "rollback",     "rotation", "spectator",   "adventure-view",  "jointventure",
        "player",       "perf",     "performance", "frame",           "timing",
        "mod",          "mods",     "legacy",      "magic",           "cmc",
        "save",         "storage",  "crash",       "warning",         "error",
        "runtime",      "sdl",      "loading",     "update",          "launcher",
        "race",         "game",     "checkpoint",  "checkpoint-send", "checkpoint-receive",
        "departure",    "neutral",  "continuity",  "input-rate",      "present",
        "render-probe", "window",   "device",      "cache",           "display",
        "memory",       "rom"};
    std::string out;
    while (line.starts_with('[')) {
        auto end = line.find(']');
        if (end == line.npos || end > 40)
            return {};
        auto group = line.substr(1, end - 1);
        if (std::find(std::begin(topics), std::end(topics), group) != std::end(topics))
            out += "[" + std::string(group) + "]";
        line.remove_prefix(end + 1);
        if (out.size() > 68)
            return {};
    }
    if (out.empty())
        return {};
    for (auto word : {"keeping originals",
                      "skipped profile",
                      "recovered damaged cache",
                      "cache unavailable",
                      "alternate image cache",
                      "using generated profiles",
                      "pack skipped",
                      "rejected",
                      "failed",
                      "failure",
                      "disabled",
                      "timeout",
                      "expired",
                      "disconnect",
                      "dropped",
                      "lost",
                      "blocked",
                      "unavailable",
                      "fallback",
                      "missing",
                      "invalid",
                      "warning",
                      "error",
                      "enabled",
                      "restored",
                      "connected",
                      "loaded",
                      "ready",
                      "started",
                      "complete",
                      "persistent runtime log"}) {
        if (line.find(word) != line.npos) {
            out += " ";
            out += word;
            break;
        }
    }
    for (auto word : {"vulkan", "d3d12", "opengl", "modern", "accurate"}) {
        if (line.find(word) != line.npos) {
            out += " ";
            out += word;
        }
    }
    constexpr std::string_view keys[]{
        "epoch",  "frame",  "frames",     "confirmed", "frontier", "fps",      "ms",      "width",
        "height", "scale",  "samples",    "jitter",    "loss",     "delay",    "lag",     "late",
        "bytes",  "size",   "count",      "slot",      "seat",     "level",    "lap",     "players",
        "view",   "api",    "chosen-api", "personal",  "split",    "errno",    "targets", "model-targets",
        "packs",  "models", "queued",     "dropped",   "skipped",  "received", "result"};
    // Parse the renderer's positional counters as well as key=value metrics.
    auto number = [](std::string_view value) {
        return value.size() <= 9 && !value.empty() && value.find_first_not_of("0123456789") == value.npos;
    };
    for (auto rest = line; !rest.empty() && out.size() < 240;) {
        auto sep = rest.find_first_of(" \t,\r;");
        auto field = rest.substr(0, sep);
        rest = sep == rest.npos ? std::string_view{} : rest.substr(sep + 1);
        auto eq = field.find('=');
        if (eq != field.npos && std::find(std::begin(keys), std::end(keys), field.substr(0, eq)) != std::end(keys) &&
            number(field.substr(eq + 1)))
            out += " " + std::string(field);
        if (out.starts_with("[visual-assets]") && number(field))
            for (auto label : {"model targets"sv, "targets"sv, "packs"sv, "relocated character vehicle parts"sv})
                if (rest.starts_with(label))
                    out += " " + std::string(field) + " " + std::string(label);
    }
    return out;
}

std::string identifier() {
    std::random_device source;
    std::string value;
    for (int i = 0; i < 32; ++i)
        value += "0123456789abcdef"[source() & 15];
    return value;
}

std::string date(fs::file_time_type modified) {
    const auto time =
        std::chrono::system_clock::to_time_t(std::chrono::time_point_cast<std::chrono::system_clock::duration>(
            std::chrono::system_clock::now() + (modified - fs::file_time_type::clock::now())));
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &time);
#else
    localtime_r(&time, &local);
#endif
    char buffer[40]{};
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d  %H:%M", &local);
    return buffer;
}
} // namespace

std::vector<Entry> discover(const fs::path& root) {
    std::vector<Entry> files;
    if (root.empty() || !direct(root, fs::file_type::directory))
        return files;
    auto add = [&](const fs::path& path, const char* name, const char* label) {
        if (!direct(path, fs::file_type::regular))
            return;
        std::error_code ec;
        const auto bytes = fs::file_size(path, ec);
        if (ec || !bytes)
            return;
        const auto modified = fs::last_write_time(path, ec);
        if (!ec)
            files.push_back(
                {name,
                 std::string(label) + "    " + date(modified) + "    " + std::to_string((bytes + 1023) / 1024) + " KB",
                 path, bytes, modified});
    };
    add(root / "runtime.log", "runtime.log", "Current");
    add(root / "runtime-previous.log", "runtime-previous.log", "Previous");
    const auto archive = root / "history";
    if (direct(archive, fs::file_type::directory)) {
        auto saved = runtime::support::history::logs(archive);
        for (auto i = saved.rbegin(); i != saved.rend() && files.size() < 22; ++i)
            add(*i, "runtime-history.log", "Earlier");
    }
    return files;
}

Report prepare(const fs::path& root, const std::vector<Entry>& files, std::string version, std::string platform,
               std::stop_token stop) {
    Report report;
    report.platform = std::move(platform);
    report.version = std::move(version);
    report.request_id = identifier();
    const auto current = discover(root);
    Json logs = Json::array();
    for (const auto& entry : files) {
        if (!entry.selected)
            continue;
        const auto match = std::find_if(current.begin(), current.end(),
                                        [&](const Entry& f) { return entry.name == f.name && entry.path == f.path; });
        if (match == current.end() ||
            (entry.name != "runtime.log" && (entry.size != match->size || entry.modified != match->modified)))
            throw SelectionError("The selected log changed. Close this window and choose it again.");
        for (auto& existing : report.logs)
            if (existing.name == entry.name)
                throw SelectionError("Choose only one earlier session.");
        Log log;
        log.name = entry.name;
        auto data = read_tail(*match, log.cropped);
        // Work backwards to retain the newest relevant events when the cap is reached.
        for (std::string_view rest(data); !rest.empty();) {
            if (stop.stop_requested())
                throw SelectionError("Cancelled.");
            if (rest.back() == '\n')
                rest.remove_suffix(1);
            const auto begin = rest.rfind('\n') + 1;
            auto line = event(rest.substr(begin));
            rest = rest.substr(0, begin);
            if (line.empty()) {
                ++log.omitted;
                continue;
            }
            if (line.size() + 1 + log.text.size() > MaxLog) {
                log.cropped = true;
                break;
            }
            line += '\n';
            log.text.append(line.rbegin(), line.rend());
        }
        std::reverse(log.text.begin(), log.text.end());
        if (log.text.empty())
            throw SelectionError("A selected log has no shareable events. Choose another session.");
        logs.push_back({{"name", log.name}, {"text", log.text}});
        report.logs.push_back(std::move(log));
    }
    if (logs.empty())
        throw SelectionError("Select a log first.");
    report.body = Json{{"schema", 1},
                       {"requestId", report.request_id},
                       {"consent", true},
                       {"platform", report.platform},
                       {"version", report.version},
                       {"logs", std::move(logs)}}
                      .dump();
    if (report.body.size() > 196608)
        throw SelectionError("These logs are too large together. Select fewer sessions.");
    return report;
}

Outcome interpret(const Response& response, bool cancelled) {
    if (response.status == 200 || response.status == 201) {
        const auto data = Json::parse(response.json, nullptr, false);
        if (data.is_object() && data.contains("receipt") && data["receipt"].is_string() && data.contains("ok") &&
            data["ok"] == true && data.contains("status") && data["status"] == "sent") {
            auto receipt = data["receipt"].get<std::string>();
            if (receipt.size() == 32 && receipt.find_first_not_of("0123456789abcdef") == std::string::npos)
                return {Stage::Sent, receipt};
        }
    }
    if (cancelled)
        return {Stage::Failed, "Stopped waiting. Delivery is unconfirmed. Retry checks the same report.", true};
    switch (response.status) {
    case 401:
    case 403:
        return {Stage::Failed, "Sign in with an active account, then reopen this report."};
    case 400:
    case 413:
    case 415:
        return {Stage::Failed, "The service rejected the report. Check your selection or choose fewer logs."};
    case 409:
        return {Stage::Failed, "The report reference has already been used. Close and start again."};
    case 429:
        return {Stage::Failed, "Report limit reached. Wait before retrying. Up to three reports per hour.", true};
    case 202:
        return {Stage::Failed, "Still processing. Wait before checking the same report again.", true};
    default:
        return {Stage::Failed, "Delivery could not be confirmed. Check your connection and retry.", true};
    }
}

void Session::start(Stage s, std::function<Result(std::stop_token)> job) {
    message.clear();
    retry = false;
    cancelling = false;
    progress = 0;
    stage = s;
    try {
        std::packaged_task<Result(std::stop_token)> task(std::move(job));
        result = task.get_future();
        worker = std::jthread(std::move(task));
    } catch (...) {
        stage = Stage::Failed;
        message = "Could not start the task. Close and try again.";
    }
}
bool Session::busy() const {
    return stage == Stage::Reading || stage == Stage::Listing || stage == Stage::Sending;
}
bool Session::bound(Account account) const {
    return !stale && owner && owner == account;
}
void Session::open(fs::path directory, Account account) {
    if (stage != Stage::Closed)
        return;
    owner = account;
    stale = false;
    root = std::move(directory);
    start(Stage::Listing, [path = root](std::stop_token) { return Result{{Stage::Select, {}}, discover(path), {}}; });
}
bool Session::selected() const {
    return std::any_of(entries.begin(), entries.end(), [](const Entry& e) { return e.selected; });
}
bool Session::toggle(std::size_t i) {
    if (stage != Stage::Select || i >= entries.size())
        return false;
    const bool next = !entries[i].selected;
    for (auto& entry : entries)
        if (entry.name == entries[i].name)
            entry.selected = false;
    entries[i].selected = next;
    message.clear();
    return true;
}
void Session::review(std::string version, std::string platform) {
    if (stage != Stage::Select || !selected())
        return;
    start(Stage::Reading, [path = root, files = entries, version, platform](std::stop_token stop) {
        try {
            return Result{{Stage::Preview, {}}, {}, prepare(path, files, version, platform, stop)};
        } catch (const SelectionError& e) {
            return Result{{Stage::Select, e.what()}, {}, {}};
        }
    });
}
void Session::confirm(Account account) {
    if (bound(account) && (stage == Stage::Preview || (stage == Stage::Failed && retry))) {
        stage = Stage::Confirm;
        message.clear();
    }
}
void Session::send(Account account, Transport post) {
    if (!bound(account) || stage != Stage::Confirm || !post || preview.body.empty())
        return;
    start(Stage::Sending, [this, post = std::move(post), epoch = *owner](std::stop_token stop) {
        Response response;
        try {
            if (!stop.stop_requested())
                response = post(preview, epoch, stop, progress);
        } catch (...) {
            response = {};
        }
        return Result{interpret(response, stop.stop_requested()), {}, {}};
    });
}
void Session::back() {
    if (busy()) {
        cancelling = true;
        worker.request_stop();
    } else if (stage == Stage::Confirm || (stage == Stage::Failed && retry)) {
        stage = Stage::Preview;
        message.clear();
    } else if (stage == Stage::Preview || (stage == Stage::Failed && !entries.empty())) {
        preview = {};
        stage = Stage::Select;
        message.clear();
    } else {
        close();
    }
}
void Session::poll(Account account) {
    using namespace std::chrono_literals;
    if (stage == Stage::Closed)
        return;
    if (owner != account && !stale) {
        stale = true;
        if (busy())
            back();
    }
    if (busy()) {
        if (result.wait_for(0s) != std::future_status::ready)
            return;
        try {
            auto r = result.get();
            if (cancelling && stage != Stage::Sending) {
                stage = Stage::Closed;
                close();
                return;
            }
            if (r.outcome.stage == Stage::Select && stage == Stage::Listing)
                entries = std::move(r.files);
            if (r.outcome.stage == Stage::Preview)
                preview = std::move(r.report);
            message = std::move(r.outcome.message);
            retry = r.outcome.retry;
            stage = r.outcome.stage;
        } catch (...) {
            stage = Stage::Failed;
            message = "Could not prepare diagnostic logs. Close the window and try again.";
        }
        cancelling = false;
    }
    if (stale) {
        preview = {};
        entries.clear();
        message = "Account changed. Reopen the report before sending.";
        stage = Stage::Failed;
        retry = false;
    }
}
void Session::close() {
    if (busy()) {
        back();
        return;
    }
    entries.clear();
    preview = {};
    owner.reset();
    stage = Stage::Closed;
    message.clear();
    retry = false;
    cancelling = false;
    stale = false;
}
} // namespace dkr::diagnostics
