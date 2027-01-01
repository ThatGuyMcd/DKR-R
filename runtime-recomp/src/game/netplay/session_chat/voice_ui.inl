// Keep voice capture separate from both the game's audio and replay output.
// The launcher and overlay run this on the UI thread. No device work occurs on
// the transport owner or rollback thread.
// SDL2 opens capture devices by name. Never silently substitute a different
// microphone when a saved device disappears or its name is ambiguous.
std::vector<std::string> VoiceInputNames() {
    std::vector<std::string> names;
    const int count = SDL_GetNumAudioDevices(1);
    for (int i = 0; i < count; ++i) {
        const char* name = SDL_GetAudioDeviceName(i, 1);
        if (name && *name && !std::strpbrk(name, "\r\n"))
            names.emplace_back(name);
    }
    return names;
}

SDL_AudioDeviceID OpenVoiceMicrophone(SDL_AudioCallback callback = nullptr, void* user = nullptr) {
    const auto& name = g_voice_input_device;
    if (!name.empty()) {
        const auto names = VoiceInputNames();
        if (std::count(names.begin(), names.end(), name) != 1)
            return 0;
    }
    SDL_AudioSpec spec{};
    spec.freq = dkr::voice::Rate;
    spec.channels = 1;
    spec.samples = 128;
    spec.format = AUDIO_S16SYS;
    spec.callback = callback;
    spec.userdata = user;
    const auto id = SDL_OpenAudioDevice(name.empty() ? nullptr : name.c_str(), 1, &spec, nullptr, 0);
    if (id)
        SDL_PauseAudioDevice(id, 0);
    return id;
}

// This handle is never used by the voice sender. Discard each buffer in
// the capture callback and pass only the peak level to the launcher.
struct VoiceInputTest {
    SDL_AudioDeviceID device = 0;
    std::atomic<int> peak{0};
    dkr::voice::Time deadline{}, last{};
    float level = 0;
    bool shown = false, detected = false;
    const char* result = "";

    static void SDLCALL measure(void* userdata, Uint8* data, int size) {
        auto& test = *static_cast<VoiceInputTest*>(userdata);
        int high = 0;
        for (int i = 0; i + 1 < size; i += 2) {
            std::int16_t sample;
            std::memcpy(&sample, data + i, sizeof(sample));
            high = std::max(high, std::abs(int(sample)));
        }
        int previous = test.peak.load(std::memory_order_relaxed);
        while (high > previous && !test.peak.compare_exchange_weak(previous, high, std::memory_order_relaxed)) {
        }
    }
    static bool armed(const dkr::voice::View& v) {
        return v.mode != dkr::voice::Off && v.input != dkr::voice::Listen;
    }
    void stop(const char* message = "") {
        if (device)
            SDL_CloseAudioDevice(device);
        device = 0;
        peak.store(0);
        level = 0;
        detected = false;
        result = message;
    }
    void start(const dkr::voice::View& v) {
        stop();
        if (armed(v) || !SDL_GetKeyboardFocus())
            return;
        device = OpenVoiceMicrophone(measure, this);
        if (!device) {
            result = "Could not open this microphone. Check device access or select another input.";
            return;
        }
        last = dkr::voice::Clock::now();
        deadline = last + std::chrono::seconds(10);
    }
    void finish_frame(dkr::voice::Time now, const dkr::voice::View& v) {
        const bool visible = std::exchange(shown, false);
        if (!device)
            return;
        if (!visible || armed(v) || !SDL_GetKeyboardFocus()) {
            stop();
            return;
        }
        if (SDL_GetAudioDeviceStatus(device) != SDL_AUDIO_PLAYING) {
            stop("Microphone disconnected. Refresh the device list to try again.");
            return;
        }
        const int high = peak.exchange(0);
        detected |= high >= 256;
        const float elapsed = std::chrono::duration<float>(now - last).count();
        last = now;
        // Show -60 dBFS to full scale so quiet speech is still visible.
        const float value = 1.F + std::log10(std::max(high, 1) / 32768.F) / 3.F;
        level = std::max(std::clamp(value, 0.F, 1.F), level - elapsed * 1.8F);
        if (now >= deadline)
            stop(detected ? "Test complete. Input detected."
                          : "No clear signal. Check mute or choose another microphone.");
    }
};
VoiceInputTest g_voice_test;
struct SessionVoiceUi {
    SDL_AudioDeviceID microphone = 0, speaker = 0;
    dkr::voice::Id cookie = 0;
    int key = SDL_SCANCODE_V, pad = SDL_CONTROLLER_BUTTON_LEFTSTICK;
    bool capture_key = false, capture_pad = false, waiting_release = false;
    std::string notice;

