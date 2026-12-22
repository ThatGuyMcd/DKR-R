#include "custom_music_final_lap.hpp"
#include "custom_music_policy.hpp"
#include "custom_music_stretch.hpp"

#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <string>
#include <vector>

using namespace dkr::runtime::custom_music;

namespace {

bool near(double a, double b, double tolerance = 1e-4) {
    return std::fabs(a - b) <= tolerance;
}

void test_final_mix() {
    constexpr std::uint32_t kRate = 44100U;
    FinalCue cue = FinalCue::WaitForClear;
    assert(!observe_final_lap(cue, true, true) && cue == FinalCue::WaitForClear);
    assert(!observe_final_lap(cue, false, false) && cue == FinalCue::Armed);
    assert(!observe_final_lap(cue, true, false) && cue == FinalCue::Missed);
    assert(!observe_final_lap(cue, true, true) && cue == FinalCue::Missed);
    assert(observe_final_lap(cue, false, true) && cue == FinalCue::Armed);
    assert(!observe_final_lap(cue, true, true) && cue == FinalCue::Fast);
    assert(!observe_final_lap(cue, true, true) && cue == FinalCue::Fast);
    assert(observe_final_lap(cue, false, true) && cue == FinalCue::Armed);

    DecodedMusic a, b;
    a.sample_rate = kRate;
    a.frames = 3U * kRate;
    a.samples.resize(a.frames * 2U);
    for (std::size_t i = 0; i < a.frames; ++i) {
        const double t = static_cast<double>(i) / kRate;
        const auto x = static_cast<std::int16_t>(std::lround(12000.0 * std::sin(880.0 * std::numbers::pi * t)));
        a.samples[2 * i] = x;
        const double pulse = std::max(0.0, 1.0 - std::fmod(t, 0.5) / 0.035);
        const auto y = std::lround(15000.0 * pulse * std::sin(360.0 * std::numbers::pi * t));
        a.samples[2 * i + 1] = static_cast<std::int16_t>(y);
    }
    std::atomic<bool> cancel{false};
    std::string error;
    assert(prepare_final_lap(a, b, cancel, error));
    assert(b.frames == 118125 && b.sample_rate == kRate);
    const LoopRange loop{4410.0, 127890.0};
    const auto bounds = fast_bounds(loop);
    assert(bounds.start == 3938.0 && bounds.end == 114188.0);
    assert(fast_cursor(loop.start / 2, loop, bounds) == bounds.start / 2);
    assert(fast_cursor(loop.start, loop, bounds) == bounds.start);
    assert(fast_cursor((loop.start + loop.end) / 2, loop, bounds) == (bounds.start + bounds.end) / 2);
    assert(!anchor_loop(a, b, {7.0, 8.0}));
    assert(anchor_loop(a, b, loop));
    for (std::size_t ch = 0; ch < 2; ++ch) {
        assert(b.samples[2 * std::size_t(bounds.start) + ch] == a.samples[2 * std::size_t(loop.start) + ch]);
        assert(b.samples[2 * std::size_t(bounds.end) - 2 + ch] == a.samples[2 * std::size_t(loop.end) - 2 + ch]);
    }

    for (const unsigned rate : {44100U, 48000U}) {
        for (const double at : {2205.25, 45123.5, loop.end - 63.5}) {
            double src = at;
            FinalMix mixer;
            std::vector<float> heard(2048U, 51.0F);
            mixer.add(a, b, loop, src, 1, 1, heard.data(), 73, rate);
            assert(mixer.started && mixer.elapsed < FinalMix::fade);
            mixer.add(a, b, loop, src, 1, 1, heard.data() + 146, 951, rate);
            assert(mixer.elapsed == FinalMix::fade);
            const double step = double(kRate) / rate;
            const double expected = advance(fast_cursor(at, loop, bounds), 1024 * step, bounds);
            assert(std::abs(mixer.position - expected) < 1e-5);
            double ref = advance(fast_cursor(at, loop, bounds), 512 * step, bounds);
            std::vector<float> tail(1024U, 51.0F);
            render(b.samples.data(), b.frames, bounds, ref, step, 1, 1, tail.data(), 512);
            for (std::size_t i = 0; i < tail.size(); ++i)
                assert(std::abs(heard[1024 + i] - tail[i]) < 0.05F);
        }
    }
    // Confirm the held pitch over one second of interior PCM.
    int rises = 0;
    for (std::size_t i = kRate; i < kRate * 2U; ++i)
        if (b.samples[2 * i - 2] <= 0 && b.samples[2 * i] > 0)
            ++rises;
    assert(std::abs(rises - 440) <= 1);
    // The other channel has a short attack each half second. Prove its
    // spacing changes independently of the sustained pitch.
    int attacks = 0;
    int previous = -1;
    for (std::size_t i = 1; i < b.frames; ++i) {
        if (std::abs(b.samples[i * 2 + 1]) < 6000 || int(i) - previous < int(kRate / 5))
            continue;
        ++attacks;
        assert(std::abs(double(i) / kRate - attacks * 0.5 / 1.12) < 0.025);
        previous = static_cast<int>(i);
    }
    assert(attacks == 5);
    cancel = true;
    DecodedMusic untouched;
    assert(!prepare_final_lap(a, untouched, cancel, error));
    assert(error == "cancelled" && untouched.samples.empty());
    cancel = false;
    DecodedMusic oversized;
    oversized.frames = 128U * 1024U * 1024U / (2U * sizeof(std::int16_t)) + 1;
    assert(!prepare_final_lap(oversized, untouched, cancel, error));
    assert(error.find("too long") != std::string::npos && untouched.samples.empty());
    std::printf("[test][final-lap] %d Hz, %.4fx, %d attacks, %zu bytes of extra PCM\n", rises,
                double(a.frames) / double(b.frames), attacks, b.samples.size() * sizeof(std::int16_t));
}

} // namespace

