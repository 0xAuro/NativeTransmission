// Which gearbox is the player's: the one whose throttle follows the pad's RT.
// Ported from Manual-6's mod.rs (Finder) by jackonick, GPL-3.0-or-later.
//
// Each gearbox update is evidence: a partly pressed trigger the throttle
// follows is strong (+3), a full or released one it agrees with weak (+1:
// parked cars agree with a released trigger, cars on the gas with a full one),
// any disagreement costs kNeeded (the player only 4). The player keeps its
// place until its own evidence fails, so a moment where every car looks alike
// (a red light) changes nothing. Fixed storage: no allocation on the physics
// thread. Not thread-safe; the caller decides how updates reach it.
#pragma once

#include <array>
#include <cstdint>

#include "core/gear_logic.hpp"

namespace mt {

class PlayerDetect {
public:
    static constexpr std::uint32_t kNeeded = 20;      // score that makes a candidate the player
    static constexpr std::uint32_t kPlayerCost = 4;   // what a disagreement costs the player
    static constexpr std::uint64_t kForgetMs = 2000;  // a gearbox not updated this long is dropped
    static constexpr std::size_t kCapacity = 128;     // gearboxes tracked at once

    // `gearbox` identifies the gearbox (its address), `throttle` the update's,
    // `rt` the pad's right trigger, `cut` whether the game may be holding the
    // throttle shut itself (see throttle_may_be_cut). Whether it is the player's.
    bool observe(std::uint64_t gearbox, float throttle, float rt, bool cut, std::uint64_t now_ms);

    // Refresh the current player's timestamp and score while triggers are remapped
    // or LT drives reverse, so kForgetMs never drops the car mid-manoeuvre.
    void keep_alive(std::uint64_t gearbox, std::uint64_t now_ms);

    // Refresh all candidate timestamps (e.g. when resuming from Pause Menu so
    // pause duration never triggers kForgetMs expiry on the player's car).
    void refresh_all(std::uint64_t now_ms) {
        for (auto& c : candidates_) {
            if (c.gearbox != 0) c.seen = now_ms;
        }
    }

    // Forget all tracked gearboxes (e.g. when exiting or switching vehicles).
    void reset() {
        candidates_ = {};
        player_ = 0;
    }

    std::uint64_t player() const { return player_; }

private:
    struct Candidate {
        std::uint64_t gearbox = 0;  // 0 = empty slot
        std::uint32_t score = 0;
        std::uint64_t seen = 0;
        bool active_match = false;  // matched a pressed trigger (rt > 0.05) since last reset to 0
    };

    void expire_stale(std::uint64_t now_ms);
    Candidate* find_or_allocate(std::uint64_t gearbox, std::uint64_t now_ms);
    void maybe_promote_player(const Candidate& candidate);

    std::array<Candidate, kCapacity> candidates_{};
    std::uint64_t player_ = 0;
};

// Whether the game may be holding the throttle shut itself: a shift under way
// or revs at the limiter (95% of top or more).
bool throttle_may_be_cut(const GearboxView& b, const EngineReading& e);

}  // namespace mt
