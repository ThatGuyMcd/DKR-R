namespace soundtrack_ui {
namespace music = dkr::runtime::soundtrack;

struct ImportResult {
    std::optional<music::Song> song;
    std::string error;
};

struct PreviewResult {
    std::shared_ptr<const dkr::runtime::custom_music::DecodedMusic> audio;
    unsigned volume = 100;
    std::string error;
};

struct Editor {
    music::Settings settings;
    std::filesystem::path root;
    std::future<ImportResult> importing;
    std::future<PreviewResult> decoding;
    std::string message;
    SDL_AudioDeviceID preview = 0;
    bool loaded = false, dirty = false, confirm_reset = false;
    int location_type = 0, world = 0, import_level = 5, page = 0;
    std::array<int, 3> selected_levels{music::Courses.front().level, music::Hubs.front().level,
                                       music::BossRaces.front().level};
} editor;

void stop_preview() {
    if (editor.preview != 0) {
        SDL_CloseAudioDevice(editor.preview);
        editor.preview = 0;
    }
}

bool busy() {
    return editor.importing.valid() || editor.decoding.valid();
}

void close() {
    stop_preview();
    editor.loaded = false;
    editor.page = 0;
    editor.dirty = false;
    editor.confirm_reset = false;
}

std::filesystem::path pick(bool converter) {
    if (NFD_Init() != NFD_OKAY) {
        editor.message = "The system file picker could not open.";
        return {};
    }
    const nfdfilteritem_t audio[] = {{"Music files", "mp3,wav,ogg,oga,flac,aac,m4a,wma"}};
    nfdu8char_t* selected = nullptr;
    const auto result = NFD_OpenDialogU8(&selected, converter ? nullptr : audio, converter ? 0 : 1, nullptr);
    std::filesystem::path path;
    if (result == NFD_OKAY) {
        path = std::filesystem::u8path(selected);
        NFD_FreePathU8(selected);
    } else if (result == NFD_ERROR) {
        editor.message = NFD_GetError();
    }
    NFD_Quit();
    return path;
}

void play_preview(const PreviewResult& result) {
    if (!result.audio) {
        editor.message = result.error;
        return;
    }
    stop_preview();
    SDL_AudioSpec wanted{};
    wanted.freq = static_cast<int>(result.audio->sample_rate);
    wanted.format = AUDIO_S16SYS;
    wanted.channels = 2;
    wanted.samples = 1024;
    editor.preview = SDL_OpenAudioDevice(nullptr, 0, &wanted, nullptr, 0);
    if (editor.preview == 0) {
        editor.message = "Could not open the audio output for preview.";
        return;
    }
    const auto count = 2 * std::min<std::uint64_t>(result.audio->frames, 20ULL * result.audio->sample_rate);
    std::vector<std::int16_t> samples(static_cast<std::size_t>(count));
    for (std::size_t index = 0; index < samples.size(); ++index) {
        const int scaled = result.audio->samples[index] * static_cast<int>(result.volume) / 100;
        samples[index] = static_cast<std::int16_t>(std::clamp(scaled, -32768, 32767));
    }
    if (SDL_QueueAudio(editor.preview, samples.data(), static_cast<Uint32>(samples.size() * sizeof(samples[0]))) != 0) {
        stop_preview();
        editor.message = "The audio preview could not start.";
        return;
    }
    SDL_PauseAudioDevice(editor.preview, 0);
    editor.message.clear();
}

void poll(bool locked) {
    using namespace std::chrono_literals;
    if (editor.importing.valid() && editor.importing.wait_for(0ms) == std::future_status::ready) {
        auto result = editor.importing.get();
        if (result.song) {
            auto& assignments = editor.settings.assignments(music::playlist_type(editor.import_level));
            auto& songs = assignments[editor.import_level].songs;
            if (songs.size() < music::SongsPerLocation &&
                std::ranges::none_of(songs, [&](const auto& song) { return song.digest == result.song->digest; })) {
                songs.push_back(std::move(*result.song));
                editor.dirty = true;
                editor.message = "Song added. Save Soundtrack Settings to use it in game.";
            } else {
                editor.message = "That song is already assigned or this playlist is full.";
            }
        } else {
            editor.message = std::move(result.error);
        }
    }
    if (editor.decoding.valid() && editor.decoding.wait_for(0ms) == std::future_status::ready) {
        const auto result = editor.decoding.get();
        if (!locked)
            play_preview(result);
    }
    if (editor.preview != 0 && (locked || SDL_GetQueuedAudioSize(editor.preview) == 0))
        stop_preview();
}

void location_changed() {
    stop_preview();
    editor.confirm_reset = false;
    editor.message.clear();
}

void draw(bool locked) {
    if (!editor.loaded) {
        editor.root = music::directory(g_config_directory);
        editor.settings = music::load(editor.root, editor.message);
        editor.loaded = true;
    }
    poll(locked);
    const float width = ImGui::GetContentRegionAvail().x;
    PaddockBox card(width, {16, 14});
    PaddockHeading(editor.page == 2 ? "Formats and originals" : "Soundtrack Settings", 25, 0xFFF0C2, card.Inner());
    if (editor.page != 2)
        PaddockModalText("Choose music for courses, hubs and boss races. Boss Races requires Custom Soundtracks 1.3.");
    ImGui::BeginDisabled(locked || busy());
    if (CodeSectionTabs("soundtrack-sections", editor.page, {"Songs", "Playback", "Formats"}, card.Inner())) {
        stop_preview();
        editor.confirm_reset = false;
    }
    PaddockGap(8);
    if (editor.page != 2) {

        const float select_width = std::min(card.Inner(), 440.0F);
        const int previous_type = editor.location_type;
        PaddockSelect("soundtrack-location", "Location type", &editor.location_type,
                      {"Courses", "Adventure Hubs", "Boss Races"}, select_width);
        if (editor.location_type != previous_type)
            location_changed();

        const auto section = static_cast<std::size_t>(editor.location_type);
        const auto type = static_cast<music::LocationType>(section);
        auto& level = editor.selected_levels[section];
        auto& assignments = editor.settings.assignments(type);
        std::vector<std::string> names;
        std::vector<int> levels;
        int index = 0;
        const auto append = [&](int id, std::string_view name) {
            if (id == level)
                index = static_cast<int>(names.size());
            names.emplace_back(name);
            levels.push_back(id);
        };
        switch (type) {
        case music::LocationType::Course: {
            const std::vector<std::string> worlds(music::Worlds.begin(), music::Worlds.end());
            PaddockSelect("soundtrack-world", "World", &editor.world, worlds, select_width);
            for (const auto& course : music::Courses) {
                if (course.world == static_cast<std::size_t>(editor.world))
                    append(course.level, course.name);
            }
            PaddockSelect("soundtrack-course", "Course", &index, names, select_width);
            break;
        }
        case music::LocationType::Hub:
            for (const auto& hub : music::Hubs)
                append(hub.level, hub.name);
            PaddockSelect("soundtrack-hub", "Hub", &index, names, select_width);
            break;
        case music::LocationType::BossRace:
            for (const auto& race : music::BossRaces)
                append(race.level, race.name);
            PaddockSelect("soundtrack-boss", "Boss race", &index, names, select_width);
            break;
        }
        if (!levels.empty() && levels[static_cast<std::size_t>(index)] != level) {
            level = levels[static_cast<std::size_t>(index)];
            location_changed();
        }
        auto& mix = assignments[level];
        if (mix.songs.empty())
            PaddockModalText(editor.page == 1 ? "Add a song in Songs to adjust playback." : "Original soundtrack");
        if (editor.page == 0) {
            ImGui::BeginDisabled(mix.songs.size() >= music::SongsPerLocation);
            if (PaddockButton("Browse for music", PaddockButtonKind::Primary)) {
                const auto file = pick(false);
                if (!file.empty()) {
                    editor.import_level = level;
                    editor.message = "Importing audio…";
                    editor.importing =
                        std::async(std::launch::async, [root = editor.root, file, tool = editor.settings.converter] {
                            ImportResult result;
                            result.song = music::import(root, file, tool, result.error);
                            return result;
                        });
                }
            }
            ImGui::EndDisabled();
            if (editor.preview != 0) {
                CupNextAction("Stop preview");
                if (PaddockButton("Stop preview", PaddockButtonKind::Plain))
                    stop_preview();
            }
        }
        for (std::size_t row = 0; row < mix.songs.size(); ++row) {
            ImGui::PushID(static_cast<int>(row));
            PaddockGap(8);
            auto& song = mix.songs[row];
            PaddockModalText(song.name);
            if (editor.page == 0) {
                if (PaddockButton("Preview (up to 20s)", PaddockButtonKind::Plain)) {
                    stop_preview();
                    editor.message = "Preparing preview…";
                    editor.decoding = std::async(std::launch::async, [root = editor.root, song] {
                        PreviewResult result;
                        result.volume = song.volume;
                        result.audio = music::decode(root, song, result.error);
                        return result;
                    });
                }
                CupNextAction("Remove song");
                const bool remove = PaddockButton("Remove song", PaddockButtonKind::Link);
                if (row > 0) {
                    CupNextAction("Move up");
                    if (PaddockButton("Move up", PaddockButtonKind::Plain)) {
                        std::swap(mix.songs[row - 1], song);
                        editor.dirty = true;
                    }
                }
                ImGui::PopID();
                if (remove) {
                    stop_preview();
                    mix.songs.erase(mix.songs.begin() + static_cast<std::ptrdiff_t>(row));
                    editor.dirty = true;
                    break;
                }
                continue;
            }
            ImGui::SetNextItemWidth(std::min(card.Inner(), 280.0F));
            int volume = static_cast<int>(song.volume);
            if (ImGui::SliderInt("Volume", &volume, 0, 200, "%d%%")) {
                song.volume = static_cast<unsigned>(volume);
                editor.dirty = true;
            }
            if (mix.loop) {
                float start = song.loop_start_ms / 1000.0F;
                float end = song.loop_end_ms / 1000.0F;
                ImGui::SetNextItemWidth(160);
                if (ImGui::InputFloat("Loop start (seconds)", &start, 0, 0, "%.3f") && std::isfinite(start)) {
                    song.loop_start_ms =
                        static_cast<unsigned>(std::clamp(start * 1000.0F, 0.0F, float(song.duration_ms - 1)));
                    editor.dirty = true;
                }
                ImGui::SetNextItemWidth(160);
                if (ImGui::InputFloat("Loop end (0 = end)", &end, 0, 0, "%.3f") && std::isfinite(end)) {
                    song.loop_end_ms = static_cast<unsigned>(std::clamp(end * 1000.0F, 0.0F, float(song.duration_ms)));
                    editor.dirty = true;
                }
            }
            ImGui::PopID();
        }
        if (!mix.songs.empty()) {
            if (editor.page == 1) {
                editor.dirty |= ImGui::Checkbox("Loop music", &mix.loop);
                if (type == music::LocationType::Course)
                    editor.dirty |= ImGui::Checkbox("Final lap speed-up", &mix.final_lap_speedup);
                if (mix.songs.size() > 1)
                    editor.dirty |= ImGui::Checkbox(type == music::LocationType::Hub ? "Shuffle on each visit"
                                                                                     : "Shuffle songs each race",
                                                    &mix.shuffle);
            }
            if (PaddockButton("Restore original music", PaddockButtonKind::Link)) {
                stop_preview();
                assignments.erase(level);
                editor.dirty = true;
            }
        }
    } else {
        PaddockGap(8);
        PaddockSeparatorText("SUPPORTED FILES", ImGui::GetContentRegionAvail().x);
        PaddockModalText("MP3 and WAV work directly. Choose FFmpeg for OGG, FLAC, AAC, M4A or WMA.");
        if (!editor.settings.converter.empty()) {
            const auto path = editor.settings.converter.u8string();
            ImGui::TextWrapped("%s", reinterpret_cast<const char*>(path.c_str()));
        }
        if (PaddockButton("Choose FFmpeg", PaddockButtonKind::Settings)) {
            if (auto path = pick(true); !path.empty()) {
                auto name = path.filename().string();
                std::ranges::transform(name, name.begin(),
                                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if ((name == "ffmpeg" || name == "ffmpeg.exe") && std::filesystem::is_regular_file(path)) {
                    editor.settings.converter = std::move(path);
                    editor.dirty = true;
                    editor.message = "FFmpeg is set for OGG, FLAC, AAC, M4A and WMA imports.";
                } else {
                    editor.message = "Select the FFmpeg executable (ffmpeg or ffmpeg.exe).";
                }
            }
        }
        PaddockGap(8.F);
        PaddockSeparatorText("ORIGINAL MUSIC", ImGui::GetContentRegionAvail().x);
        if (editor.confirm_reset) {
            PaddockModalText("Restore the original music for all courses, hubs and boss races?");
            if (PaddockButton("Restore all originals", PaddockButtonKind::Destructive)) {
                stop_preview();
                editor.settings.courses.clear();
                editor.settings.hubs.clear();
                editor.settings.bosses.clear();
                editor.confirm_reset = false;
                editor.dirty = true;
            }
            CupNextAction("Keep soundtracks");
            if (PaddockButton("Keep soundtracks", PaddockButtonKind::Plain))
                editor.confirm_reset = false;
        } else if (PaddockButton("Restore all originals", PaddockButtonKind::Link)) {
            editor.confirm_reset = true;
        }
        if (PaddockButton("Back to songs", PaddockButtonKind::Plain)) {
            editor.page = 0;
            editor.confirm_reset = false;
        }
    }
    PaddockGap(8);
    ImGui::BeginDisabled(!editor.dirty);
    if (PaddockButton("Save Soundtrack Settings", PaddockButtonKind::Primary) &&
        music::save(editor.root, editor.settings, editor.message)) {
        music::use_saved_settings(editor.settings);
        editor.dirty = false;
        editor.message = "Soundtrack settings saved.";
    }
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    if (!editor.message.empty())
        PaddockModalText(editor.message);
    card.End(CupCardBackground);
}
} // namespace soundtrack_ui
