#include "diagnostic_logs/panel.hpp"

#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
using namespace dkr::diagnostics;
namespace fs = std::filesystem;
using namespace std::chrono_literals;
int checks = 0;
void check(bool value, const char* what) {
    if (!value)
        throw std::runtime_error(what);
    ++checks;
}
struct Profile {
    // CI can expose the temporary directory through a short name or a symlink.
    // The launcher only lets the user select logs under a direct path.
    fs::path root = fs::canonical(fs::temp_directory_path()) /
                    ("dkr-manual-logs-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Profile() {
        check(fs::create_directory(root), "unique temporary directory");
        fs::create_directory(root / "history");
        write("runtime.log",
              "[boot] DKR-R synthetic persistent runtime log\n[graphics] Vulkan width=1920 height=1080 fps=60\n");
        write("runtime-previous.log",
              "[visual-assets] revision, 72 targets, 1 packs, 64 model targets\n[party] frame=528 confirmed=528\n");
        write("history/runtime-1789000000000000-0.log", "[audio] dropped samples=3\n");
    }
    void write(const fs::path& file, const std::string& text) {
        std::ofstream stream(root / file, std::ios::binary);
        stream << text;
        check(stream.good(), "write synthetic log");
    }
    ~Profile() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
};
void wait(Session& s, Account user = 7) {
    for (int i = 0; i < 2000 && s.busy(); ++i) {
        std::this_thread::sleep_for(2ms);
        s.poll(user);
    }
    check(!s.busy(), "bounded task completion");
}
void open(Panel& p, Profile& data, Account user = 7) {
    auto& s = p.session;
    s.open(data.root, user);
    wait(s, user);
    check(s.stage == Stage::Select && s.entries.size() == 3 && !s.selected(), "choose a session");
    check(!p.action(user), "no selection means no action");
    for (std::size_t i = 0; i < s.entries.size(); ++i)
        check(s.toggle(i), "select synthetic log");
    check(p.action(user) == std::string_view("Preview logs"), "preview");
    p.activate(user);
    wait(s, user);
    check(s.stage == Stage::Preview && !s.preview.body.empty(), "prepare preview");
}

