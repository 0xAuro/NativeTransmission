#include "core/drivetrain_assist.hpp"

namespace mt {

LaunchOutput LaunchController::step(LaunchMode mode, float rpm_pct, bool turbo_spool,
                                    bool in_first_or_auto, bool parked, bool neutral,
                                    float road_speed_ms, float raw_rt, float raw_lt, bool clutch_held,
                                    float rpm, float top_rpm, std::uint64_t now_ms) {
    LaunchOutput out{};
    if (mode == LaunchMode::Off || parked || neutral || !in_first_or_auto || top_rpm <= 100.0f) {
        staged = false;
        return out;
    }

    const float pct = std::clamp(rpm_pct, 0.30f, 0.90f);
    const float target = top_rpm * pct;
    const bool stopped = road_speed_ms <= 1.2f;
    const bool holding_stage = stopped && raw_rt >= 0.60f && (raw_lt >= 0.50f || clutch_held);

    if (holding_stage) {
        if (!staged) {
            staged = true;
            launch_started_ms = now_ms;
        }
        out.staged = true;
        out.target_rpm = target;
        out.ready = rpm >= target * 0.88f;
        out.spool_audio = turbo_spool && out.ready;
        // Oscillate throttle around target staging RPM (2-step style)
        if (rpm > target * 1.03f) {
            out.throttle_cap = 0.05f;
        } else if (rpm > target * 0.97f) {
            out.throttle_cap = 0.35f;
        } else {
            out.throttle_cap = 0.85f;
        }
        return out;
    }

    if (staged && raw_rt >= 0.35f) {
        // Released brake/clutch while on gas -> enter controlled launch ramp
        staged = false;
        std::uint64_t ramp_ms = 1100;
        if (mode == LaunchMode::Sport) ramp_ms = 750;
        else if (mode == LaunchMode::Aggressive) ramp_ms = 400;
        ramp_until_ms = now_ms + ramp_ms;
    } else if (staged) {
        staged = false;
    }

    if (now_ms < ramp_until_ms && raw_rt >= 0.25f) {
        const float rem = static_cast<float>(ramp_until_ms - now_ms);
        const float total = mode == LaunchMode::Classic ? 1100.0f
                          : (mode == LaunchMode::Sport ? 750.0f : 400.0f);
        const float progress = 1.0f - std::clamp(rem / total, 0.0f, 1.0f);
        const float floor_cap = mode == LaunchMode::Classic ? 0.55f
                              : (mode == LaunchMode::Sport ? 0.72f : 0.88f);
        out.throttle_cap = floor_cap + (1.0f - floor_cap) * progress;
    }
    return out;
}

BurnoutOutput evaluate_burnout(BurnoutMode mode, bool parked, bool neutral, bool in_reverse,
                               float road_speed_ms, float raw_rt, float raw_lt, bool clutch_held) {
    BurnoutOutput out{};
    if (mode == BurnoutMode::Off || parked || neutral || in_reverse || clutch_held) return out;
    const bool both_pedals = raw_rt >= 0.65f && raw_lt >= 0.55f;
    const bool low_speed = road_speed_ms <= 6.5f;  // allow rolling into a burnout up to ~14 mph
    if (both_pedals && low_speed) {
        out.active = true;
        out.suppress_reverse = true;
        out.lock_front_wheels = (mode == BurnoutMode::LineLock);
        out.rear_gas_floor = raw_rt;
    }
    return out;
}

RevLimiterOutput RevLimiter::step(RevLimiterMode mode, float rpm, float top_rpm, float raw_rt,
                                  std::uint64_t now_ms) {
    RevLimiterOutput out{};
    if (mode == RevLimiterMode::Stock || top_rpm <= 100.0f || raw_rt < 0.15f) {
        cut_phase = false;
        return out;
    }
    const float share = rpm / top_rpm;
    if (mode == RevLimiterMode::Soft) {
        // Progressive smooth taper below redline (91%..94%) so revs hold steadily without
        // harsh bouncing and stay safely below the 94% redline engine-wear threshold.
        if (share >= 0.91f) {
            out.cutting = true;
            const float over = std::clamp((share - 0.91f) / 0.03f, 0.0f, 1.0f);
            out.throttle_mult = 1.0f - 0.92f * over;
        }
        return out;
    }
    // Hard cut: crisp rhythmic fuel/ignition bounce at >= 95.5% redline (75 ms cut / 65 ms power).
    if (share >= 0.955f) {
        if (now_ms >= next_bounce_ms) {
            cut_phase = !cut_phase;
            next_bounce_ms = now_ms + (cut_phase ? 75u : 65u);
            if (!cut_phase) out.pop_trigger = true;
        }
        out.cutting = cut_phase;
        out.throttle_mult = cut_phase ? 0.0f : 1.0f;
    } else if (share < 0.90f) {
        cut_phase = false;
    }
    return out;
}

EngineBrakeOutput evaluate_engine_braking(EngineBrakeMode mode, bool jake_enabled, bool is_heavy_truck,
                                          bool manual, bool clutch, bool parked, bool neutral,
                                          bool in_reverse, float raw_rt, float raw_lt,
                                          float road_speed_ms, float rpm, float top_rpm,
                                          std::uint64_t now_ms) {
    EngineBrakeOutput out{};
    if (parked || neutral || clutch || in_reverse || raw_rt >= 0.06f || raw_lt >= 0.08f) return out;
    if (road_speed_ms < 2.5f || top_rpm <= 100.0f) return out;

    const float rpm_share = std::clamp(rpm / top_rpm, 0.0f, 1.2f);
    if (jake_enabled && is_heavy_truck && road_speed_ms >= 5.0f && rpm_share >= 0.30f) {
        out.jake_active = true;
        out.brake_force = std::clamp(0.18f + 0.25f * rpm_share, 0.0f, 0.45f);
        out.jake_pulse = ((now_ms / 65u) % 2u) == 0u;
        return out;
    }

    if (mode == EngineBrakeMode::Off || !manual) return out;
    if (rpm_share < 0.28f) return out;
    const float base = (mode == EngineBrakeMode::Strong) ? 0.24f : 0.11f;
    out.brake_force = std::clamp(base * ((rpm_share - 0.25f) / 0.75f), 0.0f, 0.32f);
    return out;
}

void ClutchBiteState::step(bool clutch_held, bool neutral, float bite_point, bool rev_retention,
                           float /*raw_rt*/, float engine_rpm, float top_rpm, float dt_sec) {
    const float dt = std::clamp(dt_sec, 0.001f, 0.1f);
    const float bite = std::clamp(bite_point, 0.10f, 0.90f);
    // Match the game's engine audio mixer: 0.0 = idle, 1.0 = redline.
    const float idle_rpm = (top_rpm > 100.0f) ? std::min(850.0f, top_rpm * 0.15f) : 800.0f;
    const float live_norm = (top_rpm > idle_rpm + 100.0f)
                                ? std::clamp((engine_rpm - idle_rpm) / (top_rpm - idle_rpm), 0.0f, 1.0f)
                                : 0.0f;
    if (clutch_held || neutral) {
        // Fast disengagement
        engagement = std::max(0.0f, engagement - dt * 10.0f);
        // Track actual engine RPM so Park/Neutral/Clutch/Launch rev audio matches the tachometer 1:1
        // instead of jumping straight to redline on pedal input.
        const float rate = (live_norm > free_rev_norm) ? 14.0f : (rev_retention ? 6.0f : 10.0f);
        free_rev_norm += (live_norm - free_rev_norm) * std::min(1.0f, dt * rate);
        if (top_rpm > 100.0f) {
            retained_rpm = std::max(engine_rpm, idle_rpm + free_rev_norm * (top_rpm - idle_rpm));
        }
    } else {
        // Progressive re-engagement scaled by bite point (lower bite = quicker catch, higher = smoother slip)
        const float engage_rate = 2.0f + (1.0f - bite) * 8.0f;
        engagement = std::min(1.0f, engagement + dt * engage_rate);
        free_rev_norm += (live_norm - free_rev_norm) * std::min(1.0f, dt * 12.0f);
        if (!rev_retention) retained_rpm = engine_rpm;
    }
}

AssistOutput evaluate_driving_assists(AssistLevel tcs, AssistLevel esc, bool power_slide_protect,
                                      bool burnout_active, float road_speed_ms, float raw_rt,
                                      float drift_angle_deg, float lateral_vel,
                                      const WheelSpeeds& wheels) {
    AssistOutput out{};
    if (burnout_active) return out;

    const float abs_angle = std::fabs(drift_angle_deg);

    // 1. TCS / ASR (uses real per-wheel speeds when available)
    if (tcs != AssistLevel::Off && raw_rt >= 0.25f && road_speed_ms >= 2.0f && wheels.valid) {
        const float front_avg = 0.5f * (std::fabs(wheels.fl) + std::fabs(wheels.fr));
        const float rear_max = std::max(std::fabs(wheels.rl), std::fabs(wheels.rr));
        const float ref_speed = std::max(front_avg, road_speed_ms);
        const float slip = (ref_speed > 1.0f) ? ((rear_max - ref_speed) / ref_speed) : 0.0f;
        const float thresh = (tcs == AssistLevel::Sport) ? 0.28f : 0.18f;
        if (slip > thresh && slip < 4.0f) {
            out.tcs_active = true;
            const float excess = std::clamp((slip - thresh) / 0.45f, 0.0f, 1.0f);
            const float cut = (tcs == AssistLevel::Sport) ? 0.38f : 0.58f;
            out.throttle_cap = std::min(out.throttle_cap, std::max(0.35f, 1.0f - cut * excess));
        }
    }

    // 2. ESC / ESP (yaw / drift angle stabilization + per-wheel outer brake intervention)
    if (esc != AssistLevel::Off && road_speed_ms >= 5.0f) {
        const float angle_thresh = (esc == AssistLevel::Sport) ? 16.0f : 8.0f;
        if (abs_angle > angle_thresh) {
            out.esc_active = true;
            const float sev = std::clamp((abs_angle - angle_thresh) / 22.0f, 0.0f, 1.0f);
            const float cap = (esc == AssistLevel::Sport) ? (1.0f - 0.50f * sev) : (1.0f - 0.85f * sev);
            out.throttle_cap = std::min(out.throttle_cap, std::max(0.10f, cap));
            // Brake the outer front wheel to counter-yaw the slide
            out.brake_wheel_mask = (lateral_vel >= 0.0f) ? 0x01u : 0x02u;  // FL or FR
            out.brake_wheel_strength = std::clamp(0.25f + 0.65f * sev, 0.0f, 0.90f);
        }
    }

    // 3. Power-Slide Protection (yields forced gear lock & trims torque in deep slide)
    if (power_slide_protect && road_speed_ms >= 6.0f && abs_angle >= 18.0f) {
        out.yield_gear_lock = true;
        out.throttle_cap = std::min(out.throttle_cap, 0.45f);
    }

    return out;
}

std::int32_t AutoTempManual::step(bool enabled, bool is_manual_mode, std::int32_t shift_delta,
                                  std::int32_t current_gear, std::int32_t max_gear,
                                  float road_speed_ms, float raw_rt, std::uint64_t now_ms) {
    if (!enabled || is_manual_mode) {
        gear = 0;
        return 0;
    }
    if (shift_delta != 0) {
        const std::int32_t base = (gear > 0) ? gear : std::max(1, current_gear);
        gear = std::clamp(base + shift_delta, 1, std::max(1, max_gear));
        last_input_ms = now_ms;
        return gear;
    }
    if (gear > 0) {
        // Return cleanly to automatic D after 6s of steady cruising or coming to a stop
        const bool stopped_idle = road_speed_ms <= 0.5f && raw_rt < 0.05f;
        const bool timed_out = now_ms >= last_input_ms + 6000u;
        if (stopped_idle || timed_out) {
            gear = 0;
        }
    }
    return gear;
}

}  // namespace mt
