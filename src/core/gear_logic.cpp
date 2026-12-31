#include "core/gear_logic.hpp"

#include <algorithm>
#include <cmath>

namespace mt {

bool is_sane(const GearboxView& b) {
    return b.count >= 2 && b.count <= 16 && b.first >= 0 && b.first < b.count && b.engaged >= 0 &&
           b.engaged < b.count && b.highest < b.count && b.lowest >= 0 && b.lowest <= b.highest &&
           std::isfinite(b.final_drive) && b.final_drive > 0.01f && b.final_drive < 50.0f;
}

std::int32_t driver_gear(const GearboxView& b) {
    if (b.reverse >= 0 && b.engaged == b.reverse) return -1;
    if (b.engaged < b.first) return 0;
    return b.engaged - b.first + 1;
}

bool is_trusted(const EngineReading& e, float engaged_ratio) {
    return std::isfinite(engaged_ratio) && std::isfinite(e.idle) && std::isfinite(e.top) && std::isfinite(e.speed) &&
           engaged_ratio > 0.0f && e.top > e.idle && e.idle > 0.0f && e.speed >= 0.0f && e.speed <= 1.5f * e.top;
}

std::optional<float> revs_share_after(const GearboxView& b, std::span<const float> ratios, const EngineReading& e,
                                      std::int32_t to) {
    if (b.engaged < 0 || static_cast<std::size_t>(b.engaged) >= ratios.size()) return std::nullopt;
    if (to < 0 || static_cast<std::size_t>(to) >= ratios.size()) return std::nullopt;
    const float now = ratios[static_cast<std::size_t>(b.engaged)];
    const float r = ratios[static_cast<std::size_t>(to)];
    if (!is_trusted(e, now) || !(r > 0.0f)) return std::nullopt;
    const float share = e.speed * r / now / e.top;
    if (!std::isfinite(share)) return std::nullopt;
    return share;
}

GearChoice decide(const GearboxView& b, std::int32_t held, std::int32_t pending, float over_rev_limit,
                  std::span<const float> ratios, const EngineReading& e) {
    return decide(b, held, pending, over_rev_limit, [&](std::int32_t g) { return revs_share_after(b, ratios, e, g); });
}

GearLimits limits_for(const GearboxView& b, std::int32_t gear) {
    if (b.reverse >= 0 && b.reverse < b.first && gear == b.reverse) {
        return {b.reverse, std::min(b.lowest, b.reverse)};
    }
    const std::int32_t lo = std::max(b.lowest, b.first);
    const std::int32_t hi = std::max(b.highest, b.first);
    gear = std::clamp(gear, lo, std::max(lo, hi));
    return {gear, gear};
}

bool should_snap_manual_shift(bool fast_manual_shifts, bool shift_throttle_cut, std::uint32_t shift_cut_ms,
                              std::int32_t engaged_gear, std::int32_t target_gear, std::uint64_t shift_req_ms,
                              std::uint64_t now_ms) noexcept {
    if (target_gear == engaged_gear) return false;
    if (fast_manual_shifts) return true;
    if (!shift_throttle_cut || target_gear <= engaged_gear) return false;
    if (shift_req_ms == 0u || now_ms < shift_req_ms) return false;
    return (now_ms - shift_req_ms) >= static_cast<std::uint64_t>(shift_cut_ms);
}

}  // namespace mt
