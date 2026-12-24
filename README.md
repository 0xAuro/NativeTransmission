<p align="center">
  <img src="https://raw.githubusercontent.com/0xAuro/NativeTransmission/refs/heads/main/assets/icon.jpg" alt="NativeTransmission Logo" width="100">
</p>

<h1 align="center">NativeTransmission</h1>

<p align="center">
  Standalone <a href="https://github.com/letilav0/VISE">VISE</a> plugin that adds true manual transmission with dedicated accelerator/brake pedals in forward and reverse gears, ratio-based idle creep, auto-detecting controller and keyboard controls, a 3-phase tachometer/gear HUD, and startup update alerts across any compatible port.
</p>

---

<div align="center">

[![GitHub Downloads (all assets, all releases)](https://img.shields.io/github/downloads/0xAuro/NativeTransmission/total?label=Total%20Downloads&style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases)
[![GitHub Downloads (specific asset, latest release)](https://img.shields.io/github/downloads/0xAuro/NativeTransmission/latest/NativeTransmission-v0.5.0.zip?displayAssetName=false&style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases/tag/v0.5.0)
[![GitHub Release Date](https://img.shields.io/github/release-date/0xAuro/NativeTransmission?style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases/latest)
[![GitHub Release Version](https://img.shields.io/github/v/release/0xAuro/NativeTransmission?style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases/latest)

[![Mod size](https://img.shields.io/badge/Mod_Size-324.6_KiB-0891b2?style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases/tag/v0.5.0)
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
- [VISE loader](https://github.com/letilav0/VISE) (`v0.9.10+` recommended) installed with a working `plugins/` folder

> [!IMPORTANT]
> Requires supported title build `1.0.2.1` and a VISE host with **ABI 1.10** (`v0.9.10+` recommended). Older ABI 1.7 hosts will reject `NativeTransmission.asi` at load time.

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

- **`input = auto`** (default), `gamepad`, or `keyboard`.
- **`pause_menu = true`** (default): adds a native-styled **Native Transmission** settings page to the in-game Pause Menu.
- **`speed_unit = mph`** (default) or `kmh`.
- **`idle_creep = true`** (default), **`creep_strength = 1.0`** (`0.2`-`2.0`): gently creeps in 1st, 2nd (weaker), and Reverse when off brakes and clutch (disabled in Park and 3rd+).
- **`shift_throttle_cut = true`** (default), **`shift_throttle_cut_ms = 120`** (`20`-`500` ms): brief throttle cut on upshifts for crisp rev drops.
- **`auto_clutch_when_armed = true`** (default): returns `LB` to the game while armed in a vehicle so drive-by aiming/shooting works in manual mode.
- **`stall_engine = false`** (default): opt-in engine stalling when lugging at a stop in 2nd+ gear without clutch (restart by pressing `RT` with clutch or in `P`/1st).
- **`engine_damage = true`** (default), **`engine_damage_scale = 1.0`** (`0.1`-`5.0` multiplier): light engine wear in manual mode from sustained redlining (`> 2.5s`), bad downshifts, and moving forward-to-Reverse slams (`> 5 mph`), clamped at a 10% engine health floor so it smokes/struggles without exploding (`engine_damage = false` disables wear, `over_rev_limit = off` allows unrestricted money-shifts).
- **`hud = true`**, **`hud_start_mode = verbose`** (`verbose`, `minimal`, or `off`), `hud_size = 150`, `hud_x = 18.5`, `hud_y = 96.5`.
- **`check_updates = true`** (default): one-shot startup check against `https://github.com/0xAuro/NativeTransmission/releases/latest`.
- **`warn_outdated_vise = true`** (default): startup warning when installed VISE is below this release's `vise-compat.json` pins (deduplicated with [NativeFirstPerson](https://github.com/0xAuro/NativeFirstPerson) and [NativeQuit](https://github.com/0xAuro/NativeQuit)).

> [!NOTE]
> Diagnostic output is written to `vise.log` under the `[NativeTransmission]` prefix (`log = true` for verbose telemetry).

## Releases

See [CHANGELOG.md](CHANGELOG.md).

## Credits

NativeTransmission builds directly on the work of:

- **[Eq-Transmission-control](https://github.com/MonolithBI/Eq-Transmission-control)** by **MonolithBI** (GPL-3.0-or-later) — standalone VISE C++ plugin architecture, SDL3/keyboard hooks, native camera-menu prompt, and ImGui tachometer HUD.
- **[Manual-6](https://github.com/jackonick/Manual-6)** by **jackonick** (GPL-3.0-or-later) — original manual gearbox logic, game RVA/offset research, and `larp-gauge` dial design.
- **NativeTransmission** enhancements & maintenance — [@0xAuro](https://github.com/0xAuro).
- **Button prompt icons** — [Kenney Input Prompts](https://kenney.nl/assets/input-prompts) (CC0 1.0 Public Domain), adapted via [@thyaguster](https://github.com/thyaguster) (MIT).

See [CREDITS.md](CREDITS.md) for full dependency credits.

## License

**GPL-3.0-or-later**. See [LICENSE](LICENSE).