    static void release(SDL_AudioDeviceID& id) {
        if (id) {
            SDL_ClearQueuedAudio(id);
            SDL_CloseAudioDevice(id);
            id = 0;
        }
    }
    void close() {
        release(microphone);
        release(speaker);
        dkr::runtime::audio::voice_ducking.clear();
    }
    static SDL_AudioDeviceID device(bool record) {
        if (record)
            return OpenVoiceMicrophone();
        SDL_AudioSpec spec{};
        spec.freq = dkr::voice::Rate;
        spec.channels = 1;
        spec.samples = 128;
        spec.format = AUDIO_S16SYS;
        SDL_AudioDeviceID id = SDL_OpenAudioDevice(nullptr, 0, &spec, nullptr, 0);
        if (id)
            SDL_PauseAudioDevice(id, 0);
        return id;
    }
    bool pressed() {
        const auto* keys = SDL_GetKeyboardState(nullptr);
        bool held = keys && keys[key];
        if (capture_key && keys) {
            for (int i = 4; i < SDL_NUM_SCANCODES; ++i) {
                if (!keys[i])
                    continue;
                if (i != SDL_SCANCODE_ESCAPE && SDL_GetScancodeName(SDL_Scancode(i))[0])
                    key = i;
                capture_key = false;
                waiting_release = true;
                break;
            }
        }
        for (int i = 0; i < SDL_NumJoysticks(); ++i) {
            auto* controller = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
            if (!controller)
                continue;
            held |= SDL_GameControllerGetButton(controller, SDL_GameControllerButton(pad)) != 0;
            if (capture_pad) {
                for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b) {
                    if (SDL_GameControllerGetButton(controller, SDL_GameControllerButton(b))) {
                        pad = b;
                        capture_pad = false;
                        waiting_release = true;
                        break;
                    }
                }
            }
        }
        if (waiting_release && !held)
            waiting_release = false;
        return held && !capture_key && !capture_pad && !waiting_release && !dkr::chat::typing.load();
    }
    void tick() {
        namespace voice = dkr::voice;
        const auto now = voice::Clock::now();
        const auto v = voice::room.view(now);
        g_voice_test.finish_frame(now, v);
        const bool changed = cookie != v.cookie;
        cookie = v.cookie;
        auto disable = [&](const char* reason) {
            close();
            voice::room.settings(cookie, voice::Off, voice::Listen, v.volume, v.muted);
            notice = reason;
        };
        if (v.mode && !SDL_GetKeyboardFocus()) {
            disable("Voice off after focus loss. Choose a mode to rejoin.");
            return;
        }
        if (!v.mode) {
            close();
            return;
        }
        // Check the original devices before touching queues or resuming. An
        // unplug during a loading screen must not select another microphone.
        if ((microphone && SDL_GetAudioDeviceStatus(microphone) == SDL_AUDIO_STOPPED) ||
            (speaker && SDL_GetAudioDeviceStatus(speaker) == SDL_AUDIO_STOPPED)) {
            disable("Voice device disconnected. Reconnect it and choose a mode.");
            return;
        }
        if (changed) {
            dkr::runtime::audio::voice_ducking.clear();
            waiting_release = v.input == voice::Hold;
            if (speaker)
                SDL_ClearQueuedAudio(speaker);
            if (microphone) {
                SDL_PauseAudioDevice(microphone, 1);
                SDL_ClearQueuedAudio(microphone);
            }
        }
        if (!v.racing) {
            dkr::runtime::audio::voice_ducking.clear();
            release(speaker);
            if (v.input != voice::Open)
                release(microphone);
            else if (microphone && SDL_GetAudioDeviceStatus(microphone) == SDL_AUDIO_PLAYING) {
                SDL_PauseAudioDevice(microphone, 1);
                SDL_ClearQueuedAudio(microphone);
            }
            waiting_release = v.input == voice::Hold;
            return;
        }
        const bool hold = (capture_pad || capture_key || v.input == voice::Hold) && pressed();
        if (!speaker) {
            speaker = device(false);
            if (!speaker) {
                disable("Voice output unavailable. The race can continue.");
                return;
            }
        }
        voice::room.push(cookie, hold, now);
        if (v.input == voice::Open || (v.input == voice::Hold && hold)) {
            if (!microphone) {
                microphone = device(true);
                if (!microphone) {
                    if (!voice::room.settings(cookie, v.mode, voice::Listen, v.volume, v.muted))
                        disable("Microphone unavailable. Choose a mode to rejoin.");
                    notice = "Listening only. Check your microphone in Sound.";
                    return;
                }
            }
            if (SDL_GetAudioDeviceStatus(microphone) == SDL_AUDIO_PAUSED) {
                SDL_ClearQueuedAudio(microphone);
                SDL_PauseAudioDevice(microphone, 0);
            }
            voice::Audio block{};
            if (SDL_GetQueuedAudioSize(microphone) > sizeof(block) * 4)
                SDL_ClearQueuedAudio(microphone);
            for (unsigned i = 0; i < 2 && SDL_GetQueuedAudioSize(microphone) >= sizeof(block); ++i) {
                if (SDL_DequeueAudio(microphone, block.data(), sizeof(block)) == sizeof(block))
                    voice::room.push(cookie, hold, now, &block);
            }
        } else {
            release(microphone);
        }
        // One 30 ms packet per UI frame starves playback at 30 Hz. Refill a bounded
        // two-packet buffer without padding silence or accumulating delayed speech.
        for (unsigned i = 0; i < 2 && SDL_GetQueuedAudioSize(speaker) < sizeof(voice::Audio) * 2; ++i) {
            voice::Audio out{};
            if (!voice::room.mix(cookie, now, out))
                break;
            if (SDL_QueueAudio(speaker, out.data(), sizeof(out)) != 0) {
                disable("Voice output failed. Choose a mode to reconnect.");
                return;
            }
            dkr::runtime::audio::voice_ducking.observe(out, now);
        }
    }
    void apply(const dkr::voice::View& v, int mode, int input, int volume, unsigned muted) {
        namespace voice = dkr::voice;
        const bool reconnect = mode != int(v.mode) || input != int(v.input) || muted != v.muted;
        if (!reconnect && volume == int(v.volume))
            return;
        notice.clear();
        if (reconnect)
            close();
        else if (!volume) {
            if (speaker)
                SDL_ClearQueuedAudio(speaker);
            dkr::runtime::audio::voice_ducking.clear();
        }
        if (!voice::room.settings(v.cookie, mode, input, volume, muted) && input != int(v.input))
            voice::room.settings(v.cookie, voice::Off, voice::Listen, v.volume, muted);
    }
    void lobby(float width) {
        namespace voice = dkr::voice;
        const auto v = voice::room.view(voice::Clock::now());
        if (v.local >= voice::Seats)
            return;
        ImGui::PushID("race-voice");
        PaddockGap(12.F);
        DrawOlCard(width, SessionChatPanelLook(), [&](float inner) {
            OlParagraph("RACE VOICE", 18.F, kOlCream, inner, true);
            int mode = int(v.mode), input = int(v.input), volume = int(v.volume);
            unsigned muted = v.muted;
            PaddockGap(8.F);
            if (OlSelect("voice-mode", nullptr, &mode, {"Off", "Race chat", "Proximity"}, inner))
                input = voice::Listen;
            PaddockGap(6.F);
            const char* hint = mode == voice::Off ? "Drivers only. Voice works in the lobby, races and hubs."
                               : mode == voice::Nearby
                                   ? "All listening drivers hear you in the lobby. Distance matters in game."
                                   : "Talk to listening drivers in the lobby and in game.";
            OlParagraph(hint, 13.F, kOlSoft, inner);
            if (mode) {
                PaddockGap(12.F);
                OlSelect("voice-mic", "Microphone", &input, {"Listen only", "Push to talk", "Open microphone"}, inner);
                OlParagraph(v.transmitting ? "MIC LIVE"
                            : input        ? "Microphone armed"
                                           : "Listen only. Choose a mic mode to speak.",
                            13.F, v.transmitting ? kOlAmber : kOlSoft, inner);
                if (input == voice::Hold) {
                    PaddockGap(8.F);
                    const std::string keyboard =
                        capture_key ? "Press a key" : std::string("Key  ") + SDL_GetScancodeName(SDL_Scancode(key));
                    if (OlButton(keyboard.c_str(), OlTone::Plain, inner)) {
                        capture_key = true;
                        capture_pad = false;
                    }
                    PaddockGap(6.F);
                    const char* button = SDL_GameControllerGetStringForButton(SDL_GameControllerButton(pad));
                    const std::string gamepad =
                        capture_pad ? "Press a button" : std::string("Gamepad  ") + (button ? button : "Unbound");
                    if (OlButton(gamepad.c_str(), OlTone::Plain, inner)) {
                        capture_pad = true;
                        capture_key = false;
                    }
                }
                PaddockGap(8.F);
                OlParagraph("Voice is not recorded in replays.", 13.F, kOlSoft, inner);
                PaddockGap(12.F);
                OlRange("voice-volume", "Voice volume (%)", &volume, 0, 100, inner);
                for (unsigned i = 0; i < voice::Seats; ++i) {
                    if (i == v.local || !(v.present & (1U << i)))
                        continue;
                    bool mute = (muted & (1U << i)) != 0;
                    const std::string label = "Mute P" + std::to_string(i + 1);
                    ImGui::PushID(int(i));
                    if (OlSwitchRow("##mute", label.c_str(), v.speaking & (1U << i) ? "Speaking" : "", &mute, inner,
                                    true))
                        muted ^= 1U << i;
                    ImGui::PopID();
                }
            }
            apply(v, mode, input, volume, muted);
            if (!notice.empty()) {
                PaddockGap(8.F);
                OlParagraph(notice, 13.F, kOlAmber, inner);
            }
        });
        ImGui::PopID();
    }
    void controls() {
        namespace voice = dkr::voice;
        auto v = voice::room.view(voice::Clock::now());
        if (v.local >= voice::Seats)
            return;
        ImGui::PushID("race-voice");
        ImGui::TextUnformatted("Race voice");
        ImGui::TextWrapped(
            "Only drivers who opt in can listen. Both modes cover the whole lobby. In races and hubs, Proximity fades with distance for both drivers.");
        int mode = int(v.mode), input = int(v.input), volume = int(v.volume);
        unsigned mute_mask = v.muted;
        ImGui::SetNextItemWidth(-1);
        if (ImGui::Combo("##voice-mode", &mode, "Off\0Race chat\0Proximity\0"))
            input = voice::Listen;
        if (mode) {
            ImGui::TextWrapped("Choose who can hear your microphone before speaking. Audio is separate from replays.");
            ImGui::SetNextItemWidth(-1);
            ImGui::Combo("##voice-mic", &input, "Listen only\0Push to talk\0Open microphone\0");
            if (input == voice::Hold) {
                if (ImGui::Button(capture_key ? "Press a key" : SDL_GetScancodeName(SDL_Scancode(key)))) {
                    capture_key = true;
                    capture_pad = false;
                }
                ImGui::SameLine();
                if (ImGui::Button(capture_pad ? "Press a button"
                                              : SDL_GameControllerGetStringForButton(SDL_GameControllerButton(pad)))) {
                    capture_pad = true;
                    capture_key = false;
                }
            }
            ImGui::TextUnformatted("Voice volume");
            ImGui::SetNextItemWidth(-1);
            ImGui::SliderInt("##voice-volume", &volume, 0, 100, "%d%%");
            for (unsigned i = 0; i < voice::Seats; ++i) {
                if (i == v.local || !(v.present & (1U << i)))
                    continue;
                bool muted = (mute_mask & (1U << i)) != 0;
                std::string label = "Mute P" + std::to_string(i + 1);
                if (v.speaking & (1U << i))
                    label += "  Speaking";
                if (ImGui::Checkbox(label.c_str(), &muted))
                    mute_mask ^= 1U << i;
            }
        }
        apply(v, mode, input, volume, mute_mask);
        if (!notice.empty())
            ImGui::TextWrapped("%s", notice.c_str());
        ImGui::PopID();
    }
    void overlay(bool settings) {
        namespace voice = dkr::voice;
        auto v = voice::room.view(voice::Clock::now());
        if (v.local >= voice::Seats)
            return;
        if (settings) {
            ImGui::SetNextWindowPos({ImGui::GetIO().DisplaySize.x - 22.F, 64.F}, ImGuiCond_FirstUseEver, {1.F, 0.F});
            ImGui::SetNextWindowSize({296.F, 0.F}, ImGuiCond_Always);
            if (ImGui::Begin("Race voice settings", nullptr, ImGuiWindowFlags_NoSavedSettings))
                controls();
            ImGui::End();
        } else if (v.mode && v.racing) {
            ImGui::SetNextWindowPos({ImGui::GetIO().DisplaySize.x * .5F, 12.F}, ImGuiCond_Always, {.5F, 0.F});
            if (ImGui::Begin("##voice-indicator", nullptr,
                             ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
                ImGui::Text("%s  %s", v.mode == voice::Nearby ? "Proximity" : "Race chat",
                            v.transmitting ? "MIC LIVE" : "Listening");
                for (unsigned i = 0; i < voice::Seats; ++i)
                    if (v.speaking & (1U << i)) {
                        ImGui::SameLine();
                        ImGui::Text("P%u", i + 1);
                    }
            }
            ImGui::End();
        }
    }
};
SessionVoiceUi g_session_voice;
