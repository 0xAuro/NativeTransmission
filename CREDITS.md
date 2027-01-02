# Credits

- **Eq-Transmission-control** by **MonolithBI**: https://github.com/MonolithBI/Eq-Transmission-control (GPL-3.0-or-later).
  Standalone VISE C++ plugin architecture, SDL3/keyboard input hooks, native prompt rendering, and ImGui gauge HUD.
- **Manual-6** by **jackonick**: https://github.com/jackonick/Manual-6 (GPL-3.0-or-later).
  Original idea, gearbox logic, controls, and game research (function RVA, gearbox struct offsets, drive states, natives,
  and controller layout) from Manual-6 and its SPEC.md (reference commit `b81bb192aa336523c74605e4d77ef92b6b6534c8`).
  Manual-6 in turn credits VIctory for its hook code, and the dial gauge follows Manual-6's `extras/larp-gauge`.
- **NativeTransmission** by **0xAuro**: https://github.com/0xAuro/NativeTransmission (GPL-3.0-or-later).
  Auto-detecting controller and keyboard input (`input = auto`), true manual reverse shifting (1st to Reverse) with dedicated
  accelerator/brake pedal routing, native stopped brake hold & brake lights, persistent reverse lights, 3-phase gauge
  toggle (Full / Gear-only / Off), NativeFirstPerson camera-prompt coexistence, and startup mod/VISE update alerts.
- **VISE** (VI Script Extender) by **letilav0**: https://github.com/letilav0/VISE (MIT). Plugin host, hooks,
  native calls, overlay, and game UI atlas.
- **Kerosene** by **ACDevkit**: https://github.com/ACDevkit/Kerosene (MIT).
  Drivetrain, ECS component accessors, mid-function telemetry/audio/per-wheel brake hooks, launch control,
  overrun burble, exhaust flame/smoke research, turbo boost & sensor probing, and heavy truck drivetrain ideas
  (which in turn credits **VIper Manual Transmission** (GPL-3.0-or-later) for upstream drivetrain research).
- **DriveLab** by **DriveLab contributors**: https://codefloe.com/eswrg1243124srg/DriveLab (MIT).
  Native continuous exhaust & engine volume mixer hook (`0x83cad0`), real-world 176-vehicle gearing/powerband
  tuning curves & torque-capacity gate sync, per-wheel Traction Control (TCS) & Look-Ahead Drift Assist models,
  impulse-trigger tire-slip / TCS / ABS feedback, per-wheel tyre heat simulation (`0x5191270`), and speed-sensitive
  rear-wheel steering (`0x5135ca0`).
- **SafetyHook** by **cursey**: https://github.com/cursey/safetyhook (BSL-1.0) with **Zydis** (MIT).
  Mid-function hooking for per-wheel telemetry, line-lock/ESC intervention, free-rev audio pitch, and dashboard sensors.
- **MinHook** by **Tsuda Kageyu**: https://github.com/TsudaKageyu/minhook (BSD-2-Clause). Inline hooks on
  `SDL3.dll` (pinned to `v1.3.4`).
- **doctest** (MIT), unit tests only, not shipped.

This project builds on Eq-Transmission-control and Manual-6. If you share it, keep this file and the GPL-3.0 license with it.
