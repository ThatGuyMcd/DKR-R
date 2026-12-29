std::optional<dkr::online::SocialMember> OlLobbyProfile(std::string_view sender) {
    const auto directory = dkr::online::view();
    if (!directory->signed_in || !directory->connected || !directory->social_profiles || sender.empty())
        return std::nullopt;
    const dkr::online::SocialMember* match = nullptr;
    for (const auto& member : directory->members) {
        if (member.sender != sender)
            continue;
        if (match)
            return std::nullopt;
        match = &member;
    }
    if (!match)
        return std::nullopt;
    const auto local = dkr::runtime::netplay::friend_service().snapshot();
    if (!local || !dkr::profile::lobby_contact_visible(match->identity, local->friends, dkr::store::service().view()))
        return std::nullopt;
    return *match;
}

bool OlLobbyFriendAction(std::string_view sender, bool you) {
    return !you && OlLobbyProfile(sender).has_value();
}

void DrawOlLobbyFriendAction(const std::string& sender, float width) {
    const auto profile = OlLobbyProfile(sender);
    if (!profile)
        return;
    auto& service = dkr::runtime::netplay::friend_service();
    const auto friends = service.snapshot();
    if (!friends)
        return;
    // A slot can change owners between button press and release.
    const auto clicked = [&](const char* label, OlTone tone) {
        ImGui::PushID(profile->public_key.c_str());
        const bool pressed = OlButton(label, tone, width);
        ImGui::PopID();
        if (!pressed)
            return false;
        const auto current = OlLobbyProfile(sender);
        if (!current || current->public_key != profile->public_key || current->identity != profile->identity ||
            current->friend_code != profile->friend_code ||
            !dkr::profile::bridge::verify(current->public_key, current->identity, current->friend_code)) {
            OlNotify("The lobby changed. Select the player again.");
            return false;
        }
        return true;
    };
    const auto existing = std::find_if(friends->friends.begin(), friends->friends.end(),
                                       [&](const auto& friend_) { return friend_.identity == profile->identity; });
    if (existing != friends->friends.end()) {
        const OlDisabled disabled(true);
        OlButton(existing->blocked ? "Blocked" : "Friends", OlTone::Plain, width);
        return;
    }
    for (const auto& request : friends->requests)
        if (request.identity == profile->identity) {
            if (request.incoming) {
                if (clicked("Accept request", OlTone::Go)) {
                    std::string error;
                    if (!service.accept_request(request.request_id, error))
                        OlNotify(error);
                }
            } else {
                const OlDisabled disabled(true);
                OlButton("Request sent", OlTone::Plain, width);
            }
            return;
        }
    if (clicked("Add Friend", OlTone::Strong)) {
        std::string error;
        if (!service.submit_friend_code(profile->friend_code, error))
            OlNotify(error);
        else
            OlNotify("Friend request queued. The other player will need to accept.");
    }
}

std::string OlLobbyAvatar(const std::string& sender, bool you) {
    if (you)
        return g_discord_avatar_url;
    const auto profile = OlLobbyProfile(sender);
    return profile ? profile->avatar : std::string{};
}
