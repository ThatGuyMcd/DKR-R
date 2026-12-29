// Explicit opt-in checks use isolated profiles. Ordinary startup never arms
// them or redirects a page.
bool g_library_navigation_check = false;
std::array<std::optional<std::chrono::steady_clock::time_point>, 2> g_library_check_start;
std::array<unsigned, 2> g_library_check_seen{};
int g_library_check_previous_page = 0;
bool g_library_check_launcher_done = false;
std::filesystem::path g_launcher_layout_root;
int g_launcher_layout_step = 0;
bool g_launcher_layout_sized = false;
bool g_localisation_cycle_check = false;
bool g_leaderboard_layout_check = false;
bool g_leaderboard_navigation_requested = false;
double g_launcher_layout_at = 0;
constexpr std::array<int, 44> kLauncherLayoutPages{0,  6,  6,  6,  6,  6,  10, 1,  2, 3, 4, 5,  8,  9, 7,
                                                   10, 10, 10, 10, 10, 10, 10, 10, 3, 3, 3, 3,  6,  6, 6,
                                                   4,  4,  4,  4,  5,  5,  5,  5,  5, 1, 7, 10, 10, 10};
bool g_surface_scroll_bottom = false;
bool g_surface_lobby = false; // DKR_OWNED_CHECK_UI_SURFACES=lobby: keep the overlay on the Lobby page.
#include "control_check.inl"
#include "startup_check.inl"
#include "handoff_check.inl"
bool PlayLaunchLayoutCheck();
bool SaveDraftLayoutCheck();
bool ModdedSaveDraftLayoutCheck();
void PlayLaunchCaptureCheck();
void SaveDraftCaptureCheck();

constexpr int kCompactCheckPages[] = {kPageOnlineMp,
                                      kPageOnlineMp,
                                      kPageOnlineMp,
                                      kPageOnlineMp,
                                      kPageGraphics,
                                      kPageControls,
                                      kPageSaveManager,
                                      kPageAchievements,
                                      kPageAbout,
                                      kPageSound,
                                      0,
                                      kPageControls,
                                      kPageControls,
                                      kPageGraphics,
                                      kPageGraphics,
                                      kPageGraphics,
                                      kPageGraphics,
                                      kPageGraphics,
                                      kPageSound,
                                      kPageSound,
                                      kPageSound,
                                      kPageControls,
                                      kPageControls,
                                      kPageControls,
                                      0,
                                      kPageModsHacks,
                                      kPageModLibrary,
                                      kPageOnlineMp,
                                      0,
                                      kPageControls,
                                      kPageControls};
int CompactLayoutStep() {
    if (g_launcher_layout_root.empty() || g_launcher_layout_step >= int(std::size(kCompactCheckPages)))
        return -1;
    const auto* mode = std::getenv("DKR_OWNED_CHECK_COMPACT");
    return mode && std::string_view(mode) == "1" ? g_launcher_layout_step : -1;
}

constexpr int kPinnedCheckPages[] = {kPageGraphics,   kPageGraphics,   kPageControls,  kPageControls,
                                     kPageModsHacks,  kPageModsHacks,  kPageAbout,     kPageAbout,
                                     kPageModLibrary, kPageModLibrary, kPageControls,  kPageControls,
                                     kPageModsHacks,  kPageModsHacks,  kPageModsHacks, kPageModsHacks};
int PinnedLayoutStep() {
    if (g_launcher_layout_root.empty() || g_launcher_layout_step >= int(std::size(kPinnedCheckPages)))
        return -1;
    const auto* mode = std::getenv("DKR_OWNED_CHECK_PINNED");
    return mode && std::string_view(mode) == "1" ? g_launcher_layout_step : -1;
}

int LibraryLayoutStep() {
    if (g_launcher_layout_root.empty() || g_launcher_layout_step >= 12)
        return -1;
    const auto* mode = std::getenv("DKR_OWNED_CHECK_LIBRARY");
    return mode && std::string_view(mode) == "1" ? g_launcher_layout_step : -1;
}

