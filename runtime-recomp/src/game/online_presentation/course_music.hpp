#pragma once

#include "course_sequence.hpp"
#include "../mods/legacy_mod_format.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <map>
#include <vector>

namespace dkr::runtime::online_presentation {
// A local accompaniment for courses where retail suppressed the sequence.
// Prepare immutable samples during loading. Only the presentation consumer
// touches the sequencer and voices, after confirmed game audio is committed.
class CourseMusic {
    using View = dkr::mods::View;
    using Sample = std::int16_t;
    struct Wave {
        std::vector<Sample> pcm;
        unsigned first = 0, end = 0;
    };
    struct Region {
        const Wave* wave{};
        unsigned low{}, high{}, soft{}, loud{};
        float root{}, gain{}, attack{}, decay{}, release{}, peak{}, sustain{};
    };
    struct Channel {
        unsigned program = 0;
        float pan = .5f, volume = 1, expression = 1, bend = 1;
    };
    struct Voice {
        const Region* sound = nullptr;
        unsigned channel{}, key{};
        double stop{};
        float position{}, pitch{}, gain{}, age{}, tail{};
    };
    std::array<std::vector<Region>, 128> instruments;
    std::map<unsigned, Wave> waves;
    std::array<Voice, 24> voices{};
    std::array<Channel, 16> channels{};
    std::vector<std::uint8_t> songs, settings, scratch;
    custom_music::CourseSequence seq;
    double tick = 0, tempo = 0;
    unsigned playing = 0, mask = 0, rate = 22050;
    float gain = 0;
    std::atomic<unsigned> requested{0};
    bool prepared = false;
    bool trace = false, reported = false;

    static int limit(int v) {
        return std::clamp(v, -32768, 32767);
    }
    static void decode(Wave& w, View ctl, View samples, unsigned at) {
        using namespace dkr::mods;
        auto desc = slice(ctl, at, 20);
        auto data = slice(samples, be32(desc, 0), be32(desc, 4));
        if (data.empty() || data.size() > MiB)
            throw Error("Unexpected course sample length.");
        if (desc[8] == 1) {
            w.pcm.reserve(data.size() / 2);
            for (unsigned i = 0; i + 1 < data.size(); i += 2)
                w.pcm.push_back(Sample(be16(data, i)));
        } else {
            const auto book = be32(desc, 16);
            if (desc[8] || be32(ctl, book) != 2)
                throw Error("Unsupported course sample format.");
            const auto count = be32(ctl, book + 4);
            if (!count || count > 16)
                throw Error("Unexpected course predictor count.");
            std::array<Sample, 256> coefficients{};
            for (unsigned i = 0; i < count * 16; ++i)
                coefficients[i] = Sample(be16(ctl, book + 8 + 2 * i));
            w.pcm.reserve(data.size() / 9 * 16);
            // Each 9-byte frame encodes two groups of eight residuals. The
            // second-order predictor starts at the last two decoded samples.
            int prev = 0, last = 0;
            for (unsigned i = 0; i + 9 <= data.size(); i += 9) {
                const auto pred = unsigned(data[i] & 15);
                if (pred >= count)
                    throw Error("Invalid course predictor.");
                const auto* c = coefficients.data() + pred * 16;
                const int scale = 1 << std::min(12, data[i] >> 4);
                for (unsigned g = 0; g < 2; ++g) {
                    int residual[8]{};
                    for (unsigned k = 0; k < 8; ++k) {
                        const int v = (data[i + 1 + 4 * g + k / 2] >> ((k & 1) ? 0 : 4)) & 15;
                        residual[k] = (v < 8 ? v : v - 16) * scale;
                        std::int64_t sum = std::int64_t(c[k]) * prev + std::int64_t(c[k + 8]) * last;
                        for (unsigned j = 0; j < k; ++j)
                            sum += std::int64_t(c[7 + k - j]) * residual[j];
                        w.pcm.push_back(Sample(limit(residual[k] + int(sum >> 11))));
                    }
                    prev = w.pcm[w.pcm.size() - 2];
                    last = w.pcm.back();
                }
            }
        }
        const auto loop = be32(desc, 12);
        if (loop && be32(ctl, loop + 8)) {
            const auto start = be32(ctl, loop), end = be32(ctl, loop + 4);
            if (start < end && end <= w.pcm.size()) {
                w.first = start;
                w.end = end;
            }
        }
    }

