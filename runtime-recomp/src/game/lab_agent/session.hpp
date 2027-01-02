#pragma once

#include <SDL.h>
#include "channel.hpp"
#include "instructions.hpp"
#include "imgui/imgui.h"
#include <json/json.hpp>
#include <algorithm>
#include <chrono>
#include <deque>
#include <vector>
#include <cstdint>
#include <stdexcept>

namespace dkr::lab_agent {
using Json = nlohmann::json;

inline void check(bool ok, const char* reason) {
    if (!ok)
        throw std::invalid_argument(reason);
}

inline int integer(const Json& obj, const char* key, int low, int high) {
    check(obj.contains(key) && obj.at(key).is_number_integer(), "Expected integer");
    const auto& v = obj.at(key);
    check(v >= low && v <= high && (!v.is_number_unsigned() || v.get<std::uint64_t>() <= std::uint64_t(high)),
          "Outside allowed range");
    return v.get<int>();
}

inline std::string name(const Json& args, const char* key) {
    check(args.contains(key) && args.at(key).is_string(), "Expected an identifier");
    auto text = args.at(key).get<std::string>();
    check(!text.empty() && text.size() <= 64 &&
              text.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == text.npos,
          "Invalid identifier");
    return text;
}

inline double number(const Json& v, double low, double high) {
    check(v.is_number(), "Expected a number");
    auto n = v.get<double>();
    check(n >= low && n <= high, "Outside supported range");
    return n;
}

inline int index(const Json& args, const char* key, size_t size) {
    check(size > 0, "Empty collection");
    return integer(args, key, 0, int(size) - 1);
}

class Session {
    using Clock = std::chrono::steady_clock;
    enum class Phase { Off, Invite, Confirm, Active };
    Phase phase = Phase::Off;
    Channel channel;
    Clock::time_point expiry{}, deadline{}, due{};
    std::string key, project, pairCode, response, scope;
    std::deque<std::string> log;
    int step = 1, revision = 0, frame = -1, past = 0, future = 0;
    bool paused = false;
    std::string reviewRequested, reviewAccepted, lastRequest, lastReply;
    static bool supported(std::string_view editor, std::string_view action) {
        return action == "request.review" || action == "request.save" || action == "request.export" ||
               action == "request.test" || (editor == "cmc" && action == "request.build") ||
               (editor == "track" && action == "request.preview");
    }

    void note(const std::string& text) {
        if (log.size() == 12)
            log.pop_front();
        log.push_back(text);
    }

    // Strict JSON with a small nesting limit and unique keys at each level.
    static Json decode(const std::string& bytes) {
        std::array<std::vector<std::string>, 5> keys;
        return Json::parse(bytes, [&](int depth, Json::parse_event_t event, Json& value) {
            check(depth >= 0 && depth < 5, "Bad depth");
            auto& fields = keys[size_t(depth)];
            if (event == Json::parse_event_t::key) {
                auto name = value.get<std::string>();
                check(fields.size() < 12 && std::find(fields.begin(), fields.end(), name) == fields.end(), "Bad key");
                fields.push_back(name);
            }
            return true;
        });
    }

  public:
    std::string take_review() {
        auto accepted = reviewAccepted;
        reviewAccepted.clear();
        return accepted;
    }
    bool active() const {
        return phase != Phase::Off;
    }
    void stop() {
        reviewRequested.clear();
        reviewAccepted.clear();
        lastRequest.clear();
        lastReply.clear();
        channel.close();
        phase = Phase::Off;
        key.clear();
        response.clear();
        scope.clear();
    }

