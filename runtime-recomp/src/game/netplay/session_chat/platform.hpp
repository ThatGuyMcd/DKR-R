#pragma once
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdlib>
#if defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
#include <fstream>
#endif
#include <cstdint>
#include <mutex>
#include <span>
#include <string_view>
#include <vector>

// Optional presentation data inside the authenticated lobby extension.
// Never used for admission, credentials, compatibility, save or simulation.
namespace dkr::platform_badge {
using Id = std::uint64_t;
using Clock = std::chrono::steady_clock;
using Bytes = std::vector<std::uint8_t>;
enum class System : std::uint8_t {
    Unknown,
    Windows,
    Linux,
    Mac,
    Android,
    IOS,
    PS4 = 6,
    PS5 = 7,
    Switch = 8,
    Switch2 = 9,
    ThreeDS = 10,
    SteamDeck = 11
};
enum class Client : std::uint8_t { Unknown, Desktop, Browser, Balloon };
struct Badge {
    System system{};
    Client client{};
    bool operator==(const Badge&) const = default;
    bool valid() const {
        return system <= System::SteamDeck && client >= Client::Desktop && client <= Client::Balloon;
    }
};
inline constexpr bool is_deck(std::string_view marker, std::string_view vendor, std::string_view model) {
    return marker == "1" || ((vendor == "Valve" || vendor == "Valve Corporation") &&
                             (model == "Jupiter" || model == "Galileo" || model == "Steam Deck"));
}
inline Badge native() {
#if defined(__EMSCRIPTEN__)
    return {System::Unknown, Client::Browser};
#elif defined(_WIN32)
    if (const char* marker = std::getenv("SteamDeck"); marker && is_deck(marker, {}, {}))
        return {System::SteamDeck, Client::Desktop};
    return {System::Windows, Client::Desktop};
#elif defined(__ANDROID__)
    return {System::Android, Client::Desktop};
#elif defined(__linux__)
    static const bool deck = [] {
        if (const char* marker = std::getenv("SteamDeck"); marker && is_deck(marker, {}, {}))
            return true;
        std::ifstream vendor("/sys/class/dmi/id/board_vendor"), model("/sys/class/dmi/id/product_name");
        std::string board, product;
        std::getline(vendor, board);
        std::getline(model, product);
        return is_deck({}, board, product);
    }();
    return {deck ? System::SteamDeck : System::Linux, Client::Desktop};
#elif defined(__APPLE__) && defined(__ENVIRONMENT_IPHONE_OS_VERSION_MIN_REQUIRED__)
    return {System::IOS, Client::Desktop};
#elif defined(__APPLE__)
    return {System::Mac, Client::Desktop};
#else
    return {System::Unknown, Client::Desktop};
#endif
}
inline constexpr unsigned Kind = 11;
inline constexpr std::size_t Capacity = 17; // 8 + 8 and a dedicated coordinator
struct Entry {
    Id member{};
    Badge badge{};
    Clock::time_point next{};
    bool extended = false;
};
struct Packet {
    Id target{};
    Bytes data;
};
class Room {
    std::mutex mutex_;
    Id match_{}, local_{}, host_{};
    Badge local_badge_ = native();
    std::array<Entry, Capacity> entries_{};
    Clock::time_point next_{};
    Entry* find(Id id) {
        for (auto& e : entries_)
            if (id && e.member == id)
                return &e;
        return nullptr;
    }
    void clear() {
        match_ = local_ = host_ = 0;
        entries_ = {};
        next_ = {};
    }
    void changed() {
        for (auto& e : entries_) {
            e.next = {};
            e.extended = false;
        }
    }

