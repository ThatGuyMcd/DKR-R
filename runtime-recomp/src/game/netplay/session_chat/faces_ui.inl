// The profile cache already validates the account picture and downloads
// asynchronously. Only publish an 18 x 18 thumbnail if sharing is enabled.
static void UpdateRaceFace() {
    using namespace dkr::faces;
    static std::string selected;
    static bool ready = false;
    static Clock::time_point check{};
    const auto now = Clock::now();
    if (now < check)
        return;
    check = now + std::chrono::milliseconds(400);
    const auto url = dkr::profile::bridge::own_avatar();
    if (selected != url) {
        room.own(false);
        selected = url;
        ready = false;
    }
    if (ready || url.empty() || !dkr::profile::avatar_url(url))
        return;
    auto& store = dkr::store::service();
    auto pixels = store.image(url);
    if (!pixels) {
        store.request_image(url);
        check = now + std::chrono::seconds(3);
        return;
    }
    if (!pixels->width || !pixels->height || pixels->width > 512 || pixels->height > 512 ||
        pixels->rgba.size() != std::size_t(pixels->width) * pixels->height * 4)
        return;
    Image image{};
    for (unsigned y = 0; y < Size; ++y)
        for (unsigned x = 0; x < Size; ++x) {
            // Average each source footprint once, when the profile picture
            // changes. Preserve fine features instead of picking one texel.
            const unsigned left = x * pixels->width / Size, top = y * pixels->height / Size;
            const unsigned right = std::max(left + 1, (x + 1) * pixels->width / Size);
            const unsigned bottom = std::max(top + 1, (y + 1) * pixels->height / Size);
            unsigned r = 0, g = 0, b = 0;
            for (auto j = top; j < bottom; ++j)
                for (auto i = left; i < right; ++i) {
                    const auto* c = pixels->rgba.data() + 4 * (j * pixels->width + i);
                    r += c[0];
                    g += c[1];
                    b += c[2];
                }
            const auto n = (bottom - top) * (right - left);
            image[y * Size + x] = pixel((r + n / 2) / n, (g + n / 2) / n, (b + n / 2) / n);
        }
    ready = true;
    room.own(true, image);
}
static void DrawRaceFaces() {
    namespace f = dkr::faces;
    const auto view = f::room.view();
    const auto layout = f::layout();
    if (!view.mask && !layout.replacements)
        return;
    const auto size = ImGui::GetIO().DisplaySize;
    if (size.x <= 0 || size.y <= 0)
        return;
    const bool modern =
        dkr::runtime::enhancements::presentation_profile() == dkr::runtime::enhancements::PresentationProfile::Modern;
    const float aspect = modern ? dkr::display::view_aspect(unsigned(size.x), unsigned(size.y)) : 4.f / 3.f;
    const float height = std::min(size.y, size.x / aspect);
    const float scale = std::min(height * aspect / 320.f, height / 240.f);
    const auto anchor = layout.personal || layout.rankings ? f::MapAnchor{} : f::map_anchor();
    const float mapShift = layout.personal && layout.grouped && !layout.rankings && modern &&
                                   dkr::runtime::hud::mode() == dkr::runtime::hud::LayoutMode::FitToViewport
                               ? dkr::runtime::hud::fullscreen_gutter_authored(aspect)
                               : 0.f;
    if (scale <= 0)
        return;
    auto* draw = ImGui::GetBackgroundDrawList();
    for (unsigned pass = 0; pass <= f::Slots + 1; ++pass) {
        const bool hub = pass == f::Slots + 1;
        const auto p = hub ? layout.leader : pass == f::Slots ? view.local : pass;
        const auto badge = f::badge(layout, view, p, hub);
        if (badge == f::Badge::None || (pass < f::Slots && p == view.local))
            continue;
        const auto& dot = layout.dots[p];
        const float gutter = modern && dkr::runtime::hud::mode() == dkr::runtime::hud::LayoutMode::FitToViewport
                                 ? dkr::runtime::hud::fullscreen_gutter_authored(aspect)
                                 : 0.f;
        const ImVec2 centre{size.x * .5f + (hub ? 138.f + gutter : dot.x + anchor.x + mapShift) * scale,
                            size.y * .5f + (hub ? -102.f : dot.y + anchor.y) * scale};
        const float rad = (layout.rankings || hub ? 6.25f : 5.f) * scale;
        const float edge = std::max(1.f, .72f * scale);
        if (badge == f::Badge::Disconnected) {
            // Match the on-course disconnect cross. Never sample an old
            // avatar or put this local marker in the shared portrait cache.
            constexpr auto white = IM_COL32(255, 255, 255, 255);
            constexpr auto dark = IM_COL32(6, 26, 40, 244);
            const float r = rad * .7f;
            draw->AddCircleFilled(centre, r + edge, dark, 16);
            draw->AddCircleFilled(centre, r, IM_COL32(202, 48, 24, 255), 16);
            for (const float d : {-r * .5f, r * .5f})
                draw->AddLine({centre.x - r * .5f, centre.y - d}, {centre.x + r * .5f, centre.y + d}, white, edge);
            auto* font = ImGui::GetFont();
            const float height = 6.f * scale;
            const float width = font->CalcTextSizeA(height, FLT_MAX, 0.f, "CPU").x;
            const float x = std::clamp(centre.x - width * .5f, edge, std::max(edge, size.x - width - edge));
            const float y =
                centre.y >= r + height + 3 * edge ? centre.y - r - height - 2 * edge : centre.y + r + 2 * edge;
            draw->AddRectFilled({x - edge, y - edge}, {x + width + edge, y + height + edge}, dark, edge);
            draw->AddText(font, height, {x, y}, white, "CPU");
            continue;
        }
        draw->AddCircleFilled(centre, rad + edge * 1.7f, IM_COL32(6, 26, 40, 244), 24);
        draw->AddCircleFilled(centre, rad + edge,
                              p == view.local ? IM_COL32(255, 191, 59, 255) : IM_COL32(255, 250, 216, 255), 24);
        // Share vertices across the portrait. The GPU interpolates colour
        // and edge coverage at display resolution without a texture upload.
        constexpr unsigned side = f::Size + 2;
        const auto uv = ImGui::GetFontTexUvWhitePixel();
        draw->PrimReserve(6 * (side - 1) * (side - 1), side * side);
        const auto base = draw->_VtxCurrentIdx;
        for (unsigned y = 0; y < side; ++y)
            for (unsigned x = 0; x < side; ++x) {
                const float u = (float(x) - .5f) * (2.f / f::Size) - 1.f;
                const float v = (float(y) - .5f) * (2.f / f::Size) - 1.f;
                const auto col = std::clamp(x, 1U, f::Size) - 1;
                const auto row = std::clamp(y, 1U, f::Size) - 1;
                const auto rgb = f::rgba(view.faces[p][row * f::Size + col]);
                const float alpha = std::clamp(.5f + (1.f - std::sqrt(u * u + v * v)) * f::Size * .5f, 0.f, 1.f);
                draw->PrimWriteVtx({centre.x + u * rad, centre.y + v * rad}, uv,
                                   (rgb & 0xffffffU) | (unsigned(alpha * 255.f + .5f) << 24));
                if (x && y) {
                    const auto i = base + y * side + x;
                    draw->PrimWriteIdx(ImDrawIdx(i - side - 1));
                    draw->PrimWriteIdx(ImDrawIdx(i - side));
                    draw->PrimWriteIdx(ImDrawIdx(i));
                    draw->PrimWriteIdx(ImDrawIdx(i - side - 1));
                    draw->PrimWriteIdx(ImDrawIdx(i));
                    draw->PrimWriteIdx(ImDrawIdx(i - 1));
                }
            }
    }
}
