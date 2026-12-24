#pragma once

// Voice is optional, disposable side traffic. It never enters a game input,
// a save, a checkpoint, the audio command list or the replay mixer.
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <deque>
#include <mutex>
#include <span>
#include <utility>
#include <vector>

namespace dkr::voice {
using Id = std::uint64_t;
using Bytes = std::vector<std::uint8_t>;
using Clock = std::chrono::steady_clock;
using Time = Clock::time_point;
using namespace std::chrono_literals;
constexpr unsigned Seats = 8, Rate = 8000, Samples = 240, Header = 36;
constexpr std::uint8_t Kind = 9;
enum Mode : unsigned { Off, Race, Nearby };
enum Input : unsigned { Listen, Hold, Open };
using Audio = std::array<std::int16_t, Samples>;
struct Point {
    float x = 0, y = 0, z = 0;
    bool valid = false;
};
struct Picture {
    std::array<Point, Seats> locations{};
    Id epoch = 0;
    unsigned frame = 0;
    // Local-only capture metadata, never read from or written to a network packet.
    Id session = 0;
    bool adventure = false;
};
struct View {
    Id cookie = 0;
    unsigned local = Seats, mode = Off, input = Listen, volume = 75, muted = 0, speaking = 0, present = 0;
    bool racing = false, transmitting = false;
};
inline float gain(const Point& a, const Point& b, bool proximity) {
    if (!a.valid || !b.valid)
        return 0;
    if (!proximity)
        return 1;
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    const float length = std::sqrt(x * x + y * y + z * z);
    if (!std::isfinite(length))
        return 0;
    // Full level inside four kart lengths. Fade to silence by 24.
    const float t = std::clamp((length / 32.f - 4.f) / 20.f, 0.f, 1.f);
    return 1.f - t * t * (3.f - 2.f * t);
}
// G.711 mu-law. Fixed 30 ms packets and no state shared across packets.
inline std::uint8_t encode(int sample) {
    int value = std::min(32635, std::abs(sample)) + 132;
    unsigned exponent = 0;
    for (int n = value >> 8; n; n >>= 1)
        ++exponent;
    return std::uint8_t(~((sample < 0 ? 128 : 0) | (exponent << 4) | ((value >> (3 + exponent)) & 15)));
}
inline int decode(std::uint8_t octet) {
    const int x = octet ^ 255;
    const int value = (((x & 15) * 8 + 132) << ((x >> 4) & 7)) - 132;
    return (x & 128) ? -value : value;
}
inline Id number(std::span<const std::uint8_t> b, unsigned offset, unsigned count) {
    Id n = 0;
    for (unsigned i = 0; i < count; ++i)
        n |= Id(b[offset + i]) << (8 * i);
    return n;
}
inline void put(Bytes& b, Id n, unsigned count) {
    for (unsigned i = 0; i < count; ++i)
        b.push_back(std::uint8_t(n >> (8 * i)));
}
struct Block {
    Audio pcm{};
    Time at{};
};
struct Talker {
    unsigned mode = Off, mask = 0, sequence = 0;
    Time heard{}, last{}, speech{};
    std::deque<Block> queue;
    bool subscribed(Time t) const {
        return mode && t - heard < 1600ms;
    }
};
struct Outbound {
    Id to;
    Bytes data;
};
class Room {
    std::mutex mutex_;
    Id room_ = 0, self_ = 0, owner_ = 0, generation_ = 0;
    std::array<Id, Seats> ids_{};
    std::array<Talker, Seats> peers_{};
    View view_{};
    Picture scene_{};
    Time confirmed_{}, announce_{}, sent_{}, talked_{};
    bool running_ = false, held_ = false, loading_ = false;
    bool expired(Time now) const {
        return scene_.epoch && now - confirmed_ > (loading_ ? 15s : 500ms);
    }
    unsigned sequence_ = 0;
    std::deque<Block> microphone_;
    std::vector<Outbound> pending_;
    bool active(Time t) const {
        if (!room_ || view_.local >= Seats)
            return false;
        // In the waiting room everyone is together. In game, require a fresh
        // committed frame. Only proximity needs a spatial sample.
        return !running_ || (scene_.epoch && !loading_ && t - confirmed_ < 270ms &&
                             (view_.mode != Nearby || scene_.locations[view_.local].valid));
    }
    bool talking(Time t) const {
        return view_.mode && active(t) && (view_.input == Open || (view_.input == Hold && held_));
    }
    void silence(bool keep_input = false) {
        if (!keep_input)
            view_.input = Listen;
        held_ = false;
        talked_ = {};
        microphone_.clear();
        for (auto& p : peers_) {
            p.queue.clear();
            p.speech = {};
        }
        pending_.clear();
        ++view_.cookie;
        announce_ = {};
    }
    float level(unsigned p, Time t) const {
        if (p >= Seats || p == view_.local || !view_.mode || !active(t) || !ids_[p] || (view_.muted & (1U << p)))
            return 0;
        if (!running_ || (view_.mode != Nearby && peers_[p].mode != Nearby))
            return 1.f;
        return gain(scene_.locations[view_.local], scene_.locations[p], true);
    }
    void consume(unsigned p, const Bytes& data, Time t) {
        auto& peer = peers_[p];
        peer.mode = data[6];
        peer.mask = data[8];
        peer.heard = t;
        if (!peer.mode || !(peer.mask & (1U << view_.local))) {
            peer.queue.clear();
            peer.speech = {};
            return;
        }
        if (data.size() == Header || !level(p, t) || number(data, 24, 8) != scene_.epoch)
            return;
        Block block;
        block.at = t;
        for (unsigned i = 0; i < Samples; ++i)
            block.pcm[i] = static_cast<std::int16_t>(decode(data[Header + i]));
        if (peer.queue.size() == 4)
            peer.queue.pop_front();
        peer.queue.push_back(block);
        peer.speech = t;
    }
    void route(unsigned p, const Bytes& bytes, Time t) {
        const bool audio = bytes.size() != Header;
        for (unsigned i = 0; i < Seats; ++i) {
            if (p == i || !ids_[i])
                continue;
            if (i == view_.local) {
                consume(p, bytes, t);
                continue;
            }
            // All eight join notices can arrive in one poll. Reserve space
            // for the full 8 x 7 fan-out even if their clocks are aligned.
            if (self_ != owner_ || pending_.size() >= (audio ? 32 : Seats * (Seats - 1)))
                continue;
            if (audio && (!(bytes[8] & (1U << i)) || !peers_[i].subscribed(t) || !(peers_[i].mask & (1U << p))))
                continue;
            pending_.push_back({ids_[i], bytes});
        }
    }
    void produce(Time now, bool audio) {
        const unsigned p = view_.local;
        if (p >= Seats)
            return;
        unsigned mask = 0;
        for (unsigned i = 0; i < Seats; ++i)
            if (level(i, now) > 0 && (!audio || peers_[i].subscribed(now)))
                mask |= 1U << i;
        Bytes b{'D', 'K', 'V', 'C', 1, Kind, std::uint8_t(view_.mode), std::uint8_t(p), std::uint8_t(mask), 0, 0, 0};
        put(b, ++sequence_, 4);
        put(b, ids_[p], 8);
        put(b, scene_.epoch, 8);
        put(b, generation_, 4);
        if (audio) {
            const auto& a = microphone_.front().pcm;
            const bool audible = std::any_of(a.begin(), a.end(), [](int value) { return std::abs(value) > 180; });
            if (audible)
                for (const auto sample : a)
                    b.push_back(encode(sample));
            microphone_.pop_front();
            if (!audible || !mask)
                return;
            // Active audio is also a presence update. A separate hello
            // would take a packet slot and leave a gap in continuous speech.
            talked_ = now;
            announce_ = now + 380ms;
        }
        if (self_ == owner_)
            route(p, b, now);
        else if (pending_.size() < 8)
            pending_.push_back({owner_, std::move(b)});
    }

