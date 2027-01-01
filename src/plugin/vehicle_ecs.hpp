// 1.0.2.1 ECS component accessors, direct engine/climate/voltage/boost probes,
// and short-lived pedal override helper. All memory reads are SEH-guarded and
// byte-signature verified against the supported game build.
#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>

namespace mt::plugin {

struct EcsVehicleInfo {
    std::uint32_t ecs_id = 0;
    std::uint32_t model_joaat = 0;  // 32-bit JOAAT model name hash from CVehicle+0x20 -> CModelInfo+0x68
    std::uintptr_t trans_comp = 0;
    std::uintptr_t engine_comp = 0;
    std::uintptr_t gearbox = 0;
    std::uintptr_t engine = 0;
    std::uintptr_t control = 0;
    std::uintptr_t audio_owner = 0;
    bool is_electric = false;
    bool valid = false;
};

struct EcsTuneSnapshot {
    std::uintptr_t ratio_arr = 0;
    std::uintptr_t defp = 0;
    std::uint32_t count = 0;
    std::int32_t engaged = 0;
    float ratios[10]{};
    float torque = 0.0f;
    bool valid = false;
};

struct DirectEngineProbe {
    float coolant_c = std::numeric_limits<float>::quiet_NaN();
    float outside_c = std::numeric_limits<float>::quiet_NaN();
    float voltage = std::numeric_limits<float>::quiet_NaN();
    float load_pct = 0.0f;
    bool valid = false;
};

struct TurboProbe {
    bool fitted = false;
    float signal = 0.0f;  // 0..1 normalized turbo voice output
};

// Initializes ECS resolvers with the game image base & size (from VISE target_image()).
void ecs_init(std::uintptr_t image_base, std::size_t image_size);
bool ecs_layout_ok();

// Resolves the vehicle's ECS ID and drivetrain components from its 2-cell script handle.
EcsVehicleInfo ecs_inspect_vehicle(std::uint64_t veh_lo, std::uint64_t veh_hi);

// Writes a short-lived pedal input override (gas or brake, 0..1) directly to the vehicle controller.
void ecs_write_pedal(std::uintptr_t control, std::uint64_t action, float value, int duration_ms = 55);

// Writes the engine's live angular velocity (rad/s at engine + 0x34) directly for rev-limiter
// overshoot capping / hard-cut bounce without ever cutting the driver's gas pedal.
void ecs_set_engine_rpm(std::uintptr_t engine, float rpm);

// Reads live gear-ratio array, engine definition torque, and engaged gear for real-world vehicle tuning.
EcsTuneSnapshot ecs_read_tune_snapshot(const EcsVehicleInfo& info);

// Applies tuned (or stock-restored) gear ratios, definition torque (defp + 0x20), and
// static torque-capacity gates (engine + 0x78 and engine_comp + 0x170, MIT DriveLab).
bool ecs_write_tune_values(const EcsVehicleInfo& info, const EcsTuneSnapshot& snap, const float* ratios,
                           std::uint32_t count, float target_tq);

// Reads coolant/motor temp, ambient outside temp, battery/alternator voltage, and engine load.
DirectEngineProbe ecs_probe_engine(const EcsVehicleInfo& info);

// Reads turbo voice presence and normalized spool signal (0..1).
TurboProbe ecs_probe_turbo(const EcsVehicleInfo& info);

// Triggers the game's clean exhaust-only pop (native_lift=false) or native
// throttle-release overrun rumble (native_lift=true) via the 0x500604c voice router.
bool ecs_trigger_exhaust_pop(std::uint32_t ecs_id, bool native_lift = false, float intensity = 0.85f);

enum class ControlState : std::uint8_t { Unknown = 0, Enabled = 1, Disabled = 2 };

// Queries the game's live CControl action state (bound + enabled + not disabled) for a
// control action hash (e.g. INPUT_VEH_ACCELERATE). Returns Unknown if the probe is
// unavailable or the hash is not present in CControl's action table.
ControlState ecs_query_control_state(std::uint32_t action_hash);

// Forces or releases the reverse backup lamps (bit 9 = 0x200) on the vehicle's ECS
// lights component so reverse lights stay solidly lit in Reverse even while braking or creeping.
bool ecs_set_reverse_light_override(std::uint32_t ecs_id, bool on);

}  // namespace mt::plugin
