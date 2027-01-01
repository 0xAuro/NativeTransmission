# NativeTransmission External Telemetry C API

NativeTransmission exports two lock-free, zero-dependency C functions from `NativeTransmission.asi` so companion mods and custom HUDs (such as DriveLab or Drive HUD) can display live gear, drive mode, and active assist alerts without linking against NativeTransmission.

Both exports are safe to call from any thread (including overlay render threads).

## 1. Current Driver Gear (`NativeTransmission_GetDriverGear`)

```cpp
using NtGetDriverGearFn = int32_t(__cdecl*)();
// Returns: -2 = Park, -1 = Reverse, 0 = Neutral, 1..N = forward gear, INT32_MIN = not driving.
```

## 2. Full Assist & Drivetrain Telemetry (`NativeTransmission_GetTelemetryV1`)

```cpp
#include <cstdint>

constexpr uint32_t NT_ASSIST_ABS           = 1u << 0;
constexpr uint32_t NT_ASSIST_ABS_CBC       = 1u << 1;
constexpr uint32_t NT_ASSIST_TCS           = 1u << 2;
constexpr uint32_t NT_ASSIST_ESC           = 1u << 3;
constexpr uint32_t NT_ASSIST_DRIFT         = 1u << 4;
constexpr uint32_t NT_ASSIST_BURNOUT       = 1u << 5;
constexpr uint32_t NT_ASSIST_LAUNCH_STAGED = 1u << 6;
constexpr uint32_t NT_ASSIST_LAUNCH_READY  = 1u << 7;
constexpr uint32_t NT_ASSIST_BRAKE_HOT     = 1u << 8;
constexpr uint32_t NT_ASSIST_BRAKE_FADE    = 1u << 9;
constexpr uint32_t NT_ASSIST_JAKE_BRAKE    = 1u << 10;
constexpr uint32_t NT_ASSIST_SOFT_THROTTLE = 1u << 11;
constexpr uint32_t NT_ASSIST_POWER_SLIDE   = 1u << 12;

constexpr uint32_t NT_STATE_DRIVING     = 1u << 0;
constexpr uint32_t NT_STATE_MANUAL      = 1u << 1;
constexpr uint32_t NT_STATE_REAL_AUTO   = 1u << 2;
constexpr uint32_t NT_STATE_SPORT       = 1u << 3;
constexpr uint32_t NT_STATE_PARKED      = 1u << 4;
constexpr uint32_t NT_STATE_NEUTRAL     = 1u << 5;
constexpr uint32_t NT_STATE_REVERSE     = 1u << 6;
constexpr uint32_t NT_STATE_CLUTCH      = 1u << 7;
constexpr uint32_t NT_STATE_TEMP_MANUAL = 1u << 8;
constexpr uint32_t NT_STATE_LIMITER_CUT = 1u << 9;

struct NtTelemetryV1 {
    uint32_t size;              // Caller MUST set sizeof(NtTelemetryV1) (40 bytes)
    uint32_t abi_version;       // 1
    int32_t  gear;              // -2=P, -1=R, 0=N, 1..N=forward, INT32_MIN=not driving
    uint32_t drive_mode;        // 0=NativeAuto, 1=Manual, 2=RealAuto
    uint32_t assist_flags;      // Bitmask of NT_ASSIST_*
    uint32_t state_flags;       // Bitmask of NT_STATE_*
    float    rpm;               // Live engine RPM
    float    top_rpm;           // Redline RPM
    float    brake_peak_temp_c; // Peak brake rotor temp (C)
    float    driven_wheel_slip; // Peak driven-wheel slip ratio
};

using NtGetTelemetryV1Fn = int32_t(__cdecl*)(NtTelemetryV1* out);
```

### Example Lookup

```cpp
HMODULE nt = GetModuleHandleW(L"NativeTransmission.asi");
if (nt) {
    auto get_tel = reinterpret_cast<NtGetTelemetryV1Fn>(
        GetProcAddress(nt, "NativeTransmission_GetTelemetryV1"));
    if (get_tel) {
        NtTelemetryV1 t{};
        t.size = sizeof(t);
        if (get_tel(&t) && t.gear != INT32_MIN) {
            bool abs_cbc = (t.assist_flags & NT_ASSIST_ABS_CBC) != 0;
            bool lc_ready = (t.assist_flags & NT_ASSIST_LAUNCH_READY) != 0;
            bool brk_fade = (t.assist_flags & NT_ASSIST_BRAKE_FADE) != 0;
        }
    }
}
```
