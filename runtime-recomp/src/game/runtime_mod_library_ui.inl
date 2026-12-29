// Included by runtime_ui.cpp inside its UI namespace, after
// runtime_ui_paddock.inl. Presentation only; all filesystem/catalogue
// mutations are dispatched through ModLibrary workers or the caller.
//
// MODS / HACKS "My mods": one library of legacy patches and native .dkrmap
// tracks, drawn as paddock cards.

// A native .dkrmap track, as the caller resolved it from custom_tracks.
struct DkrLibraryTrack {
    std::string id;
    std::string name;
    std::string author;
    std::string source;      // the .dkrmap folder name
    std::uint64_t bytes = 0; // payload size
    bool enabled = true;
    bool kept_online = false;
    bool hd_textures = false; // an installed, enabled HD pack
    std::string hd_pack_id;   // installed HD pack, for its Manage modal
    bool installed = false;   // managed copy, safe to uninstall
};

struct ModsPageState {
    int section = -1;       // -1 closed, then kModsSection*
    int entry_section = -1; // opened on the next entry (links from other pages)
    int category = 0;       // 0 tracks, 1 characters, 2 Custom Magic Codes
    bool filters_open = false;
    std::set<std::string> disclosures;
    std::string dkr_details_id;
    bool request_import_chooser = false;
    int import_kind = 0;
    bool request_dkr_details = false;
    std::string manage_pack_request;
    bool pick_populated = false;
    bool dkr_remove_confirm = false;
    std::string uninstall_track_request;
    // The page resets on entry, and the launcher and overlay are separate
    // ImGui contexts: a change of context is an entry too.
    ImGuiContext* context = nullptr;
    int last_frame = -100;
    double entered_at = -10.0; // last section / category switch (PaddockClock)
    double filters_entered_at = -10.0;
};
ModsPageState g_mods_page;

constexpr int kModsSectionLibrary = 0;
constexpr int kModsSectionMagic = 1;
constexpr int kModsSectionTrackLab = 2;
constexpr int kModsSectionHelp = 3;
constexpr float kModsCardGap = 12.F;
int InstalledCardColumns(float width) {
    return std::clamp(int((width + kModsCardGap) / (400.F + kModsCardGap)), 1, 3);
}

// Content that slides up and fades in after a section switch. Chunks after
// the eighth arrive with the eighth.
class PaddockEnter {
  public:
    explicit PaddockEnter(int index, double started_at = g_mods_page.entered_at)
        : draw_(ImGui::GetWindowDrawList()), first_vertex_(draw_->VtxBuffer.Size), index_(std::min(index, 7)),
          started_at_(started_at) {}
    PaddockEnter(const PaddockEnter&) = delete;
    PaddockEnter& operator=(const PaddockEnter&) = delete;
    ~PaddockEnter() {
        const float elapsed = static_cast<float>(PaddockClock() - started_at_) - 0.06F * index_;
        const float progress = PaddockEase(elapsed / 0.32F);
        if (progress >= 1.0F)
            return;
        const float offset = 8.0F * (1.0F - progress);
        for (int vertex = first_vertex_; vertex < draw_->VtxBuffer.Size; ++vertex) {
            ImDrawVert& v = draw_->VtxBuffer[vertex];
            v.pos.y += offset;
            const ImU32 alpha = (v.col >> IM_COL32_A_SHIFT) & 0xFFU;
            v.col =
                (v.col & ~IM_COL32_A_MASK) | (static_cast<ImU32>(std::lround(alpha * progress)) << IM_COL32_A_SHIFT);
        }
    }

  private:
    ImDrawList* draw_;
    int first_vertex_;
    int index_;
    double started_at_;
};

std::string FormatModSize(std::uint64_t bytes) {
    constexpr std::array<const char*, 5> units{{"B", "KB", "MB", "GB", "TB"}};
    double value = static_cast<double>(bytes);
    std::size_t unit = 0U;
    while (value >= 1024.0 && unit + 1U < units.size()) {
        value /= 1024.0;
        ++unit;
    }
    char text[32]{};
    if (unit == 0U) {
        std::snprintf(text, sizeof(text), "%.0f %s", value, units[unit]);
    } else {
        std::snprintf(text, sizeof(text), "%.1f %s", value, units[unit]);
    }
    return text;
}

std::vector<std::filesystem::path> ModReviewRoms() {
    std::vector<std::filesystem::path> roms;
    for (const auto& entry : LoadRomCatalog()) {
        if (roms.size() == 8U)
            break;
        roms.push_back(entry.path);
    }
    return roms;
}

#include "character_portraits/character_portraits_ui.inl"

// ------------------------------------------------------------ library data

// One card: a legacy catalogue entry or a native track.
struct LibraryEntry {
    const dkr::mods::browser::Card* legacy = nullptr;
    const DkrLibraryTrack* dkr = nullptr;
};

struct LibraryCardView {
    float preview_height = 0;
    std::function<void(float, float)> preview;
    bool code = false;
    bool native = false;
    std::string title;
    std::string byline;
    std::string info;
    std::string size;
    std::string note;
    std::string status;
    PaddockTone tone = PaddockTone::Neutral;
    bool enabled = false;
    bool toggle_allowed = false;
    bool gold = false; // enabled and prepared for this ROM
    bool prepare = false;
    bool configurable = false;
    std::string id;
    std::string review;
};

#include "localisation/library_card.inl"
std::uint64_t InstalledCoverRevision();
void UseInstalledCover(LibraryCardView& view, const std::string& member);
LibraryCardView DescribeLibraryCard(const LibraryEntry& entry, bool characters, unsigned active, bool locked) {
    using namespace dkr::mods;
    LibraryCardView view;
    if (entry.dkr != nullptr) {
        const DkrLibraryTrack& track = *entry.dkr;
        view.native = true;
        view.id = track.id;
        UseInstalledCover(view, "track:" + track.id);
        view.title = track.name;
        view.byline =
            track.author.empty() ? track.source : dkr::localisation::format("library.by", {{"author", track.author}});
        view.info = track.hd_textures ? "HD textures \xC2\xB7 Modern graphics" : "Modern graphics";
        if (track.bytes != 0U)
            view.size = FormatModSize(track.bytes);
        view.enabled = track.enabled;
        view.toggle_allowed = !locked;
        view.gold = track.enabled;
        view.status = track.enabled ? "On" : "Off";
        view.tone = track.enabled ? PaddockTone::On : PaddockTone::Neutral;
        ResolveLibraryCardCopy(view);
        return view;
    }
    const browser::Card& card = *entry.legacy;
    const TrackCatalogItem& item = card.item;
    const unsigned revision = g_mod_browser_revision;
    const bool ready = browser::compatible(card, revision);
    view.id = item.id;
    view.review = item.review;
    view.title = item.name;
    for (const auto& source : card.sources) {
        if (!view.byline.empty())
            view.byline += ", ";
        view.byline += source;
    }
    view.enabled = item.enabled;
    view.toggle_allowed =
        !locked && (item.enabled || browser::can_activate(card, characters, active, revision, locked));
    view.gold = item.enabled && ready;
    if (characters) {
        view.info = "Custom racer";
        view.preview_height = 100;
        view.preview = [item](float w, float h) { DrawCharacterPortrait(item, w, h); };
    } else {
        for (const auto& [bit, name] : {std::pair{1U, "Car"}, std::pair{2U, "Hovercraft"}, std::pair{4U, "Plane"}}) {
            if ((item.vehicles & bit) == 0U)
                continue;
            if (!view.info.empty())
                view.info += " \xC2\xB7 ";
            view.info += dkr::localisation::source(name);
        }
    }
    UseInstalledCover(view, std::string(characters ? "legacy-character:" : "legacy-track:") + item.id + ":" +
                                item.revision);
    view.size = FormatModSize(item.managed_bytes);
    const bool mismatch = revision != 0U && !ready;
    if (item.hidden) {
        view.status = "Hidden";
    } else if (mismatch) {
        view.status = "Different ROM version";
    } else {
        view.status = item.enabled ? "ON" : "Off";
    }
    view.tone = mismatch ? PaddockTone::Warning : item.enabled && !item.hidden ? PaddockTone::On : PaddockTone::Neutral;
    if (item.hidden) {
        view.note = "Restore this mod in Details to enable it.";
    } else if (mismatch) {
        view.note = "Prepare this legacy mod for the ROM version you have loaded.";
    } else if (characters && !item.enabled && active >= MaxActiveStageCharacters) {
        view.note = "Too many characters are enabled. Disable some and try again.";
    }
    view.prepare = !item.hidden && mismatch && !item.review.empty();
    ResolveLibraryCardCopy(view);
    return view;
}

