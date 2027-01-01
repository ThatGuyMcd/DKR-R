#pragma once
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <vector>
#include "../vehicle_lighting/road_wheels.hpp"
#include <array>
#include <cstring>
#include <span>

namespace dkr::runtime::vehicles {
// A private camera rebuilds the world display list from a retained frame.
// Reuse the complete, immutable custom-car packet for this object/view only.
// No access to the running World or its mutable selection and wheel state.
class CameraCars {
    using Memory = lighting::road_wheels::Memory;
    static constexpr std::array<unsigned, 21> kinds{0,  7,  8,  13, 9,  14, 10, 15, 11, 16, 17,
                                                    18, 19, 20, 21, 22, 23, 24, 25, 12, 1};
    using Packet = std::array<std::array<unsigned, 2>, kinds.size()>;
    std::array<Packet, 8> cars_{};
    std::size_t count_ = 0;
    unsigned holder_ = 0, owner_ = 0, wheel_ = 0, lod_ = 0;
    bool hidden_ = false, failed_ = false;
    CameraCars* previous_ = nullptr;
    static inline thread_local CameraCars* current_ = nullptr;

    void append(Memory& memory, unsigned kind, unsigned object) {
        memory.marker(holder_, kind, object);
    }

  public:
    CameraCars(std::span<const std::uint8_t> frame, unsigned first, unsigned end, unsigned holder) : holder_(holder) {
        previous_ = current_;
        current_ = this;
        if (!holder || first >= end || end > frame.size() || ((first | end) & 7U))
            return;
        for (std::size_t pos = first; pos + sizeof(Packet) <= end && count_ < cars_.size(); pos += 8) {
            unsigned command;
            std::memcpy(&command, frame.data() + pos, sizeof(command));
            if (command != 0xb0ca0000U)
                continue;
            Packet packet;
            std::memcpy(&packet, frame.data() + pos, sizeof(packet));
            bool valid = true;
            for (std::size_t i = 0; i < packet.size(); ++i) {
                valid &= packet[i][0] == (0xb0ca0000U | kinds[i]);
                packet[i][0] = kinds[i];
            }
            const auto object = packet.back()[1];
            if (!valid || !(packet[0][1] & 255U) || object < 0x80000000U || object > 0x807fff94U || (object & 3U))
                continue;
            cars_[count_++] = packet;
            pos += sizeof(Packet) - 8;
        }
    }
    CameraCars(const CameraCars&) = delete;
    CameraCars& operator=(const CameraCars&) = delete;
    ~CameraCars() {
        current_ = previous_;
    }
    bool balanced() const {
        return !failed_ && owner_ == 0 && wheel_ == 0;
    }
    // The road-wheel hooks already bracket model and attachment draws in
    // both camera kernels. Consume only scopes belonging to a captured kart.
    static void reject() {
        if (current_)
            current_->failed_ = true;
    }
    static bool handle(std::span<std::uint8_t> ram, unsigned event, unsigned object) {
        auto* pass = current_;
        if (!pass || !pass->count_)
            return false;
        Memory g(ram);
        if (event == 200 && !pass->owner_) {
            for (std::size_t i = 0; i < pass->count_; ++i) {
                auto packet = pass->cars_[i];
                if (packet.back()[1] != object)
                    continue;
                const auto lod = g.get(object + 0x3a, 1);
                if (lod > 31 || g.get(object + 0x48, 2) != 1)
                    return false;
                const unsigned model = std::min(lod, 4U);
                packet[0][1] = (packet[0][1] & 0xff0000ffU) | (lod << 8) | (model << 16);
                g.markers(pass->holder_, packet);
                pass->owner_ = object;
                pass->lod_ = lod;
                ram[(object - 0x80000000U + 0x3aU) ^ 3U] = static_cast<std::uint8_t>(model);
                return true;
            }
        }
        if (!pass->owner_)
            return false;
        if (event == 201 && object == pass->owner_ && !pass->wheel_) {
            pass->append(g, 2, object);
            ram[(object - 0x80000000U + 0x3aU) ^ 3U] = static_cast<std::uint8_t>(pass->lod_);
            pass->owner_ = 0;
            return true;
        }
        if (event == 202 && object && !pass->wheel_) {
            const auto points = g.get(pass->owner_ + 0x60);
            pass->hidden_ = false;
            if (points && g.get(points) >= 4 && g.get(points) <= 10)
                for (unsigned i = 0; i < 4; ++i)
                    pass->hidden_ |= g.get(points + 4 + i * 4) == object;
            pass->append(g, pass->hidden_ ? 3 : 5, object);
            pass->wheel_ = object;
            return true;
        }
        if (event == 203 && object && object == pass->wheel_) {
            pass->append(g, pass->hidden_ ? 4 : 6, object);
            pass->wheel_ = 0;
            return true;
        }
        return false;
    }
};
} // namespace dkr::runtime::vehicles
