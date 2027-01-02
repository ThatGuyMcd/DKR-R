// Shared launcher/overlay presentation. All persistent mutations go through
// the single storage worker; details retain an exact package hash, not a row.
// Cup editing and data-only sharing use this same layout on every platform.
std::string g_code_details;
bool g_code_details_request = false;
bool g_code_scroll_to_settings = false;
bool g_code_consent = false;
std::uint64_t g_code_details_generation = UINT64_MAX;
dkr::mods::code::Json g_code_settings;
std::string g_code_settings_error;
bool g_code_settings_dirty = false, g_code_settings_pending = false;
std::array<char, 128> g_option_search{};
bool g_only_changed_options = false;
int g_code_option_page = 0;
bool g_code_option_help = false;
std::array<float, 4> g_code_option_scroll{};
std::array<std::string, 4> g_code_option_focus{};
int g_code_previous_page = -1;
bool g_code_filter_edited = false;
bool g_code_close_after_save = false;
struct CupEditor {
    bool loaded = false, dirty = false, catalog_requested = false, catalog_pending = false, catalog_ready = false,
         save_pending = false;
    unsigned selected = 0;
    std::uint64_t seed = 1, job_generation = 0;
    std::vector<dkr::mods::code::trophy::Definition> cups;
    dkr::mods::code::Json pending;
    std::array<char, 161> search{};
    int course_filter = 0, replace_round = -1;
    int transfer_pending = 0;
    std::uint64_t transfer_generation = 0;
    int page = 1, focused_round = 0, focused_control = 0, move_origin = -1;
    bool focus_round = false, close_requested = false, pick_requested = false, options_requested = false,
         round_actions = false;
    unsigned next_key = 1;
    std::map<std::string, std::vector<unsigned>> round_keys;
    bool file_requested = false, browse_pending = false;
    int file_mode = 0;
    std::uint64_t browse_generation = 0;
    std::array<char, 4097> folder{};
    std::array<char, 4097> filename{};
    std::filesystem::path file_folder;
    std::string error, notice;
} g_cup_editor;
void BeginCupFilePicker(bool exporting, bool all = false) {
    auto& e = g_cup_editor;
    e.file_mode = exporting ? (all ? 2 : 1) : 0;
    e.file_requested = true;
    const std::string name = exporting ? "custom-trophy-cups.dkrcup" : "";
    e.filename.fill(0);
    std::copy(name.begin(), name.end(), e.filename.begin());
}
void CupFileDialog(bool exporting, bool all = false) {
    auto& editor = g_cup_editor;
    if (g_code_library.view()->busy)
        return;
    if (NFD_Init() != NFD_OKAY) {
        editor.error = "The file picker could not open.";
        return;
    }
    nfdu8char_t* result = nullptr;
    const nfdfilteritem_t filters[] = {{"DKR-R Trophy Cups", "dkrcup"}};
    const auto dialog = exporting ? NFD_SaveDialogU8(&result, filters, 1, nullptr, "custom-trophy-cups.dkrcup")
                                  : NFD_OpenDialogU8(&result, filters, 1, nullptr);
    std::filesystem::path path;
    if (dialog == NFD_OKAY) {
        path = std::filesystem::u8path(result);
        NFD_FreePathU8(result);
    } else if (dialog == NFD_ERROR)
        editor.error = NFD_GetError();
    NFD_Quit();
    if (path.empty())
        return;
    if (exporting && path.extension() != ".dkrcup")
        path += ".dkrcup";
    const auto generation = g_code_library.view()->generation;
    const bool submitted =
        exporting
            ? g_code_library.export_cups(
                  std::move(path),
                  all ? editor.cups : std::vector<dkr::mods::code::trophy::Definition>{editor.cups[editor.selected]})
            : g_code_library.import_cups(std::move(path));
    if (submitted) {
        editor.transfer_pending = exporting ? 2 : 1;
        editor.transfer_generation = generation;
        editor.error.clear();
        editor.notice.clear();
    }
}
void RequestCupCourses() {
    auto& editor = g_cup_editor;
    if (g_online_mod_selected_rom.empty()) {
        editor.error = "Select your Game ROM in Play first.";
        return;
    }
    std::vector<std::filesystem::path> labs;
    for (const auto& track : dkr::runtime::custom_tracks::tracks())
        if (track.enabled)
            labs.push_back(track.source);
    const auto generation = g_code_library.view()->generation;
    if (g_code_library.load_courses(g_online_mod_selected_rom, g_config_directory / "mods" / "legacy",
                                    std::move(labs))) {
        editor.catalog_requested = true;
        editor.catalog_pending = true;
        editor.catalog_ready = false;
        editor.job_generation = generation;
        editor.error.clear();
    }
}
void CupCardBackground(ImDrawList* draw, ImVec2 a, ImVec2 b) {
    PaddockPanelStyle panel;
    panel.radii = {10.0F, 18.0F, 10.0F, 10.0F};
    panel.fill = PaddockRgb(0x0B304B);
    panel.border = PaddockRgb(0x39657B);
    panel.border_width = 1;
    PaddockPanel(draw, a, b, panel);
}
std::string NewCupId() {
    unsigned next = 1;
    while (std::any_of(g_cup_editor.cups.begin(), g_cup_editor.cups.end(),
                       [&](const auto& c) { return c.id == "cup_" + std::to_string(next); }))
        ++next;
    return "cup_" + std::to_string(next);
}
bool SaveCustomCups(const dkr::mods::code::LibraryItem& item) {
    auto& editor = g_cup_editor;
    if (!editor.catalog_ready || editor.save_pending)
        return false;
    try {
        auto data = item.data;
        data["trophies"] = dkr::mods::code::trophy::publication(editor.cups, editor.cups[editor.selected].id,
                                                                *g_code_library.courses(), editor.seed);
        if (g_code_library.data(item.digest, data)) {
            editor.pending = std::move(data);
            editor.save_pending = true;
            editor.error.clear();
            return true;
        }
    } catch (const std::exception& e) {
        editor.error = e.what();
    }
    return false;
}
#include "runtime_trophy_editor_ui.inl"

std::array<char, 161> g_code_search{};
int g_code_state_filter = 0, g_code_sort = 0;
const dkr::mods::code::LibraryItem* CodeEditorEdition(const auto& items, std::string_view id) {
    const auto found = std::ranges::find_if(items, [&](const auto& item) {
        return item.id == id && item.selected && item.approved && item.compatibility.empty();
    });
    return found == items.end() ? nullptr : &*found;
}