// The layout below mirrors .mods-library-card; every number is a CSS pixel.
float MeasureLibraryCard(const LibraryCardView& view, float width) {
    if (width >= 352.F)
        return 174.F;
    const float inner = std::max(width - 36.0F, 1.0F);
    const PaddockType title = PaddockSign(25.0F, 1.15F);
    const PaddockType info = PaddockReading(12.0F, true, 1.5F);
    const PaddockType size = PaddockReading(11.0F, false, 1.5F);
    const PaddockType note = PaddockReading(13.0F, false, 1.55F);
    const auto tag = PaddockFormatTagSize(view.code     ? PaddockFormat::Code
                                          : view.native ? PaddockFormat::Dkr
                                                        : PaddockFormat::Legacy);
    const auto badge = PaddockBadgeSize(view.status);
    const float top = tag.x + badge.x + 12 > inner ? tag.y + 8 + badge.y : std::max(tag.y, badge.y);
    float height = 2.0F + 16.0F + top + 13.0F;
    height += 1.0F + 17.0F + PaddockTextHeight(title, view.title, inner, true) + 9.0F + 18.0F + 14.0F + 2.0F;
    const bool info_fits =
        view.size.empty() || PaddockMeasure(info, view.info) + 8.0F + PaddockMeasure(size, view.size) <= inner;
    height += 18.0F + (info_fits ? info.line : info.line + 8.0F + size.line) + 9.0F;
    if (!view.note.empty())
        height += PaddockTextHeight(note, view.note, inner) + 18.0F;
    if (view.prepare)
        height += 42.0F;
    if (view.preview)
        height += view.preview_height + 12.F;
    height += 2.0F + 12.0F + 42.0F + 16.0F + 2.0F;
    return std::ceil(height);
}

// Returns true when Details was pressed.
bool DrawLibraryCard(const LibraryCardView& view, ImVec2 origin, float width, float height, bool characters,
                     bool locked, const std::function<void(bool)>& code_toggle = {},
                     bool* open_settings = nullptr) {
    using namespace dkr::mods;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float inner = std::max(width - 36.0F, 1.0F);
    const ImVec2 end{origin.x + width, origin.y + height};
    const PaddockRadii radii{10.0F, 24.0F, 10.0F, 10.0F};
    PaddockPanelStyle panel;
    panel.radii = radii;
    panel.fill = PaddockRgb(0x0B304B);
    panel.drop = PaddockRgb(0x041822);
    panel.drop_offset = 5.0F;
    panel.ring = PaddockRgb(0x061F32);
    panel.ring_width = 2.0F;
    panel.border_width = 2.0F;
    PaddockPanel(draw, origin, end, panel);

    const bool horizontal = width >= 352.F;
    const float left = origin.x + 18.0F;
    if (horizontal) {
        const float thumb = std::clamp(inner * .36F, 108.F, 174.F);
        const float start = left + thumb + 13.F;
        const float available = inner - thumb - 13.F;
        const ImVec2 first{left, origin.y + 14.F};
        const ImVec2 last{left + thumb, first.y + 86.F};
        draw->AddRectFilled(first, last, PaddockCol(0x092535), 8.F);
        if (view.preview) {
            ImGui::SetCursorScreenPos(first);
            view.preview(thumb, 86.F);
        } else {
            const auto format = view.code     ? PaddockFormat::Code
                                : view.native ? PaddockFormat::Dkr
                                              : PaddockFormat::Legacy;
            const auto tag = PaddockFormatTagSize(format);
            if (tag.x <= thumb)
                PaddockFormatTag(draw, {left + (thumb - tag.x) * .5F, first.y + (86.F - tag.y) * .5F}, format);
        }
        const auto line = [&](const PaddockType& type, float y, const std::string& text, unsigned colour) {
            const auto shown = PaddockEllipsize(type, text, available);
            PaddockDrawRun(draw, type, {start, first.y + y}, PaddockCol(colour), shown.data(),
                           shown.data() + shown.size());
        };
        line(PaddockReading(19.F, true, 1.2F), 0.F, view.title, 0xFFF1BD);
        line(PaddockReading(14.F, false, 1.35F), 26.F, view.byline, 0xC7DCE6);
        line(PaddockReading(13.F, false, 1.35F), 47.F, view.info + (view.size.empty() ? "" : " · " + view.size),
             0xBBD4E0);
        line(PaddockReading(13.F, true, 1.35F), 67.F, view.note.empty() ? view.status : view.note,
             view.note.empty() && view.enabled ? 0x74F3CE : 0xFFCF6D);
        if (ImGui::IsMouseHoveringRect(first, {end.x - 14.F, last.y}))
            ImGui::SetTooltip("%s\n%s\n%s  %s\n%s", view.title.c_str(), view.byline.c_str(), view.info.c_str(),
                              view.size.c_str(), view.note.empty() ? view.status.c_str() : view.note.c_str());
    } else {
        float y = origin.y + 18.0F;
        const PaddockFormat format = view.code     ? PaddockFormat::Code
                                     : view.native ? PaddockFormat::Dkr
                                                   : PaddockFormat::Legacy;
        PaddockFormatTag(draw, {left, y}, format);
        const ImVec2 badge = PaddockBadgeSize(view.status);
        const auto tag = PaddockFormatTagSize(format);
        const bool stack_badge = tag.x + badge.x + 12 > inner;
        PaddockBadge(draw,
                     {stack_badge ? left : origin.x + width - 18.0F - badge.x,
                      y + (stack_badge ? tag.y + 8 : (std::max(tag.y, badge.y) - badge.y) * 0.5F)},
                     view.status, view.tone);
        y += (stack_badge ? tag.y + 8 + badge.y : std::max(tag.y, badge.y)) + 13;

        // The painted title board, with its checker flag.
        const PaddockType title = PaddockSign(25.0F, 1.15F);
        const PaddockType byline = PaddockReading(12.0F, false, 1.5F);
        const float title_height = PaddockTextHeight(title, view.title, inner, true);
        const float band_bottom = y + 1.0F + 17.0F + title_height + 9.0F + 18.0F + 14.0F + 2.0F;
        const float band_left = origin.x + 4.0F;
        const float band_right = end.x - 4.0F;
        draw->AddRectFilled({band_left, y}, {band_right, band_bottom}, PaddockCol(view.native ? 0x086773U : 0x095B82U));
        draw->AddRectFilled({band_left, y}, {band_right, y + 1.0F}, PaddockCol(0x4795AF));
        draw->AddRectFilled({band_left, band_bottom - 2.0F}, {band_right, band_bottom}, PaddockCol(0x042338));
        PaddockChecker(draw, {band_right - 64.0F, y + 1.0F}, 8, 8.0F, 0x073E5D, 0xFFCF6D);
        PaddockTextStyle title_style;
        title_style.colour = PaddockCol(0xFFF1BD);
        title_style.shadow = PaddockCol(0x031623);
        PaddockTextAt(draw, title, {left, y + 18.0F}, inner, view.title, title_style, true);
        const std::string shown_byline = PaddockEllipsize(byline, view.byline, inner);
        PaddockDrawRun(draw, byline, {left, y + 18.0F + title_height + 9.0F}, PaddockCol(0xD1E3ED), shown_byline.data(),
                       shown_byline.data() + shown_byline.size());
        y = band_bottom + 18.0F;

        const PaddockType info = PaddockReading(12.0F, true, 1.5F);
        const PaddockType size = PaddockReading(11.0F, false, 1.5F);
        PaddockDrawRun(draw, info, {left, y}, PaddockCol(0xE4EFF3), view.info.data(),
                       view.info.data() + view.info.size());
        if (!view.size.empty()) {
            const float size_width = PaddockMeasure(size, view.size);
            const bool fits = PaddockMeasure(info, view.info) + 8.0F + size_width <= inner;
            const ImVec2 at = fits ? ImVec2{left + inner - size_width, y} : ImVec2{left, y + info.line + 8.0F};
            PaddockDrawRun(draw, size, at, PaddockCol(0xB4CEDA), view.size.data(), view.size.data() + view.size.size());
            if (!fits)
                y += 8.0F + size.line;
        }
        y += info.line + 9.0F;
        if (!view.note.empty()) {
            const PaddockType note = PaddockReading(13.0F, false, 1.55F);
            PaddockTextStyle note_style;
            note_style.colour = PaddockCol(0xC0D4DF);
            y += PaddockTextAt(draw, note, {left, y}, inner, view.note, note_style) + 18.0F;
        }

        if (view.preview) {
            ImGui::SetCursorScreenPos({left, y});
            view.preview(inner, view.preview_height);
            y += view.preview_height + 12.F;
        }
        if (view.prepare) {
            ImGui::SetCursorScreenPos({left, y});
            ImGui::BeginDisabled(locked);
            if (PaddockButton("Prepare mod##prepare", PaddockButtonKind::WarmLink, inner)) {
                g_legacy_imports.prepare_review(view.review, ModReviewRoms());
            }
            ImGui::EndDisabled();
        }
    }
    bool details = false;
    const float footer = end.y - (horizontal ? 68.F : 74.F);
    PaddockDashes(draw, {left, footer}, inner, PaddockCol(0x39718A), 2.0F);
    const float row = footer + 14.0F;
    bool card_focused = false;
    {
        ImGui::SetCursorScreenPos({left, row});
        bool enabled = view.enabled;
        ImGui::BeginDisabled(!view.toggle_allowed);
        if (PaddockCompactSwitch("##enabled", enabled)) {
            enabled = !enabled;
            if (code_toggle) {
                code_toggle(enabled);
            } else if (view.native) {
                if (dkr::runtime::custom_tracks::set_enabled(view.id, enabled, g_legacy_import_status))
                    g_legacy_import_status = enabled ? "Track on for the next game." : "Track off for the next game.";
            } else {
                const auto kind = characters ? TrackCatalog::Kind::Character : TrackCatalog::Kind::Track;
                g_legacy_imports.set_enabled(kind, view.id, enabled);
            }
        }
        card_focused |= ImGui::IsItemFocused();
        ImGui::EndDisabled();
    }
    const auto kind = horizontal ? PaddockButtonKind::Settings : PaddockButtonKind::WarmLink;
    const float details_width = PaddockButtonWidth("Details", kind);
    if (view.configurable && open_settings && inner - details_width >= 202.F) {
        ImGui::SetCursorScreenPos({left + inner - details_width - 112.F, row});
        *open_settings = PaddockButton("Settings##code", PaddockButtonKind::Settings, 104.F, 44.F);
        card_focused |= ImGui::IsItemFocused();
    }
    if (horizontal && view.prepare) {
        ImGui::SetCursorScreenPos({left + 90.F, row});
        ImGui::BeginDisabled(locked);
        if (PaddockButton("Prepare mod##prepare", PaddockButtonKind::WarmLink, inner - details_width - 98.F))
            g_legacy_imports.prepare_review(view.review, ModReviewRoms());
        ImGui::EndDisabled();
    }
    ImGui::SetCursorScreenPos({left + inner - details_width, row});
    details = PaddockButton("Details##details", kind, details_width);
    card_focused |= ImGui::IsItemFocused();

    const ImGuiID card_id = ImGui::GetID("card-edge");
    const bool lit = ImGui::IsMouseHoveringRect(origin, end) || card_focused;
    const float hover = PaddockEase(PaddockTween(card_id, lit, 0.16F, 0.16F));
    const ImU32 resting = PaddockRgb(view.gold ? 0xF3BD51U : 0x3581A2U);
    const ImU32 border = view.gold ? resting : PaddockMix(resting, PaddockRgb(0x86CEE3), hover);
    PaddockStroke(draw, origin, end, radii, PaddockApply(border), 2.0F);
    return details;
}

