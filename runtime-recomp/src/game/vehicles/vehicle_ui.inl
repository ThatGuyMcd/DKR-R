// Included inside the launcher namespace after the existing library/Store UI.
namespace vehicle_mods = dkr::mods::vehicles;
struct VehicleLibraryView {
    std::vector<vehicle_mods::Item> items;
    bool busy = false;
    std::string error, message;
    std::shared_ptr<const vehicle_mods::ImportBatch> pending;
};
class VehicleLibraryUI {
    std::mutex mutex_;
    std::filesystem::path root_;
    std::shared_ptr<const VehicleLibraryView> view_ = std::make_shared<VehicleLibraryView>();
    std::jthread worker_;

  public:
    ~VehicleLibraryUI() {
        if (worker_.joinable()) {
            worker_.request_stop();
            worker_.join();
        }
    }
    std::shared_ptr<const VehicleLibraryView> view() {
        std::lock_guard lock(mutex_);
        return view_;
    }
    bool job(std::function<void(vehicle_mods::Library&, VehicleLibraryView&)> action = {}, std::string done = {}) {
        std::filesystem::path root;
        {
            std::lock_guard lock(mutex_);
            if (view_->busy || root_.empty() ||
                (dkr::store::installations().view()->ready && dkr::store::installations().view()->busy))
                return false;
            auto next = std::make_shared<VehicleLibraryView>(*view_);
            next->busy = true;
            next->error.clear();
            next->message.clear();
            view_ = next;
            root = root_;
        }
        if (worker_.joinable())
            worker_.join();
        try {
            worker_ =
                std::jthread([this, root, action = std::move(action), done = std::move(done)](std::stop_token stop) {
                    auto next = std::make_shared<VehicleLibraryView>();
                    try {
                        vehicle_mods::Library library(root);
                        if (action)
                            action(library, *next);
                        next->items = library.scan(stop);
                        if (!next->pending)
                            next->message = done;
                    } catch (const std::exception& e) {
                        std::lock_guard lock(mutex_);
                        next->items = view_->items;
                        next->pending = view_->pending;
                        next->error = e.what();
                    }
                    std::lock_guard lock(mutex_);
                    view_ = std::move(next);
                });
        } catch (const std::exception& e) {
            std::lock_guard lock(mutex_);
            auto next = std::make_shared<VehicleLibraryView>(*view_);
            next->busy = false;
            next->error = e.what();
            view_ = next;
            return false;
        }
        return true;
    }
    void configure(std::filesystem::path root) {
        if (worker_.joinable())
            worker_.join();
        {
            std::lock_guard lock(mutex_);
            root_ = std::move(root);
        }
        job();
    }
};
VehicleLibraryUI g_vehicle_library;
std::array<char, 161> g_vehicle_search{};
std::string g_vehicle_details;
bool g_vehicle_details_request = false, g_vehicle_remove_confirm = false;
std::map<std::string, SDL_Texture*> g_vehicle_portraits;
int g_vehicle_last_draw = -2;
const VehicleLibraryView* g_vehicle_preview_view = nullptr;
void ReleaseVehicleTextures() {
    for (auto& [hash, t] : g_vehicle_portraits)
        if (t)
            SDL_DestroyTexture(t);
    g_vehicle_portraits.clear();
}
void DrawVehiclePortrait(const vehicle_mods::Item& item, float width, float height) {
    const auto at = ImGui::GetCursorScreenPos();
    if (g_mod_store_renderer && ImGui::IsRectVisible({width, height})) {
        auto it = g_vehicle_portraits.find(item.digest);
        if (it == g_vehicle_portraits.end() && g_vehicle_portraits.size() < 512) {
            const auto& p = item.portrait;
            auto* t = SDL_CreateTexture(g_mod_store_renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
                                        int(p.width), int(p.height));
            if (t && SDL_UpdateTexture(t, nullptr, p.rgba.data(), int(p.width * 4))) {
                SDL_DestroyTexture(t);
                t = nullptr;
            }
            if (t)
                SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
            it = g_vehicle_portraits.emplace(item.digest, t).first;
        }
        if (it != g_vehicle_portraits.end() && it->second) {
            const float ratio = float(item.portrait.width) / item.portrait.height;
            const float w = std::min(width, height * ratio), h = w / ratio;
            ImGui::GetWindowDrawList()->AddImage(reinterpret_cast<ImTextureID>(it->second),
                                                 {at.x + (width - w) * .5F, at.y + (height - h) * .5F},
                                                 {at.x + (width + w) * .5F, at.y + (height + h) * .5F});
        }
    }
    ImGui::Dummy({width, height});
}
void ImportVehicleWithDialog() {
    if (dkr::store::installations().view()->busy || g_vehicle_library.view()->busy ||
        g_vehicle_library.view()->pending || DialogJobRunning())
        return;
    StartDialogJob([]() -> std::function<void()> {
        std::filesystem::path source;
        std::string error;
        if (NFD_Init() != NFD_OKAY)
            error = "The file picker could not open.";
        else {
            nfdu8char_t* result = nullptr;
            const nfdfilteritem_t filters[] = {{"Custom car or vehicle ZIP", "dkrkart,zip"}};
            const auto dialog = NFD_OpenDialogU8(&result, filters, 1, nullptr);
            if (dialog == NFD_OKAY) {
                source = std::filesystem::u8path(result);
                NFD_FreePathU8(result);
            } else if (dialog == NFD_ERROR)
                error = NFD_GetError();
            NFD_Quit();
        }
        return [source, error] {
            if (!error.empty()) {
                g_legacy_import_status = error;
                return;
            }
            if (source.empty())
                return;
            g_mods_page.category = 3;
            g_mods_page.section = kModsSectionLibrary;
            g_vehicle_library.job(
                [source](auto& library, auto& view) {
                    auto batch = library.prepare_import(source);
                    if (!batch.conflicts.empty())
                        view.pending = std::make_shared<const vehicle_mods::ImportBatch>(std::move(batch));
                    else
                        library.import_prepared(batch, vehicle_mods::ImportPolicy::RejectDuplicates);
                },
                "Cars imported. Choose yours after selecting Car in Track Select.");
        };
    });
}
int g_vehicle_state_filter = 0, g_vehicle_sort = 0;
void DrawVehicleLibrary(float requested_width, bool locked) {
    const auto snapshot = LibraryConsistencyView(g_vehicle_library.view());
    const auto frame = ImGui::GetFrameCount();
    if (frame != g_vehicle_last_draw + 1 && !locked && !snapshot->busy && !snapshot->pending)
        g_vehicle_library.job();
    g_vehicle_last_draw = frame;
    if (g_vehicle_preview_view != snapshot.get()) {
        ReleaseVehicleTextures();
        g_vehicle_preview_view = snapshot.get();
    }
    const bool busy = locked || snapshot->busy || bool(snapshot->pending) || g_library_controls_check;
    float width = std::max(1.F, std::min(requested_width, ImGui::GetContentRegionAvail().x));
    ImGui::PushID("vehicle-card-library");

    DrawInstalledToolbar(
        width,
        [&](float available) {
            const auto result = PaddockSearch("search", g_vehicle_search.data(), g_vehicle_search.size(),
                                              "Search vehicles...", available);
            if (result == PaddockFieldResult::GamepadActivated)
                RequestCustomTextKeyboard(
                    "Search vehicles", g_vehicle_search.data(), g_vehicle_search.size(), [](const std::string& value) {
                        g_vehicle_search.fill(0);
                        std::copy_n(value.begin(), std::min(value.size(), g_vehicle_search.size() - 1),
                                    g_vehicle_search.begin());
                    });
        },
        g_vehicle_state_filter, {"All", "On", "Off"}, g_vehicle_sort, {"Name A-Z", "Name Z-A"});
    if (snapshot->busy)
        DrawToolIntro("Updating vehicle library...", width);
    if (!snapshot->error.empty())
        DrawIssue(snapshot->error, dkr::runtime::copy::Area::Mods);
    if (!snapshot->message.empty())
        DrawToolIntro(snapshot->message, width);

    std::vector<const vehicle_mods::Item*> shown;
    for (const auto& item : snapshot->items)
        if (dkr::library_ui::vehicle_matches(item.name, item.enabled, g_vehicle_search.data(), g_vehicle_state_filter))
            shown.push_back(&item);
    std::sort(shown.begin(), shown.end(), [](const auto* a, const auto* b) {
        return dkr::library_ui::vehicle_before(a->name, a->digest, b->name, b->digest, g_vehicle_sort);
    });
    std::vector<InstalledResultAction> actions;
    if (g_vehicle_search[0] || g_vehicle_state_filter || g_vehicle_sort)
        actions.push_back({"Clear filters##results", PaddockButtonKind::Link, [] {
                               g_vehicle_search.fill(0);
                               g_vehicle_state_filter = g_vehicle_sort = 0;
                           }});
    DrawInstalledResults(
        width,
        dkr::localisation::format("library.results", {{"shown", std::to_string(shown.size())},
                                                      {"total", std::to_string(snapshot->items.size())},
                                                      {"category", dkr::localisation::source("vehicles")}}),
        actions);
    PageScrollBody results("##installed-vehicles", 3, width);
    const auto count =
        std::count_if(snapshot->items.begin(), snapshot->items.end(), [](const auto& item) { return item.enabled; });
    PaddockText(PaddockReading(12, false, 1.5F), PaddockRgb(0x9BB0BD),
                std::to_string(count) + " cars enabled. Track Select only.", width);
    PaddockGap(16);
    if (shown.empty()) {
        PaddockEnter empty_enter(4);
        PaddockBox box(width, {24, 28});
        PaddockHeading(snapshot->items.empty() ? "Your vehicle library starts here" : "No matching vehicles", 24,
                       0xFFF0C2, box.Inner());
        PaddockGap(12);
        ImGui::BeginDisabled(busy);
        if (snapshot->items.empty()) {
            if (PaddockButton("Import car", PaddockButtonKind::Primary))
                ImportVehicleWithDialog();
        } else if (PaddockButton("Clear filters", PaddockButtonKind::Plain)) {
            g_vehicle_search.fill(0);
            g_vehicle_state_filter = g_vehicle_sort = 0;
        }
        ImGui::EndDisabled();
        box.End(CupCardBackground);
    } else {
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
                card.native = true;
                card.id = item.digest;
                card.title = item.name;
                card.byline = dkr::localisation::source(vehicle_mods::type_name(item.type));
                card.info = "Vehicle only";
                card.enabled = item.enabled;
                card.gold = item.enabled;
                card.toggle_allowed = !busy;
                card.status = item.enabled ? "ON" : "Off";
                card.tone = item.enabled ? PaddockTone::On : PaddockTone::Neutral;
                card.preview_height = 100;
                card.preview = [item_ptr = &item](float w, float h) { DrawVehiclePortrait(*item_ptr, w, h); };
                ResolveLibraryCardCopy(card);
                UseInstalledCover(card, "vehicle:" + item.digest);
                height = std::max(height, MeasureLibraryCard(card, card_width));
                cards.push_back(std::move(card));
            }
            for (std::size_t col = 0; col < cards.size(); ++col) {
                const auto& item = *shown[first + col];
                ImGui::PushID(item.digest.c_str());
                const ImVec2 at{grid.x + col * (card_width + kModsCardGap), y};
                PaddockEnter card_enter(int(first + col) + 4);
                const bool details = DrawLibraryCard(
                    cards[col], at, card_width, height, false, busy, [hash = item.digest](bool enabled) {
                        g_vehicle_library.job([hash, enabled](auto& library, auto&) { library.enable(hash, enabled); });
                    });
                if (details) {
                    g_vehicle_details = item.digest;
                    g_vehicle_details_request = true;
                }
                ImGui::PopID();
            }
            y += height + kModsCardGap;
        }
        ImGui::SetCursorScreenPos(grid);
        ImGui::Dummy({width, std::max(0.F, y - grid.y - kModsCardGap + 5)});
    }
    results.finish();
    ImGui::PopID();
}
void DrawVehicleImportConfirm(bool locked) {
    constexpr const char* name = "Import updated cars";
    const auto snapshot = g_vehicle_library.view();
    static std::weak_ptr<const vehicle_mods::ImportBatch> shown;
    static std::vector<unsigned char> selected;
    static bool replace = false;
    if (snapshot->pending && (shown.owner_before(snapshot->pending) || snapshot->pending.owner_before(shown))) {
        shown = snapshot->pending;
        selected.assign(snapshot->pending->packages.size(), 1);
        replace = false;
        ImGui::OpenPopup(name);
    }
    if (!ImGui::IsPopupOpen(name))
        return;
    const auto screen = ImGui::GetIO().DisplaySize;
    const float width = std::max(240.F, std::min(640.F, screen.x - 48));
    ImGui::SetNextWindowSizeConstraints({width, 0}, {width, std::max(240.F, screen.y - 48)});
    const PaddockFlatScope paddock;
    if (!BeginPaddockModalWindow(name, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    if (!snapshot->pending) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    PaddockModalText("Choose which vehicles to import. Unticked vehicles stay as they are.");
    const auto& incoming = *snapshot->pending;
    vehicle_mods::ImportBatch chosen;
    ImGui::BeginDisabled(locked || snapshot->busy);
    const auto rows = std::min(selected.size(), incoming.packages.size());
    ImGui::BeginChild("##import-vehicles", {0.F, std::min(208.F, 44.F * float(rows) + 8.F)}, false);
    for (size_t i = 0; i < rows; ++i) {
        const auto& pkg = incoming.packages[i];
        const auto conflict = std::find_if(incoming.conflicts.begin(), incoming.conflicts.end(),
                                           [&](const auto& item) { return item.incoming == pkg->digest; });
        ImGui::PushID(int(i));
        bool enabled = selected[i] != 0;
        if (ImGui::Checkbox("##choose", &enabled))
            selected[i] = enabled;
        ImGui::SameLine();
        ImGui::TextWrapped("%s%s", pkg->name.c_str(), conflict == incoming.conflicts.end() ? "" : "  •  Update");
        ImGui::PopID();
        if (enabled) {
            chosen.packages.push_back(pkg);
            if (conflict != incoming.conflicts.end())
                chosen.conflicts.push_back(*conflict);
        }
    }
    ImGui::EndChild();
    if (!chosen.conflicts.empty())
        ImGui::Checkbox("Replace older copies", &replace);
    PaddockGap(10);
    PaddockModalText("Replacing keeps the old files in recovery history. Your downloads and saves are not changed.");
    if (!snapshot->error.empty())
        PaddockModalText(snapshot->error);
    if (snapshot->busy)
        PaddockModalText("Importing cars...");
    const bool cancel = PaddockButton("Cancel", PaddockButtonKind::Plain);
    if (cancel)
        g_vehicle_library.job();
    ImGui::SameLine();
    ImGui::BeginDisabled(cancel || chosen.packages.empty());
    if (PaddockButton("Import selected", PaddockButtonKind::Confirm)) {
        const auto policy = replace && !chosen.conflicts.empty() ? vehicle_mods::ImportPolicy::ReplaceSameName
                                                                 : vehicle_mods::ImportPolicy::KeepBoth;
        g_vehicle_library.job(
            [chosen = std::move(chosen), policy](auto& library, auto&) { library.import_prepared(chosen, policy); },
            "Selected vehicles imported.");
    }
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    ImGui::EndPopup();
}
void DrawVehicleDetails(bool locked) {
    DrawVehicleImportConfirm(locked);
    constexpr const char* name = "Vehicle details";
    if (g_vehicle_details_request) {
        ImGui::OpenPopup(name);
        g_vehicle_details_request = false;
        g_vehicle_remove_confirm = false;
    }
    if (!ImGui::IsPopupOpen(name))
        return;
    const auto screen = ImGui::GetIO().DisplaySize;
    const float width = std::max(240.F, std::min(620.F, screen.x - 48));
    ImGui::SetNextWindowSizeConstraints({width, 0}, {width, std::max(240.F, screen.y - 48)});
    const PaddockFlatScope paddock;
    if (!BeginPaddockModalWindow(name, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    const auto snapshot = g_vehicle_library.view();
    const auto it = std::find_if(snapshot->items.begin(), snapshot->items.end(),
                                 [](const auto& item) { return item.digest == g_vehicle_details; });
    if (it != snapshot->items.end()) {
        const auto inner = ImGui::GetContentRegionAvail().x;
        PaddockHeading(it->name, 28, 0xFFCD67, inner);
        PaddockGap(12);
        DrawVehiclePortrait(*it, inner, 180);
        PaddockGap(12);
        PaddockModalText(
            "Replaces the car visuals, not your chosen character or its handling. Available from Track Select.");
        ImGui::BeginDisabled(locked || snapshot->busy);
        bool enabled = it->enabled;
        if (PaddockSwitch("Enabled for next game", &enabled, "On", "Off"))
            g_vehicle_library.job(
                [hash = it->digest, enabled](auto& library, auto&) { library.enable(hash, enabled); });
        PaddockGap(14);
        if (!g_vehicle_remove_confirm) {
            if (PaddockButton("Remove from library", PaddockButtonKind::Link))
                g_vehicle_remove_confirm = true;
        } else {
            PaddockModalText("Remove this car? Your download and saves will be kept.");
            if (PaddockButton("Remove car", PaddockButtonKind::Plain)) {
                g_vehicle_library.job([hash = it->digest](auto& library, auto&) { library.remove(hash); },
                                      "Car removed. Your download was kept.");
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndDisabled();
    } else
        PaddockModalText("This car is no longer installed.");
    PaddockGap(18);
    if (PaddockButton("Close", PaddockButtonKind::Link))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
