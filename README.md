<h1 align="center">NativeTransmission</h1>

<p align="center">
  Standalone <a href="https://github.com/letilav0/VISE">VISE</a> plugin for GTA VI (1.0.2.1) that adds true manual transmission with dedicated accelerator/brake pedals in forward and reverse gears, auto-detecting controller and keyboard controls, a 3-phase tachometer/gear HUD, and startup update alerts across any compatible port.
</p>

---

<div align="center">

[![GitHub Downloads (all assets, all releases)](https://img.shields.io/github/downloads/0xAuro/NativeTransmission/total?label=Total%20Downloads&style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases)
[![GitHub Release Date](https://img.shields.io/github/release-date/0xAuro/NativeTransmission?style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases/latest)
[![GitHub Release Version](https://img.shields.io/github/v/release/0xAuro/NativeTransmission?style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases/latest)

![GitHub repo size](https://img.shields.io/github/repo-size/0xAuro/NativeTransmission?style=for-the-badge)
[![GitHub Issues](https://img.shields.io/github/issues/0xAuro/NativeTransmission?style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/issues)
[![GitHub License](https://img.shields.io/github/license/0xAuro/NativeTransmission?label=License&style=for-the-badge&logo=gnu&logoColor=white)](https://github.com/0xAuro/NativeTransmission/blob/main/LICENSE)
[![VISE plugin](https://img.shields.io/static/v1?label=VISE&message=plugin&labelColor=555555&color=8B5CF6&style=for-the-badge)](https://github.com/letilav0/VISE)

</div>

## Disclaimer

GPL-3.0-or-later. Not affiliated with the game's rights holder. This repo ships no game files, assets, saves, or proprietary SDK binaries. You supply your own copy.

`.asi` plugins run native code inside the host. Only use mods from sources you trust.

## Compatibility & Requirements

- Windows 10 or 11 x64
- GTA VI build `1.0.2.1` on any VISE-compatible port/runtime (such as [vodka](https://github.com/skuza-oss/vodka) and other compatible hosts)
- [VISE loader](https://github.com/letilav0/VISE) (`v0.9.1+` recommended) with a working `plugins/` folder

## Quick start

### Install

1. Download **`NativeTransmission-vX.Y.Z.zip`** from [Releases](https://github.com/0xAuro/NativeTransmission/releases).
2. Extract `NativeTransmission.asi` and `NativeTransmission.ini` into your host's **`plugins/`** directory alongside your other VISE modules.

### Build from source

- Visual Studio 2022+ (MSVC C++20) and CMake 3.24+

```powershell
git clone https://github.com/0xAuro/NativeTransmission.git
cd NativeTransmission
cmake -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Copy `build\Release\NativeTransmission.asi` and `NativeTransmission.ini.example` (renamed to `NativeTransmission.ini`) into `plugins/`.

## Features & Controls

- **Auto-detecting input (`input = auto`, default):** Both controller and keyboard bindings work out of the box without switching modes.
  - **Controller:** `X` shift up, `B` shift down, `X + B` toggle manual/auto, `LB` clutch, hold `DOWN` + `B` to cycle the HUD.
  - **Keyboard:** `[` shift up, `]` shift down, `-` clutch, `=` toggle manual/auto, `0` cycle the HUD.
- **True manual Reverse & Braking:**
  - Shift down from `1` into `R` and up from `R` into `1` explicitly; stays locked in `R` when stopping.
  - In forward gears (`1..N`), **LT** is purely a brake (no accidental shift into reverse, no revving, no reverse lights; native brake hold + brake lights at a stop).
  - In Reverse (`R`), **RT** drives reverse smoothly, **LT** brakes, and reverse lights stay lit.
- **3-phase HUD toggle:** Press the gauge toggle (`hold DOWN + B` on controller or `0` on keyboard) to cycle:
  1. **Full gauge** (tachometer, gear indicator, and speed)
  2. **Gear only** (compact gear ring indicator)
  3. **Off**
- **NativeFirstPerson coexistence:** Automatically offsets the `CAR GAUGE` camera-menu prompt above `FIRST PERSON` when `NativeFirstPerson.asi` is loaded.
- **Startup update & VISE version alerts:** Non-blocking GitHub release check (`check_updates = true`) and remote `vise-compat.json` check (`warn_outdated_vise = true`), coordinated with [NativeFirstPerson](https://github.com/0xAuro/NativeFirstPerson) and [NativeQuit](https://github.com/0xAuro/NativeQuit) so alerts stack cleanly and deduplicate VISE warnings.

## Releases

See [CHANGELOG.md](CHANGELOG.md).

## Credits

NativeTransmission builds directly on the work of:

- **[Eq-Transmission-control](https://github.com/MonolithBI/Eq-Transmission-control)** by **MonolithBI** (GPL-3.0-or-later) — standalone VISE C++ plugin architecture, SDL3/keyboard hooks, native camera-menu prompt, and ImGui tachometer HUD.
- **[Manual-6](https://github.com/jackonick/Manual-6)** by **jackonick** (GPL-3.0-or-later) — original manual gearbox logic, game RVA/offset research, and `larp-gauge` dial design.
- **NativeTransmission** enhancements & maintenance — [@0xAuro](https://github.com/0xAuro).

See [CREDITS.md](CREDITS.md) for full dependency credits.

## License

**GPL-3.0-or-later**. See [LICENSE](LICENSE).