// ------------------------------------------------------------ filters

std::string LibraryEntryName(const LibraryEntry& entry) {
    return entry.dkr != nullptr ? entry.dkr->name : entry.legacy->item.name;
}

LibraryEntry ResolveLibraryEntry(const ModBrowserState& state, const std::vector<DkrLibraryTrack>& tracks, int index) {
    if (index >= 0)
        return {&state.all[static_cast<std::size_t>(index)], nullptr};
    return {nullptr, &tracks[static_cast<std::size_t>(-index - 1)]};
}

std::string LibraryEntryId(const LibraryEntry& entry) {
    return entry.dkr != nullptr ? "dkr:" + entry.dkr->id : entry.legacy->item.id;
}

void UpdateLibraryDuplicates(ModBrowserState& state, const std::vector<DkrLibraryTrack>& tracks, bool characters) {
    std::vector<dkr::mods::browser::DuplicateEntry> entries;
    for (const auto& card : state.all)
        entries.push_back({card.item.id, card.item.name, dkr::mods::browser::source_slot(card, characters)});
    state.native_name_sources.clear();
    if (!characters)
        for (const auto& track : tracks) {
            entries.push_back({"dkr:" + track.id, track.name, {}});
            state.native_name_sources.emplace_back(track.name, track.source);
        }
    state.duplicate_matches = dkr::mods::browser::duplicates(entries);
}

// Indices of the cards to show, in order: >= 0 into state.all, < 0 into
// `tracks` (-1 is the first track).
std::vector<int> SelectLibraryEntries(const ModBrowserState& state, const std::vector<DkrLibraryTrack>& tracks,
                                      bool characters) {
    using namespace dkr::mods;
    std::vector<int> all;
    all.reserve(state.all.size() + tracks.size());
    for (std::size_t index = 0U; index < state.all.size(); ++index) {
        all.push_back(static_cast<int>(index));
    }
    if (!characters) {
        for (std::size_t index = 0U; index < tracks.size(); ++index) {
            all.push_back(-static_cast<int>(index) - 1);
        }
    }
    const std::string query = browser::lower(state.search);
    const unsigned revision = g_mod_browser_revision;
    struct Keyed {
        int index;
        std::string name;
        std::uint64_t bytes;
        std::uint64_t imported;
        std::string id;
    };
    std::vector<Keyed> keyed;
    for (const int index : all) {
        const LibraryEntry entry = ResolveLibraryEntry(state, tracks, index);
        const bool native = entry.dkr != nullptr;
        if (state.duplicates != 0) {
            const auto match = state.duplicate_matches.find(LibraryEntryId(entry));
            if (match == state.duplicate_matches.end() || !match->second.matches(state.duplicates))
                continue;
        }
        std::string searchable = LibraryEntryName(entry);
        std::set<std::string> sources;
        bool enabled = true;
        bool hidden = false;
        bool compatible = true;
        if (native) {
            searchable += ' ' + entry.dkr->author + " DKR " + entry.dkr->source;
            sources.insert(entry.dkr->source);
            enabled = entry.dkr->enabled;
        } else {
            searchable += " Legacy";
            for (const auto& source : entry.legacy->sources)
                searchable += ' ' + source;
            sources = entry.legacy->sources;
            enabled = entry.legacy->item.enabled;
            hidden = entry.legacy->item.hidden;
            compatible = browser::compatible(*entry.legacy, revision);
        }
        if (!query.empty() && browser::lower(searchable).find(query) == std::string::npos)
            continue;
        if ((state.format == 1 && native) || (state.format == 2 && !native))
            continue;
        if (!state.source.empty() && !sources.contains(state.source))
            continue;
        if ((state.state == 1 && !enabled) || (state.state == 2 && enabled))
            continue;
        if ((state.visibility == 0 && hidden) || (state.visibility == 2 && !hidden))
            continue;
        if ((state.compatibility == 1 && !compatible) || (state.compatibility == 2 && compatible))
            continue;
        keyed.push_back(
            {index,
             state.duplicates ? browser::name_key(LibraryEntryName(entry)) : browser::lower(LibraryEntryName(entry)),
             native ? entry.dkr->bytes : entry.legacy->item.managed_bytes, native ? 0U : entry.legacy->item.imported_at,
             native ? "dkr:" + entry.dkr->id : entry.legacy->item.id});
    }
    const int sort = state.sort;
    std::sort(keyed.begin(), keyed.end(), [sort](const Keyed& a, const Keyed& b) {
        if (sort == 2 && a.bytes != b.bytes)
            return a.bytes > b.bytes;
        if (sort == 3 && a.bytes != b.bytes)
            return a.bytes < b.bytes;
        if ((sort == 4 || sort == 5) && a.imported != b.imported) {
            // Unknown dates sort last in either direction.
            if (a.imported == 0U || b.imported == 0U)
                return a.imported != 0U;
            return sort == 4 ? a.imported > b.imported : a.imported < b.imported;
        }
        if (a.name != b.name)
            return sort == 1 ? a.name > b.name : a.name < b.name;
        return a.id < b.id;
    });
    std::vector<int> shown;
    shown.reserve(keyed.size());
    for (const Keyed& item : keyed)
        shown.push_back(item.index);
    return shown;
}

bool LibraryFiltered(const ModBrowserState& state) {
    return state.search[0] != '\0' || !state.source.empty() || state.state != 0 || state.compatibility != 0 ||
           state.visibility != 0 || state.format != 0 || state.duplicates != 0;
}

