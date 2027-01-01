#include "audio/audio_mix_policy.hpp"
#include "audio/online_audio_clock.hpp"
#include "audio/voice_ducking.hpp"

#include <cassert>
#include <cstdio>

// Real 30 Hz block quantisation against an independent, chunked SDL clock.
// At 2% mismatch an open-loop queue accumulates 3.6 seconds in this test.
static void check_clock(unsigned rate, unsigned speed, bool changing = false) {
    using namespace dkr::runtime::audio;
    OnlineAudioClock clock;
    constexpr unsigned callback = 512;
    const auto prime = online_prime_frames(rate, 3, callback);
    std::size_t queue = prime;
    std::int64_t correction = 0;
    std::uint64_t drain = 0;
    unsigned remainder = 0;
    std::vector<std::int16_t> pcm;
    std::int64_t expected = 0;
    for (unsigned tick = 0; tick < 30 * 180; ++tick) {
        // Change direction repeatedly with the same device and queue. Check each
        // interval so opposite errors cannot cancel and hide a drifting clock.
        if (changing) {
            constexpr unsigned speeds[] = {98, 102, 100};
            speed = speeds[(tick / (30 * 15)) % 3];
        }
        expected += std::int64_t(rate) * (100 - int(speed));
        drain += rate * speed;
        while (drain >= callback * 3000U) {
            drain -= callback * 3000U;
            assert(queue > callback);
            queue -= callback;
        }
        remainder += rate;
        const unsigned frames = remainder / 480 * 16;
        remainder %= 480;
        pcm.resize(frames * 2);
        for (unsigned i = 0; i < frames; ++i) {
            pcm[2 * i] = std::int16_t(int(i % 100) * 300 - 15000);
            pcm[2 * i + 1] = -pcm[2 * i];
        }
        const auto first = pcm.front(), last = pcm.back();
        const auto change = clock.align(pcm, queue, rate, prime, callback);
        assert(int(pcm.size()) == (int(frames) - change) * 2);
        assert(pcm.front() == first && pcm.back() == last);
        if (change)
            for (std::size_t i = 0; i < pcm.size(); i += 2)
                assert(pcm[i] == -pcm[i + 1]);
        assert(!stale_online_audio(queue, rate, 3, callback));
        correction += change;
        queue += pcm.size() / 2;
        assert(queue < prime + rate / 10);
        if ((tick + 1) % (30 * 15) == 0)
            assert(std::abs(double(correction) - double(expected) / 3000.0) < rate * 0.08);
    }
}
int main() {
    for (unsigned rate : {22050U, 32000U, 48000U})
        for (unsigned speed : {98U, 100U, 102U})
            check_clock(rate, speed);
    for (unsigned rate : {21600U, 22050U, 32000U, 48000U})
        check_clock(rate, 100, true);
    using namespace dkr::runtime::audio;
    {
        OnlineAudioClock clock;
        unsigned blocks = 5;
        for (unsigned frame = 1; frame <= 270; ++frame) {
            blocks = clock.settle(blocks, 48000, 1600);
            assert(blocks == (frame < 90 ? 5U : frame < 180 ? 4U : 3U));
        }
    }
    static_assert(online_prime_frames(32000, 3, 512) == 3200);
    static_assert(online_prime_frames(48000, 9, 512) == 8000);
    static_assert(online_prime_frames(22050, 3, 512) == 2192);
    static_assert(!stale_online_audio(9600, 48000, 3, 512));
    static_assert(stale_online_audio(9601, 48000, 3, 512));
    static_assert(!stale_online_audio(12800, 48000, 5, 512));
    static_assert(!stale_online_audio(8192, 22050, 3, 4096));
    for (unsigned rate : {22050U, 32000U, 48000U}) {
        for (unsigned seconds : {3U, 5U}) {
            std::size_t queue = rate * seconds;
            unsigned resets = 0;
            for (unsigned tick = 0; tick < 9000; ++tick) {
                if (stale_online_audio(queue, rate, 3, 512)) {
                    queue = 0;
                    ++resets;
                }
                queue += rate / 30;
                if (queue >= online_prime_frames(rate, 3, 512))
                    queue -= rate / 30;
            }
            assert(resets == 1 && queue < rate / 5);
        }
    }
    for (unsigned hz : {22050U, 32000U, 44100U, 48000U}) {
        AudioRestart restart;
        assert(restart.next() == 1.F);
        restart.recover(hz);
        float prior = 0.F;
        for (unsigned i = 0; i < hz / 250; ++i) {
            const auto gain = restart.next();
            assert(gain > prior && gain <= 1.F);
            prior = gain;
        }
        assert(prior == 1.F && restart.next() == 1.F);
    }
    static_assert(clamp_mix_volume(-1.0F) == 0.0F);
    static_assert(clamp_mix_volume(2.0F) == 1.0F);
    assert(scale_authored_volume(0x12345678U, 1.0F) == 0x12345678U);
    assert(scale_authored_volume(127U, 0.0F) == 0U);
    assert(scale_authored_volume(100U, 0.5F) == 50U);
    assert(scale_authored_volume(255U, 0.5F) == 128U);
    static_assert(advance_mix_volume(1.0F, 0.0F) == 0.92F);
    static_assert(advance_mix_volume(0.0F, 1.0F) == 0.08F);
    static_assert(advance_mix_volume(0.48F, 0.5F) == 0.5F);
    using namespace std::chrono_literals;
    VoiceDucking duck;
    const auto now = VoiceDucking::Clock::time_point(2s);
    std::array<std::int16_t, 240> pcm{};
    duck.observe(pcm, now);
    assert(duck.target(now) == 1.F);
    pcm[4] = 32767;
    assert(!audible_voice(pcm));
    pcm.fill(-2000);
    assert(!audible_voice(pcm));
    for (int i = 0; i < 240; ++i)
        pcm[i] = i % 2 ? 120 : -120;
    assert(!audible_voice(pcm));
    for (int i = 0; i < 240; ++i)
        pcm[i] = i % 2 ? 800 : -800;
    duck.observe(pcm, now);
    assert(std::abs(duck.target(now + 239ms) - .3F) < 1.e-5F);
    assert(duck.target(now + 240ms) == 1.F);
    duck.observe(pcm, now + 200ms);
    assert(duck.target(now + 400ms) < .31F);
    duck.setting = 0;
    assert(duck.target(now) == 1.F);
    duck.clear();
    for (int setting : {1, 2, 3}) {
        duck.setting = setting;
        assert(duck.target(now) == 1.F);
        duck.observe(pcm, now);
        const float goal = 1.F - voice_reduction[setting];
        for (unsigned rate : {32000U, 44100U, 48000U}) {
            DuckRamp ramp;
            for (unsigned i = 0; i < rate * 18 / 1000; ++i) {
                ramp.begin(duck.target(now), rate);
                const auto before = ramp.gain;
                const auto after = ramp.next();
                assert(after <= before && after >= goal);
            }
            assert(ramp.gain == goal);
            ramp.begin(duck.target(now + 250ms), rate);
            for (unsigned i = 0; i < rate * 350 / 1000; ++i) {
                const auto before = ramp.gain;
                const auto after = ramp.next();
                assert(after >= before && after <= 1.F);
            }
            assert(ramp.gain == 1.F);
        }
        duck.clear();
    }
    std::puts("[test][audio-mix-policy] PASS");
    return 0;
}
