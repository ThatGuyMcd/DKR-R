#include "player_stats/player_stats.hpp"

int main() {
    using namespace dkr::play_stats;
    Panel state;
    Screen page;
    page.local = new_profile();
    if (needs_review(page))
        return 1;
    page.account = "first";
    state.show(page);
    Choices consent{true, true, false, true, page.account, 0};
    if (!needs_review(page) || state.review(*state.view(), consent))
        return 2;
    page.remote["activity"] = Data::object();
    state.show(page);
    auto snapshot = state.view();
    if (!state.review(*snapshot, consent) || state.review(*snapshot, consent))
        return 3;
    Choices saved;
    if (state.take(&saved) != Change::review || !saved.platform || saved.share || state.take() != Change::none)
        return 4;
    page.local["prefs"]["rev"] = 1;
    state.show(page);
    if (state.review(*state.view(), consent))
        return 5;
    page.local["reviewedSharing"] = true;
    if (needs_review(page))
        return 6;
    page.account = "second";
    page.local = new_profile();
    state.show(page);
    if (!needs_review(page) || state.review(*snapshot, consent) || state.review(*state.view(), consent))
        return 7;
    credit(page.local, 123, 1, true, 2);
    if (!page.local.at("queue").empty())
        return 8;
    return 0;
}
