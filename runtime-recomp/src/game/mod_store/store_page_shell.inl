void DrawModStore(float width, bool locked, bool game_running = false) {
    g_store_in_game = game_running;
    auto& service = dkr::store::service();
    if (!g_mod_store.opened) {
        g_mod_store.opened = true;
        service.refresh();
    }
    auto store = service.view();
    if (game_running && g_store_overlay_test)
        store = StoreOverlayFixture(*store);
    StoreSyncIdentity(*store);
    if (!store->writing && store->mutation != g_mod_store.mutation) {
        g_mod_store.mutation = store->mutation;
        if (g_mod_store.pending_editor_generation == g_mod_store.editor_generation) {
            if (store->last_action == "catalogue.save" && store->last_result.is_string()) {
                const auto id = store->last_result.get<std::string>();
                const auto drafts = store->admin.value("drafts", StoreJson::array());
                if (const auto* saved = StoreFind(drafts, id)) {
                    const int step = g_mod_store.editor_step;
                    StoreLoadDraft(saved->contains("draft") ? (*saved)["draft"] : *saved);
                    g_mod_store.editor = id;
                    g_mod_store.last_saved = id;
                    g_mod_store.draft["revision"] = StoreInt(*saved, "revision");
                    g_mod_store.editor_step = step;
                    g_mod_store.dirty = false;
                }
            } else if (store->last_action == "catalogue.update")
                g_mod_store.dirty = false;
            else if (store->last_action == "catalogue.publish" || store->last_action == "request.publish") {
                g_mod_store.dirty = false;
                g_mod_store.editing = false;
                g_mod_store.request.clear();
            }
        }
        if (store->last_action == "request.submit") {
            for (const char* key : {"request-title", "request-author", "request-source", "request-download",
                                    "request-summary", "request-requirements", "request-tested", "request-screenshot"})
                g_mod_store.fields[key].clear();
            g_mod_store.request_credit = false;
            if (g_mod_store.page == 1)
                g_mod_store.request_page = 1;
        }
    }
    if (auto url = service.take_browser_url(); !url.empty())
        SDL_OpenURL(url.c_str());
    if (!game_running)
        StorePumpInstall();
    StoreStartQueuedInstall(locked || game_running || store->writing);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.F);
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, {10.F, 8.F});
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, {.5F, .5F});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {10.F, 14.F});
    ImGui::PushStyleColor(ImGuiCol_FrameBg, PaddockCol(0x102F43));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, PaddockCol(0x1C4C66));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, PaddockCol(0x205774));
    ImGui::PushStyleColor(ImGuiCol_Border, PaddockCol(0x496579));
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, PaddockCol(0xFFC15A));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.F, 0.F});
    DrawLibraryPageHeader(width, *store);
    ImGui::PopStyleVar();
    const auto active = std::count_if(store->downloads.begin(), store->downloads.end(), StoreTransferActive);
    const auto manager = dkr::store::installations().view();
    const int current = g_mod_store.page == 0                                                     ? 0
                        : g_mod_store.page == 4 || g_mod_store.page == 5 || g_mod_store.page == 6 ? 1
                        : g_mod_store.page == 2                                                   ? 2
                        : g_mod_store.page == 1                                                   ? 3
                        : g_mod_store.page == 3                                                   ? 4
                                                                                                  : 5;
    std::vector<std::string> tabs{"Browse", "Installed", "Downloads (" + std::to_string(active) + ")", "Requests",
                                  store->user.is_null() ? "Sign in" : "Account"};
    if (dkr::store::staff(store->user))
        tabs.push_back("Manage library");
    const int chosen = StoreTabLine(tabs, current, width, "store-pages", true);
    if (g_mod_store.page != 0) {
        StoreNote(dkr::localisation::source(dkr::store::LegacyRomInstallNotice), width, false);
        PaddockGap(8.F);
    }
    if (chosen != current)
        StoreNavigate([chosen] {
            const int pages[] = {0, 4, 2, 1, 3, 7};
            g_mod_store.page = pages[chosen];
            if (chosen == 5)
                g_mod_store.staff_tab = -1;
            if (chosen != 5)
                g_mod_store.picker_upload = false;
        });
    if (g_mod_store.page == 5 || g_mod_store.page == 6) {
        g_mod_store.installed_section = g_mod_store.page == 5 ? 1 : 2;
        g_mod_store.page = 4;
    }
    if (g_mod_store.page == 4)
        g_mod_store.installed_section =
            StoreTabLine({"Installed mods", "Updates (" + std::to_string(manager->updates.size()) + ")", "Duplicates"},
                         g_mod_store.installed_section, width, "installed-sections");
    const bool browsing = g_mod_store.page == 0 && !g_mod_store.detail && !StoreItems(*store).empty();
    const bool banner = browsing && width >= 760.F && ImGui::GetContentRegionAvail().y >= 515.F;
    if (g_mod_store.page == 0) {
        if (!g_mod_store.detail) {
            if (banner) {
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.F, 0.F});
                DrawLauncherFeatured(width, game_running, true, true);
                ImGui::PopStyleVar();
            }
            StoreBrowseTabs(width, *store);
        } else if (StoreFind(StoreItems(*store), g_mod_store.selected))
            g_mod_store.detail_tab = StoreTabLine({"Overview", "Reviews", "Install help", "Releases", "Comments"},
                                                  g_mod_store.detail_tab, width, "mod-details");
    } else if (g_mod_store.page == 1 && !store->user.is_null() && !g_mod_store.request_picker) {
        g_mod_store.request_page =
            StoreTabLine({"Request a mod", "My requests"}, g_mod_store.request_page, width, "request-pages");
    } else if (g_mod_store.page == 2) {
        g_mod_store.download_section = StoreTabLine({"In progress", "Needs attention", "History"},
                                                    g_mod_store.download_section, width, "download-sections");
    } else if (g_mod_store.page == 3 && !store->user.is_null()) {
        g_mod_store.account_page =
            StoreTabLine({"Profile", "My reviews"}, g_mod_store.account_page, width, "account-tabs");
    } else if (g_mod_store.page >= 7) {
        StoreManagementTabs(width, *store);
    }
    const int pane = g_mod_store.page >= 7 ? g_mod_store.staff_tab + 1 : g_mod_store.installed_section;
    PageScrollBody store_body("##store-items", g_mod_store.page * 8 + pane, width);
    if (browsing && !banner) {
        static bool show_featured = false;
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.F, 0.F});
        PaddockDisclosure spotlight("##store-spotlight",
                                    store->cached ? "Community spotlight · Offline catalogue" : "Community spotlight",
                                    show_featured, width);
        if (spotlight.Open())
            DrawLauncherFeatured(spotlight.Inner(), game_running, true);
        spotlight.End();
        ImGui::PopStyleVar();
    } else if (!browsing && !g_mod_store.detail && store->cached && !store->loading) {
        StoreNote("Showing the saved library. Refresh to try connecting again.", width);
    }
    if (g_mod_store.last_error != store->error || g_mod_store.last_status != store->status) {
        if (!store->error.empty() && g_mod_store.message_page.empty())
            g_mod_store.message_page = std::to_string(g_mod_store.page);
        g_mod_store.last_error = store->error;
        g_mod_store.last_status = store->status;
    }
    if (!store->error.empty() && g_mod_store.message_page == std::to_string(g_mod_store.page)) {
        if ((browsing || g_mod_store.detail) && store->cached) {
            static bool show_error = false;
            PaddockDisclosure error("##catalogue-error", "Offline catalogue · Refresh to reconnect", show_error, width);
            if (error.Open())
                StoreMessage("Couldn't complete that action", store->error, error.Inner());
            error.End();
        } else
            StoreMessage("Couldn't complete that action", store->error, width);
    } else if (!store->status.empty() && g_mod_store.message_page == std::to_string(g_mod_store.page) &&
               (store->status == "Your change was saved." || store->status.starts_with("Library account deleted"))) {
        StoreNote(dkr::localisation::source(store->status), width, false);
        if (StoreButton("Dismiss message"))
            service.clear_messages();
    }
    if (!manager->ready && !manager->busy) {
        StoreNotice("Installation recovery needs attention",
                    manager->error.empty() ? "Finish recovery before changing mods or starting a game."
                                           : manager->error,
                    width, true);
        if (!manager->error.empty() && StoreButton("Copy recovery error"))
            SDL_SetClipboardText(manager->error.c_str());
        if (StoreButton("Retry recovery", 0, true))
            dkr::store::installations().retry_recovery();
    }
    if (manager->busy && g_mod_store.page != 2) {
        StoreNote(manager->stage, width);
        ImGui::ProgressBar(manager->progress, {width, 10.F}, "");
        if (StoreButton("View installation")) {
            g_mod_store.page = 2;
            g_mod_store.download_section = 0;
        }
    }
    const auto attention = std::count_if(store->downloads.begin(), store->downloads.end(), [](const auto& job) {
        return job.state == "Failed" || job.state == "Install failed";
    });
    if (attention && g_mod_store.page != 2) {
        if (StoreButton(std::to_string(attention) + " download(s) need attention")) {
            g_mod_store.page = 2;
            g_mod_store.download_section = 1;
        }
    }
    StoreBeginBodyNavigation();
    if (g_mod_store.page == 0)
        StoreBrowser(width, *store);
    else if (g_mod_store.page == 1)
        StoreRequestForm(width, *store);
    else if (g_mod_store.page == 2)
        StoreDownloads(width, locked, *store);
    else if (g_mod_store.page == 3)
        StoreAccount(width, *store);
    else if (g_mod_store.page == 4) {
        if (g_mod_store.installed_section == 0)
            StoreInstalledPage(width, *store, locked);
        else if (g_mod_store.installed_section == 1)
            StoreUpdatesPage(width, *store, locked);
        else
            StoreDuplicatesPage(width, *store, locked);
    } else
        StoreManagement(width, *store);
    StoreEndBodyNavigation();
    if (browsing) {
        StoreNote(dkr::localisation::source(dkr::store::LegacyRomInstallNotice), width);
    }
    store_body.finish();
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(4);
}
