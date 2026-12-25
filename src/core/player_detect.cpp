#include "core/player_detect.hpp"

#include <algorithm>
#include <cmath>

namespace mt {
namespace {

int compute_throttle_gain(float throttle, float rt, bool cut) {
    int gain = 0;
    if (rt > 0.05f && rt < 0.95f) {
        gain = std::fabs(throttle - rt) < 0.1f ? 3 : -1;
    } else if (rt <= 0.05f) {
        gain = throttle < 0.05f ? 1 : (throttle > 0.3f ? -1 : 0);
    } else {
        gain = throttle > 0.9f ? 1 : -1;
    }
    // A shut throttle under a pressed trigger is the game's doing while it shifts or limits.
    if (gain < 0 && cut && throttle < 0.05f) gain = 0;
    return gain;
}

}  // namespace

void PlayerDetect::expire_stale(std::uint64_t now) {
    // Forget gearboxes not seen for a while; the player goes with its slot.
    bool player_kept = false;
    for (auto& c : candidates_) {
        if (c.gearbox != 0 && now > c.seen && now - c.seen >= kForgetMs) c = {};
        if (c.gearbox != 0 && c.gearbox == player_) player_kept = true;
    }
    if (!player_kept) player_ = 0;
}

PlayerDetect::Candidate* PlayerDetect::find_or_allocate(std::uint64_t gearbox, std::uint64_t now) {
    Candidate* empty = nullptr;
    Candidate* oldest = nullptr;
    for (auto& k : candidates_) {
        if (k.gearbox == gearbox) return &k;
        if (k.gearbox == 0) {
            if (!empty) empty = &k;
        } else if (k.gearbox != player_ && (!oldest || k.seen < oldest->seen)) {
            oldest = &k;
        }
    }
    Candidate* slot = empty ? empty : oldest;
    if (!slot) return nullptr;  // full of the player alone: cannot happen with kCapacity > 1
    *slot = {gearbox, 0, now};
    return slot;
}

void PlayerDetect::maybe_promote_player(const Candidate& c) {
    if (player_ == c.gearbox && c.score < kNeeded / 2) player_ = 0;
    if (player_ != 0 || c.score < kNeeded || !c.active_match) return;
    std::uint32_t best = 0;
    for (const auto& k : candidates_) {
        if (k.gearbox != 0 && k.active_match) best = std::max(best, k.score);
    }
    if (c.score >= best) player_ = c.gearbox;
}

bool PlayerDetect::observe(std::uint64_t gearbox, float throttle, float rt, bool cut, std::uint64_t now) {
    expire_stale(now);
    const int gain = compute_throttle_gain(throttle, rt, cut);
    Candidate* c = find_or_allocate(gearbox, now);
    if (!c) return false;

    // The player loses its place slowly (a stray update), a stranger at once.
    const std::uint32_t cost = player_ == gearbox ? kPlayerCost : kNeeded;
    c->seen = now;
    if (gain > 0) {
        c->score = std::min(c->score + static_cast<std::uint32_t>(gain), kNeeded * 4);
        if (rt > 0.05f) c->active_match = true;
    } else if (gain < 0) {
        c->score = c->score > cost ? c->score - cost : 0;
        if (c->score == 0) c->active_match = false;
    }
    maybe_promote_player(*c);
    return player_ == gearbox;
}

void PlayerDetect::keep_alive(std::uint64_t gearbox, std::uint64_t now) {
    if (gearbox == 0 || player_ != gearbox) return;
    for (auto& c : candidates_) {
        if (c.gearbox == gearbox) {
            c.seen = now;
            c.score = std::max(c.score, kNeeded * 2);
            return;
        }
    }
}

bool throttle_may_be_cut(const GearboxView& b, const EngineReading& e) {
    return b.engaged != b.wanted || (e.top > 0.0f && e.speed >= 0.95f * e.top);
}

}  // namespace mt