void exercise(bool fixture) {
    Profile data;
    unsigned calls = 0;
    std::string frozen;
    Panel p(
        "1.0.29", "windows",
        [&](const Report& r, unsigned generation, std::stop_token stop, std::atomic<unsigned>& percent) {
            check(generation == 7 && !stop.stop_requested(), "approved account");
            check(r.body == frozen, "exact approved snapshot");
            ++calls;
            percent = 100;
            if (fixture) {
                std::cout << r.body << std::endl;
                std::string line;
                check(bool(std::getline(std::cin, line)), "fixture response");
                const auto space = line.find(' ');
                return Response{unsigned(std::stoul(line.substr(0, space))), line.substr(space + 1)};
            }
            if (calls == 1)
                return Response{202, R"({"status":"pending"})"};
            return Response{200, R"({"ok":true,"status":"sent","receipt":"0123456789abcdef0123456789abcdef"})"};
        },
        true);
    auto& s = p.session;
    open(p, data);
    frozen = s.preview.body;
    check(s.preview.logs.size() == 3 && !calls, "preview is local");
    check(frozen.find("72 targets") != frozen.npos && frozen.find("64 model targets") != frozen.npos, "model counts");
    check(frozen.find("1789000000000000") == frozen.npos, "anonymous history label");
    data.write("runtime.log", "[boot] changed since preview\n");
    p.activate(7);
    check(s.stage == Stage::Confirm && !calls, "deliberate second confirmation");
    s.back();
    check(s.stage == Stage::Preview && !calls, "back before send");
    p.activate(7);
    check(p.action(7) == std::string_view("Send now"), "explicit send");
    p.activate(7);
    p.activate(7);
    wait(s);
    check(calls == 1, "single flight");
    if (!fixture) {
        check(s.stage == Stage::Failed && s.retry, "pending is inconclusive");
        p.activate(7);
        check(s.stage == Stage::Confirm && calls == 1, "manual retry confirmation");
        p.activate(7);
        wait(s);
        check(calls == 2, "one explicit retry");
    }
    check(s.stage == Stage::Sent && !p.action(7), "receipt only");
    if (fixture)
        std::cout << "receipt " << s.message << std::endl;
    s.close();
    check(s.stage == Stage::Closed && s.preview.body.empty(), "forget the preview");
}
void cases() {
    Profile data;
    data.write("runtime.log",
               "[chat] private text\n[online] token=sentinel\n[graphics] driver=Alice@example.invalid\n"
               "[input] path=C:\\Users\\Alice\\test code=7\n[party] peer=12345678901234567 ip=127.0.0.1\n"
               "[renderer] /home/person/notes https://example.invalid/\n[visual-assets] missing test\n"
               "[lobby] room code TEST1\n[boot] @name\n[boot] password=abc\n"
               "[launcher] synthetic diagnostic test\r\n[launcher] synthetic diagnostic test token=sentinel\n");
    data.write("secret.dmp", "MDMP");
    data.write("other.log", "[graphics] error");
    data.write("history/unknown.log", "[graphics] error");
    data.write("history/runtime-2-0.log", "[party] frame=1\n");
    auto files = discover(data.root);
    check(files.size() == 4, "owned regular logs only");
    files[0].selected = true;
    auto report = prepare(data.root, files, "1.0.29", "linux");
    for (auto hidden : {"sentinel", "Alice", "@", "127.0.0.1", "TEST1", "private", "/home", "invalid", "1234567890",
                        "password", "MDMP"})
        check(report.body.find(hidden) == report.body.npos, "private text");
    check(report.logs[0].omitted >= 5 && report.body.find("[visual-assets] missing") != report.body.npos,
          "safe event retained");
    const std::string marker = "[launcher] synthetic diagnostic test\n";
    check(report.logs[0].text.ends_with(marker) &&
              report.logs[0].text.find(marker) == report.logs[0].text.rfind(marker),
          "only a fixed synthetic label survives filtering");
    files[0].path = data.root / "other.log";
    bool refused = false;
    try {
        (void)prepare(data.root, files, "1.0.29", "linux");
    } catch (...) {
        refused = true;
    }
    check(refused, "never accept arbitrary paths");
    std::error_code ec;
    fs::create_symlink(data.root / "other.log", data.root / "history/runtime-4-0.log", ec);
    check(discover(data.root).size() == 4, "ignore links");
    std::string large;
    for (int i = 0; i < 13000; ++i)
        large += "[party] frame=54321 confirmed=54321\n";
    data.write("runtime.log", large);
    files = discover(data.root);
    files[0].selected = true;
    auto capped = prepare(data.root, files, "1.0.29", "steamdeck");
    check(capped.logs[0].cropped && capped.logs[0].text.size() <= 65536, "bounded tail");
    check(interpret({201, "{}"}, false).stage == Stage::Failed, "no false receipt");
    check(interpret({200, R"({"ok":true,"receipt":"anything","status":"sent"})"}, false).stage == Stage::Failed,
          "reject invalid receipt");
    for (auto code : {0U, 400U, 401U, 403U, 409U, 413U, 415U, 429U, 500U, 503U}) {
        auto result = interpret({code, "private server contents"}, false);
        check(result.stage == Stage::Failed && result.message.find("contents") == result.message.npos, "safe failure");
    }
    Profile other;
    Panel p(
        "1.0.29", "linux",
        [](const Report&, unsigned, std::stop_token stop, std::atomic<unsigned>& progress) {
            progress = 30;
            while (!stop.stop_requested())
                std::this_thread::sleep_for(1ms);
            return Response{};
        },
        true);
    open(p, other, {});
    check(!p.action({}) && !p.action(7), "offline preview only");
    p.session.close();
    open(p, other);
    p.enabled = false;
    check(!p.action(7), "disabled service");
    p.enabled = true;
    p.activate(7);
    p.session.poll(9);
    check(!p.action(9) && p.session.preview.body.empty(), "account fence");
    p.session.close();
    open(p, other);
    p.activate(7);
    p.activate(7);
    for (int i = 0; i < 200 && p.session.progress != 30; i++)
        std::this_thread::sleep_for(1ms);
    check(p.session.progress == 30, "upload progress");
    p.session.back();
    wait(p.session);
    check(p.session.stage == Stage::Failed && p.session.retry, "cancel without automatic retry");
}
} // namespace
int main(int argc, char** argv) {
    try {
        const bool fixture = argc == 2 && std::string_view(argv[1]) == "--synthetic-receiver";
        exercise(fixture);
        if (!fixture) {
            cases();
            std::cout << checks << " diagnostic checks passed\n";
        }
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