void ResetLibraryFilters(ModBrowserState& state) {
    state.search[0] = '\0';
    state.source.clear();
    state.sort = state.state = state.compatibility = state.visibility = state.format = state.duplicates = 0;
}

std::string DkrLibrarySignature(const std::vector<DkrLibraryTrack>& tracks) {
    std::string signature;
    for (const auto& track : tracks) {
        signature += track.id + '\x1F' + track.name + '\x1F' + track.author + '\x1F' + track.source + '\x1F' +
                     std::to_string(track.bytes) + (track.enabled ? '1' : '0') + (track.hd_textures ? '1' : '0') +
                     '\x1E';
    }
    return signature;
}

void DrawModManagement(ModBrowserState& browser, bool characters, bool locked);

std::array<std::vector<LibraryCardView>, 2> g_library_card_views;

// The toolbar, filter panel, results line and card grid of one library.
void DrawModCardBrowser(float requested_width, bool characters, const dkr::mods::ModLibraryView& mods, bool mods_locked,
                        const std::vector<DkrLibraryTrack>& dkr_tracks, const std::function<void()>& import_mods) {
    using namespace dkr::mods;
    auto& state = g_mod_browsers[characters ? 1 : 0];
    const auto snapshot = LibraryConsistencyView(characters ? mods.characters : mods.tracks, characters);
    const bool locked = mods_locked || mods.busy || g_library_controls_check;
    ImGui::PushID(characters ? "character-card-library" : "track-card-library");
    if (state.snapshot != snapshot) {
        state.snapshot = snapshot;
        state.all = snapshot != nullptr ? browser::cards(*snapshot, characters) : std::vector<browser::Card>{};
        state.filter_key.clear();
    }
    const unsigned active = browser::active_count(state.all);
    float width = std::max(std::min(requested_width, ImGui::GetContentRegionAvail().x), 1.0F);
    const char* noun = characters ? "characters" : "tracks";

    const float row = PaddockFieldLabelType().line + 6.F + 44.F;
    static const std::vector<std::string> kStates{"All", "On", "Off"};
    static const std::vector<std::string> kSorts{"Name A-Z",       "Name Z-A",     "Largest first",
                                                 "Smallest first", "Newest first", "Oldest first"};
    DrawInstalledToolbar(
        width,
        [&](float available) {
            const auto result = PaddockSearch("##search", state.search, sizeof(state.search),
                                              "Search by name or source pack...", available);
            if (result == PaddockFieldResult::GamepadActivated)
                RequestTextEntryKeyboard(characters ? TextEntryTarget::CustomCharacterSearch
                                                    : TextEntryTarget::CustomTrackSearch);
        },
        state.state, kStates, state.sort, kSorts);
    const std::string key = std::string(state.search) + '|' + state.source + '|' + std::to_string(state.sort) + ':' +
                            std::to_string(state.state) + ':' + std::to_string(state.compatibility) + ':' +
                            std::to_string(state.visibility) + ':' + std::to_string(state.format) + ':' +
                            std::to_string(state.duplicates) + ':' + std::to_string(g_mod_browser_revision) + '|' +
                            (characters ? std::string{} : DkrLibrarySignature(dkr_tracks));
    if (state.filter_key != key) {
        UpdateLibraryDuplicates(state, dkr_tracks, characters);
        state.shown = SelectLibraryEntries(state, dkr_tracks, characters);
        state.filter_key = key;
        state.layout_key.clear();
    }

    const auto duplicate_count = std::count_if(state.duplicate_matches.begin(), state.duplicate_matches.end(),
                                               [](const auto& entry) { return entry.second.matches(); });
    const int advanced_count = (!state.source.empty() ? 1 : 0) + (state.compatibility != 0 ? 1 : 0) +
                               (state.visibility != 0 ? 1 : 0) + (state.format != 0 ? 1 : 0) +
                               (state.duplicates != 0 ? 1 : 0);
    std::vector<InstalledResultAction> actions;
    const std::string filters_label =
        advanced_count ? "Filters (" + std::to_string(advanced_count) + ")##filters" : "Filters##filters";
    actions.push_back({filters_label,
                       g_mods_page.filters_open ? PaddockButtonKind::SettingsSelected : PaddockButtonKind::Settings,
                       [&] {
                           g_mods_page.filters_open = !g_mods_page.filters_open;
                           g_mods_page.filters_entered_at = PaddockClock();
                       }});
    if (duplicate_count != 0 && state.duplicates == 0)
        actions.push_back({"Review duplicates##review-duplicates", PaddockButtonKind::Settings, [&] {
                               ResetLibraryFilters(state);
                               state.duplicates = 1;
                               state.visibility = 1;
                           }});
    if (LibraryFiltered(state) || state.sort != 0)
        actions.push_back({"Clear filters##results", PaddockButtonKind::Link, [&] { ResetLibraryFilters(state); }});
    const std::size_t total = state.all.size() + (characters ? 0U : dkr_tracks.size());
    DrawInstalledResults(width,
                         dkr::localisation::format("library.results", {{"shown", std::to_string(state.shown.size())},
                                                                       {"total", std::to_string(total)},
                                                                       {"category", dkr::localisation::source(noun)}}),
                         actions);
    PageScrollBody results("##installed-files", characters ? 1 : 0, width);
    if (state.duplicates != 0) {
        PaddockText(PaddockReading(13.F, false, 1.5F), PaddockRgb(0xC7DCE6),
                    "Matching names may be different versions. Compare Details before removing a copy.", width);
        PaddockGap(12.F);
    }
    if (g_mods_page.filters_open) {
        PaddockEnter enter(0, g_mods_page.filters_entered_at);
        std::set<std::string> sources;
        for (const auto& card : state.all)
            sources.insert(card.sources.begin(), card.sources.end());
        if (!characters) {
            for (const auto& track : dkr_tracks)
                sources.insert(track.source);
        }
        if (!state.source.empty() && !sources.contains(state.source))
            state.source.clear();
        std::vector<std::string> source_items{std::string(dkr::localisation::source("All packs"))};
        int source_index = 0;
        for (const auto& source : sources) {
            if (source == state.source)
                source_index = static_cast<int>(source_items.size());
            source_items.push_back(source);
        }
        PaddockBox box(width, {16.0F, 16.0F});
        if (!characters) {
            PaddockText(PaddockReading(13.F, false, 1.5F), PaddockRgb(0xC0D4DF),
                        "LEGACY: Original-ROM patches. DKR: Native .dkrmap tracks.", box.Inner());
            PaddockGap(12.F);
        }
        const int fields = characters ? 4 : 5;
        const int columns = std::clamp(static_cast<int>((box.Inner() + 16.0F) / 186.0F), 1, fields);
        const float field_width = (box.Inner() - 16.0F * (columns - 1)) / columns;
        const ImVec2 grid = ImGui::GetCursorScreenPos();
        int slot = 0;
        const auto place = [&]() {
            const int column = slot % columns;
            const int line = slot / columns;
            ImGui::SetCursorScreenPos({grid.x + column * (field_width + 16.0F), grid.y + line * (row + 16.0F)});
            ++slot;
        };
        static const std::vector<std::string> kFormats{"All tracks", "Legacy", "DKR"};
        static const std::vector<std::string> kCompatibility{"All", "Compatible", "Needs attention"};
        static const std::vector<std::string> kVisibility{"Visible", "All", "Hidden"};
        if (!characters) {
            place();
            PaddockSelect("format", "Track format", &state.format, LocalisedUi::enum_items(kFormats), field_width);
        }
        place();
        PaddockSelect("compatibility", "Compatibility", &state.compatibility, LocalisedUi::enum_items(kCompatibility),
                      field_width);
        place();
        if (PaddockSelect("source", "Source pack", &source_index, source_items, field_width)) {
            state.source = source_index > 0 ? source_items[source_index] : std::string{};
        }
        place();
        PaddockSelect("visibility", "Visibility", &state.visibility, LocalisedUi::enum_items(kVisibility), field_width);
        place();
        static const std::vector<std::string> kDuplicates{"All mods", "Possible duplicates", "Same source & slot"};
        PaddockSelect("duplicates", "Duplicate review", &state.duplicates, LocalisedUi::enum_items(kDuplicates),
                      field_width);
        const int lines = (slot + columns - 1) / columns;
        ImGui::SetCursorScreenPos(grid);
        ImGui::Dummy({box.Inner(), lines * row + (lines - 1) * 16.0F});
        box.End([](ImDrawList* draw, ImVec2 a, ImVec2 b) {
            PaddockPanelStyle panel;
            panel.radii = PaddockRound(12.0F);
            panel.fill = PaddockRgb(0xFFFFFF, 5U);
            panel.ring = PaddockRgb(0xFFFFFF, 10U);
            panel.ring_width = 1.0F;
            PaddockPanel(draw, a, b, panel);
        });
    }

    if (characters) {
        const std::string slots = dkr::localisation::plural("library.characters_enabled", active);
        PaddockInlineNote(
            slots,
            dkr::localisation::source(
                active >= MaxActiveStageCharacters
                    ? "The native identity range is full. Installed mods remain available."
                    : "Four custom racers appear on the stage. Select one and use L / R to browse more characters."),
            width);
        PaddockGap(18.0F);
    }

    bool manage = false;
    if (state.shown.empty()) {
        PaddockEnter enter(4);
        PaddockBox box(width, {24.0F, 48.0F});
        const bool any = total != 0U;
        const PaddockType heading = PaddockSign(23.0F, 1.25F);
        const std::string_view title = any ? "No matching mods" : "Your library starts here";
        const ImVec2 at = ImGui::GetCursorScreenPos();
        PaddockTextStyle heading_style;
        heading_style.colour = PaddockCol(0xFFF0C2);
        heading_style.shadow = PaddockCol(0x031623);
        heading_style.centre = true;
        float y = PaddockTextAt(ImGui::GetWindowDrawList(), heading, at, box.Inner(), title, heading_style, true);
        y += 13.0F;
        const PaddockType body = PaddockReading(14.0F, false, 1.55F);
        PaddockTextStyle body_style;
        body_style.colour = PaddockCol(0xABC0CC);
        body_style.centre = true;
        y += PaddockTextAt(ImGui::GetWindowDrawList(), body, {at.x, at.y + y}, box.Inner(),
                           any ? "Try a different search or clear your filters to see more mods."
                               : "Import a patch or track to add it here.",
                           body_style) +
             13.0F;
        const char* action = any ? "Clear filters##empty" : "Import mods##empty";
        const auto kind = any ? PaddockButtonKind::Plain : PaddockButtonKind::Primary;
        const float action_width = PaddockButtonWidth(action, kind);
        ImGui::SetCursorScreenPos({at.x + (box.Inner() - action_width) * 0.5F, at.y + y});
        ImGui::BeginDisabled(!any && locked);
        if (PaddockButton(action, kind)) {
            if (any) {
                ResetLibraryFilters(state);
            } else if (import_mods) {
                import_mods();
            }
        }
        ImGui::EndDisabled();
        box.End([](ImDrawList* draw, ImVec2 a, ImVec2 b) {
            PaddockPanelStyle panel;
            panel.radii = PaddockRound(14.0F);
            panel.fill = PaddockRgb(0xFFFFFF, 4U);
            panel.ring = PaddockRgb(0xFFFFFF, 13U);
            panel.ring_width = 1.0F;
            PaddockPanel(draw, a, b, panel);
        });
    } else {
        const int columns = InstalledCardColumns(width);
        const float card_width = std::floor((width - kModsCardGap * (columns - 1)) / columns);
        const std::string layout_key = key + '#' + std::to_string(InstalledCoverRevision()) + '#' +
                                       std::to_string(card_width) + '#' +
                                       std::to_string(g_font_generation) + '#' + std::to_string(active) +
                                       (locked ? 'L' : 'U');
        auto& views = g_library_card_views[characters ? 1 : 0];
        if (state.layout_key != layout_key) {
            views.clear();
            views.reserve(state.shown.size());
            for (const int index : state.shown) {
                views.push_back(
                    DescribeLibraryCard(ResolveLibraryEntry(state, dkr_tracks, index), characters, active, locked));
            }
            state.row_heights.clear();
            for (std::size_t first = 0U; first < views.size(); first += columns) {
                float tallest = 0.0F;
                for (std::size_t index = first; index < std::min(first + columns, views.size()); ++index) {
                    tallest = std::max(tallest, MeasureLibraryCard(views[index], card_width));
                }
                state.row_heights.push_back(tallest);
            }
            state.layout_key = layout_key;
        }
        const ImVec2 grid = ImGui::GetCursorScreenPos();
        float y = grid.y;
        for (std::size_t line = 0U; line < state.row_heights.size(); ++line) {
            const float height = state.row_heights[line];
            const ImVec2 row_min{grid.x, y};
            const ImVec2 row_max{grid.x + width, y + height + 5.0F};
            // Submit adjacent controls so D-pad navigation can reach the next row.
            if (ImGui::IsRectVisible({row_min.x, row_min.y - height - kModsCardGap},
                                     {row_max.x, row_max.y + height + kModsCardGap})) {
                for (int column = 0; column < columns; ++column) {
                    const std::size_t index = line * columns + column;
                    if (index >= views.size())
                        break;
                    const LibraryCardView& view = views[index];
                    ImGui::PushID(view.native ? ("dkr:" + view.id).c_str() : view.id.c_str());
                    PaddockEnter enter(static_cast<int>(index) + 4);
                    const ImVec2 at{grid.x + column * (card_width + kModsCardGap), y};
                    if (DrawLibraryCard(view, at, card_width, height, characters, locked)) {
                        if (view.native) {
                            g_mods_page.dkr_details_id = view.id;
                            g_mods_page.request_dkr_details = true;
                        } else {
                            state.manage_id = view.id;
                            manage = true;
                        }
                    }
                    ImGui::PopID();
                }
            }
            y += height + kModsCardGap;
        }
        ImGui::SetCursorScreenPos(grid);
        ImGui::Dummy({width, std::max(y - kModsCardGap - grid.y + 5.0F, 0.0F)});
    }
    results.finish();
    if (manage)
        ImGui::OpenPopup("Manage custom mod");
    DrawModManagement(state, characters, locked);
    ImGui::PopID();
}

