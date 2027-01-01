// Gear decisions, as pure functions of numbers read from the game.
// Ported from Manual-6's mod.rs (decide, limits, Box_::sane) by jackonick,
// GPL-3.0-or-later. What the numbers mean: docs/facts/manual-6-method.md.
#pragma once

#include <cstdint>
#include <optional>
#include <span>

namespace mt {

// A gearbox as read at the gearbox update's entry (gear indices, not driver gears).
struct GearboxView {
    std::int32_t engaged = 0;   // index in gear now
    std::int32_t wanted = 0;    // index the game is shifting to
    std::int32_t count = 0;     // number of indices (reverse + forwards)
    std::int32_t highest = 0;   // highest allowed (the game's own, mission caps)
    std::int32_t lowest = 0;    // lowest allowed
    std::int32_t reverse = -1;  // reverse index, -1 for none
    std::int32_t first = 0;     // first forward index
    float final_drive = 1.0f;   // final drive ratio (validated in is_sane)

    std::int32_t top() const { return count - 1; }
};

// The gearbox update's engine arguments. Speeds in rad/s.
struct EngineReading {
    float throttle = 0.0f;  // xmm1, 0..1
    float idle = 0.0f;      // xmm2
    float top = 0.0f;       // xmm3: the rev limiter ("redline")
    float speed = 0.0f;     // 5th argument: engine speed now
};

// Whether this looks like a gearbox with a forward range to pick in.
bool is_sane(const GearboxView& b);

// The gear a driver reads: -1 reverse, 0 neutral, 1.. forward gears.
std::int32_t driver_gear(const GearboxView& b);

// Whether the engine numbers look like an engine turning in a forward gear,
// so revs after a shift can be predicted from them.
bool is_trusted(const EngineReading& e, float engaged_ratio);

// Revs in gear `to` at the present road speed, as a share of top: they scale
// with the ratio (the wheels turn as fast in either gear). nullopt when the
// numbers are untrusted, `to` is out of range or its ratio is not forward.
std::optional<float> revs_share_after(const GearboxView& b, std::span<const float> ratios, const EngineReading& e,
                                      std::int32_t to);

struct GearChoice {
    std::int32_t gear = 0;     // index to hold
    std::int32_t refused = 0;  // downshifts refused for over-revving
    bool operator==(const GearChoice&) const = default;
};

// The gear to hold after `pending` shifts (+ up, - down). `held` is the gear
// held so far, or anything outside [first, top] for none (then the engaged
// gear, at least first). Up stops at top, down at first; a downshift landing
// above `over_rev_limit` x top revs is refused. `revs(g)` gives gear g's revs
// share (std::optional<float>, nullopt = unknown = allowed).
template <class RevsFn>
GearChoice decide(const GearboxView& b, std::int32_t held, std::int32_t pending, float over_rev_limit, RevsFn&& revs) {
    const bool has_rev = b.reverse >= 0 && b.reverse < b.first;
    auto valid_gear = [&](std::int32_t g) { return (has_rev && g == b.reverse) || (g >= b.first && g <= b.top()); };
    GearChoice c;
    c.gear = valid_gear(held) ? held : (valid_gear(b.engaged) ? b.engaged : b.first);
    for (; pending > 0; --pending) {
        if (has_rev && c.gear == b.reverse)
            c.gear = b.first;
        else if (c.gear < b.top())
            ++c.gear;
    }
    for (; pending < 0; ++pending) {
        if (has_rev && c.gear == b.reverse) continue;
        if (c.gear <= b.first) {
            if (has_rev) c.gear = b.reverse;
            continue;
        }
        const std::optional<float> r = revs(c.gear - 1);
        if (over_rev_limit > 0.0f && r && *r > over_rev_limit) {
            ++c.refused;
        } else {
            --c.gear;
        }
    }
    return c;
}

// decide() with revs predicted from the ratio table and engine reading.
GearChoice decide(const GearboxView& b, std::int32_t held, std::int32_t pending, float over_rev_limit,
                  std::span<const float> ratios, const EngineReading& e);

struct GearLimits {
    std::int32_t highest = 0;
    std::int32_t lowest = 0;
    bool operator==(const GearLimits&) const = default;
};

// The limits to write for the update: the held gear inside what the game
// itself allows (mission caps win); in first, reverse stays reachable so
// forward gears lock out reverse so braking only holds the brakes.
GearLimits limits_for(const GearboxView& b, std::int32_t gear);

// Returns true when a manual gear change should snap `gb::kEngaged` and `gb::kWanted`
// directly to `target_gear` instead of waiting out the game's built-in ~150-250 ms
// mechanical shift pause:
//   - Always true when `fast_manual_shifts` is On (overrides Shift Throttle Cut).
//   - On manual upshifts with `shift_throttle_cut` On, snaps once `shift_cut_ms` has
//     elapsed since `shift_req_ms`, so short durations (e.g. 20 ms) complete promptly.
bool should_snap_manual_shift(bool fast_manual_shifts, bool shift_throttle_cut, std::uint32_t shift_cut_ms,
                              std::int32_t engaged_gear, std::int32_t target_gear, std::uint64_t shift_req_ms,
                              std::uint64_t now_ms) noexcept;

// Returns true when forward gear ratios in [first, count) are valid finite positive numbers
// but fail strict monotonic decrease (i.e. some lower gear is longer than or equal to a higher
// gear, such as when a transmission upgrade appends gears without shortening the old top gear).
bool has_non_monotonic_forward_ratios(std::span<const float> ratios, std::int32_t first, std::int32_t count) noexcept;

// Repairs a non-monotonic forward gear ratio array in-place using a smooth geometric bridge
// from the last healthy lower gear down to the tallest top-gear ratio (preserving untouched
// lower gears and top speed). Returns true iff ratios were modified; leaves healthy or
// non-positive/corrupt tables untouched.
bool repair_non_monotonic_forward_ratios(std::span<float> ratios, std::int32_t first, std::int32_t count) noexcept;

}  // namespace mt