void LibrarySelectCheckView(int step, int& page) {
    if (LibraryLayoutStep() >= 0) {
        if (step < 2 || step >= 10) {
            page = kPageModLibrary;
            g_mod_store.page = 0;
            g_mod_store.detail = step >= 10;
            if (g_mod_store.detail) {
                const auto snapshot = dkr::store::service().view();
                const auto& rows = StoreItems(*snapshot);
                if (rows.is_array() && !rows.empty())
                    g_mod_store.selected = StoreText(rows.front(), "id", 160);
                g_mod_store.detail_tab = 0;
            }
        } else {
            page = kPageModsHacks;
            g_mods_page.section = g_mods_page.entry_section = 0;
            g_mods_page.category = (step - 2) / 2;
        }
        return;
    }
    if (PinnedLayoutStep() >= 0) {
        page = kPinnedCheckPages[step];
        if (page == kPageGraphics)
            g_graphics_page.section = 4;
        if (page == kPageControls) {
            g_controls_section = step >= 10 ? 1 : 0;
            g_controls_page.mapping_open = step >= 10;
            g_controls_page.device_detail = step == 9;
        }
        if (page == kPageModsHacks) {
            const int section = step >= 14 ? kModsSectionTrackLab : step >= 12 ? kModsSectionHelp : kModsSectionMagic;
            g_mods_page.section = g_mods_page.entry_section = section;
        }
        if (page == kPageModLibrary)
            g_mod_store.page = 0;
        return;
    }
    if (CompactLayoutStep() >= 0) {
        page = kCompactCheckPages[step];
        if (page == kPageControls) {
            g_controls_section = step == 29   ? 0
                                 : step == 30 ? 2
                                 : step == 11 ? 4
                                 : step == 12 ? 5
                                 : step >= 21 ? step - 20
                                              : 0;
            g_controls_page.device_detail = step == 29;
            g_controls_page.axis_detail = step == 30;
        }
        if (page == kPageModsHacks)
            g_mods_page.section = g_mods_page.entry_section = 0;
        if (page == kPageGraphics)
            g_graphics_page.section = step >= 13 ? step - 12 : 0;
        if (page == kPageSound)
            g_sound_page.section = step >= 18 ? step - 17 : 0;
        return;
    }
    if (g_leaderboard_layout_check) {
        if (step == 1 && !g_leaderboard_navigation_requested) {
            g_page_navigation_request = dkr::library_ui::LeaderboardsPage;
            g_leaderboard_navigation_requested = true;
        }
        return;
    }
    if (SaveDraftLayoutCheck()) {
        page = kPageSaveManager;
        g_saves_page.scope = ModdedSaveDraftLayoutCheck() ? 2 : 0;
        g_saves_page.section = SaveEditorSection::Progress;
        g_saves_page.selected_slot = std::min(g_launcher_layout_step / 2, 2);
        g_surface_scroll_bottom = false;
        return;
    }
    if (PlayLaunchLayoutCheck()) {
        page = 0;
        return;
    }
    if (LibraryManualHandoffCheck()) {
        page = 0;
        return;
    }
    if (g_localisation_cycle_check) {
        const auto languages = dkr::localisation::languages();
        dkr::localisation::select(languages[std::size_t(step) % languages.size()].code);
    }
    page = kLauncherLayoutPages[std::size_t(step)];
    if (page == kPageControls)
        g_controls_section = step == 26 ? 5 : step >= 23 && step <= 25 ? step - 22 : 0;
    g_compact_card_capture = step == 22;
    g_surface_scroll_bottom = step == 39 || step == 40;
    if (step >= 27 && step <= 29)
        g_mods_page.section = g_mods_page.entry_section = step - 26;
    if (page == kPageSaveManager) {
        g_saves_page.scope = step == 32 ? 3 : step == 33 ? 1 : 0;
        g_saves_page.section = step == 31 ? SaveEditorSection::Files : SaveEditorSection::Progress;
    }
    if (page == kPageOnlineMp) {
        const std::array<OlSection, 5> sections{OlSection::Play, OlSection::Settings, OlSection::Profile,
                                                OlSection::Friends, OlSection::Overlays};
        g_online_page.section = step >= 34 && step <= 38 ? sections[std::size_t(step - 34)] : OlSection::Lobbies;
    }

    if (step >= 1 && step <= 5) {
        g_mods_page.section = g_mods_page.entry_section = step == 1 ? -1 : 0;
        g_mods_page.category = std::max(0, step - 2);
    }
    if (page == kPageTextures) {
        page = kPageModsHacks;
        g_mods_page.section = g_mods_page.entry_section = dkr::library_ui::TexturesSection;
    }
    if (page == kPageModLibrary) {
        const std::array<int, 8> pages{4, 2, 1, 3, 4, 4, 0, 0};
        g_mod_store.page = step >= 15 && step <= 22 ? pages[std::size_t(step - 15)] : 0;
        g_mod_store.installed_section = step == 19 ? 1 : step == 20 ? 2 : 0;
        g_mod_store.detail = step == 21 || step >= 41;
        g_mod_store.detail_tab = step == 43 ? 4 : step == 42 ? 1 : 0;
        if (g_mod_store.detail) {
            const auto store = dkr::store::service().view();
            if (store->items && store->items->is_array() && !store->items->empty())
                g_mod_store.selected = StoreText((*store->items)[0], "id", 160);
        }
    }
    LibraryControlsCheckRoute(step, page);
}

