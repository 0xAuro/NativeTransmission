#include "core/drivetrain_assist.hpp"

namespace mt {

namespace {

struct LaunchProfile {
    std::uint64_t ramp_ms;
    float throttle_floor;
    float hold_ms;
    float fade_ms;
    float speed_limit_ms;
    float peak_scale;
};

LaunchProfile launch_profile(LaunchMode mode) noexcept {
    if (mode == LaunchMode::Sport) return {500u, 0.88f, 280.0f, 380.0f, 13.0f, 0.94f};
    if (mode == LaunchMode::Aggressive) return {200u, 1.00f, 440.0f, 460.0f, 16.0f, 1.00f};
    return {900u, 0.70f, 150.0f, 300.0f, 10.0f, 0.85f};
}

float launch_stage_torque_cap(float rpm, float target) noexcept {
    // Keep throttle at 100% during staging so RAGE's turbocharger spools to full boost on the line,
    // and cap delivered engine torque (via 0x519cf90) instead so the car stays planted against the
    // handbrake without creeping or spinning tires before release.
    if (rpm >= target * 1.01f) return 0.0f;
    if (rpm >= target * 0.96f) return 0.15f;
    if (rpm >= target * 0.88f) return 0.45f;
    return 1.0f;
}

float launch_stage_engine_rpm(float seed_rpm, float idle_rpm, float target, float top_rpm,
                              std::uint64_t elapsed_ms) noexcept {
    const float first = std::clamp(seed_rpm, idle_rpm, target);
    const auto rise_ms = static_cast<std::uint64_t>(std::ceil(std::max(0.0f, target - first) / 8.0f));
    if (elapsed_ms < rise_ms) {
        return first + 8.0f * static_cast<float>(elapsed_ms);
    }
    constexpr std::uint64_t kCycleMs = 65u;
    const float f = static_cast<float>((elapsed_ms - rise_ms) % kCycleMs) / static_cast<float>(kCycleMs);
    const float dip = std::min(top_rpm * 0.03f, std::max(0.0f, target - idle_rpm));
    const float wave = (f < 0.30f) ? (f / 0.30f) : ((1.0f - f) / 0.70f);
    return std::max(idle_rpm, target - dip * wave);
}

float launch_release_rpm_floor(const LaunchProfile& prof, float target, float idle_rpm, float top_rpm,
                               float road_speed_ms, std::uint64_t elapsed_ms) noexcept {
    const float time_t = (static_cast<float>(elapsed_ms) - prof.hold_ms) / prof.fade_ms;
    const float speed_t = (road_speed_ms - 0.65f * prof.speed_limit_ms) / (0.35f * prof.speed_limit_ms);
    const float t = std::max(time_t, speed_t);
    if (t >= 1.0f) return -1.0f;
    const float u = std::max(0.0f, t);
    const float peak = std::min(target * prof.peak_scale, top_rpm * 0.96f);
    return peak - (peak - idle_rpm) * u * u * (3.0f - 2.0f * u);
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

void apply_launch_release_floor(bool& release_active, const LaunchProfile& prof, float release_target_rpm,
                                float idle_rpm, float top_rpm, float rpm, float road_speed_ms, float raw_rt,
                                float raw_lt, std::uint64_t release_started_ms, std::uint64_t now_ms,
                                LaunchOutput& out) noexcept {
    if (!release_active) return;
    if (raw_rt < 0.35f || raw_lt >= 0.15f || now_ms < release_started_ms) {
        release_active = false;
        return;
    }
    const float floor = launch_release_rpm_floor(prof, release_target_rpm, idle_rpm, top_rpm, road_speed_ms,
                                                 now_ms - release_started_ms);
    if (floor < 0.0f) {
        release_active = false;
    } else if (rpm < floor) {
        out.target_engine_rpm = floor;
    }
}

struct EngineBrakePreset {
    float mult;
    float cap;
};

EngineBrakePreset engine_brake_preset(EngineBrakeMode mode) noexcept {
    if (mode == EngineBrakeMode::Subtle) return {0.60f, 0.065f};
    if (mode == EngineBrakeMode::Strong) return {1.45f, 0.145f};
    return {1.00f, 0.105f};
}

float clamp_or_default(float value, float lo, float hi, float fallback) noexcept {
    return (std::isfinite(value) && value >= lo && value <= hi) ? value : fallback;
}

}  // namespace

LaunchOutput LaunchController::step(LaunchMode mode, float rpm_pct, bool turbo_spool, bool in_first_or_auto,
                                    bool parked, bool neutral, float road_speed_ms, float raw_rt, float raw_lt,
                                    bool clutch_held, float rpm, float top_rpm, std::uint64_t now_ms,
                                    LaunchTrigger trigger, bool handbrake_held) {
    LaunchOutput out{};
    if (mode == LaunchMode::Off || parked || neutral || !in_first_or_auto || top_rpm <= 100.0f) {
        staged = false;
        release_active = false;
        return out;
    }

    const float idle_rpm = std::min(850.0f, top_rpm * 0.15f);
    const float target = std::clamp(top_rpm * std::clamp(rpm_pct, 0.30f, 0.90f), idle_rpm, top_rpm);
    const float max_stage_speed = staged ? 3.5f : 2.5f;
    // Require the configured Launch Trigger (Brake + Gas or Handbrake + Gas); never let standalone
    // clutch-in rev-blips hijack into Launch Control and slam the handbrake while rolling.
    (void)clutch_held;
    const bool hold_trigger = (trigger == LaunchTrigger::HandbrakeGas) ? handbrake_held : (raw_lt >= 0.40f);
    const bool holding_stage = road_speed_ms <= max_stage_speed && raw_rt >= 0.45f && hold_trigger;
    if (holding_stage) {
        if (!staged) {
            staged = true;
            release_active = false;
            launch_started_ms = now_ms;
            stage_seed_rpm = rpm;
        }
        const std::uint64_t elapsed = (now_ms >= launch_started_ms) ? (now_ms - launch_started_ms) : 0u;
        out.staged = true;
        out.target_rpm = target;
        out.target_engine_rpm = launch_stage_engine_rpm(stage_seed_rpm, idle_rpm, target, top_rpm, elapsed);
        out.ready = std::max(rpm, out.target_engine_rpm) >= target * 0.88f;
        out.spool_audio = turbo_spool && out.ready;
        out.throttle_cap = 1.0f;
        out.stage_torque_cap = launch_stage_torque_cap(rpm, target);
        return out;
    }

    const LaunchProfile prof = launch_profile(mode);
    if (staged) {
        staged = false;
        if (raw_rt >= 0.35f) {
            release_active = true;
            release_started_ms = now_ms;
            release_target_rpm = target;
            ramp_until_ms = now_ms + prof.ramp_ms;
        }
    }

    apply_launch_release_floor(release_active, prof, release_target_rpm, idle_rpm, top_rpm, rpm, road_speed_ms, raw_rt,
                               raw_lt, release_started_ms, now_ms, out);

    if (now_ms < ramp_until_ms && raw_rt >= 0.25f) {
        const auto rem = static_cast<float>(ramp_until_ms - now_ms);
        const auto total = static_cast<float>(prof.ramp_ms);
        const float progress = 1.0f - std::clamp(rem / total, 0.0f, 1.0f);
        out.throttle_cap = prof.throttle_floor + (1.0f - prof.throttle_floor) * progress;
    }
    return out;
}

BurnoutOutput evaluate_burnout(bool parked, bool neutral, bool in_reverse, float road_speed_ms, float raw_rt,
                               float raw_lt, bool clutch_held) {
    BurnoutOutput out{};
    if (parked || neutral || in_reverse || clutch_held) return out;
    const bool both_pedals = raw_rt >= 0.65f && raw_lt >= 0.55f;
    const bool low_speed = road_speed_ms <= 6.5f;  // allow rolling into a burnout up to ~14 mph
    if (both_pedals && low_speed) {
        out.active = true;
        out.suppress_reverse = true;
        out.rear_gas_floor = raw_rt;
    }
    return out;
}

RevLimiterOutput RevLimiter::step(RevLimiterMode mode, float rpm, float top_rpm, float raw_rt, std::uint64_t now_ms,
                                  float gear_shortness) {
    RevLimiterOutput out{};
    if (mode == RevLimiterMode::Stock || top_rpm <= 100.0f || raw_rt < 0.20f) {
        reset();
        return out;
    }

    // Drop cleanly out of limiter state as soon as the driver upshifts or revs fall well below redline.
    if (rpm < top_rpm * 0.93f) {
        reset();
        return out;
    }

    // While accelerating past ENGINE_MAX (top_rpm), let the engine pull freely just like Stock
    // (where inertia/boost naturally climbs past top_rpm up to ~120% before the stock governor
    // catches). Scale plateau confirmation by gear leverage: short 1st gear confirms in 160 ms
    // (+22 RPM step) while tall overdrive gears (4th-6th) wait up to 550 ms (+12 RPM step) so
    // slower high-speed climbs past top_rpm never false-trip the limiter early.
    if (!limiter_engaged) {
        if (rpm < top_rpm) return out;
        const float s = std::isfinite(gear_shortness) ? std::clamp(gear_shortness, 0.0f, 1.0f) : 1.0f;
        const float climb_step_rpm = 12.0f + 10.0f * s;
        const auto plateau_ms = static_cast<std::uint64_t>(550.0f - 410.0f * s);
        if (peak_rpm <= 0.0f || rpm > peak_rpm + climb_step_rpm) {
            peak_rpm = rpm;
            peak_seen_ms = now_ms;
            return out;
        }
        const bool plateaued = (now_ms >= peak_seen_ms && (now_ms - peak_seen_ms) >= plateau_ms);
        const bool hit_ceiling = (rpm >= top_rpm * 1.25f);
        if (!plateaued && !hit_ceiling) return out;
        limiter_engaged = true;
        ceiling_rpm = std::max(peak_rpm, top_rpm);
        cut_phase = false;
        next_bounce_ms = 0;
    }

    if (mode == RevLimiterMode::Soft) {
        // Soft limiter: smoothly taper engine torque right at the captured peak RPM (0x519cf90)
        // with zero bounce and zero early power loss.
        const float over = std::clamp((rpm - ceiling_rpm * 0.985f) / (ceiling_rpm * 0.03f), 0.0f, 1.0f);
        out.cutting = true;
        out.cut_phase = false;
        out.throttle_mult = 1.0f - 0.85f * over;
        out.target_rpm = -1.0f;
        out.ceiling_rpm = ceiling_rpm;
        return out;
    }

    // Hard limiter: crisp rhythmic ignition/torque cut right at the captured peak RPM
    // (55 ms 0% torque cut / 45 ms 100% torque recovery with exhaust pop via 0x519cf90).
    if (now_ms >= next_bounce_ms) {
        cut_phase = !cut_phase;
        next_bounce_ms = now_ms + (cut_phase ? 55u : 45u);
        if (!cut_phase) out.pop_trigger = true;
    }
    out.cutting = true;
    out.cut_phase = cut_phase;
    out.throttle_mult = cut_phase ? 0.0f : 1.0f;
    out.target_rpm = -1.0f;
    out.ceiling_rpm = ceiling_rpm;
    return out;
}

EngineBrakeOutput evaluate_engine_braking(EngineBrakeMode mode, bool jake_enabled, bool is_heavy_truck,
                                          bool controlled_mode, bool clutch, bool parked, bool neutral, bool in_reverse,
                                          float raw_rt, float raw_lt, float road_speed_ms, float rpm, float top_rpm,
                                          std::uint64_t now_ms, float total_drive_ratio, float rpm_drop_rate_norm,
                                          bool is_auto_d_mode, bool allow_in_auto_d, float vehicle_mass_kg,
                                          float wheel_radius_m) {
    EngineBrakeOutput out{};
    if (parked || neutral || clutch || in_reverse || raw_rt >= 0.06f || raw_lt >= 0.08f) return out;
    if (road_speed_ms < 2.5f || top_rpm <= 100.0f || !std::isfinite(rpm)) return out;

    const float rpm_share = std::clamp(rpm / top_rpm, 0.0f, 1.25f);
    // Real-world Newton-Euler engine-braking model:
    //   T_eng   = peak motoring torque (pumping + friction, scaled gently with sqrt(mass/1550)) * rpm_curve * drop_mult
    //   T_wheel = T_eng * (gear_ratio * final_drive) * drivetrain_eff (0.88)
    //   F_long  = T_wheel / r_wheel
    //   a_decel = F_long / m_vehicle  (m/s^2)
    //   slip    = (a_decel / 45.0) * preset_scale
    const float mass_kg = clamp_or_default(vehicle_mass_kg, 80.0f, 60000.0f, 1550.0f);
    const float radius_m = clamp_or_default(wheel_radius_m, 0.15f, 1.50f, 0.34f);
    const float drive_ratio = clamp_or_default(total_drive_ratio, 1.0f, 25.0f, 6.0f);
    const float drop_u = std::isfinite(rpm_drop_rate_norm) ? std::clamp(rpm_drop_rate_norm, 0.0f, 1.0f) : 0.0f;
    const float drop_mult = 1.0f + 0.32f * drop_u;

    if (jake_enabled && is_heavy_truck && road_speed_ms >= 5.0f && rpm_share >= 0.28f) {
        out.jake_active = true;
        out.jake_pulse = ((now_ms / 65u) % 2u) == 0u;
        const float rpm_u = std::clamp((rpm_share - 0.22f) / 0.78f, 0.0f, 1.0f);
        const float t_jake_nm = 620.0f * (0.35f + 0.65f * rpm_u);
        const float a_jake = (t_jake_nm * drive_ratio * 0.88f) / (radius_m * mass_kg);
        const float base_slip = std::clamp(a_jake / 42.0f, 0.040f, 0.145f);
        out.wheel_drag_slip = std::clamp(out.jake_pulse ? base_slip : (base_slip * 0.72f), 0.0f, 0.145f);
        return out;
    }

    if (mode == EngineBrakeMode::Off || !controlled_mode || (is_auto_d_mode && !allow_in_auto_d) || rpm_share < 0.22f) {
        return out;
    }

    const float rpm_u = std::clamp((rpm_share - 0.20f) / 0.80f, 0.0f, 1.0f);
    const float rpm_curve = rpm_u * (0.42f + 0.58f * rpm_u);
    const float t_peak_nm = 135.0f * std::clamp(std::sqrt(mass_kg / 1550.0f), 0.45f, 2.2f);
    const float t_wheel_nm = t_peak_nm * rpm_curve * drop_mult * drive_ratio * 0.88f;
    const float a_decel_mps2 = t_wheel_nm / (radius_m * mass_kg);
    const float realistic_slip = a_decel_mps2 / 45.0f;
    const EngineBrakePreset preset = engine_brake_preset(mode);
    out.wheel_drag_slip = std::clamp(realistic_slip * preset.mult, 0.0f, preset.cap);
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

ClutchDumpOutput ClutchDumpState::step(bool permitted, bool decoupled, bool parked, float raw_rt, float raw_lt,
                                       float road_speed_ms, float engine_rpm, float top_rpm, float dt_sec,
                                       std::uint64_t now_ms) noexcept {
    ClutchDumpOutput out{};
    if (!permitted || parked || top_rpm <= 100.0f || !std::isfinite(engine_rpm) || !std::isfinite(raw_rt) ||
        !std::isfinite(raw_lt)) {
        reset();
        return out;
    }

    const float dt = std::clamp(std::isfinite(dt_sec) ? dt_sec : 0.016f, 0.001f, 0.1f);
    if (decoupled) {
        active = false;
        was_decoupled = true;
        // Track flywheel energy while revving with clutch held or in Neutral; decay gently if driver lifts.
        const float decayed = std::max(0.0f, peak_decoupled_rpm - top_rpm * 0.65f * dt);
        peak_decoupled_rpm = std::max(engine_rpm, decayed);
        return out;
    }

    // Coupling transition (clutch released or shifted N -> 1/R): check for a high-RPM clutch dump.
    if (was_decoupled) {
        was_decoupled = false;
        const float min_rpm = top_rpm * 0.40f;
        const bool dump_eligible =
            raw_rt >= 0.35f && raw_lt < 0.25f && road_speed_ms <= 28.0f && peak_decoupled_rpm >= min_rpm;
        if (dump_eligible) {
            const float rpm_frac = std::clamp((peak_decoupled_rpm - min_rpm) / (top_rpm * 0.45f), 0.15f, 1.0f);
            const float thr_frac = std::clamp((raw_rt - 0.25f) / 0.65f, 0.25f, 1.0f);
            dump_intensity = std::clamp(rpm_frac * thr_frac, 0.15f, 1.0f);
            dump_peak_rpm = std::min(peak_decoupled_rpm, top_rpm * 1.05f);
            started_ms = now_ms;
            duration_ms = static_cast<std::uint64_t>(180.0f + 200.0f * dump_intensity);
            active = true;
        }
        peak_decoupled_rpm = 0.0f;
    }

    if (!active) return out;
    if (raw_rt < 0.25f || raw_lt >= 0.25f || now_ms < started_ms || (now_ms - started_ms) >= duration_ms) {
        active = false;
        return out;
    }

    const float u =
        static_cast<float>(now_ms - started_ms) / static_cast<float>(std::max<std::uint64_t>(1u, duration_ms));
    const float decay = std::pow(std::max(0.0f, 1.0f - u), 1.5f);
    out.active = true;
    out.instant_lockup = true;
    out.torque_mult = 1.0f + 0.85f * dump_intensity * decay;

    // Anti-bog RPM floor during standing / low-speed clutch dumps so RAGE transfers flywheel
    // momentum into wheelspin instead of dragging the engine straight down to idle.
    if (road_speed_ms < 14.0f) {
        const float idle_rpm = std::min(850.0f, top_rpm * 0.15f);
        const float speed_t = std::clamp((road_speed_ms - 8.0f) / 6.0f, 0.0f, 1.0f);
        const float fade = std::max(u, speed_t);
        const float smooth_fade = fade * fade * (3.0f - 2.0f * fade);
        const float peak = std::min(dump_peak_rpm * 0.86f, top_rpm * 0.96f);
        const float floor_rpm = peak - (peak - idle_rpm) * smooth_fade;
        if (engine_rpm < floor_rpm) {
            out.target_engine_rpm = floor_rpm;
        }
    }
    return out;
}

AssistOutput evaluate_driving_assists(AssistLevel tcs, AssistLevel esc, bool power_slide_protect, bool burnout_active,
                                      float road_speed_ms, float raw_rt, float drift_angle_deg, float lateral_vel,
                                      const WheelSpeeds& wheels) {
    AssistOutput out{};
    if (burnout_active) return out;

    const float abs_angle = std::fabs(drift_angle_deg);
    apply_tcs_assist(tcs, road_speed_ms, raw_rt, wheels, out);
    apply_esc_assist(esc, road_speed_ms, abs_angle, lateral_vel, out);

    if (power_slide_protect && raw_rt >= 0.15f && road_speed_ms >= 6.0f && abs_angle >= 18.0f) {
        out.yield_gear_lock = true;
        out.throttle_cap = std::min(out.throttle_cap, 0.45f);
    }
    return out;
}

AbsOutput evaluate_abs(AssistLevel level, bool burnout_active, bool handbrake_held, float raw_lt,
                       float forward_speed_ms, const WheelSpeeds& wheels, float steering_x) noexcept {
    AbsOutput out{};
    if (level == AssistLevel::Off || burnout_active || handbrake_held || !std::isfinite(raw_lt) || raw_lt <= 0.12f ||
        !std::isfinite(forward_speed_ms) || std::fabs(forward_speed_ms) < 3.0f) {
        return out;
    }

    // Keep straight-line braking in RAGE's peak longitudinal grip window, and dynamically lift
    // the roll floor when steering (Cornering Brake Control / CBC) so tires keep lateral steering
    // grip instead of washing out under hard combined braking + turning:
    //   Sport ABS: 0.78 straight (22% slip) -> 0.85 turning (15% slip)
    //   Full ABS:  0.82 straight (18% slip) -> 0.89 turning (11% slip)
    const float abs_steer = std::isfinite(steering_x) ? std::clamp(std::fabs(steering_x), 0.0f, 1.0f) : 0.0f;
    const float steer_u = std::clamp((abs_steer - 0.15f) / 0.70f, 0.0f, 1.0f);
    const float cbc_boost = 0.07f * steer_u * steer_u * (3.0f - 2.0f * steer_u);
    const float base_roll = (level == AssistLevel::Sport) ? 0.78f : 0.82f;
    const float min_roll = std::clamp(base_roll + cbc_boost, 0.75f, 0.90f);
    const float slip_thresh = 1.0f - min_roll;
    out.armed = true;
    out.min_roll_factor = min_roll;

    const float abs_fwd = std::fabs(forward_speed_ms);
    const std::size_t n = std::min<std::size_t>(wheels.sample_count, wheels.samples.size());
    float worst = 0.0f;
    for (std::size_t i = 0; i < n; ++i) {
        const WheelSample& w = wheels.samples[i];
        if (!w.valid || !w.grounded || !std::isfinite(w.rolling_mps)) continue;
        const float road = (std::isfinite(w.longitudinal_mps) && std::fabs(w.longitudinal_mps) >= 1.0f)
                               ? std::fabs(w.longitudinal_mps)
                               : abs_fwd;
        const float rolling = std::fabs(w.rolling_mps);
        const float slip = std::clamp(std::max(0.0f, road - rolling) / std::max(0.5f, road), 0.0f, 1.0f);
        worst = std::max(worst, slip);
    }
    out.worst_slip = worst;
    out.active = (worst >= slip_thresh);
    out.cbc_active = out.active && (cbc_boost > 0.005f);
    return out;
}

namespace {

constexpr float kMphPerMps = 2.2369363f;

struct DriftAssistTuning {
    float start_deg;
    float full_deg;
    float least_power;
    float least_steer;
};

DriftAssistTuning drift_assist_tuning(DriftAssistLevel level) noexcept {
    if (level == DriftAssistLevel::Light) return {45.0f, 75.0f, 0.70f, 0.85f};
    if (level == DriftAssistLevel::Strong) return {25.0f, 45.0f, 0.30f, 0.45f};
    return {35.0f, 60.0f, 0.50f, 0.65f};  // Balanced (DriveLab default level 3)
}

bool tcs_wheel_eligible(const WheelSample& w) noexcept {
    return w.valid && w.driven && w.grounded && std::isfinite(w.longitudinal_mps) && std::isfinite(w.rolling_mps) &&
           w.longitudinal_mps >= -0.3f && w.rolling_mps >= 0.0f;
}

}  // namespace

TcsOutput TractionControlState::step(AssistLevel level, bool burnout_active, float raw_rt, const WheelSpeeds& wheels,
                                     float dt_sec) {
    TcsOutput out{};
    if (burnout_active || !std::isfinite(dt_sec) || dt_sec <= 0.0f || dt_sec > 0.2f) {
        reset();
        return out;
    }

    float worst_slip = 0.0f;
    float min_driven_speed = 1e9f;
    int eligible = 0;
    const std::size_t n = std::min<std::size_t>(wheels.sample_count, wheels.samples.size());
    for (std::size_t i = 0; i < n; ++i) {
        const WheelSample& w = wheels.samples[i];
        if (!tcs_wheel_eligible(w)) continue;
        const float road = std::max(0.0f, w.longitudinal_mps);
        const float rolling = std::max(0.0f, w.rolling_mps);
        const float slip = std::clamp(std::max(0.0f, rolling - road) / std::max(0.5f, rolling), 0.0f, 1.0f);
        worst_slip = std::max(worst_slip, slip);
        min_driven_speed = std::min(min_driven_speed, road);
        ++eligible;
    }
    out.worst_slip = worst_slip;

    if (level == AssistLevel::Off || !std::isfinite(raw_rt) || raw_rt <= 0.05f || eligible == 0) {
        reset();
        return out;
    }
    // Smooth speed-based launch fade-in (replaces abrupt step-in wall at 20 mph):
    //   Full TCS:  exempt below 15 mph, smooth fade-in 15..25 mph, 14% slip target, 0.15 floor
    //   Sport TCS: exempt below 25 mph, smooth fade-in 25..45 mph, 32% slip target, 0.45 floor
    //              so high-power launches never suddenly bog when crossing 20 mph.
    const bool is_sport = (level == AssistLevel::Sport);
    const float mph = min_driven_speed * kMphPerMps;
    const float fade_lo = is_sport ? 25.0f : 15.0f;
    const float fade_hi = is_sport ? 45.0f : 25.0f;
    if (mph < fade_lo) {
        reset();
        return out;
    }
    const float u = std::clamp((mph - fade_lo) / (fade_hi - fade_lo), 0.0f, 1.0f);
    const float authority = u * u * (3.0f - 2.0f * u);

    const float target = is_sport ? 0.32f : 0.14f;
    const float gain = is_sport ? 2.4f : 4.0f;
    const float min_scale = is_sport ? 0.45f : 0.15f;
    const float error = worst_slip - target;
    const float raw_goal = (error <= 0.0f) ? 1.0f : std::max(min_scale, 1.0f - error * gain);
    const float goal = 1.0f - authority * (1.0f - raw_goal);
    const float attack = is_sport ? 0.07f : 0.035f;
    const float release = is_sport ? 0.24f : 0.28f;
    const float response = (goal < scale) ? attack : release;
    scale += (goal - scale) * (1.0f - std::exp(-dt_sec / response));
    if (scale > 0.999f && goal >= 1.0f) scale = 1.0f;
    scale = std::clamp(scale, min_scale, 1.0f);
    out.throttle_scale = scale;
    out.active = scale < 0.97f;
    return out;
}

float compute_body_slip_angle_deg(float local_vx, float local_vy) noexcept {
    if (!std::isfinite(local_vx) || !std::isfinite(local_vy)) return 0.0f;
    if (local_vy <= 0.0f) return 0.0f;  // Reverse parking stays completely inert
    const float speed = std::hypot(local_vx, local_vy);
    if (speed < 1.0f) return 0.0f;
    constexpr float kRadToDeg = 57.2957795f;
    return std::atan2(local_vx, local_vy) * kRadToDeg;
}

DriftAssistOutput DriftAssistState::step(DriftAssistLevel level, bool permitted, float raw_rt, float speed_ms,
                                         float slip_angle_deg, float steering_x, float dt_sec) {
    if (level == DriftAssistLevel::Off || !permitted || !std::isfinite(raw_rt) || !std::isfinite(dt_sec) ||
        dt_sec <= 0.0f || dt_sec > 0.2f || !std::isfinite(speed_ms) || !std::isfinite(slip_angle_deg)) {
        reset();
        return {};
    }
    const DriftAssistTuning t = drift_assist_tuning(level);
    const float body = std::fabs(slip_angle_deg);
    const float raw_rate = (last_body < 0.0f) ? 0.0f : std::clamp((body - last_body) / dt_sec, -160.0f, 160.0f);
    last_body = body;
    rate += (raw_rate - rate) * (1.0f - std::exp(-dt_sec / 0.08f));

    // Only project look-ahead once the car is genuinely sideways (> 60% of start angle).
    const float ahead = (body > t.start_deg * 0.6f) ? (std::max(0.0f, rate) * 0.25f) : 0.0f;
    float over = std::clamp((body + ahead - t.start_deg) / (t.full_deg - t.start_deg), 0.0f, 1.0f);
    // Smooth speed fade: inert below 25 MPH, full authority from 45 MPH.
    over *= std::clamp((speed_ms * kMphPerMps - 25.0f) / 20.0f, 0.0f, 1.0f);

    // Same sign between steering_x (+right) and slip_angle_deg (+right) means counter-steering out.
    const bool catching = (body >= 3.0f) && std::isfinite(steering_x) && (steering_x * slip_angle_deg > 0.0f);
    const float target_steer = catching ? 1.0f : (1.0f - (1.0f - t.least_steer) * over);
    const float target_throttle = 1.0f - (1.0f - t.least_power) * over * (catching ? 0.5f : 1.0f);

    const float steer_resp = (target_steer < steer_scale) ? 0.08f : (catching ? 0.04f : 0.20f);
    steer_scale += (target_steer - steer_scale) * (1.0f - std::exp(-dt_sec / steer_resp));
    const float thr_resp = (target_throttle < throttle) ? 0.08f : 0.15f;
    throttle += (target_throttle - throttle) * (1.0f - std::exp(-dt_sec / thr_resp));
    if (throttle > 0.999f && target_throttle >= 1.0f) throttle = 1.0f;
    if (steer_scale > 0.999f && target_steer >= 1.0f) steer_scale = 1.0f;

    steer_scale = std::clamp(steer_scale, 0.0f, 1.0f);
    throttle = std::clamp(throttle, 0.0f, 1.0f);
    active = (steer_scale < 0.995f) || (throttle < 0.995f);
    return {steer_scale, throttle, active};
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