  public:
    void set_local(Badge badge) {
        std::lock_guard lock(mutex_);
        if (badge.valid() && badge != local_badge_) {
            local_badge_ = badge;
            if (auto* e = find(local_))
                e->badge = badge;
            changed();
        }
    }
    void reset(Id match) {
        std::lock_guard lock(mutex_);
        if (match_ == match)
            clear();
    }
    Badge get(Id id) {
        std::lock_guard lock(mutex_);
        auto* e = find(id);
        return e ? e->badge : Badge{};
    }
    Badge get(std::string_view text) {
        Id id{};
        if (text.empty())
            return {};
        const auto result = std::from_chars(text.data(), text.data() + text.size(), id);
        return result.ec == std::errc{} && result.ptr == text.data() + text.size() ? get(id) : Badge{};
    }
    // Called in the waiting room only. Member IDs survive changes of seat.
    void configure(Id match, Id local, Id host, std::span<const Id> current) {
        std::lock_guard lock(mutex_);
        if (!match || !local || !host || current.size() > Capacity) {
            clear();
            return;
        }
        if (match_ != match || local_ != local || host_ != host) {
            clear();
            match_ = match;
            local_ = local;
            host_ = host;
        }
        bool dirty = false;
        for (auto& e : entries_) {
            if (e.member && std::find(current.begin(), current.end(), e.member) == current.end()) {
                e = {};
                dirty = true;
            }
        }
        for (Id id : current) {
            if (!id || find(id))
                continue;
            for (auto& e : entries_)
                if (!e.member) {
                    e = {id, id == local ? local_badge_ : Badge{}};
                    dirty = true;
                    break;
                }
        }
        if (dirty)
            changed();
    }
    bool receive(Id sender, std::span<const std::uint8_t> b) {
        std::lock_guard lock(mutex_);
        if (!match_ || sender == local_ || b.size() < 8 || b[0] != 'D' || b[1] != 'K' || b[2] != 'I' || b[3] != 'D' ||
            b[4] != 1 || b[5] != Kind || !b[6] || b[6] > Capacity || b[7] != 0 ||
            b.size() != 8 + 10 * std::size_t(b[6]))
            return false;
        const bool owner = local_ == host_;
        if ((owner && b[6] != 1) || (!owner && sender != host_))
            return false;
        std::array<Entry*, Capacity> slots{};
        std::array<Badge, Capacity> values{};
        for (unsigned i = 0; i < b[6]; ++i) {
            unsigned k = 8 + i * 10;
            Id id{};
            for (unsigned j = 0; j < 8; ++j)
                id |= Id(b[k + j]) << (8 * j);
            Badge value{System(b[k + 8]), Client(b[k + 9])};
            auto* e = find(id);
            if (!e || !value.valid() || (owner && (sender != id || (e->badge.valid() && value != e->badge))) ||
                std::find(slots.begin(), slots.begin() + i, e) != slots.begin() + i)
                return false;
            slots[i] = e;
            values[i] = value;
        }
        for (unsigned i = 0; i < b[6]; ++i)
            if (slots[i]->member != local_ && slots[i]->badge != values[i]) {
                slots[i]->badge = values[i];
                if (owner)
                    changed();
            }
        return true;
    }
    Packet poll(Clock::time_point now) {
        std::lock_guard lock(mutex_);
        if (!match_ || now < next_ || !find(local_))
            return {};
        const bool owner = local_ == host_;
        for (auto& e : entries_) {
            if (!e.member || e.next > now || (owner ? e.member == local_ || !e.badge.valid() : e.member != local_))
                continue;
            Packet packet{owner ? e.member : host_, {'D', 'K', 'I', 'D', 1, Kind, 0, 0}};
            // Older clients reject a complete group containing an unknown system.
            // Keep the two sets separate under the same lobby-only rate limit.
            bool classic = false, consoles = false;
            if (owner)
                for (const auto& source : entries_)
                    if (source.badge.valid()) {
                        classic |= source.badge.system <= System::IOS;
                        consoles |= source.badge.system > System::IOS;
                    }
            const bool split = classic && consoles;
            for (const auto& source : entries_) {
                if (!source.badge.valid() || (!owner && source.member != local_))
                    continue;
                if (split && (source.badge.system > System::IOS) != e.extended)
                    continue;
                ++packet.data[6];
                for (unsigned j = 0; j < 8; ++j)
                    packet.data.push_back(std::uint8_t(source.member >> (8 * j)));
                packet.data.push_back(std::uint8_t(source.badge.system));
                packet.data.push_back(std::uint8_t(source.badge.client));
            }
            next_ = now + std::chrono::milliseconds(30);
            e.extended = split && !e.extended;
            e.next = e.extended ? now : now + std::chrono::seconds(3);
            return packet;
        }
        return {};
    }
};
inline Room room;
} // namespace dkr::platform_badge