    void load(View bank, View samples) {
        using namespace dkr::mods;
        const auto base = be32(bank, 4);
        const auto count = be16(bank, base);
        if (be16(bank, 0) != 0x4231 || count > instruments.size() || bank.size() > MiB || samples.size() > 2 * MiB)
            throw Error("Invalid course instrument bank.");
        rate = be32(bank, base + 4);
        if (rate < 8000 || rate > 48000)
            throw Error("Unsupported instrument rate.");
        unsigned regions = 0;
        std::size_t decoded = 0;
        for (unsigned i = 0; i < count; ++i) {
            const auto addr = be32(bank, base + 12 + i * 4);
            if (!addr)
                continue;
            const auto inst = slice(bank, addr, 16);
            const auto n = be16(inst, 14);
            if ((regions += n) > 512)
                throw Error("Unexpected instrument count.");
            for (unsigned j = 0; j < n; ++j) {
                auto sound = slice(bank, be32(bank, addr + 16 + j * 4), 16);
                auto env = slice(bank, be32(sound, 0), 14);
                auto key = slice(bank, be32(sound, 4), 6);
                const auto wave = be32(sound, 8);
                auto [it, fresh] = waves.try_emplace(wave);
                if (fresh) {
                    decode(it->second, bank, samples, wave);
                    if ((decoded += it->second.pcm.size()) > 2 * MiB)
                        throw Error("Course sample budget exceeded.");
                }
                auto seconds = [&](unsigned offset) { return float(be32(env, offset)) * .000001f; };
                instruments[i].push_back({&it->second, key[2], key[3], key[0], key[1],
                                          float(key[4]) + float(std::int8_t(key[5])) * .01f,
                                          (inst[0] * sound[13]) / 16129.f, seconds(0), seconds(4),
                                          std::max(.001f, seconds(8)), env[12] / 127.f, env[13] / 127.f});
            }
        }
    }

    void start(unsigned id) {
        using namespace dkr::mods;
        playing = id;
        voices = {};
        channels = {};
        tick = 0;
        gain = 0;
        reported = false;
        seq = {};
        if (!id || id >= be16(songs, 2) || id * 3 + 2 >= settings.size())
            return;
        const auto offset = be32(songs, 4 + id * 8), len = be32(songs, 8 + id * 8);
        if (!len || len > scratch.size() || offset > songs.size() || len > songs.size() - offset)
            return;
        std::copy_n(songs.data() + offset, len, scratch.data());
        if (seq.start({scratch.data(), len})) {
            tempo = std::max(1, int(settings[id * 3 + 1])) / 60.;
            gain = .48f * settings[id * 3] / 127.f;
        }
    }
    void dispatch(const custom_music::CourseSequence::Message& e) {
        if (e.tempo) {
            if (!settings[3 * playing + 1])
                tempo = 1000000. / e.tempo;
            return;
        }
        const unsigned index = e.status & 15, cmd = e.status >> 4;
        if (!(mask & (1u << index)) || e.key > 127 || e.value > 127)
            return;
        auto& ch = channels[index];
        if (cmd == 12)
            ch.program = e.key;
        if (cmd == 11) {
            if (e.key == 7)
                ch.volume = e.value / 127.f;
            if (e.key == 10)
                ch.pan = e.value / 127.f;
            if (e.key == 11)
                ch.expression = e.value / 127.f;
        }
        if (cmd == 14)
            ch.bend = std::exp2(float((e.value << 7) + e.key - 8192) / 49152.f);
        if (cmd == 8 || (cmd == 9 && !e.value)) {
            for (auto& v : voices)
                if (v.sound && v.channel == index && v.key == e.key)
                    v.stop = tick;
        }
        if (cmd != 9 || !e.value)
            return;
        for (const auto& s : instruments[ch.program]) {
            if (e.key < s.low || e.key > s.high || e.value < s.soft || e.value > s.loud)
                continue;
            auto* slot = &voices.front();
            for (auto& v : voices) {
                if (!v.sound) {
                    slot = &v;
                    break;
                }
                if (v.stop < slot->stop)
                    slot = &v;
            }
            *slot = {&s,
                     index,
                     e.key,
                     tick + e.duration,
                     0,
                     rate * std::exp2((e.key - s.root) / 12.f),
                     s.gain * e.value / 127.f,
                     0,
                     1};
            break;
        }
    }

