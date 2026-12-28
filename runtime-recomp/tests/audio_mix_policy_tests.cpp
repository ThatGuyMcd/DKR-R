#include "audio_mix_policy.hpp"
#include "voice_ducking.hpp"

#include <cassert>
#include <cstdio>

int main() {
    using namespace dkr::runtime::audio;
    static_assert(online_prime_frames(32000, 3, 512) == 3200);
    static_assert(online_prime_frames(48000, 9, 512) == 8000);
    static_assert(online_prime_frames(22050, 3, 512) == 2192);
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