    void button(const char* editor, const char* projectName, const std::string& id, const char* permission,
                std::string_view sdk = {}) {
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
        namespace ui = ImGui;
        if (ui::Button("Agent Mode"))
            ui::OpenPopup("Local Agent Mode");
        if (!ui::BeginPopup("Local Agent Mode"))
            return;
        ui::PushTextWrapPos(ui::GetCursorPosX() + ui::GetFontSize() * 24.f);
        ui::Text("%s  /  %.55s", editor, projectName);
        ui::TextUnformatted(permission);
        ui::TextWrapped("Copy instructions to a trusted local agent. Add your request at the bottom. "
                        "Compare the code before allowing edits. Take Over stops access.");
        ui::PopTextWrapPos();
        if (ui::Button("Cancel"))
            ui::CloseCurrentPopup();
        if (ui::CollapsingHeader("View Instructions")) {
            ui::BeginChild(
                "AgentInstructions",
                {std::min(ui::GetIO().DisplaySize.x * .6f, ui::GetFontSize() * 30.f), ui::GetIO().DisplaySize.y * .3f},
                true);
            auto preview = instructions(editor, projectName, sdk, permission, "[Hidden until copied]");
            ui::PushTextWrapPos(0);
            ui::TextUnformatted(preview.c_str());
            ui::PopTextWrapPos();
            ui::EndChild();
        }
        const bool full = ui::Button("Copy Agent Instructions");
        if (full || ui::Button("Copy Invitation Only")) {
            try {
                auto address = token();
                key = token();
                project = token();
                check(channel.open(address), "Local transport unavailable");
                scope = id;
                step = 1;
                revision = past = future = 0;
                paused = false;
                log.clear();
                frame = ui::GetFrameCount();
                deadline = Clock::now() + std::chrono::seconds(90);
                expiry = Clock::now() + std::chrono::minutes(10);
                phase = Phase::Invite;
                const auto ticket = address + "." + key;
                const auto copy = full ? instructions(editor, projectName, sdk, permission, ticket) : ticket;
                check(SDL_SetClipboardText(copy.c_str()) == 0, "Clipboard unavailable");
                ui::CloseCurrentPopup();
            } catch (...) {
                stop();
                ui::OpenPopup("Pairing unavailable");
            }
        }
        if (ui::BeginPopup("Pairing unavailable")) {
            ui::TextUnformatted("Could not create a private connection.");
            ui::EndPopup();
        }
        ui::EndPopup();
#else
        (void)editor;
        (void)projectName;
        (void)id;
        (void)permission;
#endif
    }

