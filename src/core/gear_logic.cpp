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

namespace {

constexpr float kMinValidForwardRatio = 0.05f;
constexpr float kMaxValidForwardRatio = 25.0f;
constexpr float kMonotonicMargin = 1.005f;

bool forward_ratios_valid(std::span<const float> ratios, std::int32_t first, std::int32_t count) noexcept {
    if (first < 0 || count < first + 2) return false;
    if (static_cast<std::size_t>(count) > ratios.size()) return false;
    for (std::int32_t i = first; i < count; ++i) {
        const float r = ratios[static_cast<std::size_t>(i)];
        if (!std::isfinite(r) || r <= kMinValidForwardRatio || r >= kMaxValidForwardRatio) return false;
    }
    return true;
}

}  // namespace

bool has_non_monotonic_forward_ratios(std::span<const float> ratios, std::int32_t first, std::int32_t count) noexcept {
    if (!forward_ratios_valid(ratios, first, count)) return false;
    const auto begin = static_cast<std::size_t>(first);
    const auto end = static_cast<std::size_t>(count);
    for (std::size_t i = begin; i + 1u < end; ++i) {
        if (ratios[i] <= ratios[i + 1u] * kMonotonicMargin) return true;
    }
    return false;
}

bool repair_non_monotonic_forward_ratios(std::span<float> ratios, std::int32_t first, std::int32_t count) noexcept {
    if (!has_non_monotonic_forward_ratios(ratios, first, count)) return false;

    const auto begin = static_cast<std::size_t>(first);
    const auto end = static_cast<std::size_t>(count);
    const std::size_t last = end - 1u;

    // Locate the earliest forward gear that is not strictly shorter than every gear above it.
    std::size_t k = last;
    float suffix_max = ratios[last];
    for (std::size_t i = last; i-- > begin;) {
        const float r = ratios[i];
        if (r <= suffix_max * kMonotonicMargin) {
            k = i;
        }
        suffix_max = std::max(suffix_max, r);
    }

    float lo = ratios[k];
    for (std::size_t i = k + 1u; i < end; ++i) {
        lo = std::min(lo, ratios[i]);
    }

    float hi = 0.0f;
    if (k > begin) {
        hi = ratios[k - 1u];
        if (!(hi > lo * kMonotonicMargin)) {
            k = begin;
        }
    }
    if (k == begin) {
        hi = ratios[begin];
        lo = hi;
        for (std::size_t i = begin + 1u; i < end; ++i) {
            const float r = ratios[i];
            hi = std::max(hi, r);
            lo = std::min(lo, r);
        }
        if (!(hi > lo * kMonotonicMargin)) return false;
    }

    const float ratio_span = lo / hi;
    if (k > begin) {
        const std::size_t steps = end - k;
        for (std::size_t j = k; j < last; ++j) {
            const float t = static_cast<float>(j - (k - 1u)) / static_cast<float>(steps);
            ratios[j] = hi * std::pow(ratio_span, t);
        }
        ratios[last] = lo;
    } else {
        const std::size_t steps = last - begin;
        ratios[begin] = hi;
        for (std::size_t j = begin + 1u; j < last; ++j) {
            const float t = static_cast<float>(j - begin) / static_cast<float>(steps);
            ratios[j] = hi * std::pow(ratio_span, t);
        }
        ratios[last] = lo;
    }
    return true;
}

}  // namespace mt