int main() {
    test_final_mix();
    // Loop ranges: 0 means the end of the file; a range the scan would refuse
    // degrades to looping the whole file rather than reading out of bounds.
    LoopRange loop = loop_range(1000U, 100U, 0U);
    assert(near(loop.start, 100.0) && near(loop.end, 1000.0));
    loop = loop_range(1000U, 100U, 400U);
    assert(near(loop.start, 100.0) && near(loop.end, 400.0));
    loop = loop_range(1000U, 900U, 400U);
    assert(near(loop.start, 0.0) && near(loop.end, 400.0));
    loop = loop_range(1000U, 0U, 5000U);
    assert(near(loop.end, 1000.0));

    // Game gain: base * slider * fade, with the song's base divided back out.
    assert(near(game_gain(127 * 256, 127U), 1.0));
    assert(near(game_gain(110 * 256, 110U), 1.0));         // another base, same 100%
    assert(near(game_gain(127 * 128, 127U), 0.5));         // slider at half
    assert(near(game_gain((127 * 256) >> 2, 127U), 0.25)); // pause menu
    assert(game_gain(0, 127U) == 0.0F && game_gain(-5, 127U) == 0.0F);
    assert(game_gain(1000, 0U) == 0.0F);
    assert(near(game_gain(127 * 256 * 2, 127U), 1.0)); // never above full

    // Tempo: the final lap's 1.12, only when asked for, and bounded.
    assert(near(tempo_ratio(112, 100, true), 1.12));
    assert(near(tempo_ratio(112, 100, false), 1.0));
    assert(near(tempo_ratio(-1, 100, true), 1.0));
    assert(near(tempo_ratio(100, 0, true), 1.0));
    assert(near(tempo_ratio(1000, 100, true), 2.0));
    assert(near(tempo_ratio(10, 100, true), 0.5));

    // Advancing wraps at the loop end back to the loop start, several times if
    // a step is long, and the intro before the loop is never revisited.
    loop = loop_range(100U, 20U, 80U);
    assert(near(advance(10.0, 5.0, loop), 15.0));
    assert(near(advance(79.0, 2.0, loop), 21.0));
    assert(near(advance(79.0, 122.0, loop), 21.0)); // 2 + two whole loops

    // Rendering: a ramp 0..99 in both channels, read at half speed, adds the
    // interpolated value with the gain ramping across the block.
    std::vector<std::int16_t> pcm;
    for (int i = 0; i < 100; ++i) {
        pcm.push_back(static_cast<std::int16_t>(i * 100));
        pcm.push_back(static_cast<std::int16_t>(-i * 100));
    }
    double position = 0.0;
    loop = loop_range(100U, 0U, 0U);
    {
        std::vector<float> fresh(8U, 0.0F);
        position = 10.0;
        render(pcm.data(), 100U, loop, position, 0.5, 1.0F, 1.0F, fresh.data(), 4U);
        assert(near(fresh[0], 1000.0, 1e-2) && near(fresh[1], -1000.0, 1e-2));
        assert(near(fresh[2], 1050.0, 1e-2) && near(fresh[3], -1050.0, 1e-2));
        assert(near(fresh[6], 1150.0, 1e-2));
        assert(near(position, 12.0));
    }

    // Across the seam the frame after the loop's last is the loop's first.
    {
        std::vector<float> seam(4U, 0.0F);
        loop = loop_range(100U, 20U, 80U);
        position = 79.5;
        render(pcm.data(), 100U, loop, position, 1.0, 1.0F, 1.0F, seam.data(), 2U);
        assert(near(seam[0], (7900.0 + 2000.0) / 2.0, 1e-1)); // 79 blended into 20
        assert(near(seam[2], 2050.0, 1e-1));                  // wrapped to 20.5
    }

    // The gain ramps linearly to its target over the block.
    {
        std::vector<std::int16_t> flat(200U, 1000);
        std::vector<float> ramp(8U, 0.0F);
        loop = loop_range(100U, 0U, 0U);
        position = 0.0;
        render(flat.data(), 100U, loop, position, 1.0, 0.0F, 1.0F, ramp.data(), 4U);
        assert(near(ramp[0], 250.0, 1e-2) && near(ramp[6], 1000.0, 1e-2));
    }

    // A one-shot ends without replaying the start of the song.
    {
        std::vector<float> one_shot(8U, 0.0F);
        position = 98;
        render(pcm.data(), 100U, loop, position, 1.0, 1.0F, 1.0F, one_shot.data(), 4U, false);
        assert(near(one_shot[0], 9800.0) && near(one_shot[2], 9900.0));
        assert(one_shot[4] == 0.0F && one_shot[6] == 0.0F && position == 100);
    }

    // Nothing to read renders nothing.
    {
        std::vector<float> none(4U, 0.0F);
        position = 0.0;
        render(nullptr, 0U, loop, position, 1.0, 1.0F, 1.0F, none.data(), 2U);
        assert(none[0] == 0.0F && none[3] == 0.0F);
    }

    std::printf("[test][custom-music-policy] PASS\n");
    return 0;
}
