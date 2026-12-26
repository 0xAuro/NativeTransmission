// Pure exhaust audio/visual state machines (no Win32 / VISE):
// Shift pops & bangs, Overrun burble on throttle lift (with full tunables),
// Exhaust flame batching/windowing, and Exhaust smoke triggers.
#pragma once

#include <algorithm>
#include <cstdint>

#include "core/config.hpp"

namespace mt {

struct ExhaustOutput {
    bool trigger_pop = false;    // native exhaust pop event (0x5f6b9093)
    bool trigger_lift = false;   // native lift event (0xd09ae492)
    bool trigger_flame = false;  // native PTFX exhaust flame pulse
    bool trigger_smoke = false;  // exhaust smoke puff
};

struct ExhaustController {
    float prev_rt = 0.0f;
    std::int32_t prev_gear = 0;
    std::uint32_t pending_shift_pops = 0;
    std::uint64_t next_shift_pop_ms = 0;
    std::uint64_t burble_until_ms = 0;
    std::uint64_t next_burble_pop_ms = 0;
    std::uint32_t burble_pops_left = 0;
    std::uint64_t next_flame_ms = 0;
    std::uint64_t next_smoke_ms = 0;
    std::uint32_t prng = 0x9E3779B9u;
    std::uint32_t last_pop_count = 0xFFFFFFFFu;

    std::uint32_t next_rand() {
        prng += 0x9E3779B9u;
        std::uint32_t z = prng;
        z = (z ^ (z >> 16u)) * 0x85EBCA6Bu;
        z = (z ^ (z >> 13u)) * 0xC2B2AE35u;
        return z ^ (z >> 16u);
    }

    std::uint32_t rand_below(std::uint32_t bound) {
        if (bound <= 1u) return 0u;
        return static_cast<std::uint32_t>((static_cast<std::uint64_t>(next_rand()) * bound) >> 32u);
    }

    void mix_entropy(std::uint64_t now_ms) {
        const std::uint64_t mixed = (now_ms ^ (now_ms >> 30u)) * 0xBF58476D1CE4E5B9ull;
        prng ^= static_cast<std::uint32_t>(mixed ^ (mixed >> 32u));
    }

    ExhaustOutput step(bool pops_on, bool burble_on, float burble_intensity, std::uint32_t burble_duration_ms,
                       float burble_min_rpm_pct, float burble_min_speed_mph, ExhaustFlameMode flame_mode,
                       std::uint32_t flame_interval_ms, ExhaustSmokeMode smoke_mode, bool is_electric,
                       bool engine_running, bool limiter_pop, std::int32_t gear, float raw_rt, float rpm, float top_rpm,
                       float road_speed_ms, bool clutch_or_neutral, std::uint64_t now_ms, float pop_min_rpm_pct = 0.62f,
                       float pop_chance = 0.80f, std::uint32_t pop_min = 1u, std::uint32_t pop_max = 2u,
                       std::uint32_t pop_interval_ms = 110u, std::uint32_t burble_max_pops = 6u,
                       std::uint32_t pop_interval_max_ms = 0u);

    void reset() {
        prev_rt = 0.0f;
        prev_gear = 0;
        pending_shift_pops = 0;
        next_shift_pop_ms = 0;
        burble_until_ms = 0;
        next_burble_pop_ms = 0;
        burble_pops_left = 0;
        next_flame_ms = 0;
        next_smoke_ms = 0;
        last_pop_count = 0xFFFFFFFFu;
    }
};

}  // namespace mt
