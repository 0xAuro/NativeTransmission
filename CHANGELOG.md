# Changelog

All notable changes to NativeTransmission will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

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
