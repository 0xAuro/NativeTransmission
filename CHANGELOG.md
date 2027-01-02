# Changelog

All notable changes to NativeTransmission will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [0.10.1](https://github.com/0xAuro/NativeTransmission/compare/v0.10.0...v0.10.1) (2027-01-02)


### Bug Fixes

* compatibility patch for newer runners, VISE v1.3.0, Wine/macOS, and DriveLab (works cleanly alongside DriveLab regardless of load order and fixes separated-folder font and version detection) ([9d0c721](https://github.com/0xAuro/NativeTransmission/commit/9d0c721b99906539c2ce6c7d3e42d075d293e847))
* translate the in-game settings menu into all 13 game languages with automatic language detection and a manual Language selector at the bottom of the Controls tab ([732161e](https://github.com/0xAuro/NativeTransmission/commit/732161e38acde0124e9aa1ec2b80f90d46881346))

## [0.10.0](https://github.com/0xAuro/NativeTransmission/compare/v0.9.1...v0.10.0) (2027-01-02)


### Features

* add a customizable Status Badge Strip (Text or Pills for ABS, ABS-CBC, TCS, ESC, PSP, LAUNCH, LC READY, BRK HOT, and BRK FADE) plus smart HUD compaction and collective Telemetry Stack movement in HUD Layout ([3a5bdbb](https://github.com/0xAuro/NativeTransmission/commit/3a5bdbb545446ec14649af45f641752cc4028821))
* add a Sport (S) option to Start Gear so Real Auto can start directly in Sport mode ([26ecca5](https://github.com/0xAuro/NativeTransmission/commit/26ecca57c54c05c40fc3831b44288cf39d20aab1))
* add an open exhaust valves option for Manual mode matching Sport mode volume ([ee3afe5](https://github.com/0xAuro/NativeTransmission/commit/ee3afe57f77c376bd5a2b76cc54cc6de86cc1547))
* add Auto-Switch on Phone for Manual mode and let non-conflicting keyboard and back-paddle shift keys work on calls ([c7ee03b](https://github.com/0xAuro/NativeTransmission/commit/c7ee03b8e2099f046239a450426de0e49b71fb4b))
* add independent position and size controls for the Minimal (Gear-Only) gauge plus a minimap safe-zone outline in HUD Layout previews ([fb63623](https://github.com/0xAuro/NativeTransmission/commit/fb63623dbf7573d99a0113ed2c8e6773183d919d))
* add Neutral gear between Reverse and 1st in Manual mode for free-revving and coasting ([54ef24e](https://github.com/0xAuro/NativeTransmission/commit/54ef24e918fd94bf63a32ac68c029509ab26ad22))
* add opt-in Brake Heat and Brake Fade (Carbon Ceramic, Cast Iron, Heavy Heat Soak) driving the glowing disc rotors with per-vehicle brake bias, trigger judder, and faster cooling in cold air, rain, wet roads, and shallow water crossings ([dcde760](https://github.com/0xAuro/NativeTransmission/commit/dcde76048bdb052deda86d9df4bfe9a8cafdc53c))
* add optional progressive rev-limiter controller vibration scaled per car and gear to the optimal shift point ([7c22dda](https://github.com/0xAuro/NativeTransmission/commit/7c22dda1cdbaff0c6f8d30f57a6cd49602fbb77a))
* add per-wheel Anti-Lock Brakes (ABS) with Cornering Brake Control (Off, Sport, and Full) for cars, trucks, and motorbikes ([8ba4129](https://github.com/0xAuro/NativeTransmission/commit/8ba4129cc74e80c130a85ee26ce0087c22a1b6f2))
* allow clutch dumping and neutral drops in Manual mode for aggressive launches and drift clutch-kicks without engine bog ([71596fd](https://github.com/0xAuro/NativeTransmission/commit/71596fd5bbd1d73aa93afacf38a4a5a734033013))
* automatically detect DriveLab at runtime, hiding and deferring Tyre Heat, Rear-Wheel Steering, Look-Ahead Drift Assist, and tire-slip trigger rumble to DriveLab while keeping Brake Fade trigger feedback and all transmission features active ([7630c24](https://github.com/0xAuro/NativeTransmission/commit/7630c24ea4344d18d2d67580af5992ca2a7cea01))
* expand Engine and Climate Sensors with live HP and lb-ft or BHP and Nm output, peak brake rotor temperature, engine health percentage, and tire slip percentage ([6ccd7a0](https://github.com/0xAuro/NativeTransmission/commit/6ccd7a0d07a1cfc0923683a7ddd26584db20ed38))
* overhaul the HUD with 10 gauge designs (Tach, Classic, Modern, Minimal, Sport, Retro, Cyber, Horizon, Rally, and Ring), 5 fonts, custom colors, matching telemetry widget chrome with custom icons, and sharper text at every scale ([3a5bdbb](https://github.com/0xAuro/NativeTransmission/commit/3a5bdbb545446ec14649af45f641752cc4028821))
* ramp the Shift Light LED bar smoothly from idle through the full rev range and flash red at the optimal shift point ([6ccd7a0](https://github.com/0xAuro/NativeTransmission/commit/6ccd7a0d07a1cfc0923683a7ddd26584db20ed38))
* remove bundled Real-World Vehicle Tunes in favor of DriveLab (install DriveLab alongside NativeTransmission for per-vehicle real-world tunes) ([7630c24](https://github.com/0xAuro/NativeTransmission/commit/7630c24ea4344d18d2d67580af5992ca2a7cea01))
* replace brake-pedal engine braking with driven-wheel physics deceleration (Off, Subtle, Realistic, and Strong) plus a toggle for Real Auto Drive (D) ([be8fcdc](https://github.com/0xAuro/NativeTransmission/commit/be8fcdcecf89d09ab3159fcb1f8cfa860f5d0302))
* share live gear and assist alerts with companion HUD mods ([3a5bdbb](https://github.com/0xAuro/NativeTransmission/commit/3a5bdbb545446ec14649af45f641752cc4028821))


### Bug Fixes

* allow third-party HUD mods to display 1st and 2nd gear properly in Manual mode ([cfa6eb5](https://github.com/0xAuro/NativeTransmission/commit/cfa6eb5a8109e7b38a13f9d5a2e6a75ba4871498))
* automatically repair broken gear ratios on vehicles whose transmission upgrades leave an earlier gear longer than later gears ([6ccd7a0](https://github.com/0xAuro/NativeTransmission/commit/6ccd7a0d07a1cfc0923683a7ddd26584db20ed38))
* correct G-Force meter inertia direction and uncap live G readings above 2.0 G ([6ccd7a0](https://github.com/0xAuro/NativeTransmission/commit/6ccd7a0d07a1cfc0923683a7ddd26584db20ed38))
* keep brake lights lit steadily instead of flickering when holding the brake and lightly feathering throttle while inching forward ([71596fd](https://github.com/0xAuro/NativeTransmission/commit/71596fd5bbd1d73aa93afacf38a4a5a734033013))
* keep reverse lights solidly lit while in Reverse gear (even while braking or creeping) and stop brake-light blips when shifting out of Neutral in Real Auto ([99ca273](https://github.com/0xAuro/NativeTransmission/commit/99ca273cf4bb62ead08edd3ffdb7ad72bc39c5d3))
* keep turbo boost spooled during Launch Control staging for full-power launches ([6ea3a64](https://github.com/0xAuro/NativeTransmission/commit/6ea3a64c3a46c9523a486ba53603ca04b2a7c211))
* limit engine wear strictly to sustained rev-limiter, rev-bomb, bad downshift, or moving-reverse abuse so normal manual shifting causes zero wear ([6ccd7a0](https://github.com/0xAuro/NativeTransmission/commit/6ccd7a0d07a1cfc0923683a7ddd26584db20ed38))
* prevent Hard and Soft rev limiters from cutting power early on bumps or Sport pulls ([6ea3a64](https://github.com/0xAuro/NativeTransmission/commit/6ea3a64c3a46c9523a486ba53603ca04b2a7c211))
* prevent manual upshifts from cutting off active NOS or triggering the vehicle horn ([8bfdc40](https://github.com/0xAuro/NativeTransmission/commit/8bfdc4011f2ad053674581ec18618f5a8a4bb316))
* prevent Power-Slide Protection from unlocking manual gear selection during spinouts on grass or dirt ([be8fcdc](https://github.com/0xAuro/NativeTransmission/commit/be8fcdcecf89d09ab3159fcb1f8cfa860f5d0302))
* prioritize NPC and passenger dialogue prompts (Greet/Provoke on A/X/B/Y) over overlapping shift buttons when holding D-Pad Up in Manual and Real Auto modes ([e58317c](https://github.com/0xAuro/NativeTransmission/commit/e58317c7d036d787977f539819c366ea29fce032))
* restore Trigger Grip Feedback vibration for tire slip, TCS, and ABS on standard controllers ([7c22dda](https://github.com/0xAuro/NativeTransmission/commit/7c22dda1cdbaff0c6f8d30f57a6cd49602fbb77a))
* smooth Sport traction control launch fade-in so hard launches never suddenly bog ([6ea3a64](https://github.com/0xAuro/NativeTransmission/commit/6ea3a64c3a46c9523a486ba53603ca04b2a7c211))
* stop controller trigger and grip vibration immediately when pausing the game, opening menus, or losing window focus ([347beaa](https://github.com/0xAuro/NativeTransmission/commit/347beaa9458984f2041f4d6b9167f14bb5f4d1ed))

## [0.9.1](https://github.com/0xAuro/NativeTransmission/compare/v0.9.0...v0.9.1) (2026-12-31)


### Bug Fixes

* add opt-in Fast Manual Shifts toggle under Transmission -&gt; Shift & Coast Feel for instant sequential/DCT-style manual shifts (overrides Shift Throttle Cut) ([00d5b51](https://github.com/0xAuro/NativeTransmission/commit/00d5b516ee5b362e7462c71d12c64c78da444367))
* allow choosing Off, A, or R3 for Hands-Off Mode Switch (migrating existing On configs to A so it no longer conflicts with world markers) ([e042a73](https://github.com/0xAuro/NativeTransmission/commit/e042a739172c4a8271ab6f00f072521b69ae935c))
* make Shift Cut Duration control actual upshift completion time so short durations (e.g. 20 ms) snap into gear smoothly without waiting on the stock shift delay, and ensure Fast Manual Shifts cleanly overrides Shift Throttle Cut ([e55da4d](https://github.com/0xAuro/NativeTransmission/commit/e55da4dc890eb963a41b0d5f41486e39084c09e4))
* make Shift Throttle Cut properly cut throttle during manual upshifts so toggling it or adjusting its duration works as expected ([00d5b51](https://github.com/0xAuro/NativeTransmission/commit/00d5b516ee5b362e7462c71d12c64c78da444367))
* rescale all gears cleanly when upgrading a vehicle's transmission in the mod shop (fixes top gear becoming shorter than lower gears on cars like the Infernus) ([00d5b51](https://github.com/0xAuro/NativeTransmission/commit/00d5b516ee5b362e7462c71d12c64c78da444367))
* silence phantom downshift sounds and rev bounces during hard or emergency braking in Manual mode ([00d5b51](https://github.com/0xAuro/NativeTransmission/commit/00d5b516ee5b362e7462c71d12c64c78da444367))
* simplify controller Gauge Cycle to an On/Off toggle fixed to B and automatically migrate old INI bindings back to B ([e042a73](https://github.com/0xAuro/NativeTransmission/commit/e042a739172c4a8271ab6f00f072521b69ae935c))
* Soft and Hard rev limiters now let each car pull all the way to its true peak RPM before tapering smoothly or bouncing cleanly ([00d5b51](https://github.com/0xAuro/NativeTransmission/commit/00d5b516ee5b362e7462c71d12c64c78da444367))
* stop Reverse gear from creeping when Idle Creep is disabled or the clutch is held ([00d5b51](https://github.com/0xAuro/NativeTransmission/commit/00d5b516ee5b362e7462c71d12c64c78da444367))
* suppress manual shifting while holding D-Pad Up in a vehicle to talk to NPCs or passengers ([00d5b51](https://github.com/0xAuro/NativeTransmission/commit/00d5b516ee5b362e7462c71d12c64c78da444367))

## [0.9.0](https://github.com/0xAuro/NativeTransmission/compare/v0.8.0...v0.9.0) (2026-12-29)


### Features

* add A + RT Launch Control trigger option so LT + RT stays free for standing burnouts ([32b01c3](https://github.com/0xAuro/NativeTransmission/commit/32b01c37de609ca47ac7cb4c91fa896a17315477))
* add an optional Hands-Off + R3 toggle in Controls to cycle transmission modes, with a matching TOGGLE TRANSMISSION prompt above CAR GAUGE ([2c37246](https://github.com/0xAuro/NativeTransmission/commit/2c3724644ff3431ea914dbcb268a1c52cd2b3962))
* add Auto-Switch on Weapon toggle to switch Manual to Auto while armed and restore Manual when holstered ([32b01c3](https://github.com/0xAuro/NativeTransmission/commit/32b01c37de609ca47ac7cb4c91fa896a17315477))
* add Controller Trigger Grip Feedback (Off, Subtle, Realistic, Strong) in the Assists tab delivering tire-slip hum, 7.5 Hz TCS beat, and 7.5 Hz ABS lockup pulses to impulse triggers ([5e4e310](https://github.com/0xAuro/NativeTransmission/commit/5e4e31093a4155dba3eda705c97c65698f70f353))
* add Exhaust Dynamics setting (Off, Subtle, Realistic, Loud) for realistic tunnel, underpass, and wall reverb on exhaust pops and bangs ([21e4ced](https://github.com/0xAuro/NativeTransmission/commit/21e4cedf593609e181d638bfb70120cb87df5570))
* add Look-Ahead Drift Assist (Off / Light / Balanced / Strong) in the Assists tab to help catch high-speed slides while passing counter-steering 100% through ([f97581e](https://github.com/0xAuro/NativeTransmission/commit/f97581e44f3cb4a322ae0e69ff67b0a6945ae523))
* add Native Exhaust Volume Boost slider (0.0 to 8.0 dB) in the Exhaust tab without affecting Exhaust Dynamics pops ([2e8adbe](https://github.com/0xAuro/NativeTransmission/commit/2e8adbeab253328222d7474e805166c316ed9ce4))
* add optional Speed-Sensitive Rear-Wheel Steering (4WS) under Performance for 10 modern performance vehicles ([4fe8b34](https://github.com/0xAuro/NativeTransmission/commit/4fe8b34eed5da925e820a28db9b983fe822d251c))
* add optional Tyre Heat Simulation under Performance that warms tyres during sustained wheelspin and sliding to soften grip up to 15% ([4fe8b34](https://github.com/0xAuro/NativeTransmission/commit/4fe8b34eed5da925e820a28db9b983fe822d251c))
* add Real Auto Sport Mode (P R N D S) with automatic fast shifts, powerband hold on coast, amber S1-S8 HUD indicator, and active exhaust valves ([2e8adbe](https://github.com/0xAuro/NativeTransmission/commit/2e8adbeab253328222d7474e805166c316ed9ce4))
* add Real-World Vehicle Tunes toggle in the Performance tab reshaping gear ratios and torque curves for 176 vehicles to match real-world performance ([7d18082](https://github.com/0xAuro/NativeTransmission/commit/7d180820adbddf173298c049595cb6cfc7fa6f57))
* reorganize in-game settings into 7 cleaner tabs with a dedicated Exhaust tab, clearer section headers, and less repetitive hint text ([b01aa93](https://github.com/0xAuro/NativeTransmission/commit/b01aa9354274171285cce9f61c89f331bea5058e))
* require at least a Stage 1 Engine upgrade for exhaust pops, burbles, and flames by default (with an Allow Exhaust FX on Stock toggle) ([ff379b7](https://github.com/0xAuro/NativeTransmission/commit/ff379b78d6ba58fbc02b51db28adec004d0a61db))
* upgrade Launch Control with direct 2-step RPM staging and per-mode anti-bog RPM hold on release (Classic, Sport, Aggressive) ([36e9640](https://github.com/0xAuro/NativeTransmission/commit/36e9640655a92248a3f4836fa45bd84f4de3f255))
* upgrade Traction Control (TCS) to monitor grounded driven-wheel slip across FWD, RWD, and AWD vehicles with a 20 MPH launch exemption and smoother throttle recovery ([f97581e](https://github.com/0xAuro/NativeTransmission/commit/f97581e44f3cb4a322ae0e69ff67b0a6945ae523))


### Bug Fixes

* calibrate Soft and Hard rev limiters to each car's true redline and give high-revving cars accurate tachometer dial headroom ([32b01c3](https://github.com/0xAuro/NativeTransmission/commit/32b01c37de609ca47ac7cb4c91fa896a17315477))
* fix Launch Control so Launch Target RPM and launch modes hold and limit RPM as configured ([32b01c3](https://github.com/0xAuro/NativeTransmission/commit/32b01c37de609ca47ac7cb4c91fa896a17315477))
* fix Rev Retention so RPM momentum holds cleanly across Manual shifts and clutch catches ([32b01c3](https://github.com/0xAuro/NativeTransmission/commit/32b01c37de609ca47ac7cb4c91fa896a17315477))
* improve Hold Gear on Coast in Real Auto so gears stay in the powerband until near redline without premature upshifts or hunting ([7d18082](https://github.com/0xAuro/NativeTransmission/commit/7d180820adbddf173298c049595cb6cfc7fa6f57))
* keep brake lights off in Real Auto Neutral and Park when off the brake pedal ([32b01c3](https://github.com/0xAuro/NativeTransmission/commit/32b01c37de609ca47ac7cb4c91fa896a17315477))
* prevent Auto Fast Shifts from overriding Hold Gear on Coast while coasting ([0a6e354](https://github.com/0xAuro/NativeTransmission/commit/0a6e354191eb0e41560efeb7136cec278be4aa94))
* prevent Plane Throttle Hold settings hint from cutting off the brake button icon or trailing text ([32b01c3](https://github.com/0xAuro/NativeTransmission/commit/32b01c37de609ca47ac7cb4c91fa896a17315477))
* remove outdated fast-step hint text from native Pause Menu slider descriptions ([2e8adbe](https://github.com/0xAuro/NativeTransmission/commit/2e8adbeab253328222d7474e805166c316ed9ce4))
* remove redundant Standing Burnout and Line-Lock menu options so native two-pedal burnouts and automatic TCS pause work out of the box ([36e9640](https://github.com/0xAuro/NativeTransmission/commit/36e9640655a92248a3f4836fa45bd84f4de3f255))
* restrict controller Gauge Cycle button options to Off, A, B, or Y to prevent conflicting Hands-Off prompt bindings ([b01aa93](https://github.com/0xAuro/NativeTransmission/commit/b01aa9354274171285cce9f61c89f331bea5058e))
* show the Boost Gauge immediately at idle on turbo cars and stop it from appearing on non-turbo stock street cars ([ff379b7](https://github.com/0xAuro/NativeTransmission/commit/ff379b78d6ba58fbc02b51db28adec004d0a61db))
* stop blocking the Clutch button (LB) in Real Auto so drive-by weapons work directly without switching modes ([32b01c3](https://github.com/0xAuro/NativeTransmission/commit/32b01c37de609ca47ac7cb4c91fa896a17315477))
* stop brake-light flickering and forward creep when holding Brake + Gas for a native standing burnout in Real Auto or Manual ([32b01c3](https://github.com/0xAuro/NativeTransmission/commit/32b01c37de609ca47ac7cb4c91fa896a17315477))
* stop Real Auto Neutral and Manual Clutch-In from revving or sliding like ice on hills while rolling naturally with spinning wheels and pure idle RPM ([7d18082](https://github.com/0xAuro/NativeTransmission/commit/7d180820adbddf173298c049595cb6cfc7fa6f57))
* stop the Boost Gauge and Fuel Gauge from flickering off during low-speed driving ([4ecf8f1](https://github.com/0xAuro/NativeTransmission/commit/4ecf8f18a90edb30ba5719a1bf0e0451aaeb1ad8))
* suppress Idle Creep while holding the handbrake so the car never accelerates against the handbrake ([32b01c3](https://github.com/0xAuro/NativeTransmission/commit/32b01c37de609ca47ac7cb4c91fa896a17315477))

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
