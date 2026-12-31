#pragma once
#include "session.hpp"

namespace dkr::diagnostics {
struct Panel {
    static constexpr auto title = "Send Diagnostic Logs";
    Session session;
    std::string version, platform;
    Transport post;
    bool enabled;

    Panel(std::string build, std::string device, Transport transport, bool available)
        : version(std::move(build)), platform(std::move(device)), post(std::move(transport)), enabled(available) {}

    const char* action(Account account) const {
        if (session.stage == Stage::Select)
            return session.selected() ? "Preview logs" : nullptr;
        if (!enabled || !session.bound(account))
            return nullptr;
        if (session.stage == Stage::Preview)
            return "Review send";
        if (session.stage == Stage::Confirm)
            return "Send now";
        if (session.stage == Stage::Failed && session.retry)
            return "Retry";
        return nullptr;
    }

    // Same command surface for mouse, controller and isolated interaction tests.
    void activate(Account account) {
        if (!action(account))
            return;
        if (session.stage == Stage::Select)
            session.review(version, platform);
        else if (session.stage == Stage::Confirm)
            session.send(account, post);
        else
            session.confirm(account);
    }
};
} // namespace dkr::diagnostics
