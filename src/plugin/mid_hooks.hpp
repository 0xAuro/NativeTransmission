// SafetyHook mid-function hooks for build 1.0.2.1:
//   - Per-wheel speed telemetry (0x5198abf) for TCS
//   - Per-wheel angular velocity / drive-impulse intervention (0x51911f8) for Line-Lock & ESC
//   - Free-rev neutral audio RPM pitch (0x83ea47)
//   - Turbo spool audio on Launch Control (0xa9f4a5)
//   - Dashboard 51-float packet capture (0x3d3d80e) for oil temp & battery voltage
// Every hook validates its exact byte signature before installing.
#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>

#include "core/drivetrain_assist.hpp"

namespace mt::plugin {

struct WheelBrakeCmd {
    std::uintptr_t gearbox = 0;
    std::uintptr_t engine = 0;
    std::uint8_t wheel_mask = 0;  // bit0=FL, bit1=FR, bit2=RL, bit3=RR
    bool free_roll = false;       // Neutral / Clutch-In free-rolling wheel spin sync
    bool abs_active = false;      // Per-wheel ABS anti-lockup floor (2-wheel bikes & 4-8 wheel cars)
    float abs_min_roll_factor = 0.0f;
    float engine_brake_slip = 0.0f;  // 0..0.15 driven-wheel negative longitudinal slip (physics engine braking)
    float forward_speed_ms = 0.0f;
    float vehicle_speed_ms = 0.0f;
    float esc_strength = 0.0f;  // 0..1
    std::uint64_t stamp_ms = 0;
};

struct DashboardTelemetry {
    float oil_temp_c = std::numeric_limits<float>::quiet_NaN();
    float voltage = std::numeric_limits<float>::quiet_NaN();
    bool valid = false;
};

void mid_hooks_install(std::uintptr_t image_base, std::size_t image_size);
void mid_hooks_remove();

// Sets the active player vehicle target for telemetry & audio hooks.
void mid_hooks_set_target(std::uint32_t ecs_id, std::uintptr_t gearbox, std::uintptr_t engine,
                          std::uintptr_t audio_owner, bool free_rev_active, float free_rev_pitch,
                          bool launch_spool_active, std::uint64_t now_ms);

// Sets the player vehicle's real acoustic enclosure factor (0 = open air, 1 = tunnel/garage).
void mid_hooks_set_enclosure(float enclosure);

// Sets the tunnel reverb preset (0 = Off, 1 = Subtle, 2 = Realistic, 3 = Loud).
void mid_hooks_set_reverb_mode(std::uint8_t mode);

// Tracks Manual mode and recent real manual shifts/downshifts so phantom game downshift
// audio events (0x5BBB19E3 via 0x8407b0, 0x84000321/0x9EDF8C0A via 0x83ff90) fired during
// hard/emergency braking are dropped cleanly.
void mid_hooks_set_manual_mode(bool manual_active);
void mid_hooks_note_manual_shift(std::uint64_t now_ms, bool is_downshift);

// Sets the active rev-limiter engine torque multiplier (0.0..1.0) applied directly
// inside the physics-thread engine torque hook (0x519cf90, MIT DriveLab).
void mid_hooks_set_rev_limiter_torque_mult(float mult);
float mid_hooks_last_engine_torque();

// Sets continuous native exhaust & engine volume boost in dB (0.0 = stock, up to 8.0 dB).
// Hooks the continuous mixer at 0x83cad0 (MIT DriveLab), completely separate from Exhaust Dynamics pops.
void mid_hooks_set_exhaust_volume_db(float db);

// Updates Tyre Heat (0x5191270) and Speed-Sensitive Rear-Wheel Steering (0x5135ca0)
// physics hooks for the active player vehicle (MIT DriveLab).
void mid_hooks_set_chassis_physics(bool tyre_heat_on, bool rear_steer_on, std::uint32_t model_joaat,
                                   float forward_speed_ms, float abs_slide_deg);

// Submits a per-wheel brake/line-lock command (pass wheel_mask=0 to cancel).
void mid_hooks_set_wheel_brake(const WheelBrakeCmd& cmd);

struct AbsDiagSnapshot {
    std::uint32_t hook_hits = 0;
    std::uint32_t clamped_wheels = 0;
    int wheel_count = 0;
    float min_omega_mps = 0.0f;
};
AbsDiagSnapshot mid_hooks_take_abs_diag();

// Polls the latest per-wheel linear speeds (m/s) for the active vehicle.
WheelSpeeds mid_hooks_poll_wheels();

// Polls the latest dashboard packet values (oil temp, voltage).
DashboardTelemetry mid_hooks_poll_dashboard();

// Arms the 0x500604c audio mixer voice router on the calling thread so the next
// 0x8407b0 exhaust event routes strictly to the clean exhaust-only pop pair
// (lift_mode=false) or native throttle-release overrun rumble clip (lift_mode=true).
bool mid_hooks_exhaust_router_ready();
void mid_hooks_arm_exhaust_router(std::uint32_t route_mask, bool lift_mode);
void mid_hooks_disarm_exhaust_router();

// Service/interaction menu detection via read-only PAD::DISABLE_CONTROL_ACTION
// and HUD::_OPEN_LIST_MENU_AT_COORDS / _CLOSE_LIST_MENU observers.
bool mid_hooks_veh_accel_disabled();
bool mid_hooks_list_menu_open();

// Drives the native per-wheel brake rotor temperature (CWheel + 0x13dc, 0..800 C)
// in Manual and Real Auto when Brake Heat & Fade is enabled (untouched when inactive).
void mid_hooks_set_brake_heat_override(bool active, const float* wheel_temps_c, std::uint8_t count);

}  // namespace mt::plugin