bool LauncherLayoutCheckRoute(int& page) {
    if (g_launcher_layout_root.empty())
        return false;
    if (g_launcher_layout_step >= int(kLauncherLayoutPages.size()))
        return true;
    LibrarySelectCheckView(g_launcher_layout_step, page);
    return true;
}

// Captures only an explicitly authenticated, disposable launcher test profile.
// Ordinary startup performs no pixel readback, window resize or image writes.
void LauncherLayoutCheckCapture(SDL_Renderer* renderer, int current_page) {
    if (g_launcher_layout_root.empty() || g_launcher_layout_step >= int(kLauncherLayoutPages.size()))
        return;
    if (!g_launcher_layout_sized) {
        const std::string_view size = std::getenv("DKR_OWNED_CHECK_LAYOUT_UI");
        const bool deck = size == "deck", wide = size == "wide", compact_window = size == "small",
                   short_window = size == "short";
        auto* window = SDL_RenderGetWindow(renderer);
        SDL_SetWindowFullscreen(window, 0);
        SDL_SetWindowSize(window,
                          compact_window         ? 1024
                          : deck || short_window ? 1280
                          : wide                 ? 2560
                                                 : 1920,
                          compact_window ? 600
                          : short_window ? 720
                          : deck         ? 800
                          : wide         ? 1440
                                         : 1080);
        g_launcher_layout_sized = true;
        g_launcher_layout_at = PaddockClock();
        return;
    }
    if (PaddockClock() - g_launcher_layout_at < 1.0)
        return;
    int width = 0, height = 0;
    if (SDL_GetRendererOutputSize(renderer, &width, &height) != 0 || width < 1 || height < 1 || width > 4096 ||
        height > 2160)
        return;
    std::vector<unsigned char> pixels(std::size_t(width) * std::size_t(height) * 4);
    if (SDL_RenderReadPixels(renderer, nullptr, SDL_PIXELFORMAT_RGBA32, pixels.data(), width * 4) != 0)
        return;
    auto* surface =
        SDL_CreateRGBSurfaceWithFormatFrom(pixels.data(), width, height, 32, width * 4, SDL_PIXELFORMAT_RGBA32);
    if (!surface)
        return;
    const auto path = g_launcher_layout_root / ("layout-" + std::to_string(g_launcher_layout_step) + ".bmp");
    const bool saved = SDL_SaveBMP(surface, path.string().c_str()) == 0;
    SDL_FreeSurface(surface);
    if (!saved)
        return;
    const int page =
        g_leaderboard_layout_check || CompactLayoutStep() >= 0 || PinnedLayoutStep() >= 0 || LibraryLayoutStep() >= 0
            ? current_page
            : kLauncherLayoutPages[std::size_t(g_launcher_layout_step)];
    std::fprintf(stderr, "[launcher-layout][isolated-check] step=%d page=%d width=%d height=%d captured\n",
                 g_launcher_layout_step, page, width, height);
    std::fprintf(stderr, "[localisation][isolated-check] step=%d language=%s atlas=%dx%d texture=%p\n",
                 g_launcher_layout_step, dkr::localisation::active().data(), ImGui::GetIO().Fonts->TexWidth,
                 ImGui::GetIO().Fonts->TexHeight, ImGui::GetIO().Fonts->TexID);
    if (g_localisation_cycle_check && g_launcher_layout_step + 1 == int(kLauncherLayoutPages.size()))
        SaveSettings();
    if (SaveDraftLayoutCheck())
        SaveDraftCaptureCheck();
    else
        PlayLaunchCaptureCheck();
    const bool checked_compact = CompactLayoutStep() == int(std::size(kCompactCheckPages)) - 1 ||
                                 PinnedLayoutStep() == int(std::size(kPinnedCheckPages)) - 1 ||
                                 LibraryLayoutStep() == 11;
    ++g_launcher_layout_step;
    g_launcher_layout_at = PaddockClock();
    if (checked_compact || (PlayLaunchLayoutCheck() && g_launcher_layout_step == 6) ||
        (g_leaderboard_layout_check && g_launcher_layout_step == 9)) {
        SDL_Event quit{};
        quit.type = SDL_QUIT;
        SDL_PushEvent(&quit);
    }
}

