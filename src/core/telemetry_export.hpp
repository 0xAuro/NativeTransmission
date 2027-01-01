// Stable C ABI external telemetry snapshot exported by NativeTransmission.asi
// (alongside NativeTransmission_GetDriverGear) so partner HUDs and companion mods
// (e.g. DriveLab, Drive HUD) can read live assist badges and drivetrain state via
// GetProcAddress without linking against NativeTransmission.
#pragma once

#include <cstdint>

#include "core/hud.hpp"
#include "core/shared_state.hpp"

// ---- Active Assist / Status Badge Flags (NtTelemetryV1::assist_flags) -------
inline constexpr std::uint32_t NT_ASSIST_ABS = 1u << 0;
inline constexpr std::uint32_t NT_ASSIST_ABS_CBC = 1u << 1;
inline constexpr std::uint32_t NT_ASSIST_TCS = 1u << 2;
inline constexpr std::uint32_t NT_ASSIST_ESC = 1u << 3;
inline constexpr std::uint32_t NT_ASSIST_DRIFT = 1u << 4;
inline constexpr std::uint32_t NT_ASSIST_BURNOUT = 1u << 5;
inline constexpr std::uint32_t NT_ASSIST_LAUNCH_STAGED = 1u << 6;
inline constexpr std::uint32_t NT_ASSIST_LAUNCH_READY = 1u << 7;
inline constexpr std::uint32_t NT_ASSIST_BRAKE_HOT = 1u << 8;
inline constexpr std::uint32_t NT_ASSIST_BRAKE_FADE = 1u << 9;
inline constexpr std::uint32_t NT_ASSIST_JAKE_BRAKE = 1u << 10;
inline constexpr std::uint32_t NT_ASSIST_SOFT_THROTTLE = 1u << 11;
inline constexpr std::uint32_t NT_ASSIST_POWER_SLIDE = 1u << 12;

// ---- Drivetrain / Transmission State Flags (NtTelemetryV1::state_flags) -----
inline constexpr std::uint32_t NT_STATE_DRIVING = 1u << 0;
inline constexpr std::uint32_t NT_STATE_MANUAL = 1u << 1;
inline constexpr std::uint32_t NT_STATE_REAL_AUTO = 1u << 2;
inline constexpr std::uint32_t NT_STATE_SPORT = 1u << 3;
inline constexpr std::uint32_t NT_STATE_PARKED = 1u << 4;
inline constexpr std::uint32_t NT_STATE_NEUTRAL = 1u << 5;
inline constexpr std::uint32_t NT_STATE_REVERSE = 1u << 6;
inline constexpr std::uint32_t NT_STATE_CLUTCH = 1u << 7;
inline constexpr std::uint32_t NT_STATE_TEMP_MANUAL = 1u << 8;
inline constexpr std::uint32_t NT_STATE_LIMITER_CUT = 1u << 9;

// Version 1 C ABI struct. Callers MUST set `size = sizeof(NtTelemetryV1)` before
// calling `NativeTransmission_GetTelemetryV1(&out)`.
struct NtTelemetryV1 {
    std::uint32_t size;          // caller sets sizeof(NtTelemetryV1); callee writes bytes filled
    std::uint32_t abi_version;   // 1
    std::int32_t gear;           // -2=P, -1=R, 0=N, 1..N=forward, INT32_MIN=not driving
    std::uint32_t drive_mode;    // 0=NativeAuto (Stock), 1=Manual, 2=RealAuto
    std::uint32_t assist_flags;  // bitmask of NT_ASSIST_*
    std::uint32_t state_flags;   // bitmask of NT_STATE_*
    float rpm;                   // live engine RPM (0 when not driving)
    float top_rpm;               // redline RPM (0 when unknown)
    float brake_peak_temp_c;     // peak brake rotor temperature in deg C (0 when inactive)
    float driven_wheel_slip;     // peak driven-wheel slip ratio (0..1+)
};

static_assert(sizeof(NtTelemetryV1) == 40u, "NtTelemetryV1 ABI size must remain 40 bytes");

