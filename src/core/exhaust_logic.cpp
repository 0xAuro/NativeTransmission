#include "core/exhaust_logic.hpp"

#include <cmath>

namespace mt {
namespace {

void maybe_trigger_flame(ExhaustController& self, ExhaustFlameMode flame_mode, std::uint32_t flame_interval_ms,
                         std::uint64_t now_ms, ExhaustOutput& out) {
    if (flame_mode == ExhaustFlameMode::Off || now_ms < self.next_flame_ms) return;
    out.trigger_flame = true;
    self.next_flame_ms = now_ms + std::clamp(flame_interval_ms, 100u, 1200u);
}

struct PopBurstParams {
    std::uint32_t chance_pct = 0;
    std::uint32_t p_lo = 0;
    std::uint32_t p_hi = 1;
    std::uint32_t burst_gap = 110;
    std::uint32_t burst_gap_max = 110;
    ExhaustFlameMode flame_mode = ExhaustFlameMode::Off;
    std::uint32_t flame_interval_ms = 320;
};

std::uint32_t pick_burst_gap(ExhaustController& self, const PopBurstParams& params) noexcept {
    if (params.burst_gap_max <= params.burst_gap) return params.burst_gap;
    const std::uint32_t span = params.burst_gap_max - params.burst_gap + 1u;
    return params.burst_gap + self.rand_below(span);
}

void start_pop_burst(ExhaustController& self, const PopBurstParams& params, std::uint64_t now_ms, ExhaustOutput& out) {
    self.mix_entropy(now_ms);
    const bool roll_ok = (params.chance_pct >= 100u) || (self.rand_below(100u) < params.chance_pct);
    if (!roll_ok) return;
    std::uint32_t chosen = params.p_lo;
    if (params.p_hi > params.p_lo) {
        const std::uint32_t span = params.p_hi - params.p_lo + 1u;
        chosen = params.p_lo + self.rand_below(span);
        // Re-roll once on an immediate repeat for 3+ value ranges (e.g. 1..3): keeps exact
        // uniform long-run distribution across [lo..hi] while breaking perceptually stuck streaks.
        if (span >= 3u && chosen == self.last_pop_count) {
            chosen = params.p_lo + self.rand_below(span);
        }
    }
    self.last_pop_count = chosen;
    if (chosen == 0u) return;
    out.trigger_pop = true;
    self.pending_shift_pops = (chosen > 1u) ? (chosen - 1u) : 0u;
    if (chosen > 1u) {
        self.next_shift_pop_ms = now_ms + pick_burst_gap(self, params);
    }
    maybe_trigger_flame(self, params.flame_mode, params.flame_interval_ms, now_ms, out);
}

void step_overrun_burble(ExhaustController& self, bool pops_on, bool burble_on, float burble_intensity,
                         std::uint32_t burble_duration_ms, float burble_min_rpm_pct, float burble_min_speed_mph,
                         std::uint32_t burble_max_pops, float min_pop_rpm, const PopBurstParams& burst, bool lifted,
                         bool clutch_or_neutral, float raw_rt, float rpm_share, float speed_mph, std::uint64_t now_ms,
                         ExhaustOutput& out) {
    if (burble_on && lifted && rpm_share >= burble_min_rpm_pct && speed_mph >= burble_min_speed_mph) {
        const std::uint64_t dur = std::clamp(burble_duration_ms, 200u, 3000u);
        self.burble_until_ms = now_ms + dur;
        self.burble_pops_left = std::clamp(burble_max_pops, 1u, 12u);
        self.next_burble_pop_ms = now_ms + 60u;
        out.trigger_lift = true;
        --self.burble_pops_left;
        maybe_trigger_flame(self, burst.flame_mode, burst.flame_interval_ms, now_ms, out);
    } else if (!burble_on && pops_on && lifted && !out.trigger_pop && self.pending_shift_pops == 0u &&
               rpm_share >= min_pop_rpm && (clutch_or_neutral || speed_mph >= 5.0f)) {
        start_pop_burst(self, burst, now_ms, out);
    } else if (!burble_on && !pops_on && burst.flame_mode != ExhaustFlameMode::Off && lifted && rpm_share >= 0.55f &&
               (clutch_or_neutral || speed_mph >= 5.0f)) {
        maybe_trigger_flame(self, burst.flame_mode, burst.flame_interval_ms, now_ms, out);
    }

    if (!burble_on || now_ms >= self.burble_until_ms || self.burble_pops_left == 0u) return;
    if (raw_rt >= 0.15f || rpm_share < burble_min_rpm_pct * 0.7f) {
        self.burble_until_ms = 0;
        self.burble_pops_left = 0;
    } else if (now_ms >= self.next_burble_pop_ms) {
        out.trigger_lift = true;
        --self.burble_pops_left;
        const float intensity = std::clamp(burble_intensity, 0.1f, 1.0f);
        // Higher intensity = shorter interval (95ms..340ms with organic jitter)
        const auto base_gap = static_cast<std::uint32_t>(340.0f - 245.0f * intensity);
        const std::uint32_t jitter = self.rand_below(90u);
        self.next_burble_pop_ms = now_ms + base_gap + jitter;
        maybe_trigger_flame(self, burst.flame_mode, burst.flame_interval_ms, now_ms, out);
    }
}

void step_exhaust_smoke(ExhaustController& self, ExhaustSmokeMode smoke_mode, bool clutch_or_neutral, float raw_rt,
                        float rpm_share, std::uint64_t now_ms, ExhaustOutput& out) {
    if (smoke_mode == ExhaustSmokeMode::Off || now_ms < self.next_smoke_ms) return;
    const bool free_rev_ok = (smoke_mode == ExhaustSmokeMode::FreeRev) && clutch_or_neutral && raw_rt >= 0.50f;
    const bool under_load_ok =
        (smoke_mode == ExhaustSmokeMode::UnderLoad) && !clutch_or_neutral && raw_rt >= 0.72f && rpm_share >= 0.35f;
    if (free_rev_ok || under_load_ok) {
        out.trigger_smoke = true;
        self.next_smoke_ms = now_ms + 180u;
    }
}

}  // namespace

ExhaustOutput ExhaustController::step(bool pops_on, bool burble_on, float burble_intensity,
                                      std::uint32_t burble_duration_ms, float burble_min_rpm_pct,
                                      float burble_min_speed_mph, ExhaustFlameMode flame_mode,
                                      std::uint32_t flame_interval_ms, ExhaustSmokeMode smoke_mode, bool is_electric,
                                      bool engine_running, bool limiter_pop, std::int32_t gear, float raw_rt, float rpm,
                                      float top_rpm, float road_speed_ms, bool clutch_or_neutral, std::uint64_t now_ms,
                                      float pop_min_rpm_pct, float pop_chance, std::uint32_t pop_min,
                                      std::uint32_t pop_max, std::uint32_t pop_interval_ms,
                                      std::uint32_t burble_max_pops, std::uint32_t pop_interval_max_ms) {
    ExhaustOutput out{};
    if (is_electric || !engine_running || top_rpm <= 100.0f) {
        prev_rt = raw_rt;
        prev_gear = gear;
        pending_shift_pops = 0;
        burble_until_ms = 0;
        burble_pops_left = 0;
        return out;
    }

    const float rpm_share = std::clamp(rpm / top_rpm, 0.0f, 1.3f);
    const float speed_mph = road_speed_ms * 2.2369363f;
    const bool shifted = (prev_gear > 0 && gear > 0 && gear != prev_gear);
    const bool lifted = (prev_rt >= 0.35f && raw_rt <= 0.08f);
    const float min_pop_rpm = std::clamp(pop_min_rpm_pct, 0.30f, 0.95f);
    const auto chance_pct = static_cast<std::uint32_t>(std::lround(std::clamp(pop_chance, 0.10f, 1.0f) * 100.0f));
    const std::uint32_t p_lo = std::min(pop_min, 6u);
    const std::uint32_t gap_lo = std::clamp(pop_interval_ms, 50u, 300u);
    const std::uint32_t gap_hi =
        (pop_interval_max_ms > 0u) ? std::clamp(std::max(gap_lo, pop_interval_max_ms), 50u, 300u) : gap_lo;
    const PopBurstParams burst{
        chance_pct, p_lo, std::clamp(std::max(p_lo, pop_max), 1u, 6u), gap_lo, gap_hi, flame_mode, flame_interval_ms};

    // 1. High-RPM upshift / downshift pop burst (0x5f6b9093 = loud bang + native/mod-shop flame)
    if (shifted) {
        if (pops_on && rpm_share >= min_pop_rpm) {
            start_pop_burst(*this, burst, now_ms, out);
        } else if (!pops_on && flame_mode != ExhaustFlameMode::Off && rpm_share >= 0.60f) {
            maybe_trigger_flame(*this, flame_mode, flame_interval_ms, now_ms, out);
        }
    }
    if (pops_on && pending_shift_pops > 0 && now_ms >= next_shift_pop_ms) {
        out.trigger_pop = true;
        --pending_shift_pops;
        next_shift_pop_ms = now_ms + pick_burst_gap(*this, burst);
        maybe_trigger_flame(*this, flame_mode, flame_interval_ms, now_ms, out);
    }

    // 2. Hard rev limiter pop & supplemental limiter flames
    if (limiter_pop) {
        if (pops_on && (chance_pct >= 100u || rand_below(100u) < chance_pct)) {
            out.trigger_pop = true;
            maybe_trigger_flame(*this, flame_mode, flame_interval_ms, now_ms, out);
        } else if (!pops_on && flame_mode != ExhaustFlameMode::Off) {
            maybe_trigger_flame(*this, flame_mode, flame_interval_ms, now_ms, out);
        }
    }

    // 3. Overrun burble & lift-off pops
    step_overrun_burble(*this, pops_on, burble_on, burble_intensity, burble_duration_ms, burble_min_rpm_pct,
                        burble_min_speed_mph, burble_max_pops, min_pop_rpm, burst, lifted, clutch_or_neutral, raw_rt,
                        rpm_share, speed_mph, now_ms, out);

    // 4. Exhaust smoke (diesel / heavy revving)
    step_exhaust_smoke(*this, smoke_mode, clutch_or_neutral, raw_rt, rpm_share, now_ms, out);

    prev_rt = raw_rt;
    prev_gear = gear;
    return out;
}

}  // namespace mt