void DrawCustomMagicCodeLibrary(float requested_width, bool locked) {
    const auto snapshot = LibraryConsistencyView(g_code_library.view());
    float width = std::max(1.0F, std::min(requested_width, ImGui::GetContentRegionAvail().x));
    const bool busy = locked || snapshot->busy || g_library_controls_check;
    ImGui::PushID("code-card-library");

    DrawInstalledToolbar(width,
                         [&](float available) {
                             const auto result = PaddockSearch("search", g_code_search.data(), g_code_search.size(),
                                                               "Search Custom Magic Codes...", available);
                             if (result == PaddockFieldResult::GamepadActivated)
                                 RequestCustomTextKeyboard(
                                     "Search Custom Magic Codes", g_code_search.data(), g_code_search.size(),
                                     [](const std::string& value) {
                                         g_code_search.fill(0);
                                         std::copy_n(value.begin(), std::min(value.size(), g_code_search.size() - 1),
                                                     g_code_search.begin());
                                     });
                         },
                         g_code_state_filter, {"All", "On", "Off", "Needs approval"}, g_code_sort,
                         {"Name A-Z", "Name Z-A"});
    if (snapshot->busy)
        DrawToolIntro(snapshot->operation, width);
    if (!snapshot->error.empty())
        DrawIssue(snapshot->error, dkr::runtime::copy::Area::Mods);
    auto query = std::string(g_code_search.data());
    std::transform(query.begin(), query.end(), query.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    std::vector<const dkr::mods::code::LibraryItem*> shown;
    for (const auto& item : snapshot->items) {
        auto text =
            dkr::store::library_display_name(item.digest, "magic", item.name) + " " + item.id + " " + item.version;
        std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (!query.empty() && text.find(query) == text.npos)
            continue;
        if ((g_code_state_filter == 1 && !item.enabled) || (g_code_state_filter == 2 && item.enabled) ||
            (g_code_state_filter == 3 && item.approved))
            continue;
        shown.push_back(&item);
    }
    std::sort(shown.begin(), shown.end(), [](const auto* a, const auto* b) {
        auto left = a->name, right = b->name;
        std::transform(left.begin(), left.end(), left.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        std::transform(right.begin(), right.end(), right.begin(),
                       [](unsigned char c) { return char(std::tolower(c)); });
        return left == right ? a->digest < b->digest : left < right;
    });
    if (g_code_sort == 1)
        std::reverse(shown.begin(), shown.end());

    std::vector<InstalledResultAction> actions;
    // Use the same selected editions as Help & imports. A live SDK panel
    // owns its own permissions and never unlocks an installed editor.
    const auto* cups = CodeEditorEdition(snapshot->items, "dkr_custom_trophies");
    const auto* analogue = CodeEditorEdition(snapshot->items, dkr::library_ui::AnalogueId);
    const bool sdk = g_overlay_visible.load(std::memory_order_acquire) && dkr::sdk2::available();
    const bool installed_tools = !locked && !g_library_controls_check && !DialogJobRunning() && (cups || analogue);
    constexpr const char* tools = "Custom Magic Code tools";
    if (!g_library_controls_check && (sdk || installed_tools))
        actions.push_back({"Code tools", PaddockButtonKind::Settings, [tools] { ImGui::OpenPopup(tools); }});
    if (g_code_search[0] || g_code_state_filter || g_code_sort)
        actions.push_back({"Clear filters##results", PaddockButtonKind::Link, [] {
                               g_code_search.fill(0);
                               g_code_state_filter = g_code_sort = 0;
                           }});
    DrawInstalledResults(
        width,
        dkr::localisation::format("library.results", {{"shown", std::to_string(shown.size())},
                                                      {"total", std::to_string(snapshot->items.size())},
                                                      {"category", dkr::localisation::source("Custom Magic Codes")}}),
        actions);
    if (ImGui::IsPopupOpen(tools)) {
        CupPopupSize(856, 300);
        if (BeginPaddockModalWindow(tools, ImGuiWindowFlags_NoSavedSettings)) {
            const float available = ImGui::GetContentRegionAvail().x;
            const bool paired = cups && analogue && available >= 660.F;
            const float button_width = paired ? (available - 12.F) * .5F : available;
            const auto link = [&](const dkr::mods::code::LibraryItem* item, const char* label) {
                if (item && PaddockButton(label, PaddockButtonKind::Settings, button_width)) {
                    g_code_details = item->digest;
                    g_code_scroll_to_settings = true;
                    g_code_details_request = true;
                    ImGui::CloseCurrentPopup();
                }
            };
            if (installed_tools) {
                ImGui::BeginDisabled(busy);
                link(cups, "Custom Trophy Races");
                if (paired)
                    ImGui::SameLine(0.F, 12.F);
                link(analogue, "Analogue driving controls");
                ImGui::EndDisabled();
            } else if (sdk && !g_library_controls_check) {
                if (PaddockButton("Open SDK tools", PaddockButtonKind::Settings, available)) {
                    ImGui::CloseCurrentPopup();
                    dkr::sdk2::tools_open = true;
                    g_overlay_visible = false;
                }
            } else
                PaddockModalText("No tools are available right now.");
            PaddockGap(12.F);
            CupBackButton();
            ImGui::EndPopup();
        }
    }
    PageScrollBody results("##installed-codes", 2, width);
    DrawSessionAnalogueCard(width);
    if (shown.empty()) {
        PaddockBox box(width, {24, 28});
        PaddockHeading(snapshot->items.empty() ? "Your library starts here" : "No matching mods", 24, 0xFFF0C2,
                       box.Inner());
        PaddockGap(12);
        ImGui::BeginDisabled(busy);
        if (snapshot->items.empty()) {
            if (PaddockButton("Import mods", PaddockButtonKind::Primary,
                              std::min(box.Inner(), PaddockButtonWidth("Import mods", PaddockButtonKind::Primary))))
                ImportMagicCodeWithDialog();
        } else if (PaddockButton("Clear filters", PaddockButtonKind::Plain)) {
            g_code_search.fill(0);
            g_code_state_filter = 0;
        }
        ImGui::EndDisabled();
        box.End(CupCardBackground);
        results.finish();
        ImGui::PopID();
        return;
    }
    const int columns = InstalledCardColumns(width);
    const float card_width = std::floor((width - kModsCardGap * (columns - 1)) / columns);
    const auto grid = ImGui::GetCursorScreenPos();
    float y = grid.y;
    for (std::size_t first = 0; first < shown.size(); first += columns) {
        std::vector<LibraryCardView> cards;
        float height = 0;
        for (std::size_t i = first; i < std::min(first + columns, shown.size()); ++i) {
            const auto& item = *shown[i];
            LibraryCardView card;
            card.code = true;
            card.id = item.digest;
            card.title = dkr::store::library_display_name(item.digest, "magic", item.name);
            card.byline = dkr::localisation::format("library.version", {{"version", item.version}});
            card.info = item.presentation ? "Local camera mod" : item.kept_online ? "Kept from online" : "Gameplay mod";
            card.enabled = item.enabled;
            card.configurable =
                item.selected && item.approved && item.compatibility.empty() &&
                (!item.options.empty() || item.id == "dkr_custom_trophies" ||
                 item.id == dkr::runtime::soundtrack::PackageId || item.id == dkr::library_ui::AnalogueId);
            card.gold = item.enabled && item.approved;
            const bool needs_cup = item.id == "dkr_custom_trophies" && !item.data.contains("trophies");
            card.toggle_allowed = !busy && (!needs_cup || !item.selected || !item.approved) &&
                                  (item.compatibility.empty() || item.enabled);
            card.status = !item.selected   ? "Other edition"
                          : !item.approved ? "Needs approval"
                          : needs_cup      ? "Needs a cup"
                          : item.enabled   ? "ON"
                                           : "Off";
            card.tone = !item.selected                ? PaddockTone::Neutral
                        : !item.approved || needs_cup ? PaddockTone::Warning
                        : item.enabled                ? PaddockTone::On
                                                      : PaddockTone::Neutral;
            if (!item.compatibility.empty()) {
                card.status = "Update needed";
                card.tone = PaddockTone::Warning;
            }
            if (needs_cup && item.selected && item.approved)
                card.note = "Create a cup in Details.";
            ResolveLibraryCardCopy(card);
            UseInstalledCover(card, "code:" + item.digest);
            height = std::max(height, MeasureLibraryCard(card, card_width));
            cards.push_back(std::move(card));
        }
        for (std::size_t col = 0; col < cards.size(); ++col) {
            const auto& item = *shown[first + col];
            ImGui::PushID(item.digest.c_str());
            PaddockEnter enter(int(first + col) + 4);
            bool settings = false;
            const bool details = DrawLibraryCard(
                cards[col], {grid.x + col * (card_width + kModsCardGap), y}, card_width, height, false, busy,
                [&](bool enabled) {
                    if (item.selected && (!enabled || item.approved))
                        g_code_library.enable(item.digest, enabled);
                    else {
                        g_code_details = item.digest;
                        g_code_details_request = true;
                    }
                },
                &settings);
            if (details || settings) {
                g_code_scroll_to_settings = settings;
                g_code_details = item.digest;
                g_code_details_request = true;
            }
            ImGui::PopID();
        }
        y += height + kModsCardGap;
    }
    ImGui::SetCursorScreenPos(grid);
    ImGui::Dummy({width, std::max(0.0F, y - grid.y - kModsCardGap + 5)});
    results.finish();
    DrawTextEntryKeyboard();
    ImGui::PopID();
}
// Dedicated editors and schema-driven codes share the same section selector.
// Use one dropdown when there is not enough space for a single row of tabs.
bool CodeSectionTabs(const char* id, int& page, const std::vector<std::string>& names, float width,
                     bool filtered = false) {
    if (names.size() < 2)
        return false;
    page = std::clamp(page, 0, int(names.size()) - 1);
    const float cell = (width + 8.F) / float(names.size()) - 8.F;
    if (cell < 140.F)
        return PaddockSelect(id, "", &page, names, width);
    ImGui::PushID(id);
    bool changed = false;
    for (int i = 0; i < int(names.size()); ++i) {
        if (i)
            ImGui::SameLine(0, 8.F);
        if (CupAction(names[i].c_str(), names[i], cell, false, 42.F, !filtered && i == page, {}, true)) {
            page = i;
            changed = true;
        }
    }
    ImGui::PopID();
    return changed;
}

#include "../library_ui/soundtrack_settings.inl"

void ResetMagicCodeEditor() {
    // Remember navigation only, never a draft, permission or selected package.
    // Opening another code must not erase the previous code's controller position.
    struct Position {
        std::string digest;
        int page;
        bool help;
        decltype(g_code_option_scroll) scroll;
        decltype(g_code_option_focus) focus;
    };
    static std::array<Position, 8> recent{};
    static std::size_t next = 0;
    static std::string previous_digest;
    if (previous_digest != g_code_details) {
        if (!previous_digest.empty()) {
            recent[next] = {previous_digest, g_code_option_page, g_code_option_help, g_code_option_scroll,
                            g_code_option_focus};
            next = (next + 1) % recent.size();
        }
        previous_digest = g_code_details;
        g_code_option_page = 0;
        g_code_option_help = true;
        g_code_option_scroll.fill(0.F);
        g_code_option_focus.fill({});
        for (auto& saved : recent) {
            if (!saved.digest.empty() && saved.digest == g_code_details) {
                g_code_option_page = saved.page;
                g_code_option_help = saved.help;
                g_code_option_scroll = saved.scroll;
                g_code_option_focus = std::move(saved.focus);
                saved.digest.clear();
                break;
            }
        }
    }
    g_option_search.fill(0);
    g_only_changed_options = false;
    g_code_filter_edited = false;
    g_code_previous_page = -1;
    g_code_close_after_save = false;
    g_code_consent = false;
    g_code_details_generation = UINT64_MAX;
    g_code_settings_error.clear();
    g_code_settings_dirty = false;
    g_code_settings_pending = false;
    g_cup_editor = CupEditor{};
}

// Labels are a presentation hint only. The package still owns all names, IDs,
// values and ranges, including options that do not match a known category.
std::string CodeOptionSection(std::string_view name, bool players, bool wheels) {
    auto has = [&](std::string_view text) { return name.find(text) != name.npos; };
    if (players) {
        if (name.starts_with("player ") && name.size() > 7 && name[7] >= '1' && name[7] <= '8')
            return "Players";
        if (has("by vehicle") || has("hovercraft") || name == "car" || name == "plane")
            return "By vehicle";
        if (has("camera") || has("speed") || has("contact") || has("size") || has("collision"))
            return "Camera & gameplay";
        return "Tracks & Adventure";
    }
    if (wheels) {
        if (has("colo") || has("custom tyre") || has("custom tire") || has("custom wheel"))
            return "Wheel colour";
        if (has("tyre") || has("tire") || has("propeller") || has("fan") || has("wheel") || has("vehicle"))
            return "Vehicles";
        if (has("mesh") || has("log ") || has("diagnostic") || has("distance") || has("quality"))
            return "Quality";
        return "Scenery & items";
    }
    return "Settings";
}

std::string CodeOptionValue(const dkr::mods::code::Json& option, const dkr::mods::code::Json& value) {
    if (option.at("type") == "Enum" && value.is_number_integer()) {
        const auto index = value.get<int>();
        const auto& choices = option.at("options");
        if (index >= 0 && std::size_t(index) < choices.size())
            return choices.at(index).get<std::string>();
    }
    return value.is_string() ? value.get<std::string>() : value.dump();
}

void DrawCodeWheelPreview(const dkr::mods::code::LibraryItem& item) {
    std::array<int, 3> rgb{-1, -1, -1};
    std::string mode;
    int custom = -1;
    for (const auto& option : item.options) {
        const auto key = option.at("id").get<std::string>();
        const auto name = LowerAscii(option.value("name", key));
        if (option.at("type") == "Enum" && (name == "wheel colour" || name == "wheel color")) {
            const auto& values = option.at("options");
            for (int index = 0; index < int(values.size()); ++index)
                if (LowerAscii(values.at(index).get<std::string>()) == "custom") {
                    mode = key;
                    custom = index;
                }
        } else if (option.at("type") == "Number" && option.at("min") == 0 && option.at("max") == 255 &&
                   (name.starts_with("custom tyre ") || name.starts_with("custom tire ") ||
                    name.starts_with("custom wheel "))) {
            const int channel = name.ends_with(" red")     ? 0
                                : name.ends_with(" green") ? 1
                                : name.ends_with(" blue")  ? 2
                                                           : -1;
            if (channel >= 0)
                rgb[channel] = int(std::lround(std::clamp(g_code_settings.at(key).get<double>(), 0., 255.)));
        }
    }
    if (mode.empty() || std::find(rgb.begin(), rgb.end(), -1) != rgb.end())
        return;
    const auto pos = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(pos, {pos.x + 54.F, pos.y + 40.F}, IM_COL32(rgb[0], rgb[1], rgb[2], 255),
                                              6.F);
    ImGui::Dummy({54.F, 40.F});
    ImGui::SameLine(0.F, 10.F);
    ImGui::BeginDisabled(g_code_settings.at(mode) == custom);
    if (PaddockButton("Use custom", PaddockButtonKind::Plain))
        g_code_settings[mode] = custom;
    ImGui::EndDisabled();
}

// Keep confirmations as tall as their wrapped prompt and actions.
bool BeginCodeConfirmation(const char* title, float width) {
    const auto display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize({std::min(width, std::max(240.F, display.x - 40.F)), 0.F});
    return BeginPaddockModalWindow(title, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
}

// Measure the part that actually scrolled, including wrapped option text. A
// short section can then give the unused height back to the launcher.
struct CodePanelLayout {
    float height = 0.F;
    bool close_pressed = false;
    bool return_from_game_list = false;
    const char* close_label = "Close";

    void Measure(float minimum = 0.F) {
        const float content = ImGui::GetCursorPosY() + ImGui::GetScrollY() - ImGui::GetStyle().ItemSpacing.y;
        height = std::max(content, minimum) - ImGui::GetWindowHeight();
    }
};

void DrawMagicCodeOptions(const dkr::mods::code::LibraryItem& item, const dkr::mods::code::LibraryView& view,
                          bool locked, CodePanelLayout* panel = nullptr) {
    if (g_code_details_generation != view.generation && !g_code_settings_dirty) {
        g_code_settings = item.settings;
        g_code_details_generation = view.generation;
    }
    if (g_code_settings_pending && !view.busy) {
        g_code_settings_pending = false;
        if (item.settings == g_code_settings) {
            g_code_settings_dirty = false;
            g_code_settings_error.clear();
        } else {
            g_code_close_after_save = false;
            g_code_settings_error =
                view.error.empty() ? "Your settings could not be saved. Please try again." : view.error;
        }
    }
    const float settings_width = std::max(1.F, ImGui::GetContentRegionAvail().x);
    int player_count = 0;
    bool wheels = false, has_help = false;
    for (const auto& option : item.options) {
        const auto name = LowerAscii(option.value("name", std::string{}));
        if (CodeOptionSection(name, true, false) == "Players")
            ++player_count;
        const auto help = option.find("description");
        has_help |= help != option.end() && help->is_string() && !help->get_ref<const std::string&>().empty();
        wheels |= name.find("wheel colo") != name.npos || name.find("tyre colo") != name.npos;
    }
    const auto section = [&](const std::string& label) {
        return CodeOptionSection(LowerAscii(label), player_count >= 2, wheels);
    };
    std::vector<std::string> pages;
    if (player_count >= 2 || wheels) {
        for (const auto& option : item.options) {
            const auto page = section(option.value("name", option.at("id").get<std::string>()));
            if (std::find(pages.begin(), pages.end(), page) == pages.end())
                pages.push_back(page);
        }
    }
    if (g_code_option_page < 0 || g_code_option_page >= int(pages.size()))
        g_code_option_page = 0;
    bool reset_scroll = std::exchange(g_code_filter_edited, false);
    if (item.options.size() >= 4) {
        const float tools = has_help ? 294.F : 190.F;
        const bool inline_filter = settings_width >= 320.F + tools;
        const auto result = PaddockSearch("##option-search", g_option_search.data(), g_option_search.size(),
                                          "Find a setting", settings_width - (inline_filter ? tools : 0.F));
        if (result == PaddockFieldResult::GamepadActivated) {
            const auto digest = item.digest;
            RequestCustomTextKeyboard(
                "Find a setting", g_option_search.data(), g_option_search.size(), [digest](const std::string& value) {
                    if (digest == g_code_details) {
                        std::snprintf(g_option_search.data(), g_option_search.size(), "%s", value.c_str());
                        g_code_filter_edited = true;
                    }
                });
        }
        if (inline_filter)
            ImGui::SameLine(0.F, 10.F);
        const float filter_width = inline_filter ? 180.F : std::max(80.F, settings_width - (has_help ? 104.F : 0.F));
        reset_scroll |= PaddockCheckbox("##changed-only", "Changed only", &g_only_changed_options, filter_width);
        if (has_help && settings_width >= 200.F)
            ImGui::SameLine(0.F, 10.F);
        reset_scroll |= result == PaddockFieldResult::Edited;
        if (!has_help && !panel)
            PaddockGap(8.F);
    }
    if (has_help) {
        PaddockCheckbox("##show-option-help", "Help", &g_code_option_help, 94.F);
        if (!panel)
            PaddockGap(8.F);
    }
    // Filtered results span the whole package. Give them the full width,
    // especially when only one modified setting remains.
    const bool filtered = g_only_changed_options || g_option_search[0];
    const bool sections = pages.size() > 1 && !(panel && filtered);
    const bool sidebar = sections && panel && settings_width >= 940.F;
    if (sections && !sidebar) {
        if (CodeSectionTabs("code-sections", g_code_option_page, pages, settings_width, filtered)) {
            g_only_changed_options = false;
            g_option_search.fill(0);
            reset_scroll = true;
        }
        PaddockGap(8.F);
    }
    const bool compact = settings_width < 610.F;
    const float gap = ImGui::GetStyle().ItemSpacing.y;
    // EndChild and the rule each advance one item gap. The actions occupy
    // exactly one row, except when Close must wrap below the editor controls.
    const float footer =
        panel ? 1.F + gap * 2.F + 44.F + (compact ? 44.F + gap : 0.F) : (settings_width < 500.F ? 155.F : 106.F);
    const float list_height = std::max(1.F, ImGui::GetContentRegionAvail().y - footer);
    const float rail = sidebar ? std::clamp(settings_width * .21F, 210.F, 268.F) : 0.F;
    const float rail_height = pages.size() * (44.F + gap) - gap;
    if (sidebar) {
        ImGui::BeginChild("##option-sections", {rail, list_height}, false, ImGuiWindowFlags_NavFlattened);
        for (int i = 0; i < int(pages.size()); ++i) {
            const bool active = i == g_code_option_page;
            if (CupAction(pages[i].c_str(), pages[i], ImGui::GetContentRegionAvail().x, false, 44.F, active)) {
                g_code_option_page = i;
                g_only_changed_options = false;
                g_option_search.fill(0);
                reset_scroll = true;
            }
        }
        ImGui::EndChild();
        ImGui::SameLine(0.F, 20.F);
    }
    const bool scroll_options = !item.options.empty() && (panel || list_height > 64.F);
    // A search spans sections. Keep the unfiltered section's focus and
    // scroll position intact while browsing the results.
    const int page = g_only_changed_options || g_option_search[0] ? -1 : g_code_option_page;
    const bool remember = page >= 0 && page < int(g_code_option_scroll.size());
    bool restore_focus = false;
    if (scroll_options) {
        // Only the fields scroll. Search, section tabs, confirmation and exit
        // actions remain in the same positions as the selection changes.
        // ImGui clamps scroll targets against the previous content height. A short
        // result list must not cap a long section when the filter is cleared.
        ImGui::PushID(page);
        ImGui::BeginChild("##code-option-list", {0, list_height}, false, ImGuiWindowFlags_NavFlattened);
        restore_focus =
            remember && !reset_scroll &&
            ((panel && panel->return_from_game_list) || (ImGui::IsWindowAppearing() && ImGui::GetIO().NavVisible));
        if (reset_scroll || page != g_code_previous_page || ImGui::IsWindowAppearing())
            ImGui::SetScrollY(remember ? g_code_option_scroll[page] : 0.F);
        else if (remember)
            g_code_option_scroll[page] = ImGui::GetScrollY();
        g_code_previous_page = page;
    }
    const float field_width = std::max(1.F, ImGui::GetContentRegionAvail().x);
    int shown = 0;
    const auto query = LowerAscii(g_option_search.data());
    for (const auto& option : item.options) {
        const auto id = option.at("id").get<std::string>();
        const auto label = option.value("name", id);
        const auto type = option.at("type").get<std::string>();
        if (pages.size() > 1 && query.empty() && !g_only_changed_options && section(label) != pages[g_code_option_page])
            continue;
        const bool changed = item.settings.contains(id) && g_code_settings.at(id) != item.settings.at(id);
        if (item.options.size() >= 4 && ((g_only_changed_options && !changed) ||
                                         (!query.empty() && LowerAscii(label).find(query) == std::string::npos &&
                                          LowerAscii(id).find(query) == std::string::npos)))
            continue;
        ++shown;
        ImGui::PushID(id.c_str());
        PaddockBox card(field_width, {18.F, 12.F});
        const bool horizontal = card.Inner() >= 540.F;
        const float control_width = horizontal ? std::min(440.F, std::floor(card.Inner() * .43F)) : card.Inner();
        const float caption_width = horizontal ? card.Inner() - control_width - 24.F : card.Inner();
        const auto at = ImGui::GetCursorScreenPos();
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {12.F, 3.F});
        if (horizontal)
            ImGui::SetCursorScreenPos({at.x, at.y + (g_code_option_help ? 0.F : 8.F)});
        PaddockText(PaddockReading(20.F, true, 1.35F), PaddockRgb(changed ? 0xFFC653 : 0xFFF0C2), label, caption_width);
        if (g_code_option_help) {
            const auto hint = option.find("description");
            if (hint != option.end() && hint->is_string() && !hint->get_ref<const std::string&>().empty())
                PaddockText(PaddockReading(16.F, false, 1.4F), PaddockRgb(0xBDE3F0),
                            hint->get_ref<const std::string&>(), caption_width);
        }
        const float caption_end = ImGui::GetCursorScreenPos().y;
        ImGui::PopStyleVar();
        if (horizontal)
            ImGui::SetCursorScreenPos({at.x + caption_width + 24.F, at.y});
        else
            PaddockGap(8);
        if (type == "Enum") {
            int selected = g_code_settings.at(id).get<int>();
            const auto& choices = option.at("options");
            std::vector<std::string> names;
            for (const auto& choice : choices)
                names.push_back(choice.get<std::string>());
            if (PaddockSelect("setting", "", &selected, names, control_width)) {
                g_code_settings[id] = selected;
                g_code_settings_dirty = true;
            }
        } else if (type == "Number") {
            double value = g_code_settings.at(id).get<double>();
            const double low = option.at("min").get<double>(), high = option.at("max").get<double>();
            ImGui::SetNextItemWidth(control_width);
            // Number settings have bounds but no fixed decimal step.
            if (ImGui::SliderScalar("##value", ImGuiDataType_Double, &value, &low, &high, "%.9g",
                                    ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoRoundToFormat)) {
                g_code_settings[id] = std::clamp(value, low, high);
                g_code_settings_dirty = true;
            }
        } else if (type == "String") {
            std::array<char, 4097> text{};
            const auto& value = g_code_settings.at(id).get_ref<const std::string&>();
            std::copy_n(value.data(), std::min(value.size(), text.size() - 1), text.data());
            const auto field = PaddockSearch("value", text.data(), text.size(), label.c_str(), control_width);
            if (field == PaddockFieldResult::Edited) {
                g_code_settings[id] = std::string(text.data());
                g_code_settings_dirty = true;
            }
            if (field == PaddockFieldResult::GamepadActivated) {
                const auto digest = item.digest;
                RequestCustomTextKeyboard(label.c_str(), value, text.size(), [id, digest](const std::string& result) {
                    if (g_code_details == digest) {
                        g_code_settings[id] = result;
                        g_code_settings_dirty = true;
                    }
                });
            }
        }
        if (scroll_options && remember && ImGui::GetItemID() &&
            !(GImGui->LastItemData.InFlags & ImGuiItemFlags_Disabled)) {
            // Replace the modal's pending first-tab selection before ImGui applies it next frame.
            if (restore_focus && g_code_option_focus[page] == id) {
                if (panel && panel->return_from_game_list) {
                    // The guest menu hands back focus to the outer overlay. Target
                    // the field inside its flattened scrolling child explicitly.
                    ImGui::SetWindowFocus();
                    ImGui::SetKeyboardFocusHere(-1);
                } else {
                    ImGui::SetItemDefaultFocus();
                }
            } else if (!restore_focus && ImGui::IsItemFocused())
                g_code_option_focus[page] = id;
        }
        if (horizontal) {
            const float under = std::max(ImGui::GetCursorScreenPos().y, caption_end);
            ImGui::SetCursorScreenPos({at.x, under});
            ImGui::Dummy({0.F, 0.F});
        }
        card.End(CupCardBackground);
        ImGui::PopID();
    }
    if (!item.options.empty()) {
        if (!shown) {
            PaddockModalText("No matching settings.");
            if (PaddockButton("Clear filters", PaddockButtonKind::Plain)) {
                g_only_changed_options = false;
                g_option_search.fill(0);
            }
        }
        if (pages.size() > 1 && pages[g_code_option_page] == "Wheel colour" && query.empty() && !g_only_changed_options)
            DrawCodeWheelPreview(item);
        if (panel && scroll_options)
            panel->Measure(sidebar ? rail_height : 76.F);
        if (scroll_options) {
            ImGui::EndChild();
            ImGui::PopID();
        }
        if (!g_code_settings_pending)
            g_code_settings_dirty = item.settings != g_code_settings;
        if (panel)
            ImGui::Separator();
        ImGui::BeginDisabled(!g_code_settings_dirty || g_code_settings_pending);
        if (PaddockButton("Save settings", PaddockButtonKind::Primary) &&
            g_code_library.settings(item.digest, g_code_settings))
            g_code_settings_pending = true;
        CupNextAction("Review");
        if (PaddockButton("Review", PaddockButtonKind::Plain))
            ImGui::OpenPopup("Review settings");
        ImGui::EndDisabled();
        CupNextAction("Reset settings");
        if (PaddockButton("Reset settings", PaddockButtonKind::Link))
            ImGui::OpenPopup("Reset settings?");
        if (panel) {
            const float end = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
            const float close_width = PaddockButtonWidth(panel->close_label, PaddockButtonKind::Plain);
            if (!compact) {
                if (g_code_settings_dirty && settings_width >= 760.F) {
                    ImGui::SameLine(0.F, 22.F);
                    PaddockText(PaddockReading(16.F, true), PaddockRgb(0xFFCD67),
                                g_code_settings_pending ? "Saving settings..." : "Unsaved settings", 194.F);
                }
                ImGui::SameLine(end - close_width);
            }
            ImGui::BeginDisabled(g_code_settings_pending);
            panel->close_pressed = PaddockButton(panel->close_label, PaddockButtonKind::Plain);
            ImGui::EndDisabled();
        }
        if (BeginCodeConfirmation("Reset settings?", 680.F)) {
            PaddockModalText("Use the defaults for this code. Review the changes before saving.");
            CupBackButton("Cancel");
            CupNextAction("Reset settings");
            if (PaddockButton("Reset settings", PaddockButtonKind::Primary)) {
                for (const auto& option : item.options) {
                    auto value = option.at("default");
                    if (option.at("type") == "Enum" && value.is_string()) {
                        const auto& choices = option.at("options");
                        value = int(std::distance(choices.begin(), std::find(choices.begin(), choices.end(), value)));
                    }
                    g_code_settings[option.at("id").get<std::string>()] = value;
                }
                g_code_settings_dirty = item.settings != g_code_settings;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        static float review_height = 490.F;
        const auto viewport = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {.5F, .5F});
        ImGui::SetNextWindowSize({std::min(830.F, std::max(240.F, viewport.x - 40.F)),
                                  std::min(review_height, std::max(200.F, viewport.y - 40.F))});
        if (BeginPaddockModalWindow("Review settings", ImGuiWindowFlags_NoSavedSettings)) {
            const float full_height = ImGui::GetWindowHeight();
            ImGui::BeginChild("##review-fields", {0, -68.F}, false, ImGuiWindowFlags_NavFlattened);
            bool has_changes = false;
            for (const auto& option : item.options) {
                const auto key = option.at("id").get<std::string>();
                if (!item.settings.contains(key) || item.settings.at(key) == g_code_settings.at(key))
                    continue;
                has_changes = true;
                ImGui::PushID(key.c_str());
                PaddockHeading(option.value("name", key), 18, 0xFFF0C2, ImGui::GetContentRegionAvail().x);
                PaddockModalText(CodeOptionValue(option, item.settings.at(key)) + "  >  " +
                                 CodeOptionValue(option, g_code_settings.at(key)));
                if (PaddockButton("Undo", PaddockButtonKind::Link))
                    g_code_settings[key] = item.settings.at(key);
                PaddockGap(8);
                ImGui::PopID();
            }
            if (!has_changes)
                PaddockModalText("No unsaved settings.");
            CodePanelLayout review;
            review.Measure(52.F);
            review_height = std::min(490.F, std::ceil(full_height + review.height));
            ImGui::EndChild();
            g_code_settings_dirty = item.settings != g_code_settings;
            CupBackButton("Keep editing");
            CupNextAction("Save settings");
            ImGui::BeginDisabled(!g_code_settings_dirty || g_code_settings_pending);
            if (PaddockButton("Save settings", PaddockButtonKind::Primary) &&
                g_code_library.settings(item.digest, g_code_settings)) {
                g_code_settings_pending = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::EndPopup();
        }
        if (!panel && g_code_settings_dirty)
            PaddockModalText(g_code_settings_pending ? "Saving settings..." : "Unsaved settings");
        if (!g_code_settings_error.empty() && g_code_settings_error != view.error)
            PaddockModalText(g_code_settings_error);
    }
    if (item.id == dkr::runtime::soundtrack::PackageId)
        soundtrack_ui::draw(locked || view.busy);
}

// ImGui may cancel a slider, text edit or combo before drawing the next
// frame. The same Back press must not also leave the editor underneath.
bool CodeEditorBack() {
    const auto id = ImGui::GetID("##code-back-captured");
    auto* state = ImGui::GetStateStorage();
    const int frame = ImGui::GetFrameCount();
    if (!CupTopmost() || ImGui::IsAnyItemActive() || g_text_entry_target != TextEntryTarget::None) {
        state->SetInt(id, frame);
        return false;
    }
    return state->GetInt(id, -2) < frame - 1 && (CupKey(ImGuiKey_GamepadFaceRight) || CupKey(ImGuiKey_Escape));
}

void DrawGameMagicCodeSettings(const std::string& digest) {
    namespace menu = dkr::runtime::magic_menu;
    static std::string previous;
    static float editor_height = 0.F;
    const bool opening = previous != digest;
    if (opening) {
        previous = digest;
        editor_height = 0.F;
        g_code_details = digest;
        ResetMagicCodeEditor();
        ImGui::SetNextWindowFocus();
    }
    const PaddockFlatScope paddock;
    BeginMainWindow("Custom Magic Codes##game-menu", ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
    const auto view = g_code_library.view();
    const auto found = std::ranges::find(view->items, digest, &dkr::mods::code::LibraryItem::digest);
    const auto display = ImGui::GetContentRegionAvail();
    const float margin = std::clamp(display.x * 0.05F, 16.F, 72.F);
    const bool session_locked = dkr::runtime::legacy::frozen_online_resources() || dkr::runtime::time_trial::active();
    const bool editable = found != view->items.end() && !session_locked && found->selected && found->approved &&
                          found->compatibility.empty();
    // Dedicated editors own their own Back actions and scrolling.
    const bool fields = editable && !found->options.empty() && found->id != "dkr_custom_trophies" &&
                        found->id != dkr::runtime::soundtrack::PackageId && found->id != dkr::library_ui::AnalogueId;
    const float available = display.y - margin;
    const float width =
        fields ? std::min(display.x - 2 * margin, found->options.size() < 4 ? 960.F : 1270.F) : display.x - 2 * margin;
    const float height = fields && editor_height > 0.F ? std::min(available, editor_height) : available;
    ImGui::SetCursorPos({(display.x - width) * .5F, (display.y - height) * .5F});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(7, 25, 49, 238));
    ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(255, 196, 80, 225));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {20.F, 16.F});
    ImGui::BeginChild("Custom Magic Code", {width, height},
                      ImGuiChildFlags_Border | ImGuiChildFlags_AlwaysUseWindowPadding);
    bool back = false;
    if (found == view->items.end()) {
        PaddockHeading("Custom Magic Codes", 32, 0xFFCD67, ImGui::GetContentRegionAvail().x);
        PaddockModalText("This code is no longer installed.");
    } else {
        const auto& item = *found;
        PaddockHeading(item.name, 32, 0xFFCD67, ImGui::GetContentRegionAvail().x);
        PaddockModalText(std::string(menu::status(item)));
        if (fields && !item.description.empty()) {
            if (PaddockButton("About this code", PaddockButtonKind::Link))
                ImGui::OpenPopup("About this code");
            CupPopupSize(760, 420);
            if (BeginPaddockModalWindow("About this code", ImGuiWindowFlags_NoSavedSettings)) {
                ImGui::BeginChild("##code-description", {0, -64.F}, false, ImGuiWindowFlags_NavFlattened);
                PaddockModalText(item.description);
                ImGui::EndChild();
                CupBackButton("Back");
                ImGui::EndPopup();
            }
        } else if (!item.description.empty() && (item.options.empty() || ImGui::CollapsingHeader("About this code")))
            PaddockModalText(item.description);
        if (session_locked)
            PaddockModalText("Changes are available in offline casual play.");
        else if (!item.compatibility.empty())
            PaddockModalText(item.compatibility);
        else if (!item.approved)
            PaddockModalText("Approve this code in Installed Mods to enable it.");
        bool enabled = item.enabled;
        const bool trophy = item.id == "dkr_custom_trophies";
        ImGui::BeginDisabled(!editable || view->busy || (trophy && !item.data.contains("trophies")));
        if (PaddockCheckbox("##next-game", "Enabled for next game", &enabled, ImGui::GetContentRegionAvail().x,
                            PaddockCheckKind::Magic))
            g_code_library.enable(item.digest, enabled);
        ImGui::EndDisabled();
        if (editable)
            PaddockModalText(item.id == dkr::runtime::soundtrack::PackageId
                                 ? "Saved playlists apply the next time you enter an area."
                                 : "Saved code settings apply the next time you start the game.");
        if (trophy && editable) {
            DrawCustomCupEditor(item, session_locked);
            back = std::exchange(g_cup_editor.close_requested, false);
        } else if (fields) {
            CodePanelLayout panel;
            panel.close_label = "Back to list";
            panel.return_from_game_list = opening;
            if (!view->error.empty())
                PaddockModalText(view->error);
            ImGui::BeginDisabled(view->busy);
            DrawMagicCodeOptions(item, *view, false, &panel);
            ImGui::EndDisabled();
            if (panel.height != 0.F)
                editor_height = std::ceil(ImGui::GetWindowHeight() + panel.height);
            back = panel.close_pressed;
        } else if (editable) {
            ImGui::BeginDisabled(view->busy);
            DrawMagicCodeOptions(item, *view, false);
            ImGui::EndDisabled();
        }
        DrawInstalledAnalogueSettings(item);
    }
    if (!fields && !view->error.empty())
        PaddockModalText(view->error);
    ImGui::BeginDisabled(g_code_settings_pending || g_cup_editor.save_pending || soundtrack_ui::busy());
    if (!fields) {
        back |= PaddockButton("Back to Magic Codes List", PaddockButtonKind::Plain);
        if (opening && g_code_option_focus[g_code_option_page].empty())
            ImGui::SetItemDefaultFocus();
    }
    back |= g_cup_editor.move_origin < 0 && CodeEditorBack();
    const auto close_editor = [&] {
        soundtrack_ui::close();
        previous.clear();
        menu::close();
    };
    if (back && !g_code_settings_pending && !g_cup_editor.save_pending && !soundtrack_ui::busy()) {
        if (g_code_settings_dirty || g_cup_editor.dirty || soundtrack_ui::editor.dirty)
            ImGui::OpenPopup("Discard unsaved changes?");
        else
            close_editor();
    }
    ImGui::EndDisabled();
    if (BeginCodeConfirmation("Discard unsaved changes?", 660.F)) {
        PaddockModalText("Your saved settings will be kept.");
        CupBackButton("Keep editing");
        CupNextAction("Discard changes");
        if (PaddockButton("Discard changes", PaddockButtonKind::Stop)) {
            ImGui::CloseCurrentPopup();
            close_editor();
        }
        ImGui::EndPopup();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
    ImGui::End();
}

void DrawCustomMagicCodeDetails(bool locked, bool workspace = false) {
    constexpr const char* id = "Custom Magic Code details###code-mod-details";
    const auto view = g_code_library.view();
    const auto found = std::find_if(view->items.begin(), view->items.end(),
                                    [](const auto& item) { return item.digest == g_code_details; });
    const bool trophy = found != view->items.end() && found->id == "dkr_custom_trophies" && found->selected &&
                        found->approved && found->compatibility.empty();
    const bool approval =
        found != view->items.end() && found->selected && !found->approved && found->compatibility.empty();
    const char* name = trophy      ? "Custom Trophy Races###code-mod-details"
                       : workspace ? "Analogue driving controls###code-mod-details"
                       : approval  ? "Approve code?###code-mod-details"
                                   : id;
    static bool settings_page = false;
    static float settings_height = 0.F, details_height = 0.F;
    const bool has_settings = found != view->items.end() && !trophy && found->selected && found->approved &&
                              found->compatibility.empty() && !found->options.empty() &&
                              found->id != dkr::runtime::soundtrack::PackageId &&
                              found->id != dkr::library_ui::AnalogueId;
    if (g_code_details_request) {
        settings_height = details_height = 0.F;
        settings_page = has_settings && g_code_scroll_to_settings;
        ImGui::OpenPopup(name);
        g_code_details_request = false;
        ResetMagicCodeEditor();
    }
    if (!ImGui::IsPopupOpen(name)) {
        g_code_scroll_to_settings = false;
        if (soundtrack_ui::editor.loaded && !soundtrack_ui::busy())
            soundtrack_ui::close();
        return;
    }
    const PaddockFlatScope paddock;
    const auto display = ImGui::GetIO().DisplaySize;
    const ImVec2 maximum{std::max(240.0F, display.x - 32.0F), std::max(200.0F, display.y - 32.0F)};
    const bool standard = !trophy && !workspace &&
                          (found == view->items.end() || (found->id != dkr::runtime::soundtrack::PackageId &&
                                                          found->id != dkr::library_ui::AnalogueId));
    const float editor_width = has_settings && found->options.size() >= 4 ? 1270.F : 960.F;
    const float width = std::min(standard ? editor_width : trophy ? 1800.F : 1500.F, maximum.x);
    const float limit = std::min(standard ? 940.F : 1040.F, maximum.y);
    const float preferred = settings_page && has_settings ? settings_height : details_height;
    const auto condition = standard ? ImGuiCond_Always : ImGuiCond_Appearing;
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), condition, {.5F, .5F});
    ImGui::SetNextWindowSize({width, standard && preferred > 0.F ? std::min(limit, preferred) : limit}, condition);
    ImGui::SetNextWindowSizeConstraints({std::min(640.F, maximum.x), std::min(standard ? 260.F : 400.F, maximum.y)},
                                        maximum);
    if (!BeginPaddockModalWindow(
            name, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse,
            trophy || standard))
        return;
    CodePanelLayout panel;
    bool close = false;
    if (trophy) {
        DrawCustomCupEditor(*found, locked);
        if (g_cup_editor.close_requested) {
            g_cup_editor.close_requested = false;
            if (g_cup_editor.dirty)
                ImGui::OpenPopup("Unsaved changes");
            else
                close = true;
        }
    } else if (workspace) {
        // The SDK shortcut only opens local bindings. Never expose package
        // management if the selected edition changed while the panel was open.
        ImGui::BeginChild("Workspace driving controls", {0, -64.F}, false);
        const auto* analogue = CodeEditorEdition(view->items, dkr::library_ui::AnalogueId);
        if (analogue && analogue->digest == g_code_details)
            DrawInstalledAnalogueSettings(*analogue);
        else
            PaddockModalText("This edition is no longer available.");
        ImGui::EndChild();
        PaddockGap(12.F);
        if (PaddockButton("Back", PaddockButtonKind::Plain) || CodeEditorBack()) {
            LibraryCancelAnalogueCapture();
            close = true;
        }
    } else {
        // Keep permissions, compatibility and removal on the details page.
        // The ordinary editor has one scroll owner, even on the Deck.
        if (standard && found != view->items.end()) {
            const auto title = dkr::store::library_display_name(found->digest, "magic", found->name);
            const float available = ImGui::GetContentRegionAvail().x;
            const bool inline_tabs = has_settings && available >= 760.F;
            const float text_width = available - (inline_tabs ? 352.F : 0.F);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {12.F, 2.F});
            ImGui::BeginGroup();
            PaddockHeading(title, 28.F, 0xFFCD67, text_width);
            PaddockText(PaddockReading(16.F, true, 1.35F), PaddockRgb(0xBDE3F0), "Version " + found->version,
                        text_width);
            ImGui::EndGroup();
            ImGui::PopStyleVar();
            if (inline_tabs)
                ImGui::SameLine(0.F, 20.F);
        }
        if (has_settings) {
            ImGui::BeginDisabled(g_code_settings_dirty || g_code_settings_pending || view->busy);
            int page = settings_page ? 0 : 1;
            if (CodeSectionTabs("code-view", page, {"Settings", "Details"}, ImGui::GetContentRegionAvail().x))
                settings_page = page == 0;
            ImGui::EndDisabled();
            if (!standard)
                PaddockGap(8.F);
        }
        const bool editing_fields = has_settings && settings_page;
        if (editing_fields) {
            const auto& item = *found;
            if (locked)
                PaddockModalText("Leave the game and lobby to change code mods.");
            if (!view->error.empty())
                PaddockModalText(view->error);
            ImGui::BeginDisabled(locked || view->busy);
            if (std::exchange(g_code_scroll_to_settings, false) && g_code_option_focus[g_code_option_page].empty())
                ImGui::SetKeyboardFocusHere();
            DrawMagicCodeOptions(item, *view, locked, &panel);
            ImGui::EndDisabled();
            if (g_code_close_after_save && !g_code_settings_pending && !g_code_settings_dirty) {
                g_code_close_after_save = false;
                close = true;
            }
        } else {
            ImGui::BeginChild("Code mod content", {0, -68.F}, false, ImGuiWindowFlags_NavFlattened);
            if (found == view->items.end())
                PaddockModalText("This code mod is no longer installed.");
            else {
                const auto& item = *found;
                if (!standard) {
                    PaddockHeading(dkr::store::library_display_name(item.digest, "magic", item.name), 30, 0xFFCD67,
                                   ImGui::GetContentRegionAvail().x);
                    PaddockModalText("Version " + item.version);
                }
                if (item.id == dkr::library_ui::AnalogueId)
                    PaddockModalText(std::string(dkr::library_ui::AnalogueHelp));
                else if (!item.description.empty()) {
                    if (standard || !item.selected || !item.approved || !item.compatibility.empty() ||
                        (item.options.empty() && item.id != dkr::runtime::soundtrack::PackageId) ||
                        ImGui::CollapsingHeader("About this code"))
                        PaddockModalText(item.description);
                }
                if (standard)
                    ImGui::Separator();
                else
                    PaddockGap(10.F);
                ImGui::BeginDisabled(locked || view->busy);
                if (!item.compatibility.empty()) {
                    PaddockModalText(item.compatibility);
                    PaddockModalText("The update keeps your cups. Approve the new edition and turn it on afterwards.");
                    if (PaddockButton("Update trophy mod", PaddockButtonKind::Primary)) {
                        auto package = RuntimeAssetPath("Custom-Magic-Codes/dkr_custom_trophies.nrm");
                        if (package.empty())
                            package =
                                RuntimeAssetPath("../share/doc/dkr-port/Custom-Magic-Codes/dkr_custom_trophies.nrm");
                        if (package.empty())
                            ImportMagicCodeWithDialog();
                        else if (g_code_library.update_trophies(std::move(package))) {
                            g_code_details = std::string(dkr::mods::code::TrophyUpdateDigest);
                            g_code_details_request = true;
                        }
                    }
                    if (item.selected && item.enabled &&
                        PaddockButton("Turn off old edition", PaddockButtonKind::Plain))
                        g_code_library.enable(item.digest, false);
                } else if (!item.selected) {
                    PaddockModalText("Selecting this edition turns the previous edition off.");
                    if (PaddockButton("Use this edition"))
                        g_code_library.select(item.digest);
                } else if (!item.approved) {
                    PaddockModalText(
                        "This is executable mod code. It can change gameplay and game memory. Only approve code from an author you trust.");
                    PaddockCheckbox("##trust-code", "I trust this code mod", &g_code_consent,
                                    ImGui::GetContentRegionAvail().x, PaddockCheckKind::Magic);
                    ImGui::BeginDisabled(!g_code_consent);
                    if (PaddockButton("Approve code", PaddockButtonKind::Primary))
                        g_code_library.approve(item.digest, true);
                    ImGui::EndDisabled();
                } else {
                    bool enabled = item.enabled;
                    ImGui::BeginDisabled(item.id == "dkr_custom_trophies" && !item.data.contains("trophies"));
                    if (PaddockCheckbox("##next-game", "Enabled for next game", &enabled,
                                        ImGui::GetContentRegionAvail().x, PaddockCheckKind::Magic))
                        g_code_library.enable(item.digest, enabled);
                    ImGui::EndDisabled();
                    if (std::exchange(g_code_scroll_to_settings, false)) {
                        ImGui::SetScrollHereY(0.F);
                        ImGui::SetKeyboardFocusHere();
                    }
                    if (!has_settings)
                        DrawMagicCodeOptions(item, *view, locked);
                    if (g_code_close_after_save && !g_code_settings_pending && !g_code_settings_dirty &&
                        !soundtrack_ui::editor.dirty && !soundtrack_ui::busy()) {
                        g_code_close_after_save = false;
                        close = true;
                    }
                    const bool editing = g_code_settings_dirty || g_code_settings_pending ||
                                         soundtrack_ui::editor.dirty || soundtrack_ui::busy();
                    ImGui::BeginDisabled(editing);
                    if (PaddockButton("Revoke code permission", PaddockButtonKind::Link))
                        ImGui::OpenPopup("Revoke permission?");
                    ImGui::EndDisabled();
                    if (BeginCodeConfirmation("Revoke permission?", 660.F)) {
                        PaddockModalText(item.name + " / " + item.version);
                        PaddockModalText("This turns the code off. Approve it again before using it.");
                        CupBackButton("Cancel");
                        CupNextAction("Revoke");
                        ImGui::BeginDisabled(editing);
                        if (PaddockButton("Revoke", PaddockButtonKind::Stop) &&
                            g_code_library.approve(item.digest, false)) {
                            g_code_consent = false;
                            ImGui::CloseCurrentPopup();
                        }
                        ImGui::EndDisabled();
                        ImGui::EndPopup();
                    }
                }
                if (standard)
                    ImGui::Separator();
                else
                    PaddockGap(12.F);
                ImGui::BeginDisabled(g_code_settings_pending || soundtrack_ui::busy());
                if (PaddockButton("Remove from library", PaddockButtonKind::Link)) {
                    ImGui::OpenPopup("Remove this code mod?");
                }
                if (BeginCodeConfirmation("Remove this code mod?", 660.F)) {
                    PaddockModalText(item.name + " / " + item.version);
                    PaddockModalText("Remove this mod and its saved settings from your library?");
                    CupBackButton("Keep mod");
                    CupNextAction("Remove mod");
                    if (PaddockButton("Remove mod", PaddockButtonKind::Stop) && g_code_library.remove(item.digest)) {
                        ImGui::CloseCurrentPopup();
                        close = true;
                    }
                    ImGui::EndPopup();
                }
                ImGui::EndDisabled();
                ImGui::EndDisabled();
                DrawInstalledAnalogueSettings(item);
                if (locked)
                    PaddockModalText("Leave the game and lobby to change code mods.");
                if (!view->error.empty())
                    PaddockModalText(view->error);
            }
            if (standard)
                panel.Measure(64.F);
            ImGui::EndChild();
        }
        if (standard && panel.height != 0.F) {
            auto& target = editing_fields ? settings_height : details_height;
            target = std::ceil(ImGui::GetWindowHeight() + panel.height);
        }
        const bool pending = g_cup_editor.save_pending || g_code_settings_pending || soundtrack_ui::busy();
        if (!editing_fields) {
            if (!standard)
                PaddockGap(12.F);
            ImGui::BeginDisabled(pending);
            panel.close_pressed = PaddockButton("Close", PaddockButtonKind::Plain);
            ImGui::EndDisabled();
        }
        if (panel.close_pressed || (!pending && CodeEditorBack())) {
            if (g_cup_editor.dirty || g_code_settings_dirty || soundtrack_ui::editor.dirty)
                ImGui::OpenPopup("Unsaved changes");
            else
                close = true;
        }
    }
    if (BeginCodeConfirmation("Unsaved changes", 680.F)) {
        const bool can_save = !locked && !view->busy && !trophy && g_code_settings_dirty && !g_code_settings_pending &&
                              !soundtrack_ui::editor.dirty && !soundtrack_ui::busy() && found != view->items.end() &&
                              found->selected && found->approved && found->compatibility.empty() &&
                              !found->options.empty();
        PaddockModalText(can_save ? "Save your settings before leaving?" : "Keep editing or discard unsaved changes?");
        if (PaddockButton("Keep editing", PaddockButtonKind::Primary) ||
            (CupTopmost() && (CupKey(ImGuiKey_GamepadFaceRight) || CupKey(ImGuiKey_Escape))))
            ImGui::CloseCurrentPopup();
        CupNextAction("Discard changes");
        if (PaddockButton("Discard changes", PaddockButtonKind::Stop)) {
            ImGui::CloseCurrentPopup();
            close = true;
        }
        if (can_save) {
            CupNextAction("Save & leave");
            if (PaddockButton("Save & leave", PaddockButtonKind::Primary) &&
                g_code_library.settings(found->digest, g_code_settings)) {
                g_code_settings_pending = true;
                g_code_close_after_save = true;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
    if (close) {
        soundtrack_ui::close();
        ImGui::CloseCurrentPopup();
    }
    DrawTextEntryKeyboard();
    ImGui::EndPopup();
}