  public:
    std::atomic<bool> wants_positions{false};
    // Captured before reading a speculative frame. A later join, disconnect
    // or opt-in cannot turn that frame into a fresh microphone authorization.
    std::atomic<Id> session{0};
    void configure(Id room, Id self, Id host, const std::array<Id, Seats>& ids, bool running) {
        std::lock_guard lock(mutex_);
        if (room_ == room && self_ == self && owner_ == host && ids_ == ids && running_ == running)
            return;
        ++session;
        loading_ = false;
        const bool changed = room_ != room || self_ != self || owner_ != host;
        const auto old = view_.local;
        unsigned local = Seats;
        for (unsigned i = 0; i < Seats; ++i) {
            if (ids[i] && ids[i] == self)
                local = i;
            if (ids_[i] != ids[i])
                view_.muted &= ~(1U << i);
        }
        const bool reset = changed || old != local || !room || local == Seats;
        // Consent is for this driver in this room. Clear audio and held
        // buttons on every roster change, including a new lobby arrival.
        silence(!reset && (!running_ || (running && ids_ == ids)));
        if (reset) {
            view_.muted = 0;
            view_.mode = Off;
            sequence_ = 0;
        }
        view_.local = local;
        view_.present = 0;
        for (unsigned i = 0; i < Seats; ++i)
            if (ids[i])
                view_.present |= 1U << i;
        ids_ = ids;
        room_ = room;
        self_ = self;
        owner_ = host;
        running_ = running;
        // All clients derive the same occupant map. Never play a previous occupant's voice.
        generation_ = 0;
        for (auto id : ids)
            generation_ = (generation_ * 16777619U) ^ unsigned(id) ^ unsigned(id >> 32);
        peers_ = {};
        scene_ = {};
        confirmed_ = {};
        wants_positions = running && view_.mode && local < Seats;
    }
    void reset(Id room) {
        std::lock_guard lock(mutex_);
        if (room_ != room)
            return;
        ++session;
        loading_ = false;
        silence();
        wants_positions = false;
        view_.mode = Off;
        view_.local = Seats;
        room_ = 0;
        scene_ = {};
        running_ = false;
        ids_ = {};
        peers_ = {};
    }
    void confirm(const Picture& value, Time now, bool boundary = false) {
        if (!wants_positions)
            return;
        std::lock_guard lock(mutex_);
        if (!running_ || view_.local >= Seats || !view_.mode || value.session != session.load() || !value.epoch ||
            value.epoch < scene_.epoch || (value.epoch == scene_.epoch && (value.frame <= scene_.frame || loading_)))
            return;
        const bool was = scene_.locations[view_.local].valid;
        const bool valid = !boundary && value.locations[view_.local].valid;
        const bool next = scene_.epoch && scene_.epoch != value.epoch;
        const bool timeout = expired(now);
        // Preserve only the explicit selection. No held button, queued sound
        // or old cookie crosses a committed Adventure transition.
        const bool carry = (!next || value.epoch == scene_.epoch + 1) && !timeout;
        if (boundary || next || (was && !valid) || (scene_.adventure && !value.adventure) ||
            (timeout && view_.input != Listen))
            silence(carry);
        scene_ = value;
        if (boundary)
            scene_.locations = {};
        loading_ = boundary;
        confirmed_ = now;
    }
    bool settings(Id cookie, unsigned mode, unsigned input, unsigned volume, unsigned muted) {
        std::lock_guard lock(mutex_);
        // A scene can commit between the UI's poll and an intentional stop.
        // A stale cookie may only turn voice off, never change preferences.
        if (view_.cookie != cookie && mode == Off) {
            volume = view_.volume;
            muted = view_.muted;
        }
        if ((view_.cookie != cookie && mode != Off) || mode > Nearby || input > Open || volume > 100 || muted > 255 ||
            (mode && (!room_ || view_.local >= Seats)))
            return false;
        if (!mode)
            input = Listen;
        const bool stopping = view_.mode && !mode;
        if (stopping || (!view_.mode && mode)) {
            ++session;
            scene_ = {};
            loading_ = false;
        }
        if (mode != view_.mode || input != view_.input || muted != view_.muted)
            silence();
        view_.mode = mode;
        view_.input = input;
        view_.volume = volume;
        view_.muted = muted;
        wants_positions = running_ && mode;
        if (stopping)
            produce(Clock::now(), false);
        return true;
    }
    View view(Time now) {
        std::lock_guard lock(mutex_);
        auto v = view_;
        v.racing = active(now);
        v.transmitting = talking(now);
        v.speaking = 0;
        if (v.mode && v.racing) {
            for (unsigned i = 0; i < Seats; ++i)
                if ((i == v.local ? now - talked_ < 250ms : level(i, now) > 0 && now - peers_[i].speech < 250ms))
                    v.speaking |= 1U << i;
        }
        return v;
    }
    void push(Id cookie, bool held, Time now, const Audio* audio = nullptr) {
        std::lock_guard lock(mutex_);
        if (cookie != view_.cookie)
            return;
        held_ = held && active(now);
        if (!talking(now)) {
            microphone_.clear();
            return;
        }
        if (!audio)
            return;
        if (microphone_.size() >= 2)
            microphone_.pop_front();
        microphone_.push_back({*audio, now});
    }
    bool mix(Id cookie, Time now, Audio& output) {
        std::lock_guard lock(mutex_);
        output.fill(0);
        if (cookie != view_.cookie || !view_.mode || !active(now))
            return false;
        std::array<int, Samples> sum{};
        bool any = false;
        for (unsigned i = 0; i < Seats; ++i) {
            auto& q = peers_[i].queue;
            while (!q.empty() && now - q.front().at > 125ms)
                q.pop_front();
            if (q.empty())
                continue;
            const auto volume = level(i, now) * view_.volume / 100.f;
            if (volume > 0) {
                for (unsigned n = 0; n < Samples; ++n)
                    sum[n] += int(q.front().pcm[n] * volume);
                any = true;
            }
            q.pop_front();
        }
        for (unsigned n = 0; n < Samples; ++n)
            output[n] = static_cast<std::int16_t>(std::clamp(sum[n], -32768, 32767));
        return any;
    }
    void receive(Id source, const Bytes& bytes, Time now) {
        if ((bytes.size() != Header && bytes.size() != Header + Samples) || bytes[6] > Nearby || bytes[7] >= Seats ||
            bytes[0] != 'D' || bytes[1] != 'K' || bytes[2] != 'V' || bytes[3] != 'C' || bytes[4] != 1 ||
            bytes[5] != Kind)
            return;
        std::lock_guard lock(mutex_);
        const auto p = bytes[7];
        // Epoch zero is exclusively the lobby. Never relay delayed lobby
        // speech into a race, or race speech back into a waiting room.
        if (!room_ || !ids_[p] || ids_[p] == self_ || ids_[p] != number(bytes, 16, 8) ||
            (bytes.size() > Header && bool(number(bytes, 24, 8)) != running_) ||
            unsigned(generation_) != number(bytes, 32, 4) || source != (self_ == owner_ ? ids_[p] : owner_))
            return;
        auto& peer = peers_[p];
        const auto sequence = unsigned(number(bytes, 12, 4));
        if (!sequence || sequence <= peer.sequence || now - peer.last < 9ms)
            return;
        const bool audio = bytes.size() > Header;
        // The owner checks the sender's prior opt-in. A listener can
        // start mid-sentence after the owner's routing check.
        if (audio && (!bytes[6] || (self_ == owner_ && (!peer.subscribed(now) || peer.mode != bytes[6]))))
            return;
        peer.sequence = sequence;
        peer.last = now;
        peer.mode = bytes[6];
        peer.mask = bytes[8];
        peer.heard = now;
        route(p, bytes, now);
    }
    std::vector<Outbound> poll(Time now) {
        std::lock_guard lock(mutex_);
        if (room_ && view_.mode && view_.local < Seats) {
            if (expired(now) && view_.input != Listen)
                silence();
            if (now >= announce_ && now - sent_ >= 16ms) {
                produce(now, false);
                announce_ = now + 380ms;
                sent_ = now - 14ms;
            }
            while (!microphone_.empty() && now - microphone_.front().at > 75ms)
                microphone_.pop_front();
            if (talking(now) && !microphone_.empty() && now - sent_ >= 25ms) {
                produce(now, true);
                sent_ = now;
            }
        }
        return std::exchange(pending_, {});
    }
};
// The namespace-scope DirectSession calls reset() during application exit.
// Construct on demand and keep the room alive until its worker has joined.
inline Room& room_instance() {
    static Room instance;
    return instance;
}
inline Room& room = room_instance();
} // namespace dkr::voice
