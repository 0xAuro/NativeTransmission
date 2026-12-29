#include "core/drivetrain_assist.hpp"

namespace mt {

namespace {

std::uint64_t launch_ramp_ms(LaunchMode mode) noexcept {
    if (mode == LaunchMode::Sport) return 500u;
    if (mode == LaunchMode::Aggressive) return 200u;
    return 900u;
}

float launch_floor_cap(LaunchMode mode) noexcept {
    if (mode == LaunchMode::Sport) return 0.85f;
    if (mode == LaunchMode::Aggressive) return 1.00f;
    return 0.65f;
}

float launch_stage_throttle_cap(float rpm, float target) noexcept {
    // Drivetrain stays preloaded against the handbrake during staging (matching Native Auto's
    // zero-bog launch); taper throttle smoothly into target RPM and cut to 0% above 101%.
    if (rpm >= target * 1.01f) return 0.0f;
    if (rpm >= target * 0.96f) return 0.15f;
    if (rpm >= target * 0.88f) return 0.45f;
    return 1.0f;
}

void apply_tcs_assist(AssistLevel tcs, float road_speed_ms, float raw_rt, const WheelSpeeds& wheels,
                      AssistOutput& out) noexcept {
    if (tcs == AssistLevel::Off || raw_rt < 0.25f || road_speed_ms < 2.0f || !wheels.valid) return;
    const float front_avg = 0.5f * (std::fabs(wheels.fl) + std::fabs(wheels.fr));
    const float rear_max = std::max(std::fabs(wheels.rl), std::fabs(wheels.rr));
    const float ref_speed = std::max(front_avg, road_speed_ms);
    const float slip = (ref_speed > 1.0f) ? ((rear_max - ref_speed) / ref_speed) : 0.0f;
    const float thresh = (tcs == AssistLevel::Sport) ? 0.28f : 0.18f;
    if (slip <= thresh || slip >= 4.0f) return;
    out.tcs_active = true;
    const float excess = std::clamp((slip - thresh) / 0.45f, 0.0f, 1.0f);
    const float cut = (tcs == AssistLevel::Sport) ? 0.38f : 0.58f;
    out.throttle_cap = std::min(out.throttle_cap, std::max(0.35f, 1.0f - cut * excess));
}

void apply_esc_assist(AssistLevel esc, float road_speed_ms, float abs_angle, float lateral_vel,
                      AssistOutput& out) noexcept {
    if (esc == AssistLevel::Off || road_speed_ms < 5.0f) return;
    const float angle_thresh = (esc == AssistLevel::Sport) ? 16.0f : 8.0f;
    if (abs_angle <= angle_thresh) return;
    out.esc_active = true;
    const float sev = std::clamp((abs_angle - angle_thresh) / 22.0f, 0.0f, 1.0f);
    const float cap = (esc == AssistLevel::Sport) ? (1.0f - 0.50f * sev) : (1.0f - 0.85f * sev);
    out.throttle_cap = std::min(out.throttle_cap, std::max(0.10f, cap));
    out.brake_wheel_mask = (lateral_vel >= 0.0f) ? 0x01u : 0x02u;  // FL or FR
    out.brake_wheel_strength = std::clamp(0.25f + 0.65f * sev, 0.0f, 0.90f);
}

}  // namespace

LaunchOutput LaunchController::step(LaunchMode mode, float rpm_pct, bool turbo_spool, bool in_first_or_auto,
                                    bool parked, bool neutral, float road_speed_ms, float raw_rt, float raw_lt,
                                    bool clutch_held, float rpm, float top_rpm, std::uint64_t now_ms,
                                    LaunchTrigger trigger, bool handbrake_held) {
    LaunchOutput out{};
    if (mode == LaunchMode::Off || parked || neutral || !in_first_or_auto || top_rpm <= 100.0f) {
        staged = false;
        return out;
    }

    const float target = top_rpm * std::clamp(rpm_pct, 0.30f, 0.90f);
    // Allow slight roll/wheel-twitch hysteresis (2.5 m/s to enter, 3.5 m/s once staged) and
    // forgiving trigger thresholds (0.45 gas / 0.40 brake) so launch staging engages reliably.
    const float max_stage_speed = staged ? 3.5f : 2.5f;
    const bool hold_trigger =
        (trigger == LaunchTrigger::HandbrakeGas) ? (handbrake_held || clutch_held) : (raw_lt >= 0.40f || clutch_held);
    const bool holding_stage = road_speed_ms <= max_stage_speed && raw_rt >= 0.45f && hold_trigger;
    if (holding_stage) {
        if (!staged) {
            staged = true;
            launch_started_ms = now_ms;
        }
        out.staged = true;
        out.target_rpm = target;
        out.ready = rpm >= target * 0.88f;
        out.spool_audio = turbo_spool && out.ready;
        out.throttle_cap = launch_stage_throttle_cap(rpm, target);
        return out;
    }

    if (staged) {
        staged = false;
        if (raw_rt >= 0.35f) ramp_until_ms = now_ms + launch_ramp_ms(mode);
    }

    if (now_ms < ramp_until_ms && raw_rt >= 0.25f) {
        const auto rem = static_cast<float>(ramp_until_ms - now_ms);
        const auto total = static_cast<float>(launch_ramp_ms(mode));
        const float progress = 1.0f - std::clamp(rem / total, 0.0f, 1.0f);
        const float floor_cap = launch_floor_cap(mode);
        out.throttle_cap = floor_cap + (1.0f - floor_cap) * progress;
    }
    return out;
}

BurnoutOutput evaluate_burnout(BurnoutMode mode, bool parked, bool neutral, bool in_reverse, float road_speed_ms,
                               float raw_rt, float raw_lt, bool clutch_held) {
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

RevLimiterOutput RevLimiter::step(RevLimiterMode mode, float rpm, float top_rpm, float raw_rt, std::uint64_t now_ms) {
    RevLimiterOutput out{};
    if (mode == RevLimiterMode::Stock || top_rpm <= 100.0f || raw_rt < 0.15f) {
        cut_phase = false;
        pinned_since_ms = 0;
        return out;
    }
    const float share = rpm / top_rpm;
    if (mode == RevLimiterMode::Soft) {
        pinned_since_ms = 0;
        // RAGE's steady-state engine ceiling sits right at 99%-100% of top_rpm (verified via live
        // telemetry: Stock holds ~8400-8500 on an 8500-top supercar once tires hook). Taper smoothly
        // just below 100% (96.5%..99.5% down to 5% throttle) so revs hold steadily without bouncing.
        if (share >= 0.965f) {
            out.cutting = true;
            const float over = std::clamp((share - 0.965f) / 0.03f, 0.0f, 1.0f);
            out.throttle_mult = 1.0f - 0.95f * over;
        }
        return out;
    }
    // Hard cut: 120 ms shift-friendly grace at >= 99.0% of top_rpm so upshifting at redline stays
    // completely smooth with zero dead-pedal lurch; once pinned past 120 ms, fire a crisp ~12 Hz
    // motorsport ignition-cut bounce (40 ms cut / 45 ms power) with exhaust pops.
    if (share < 0.99f) {
        if (share < 0.955f) {
            cut_phase = false;
            pinned_since_ms = 0;
        }
        return out;
    }
    if (pinned_since_ms == 0) pinned_since_ms = now_ms;
    if (now_ms < pinned_since_ms || now_ms - pinned_since_ms < 120u) return out;
    if (now_ms >= next_bounce_ms) {
        cut_phase = !cut_phase;
        next_bounce_ms = now_ms + (cut_phase ? 40u : 45u);
        if (!cut_phase) out.pop_trigger = true;
    }
    out.cutting = cut_phase;
    out.throttle_mult = cut_phase ? 0.0f : 1.0f;
    return out;
}

EngineBrakeOutput evaluate_engine_braking(EngineBrakeMode mode, bool jake_enabled, bool is_heavy_truck,
                                          bool controlled_mode, bool clutch, bool parked, bool neutral, bool in_reverse,
                                          float raw_rt, float raw_lt, float road_speed_ms, float rpm, float top_rpm,
                                          std::uint64_t now_ms) {
    EngineBrakeOutput out{};
    if (parked || neutral || clutch || in_reverse || raw_rt >= 0.06f || raw_lt >= 0.08f) return out;
    if (road_speed_ms < 2.5f || top_rpm <= 100.0f) return out;

    const float rpm_share = std::clamp(rpm / top_rpm, 0.0f, 1.2f);
    if (jake_enabled && is_heavy_truck && road_speed_ms >= 5.0f && rpm_share >= 0.30f) {
        out.jake_active = true;
        out.jake_pulse = ((now_ms / 65u) % 2u) == 0u;
        const float base_force = std::clamp(0.18f + 0.25f * rpm_share, 0.0f, 0.45f);
        out.brake_force = out.jake_pulse ? base_force : (base_force * 0.72f);
        return out;
    }

    if (mode == EngineBrakeMode::Off || !controlled_mode) return out;
    if (rpm_share < 0.28f) return out;
    const float base = (mode == EngineBrakeMode::Strong) ? 0.24f : 0.11f;
    out.brake_force = std::clamp(base * ((rpm_share - 0.25f) / 0.75f), 0.0f, 0.32f);
    return out;
}

void ClutchBiteState::step(bool clutch_held, bool neutral, float bite_point, bool rev_retention, float /*raw_rt*/,
                           float engine_rpm, float top_rpm, float dt_sec) {
    const float dt = std::clamp(dt_sec, 0.001f, 0.1f);
    const float bite = std::clamp(bite_point, 0.10f, 0.90f);
    // Match the game's engine audio mixer: 0.0 = idle, 1.0 = redline.
    const float idle_rpm = (top_rpm > 100.0f) ? std::min(850.0f, top_rpm * 0.15f) : 800.0f;
    const float live_norm =
        (top_rpm > idle_rpm + 100.0f) ? std::clamp((engine_rpm - idle_rpm) / (top_rpm - idle_rpm), 0.0f, 1.0f) : 0.0f;
    if (clutch_held || neutral) {
        // Fast disengagement
        engagement = std::max(0.0f, engagement - dt * 12.0f);
        // Track actual engine RPM so Park/Neutral/Clutch/Launch rev audio matches the tachometer 1:1
        // instead of jumping straight to redline on pedal input.
        const float rate = (live_norm > free_rev_norm) ? 14.0f : (rev_retention ? 4.5f : 11.0f);
        free_rev_norm += (live_norm - free_rev_norm) * std::min(1.0f, dt * rate);
        if (top_rpm > 100.0f) {
            if (rev_retention) {
                const float decayed = std::max(idle_rpm, retained_rpm - top_rpm * 0.35f * dt);
                retained_rpm = std::max(engine_rpm, decayed);
            } else {
                retained_rpm = engine_rpm;
            }
        }
    } else {
        // Progressive re-engagement scaled by bite point:
        // bite=0.10 -> crisp ~0.08 s lockup (rate 12.5/s); bite=0.35 -> ~0.22 s; bite=0.90 -> ~0.56 s slip.
        const float t = (bite - 0.10f) / 0.80f;
        const float catch_sec = 0.08f + t * 0.48f;
        const float engage_rate = 1.0f / catch_sec;
        engagement = std::min(1.0f, engagement + dt * engage_rate);
        free_rev_norm += (live_norm - free_rev_norm) * std::min(1.0f, dt * 12.0f);
        if (rev_retention && top_rpm > 100.0f) {
            const float decayed = std::max(idle_rpm, retained_rpm - top_rpm * 0.55f * dt);
            retained_rpm = std::max(engine_rpm, decayed);
        } else {
            retained_rpm = engine_rpm;
        }
    }
}

void ClutchBiteState::on_shift(float engine_rpm, std::uint64_t now_ms) {
    if (std::isfinite(engine_rpm) && engine_rpm > 0.0f) {
        retained_rpm = std::max(retained_rpm, engine_rpm);
    }
    shift_hang_until_ms = now_ms + 350u;
}

float ClutchBiteState::clutch_slip_scale() const {
    if (engagement >= 0.995f) return 1.0f;
    if (engagement <= 0.005f) return 0.0f;
    // Smooth friction-zone S-curve (starts biting gently at 0.12 and locks cleanly at 1.0).
    const float u = std::clamp(engagement, 0.0f, 1.0f);
    const float s = u * u * (3.0f - 2.0f * u);
    return std::clamp(0.12f + 0.88f * s, 0.0f, 1.0f);
}

float ClutchBiteState::rev_retention_throttle_floor(bool rev_retention, bool clutch_held, bool braking,
                                                    float road_speed_ms, float engine_rpm, float top_rpm,
                                                    std::uint64_t now_ms) const {
    if (!rev_retention || braking || top_rpm <= 100.0f || !std::isfinite(engine_rpm)) return 0.0f;
    const bool in_shift_hang = now_ms < shift_hang_until_ms;
    const bool slipping_catch = !clutch_held && engagement < 0.95f;
    const bool active = in_shift_hang || slipping_catch || (clutch_held && road_speed_ms > 0.5f);
    if (!active) return 0.0f;
    const float target = std::min(retained_rpm, top_rpm * 0.90f);
    const float deficit = target - engine_rpm;
    if (deficit <= 150.0f) return 0.0f;
    const float frac = std::clamp(deficit / (top_rpm * 0.45f), 0.0f, 1.0f);
    return std::clamp(0.08f + 0.30f * frac, 0.0f, 0.38f);
}

AssistOutput evaluate_driving_assists(AssistLevel tcs, AssistLevel esc, bool power_slide_protect, bool burnout_active,
                                      float road_speed_ms, float raw_rt, float drift_angle_deg, float lateral_vel,
                                      const WheelSpeeds& wheels) {
    AssistOutput out{};
    if (burnout_active) return out;

    const float abs_angle = std::fabs(drift_angle_deg);
    apply_tcs_assist(tcs, road_speed_ms, raw_rt, wheels, out);
    apply_esc_assist(esc, road_speed_ms, abs_angle, lateral_vel, out);

    if (power_slide_protect && road_speed_ms >= 6.0f && abs_angle >= 18.0f) {
        out.yield_gear_lock = true;
        out.throttle_cap = std::min(out.throttle_cap, 0.45f);
    }
    return out;
}

std::int32_t AutoTempManual::step(bool enabled, bool is_manual_mode, std::int32_t shift_delta,
                                  std::int32_t current_gear, std::int32_t max_gear, float road_speed_ms, float raw_rt,
                                  std::uint64_t now_ms) {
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
