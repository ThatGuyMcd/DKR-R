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
