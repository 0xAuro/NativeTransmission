<p align="center">
  <img src="https://raw.githubusercontent.com/0xAuro/NativeTransmission/refs/heads/main/assets/icon.jpg" alt="NativeTransmission Logo" width="100">
</p>

<h1 align="center">NativeTransmission</h1>

<p align="center">
  Standalone <a href="https://github.com/letilav0/VISE">VISE</a> plugin that adds a full drivetrain &amp; transmission suite: 3-mode shifting (Native Auto, Real Auto PRND, and Manual), ratio-based idle creep, launch control, standing burnouts, exhaust pops/burbles/flames, TCS/ESC driving assists, heavy truck range/splitter &amp; Jake brake, 12 independently placeable HUD/telemetry widgets, and a 5-tab native Pause Menu with live controller rebinding.
</p>

---

<div align="center">

[![GitHub Downloads (all assets, all releases)](https://img.shields.io/github/downloads/0xAuro/NativeTransmission/total?label=Total%20Downloads&style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases)
[![GitHub Downloads (specific asset, latest release)](https://img.shields.io/github/downloads/0xAuro/NativeTransmission/latest/NativeTransmission-v0.9.1.zip?displayAssetName=false&style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases/tag/v0.9.1)
[![GitHub Release Date](https://img.shields.io/github/release-date/0xAuro/NativeTransmission?style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases/latest)
[![GitHub Release Version](https://img.shields.io/github/v/release/0xAuro/NativeTransmission?style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases/latest)

[![Mod size](https://img.shields.io/badge/Mod_Size-644.0_KiB-0891b2?style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases/tag/v0.9.1)
![GitHub repo size](https://img.shields.io/github/repo-size/0xAuro/NativeTransmission?style=for-the-badge)
[![GitHub Issues](https://img.shields.io/github/issues/0xAuro/NativeTransmission?style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/issues)

[![GitHub License](https://img.shields.io/github/license/0xAuro/NativeTransmission?label=License&style=for-the-badge&logo=gnu&logoColor=white)](https://github.com/0xAuro/NativeTransmission/blob/main/LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)](https://github.com/0xAuro/NativeTransmission/blob/main/CMakeLists.txt)
[![VISE plugin](https://img.shields.io/static/v1?label=VISE&message=plugin&labelColor=555555&color=8B5CF6&style=for-the-badge)](https://github.com/letilav0/VISE)

</div>

## Disclaimer

GPL-3.0-or-later. Not affiliated with the game's rights holder. This repo ships no game files, assets, saves, or proprietary SDK binaries.

> [!WARNING]
> `.asi` plugins run native code inside the host. Only use mods from sources you trust.

## Compatibility & Requirements

- Windows 10 or 11 x64
- Supported title build `1.0.2.1` on any VISE-compatible host runtime
- [VISE loader](https://github.com/letilav0/VISE) (`v1.2.0+` recommended) installed with a working `plugins/` folder

> [!IMPORTANT]
> Requires supported title build `1.0.2.1` and a VISE host with **ABI 1.10+** (`v1.2.0+` recommended for native settings pages). Older ABI 1.7 hosts will reject `NativeTransmission.asi` at load time.

## Quick start

### Install ![Static Badge](https://img.shields.io/badge/Easiest-o)

1. Download **`NativeTransmission-vX.Y.Z.zip`** from [Releases](https://github.com/0xAuro/NativeTransmission/releases) (match the release version).
2. Extract `NativeTransmission.asi` and `NativeTransmission.ini` into the host `plugins/` directory next to your other VISE modules.

No compiler or CMake needed.

### Build from source ![Static Badge](https://img.shields.io/badge/Devs-o?color=purple)

- Visual Studio 2022+ (MSVC C++20) and CMake 3.24+

```powershell
git clone https://github.com/0xAuro/NativeTransmission.git
cd NativeTransmission
cmake -B build -A x64 -DMT_BUILD_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Copy `build\Release\NativeTransmission.asi` and `NativeTransmission.ini.example` (renamed to `NativeTransmission.ini`) into `plugins/`.

## Config / How to use

- `NativeTransmission.ini` lives beside `NativeTransmission.asi`. Most gameplay and HUD settings can be tuned live from the in-game **Pause Menu -> Native Transmission** settings page, or by saving `NativeTransmission.ini` while playing.
- Default `input = auto` enables both controller and keyboard controls simultaneously.

<p align="center">
  <img src="assets/controls.png" alt="NativeTransmission Controls Table" width="100%">
</p>

| Action | Xbox | PlayStation | Switch Pro (position) | Keyboard |
| --- | --- | --- | --- | --- |
| Shift Up | `X` | `Square` | `Y` (West) | `[` |
| Shift Down | `B` | `Circle` | `A` (East) | `]` |
| Park (`P`) (hold ~1.2s, stopped) | Hold `B` | Hold `Circle` | Hold `A` (East) | Hold `]` |
| Toggle Manual / Auto | `X + B` | `Square + Circle` | `Y + A` | `=` |
| Clutch (hold, manual) | `LB` | `L1` | `L1` / `L` | `-` |
| Hands-off (hold) | `D-Pad Down` | `D-Pad Down` | `D-Pad Down` | -- |
| Cycle HUD (`Full -> Gear -> Off`) | `Down + B` | `Down + Circle` | `Down + A` | `0` |
| Accelerate (fwd & reverse) | `RT` | `R2` | `R2` / `ZR` | -- |
| Brake (all gears) | `LT` | `L2` | `L2` / `ZL` | -- |

> [!TIP]
> Buttons are mapped by physical position (SDL3 standard layout). Steam Deck uses Xbox labels (`A/B/X/Y`, `L1/R1`, `L2/R2`). All controls can be rebound in `NativeTransmission.ini`.

### Key options (`NativeTransmission.ini`)

Most settings can be tuned live from the 5-tab in-game **Pause Menu -> Native Transmission** settings page (**Transmission**, **Performance**, **Assists & Safety**, **HUD & Gauges**, **Controls**), including per-setting reset to default (`Y`/`Triangle`/`R`) and interactive live control rebinding.

- **Transmission & Feel:**
  - `start_mode = native_auto` (`native_auto`, `real_auto`, or `manual`), `real_auto_mode = true` (cycles `Native Auto -> Real Auto (PRND) -> Manual` on `X+B` / `=`).
  - `start_gear = first` (`first`, `neutral`, `park`), `require_clutch_to_shift = false`, `auto_downshift_first = true`, `reverse_lockout_moving = true`, `clutch_bite = 0.35`, `rev_retention = true`.
  - `idle_creep = true`, `creep_strength = 1.0`, `shift_throttle_cut = true`, `shift_throttle_cut_ms = 120`, `engine_braking = off`, `auto_brake_lights = true`.
  - Opt-in Automatic Upgrades: `auto_fast_shifts`, `auto_temp_manual`, `auto_hold_gear`, `auto_sport_mode` (`P R N D S` Sport mode with fast shifts, powerband hold & open exhaust valves).
- **Performance, Exhaust & Sound (all `off`/`false` by default):**
  - `real_world_tunes` (176 real-world vehicle powerband & gearing curves with automatic mod-shop stock restore), `launch_control` (`off`/`classic`/`sport`/`aggressive`), `launch_trigger` (`brake_gas`/`handbrake_gas`), `launch_rpm_pct`, `launch_turbo_spool`, `rev_limiter` (`stock`/`soft`/`hard`), `free_rev_audio`, `exhaust_volume_boost` (`0.0`–`8.0 dB`).
  - `exhaust_pops` (loud native bangs + car's own/mod-shop flames with min/max burst range, interval, min RPM, frequency), `overrun_burble` (audio-only lift crackles), `exhaust_flames` (`off`/`quickshift`/`backfire` supplemental stock PTFX flames), `exhaust_smoke`.
- **Assists, Realism & Heavy Trucks:**
  - `tcs_mode`, `esc_mode` (`off`/`sport`/`full`), `drift_assist` (`off`/`light`/`balanced`/`strong`), `trigger_grip_feedback` (`off`/`subtle`/`realistic`/`strong`), `power_slide_protection = false`.
  - `auto_clutch_when_armed = true`, `stall_engine = false`, `engine_damage = true`, `engine_damage_scale = 1.0`, `over_rev_limit = 1.15`.
  - `truck_range_splitter = off` (keyboard `L`/`K`), `jake_brake = false`.
- **HUD, Telemetry & Layout:**
  - `hud = true`, `hud_speedometer = true` (toggle off if using another speedometer), `hud_start_mode = verbose`, `hud_size = 150`, `hud_widget_scale = 1.35`, `speed_unit = mph`, `temp_unit = celsius`.
  - Optional widgets (all `false` by default): `hud_passenger_mode`, `hud_boost_gauge` (auto-hides on NA/EVs), `hud_fuel_gauge`, `hud_engine_sensors`, `hud_shift_light`, `hud_pedal_bars`, `hud_gforce_globe`, `hud_drift_telemetry`, `hud_shift_preview`, `hud_drag_timers`.
  - All 12 HUD elements can be positioned independently via `hud_*_x/y` or live in-game with a 12-element preview under **HUD & Gauges -> Positions**.
- **Controls & Updates:**
  - `input = auto` (default), `gamepad`, or `keyboard`; `pause_menu = true`, `check_updates = true`, `warn_outdated_vise = true`.

> [!NOTE]
> Diagnostic output is written to `vise.log` under the `[NativeTransmission]` prefix (`log = true` for verbose telemetry).

## Releases

See [CHANGELOG.md](CHANGELOG.md).

## Credits

NativeTransmission builds directly on the work of:

- **[Eq-Transmission-control](https://github.com/MonolithBI/Eq-Transmission-control)** by **MonolithBI** (GPL-3.0-or-later) — standalone VISE C++ plugin architecture, SDL3/keyboard hooks, native camera-menu prompt, and ImGui tachometer HUD.
- **[Manual-6](https://github.com/jackonick/Manual-6)** by **jackonick** (GPL-3.0-or-later) — original manual gearbox logic, game RVA/offset research, and `larp-gauge` dial design.
- **[Kerosene](https://github.com/ACDevkit/Kerosene)** by **ACDevkit** (MIT) — drivetrain, ECS component accessors, mid-function telemetry/audio/per-wheel brake hooks, launch control, overrun burble, exhaust flame/smoke research, turbo boost & sensor probing, and heavy truck drivetrain ideas (which in turn credits **VIper Manual Transmission** for upstream drivetrain research).
- **[DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab)** by **DriveLab contributors** (MIT) — native continuous exhaust & engine volume mixer hook (`0x83cad0`), per-wheel Traction Control (TCS), Look-Ahead Drift Assist, Tyre Heat, Rear-Wheel Steering, and impulse-trigger grip/TCS/ABS haptics (all automatically coexist with DriveLab when installed side-by-side).
- **NativeTransmission** enhancements & maintenance — [@0xAuro](https://github.com/0xAuro).
- **Button prompt icons** — [Kenney Input Prompts](https://kenney.nl/assets/input-prompts) (CC0 1.0 Public Domain), adapted via [@thyaguster](https://github.com/thyaguster) (MIT).

See [CREDITS.md](CREDITS.md) for full dependency credits.

## License

**GPL-3.0-or-later**. See [LICENSE](LICENSE).
