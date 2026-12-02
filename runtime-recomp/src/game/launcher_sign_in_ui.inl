void DrawSignInQr(const dkr::store::SignInQr& qr, float width) {
    if (qr.size == 0)
        return;
    constexpr int quiet_zone = 4;
    const int dimensions = qr.size + quiet_zone * 2;
    const float module = std::floor(std::min(width, 210.F) / static_cast<float>(dimensions));
    if (module < 1.F)
        return;
    const float extent = module * static_cast<float>(dimensions);
    const auto cursor = ImGui::GetCursorScreenPos();
    const ImVec2 origin{std::round(cursor.x + (width - extent) * 0.5F), std::round(cursor.y)};
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(origin, {origin.x + extent, origin.y + extent}, IM_COL32_WHITE);
    for (int row = 0; row < qr.size; ++row) {
        int column = 0;
        while (column < qr.size) {
            if (!qr.dark(column, row)) {
                ++column;
                continue;
            }
            const int first = column++;
            while (column < qr.size && qr.dark(column, row))
                ++column;
            const float y = origin.y + static_cast<float>(row + quiet_zone) * module;
            const float left = origin.x + static_cast<float>(first + quiet_zone) * module;
            const float right = origin.x + static_cast<float>(column + quiet_zone) * module;
            draw->AddRectFilled({left, y}, {right, y + module}, IM_COL32_BLACK);
        }
    }
    ImGui::Dummy({width, extent});
}

void DrawLauncherSignIn() {
    constexpr const char* popup = "Launcher Discord sign-in";
    auto& store = dkr::store::service();
    const auto account = store.view();
    static bool show_link = false;
    static std::string copy_message;
    if (account->signing_in && !account->cancelling_sign_in && !ImGui::IsPopupOpen(popup))
        ImGui::OpenPopup(popup);
    if (!BeginSettingsDialog(popup, "SIGN IN WITH DISCORD", 570.F, 0x0B2433U, 0U))
        return;
    if (ImGui::IsWindowAppearing()) {
        show_link = false;
        copy_message.clear();
    }
    if (!account->user.is_null() || account->cancelling_sign_in) {
        ImGui::CloseCurrentPopup();
        EndSettingsDialog();
        return;
    }
    const float width = SettingsDialogInner();
    const auto body = PaddockReading(15.F, false, 1.4F);
    const auto note = PaddockRgb(0xBFD4DBU);
    const auto button = [width](const char* label, PaddockButtonKind kind = PaddockButtonKind::Plain) {
        const auto translated = dkr::localisation::label(label);
        return PaddockButton(translated.c_str(), kind, std::min(width, PaddockButtonWidth(translated.c_str(), kind)),
                             42.F);
    };
    const auto& link = account->sign_in;
    if (link && std::chrono::steady_clock::now() < link->expires_at) {
        PaddockText(body, note,
                    dkr::localisation::source(link->qr.size
                                                  ? "Scan the QR code or open the sign-in link on another device."
                                                  : "Copy the sign-in link to open it on another device."),
                    width);
        PaddockGap(9.F);
        DrawSignInQr(link->qr, width);
        PaddockGap(9.F);
        PaddockText(body, note, dkr::localisation::source("Check that this code matches the approval page."), width);
        PaddockText(PaddockReading(20.F, true, 1.25F), PaddockRgb(0xFFC15AU), link->verification_code, width);
        PaddockText(body, note, dkr::localisation::source("Keep DKR-R open until sign-in completes."), width);
        PaddockGap(8.F);
        if (button("Copy sign-in link", PaddockButtonKind::Primary)) {
            const bool copied = SDL_SetClipboardText(link->url.c_str()) == 0;
            copy_message = dkr::localisation::source(copied ? "Sign-in link copied." : "Could not copy the link.");
            show_link = !copied;
        }
        if (width >= 365.F)
            ImGui::SameLine(0.F, 8.F);
        if (button(show_link ? "Hide link" : "Show link"))
            show_link = !show_link;
        if (!copy_message.empty())
            PaddockText(body, note, copy_message, width);
        if (show_link)
            PaddockText(body, note, link->url, width);
    } else if (account->signing_in) {
        PaddockText(body, note, dkr::localisation::source(link ? "This sign-in link expired." : "Preparing sign-in…"),
                    width);
    } else {
        PaddockText(body, PaddockRgb(0xFFAA97U), account->sign_in_error, width);
        PaddockGap(8.F);
        if (button("Try again", PaddockButtonKind::Primary)) {
            show_link = false;
            copy_message.clear();
            store.login(dkr::store::SignInMode::AnotherDevice);
        }
    }
    PaddockGap(8.F);
    if (button(account->signing_in ? "Cancel sign-in" : "Close")) {
        if (account->signing_in)
            store.cancel_login();
        ImGui::CloseCurrentPopup();
    }
    EndSettingsDialog();
}
