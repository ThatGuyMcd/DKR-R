#pragma once
#include "legacy_character_materialize.hpp"
#include <optional>
#include <functional>

namespace dkr::mods {
// Selection identity is independent of both native behaviour ID and asset ID.
// Human selections persist; AI identities belong only to the current race.
// Bosses, ghosts and arbitrary menu props never inherit an AI selection.
class CharacterRoster {
  public:
    explicit CharacterRoster(std::shared_ptr<const CharacterNamespace> assets);
    void request(unsigned slot, const std::string& id);
    void clear_active();
    void set_duplicate_policy(bool enabled) {
        allow_duplicates_ = enabled;
    }
    void commit(std::span<const std::uint8_t> native_characters, unsigned human_count);
    void clear_ai();
    void scene_humans(unsigned human_count);
    void assign_ai(std::span<std::uint8_t> native, unsigned humans, unsigned racers,
                   std::span<const std::uint8_t> unlocked, const std::function<unsigned(unsigned)>& random);
    std::optional<unsigned> header(unsigned player, unsigned native_header) const;
    const std::string& active(unsigned slot) const;
    const AllocatedCharacter* entry(unsigned slot) const;
    // What a human confirmed, also while the current scene seats fewer humans
    // (entry is empty then).
    const AllocatedCharacter* human(unsigned slot) const {
        const auto found = slot < humans_.size() ? indexes_.find(humans_[slot]) : indexes_.end();
        return found == indexes_.end() ? nullptr : &assets_->characters[found->second];
    }
    // Human racers of the current race, so entry index 4 (a computer racer in
    // retail) can also be the fifth player.
    unsigned humans() const {
        return scene_humans_;
    }
    bool ai(unsigned slot) const {
        return slot < 8 && ai_[slot];
    }
    Bytes checkpoint() const;
    CharacterRoster stage_checkpoint(View) const;

  private:
    std::shared_ptr<const CharacterNamespace> assets_;
    std::map<std::string, unsigned> indexes_; // immutable, reconstructed from the admitted namespace
    std::array<std::string, 8> requested_{}, humans_{};
    unsigned scene_humans_ = 0;
    std::array<std::string, 8> active_{};
    std::array<bool, 8> ai_{};
    bool allow_duplicates_ = false;
};
} // namespace dkr::mods
