# Changelog

All notable changes to NativeTransmission will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [0.1.2] - 2026-12-20

### Added
- `hud_start_mode` (`verbose` / `minimal` / `off`) in `NativeTransmission.ini` and the Pause Menu (`Startup Gauge`) so the gauge can start hidden and be toggled on anytime with `D-Pad Down + B` (or `0` on keyboard).
- **Start in Manual** toggle in the Pause Menu and moving `1st -> Reverse` slam engine wear.

### Changed
- Redesigned the opt-in Pause Menu settings page to match the native Settings UI proportions, grouped section headers (`GENERAL & HUD`, `DRIVING FEEL`, `REALISM & WEAR`, `GAUGE & SYSTEM`), smooth scrolling with a vertical scrollbar, pill toggle switches, thin native sliders, `Value i / N < >` selectors, and circular gamepad button badges.
- Rebalanced engine wear (`0.1x`–`5.0x` scale, `2.5s` redline grace with smooth cooldown decay).

### Fixed
- Fixed the `5x` exponential `SET_VEHICLE_ENGINE_HEALTH` damage multiplier so engine wear applies linearly.
- Fixed pressing Back (`B` / `Esc`) in the Pause Menu settings page occasionally closing the entire Pause Menu, and added gameplay-resume / non-pause UI guards.

## [0.1.0] - 2026-12-20

### Added
- Initial release of **NativeTransmission**, building on [Eq-Transmission-control](https://github.com/MonolithBI/Eq-Transmission-control) (MonolithBI) and [Manual-6](https://github.com/jackonick/Manual-6) (jackonick).
- Auto-detecting controller and keyboard input mode (`input = auto`, default).
- True manual reverse shifting (`1st <-> R`) with dedicated pedal routing: **RT** accelerates in forward and reverse gears, **LT** brakes in all gears without accidental reverse engagement or revving.
- Native stopped brake hold and brake lights (`VEHICLE::SET_VEHICLE_BRAKE` / `SET_VEHICLE_BRAKE_LIGHTS`) plus persistent reverse lights in `R`.
- 3-phase gauge HUD toggle cycling **Full gauge -> Gear only -> Off**.
- Automatic `CAR GAUGE` camera-menu prompt offset when `NativeFirstPerson.asi` is loaded.
- Non-blocking startup update check and remote `vise-compat.json` VISE version alerts with cross-mod stacking and deduplication alongside NativeFirstPerson and NativeQuit.
- `PlayerDetect::keep_alive()` to prevent auto-mode gauge blips when reversing or braking.
