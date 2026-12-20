# Changelog

All notable changes to NativeTransmission will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [0.1.3](https://github.com/0xAuro/NativeTransmission/compare/v0.1.2...v0.1.3) (2026-12-20)


### Bug Fixes

* suppress X/B holds in manual mode and fix auto tap replay ([#10](https://github.com/0xAuro/NativeTransmission/issues/10)) ([87a8eba](https://github.com/0xAuro/NativeTransmission/commit/87a8ebab1c975538c8b5c391caa320a07166e4b3))

## [Unreleased]

## [0.1.2] - 2026-12-20

### Added
- `hud_start_mode` (`verbose` / `minimal` / `off`) in `NativeTransmission.ini` and the Pause Menu (`Startup Gauge`) so the gauge can start hidden and be toggled on anytime with `D-Pad Down + B` (or `0` on keyboard).
- **Start in Manual** toggle in the Pause Menu and moving `1st -> Reverse` slam engine wear.
- Embedded [Kenney Input Prompts](https://kenney.nl/assets/input-prompts) (CC0 1.0, adapted via `@thyaguster` MIT) rendered via VISE ABI 1.10 canvases (`create_canvas`/`update_canvas`/`draw_canvas`), auto-adapting to Xbox, PlayStation, Nintendo Switch, and Keyboard/Mouse across footer prompts (including horizontal D-Pad and paired bumpers), action rows, and inline description hints.
- Shared overlapped PlayStation HID reader (`sony_hid.hpp`) so DualSense, DualSense Edge, and DualShock 4 controllers work over USB and Bluetooth even on hosts that hide Sony pads from SDL3.
- **Pause Menu Entry** toggle under `GAUGE & SYSTEM` with a warning that turning it off requires setting `pause_menu = true` in `NativeTransmission.ini` to restore it.

### Changed
- Enabled the in-game Pause Menu entry by default (`pause_menu = true`).
- Redesigned the Pause Menu settings page to match the native Settings UI proportions, grouped section headers (`GENERAL & HUD`, `DRIVING FEEL`, `REALISM & WEAR`, `GAUGE & SYSTEM`), smooth scrolling with a vertical scrollbar, pill toggle switches, thin native sliders, and `Value i / N < >` selectors.
- Rebalanced engine wear (`0.1x`–`5.0x` scale, `2.5s` redline grace with smooth cooldown decay).
- Removed `.portwatch` and stored listing images in `assets/`.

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
