#pragma once
#include "online_presentation/local_pass.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <span>
#include <vector>

// Display-only copies of shared account thumbnails. No URLs, names, account
// identifiers, decoder input or image metadata cross the room connection.
namespace dkr::faces {
using Id = std::uint64_t;
using Clock = std::chrono::steady_clock;
using Bytes = std::vector<std::uint8_t>;
constexpr unsigned Slots = 8, Size = 18, Pixels = Size * Size, Kind = 10;
using Image = std::array<std::uint16_t, Pixels>;
struct Dot {
    float x = 0, y = 0;
    bool valid = false;
};
struct Layout {
    std::array<Dot, Slots> dots{};
    bool rankings = false;
    bool personal = false, grouped = false;
    Clock::time_point at{};
    unsigned leader = Slots;
    unsigned replacements = 0; // Physical ports with a visible computer substitute in this picture only.
};
// A vacant connection is not proof of a substitute. Only Adventure's accepted
// handoff can retain a marker, and only where the game drew a dot or result.
inline void apply_seats(Layout& layout, unsigned vacant, unsigned replacements) {
    layout.replacements = 0;
    for (unsigned port = 0; port < Slots; ++port) {
        const unsigned bit = 1U << port;
        if ((replacements & bit) && layout.dots[port].valid)
            layout.replacements |= bit;
        else if (vacant & bit)
            layout.dots[port] = {};
    }
}
// These draw observations never enter a checkpoint, packet or guest asset.
struct PortraitDraws {
    std::array<Dot, Slots> trophies{};
    unsigned leader = Slots;
    bool standings = false;
};
inline thread_local PortraitDraws portrait_draws;
struct View {
    std::array<Image, Slots> faces{};
    unsigned mask = 0, local = Slots, revision = 0;
};
enum class Badge { None, Portrait, Disconnected };
inline Badge badge(const Layout& layout, const View& view, unsigned port, bool leader) {
    if (port >= Slots || (!leader && !layout.dots[port].valid))
        return Badge::None;
    if (layout.replacements & (1U << port))
        return leader ? Badge::None : Badge::Disconnected;
    return (view.mask & (1U << port)) ? Badge::Portrait : Badge::None;
}
constexpr std::uint16_t pixel(unsigned r, unsigned g, unsigned b) {
    return std::uint16_t((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
}
inline std::uint32_t rgba(std::uint16_t p) {
    return 0xff000000U | ((p >> 11) * 255U / 31) | ((((p >> 5) & 63) * 255U / 63) << 8) |
           (((p & 31) * 255U / 31) << 16);
}
struct Delivery {
    Id target;
    Bytes message;
};
class Portraits {
    std::mutex lock_;
    View state_;
    Id room_ = 0, me_ = 0, owner_ = 0;
    std::array<Id, Slots> seats_{};
    std::array<Clock::time_point, Slots> received_{};
    std::array<Id, 16> targets_{};
    std::array<unsigned, 16> pending_{};
    Image mine_{};
    Clock::time_point due_{}, resend_{};
    bool share_ = false;
    unsigned cursor_ = 0;
    void set(unsigned p, bool visible, const Image& art) {
        if (p >= Slots || (bool(state_.mask & (1U << p)) == visible && (!visible || state_.faces[p] == art)))
            return;
        if (visible)
            state_.mask |= 1U << p;
        else
            state_.mask &= ~(1U << p);
        state_.faces[p] = visible ? art : Image{};
        ++state_.revision;
        for (unsigned i = 0; i < targets_.size(); ++i)
            if (targets_[i] && targets_[i] != seats_[p] && (me_ == owner_ || p == state_.local))
                pending_[i] |= 1U << p;
    }

  public:
    void own(bool enabled, const Image& value = {}) {
        std::lock_guard guard(lock_);
        mine_ = enabled ? value : Image{};
        share_ = enabled;
        set(state_.local, share_, mine_);
    }
    void reset(Id id) {
        std::lock_guard guard(lock_);
        if (room_ != id)
            return;
        state_ = View{};
        room_ = me_ = owner_ = 0;
        seats_ = {};
        received_ = {};
        targets_ = {};
        pending_ = {};
        resend_ = {};
        due_ = {};
    }
    View view() {
        std::lock_guard guard(lock_);
        return state_;
    }
    void configure(Id id, Id me, Id host, const std::array<Id, Slots>& seats, std::array<Id, 16> targets) {
        std::lock_guard guard(lock_);
        if (id == room_ && me == me_ && host == owner_ && seats == seats_ && targets == targets_)
            return;
        const bool fresh = id != room_ || me != me_ || host != owner_;
        room_ = id;
        me_ = me;
        owner_ = host;
        state_.local = Slots;
        for (unsigned i = 0; i < Slots; ++i) {
            if (fresh || seats_[i] != seats[i] || !id) {
                received_[i] = {};
                state_.faces[i] = {};
                state_.mask &= ~(1U << i);
            }
            if (id && me && seats[i] == me)
                state_.local = i;
        }
        seats_ = seats;
        targets_ = targets;
        ++state_.revision;
        set(state_.local, share_, mine_);
        pending_ = {};
        resend_ = {};
    }
    void receive(Id source, const Bytes& data, Clock::time_point now) {
        if ((data.size() != 16 && data.size() != 16 + Pixels * 2) || data[0] != 'D' || data[1] != 'K' ||
            data[2] != 'A' || data[3] != 'V' || data[4] != 1 || data[5] != Kind || data[6] >= Slots || data[7] != 0)
            return;
        const unsigned p = data[6];
        Id author = 0;
        for (unsigned i = 0; i < 8; ++i)
            author |= Id(data[8 + i]) << (8 * i);
        std::lock_guard guard(lock_);
        if (!room_ || !author || author == me_ || seats_[p] != author || source != (owner_ == me_ ? author : owner_) ||
            (data.size() > 16 && now - received_[p] < std::chrono::milliseconds(300)))
            return;
        received_[p] = now;
        Image art{};
        if (data.size() > 16)
            for (unsigned i = 0; i < Pixels; ++i)
                art[i] = std::uint16_t(data[16 + i * 2] | (data[17 + i * 2] << 8));
        set(p, data.size() > 16, art);
    }
    Delivery poll(Clock::time_point now) {
        std::lock_guard guard(lock_);
        if (!room_ || !owner_ || now < due_)
            return {};
        if (now >= resend_) {
            const unsigned offer = me_ == owner_ ? state_.mask : state_.mask & (1U << state_.local);
            for (unsigned n = 0; n < targets_.size(); ++n)
                if (targets_[n])
                    pending_[n] |= offer;
            resend_ = now + std::chrono::seconds(20);
        }
        for (unsigned n = 0; n < targets_.size(); ++n) {
            auto t = (cursor_ + n) % targets_.size();
            if (!targets_[t] || !pending_[t])
                continue;
            for (unsigned p = 0; p < Slots; ++p) {
                if (!(pending_[t] & (1U << p)))
                    continue;
                pending_[t] &= ~(1U << p);
                if (!seats_[p] || targets_[t] == seats_[p] || (owner_ != me_ && p != state_.local))
                    continue;
                Bytes bytes{'D', 'K', 'A', 'V', 1, Kind, std::uint8_t(p), 0};
                for (unsigned k = 0; k < 8; ++k)
                    bytes.push_back(std::uint8_t(seats_[p] >> (8 * k)));
                if (state_.mask & (1U << p))
                    for (auto c : state_.faces[p]) {
                        bytes.push_back(std::uint8_t(c));
                        bytes.push_back(std::uint8_t(c >> 8));
                    }
                cursor_ = unsigned((t + 1) % targets_.size());
                due_ = now + std::chrono::milliseconds(25);
                return {targets_[t], std::move(bytes)};
            }
        }
        due_ = now + std::chrono::milliseconds(8);
        return {};
    }
};
// The namespace-scope DirectSession calls reset() during application exit.
// Construct on demand and keep the room alive until its worker has joined.
inline Portraits& room_instance() {
    static Portraits instance;
    return instance;
}
inline Portraits& room = room_instance();
inline std::mutex layout_lock;
inline Layout current;
inline Layout previous_map;
inline thread_local Layout observations;
// Set by the actual menu draw calls. No rows are emitted for cups or cutscenes.
inline thread_local std::array<Dot, Slots> vehicle_badges{};
inline void publish(Layout layout) {
    // Catch-up and intermediate correction ticks have no local camera. They
    // must not replace the displayed map with an empty or split-screen map.
    // A real frame without a map (including a menu) still clears immediately.
    if (!dkr::runtime::online_presentation::presentation_tick.load(std::memory_order_relaxed))
        return;
    layout.at = Clock::now();
    std::lock_guard guard(layout_lock);
    previous_map = current;
    current = layout;
}
inline Layout sample_map(const Layout& before, Layout after, Clock::time_point now) {
    using namespace std::chrono;
    const auto dt = after.at - before.at;
    if (after.rankings || before.rankings || before.personal != after.personal || before.grouped != after.grouped ||
        dt < milliseconds(4) || dt > milliseconds(75) || now >= after.at + dt || now < after.at)
        return after;
    const float t = duration<float>(now - after.at).count() / duration<float>(dt).count();
    for (unsigned i = 0; i < Slots; ++i) {
        if ((before.replacements ^ after.replacements) & (1U << i))
            continue;
        const auto& a = before.dots[i];
        auto& b = after.dots[i];
        const auto dx = b.x - a.x, dy = b.y - a.y;
        if (a.valid && b.valid && dx * dx + dy * dy < 144.F) {
            b.x = a.x + t * dx;
            b.y = a.y + t * dy;
        }
    }
    return after;
}
inline Layout layout() {
    std::lock_guard guard(layout_lock);
    const auto now = Clock::now();
    return now - current.at < std::chrono::milliseconds(200) ? sample_map(previous_map, current, now) : Layout{};
}
} // namespace dkr::faces
