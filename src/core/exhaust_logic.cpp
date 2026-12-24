#include "core/exhaust_logic.hpp"

namespace mt {

ExhaustOutput ExhaustController::step(bool pops_on, bool burble_on, float burble_intensity,
                                      std::uint32_t burble_duration_ms, float burble_min_rpm_pct,
                                      float burble_min_speed_mph, ExhaustFlameMode flame_mode,
                                      std::uint32_t flame_interval_ms, ExhaustSmokeMode smoke_mode,
                                      bool is_electric, bool engine_running, bool limiter_pop,
                                      std::int32_t gear, float raw_rt, float rpm, float top_rpm,
                                      float road_speed_ms, bool clutch_or_neutral, std::uint64_t now_ms,
                                      float pop_min_rpm_pct, float pop_chance,
                                      std::uint32_t pop_min, std::uint32_t pop_max,
                                      std::uint32_t pop_interval_ms, float flame_chance,
                                      std::uint32_t burble_max_pops,
                                      std::uint32_t flame_pop_min, std::uint32_t flame_pop_max,
                                      std::uint32_t flame_pop_interval_ms,
                                      float flame_min_rpm_pct, float flame_pop_chance) {
    ExhaustOutput out{};
    if (is_electric || !engine_running || top_rpm <= 100.0f) {
        prev_rt = raw_rt;
        prev_gear = gear;
        pending_shift_pops = 0;
        pending_flame_pops = 0;
        burble_until_ms = 0;
        burble_pops_left = 0;
        return out;
    }

    const float rpm_share = std::clamp(rpm / top_rpm, 0.0f, 1.3f);
    const float speed_mph = road_speed_ms * 2.2369363f;
    const std::uint32_t flame_pct = static_cast<std::uint32_t>(std::clamp(flame_chance, 0.05f, 1.0f) * 100.0f + 0.5f);
    auto maybe_flame = [&]() {
        if (flame_mode == ExhaustFlameMode::Off || now_ms < next_flame_ms) return;
        if (flame_pct >= 100u || (next_rand() % 100u) < flame_pct) {
            out.trigger_flame = true;
            next_flame_ms = now_ms + std::clamp(flame_interval_ms, 100u, 1200u);
        }
    };

    const float fl_min_rpm = std::clamp(flame_min_rpm_pct, 0.30f, 0.95f);
    const std::uint32_t fl_pop_pct =
        static_cast<std::uint32_t>(std::clamp(flame_pop_chance, 0.10f, 1.0f) * 100.0f + 0.5f);
    const std::uint32_t fl_lo = std::clamp(flame_pop_min, 1u, 6u);
    const std::uint32_t fl_hi = std::clamp(std::max(fl_lo, flame_pop_max), 1u, 6u);
    const std::uint32_t fl_gap = std::clamp(flame_pop_interval_ms, 50u, 300u);
    auto emit_flame_tune_pop = [&]() {
        // Option B mixed audio:
        // - Flame Chance % hit: loud native bang (0x5f6b9093 + car's own/mod-shop flame) + optional PTFX.
        // - Non-flame pop: audio-only crackle (0xd09ae492, zero flames).
        maybe_flame();
        if (out.trigger_flame) {
            out.trigger_pop = true;
        } else {
            out.trigger_lift = true;
        }
    };

    auto start_flame_pop_burst = [&]() {
        if (flame_mode == ExhaustFlameMode::Off) return;
        if (fl_pop_pct < 100u && (next_rand() % 100u) >= fl_pop_pct) return;
        const std::uint32_t chosen = (fl_hi > fl_lo) ? (fl_lo + (next_rand() % (fl_hi - fl_lo + 1u))) : fl_lo;
        emit_flame_tune_pop();
        if (chosen > 1u) {
            pending_flame_pops = chosen - 1u;
            next_flame_pop_ms = now_ms + fl_gap;
        }
    };

    // 1. High-RPM upshift / downshift pop burst (random count within [pop_min..pop_max])
    const bool shifted = (prev_gear > 0 && gear > 0 && gear != prev_gear);
    const float min_pop_rpm = std::clamp(pop_min_rpm_pct, 0.30f, 0.95f);
    const std::uint32_t chance_pct = static_cast<std::uint32_t>(std::clamp(pop_chance, 0.10f, 1.0f) * 100.0f + 0.5f);
    const std::uint32_t p_lo = std::clamp(pop_min, 1u, 6u);
    const std::uint32_t p_hi = std::clamp(std::max(p_lo, pop_max), 1u, 6u);
    const std::uint32_t burst_gap = std::clamp(pop_interval_ms, 50u, 300u);
    if (shifted) {
        if (pops_on && rpm_share >= min_pop_rpm) {
            const bool roll_ok = (chance_pct >= 100u) || ((next_rand() % 100u) < chance_pct);
            if (roll_ok) {
                const std::uint32_t chosen = (p_hi > p_lo) ? (p_lo + (next_rand() % (p_hi - p_lo + 1u))) : p_lo;
                out.trigger_pop = true;
                if (chosen > 1u) {
                    pending_shift_pops = chosen - 1u;
                    next_shift_pop_ms = now_ms + burst_gap;
                }
                maybe_flame();
            }
        } else if (!pops_on && flame_mode != ExhaustFlameMode::Off && rpm_share >= fl_min_rpm) {
            start_flame_pop_burst();
        }
    }

    // Drain remaining pops in the shift burst or standalone flame-tune burst
    if (pops_on && pending_shift_pops > 0 && now_ms >= next_shift_pop_ms) {
        out.trigger_pop = true;
        --pending_shift_pops;
        next_shift_pop_ms = now_ms + burst_gap;
        maybe_flame();
    }
    if (flame_mode != ExhaustFlameMode::Off && pending_flame_pops > 0 && now_ms >= next_flame_pop_ms) {
        --pending_flame_pops;
        next_flame_pop_ms = now_ms + fl_gap;
        emit_flame_tune_pop();
    }

    // 2. Hard rev limiter pop & standalone limiter flames
    if (limiter_pop) {
        if (pops_on && (chance_pct >= 100u || (next_rand() % 100u) < chance_pct)) {
            out.trigger_pop = true;
            maybe_flame();
        } else if (!pops_on && flame_mode != ExhaustFlameMode::Off &&
                   (fl_pop_pct >= 100u || (next_rand() % 100u) < fl_pop_pct)) {
            emit_flame_tune_pop();
        }
    }

    // 3. Overrun burble on throttle lift (uses pure lift-audio event 0xd09ae492),
    //    plus standalone lift-off pop+flame bursts when Exhaust Flames is enabled without Overrun Burble.
    const bool lifted = (prev_rt >= 0.35f && raw_rt <= 0.08f);
    if (burble_on && lifted && rpm_share >= burble_min_rpm_pct && speed_mph >= burble_min_speed_mph) {
        const std::uint64_t dur = std::clamp(burble_duration_ms, 200u, 3000u);
        burble_until_ms = now_ms + dur;
        burble_pops_left = std::clamp(burble_max_pops, 1u, 12u);
        next_burble_pop_ms = now_ms + 60u;
        out.trigger_lift = true;
        --burble_pops_left;
        maybe_flame();
    } else if (!burble_on && flame_mode != ExhaustFlameMode::Off && lifted &&
               rpm_share >= fl_min_rpm &&
               (clutch_or_neutral || speed_mph >= 5.0f)) {
        start_flame_pop_burst();
    }

    if (burble_on && now_ms < burble_until_ms && burble_pops_left > 0u) {
        if (raw_rt >= 0.15f || rpm_share < burble_min_rpm_pct * 0.7f) {
            burble_until_ms = 0;
            burble_pops_left = 0;
        } else if (now_ms >= next_burble_pop_ms) {
            out.trigger_lift = true;
            --burble_pops_left;
            const float intensity = std::clamp(burble_intensity, 0.1f, 1.0f);
            // Higher intensity = shorter interval (95ms..340ms with organic jitter)
            const std::uint32_t base_gap = static_cast<std::uint32_t>(340.0f - 245.0f * intensity);
            const std::uint32_t jitter = next_rand() % 90u;
            next_burble_pop_ms = now_ms + base_gap + jitter;
            maybe_flame();
        }
    }

    // 4. Exhaust smoke (diesel / heavy revving)
    if (smoke_mode != ExhaustSmokeMode::Off && now_ms >= next_smoke_ms) {
        const bool free_rev_ok = (smoke_mode == ExhaustSmokeMode::FreeRev) && clutch_or_neutral && raw_rt >= 0.50f;
        const bool under_load_ok = (smoke_mode == ExhaustSmokeMode::UnderLoad) && !clutch_or_neutral &&
                                   raw_rt >= 0.72f && rpm_share >= 0.35f;
        if (free_rev_ok || under_load_ok) {
            out.trigger_smoke = true;
            next_smoke_ms = now_ms + 180u;
        }
    }

    prev_rt = raw_rt;
    prev_gear = gear;
    return out;
}

}  // namespace mt