bool g_surface_probe = false;
int g_overlay_layout_step = 0;
double g_overlay_layout_at = -1;
bool g_overlay_layout_sized = false;
void LibrarySurfaceProbe(bool live, int page, float width, float height) {
    if (!live || !g_surface_probe || g_overlay_layout_step >= int(kLauncherLayoutPages.size()))
        return;
    if (!g_overlay_layout_sized) {
        const char* value = std::getenv("DKR_OWNED_CHECK_LAYOUT_UI");
        const std::string_view size = value ? value : "desktop";
        if (auto* window = static_cast<SDL_Window*>(dkr::runtime::platform::sdl_window())) {
            SDL_SetWindowFullscreen(window, 0);
            SDL_SetWindowSize(window,
                              size == "deck"   ? 1280
                              : size == "wide" ? 2560
                                               : 1920,
                              size == "deck"   ? 800
                              : size == "wide" ? 1440
                                               : 1080);
        }
        g_overlay_layout_sized = true;
        g_overlay_layout_at = PaddockClock();
        return;
    }
    if (PaddockClock() - g_overlay_layout_at < .6)
        return;
    std::fprintf(
        stderr,
        "[ui-surface][isolated-check] surface=overlay step=%d page=%d width=%.1f height=%.1f viewport=%.0fx%.0f rendered\n",
        g_overlay_layout_step, page, width, height, ImGui::GetIO().DisplaySize.x, ImGui::GetIO().DisplaySize.y);
    ++g_overlay_layout_step;
    g_overlay_layout_at = PaddockClock();
    g_overlay_focus_requested = true;
}
void LibraryNavigationCheckInit() {
    if (const char* value = std::getenv("DKR_OWNED_CHECK_UI_SURFACES");
        value && (std::string_view(value) == "1" || std::string_view(value) == "lobby")) {
        g_surface_probe = g_library_navigation_check = true;
        g_surface_lobby = std::string_view(value) == "lobby";
        if (g_surface_lobby)
            g_online_guide_acknowledged_version = kOnlineGuideVersion; // Disposable profile: the guide would cover it.
        g_store_overlay_test = true;
        g_store_overlay_test_after = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    }

    if (const char* value = std::getenv("DKR_OWNED_CHECK_MODS_UI"); value && std::string_view(value) == "1")
        g_library_navigation_check = true;
}