  public:
    // Only the canonical, revision-checked ROM is accepted here. No files
    // from the network or mod store are opened by the local mixer.
    bool prepare(View rom, bool v80, bool diagnostics = false) noexcept {
        try {
            if (prepared)
                return true;
            dkr::mods::AssetImage assets(rom, v80 ? "us.v80" : "us.v77");
            auto audio = assets.records(39);
            if (audio.size() < 7 || audio[5].size() < 4 || audio[5].size() > dkr::mods::MiB ||
                dkr::mods::be16(audio[5], 0) != 0x5331 || audio[6].size() > 1024 ||
                4U + 8U * dkr::mods::be16(audio[5], 2) > audio[5].size())
                return false;
            load(audio[0], audio[1]);
            songs.assign(audio[5].begin(), audio[5].end());
            settings.assign(audio[6].begin(), audio[6].end());
            scratch.resize(65536);
            trace = diagnostics;
            prepared = true;
            return true;
        } catch (...) {
            return false;
        }
    }

    // Producer writes one complete cue. The sound device and game settings
    // are never consulted by the game-state or rollback code.
    void cue(unsigned song, unsigned channels_mask, bool final_lap) {
        const auto value =
            prepared && song && song < 256 ? song | (channels_mask << 8) | (unsigned(final_lap) << 24) : 0;
        if (value != requested.load(std::memory_order_relaxed))
            requested.store(value, std::memory_order_release);
    }

    void mix(std::span<Sample> pcm, unsigned hz, float volume) {
        const auto control = requested.load(std::memory_order_acquire);
        if (!(control | playing) || hz < 8000 || hz > 192000 || pcm.size() % 2)
            return;
        if ((control & 255) != playing)
            start(control & 255);
        if (!playing || !gain)
            return;
        mask = (control >> 8) & 65535;
        const float dt = 1.f / hz;
        const float level = std::clamp(volume, 0.f, 1.f) * gain;
        unsigned budget = 256;
        for (std::size_t i = 0; i < pcm.size();) {
            custom_music::CourseSequence::Message msg;
            while (seq.next(std::uint64_t(tick), msg)) {
                if (!--budget) {
                    gain = 0;
                    return;
                }
                dispatch(msg);
            }
            const auto stride = std::min<std::size_t>((pcm.size() - i) / 2, 16);
            const float end = (control >> 24) ? 1.12f : 1.f;
            float l[16]{}, r[16]{};
            for (auto& v : voices) {
                if (!v.sound)
                    continue;
                const auto& s = *v.sound;
                const auto& ch = channels[v.channel];
                const auto& w = *s.wave;
                if (tick >= v.stop)
                    v.tail -= dt * float(stride) / s.release;
                if (v.tail <= 0) {
                    v.sound = nullptr;
                    continue;
                }
                v.age += dt * float(stride);
                const auto env =
                    v.age < s.attack
                        ? s.peak * v.age / s.attack
                        : s.sustain +
                              (s.peak - s.sustain) * std::max(0.f, 1 - (v.age - s.attack) / std::max(.00001f, s.decay));
                const auto amp = level * v.gain * env * v.tail * ch.volume * ch.expression;
                const auto step = v.pitch * ch.bend * dt;
                for (unsigned k = 0; k < stride; ++k) {
                    if (w.end && v.position >= float(w.end))
                        v.position = float(w.first) + std::fmod(v.position - float(w.first), float(w.end - w.first));
                    auto pos = unsigned(v.position);
                    if (pos + 1 >= w.pcm.size()) {
                        v.sound = nullptr;
                        break;
                    }
                    const auto x = amp * (w.pcm[pos] + (v.position - float(pos)) * (w.pcm[pos + 1] - w.pcm[pos]));
                    l[k] += x * (1 - ch.pan);
                    r[k] += x * ch.pan;
                    v.position += step;
                }
            }
            for (unsigned k = 0; k < stride; ++k, i += 2) {
                pcm[i] = Sample(limit(int(pcm[i]) + int(l[k])));
                pcm[i + 1] = Sample(limit(int(pcm[i + 1]) + int(r[k])));
                if (trace && !reported && (std::abs(l[k]) + std::abs(r[k]) > 64)) {
                    std::fprintf(stderr, "[course-music] local sequence=%u active rate=%u\n", playing, hz);
                    reported = true;
                }
            }
            tick += double(stride) * tempo * end * seq.division / hz;
        }
    }
};
} // namespace dkr::runtime::online_presentation
