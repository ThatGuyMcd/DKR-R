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
            const auto sx = (2 * x + 1) * pixels->width / (2 * Size), sy = (2 * y + 1) * pixels->height / (2 * Size);
            const auto* c = pixels->rgba.data() + 4 * (sy * pixels->width + sx);
            image[y * Size + x] = pixel(c[0], c[1], c[2]);
        }
    ready = true;
    room.own(true, image);
}
static void DrawRaceFaces() {
    namespace f = dkr::faces;
    const auto view = f::room.view();
    if (!view.mask)
        return;
    const auto layout = f::layout();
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
    for (unsigned pass = 0; pass <= f::Slots; ++pass) {
        const auto p = pass == f::Slots ? view.local : pass;
        if (p >= f::Slots || (pass != f::Slots && p == view.local) || !(view.mask & (1U << p)))
            continue;
        const auto& dot = layout.dots[p];
        if (!dot.valid)
            continue;
        const ImVec2 centre{size.x * .5f + (dot.x + anchor.x + mapShift) * scale,
                            size.y * .5f + (dot.y + anchor.y) * scale};
        const float rad = (layout.rankings ? 6.25f : 5.f) * scale;
        const float edge = std::max(1.f, .72f * scale);
        draw->AddCircleFilled(centre, rad + edge * 1.7f, IM_COL32(6, 26, 40, 244), 24);
        draw->AddCircleFilled(centre, rad + edge,
                              p == view.local ? IM_COL32(255, 191, 59, 255) : IM_COL32(255, 250, 216, 255), 24);
        const float step = 2.f * rad / f::Size;
        for (unsigned y = 0; y < f::Size; ++y)
            for (unsigned x = 0; x < f::Size; ++x) {
                const int u = 2 * int(x) + 1 - int(f::Size), v = 2 * int(y) + 1 - int(f::Size);
                if (u * u + v * v > int(f::Pixels))
                    continue;
                const auto a = centre.x - rad + x * step, b = centre.y - rad + y * step;
                draw->AddRectFilled({std::round(a), std::round(b)}, {std::round(a + step), std::round(b + step)},
                                    f::rgba(view.faces[p][y * f::Size + x]));
            }
    }
}
