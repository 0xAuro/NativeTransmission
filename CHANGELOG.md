# Changelog

All notable changes to NativeTransmission will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [0.8.0](https://github.com/0xAuro/NativeTransmission/compare/v0.7.0...v0.8.0) (2026-12-28)


### Features

* add independent per-element size sliders for every component in the HUD Layout tab ([51444e9](https://github.com/0xAuro/NativeTransmission/commit/51444e97fcfd397ca3e790ffca3b4f125519821c))
* redesign the in-game settings menu using the native game settings screen with tabs, live button icons, a dedicated HUD Layout preview tab, and built-in Restore Default / Restore All support (automatically falls back on older VISE builds) ([bedea87](https://github.com/0xAuro/NativeTransmission/commit/bedea87756a8ee171b1b7f22287096e3529cbf9c))


### Bug Fixes

* highlight the entire HUD group when adjusting Core Position X/Y in HUD Layout preview ([d10c5ff](https://github.com/0xAuro/NativeTransmission/commit/d10c5ffe786bc8b5b22516f3ab8a9a9e885ba2bd))

## [0.7.0](https://github.com/0xAuro/NativeTransmission/compare/v0.6.2...v0.7.0) (2026-12-27)


### Features

* add a keyboard Park key, mouse side-button shifting (Mouse 4/5), smooth keyboard soft throttle, and plane throttle hold ([632ec3d](https://github.com/0xAuro/NativeTransmission/commit/632ec3de338996c154fffbaca49443d4f4603cc4))
* add an optional random min/max delay range for exhaust pop bursts in the Performance menu ([b7e0a12](https://github.com/0xAuro/NativeTransmission/commit/b7e0a127263234c6134f738e6f078b8b6951006a))
* allow other speedometer and gauge mods to read your current gear, including Park and Neutral ([f4a79cd](https://github.com/0xAuro/NativeTransmission/commit/f4a79cdcd9c14a8715d84c6a8153c2b0fd36dca4))
* display native button icons for keyboard keys, mouse buttons, and all controller bindings in the settings menu ([4992ef9](https://github.com/0xAuro/NativeTransmission/commit/4992ef9adebf659909be0147b165efa7315560b3))
* show live custom button icons in settings descriptions and add the Burble Max Pops tuning option ([f6f464a](https://github.com/0xAuro/NativeTransmission/commit/f6f464a8bf6e7645ff0a4e4a715462b53f28c052))


### Bug Fixes

* eliminate pause menu lag on external Frame Generation overlays and prevent crashes when hot-reloading plugins ([8a92ce2](https://github.com/0xAuro/NativeTransmission/commit/8a92ce2458340a3d786e50c07f3c6c5f0962fab6))
* fix keyboard Line-Lock burnouts, temporary manual override in automatic mode, high-FPS shift timing, and gear readout for other mods when stalled ([8a92ce2](https://github.com/0xAuro/NativeTransmission/commit/8a92ce2458340a3d786e50c07f3c6c5f0962fab6))
* fix keyboard W/S braking and reversing in Manual and Real Auto modes so they match controller behavior ([4992ef9](https://github.com/0xAuro/NativeTransmission/commit/4992ef9adebf659909be0147b165efa7315560b3))
* fix Real Auto getting stuck in 1st gear on keyboard and prevent Native Auto from creeping or getting stuck in gear ([f6f464a](https://github.com/0xAuro/NativeTransmission/commit/f6f464a8bf6e7645ff0a4e4a715462b53f28c052))
* improve controller detection and shifting compatibility across different game setups ([911addd](https://github.com/0xAuro/NativeTransmission/commit/911addd5670af34486296220ba8adde606ee070e))
* improve PlayStation Bluetooth controller compatibility and pause menu focus handling ([f6f464a](https://github.com/0xAuro/NativeTransmission/commit/f6f464a8bf6e7645ff0a4e4a715462b53f28c052))
* restore the on-screen Car Gauge prompt when holding the Hands-Off button ([cc3015f](https://github.com/0xAuro/NativeTransmission/commit/cc3015f6d3b46954f6135b85be2158f73d6247f5))

## [0.6.2](https://github.com/0xAuro/NativeTransmission/compare/v0.6.1...v0.6.2) (2026-12-25)


### Bug Fixes

* **drivetrain:** wire Clutch Bite, Rev Retention, Burnout, Start Gear, Jake Brake, and Auto-Park at Gas Station ([#73](https://github.com/0xAuro/NativeTransmission/issues/73)) ([6db1a24](https://github.com/0xAuro/NativeTransmission/commit/6db1a24b0b9e8c1e56ea6a194c9a347e9d45a8e9))
* **engine:** use car-by-car redline threshold and exempt normal top-gear driving from engine wear ([#70](https://github.com/0xAuro/NativeTransmission/issues/70)) ([90beb00](https://github.com/0xAuro/NativeTransmission/commit/90beb00e22e3ac546dc4310fe2b35397591e314c))
* **exhaust:** improve pops and bangs randomness with SplitMix32 and prevent shift/lift burst overlap ([7774c1a](https://github.com/0xAuro/NativeTransmission/commit/7774c1aa2aadcb98b735079d8dffa777bc551030))
* **gearbox:** lock onto player vehicle gearbox immediately via ECS ([e4f89db](https://github.com/0xAuro/NativeTransmission/commit/e4f89db1dadd3c43dd808dc4a5be29472ce01cea))
* **gearbox:** route brake and reverse by signed forward speed and lock out reverse in Real Auto Drive ([7774c1a](https://github.com/0xAuro/NativeTransmission/commit/7774c1aa2aadcb98b735079d8dffa777bc551030))
* **input:** harden GameInput, SDL3, Pause Menu, and keyboard controller handling ([#71](https://github.com/0xAuro/NativeTransmission/issues/71)) ([322a125](https://github.com/0xAuro/NativeTransmission/commit/322a12534e3e1ef92968f922f0aa8078dcd0693b))
* **input:** prefer game IAT GameInputCreate over system DLL ([e4f89db](https://github.com/0xAuro/NativeTransmission/commit/e4f89db1dadd3c43dd808dc4a5be29472ce01cea))
* **input:** release driving controls in mod shops, paint shops, and cutscenes via live CControl probe ([7774c1a](https://github.com/0xAuro/NativeTransmission/commit/7774c1aa2aadcb98b735079d8dffa777bc551030))
* **passenger:** yield gearbox, brake, exhaust, and input control when riding as passenger ([#67](https://github.com/0xAuro/NativeTransmission/issues/67)) ([1c14583](https://github.com/0xAuro/NativeTransmission/commit/1c145830ae1920d26e7e2044c3ade943ec66c734))
* **vehicle:** enable motorcycles while excluding scooters and non-geared vehicles ([8ec89f9](https://github.com/0xAuro/NativeTransmission/commit/8ec89f9dd97366273089e4309d247bcd67e896e7))
* **vehicle:** smarter 64-bit vehicle verification and no-reverse gearbox handling ([#74](https://github.com/0xAuro/NativeTransmission/issues/74)) ([8ec89f9](https://github.com/0xAuro/NativeTransmission/commit/8ec89f9dd97366273089e4309d247bcd67e896e7))
* **vehicle:** strictly limit transmission control to automobiles (exclude scooters, bikes, and quadbikes) ([7774c1a](https://github.com/0xAuro/NativeTransmission/commit/7774c1aa2aadcb98b735079d8dffa777bc551030))


### Performance Improvements

* cache exhaust outlets and dial geometry, throttle probes, and debounce pause-menu INI writes ([#72](https://github.com/0xAuro/NativeTransmission/issues/72)) ([1e74d18](https://github.com/0xAuro/NativeTransmission/commit/1e74d181e84e2d40667530d45c57457b22e2e1fc))

## [0.6.1](https://github.com/0xAuro/NativeTransmission/compare/v0.6.0...v0.6.1) (2026-12-24)


### Bug Fixes

* **input:** keep GameInput hook active for late-connecting pads and apply reverse brake deadzone ([#60](https://github.com/0xAuro/NativeTransmission/issues/60)) ([f8ef1e7](https://github.com/0xAuro/NativeTransmission/commit/f8ef1e70a483b38ac074764b10f00576a18878bd))

## [0.6.0](https://github.com/0xAuro/NativeTransmission/compare/v0.5.0...v0.6.0) (2026-12-24)


### Features

* **assists:** add Traction Control (TCS), Electronic Stability Control (ESC), power-slide protection, and heavy truck range/splitter with Jake brake ([d27e3d7](https://github.com/0xAuro/NativeTransmission/commit/d27e3d77922be92ae8c69fecbf6e592d0071d7fd))
* **hud:** add 12 independently placeable telemetry widgets (Boost, Fuel, Engine & Climate Sensors C/F, G-Force Globe, Drift & Drag Timers, Shift Light, Pedal Bars, Next-Gear Preview), live 12-element layout editor, and speedometer toggle ([d27e3d7](https://github.com/0xAuro/NativeTransmission/commit/d27e3d77922be92ae8c69fecbf6e592d0071d7fd))
* **performance:** add 2-step launch control, line-lock burnouts, Soft/Hard fuel-cut rev limiters, native exhaust pops & bangs (0-6 burst range), overrun burble on lift, exhaust flames & smoke, and free-rev audio pitch ([d27e3d7](https://github.com/0xAuro/NativeTransmission/commit/d27e3d77922be92ae8c69fecbf6e592d0071d7fd))
* **transmission:** add 3-mode cycle (Native Auto, Real Auto PRND, Manual), hold-only Park, auto-Park in service menus, auto-downshift to 1st, reverse lockout, clutch bite, and automatic upgrades ([d27e3d7](https://github.com/0xAuro/NativeTransmission/commit/d27e3d77922be92ae8c69fecbf6e592d0071d7fd))
* **ui:** redesign Pause Menu into 5 tabs with live controller/keyboard rebinding, native button icons, and per-setting reset to default ([d27e3d7](https://github.com/0xAuro/NativeTransmission/commit/d27e3d77922be92ae8c69fecbf6e592d0071d7fd))


### Bug Fixes

* **vehicle:** exclude planes, helicopters, boats, bicycles, and scooters from transmission interception and fix RAGE 9 vector packing ([d27e3d7](https://github.com/0xAuro/NativeTransmission/commit/d27e3d77922be92ae8c69fecbf6e592d0071d7fd))

## [0.5.0](https://github.com/0xAuro/NativeTransmission/compare/v0.4.1...v0.5.0) (2026-12-24)


### Features

* keep brake lights lit while stopped in automatic mode ([#54](https://github.com/0xAuro/NativeTransmission/issues/54)) ([a8cc213](https://github.com/0xAuro/NativeTransmission/commit/a8cc213108da72ddc2eabfbcbd906c864bd1d040))


### Bug Fixes

* **driving:** preserve auto-mode keyboard clutch, release controls on pause, and allow shifting while stalled ([#52](https://github.com/0xAuro/NativeTransmission/issues/52)) ([f3661b5](https://github.com/0xAuro/NativeTransmission/commit/f3661b5dfb770808e37a7b37d02c293616efffbf))
* **hud:** probe NativeQuit closing event immediately on unhide and close handle after unregister ([cf67fb4](https://github.com/0xAuro/NativeTransmission/commit/cf67fb4863a6f93a1b52936204d702d9948ed403))
* **hud:** probe NativeQuit closing event on unhide and close handle after unregister ([#49](https://github.com/0xAuro/NativeTransmission/issues/49)) ([cf67fb4](https://github.com/0xAuro/NativeTransmission/commit/cf67fb4863a6f93a1b52936204d702d9948ed403))
* **pause:** show configured bindings, guard open key-repeat, and preserve UTF-8 BOM INIs ([#53](https://github.com/0xAuro/NativeTransmission/issues/53)) ([4ebedcb](https://github.com/0xAuro/NativeTransmission/commit/4ebedcb18f10b3c836041ad57a08ce058e52b474))
* **plugin:** join startup update workers, synchronize live config, and guard teardown ([#51](https://github.com/0xAuro/NativeTransmission/issues/51)) ([0f5d98b](https://github.com/0xAuro/NativeTransmission/commit/0f5d98b0c65db67de3a622d7333c9fc20428d083))

## [0.4.1](https://github.com/0xAuro/NativeTransmission/compare/v0.4.0...v0.4.1) (2026-12-23)


### Bug Fixes

* **input:** hand off manual controls while phone is open and allow shifting out of Park before revving ([#43](https://github.com/0xAuro/NativeTransmission/issues/43)) ([f0c0bbc](https://github.com/0xAuro/NativeTransmission/commit/f0c0bbcaf18d97b3b84baa38becde6a79d6d63de))
* **ui:** use cleaner rectangular Enter keycap icon ([#42](https://github.com/0xAuro/NativeTransmission/issues/42)) ([66d10d3](https://github.com/0xAuro/NativeTransmission/commit/66d10d3ccd0ec06c0f406a9fc0779c1b2759270b))

## [0.4.0](https://github.com/0xAuro/NativeTransmission/compare/v0.3.0...v0.4.0) (2026-12-22)


### Features

* prune explicitly deprecated keys from outdated NativeTransmission.ini ([#27](https://github.com/0xAuro/NativeTransmission/issues/27)) ([efc40aa](https://github.com/0xAuro/NativeTransmission/commit/efc40aa21d6cee8fab93613012b79e53d1d40bed))


### Bug Fixes

* **hud:** show gauge immediately on entry and use native UI prompt ([#40](https://github.com/0xAuro/NativeTransmission/issues/40)) ([f818e30](https://github.com/0xAuro/NativeTransmission/commit/f818e3018b4338e208bd715afe7011e55d650f3a))
* track saved drive states per gearbox and time out missing SDL3 ([#32](https://github.com/0xAuro/NativeTransmission/issues/32)) ([429ee1e](https://github.com/0xAuro/NativeTransmission/commit/429ee1eadbc4712c6a2561fec4daf4b324b7f3f6))

## [0.3.0](https://github.com/0xAuro/NativeTransmission/compare/v0.2.1...v0.3.0) (2026-12-21)


### Features

* add unified NativeSeries one-time feature alerts ([#20](https://github.com/0xAuro/NativeTransmission/issues/20)) ([77a7190](https://github.com/0xAuro/NativeTransmission/commit/77a7190eac5dfc6cbc872caedc08b597f6da60ca))
* append missing template keys to outdated NativeTransmission.ini ([#22](https://github.com/0xAuro/NativeTransmission/issues/22)) ([8dadc3b](https://github.com/0xAuro/NativeTransmission/commit/8dadc3b9d3b7a9deb25631a3af6efcf269448006))


### Bug Fixes

* smooth cross-mod toast board and 15s alert duration ([#23](https://github.com/0xAuro/NativeTransmission/issues/23)) ([73bd232](https://github.com/0xAuro/NativeTransmission/commit/73bd23236f40f290330fb6dcbc2bc99bb4f359f4))
* support PlayStation and multi-controller input via GameInput hook ([#25](https://github.com/0xAuro/NativeTransmission/issues/25)) ([8ce96a6](https://github.com/0xAuro/NativeTransmission/commit/8ce96a6feb2bc46d513fde9acb70b78df01e6bda))

## [0.2.1](https://github.com/0xAuro/NativeTransmission/compare/v0.2.0...v0.2.1) (2026-12-21)


### Bug Fixes

* stack CAR GAUGE prompt accurately above all active camera-menu rows ([#17](https://github.com/0xAuro/NativeTransmission/issues/17)) ([fba0670](https://github.com/0xAuro/NativeTransmission/commit/fba067041290f4eeb70980e72776472dd50a6385))

## [0.2.0](https://github.com/0xAuro/NativeTransmission/compare/v0.1.3...v0.2.0) (2026-12-21)


### Features

* auto-park, native Park handbrake, clutch coast, Pause Menu & stall fixes ([#16](https://github.com/0xAuro/NativeTransmission/issues/16)) ([80a5795](https://github.com/0xAuro/NativeTransmission/commit/80a5795473da1dee5d454edbc4fcd975fb5894b5))
* use VISE v0.9.5 prompt_stack_snapshot API ([#14](https://github.com/0xAuro/NativeTransmission/issues/14)) ([657fed5](https://github.com/0xAuro/NativeTransmission/commit/657fed57b31aea6edfc3f77301674e5fc7d03a6d))

## [0.1.3](https://github.com/0xAuro/NativeTransmission/compare/v0.1.2...v0.1.3) (2026-12-20)


### Bug Fixes

* suppress X/B holds in manual mode and fix auto tap replay ([#10](https://github.com/0xAuro/NativeTransmission/issues/10)) ([87a8eba](https://github.com/0xAuro/NativeTransmission/commit/87a8ebab1c975538c8b5c391caa320a07166e4b3))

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