    // Called on the UI thread only. One request per visible step, no detached work.
    template <class Snapshot, class Apply>
    void bar(const char* editor, const std::string& id, Snapshot snapshot, Apply apply) {
        if (!active())
            return;
        namespace ui = ImGui;
        const auto now = Clock::now();
        const auto current = ui::GetFrameCount();
        if (id != scope || now > expiry || now > deadline || current != frame + 1 ||
            ui::IsKeyPressed(ImGuiKey_Escape, false) || ui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
            stop();
            return;
        }
        frame = current;
        if (ui::Button("Take Over")) {
            stop();
            return;
        }
        ui::SameLine();
        if (phase == Phase::Invite) {
            ui::TextUnformatted("Agent Mode  /  Paste into your local agent and add your request.");
        } else if (phase == Phase::Confirm) {
            ui::Text("Match code %s", pairCode.c_str());
            ui::SameLine();
            if (ui::Button("Allow edits")) {
                phase = Phase::Active;
                due = now;
                deadline = now + std::chrono::seconds(90);
                note("Paired for this project only");
                response =
                    Json{{"status", "ready"}, {"editor", editor}, {"project", project}, {"revision", 0}, {"step", 0}}
                        .dump();
            }
            return;
        } else {
            if (!reviewRequested.empty() && response.empty()) {
                ui::Text("Review request: %s", reviewRequested.c_str());
                ui::SameLine();
                if (ui::Button("Review and take over")) {
                    auto kind = reviewRequested;
                    stop();
                    reviewAccepted = kind;
                    return;
                }
                ui::SameLine();
                if (ui::Button("Keep editing"))
                    reviewRequested.clear();
                return;
            }
            if (ui::Button(paused ? "Resume" : "Pause"))
                paused = !paused;
            ui::SameLine();
            if (ui::Button("Activity"))
                ui::OpenPopup("Recent steps");
            if (ui::BeginPopup("Recent steps")) {
                for (const auto& line : log)
                    ui::TextUnformatted(line.c_str());
                ui::EndPopup();
            }
            ui::SameLine();
            ui::TextColored({1, .8f, .32f, 1}, "%s  /  %s", paused ? "Paused" : "Agent", log.back().c_str());
            if (paused || ui::GetIO().AppFocusLost || ui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) ||
                ui::IsAnyItemActive())
                return;
        }
        if (!response.empty()) {
            if (!channel.send(response))
                stop();
            response.clear();
            return;
        }
        if (phase == Phase::Active && now < due)
            return;
        std::string bytes;
        if (!channel.poll(bytes)) {
            stop();
            return;
        }
        if (bytes.empty())
            return;
        try {
            const auto req = decode(bytes);
            check(req.is_object() && integer(req, "v", 1, 1) == 1, "Protocol");
            if (phase == Phase::Invite) {
                check(req.size() == 3 && req.at("key") == key, "Bad invitation");
                pairCode = std::to_string(integer(req, "code", 100000, 999999));
                key.clear();
                phase = Phase::Confirm;
                return;
            }
            if (bytes == lastRequest) {
                response = lastReply;
                return;
            }
            check(req.size() == 7 && req.at("project") == project && req.at("editor") == editor &&
                      integer(req, "step", step, step) == step && req.at("args").is_object() &&
                      req.at("action").is_string(),
                  "Wrong session");
            auto action = req.at("action").get<std::string>();
            const auto& args = req.at("args");
            check(!action.empty() && action.size() <= 32 &&
                      action.find_first_not_of("abcdefghijklmnopqrstuvwxyz.") == action.npos,
                  "Bad action");
            Json reply{{"step", step}, {"editor", editor}, {"project", project}};
            std::string label = std::to_string(step++) + "  " + action;
            try {
                integer(req, "revision", revision, revision);
                const bool read = action == "snapshot" || action == "discover";
                const bool undo = action == "undo", redo = action == "redo";
                if (action == "discover" || undo || redo)
                    check(args.empty(), "Unexpected arguments");
                const bool review = supported(editor, action);
                check(review || !action.starts_with("request."), "Review request unavailable in this lab");
                const bool focus = action == "object.select" || action == "source.select" || action == "mesh.select" ||
                                   action == "node.select" || action == "scene.select" || action == "track.select";
                if (review) {
                    check(args.empty(), "Unexpected arguments");
                    reviewRequested = action.substr(8);
                } else if (focus) {
                    label += "  " + apply(action, args);
                } else if (!read) {
                    check(revision < 64, "Edit limit reached");
                    check((!undo || past > 0) && (!redo || future > 0), "No session edit");
                    const auto summary = apply(action, args);
                    ++revision;
                    if (undo) {
                        --past;
                        ++future;
                    } else {
                        ++past;
                        future = redo ? future - 1 : 0;
                    }
                    label += "  " + summary;
                }
                reply["status"] = review ? "requested" : (read || focus) ? "ok" : "applied";
                reply["snapshot"] = snapshot(read ? args : Json::object());
                auto& state = reply["snapshot"];
                if (state.contains("actions")) {
                    for (auto name :
                         {"request.save", "request.export", "request.test", "request.build", "request.preview"})
                        if (supported(editor, name))
                            state["actions"].push_back(name);
                }
                if (reply.dump().size() > 3500)
                    reply["snapshot"] = {{"detail", "Too large for one reply. Query a smaller field."}};
            } catch (const std::invalid_argument& error) {
                reply["status"] = "rejected";
                reply["reason"] = error.what();
                label += "  rejected";
            } catch (const Json::exception&) {
                reply["status"] = "rejected";
                reply["reason"] = "Invalid field or value";
                label += "  rejected";
            }
            note(label);
            reply["revision"] = revision;
            reply["undo"] = past;
            reply["redo"] = future;
            response = reply.dump();
            lastRequest = bytes;
            lastReply = response;
            due = now + std::chrono::milliseconds(750);
            deadline = now + std::chrono::seconds(90);
        } catch (...) {
            stop();
        }
    }
};
} // namespace dkr::lab_agent