namespace mt {

struct TelemetrySnapshotInput {
    bool in_vehicle = false;
    bool is_driver = false;
    bool probe_fresh = false;
    bool driving = false;
    DriveMode drive_mode = DriveMode::Stock;
    std::int32_t raw_gear = 0;
    bool parked = false;
    bool in_reverse = false;
    bool neutral = false;
    bool sport = false;
    bool clutch = false;
    bool temp_manual = false;
    bool limiter_cutting = false;
    bool abs_active = false;
    bool abs_cbc_active = false;
    bool tcs_active = false;
    bool esc_active = false;
    bool drift_assist_active = false;
    bool burnout_active = false;
    bool launch_staged = false;
    bool launch_ready = false;
    bool brake_hot_active = false;
    bool brake_fade_active = false;
    bool jake_active = false;
    bool kb_soft_active = false;
    bool power_slide_active = false;
    float rpm = 0.0f;
    float top_rpm = 0.0f;
    float brake_peak_temp_c = 0.0f;
    float driven_wheel_slip = 0.0f;
};

inline NtTelemetryV1 build_telemetry_v1(const TelemetrySnapshotInput& in) noexcept {
    NtTelemetryV1 out{};
    out.size = sizeof(NtTelemetryV1);
    out.abi_version = 1u;
    if (!in.in_vehicle || !in.is_driver || !in.probe_fresh) {
        out.gear = (-2147483647 - 1);  // INT32_MIN
        return out;
    }
    out.gear = resolve_display_gear(in.drive_mode, in.driving, in.parked, in.in_reverse, in.neutral, in.raw_gear);
    out.drive_mode = static_cast<std::uint32_t>(in.drive_mode);

    std::uint32_t af = 0u;
    if (in.abs_active) af |= NT_ASSIST_ABS;
    if (in.abs_cbc_active) af |= NT_ASSIST_ABS_CBC;
    if (in.tcs_active) af |= NT_ASSIST_TCS;
    if (in.esc_active) af |= NT_ASSIST_ESC;
    if (in.drift_assist_active) af |= NT_ASSIST_DRIFT;
    if (in.burnout_active) af |= NT_ASSIST_BURNOUT;
    if (in.launch_staged) af |= NT_ASSIST_LAUNCH_STAGED;
    if (in.launch_ready) af |= NT_ASSIST_LAUNCH_READY;
    if (in.brake_hot_active) af |= NT_ASSIST_BRAKE_HOT;
    if (in.brake_fade_active) af |= NT_ASSIST_BRAKE_FADE;
    if (in.jake_active) af |= NT_ASSIST_JAKE_BRAKE;
    if (in.kb_soft_active) af |= NT_ASSIST_SOFT_THROTTLE;
    if (in.power_slide_active) af |= NT_ASSIST_POWER_SLIDE;
    out.assist_flags = af;

    std::uint32_t sf = 0u;
    if (in.driving) sf |= NT_STATE_DRIVING;
    if (in.drive_mode == DriveMode::Manual) sf |= NT_STATE_MANUAL;
    if (in.drive_mode == DriveMode::RealAuto) sf |= NT_STATE_REAL_AUTO;
    if (in.sport) sf |= NT_STATE_SPORT;
    if (in.parked) sf |= NT_STATE_PARKED;
    if (in.neutral) sf |= NT_STATE_NEUTRAL;
    if (in.in_reverse) sf |= NT_STATE_REVERSE;
    if (in.clutch) sf |= NT_STATE_CLUTCH;
    if (in.temp_manual) sf |= NT_STATE_TEMP_MANUAL;
    if (in.limiter_cutting) sf |= NT_STATE_LIMITER_CUT;
    out.state_flags = sf;

    out.rpm = in.rpm;
    out.top_rpm = in.top_rpm;
    out.brake_peak_temp_c = in.brake_peak_temp_c;
    out.driven_wheel_slip = in.driven_wheel_slip;
    return out;
}

}  // namespace mt
