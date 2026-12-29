// Client and OS are display-only self-reports. Leave six pixels for the next tag.
struct OlSystemLabel {
    const char* text;
    const char* name;
    float width;
};
constexpr OlSystemLabel kOlSystems[] = {
    {"-", "Unknown OS", 18},    {"Win", "Windows", 28},       {"Linux", "Linux", 36}, {"macOS", "macOS", 44},
    {"Android", "Android", 50}, {"iOS", "iOS", 24},           {"PS4", "PS4", 26},     {"PS5", "PS5", 26},
    {"Switch", "Switch", 42},   {"Switch 2", "Switch 2", 52}, {"3DS", "3DS", 26},     {"DECK", "Steam Deck", 64},
};
static_assert(std::size(kOlSystems) == unsigned(dkr::platform_badge::System::SteamDeck) + 1);

float OlPlatformWidth(dkr::platform_badge::Badge value) {
    using namespace dkr::platform_badge;
    if (!value.valid())
        return 0.F;
    const float app = value.client == Client::Balloon ? 24.F : value.client == Client::Browser ? 86.F : 52.F;
    return app + 2.F + kOlSystems[unsigned(value.system)].width + 6.F;
}

bool OlPlatformInline(dkr::platform_badge::Badge value, float body, float tags) {
    return value.valid() && body - tags >= OlPlatformWidth(value) + 46.F;
}

float OlPlatformRowWidth(dkr::platform_badge::Badge value, float body, float tags) {
    if (!value.valid() || OlPlatformInline(value, body, tags))
        return 0.F;
    return std::min(body, OlPlatformWidth(value) - 6.F);
}

float DrawOlPlatforms(ImDrawList* draw, ImVec2 p, dkr::platform_badge::Badge value, float available = 0.F) {
    using namespace dkr::platform_badge;
    if (!value.valid())
        return 0.F;
    const auto gold = PaddockCol(0xFFC75D), mint = PaddockCol(0x7BE6DC), ink = PaddockCol(0x092331);
    const float width = OlPlatformWidth(value);
    const auto& os = kOlSystems[unsigned(value.system)];
    const float app = width - os.width - 8.F;
    const auto at = [&](float x, float y) { return ImVec2{p.x + x, p.y + y}; };
    const auto caption = [&](float x, float w, const char* text, float size, ImU32 color) {
        auto* font = ImGui::GetFont();
        const float measured = font->CalcTextSizeA(size, 1000.F, 0.F, text).x;
        if (measured > w - 2.F)
            size *= (w - 2.F) / measured;
        const auto bounds = font->CalcTextSizeA(size, 1000.F, 0.F, text);
        draw->AddText(font, size, at(x + std::round((w - bounds.x) * .5F), std::round((18.F - bounds.y) * .5F)), color,
                      text);
    };
    const bool web = value.client == Client::Browser;
    if (available > 0.F && available < width - 6.F) {
        const bool balloon = value.client == Client::Balloon;
        const std::string label = std::string(web ? "DKR-R WEB " : balloon ? "GB " : "DKR-R ") + os.text;
        draw->AddRectFilled(p, at(available, 18), PaddockCol(0x245387), 4);
        caption(0, available, label.c_str(), 11.F, PaddockCol(0xFFF6DA));
        if (ImGui::IsMouseHoveringRect(p, at(available, 18)))
            ImGui::SetTooltip("%s on %s (reported by client)",
                              web       ? "DKR-R Web"
                              : balloon ? "Golden Balloon"
                                        : "DKR-R",
                              os.name);
        return available + 6.F;
    }
    draw->AddRectFilled(p, at(web ? 52.F : app, 18), ink, 4);
    if (web) {
        draw->AddRectFilled(at(54, 0), at(86, 18), PaddockCol(0x245387), 4);
        caption(54, 32, "WEB", 11.F, PaddockCol(0xFFF6DA));
    }
    draw->AddRectFilled(at(app + 2, 0), at(app + 2 + os.width, 18), ink, 4);
    const char* client = value.client == Client::Browser ? "DKR-R Web" : "DKR-R";
    if (value.client == Client::Balloon) {
        client = "Golden Balloon";
        caption(0, app, "GB", 12.F, gold);
    } else {
        auto* atlas = ImGui::GetIO().Fonts;
        const auto* rect =
            atlas && g_brand_logo_rects[1] >= 0 ? atlas->GetCustomRectByIndex(g_brand_logo_rects[1]) : nullptr;
        if (rect && rect->IsPacked() && rect->Width == 666 && rect->Height == 375 && atlas->TexID &&
            atlas->TexWidth > 0 && atlas->TexHeight > 0) {
            // The short launcher logo has transparent margins. Fit the ink in 48 x 16.
            const auto uv = [&](float x, float y) {
                return ImVec2{(rect->X + x) / atlas->TexWidth, (rect->Y + y) / atlas->TexHeight};
            };
            constexpr float half = 24.F * 184.F / 567.F;
            draw->AddImage(atlas->TexID, at(2, 9 - half), at(50, 9 + half), uv(52, 100), uv(619, 284));
        } else {
            caption(0, 52.F, "DKR-R", 13.F, gold);
        }
    }
    if (value.system == System::SteamDeck) {
        draw->AddRectFilled(at(app + 5, 3), at(app + 27, 15), mint, 3);
        draw->AddRectFilled(at(app + 9, 4), at(app + 23, 14), ink, 1);
        draw->AddRectFilled(at(app + 10, 5), at(app + 22, 13), PaddockCol(0x195472), 1);
        draw->AddCircleFilled(at(app + 7, 8), 1.F, ink);
        draw->AddCircleFilled(at(app + 25, 10), 1.F, ink);
        caption(app + 28, os.width - 26, os.text, 11.F, mint);
    } else {
        caption(app + 2, os.width, os.text, 11.F, mint);
    }
    if (ImGui::IsMouseHoveringRect(p, at(width - 6, 18)))
        ImGui::SetTooltip("%s on %s (reported by client)", client, os.name);
    return width;
}