void LibraryNavigationCheckLauncherInit(const std::filesystem::path& root) {
    const char* value = std::getenv("DKR_LAUNCHER_UI_CHECK_TOKEN");
    if (!value || !root.is_absolute() || !root.filename().string().starts_with("dkr-ui-navigation-check-"))
        return;
    const std::string token(value);
    if (token.size() != 64 || token.find_first_not_of("0123456789abcdef") != token.npos)
        return;
    std::ifstream marker(root / "navigation-check-token");
    std::string expected;
    std::getline(marker, expected);
    if (marker && expected == token) {
        const char* localisation = std::getenv("DKR_OWNED_CHECK_LOCALISATION");
        if (localisation) {
            g_localisation_cycle_check = std::string_view(localisation) == "cycle";
            dkr::localisation::debug_pseudo(std::string_view(localisation) == "pseudo");
        }
        g_library_navigation_check = true;
        if (const char* layout = std::getenv("DKR_OWNED_CHECK_LAYOUT_UI");
            layout && (std::string_view(layout) == "desktop" || std::string_view(layout) == "deck" ||
                       std::string_view(layout) == "wide" || std::string_view(layout) == "small" ||
                       std::string_view(layout) == "short"))
            g_launcher_layout_root = root;
        const char* racing = std::getenv("DKR_OWNED_CHECK_LEADERBOARD_LAYOUT");
        g_leaderboard_layout_check = !g_launcher_layout_root.empty() && racing && std::string_view(racing) == "1";
        const char* controls = std::getenv("DKR_LIBRARY_CONTROLS_CHECK");
        g_library_controls_check = !g_launcher_layout_root.empty() && controls && std::string_view(controls) == "1";
    }
}

void LibraryNavigationCheckRoute(bool game, int& page) {
    if (!g_library_navigation_check || (!game && g_library_check_launcher_done))
        return;
    if (!game && LauncherLayoutCheckRoute(page))
        return;
    const auto now = std::chrono::steady_clock::now();
    if (game && (!g_store_overlay_test || now < g_store_overlay_test_after + std::chrono::seconds(7)))
        return;
    auto& start = g_library_check_start[game ? 1 : 0];
    if (!start) {
        start = now;
        if (!game)
            g_library_check_previous_page = page;
    }
    const int step = int(std::chrono::duration<double>(now - *start).count() / 0.25);
    const bool feedback_check = std::getenv("DKR_OWNED_CHECK_FEEDBACK_UI") != nullptr;
    const int sections = int(dkr::library_ui::ModsSections.size()) + 1;
    if (feedback_check && step >= sections && step < sections + 4) {
        page = kPageControls;
        g_controls_section = 0;
        g_selected_player = std::size_t(step - sections);
        return;
    }
    if (step >= (feedback_check ? sections + 4 : sections)) {
        if (!game) {
            page = g_library_check_previous_page;
            g_library_check_launcher_done = true;
        }
        return;
    }
    page = kPageModsHacks;
    g_mods_page.section = g_mods_page.entry_section = step - 1;
}

void LibraryNavigationCheckRendered(bool game) {
    if (!g_library_navigation_check)
        return;
    const int bit = g_mods_page.section + 1;
    if (bit < 0 || bit > int(dkr::library_ui::ModsSections.size()))
        return;
    auto& seen = g_library_check_seen[game ? 1 : 0];
    if (seen & (1U << bit))
        return;
    seen |= 1U << bit;
    std::fprintf(stderr, "[library-ui][isolated-check] surface=%s section=%d labels=%zu rendered\n",
                 game ? "overlay" : "launcher", g_mods_page.section, dkr::library_ui::ModsSections.size());
}

void LibraryNavigationCheckOverlayRoute() {
    int page = g_overlay_page.load();
    LibraryRedirectTextures(page);
    if (g_surface_lobby) {
        page = kPageOnlineMp;
        g_online_page.section = OlSection::Lobby;
    } else if (g_surface_probe) {
        if (g_overlay_layout_step < int(kLauncherLayoutPages.size()))
            LibrarySelectCheckView(g_overlay_layout_step, page);
    } else
        LibraryNavigationCheckRoute(true, page);
    g_overlay_page.store(page);
    if (g_surface_probe)
        g_overlay_sidebar_selection.store(page);
}