// ------------------------------------------------------------ modals

template <class T> void PaddockModalText(const ImVec4& colour, T&& raw) {
    const auto text = LocalisedUi::copy(std::forward<T>(raw));
    ImGui::PushStyleColor(ImGuiCol_Text, colour);
    ImGui::TextWrapped("%.*s", static_cast<int>(text.size()), text.data());
    ImGui::PopStyleColor();
}

template <class T> void PaddockModalText(T&& raw) {
    const auto text = LocalisedUi::copy(std::forward<T>(raw));
    ImGui::TextWrapped("%.*s", static_cast<int>(text.size()), text.data());
}

bool PaddockModalButton(const char* label, float height = 42.0F) {
    const auto caption = dkr::localisation::label(label);
    label = caption.c_str();
    return PaddockButton(label, PaddockButtonKind::Flat, std::max(ImGui::GetContentRegionAvail().x, 1.0F), height);
}

void DrawModManagement(ModBrowserState& browser, bool characters, bool locked) {
    using namespace dkr::mods;
    const auto kind = characters ? TrackCatalog::Kind::Character : TrackCatalog::Kind::Track;
    const auto find_card = [&](const std::string& id) -> const browser::Card* {
        const auto found =
            std::find_if(browser.all.begin(), browser.all.end(), [&](const auto& card) { return card.item.id == id; });
        return found == browser.all.end() ? nullptr : &*found;
    };
    const auto modal_size = [] {
        const auto display = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowSizeConstraints(
            {std::max(240.0F, std::min(540.0F, display.x - 48)), 0},
            {std::max(240.0F, std::min(700.0F, display.x - 32)), std::max(200.0F, display.y - 48)});
    };
    const PaddockFlatScope paddock;
    bool request_hide = false;
    bool request_remove = false;
    modal_size();
    if (BeginPaddockModalWindow("Manage custom mod", ImGuiWindowFlags_AlwaysAutoResize)) {
        const auto* card = find_card(browser.manage_id);
        if (!card) {
            PaddockModalText("This mod is no longer installed.");
        } else {
            const auto& item = card->item;
            PaddockModalText(characters ? "MANAGE CUSTOM CHARACTER" : "MANAGE CUSTOM TRACK");
            ImGui::Separator();
            PaddockModalText(item.name);
            PaddockModalText(item.enabled ? kAccent : kWarm, item.hidden    ? "HIDDEN"
                                                             : item.enabled ? "ACTIVE"
                                                                            : "INACTIVE");
            for (const auto& source : card->sources)
                PaddockModalText("SOURCE: " + source);
            PaddockModalText(std::string("ROM COMPATIBILITY: ") + (card->revisions == 3   ? "ROM v 1.0 / v 1.1"
                                                                   : card->revisions == 1 ? "ROM v 1.0"
                                                                                          : "ROM v 1.1"));
            PaddockModalText("INSTALLED SIZE: " + FormatManagedTexturePackSize(item.managed_bytes) + "");
            if (item.imported_at) {
                const std::chrono::year_month_day date{std::chrono::floor<std::chrono::days>(
                    std::chrono::sys_seconds{std::chrono::seconds{item.imported_at}})};
                ImGui::Text("IMPORTED: %04d-%02u-%02u", static_cast<int>(date.year()),
                            static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()));
            } else {
                PaddockModalText("IMPORTED: Unknown");
            }
            PaddockModalText(kWarm, dkr::runtime::copy::mod_support(item.details, item.behaviour_abi != 0));
            // Compare conservatively: never silently discard a name match or
            // a behaviour-enabled edition of an older asset-only import.
            const auto name = browser::name_key(item.name);
            const auto source = browser::source_slot(*card, characters);
            const auto match = browser.duplicate_matches.find(item.id);
            if (match != browser.duplicate_matches.end() && match->second.matches() &&
                ImGui::CollapsingHeader("COMPARE POSSIBLE DUPLICATES")) {
                PaddockModalText("These may be different versions. Removing one copy keeps other mods and saves.");
                for (const auto& other : browser.all) {
                    if (other.item.id == item.id)
                        continue;
                    const bool same_name = !name.empty() && browser::name_key(other.item.name) == name;
                    const bool same_source = !source.empty() && browser::source_slot(other, characters) == source;
                    if (!same_name && !same_source)
                        continue;
                    PaddockModalText(other.item.name + " - " + (same_source ? "same source & slot" : "same name"));
                    PaddockModalText(other.item.hidden ? "Hidden" : other.item.enabled ? "Active" : "Inactive");
                    for (const auto& pack : other.sources)
                        PaddockModalText("SOURCE: " + pack);
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("Content ID: %s", other.item.id.c_str());
                    ImGui::PushID(other.item.id.c_str());
                    if (PaddockModalButton("VIEW THIS COPY")) {
                        browser.manage_id = other.item.id;
                        ImGui::SetScrollY(0);
                    }
                    ImGui::PopID();
                }
                if (!characters)
                    for (const auto& [native_name, native_source] : browser.native_name_sources) {
                        if (!name.empty() && browser::name_key(native_name) == name)
                            PaddockModalText("Also named: " + native_name + " (DKR-R track, " + native_source +
                                             "). Inspect its card in My mods.");
                    }
            }
            std::string technical =
                "Content ID: " + item.id + "\nBehaviour adapter: " + std::to_string(item.behaviour_abi);
            if (!item.details.empty())
                technical += "\n" + item.details;
            DrawTechnicalDetails(technical, "Compatibility details");
            if (!characters) {
                ImGui::TextWrapped("VEHICLES: %s%s%s", item.vehicles & 1 ? "Car " : "",
                                   item.vehicles & 2 ? "Hovercraft " : "", item.vehicles & 4 ? "Plane" : "");
            }
            ImGui::Dummy({0, 8});
            if (locked) {
                PaddockModalText(kWarm, "Return to the launcher and leave the lobby to change mods.");
            }
            const unsigned active = browser::active_count(browser.all);
            if (characters && !item.enabled && active >= MaxActiveStageCharacters) {
                PaddockModalText("Too many characters are enabled. Disable some and try again.");
            }
            const bool can_enable = browser::can_activate(*card, characters, active, g_mod_browser_revision, locked);
            ImGui::BeginDisabled(locked || (!item.enabled && !can_enable));
            if (PaddockModalButton(item.enabled ? "DEACTIVATE MOD" : "ACTIVATE MOD")) {
                g_legacy_imports.set_enabled(kind, item.id, !item.enabled);
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::BeginDisabled(locked);
            if (PaddockModalButton(item.hidden ? "RESTORE TO LIBRARY" : "HIDE FROM LIBRARY")) {
                if (item.hidden) {
                    g_legacy_imports.set_hidden(kind, item.id, false);
                } else {
                    browser.hide_id = item.id;
                    request_hide = true;
                }
                ImGui::CloseCurrentPopup();
            }
            if (PaddockModalButton("REMOVE MOD...")) {
                browser.remove_id = item.id;
                request_remove = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            if (PaddockModalButton("OPEN MANAGED LOCATION")) {
                const auto path = g_config_directory / "mods" / "legacy" /
                                  (characters ? "prepared-characters" : "prepared") / item.group / item.storage;
                dkr::runtime::support::open_directory(path, g_legacy_import_status);
            }
            if (ImGui::CollapsingHeader("IMPORT DETAILS")) {
                ImGui::TextWrapped("CONTENT ID: %s", item.id.c_str());
                PaddockModalText("Saved imports can be prepared again. Hiding or removing a mod keeps its saves.");
                ImGui::BeginDisabled(locked || item.review.empty());
                if (PaddockModalButton("PREPARE SOURCE IMPORT AGAIN")) {
                    g_legacy_imports.prepare_review(item.review, ModReviewRoms());
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndDisabled();
                PaddockModalText(
                    "Preparing again can restore removed mods. Existing selections and saves are kept; new versions start disabled.");
            }
        }
        if (PaddockModalButton("CLOSE"))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (request_hide)
        ImGui::OpenPopup("Hide custom mod?");
    if (request_remove)
        ImGui::OpenPopup("Remove custom mod?");
    for (const bool remove : {false, true}) {
        modal_size();
        if (!BeginPaddockModalWindow(remove ? "Remove custom mod?" : "Hide custom mod?",
                                     ImGuiWindowFlags_AlwaysAutoResize)) {
            continue;
        }
        const auto* card = find_card(remove ? browser.remove_id : browser.hide_id);
        if (card) {
            PaddockModalText(card->item.name);
            ImGui::Separator();
            PaddockModalText(
                remove
                    ? "Remove this mod from DKR-R? Other mods, original source files and saves are kept."
                    : "Disable and hide this mod? Its files and saves are kept. Restore it using the Hidden filter; it stays disabled.");
            if (remove) {
                PaddockModalText(kWarm, "You'll need to prepare or import it again to reinstall.");
                DrawTechnicalDetails("Content ID: " + card->item.id);
            }
            ImGui::BeginDisabled(locked);
            if (PaddockButton(remove ? "REMOVE THIS MOD" : "HIDE MOD",
                              remove ? PaddockButtonKind::Destructive : PaddockButtonKind::Confirm,
                              ImGui::GetContentRegionAvail().x, 44.F)) {
                if (remove) {
                    g_legacy_imports.remove(kind, card->item.id);
                } else {
                    g_legacy_imports.set_hidden(kind, card->item.id, true);
                }
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
        } else {
            PaddockModalText("This mod is no longer installed.");
        }
        if (PaddockModalButton("CANCEL", 44))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

// What the import chooser can start. The caller owns the pickers.
struct ModImportActions {
    bool rom_ready = false;
    bool locked = false;
    std::function<void()> choose_patch;
    std::function<void()> choose_dkrmap_folder;
    std::function<void()> choose_track_zip;
    std::function<void()> choose_rom;
    std::function<void()> choose_code;
    std::function<void()> choose_vehicle;
    std::function<void()> choose_texture;
};

void DrawModImportOption(const char* id, PaddockFormat format, const char* title, const char* body, float width,
                         const std::function<void()>& content) {
    ImGui::PushID(id);
    PaddockBox box(width, {18.0F, 18.0F});
    const ImVec2 at = ImGui::GetCursorScreenPos();
    PaddockFormatTag(ImGui::GetWindowDrawList(), at, format);
    ImGui::Dummy({box.Inner(), PaddockFormatTagSize(format).y});
    PaddockGap(12.0F);
    PaddockHeading(title, 24.0F, 0xFFF0C2, box.Inner(), 1.2F);
    PaddockGap(12.0F);
    PaddockText(PaddockReading(14.0F, false, 1.55F), PaddockRgb(0xC7DCE6), body, box.Inner());
    PaddockGap(14.0F);
    content();
    box.End([](ImDrawList* draw, ImVec2 a, ImVec2 b) {
        PaddockPanelStyle panel;
        panel.radii = {10.0F, 20.0F, 10.0F, 10.0F};
        panel.fill = PaddockRgb(0x0B304B);
        panel.border = PaddockRgb(0x39657B);
        panel.border_width = 1.0F;
        PaddockPanel(draw, a, b, panel);
    });
    ImGui::PopID();
}

void DrawModImportChooser(const ModImportActions& actions) {
    constexpr const char* kName = "Import mods";
    if (g_mods_page.request_import_chooser) {
        g_mods_page.import_kind = 0;
        ImGui::OpenPopup(kName);
        g_mods_page.request_import_chooser = false;
    }
    if (!ImGui::IsPopupOpen(kName))
        return;
    const PaddockFlatScope paddock;
    const auto display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize({std::min(700.F, display.x - 48.F), 0.F}, ImGuiCond_Always);
    ImGui::SetNextWindowSizeConstraints({1.F, 1.F}, {display.x - 24.F, display.y - 40.F});
    if (!BeginPaddockModalWindow(kName, ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }
    const float width = std::max(ImGui::GetContentRegionAvail().x, 1.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.0F, 0.0F});
    PaddockText(PaddockReading(14.0F, false, 1.55F), PaddockRgb(0xFFF6DA), "Choose the type of mod to import.", width);
    PaddockGap(12.F);
    auto& kind = g_mods_page.import_kind;
    constexpr const char* types[]{"ROM patch", "Track", "Magic Code", "Vehicle", "Texture pack"};
    const int columns = width >= 634.F ? 5 : width >= 400.F ? 3 : 2;
    const float tab = (width - (columns - 1) * 6.F) / columns;
    for (int i = 0; i < static_cast<int>(std::size(types)); ++i) {
        if (i % columns)
            ImGui::SameLine(0.F, 6.F);
        else if (i)
            PaddockGap(6.F);
        if (PaddockButton(types[i], kind == i ? PaddockButtonKind::Selected : PaddockButtonKind::Plain, tab))
            kind = i;
    }
    PaddockGap(14.F);
    if (kind == 0)
        DrawModImportOption(
            "legacy", PaddockFormat::Legacy, "ROM patches",
            ".xdelta files or ZIP packs containing legacy tracks and characters.", width, [&] {
                if (!actions.rom_ready) {
                    const PaddockType body = PaddockReading(14.0F, false, 1.55F);
                    constexpr std::string_view sentence = "Load the original ROM first so the patch can be prepared.";
                    const float inner = width - 36.0F;
                    const float sentence_width = PaddockMeasure(body, sentence) + 4.0F;
                    const float link_width = PaddockMeasure(PaddockReading(14.0F, true), "Choose ROM");
                    const ImVec2 at = ImGui::GetCursorScreenPos();
                    if (sentence_width + link_width <= inner) {
                        PaddockDrawRun(ImGui::GetWindowDrawList(), body, {at.x, at.y + (40.0F - body.line) * 0.5F},
                                       PaddockCol(0xC7DCE6), sentence.data(), sentence.data() + sentence.size());
                        ImGui::SetCursorScreenPos({at.x + sentence_width, at.y});
                    } else {
                        PaddockText(body, PaddockRgb(0xC7DCE6), sentence, inner);
                    }
                    if (PaddockTextLink("Choose ROM##import")) {
                        ImGui::CloseCurrentPopup();
                        if (actions.choose_rom)
                            actions.choose_rom();
                    }
                    PaddockGap(10.0F);
                }
                ImGui::BeginDisabled(actions.locked || !actions.rom_ready);
                if (PaddockButton("Choose patch file")) {
                    ImGui::CloseCurrentPopup();
                    if (actions.choose_patch)
                        actions.choose_patch();
                }
                ImGui::EndDisabled();
            });
    else if (kind == 1)
        DrawModImportOption("dkr", PaddockFormat::Dkr, "DKR-R tracks",
                            "Import a .dkrmap folder or native-track ZIP. No ROM needed for import.", width, [&] {
                                ImGui::BeginDisabled(actions.locked);
                                if (PaddockButton("Choose .dkrmap folder")) {
                                    ImGui::CloseCurrentPopup();
                                    if (actions.choose_dkrmap_folder)
                                        actions.choose_dkrmap_folder();
                                }
                                if (width >= 495.F)
                                    ImGui::SameLine(0.0F, 10.0F);
                                else
                                    PaddockGap(8.F);
                                if (PaddockButton("Choose track ZIP")) {
                                    ImGui::CloseCurrentPopup();
                                    if (actions.choose_track_zip)
                                        actions.choose_track_zip();
                                }
                                ImGui::EndDisabled();
                            });
    else if (kind == 2)
        DrawModImportOption("code", PaddockFormat::Dkr, "Custom Magic Codes",
                            "Import a .nrm code mod. Only enable code from authors you trust.", width, [&] {
                                ImGui::BeginDisabled(actions.locked);
                                if (PaddockButton("Choose code mod")) {
                                    ImGui::CloseCurrentPopup();
                                    if (actions.choose_code)
                                        actions.choose_code();
                                }
                                ImGui::EndDisabled();
                            });
    else if (kind == 3)
        DrawModImportOption("vehicle", PaddockFormat::Dkr, "Custom vehicles",
                            "Import a .dkrkart car or a vehicle ZIP. Choose your car from Track Select.", width, [&] {
                                ImGui::BeginDisabled(actions.locked);
                                if (PaddockButton("Choose car package")) {
                                    ImGui::CloseCurrentPopup();
                                    if (actions.choose_vehicle)
                                        actions.choose_vehicle();
                                }
                                ImGui::EndDisabled();
                            });
    else
        DrawModImportOption("texture", PaddockFormat::Dkr, "Texture pack", "Import a .zip or .rtz texture pack.", width,
                            [&] {
                                ImGui::BeginDisabled(actions.locked || !actions.choose_texture);
                                if (PaddockButton("Choose texture pack")) {
                                    ImGui::CloseCurrentPopup();
                                    actions.choose_texture();
                                }
                                ImGui::EndDisabled();
                            });
    PaddockGap(12.F);
    ImGui::Separator();
    PaddockGap(10.F);
    if (PaddockButton("Cancel##import-chooser", PaddockButtonKind::Link))
        ImGui::CloseCurrentPopup();
    ImGui::PopStyleVar();
    ImGui::EndPopup();
}

void DrawDkrTrackDetails(const std::vector<DkrLibraryTrack>& tracks, bool rom_ready, bool locked = false) {
    constexpr const char* kName = "Track details";
    if (g_mods_page.request_dkr_details) {
        ImGui::OpenPopup(kName);
        g_mods_page.request_dkr_details = false;
        g_mods_page.dkr_remove_confirm = false;
    }
    if (!ImGui::IsPopupOpen(kName))
        return;
    const PaddockFlatScope paddock;
    const auto display = ImGui::GetIO().DisplaySize;
    const float modal_width = std::max(240.0F, std::min(570.0F, display.x - 48.0F));
    ImGui::SetNextWindowSizeConstraints({modal_width, 0.0F}, {modal_width, std::max(200.0F, display.y - 48.0F)});
    if (!BeginPaddockModalWindow(kName, ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }
    const float width = std::max(ImGui::GetContentRegionAvail().x, 1.0F);
    const auto found = std::find_if(tracks.begin(), tracks.end(), [](const DkrLibraryTrack& track) {
        return track.id == g_mods_page.dkr_details_id;
    });
    if (found == tracks.end()) {
        PaddockModalText("This track is no longer in the library.");
    } else if (g_mods_page.dkr_remove_confirm) {
        PaddockModalText(found->name);
        PaddockModalText("Remove this installed track? Original source files, saves and HD texture packs are kept.");
        ImGui::BeginDisabled(locked || !found->installed);
        if (PaddockModalButton("UNINSTALL TRACK", 44)) {
            g_mods_page.uninstall_track_request = found->id;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        if (PaddockModalButton("CANCEL", 44))
            g_mods_page.dkr_remove_confirm = false;
    } else {
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.0F, 0.0F});
        const ImVec2 at = ImGui::GetCursorScreenPos();
        PaddockFormatTag(ImGui::GetWindowDrawList(), at, PaddockFormat::Dkr);
        ImGui::Dummy({width, PaddockFormatTagSize(PaddockFormat::Dkr).y});
        PaddockGap(12.0F);
        PaddockHeading(found->name, 24.0F, 0xFFF0C2, width, 1.2F);
        PaddockGap(12.0F);
        const PaddockType body = PaddockReading(14.0F, false, 1.55F);
        const auto paragraph = [&](std::string_view text) {
            PaddockGap(12.0F);
            PaddockText(body, PaddockRgb(0xFFF6DA), text, width);
        };
        paragraph(found->author.empty() ? std::string("Native .dkrmap track") : "By " + found->author);
        paragraph(found->kept_online
                      ? (found->enabled ? "Kept from an online session. Enabled for offline play."
                                        : "Kept from an online session. Inactive until you turn it on in My Mods.")
                  : found->installed ? "Installed native track."
                                     : "Read from your working folder. Source files are managed in Track Lab.");
        PaddockGap(13.0F);
        bool enabled = found->enabled;
        ImGui::BeginDisabled(locked);
        if (PaddockCheckbox("##dkr-track-enabled", "Enabled for next game", &enabled, width)) {
            if (dkr::runtime::custom_tracks::set_enabled(found->id, enabled, g_legacy_import_status))
                g_legacy_import_status = enabled ? "Track on for the next game." : "Track off for the next game.";
        }
        ImGui::EndDisabled();
        paragraph("Track Lab previews tracks from your working folder. Requires Modern graphics.");
        if (!rom_ready)
            paragraph("Load your original Diddy Kong Racing ROM in Play before racing.");
        if (!found->hd_pack_id.empty()) {
            PaddockGap(13.0F);
            if (PaddockButton("Manage HD textures")) {
                g_mods_page.manage_pack_request = found->hd_pack_id;
                ImGui::CloseCurrentPopup();
            }
        }
        if (found->installed) {
            PaddockGap(13.0F);
            ImGui::BeginDisabled(locked);
            if (PaddockButton("Uninstall track"))
                g_mods_page.dkr_remove_confirm = true;
            ImGui::EndDisabled();
        } else {
            paragraph("Move this track out of your working folder and Rescan, or stop watching the folder.");
        }
        if (locked)
            paragraph("Return to the launcher and leave the lobby to change tracks. "
                      "Wait for any current import to finish.");
        PaddockGap(13.0F);
        ImGui::PopStyleVar();
    }
    if (PaddockButton("Close##dkr-details", PaddockButtonKind::Link))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

// ------------------------------------------------------------ page controls

float PaddockImportButtonWidth(const char* label, bool compact = false) {
    const auto caption = dkr::localisation::label(label);
    label = caption.c_str();
    const PaddockType type = compact ? PaddockSign(16.F, .8F) : PaddockSign(22.F, 1.1F);
    return std::ceil((compact ? 50.F : 78.F) + PaddockMeasure(type, label, PaddockLabelEnd(label)));
}

// The painted "+ Import mods" sign (.mods-import-button).
bool PaddockImportButton(const char* label, float forced_width = 0.0F, bool update_icon = false,
                         bool website_icon = false, int tool_icon = 0, bool compact = false) {
    const auto caption = dkr::localisation::label(label);
    label = caption.c_str();
    const PaddockType type = compact ? PaddockSign(16.F, .8F) : PaddockSign(22.F, 1.1F);
    const char* end = PaddockLabelEnd(label);
    const float natural = PaddockImportButtonWidth(label, compact);
    const float width = forced_width > 0.0F ? forced_width : natural;
    const float height = compact ? 40.F : 56.F;
    const PaddockPress press = PaddockBeginPress(label, {width, height});
    ImDrawList* draw = ImGui::GetWindowDrawList();
    PaddockPanelStyle panel;
    panel.radii = {8.0F, 18.0F, 8.0F, 8.0F};
    panel.fill = PaddockMix(PaddockRgb(0xB94B1A), PaddockRgb(0xD65B1E), press.hover);
    panel.border = PaddockMix(PaddockRgb(0xFFD06B), PaddockRgb(0xFFE39C), press.hover);
    panel.border_width = 2.0F;
    panel.drop = PaddockRgb(0x5E240F);
    panel.drop_offset = 4.0F;
    panel.highlight = PaddockRgb(0xFFFFFF, 38U);
    panel.highlight_width = 2.0F;
    if (compact) {
        panel.radii = {6.F, 12.F, 6.F, 6.F};
        panel.drop_offset = 3.F;
    }
    PaddockPanel(draw, press.min, press.max, panel);
    draw->PushClipRect(press.min, press.max, true);
    const float icon_size = compact ? 21.F : 30.F;
    const float left = press.min.x + (width - natural) * .5F + (compact ? 10.F : 14.F);
    const ImVec2 symbol{left, press.min.y + (height - icon_size) * .5F};
    PaddockFill(draw, symbol, {symbol.x + icon_size, symbol.y + icon_size}, PaddockRound(5.F), PaddockCol(0x6F2B11));
    const auto icon = [&](float x, float y) -> ImVec2 {
        const float scale = icon_size / 30.F;
        return {symbol.x + x * scale, symbol.y + y * scale};
    };
    // Two centred strokes, which a font glyph's baseline would not give
    // (.import-button-symbol).
    const ImU32 ink = PaddockCol(0xFFF3C9);
    if (website_icon) {
        draw->AddRect(icon(7.F, 11.F), icon(19.F, 23.F), ink, 2.F, 0, 2.F);
        draw->AddLine(icon(13.F, 17.F), icon(23.F, 7.F), ink, 2.F);
        draw->AddLine(icon(16.F, 7.F), icon(23.F, 7.F), ink, 2.F);
        draw->AddLine(icon(23.F, 7.F), icon(23.F, 14.F), ink, 2.F);
    } else if (tool_icon == 1) {
        draw->AddLine(icon(9.F, 7.F), icon(21.F, 7.F), ink, 2.F);
        draw->PathArcTo(icon(15.F, 12.F), icon_size * .2F, 0.F, 3.141593F, 16);
        draw->PathStroke(ink, 0, 2.F);
        draw->AddLine(icon(9.F, 7.F), icon(9.F, 12.F), ink, 2.F);
        draw->AddLine(icon(21.F, 7.F), icon(21.F, 12.F), ink, 2.F);
        draw->AddLine(icon(15.F, 18.F), icon(15.F, 23.F), ink, 2.F);
        draw->AddLine(icon(10.F, 23.F), icon(20.F, 23.F), ink, 2.F);
    } else if (tool_icon == 3) {
        const bool on = dkr::session_content::next_enabled.load();
        draw->AddRectFilled(icon(3.F, 9.F), icon(27.F, 21.F), PaddockCol(on ? 0x13B99B : 0x32576A), 6.F);
        draw->AddCircleFilled(icon(on ? 21.F : 9.F, 15.F), icon_size * (4.F / 30.F), ink, 16);
    } else if (tool_icon == 2) {
        draw->AddRect(icon(7.F, 7.F), icon(23.F, 23.F), ink, 2.F, 0, 2.F);
        draw->AddRect(icon(11.F, 7.F), icon(19.F, 13.F), ink, 0.F, 0, 2.F);
        draw->AddRect(icon(11.F, 17.F), icon(19.F, 23.F), ink, 0.F, 0, 2.F);
    } else if (tool_icon == 4) {
        draw->AddRectFilled(icon(6.F, 17.F), icon(11.F, 23.F), ink, 1.F);
        draw->AddRectFilled(icon(12.5F, 8.F), icon(17.5F, 23.F), ink, 1.F);
        draw->AddRectFilled(icon(19.F, 13.F), icon(24.F, 23.F), ink, 1.F);
    } else if (update_icon) {
        draw->PathArcTo(icon(15.0F, 15.0F), 8.0F, -1.4F, 3.8F, 20);
        draw->PathStroke(ink, 0, 2.0F);
        draw->AddTriangleFilled(icon(13.0F, 4.0F), icon(22.0F, 8.0F), icon(14.0F, 12.0F), ink);
    } else {
        PaddockFill(draw, icon(8.0F, 14.0F), icon(22.0F, 16.0F), PaddockRound(1.0F), ink);
        PaddockFill(draw, icon(14.0F, 8.0F), icon(16.0F, 22.0F), PaddockRound(1.0F), ink);
    }
    const float text_top = press.min.y + (height - type.line) * .5F;
    const float text_x = symbol.x + icon_size + (compact ? 8.F : 12.F);
    PaddockDrawRun(draw, type, {text_x, text_top + 2.0F}, PaddockCol(0x632706), label, end);
    PaddockDrawRun(draw, type, {text_x, text_top}, PaddockCol(0xFFF3C9), label, end);
    draw->PopClipRect();
    PaddockEndPress(press, compact ? 12.F : 18.F);
    return press.pressed;
}

// Tracks / Characters (.mods-categories). Returns the selected index.
#include "library_ui/category_tabs.inl"
int DrawLibraryCategories(int current, std::size_t tracks, std::size_t characters, std::size_t codes,
                          std::size_t vehicles, float available) {
    const std::array<const char*, 4> labels{"Tracks", "Characters", "Custom Magic Codes", "Vehicles"};
    const std::array<std::string, 4> counts{std::to_string(tracks), std::to_string(characters), std::to_string(codes),
                                            std::to_string(vehicles)};
    return LauncherCategoryTabs("mods-categories", labels, counts, current, available);
}
