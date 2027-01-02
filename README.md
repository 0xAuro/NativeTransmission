<p align="center">
  <img src="https://raw.githubusercontent.com/0xAuro/NativeTransmission/refs/heads/main/assets/icon.jpg" alt="NativeTransmission Logo" width="100">
</p>

<h1 align="center">NativeTransmission</h1>

<p align="center">
  Standalone <a href="https://github.com/letilav0/VISE">VISE</a> plugin that adds Manual and Real Auto (PRNDS) shifting, dynamic brake heat and fade, tunnel exhaust reverb, engine wear, driving assists, and 10 HUD designs. Every option updates live from the Pause Menu.
</p>

---

<div align="center">

[![GitHub Downloads (all assets, all releases)](https://img.shields.io/github/downloads/0xAuro/NativeTransmission/total?label=Total%20Downloads&style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases)
[![GitHub Downloads (specific asset, latest release)](https://img.shields.io/github/downloads/0xAuro/NativeTransmission/latest/NativeTransmission-v0.10.1.zip?displayAssetName=false&style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases/tag/v0.10.1)
[![GitHub Release Date](https://img.shields.io/github/release-date/0xAuro/NativeTransmission?style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases/latest)
[![GitHub Release Version](https://img.shields.io/github/v/release/0xAuro/NativeTransmission?style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases/latest)

[![Mod size](https://img.shields.io/badge/Mod_Size-800.3_KiB-0891b2?style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases/tag/v0.10.1)
![GitHub repo size](https://img.shields.io/github/repo-size/0xAuro/NativeTransmission?style=for-the-badge)
[![GitHub Issues](https://img.shields.io/github/issues/0xAuro/NativeTransmission?style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/issues)

[![GitHub License](https://img.shields.io/github/license/0xAuro/NativeTransmission?label=License&style=for-the-badge&logo=gnu&logoColor=white)](https://github.com/0xAuro/NativeTransmission/blob/main/LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)](https://github.com/0xAuro/NativeTransmission/blob/main/CMakeLists.txt)
[![VISE plugin](https://img.shields.io/static/v1?label=VISE&message=plugin&labelColor=555555&color=8B5CF6&style=for-the-badge)](https://github.com/letilav0/VISE)

</div>

<p align="center">
  <strong>English</strong> | <a href="docs/i18n/README.fr.md">Français</a> | <a href="docs/i18n/README.de.md">Deutsch</a> | <a href="docs/i18n/README.it.md">Italiano</a> | <a href="docs/i18n/README.es.md">Español</a> | <a href="docs/i18n/README.pt.md">Português</a> | <a href="docs/i18n/README.pl.md">Polski</a><br>
  <a href="docs/i18n/README.ru.md">Русский</a> | <a href="docs/i18n/README.ko.md">한국어</a> | <a href="docs/i18n/README.ja.md">日本語</a> | <a href="docs/i18n/README.zh.md">简体中文</a> | <a href="docs/i18n/README.zh-tw.md">繁體中文</a> | <a href="docs/i18n/README.tr.md">Türkçe</a>
</p>

<div align="center">
<table>
  <tr>
    <td><a href="#install"><strong>Install</strong></a></td>
    <td><a href="#controls"><strong>Controls</strong></a></td>
    <td><a href="#features"><strong>Features</strong></a></td>
    <td><a href="#in-game-settings"><strong>In-game settings</strong></a></td>
    <td><a href="#build-from-source"><strong>Build from source</strong></a></td>
    <td><a href="#credits"><strong>Credits</strong></a></td>
  </tr>
</table>
</div>

## Install

Requires Windows 10 or 11 x64, supported title build `1.0.2.1`, and [VISE](https://github.com/letilav0/VISE) `v1.3.0+` recommended, or `v0.9.10+` minimum (ABI 1.10 or newer for full UI).

1. Download `NativeTransmission-vX.Y.Z.zip` from [Releases](https://github.com/0xAuro/NativeTransmission/releases).
2. Extract `NativeTransmission.asi` and `NativeTransmission.ini` into your `plugins/` folder.
3. *Optional:* install [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) into your `mods/` folder for per-vehicle real-world tunes and extra handling physics. Both mods detect each other at startup and disable overlapping options automatically.

## Controls

Gamepad and keyboard inputs work at the same time by default. You can rebind every button live in the Pause Menu under VISE Plugins, Native Transmission, Controls.

<p align="center">
  <img src="assets/controls.png" alt="NativeTransmission controls table" width="100%">
</p>

## Features

### Transmission modes

Cycle between three driving modes at any time.

- **Native Auto.** Leaves the game gearbox untouched.
- **Real Auto.** Adds a P, R, N, D, and S selector with ratio-based idle creep, Sport mode powerband hold, quickshifts, Park lock, and persistent reverse lights.
- **Manual.** Gives you full gear control with Neutral between 1st and Reverse, clutch dumping, rev retention, driven-wheel engine braking, and heavy truck range and splitter shifting with a Jake brake.

NPC dialogue prompts take priority over shared shift keys so you do not downshift while greeting or provoking someone. Auto-Switch on Phone switches Manual to Native Auto during calls and restores Manual when you hang up.

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <!-- DROP SCREENSHOT: replace assets/park-gear.jpg with a Real Auto PRNDS shot if desired -->
      <img src="assets/park-gear.jpg" alt="Real Auto PRNDS and Park gear" width="100%"><br>
      <sub><b>Real Auto and Park.</b> Idle creep, Sport mode, and persistent reverse lights.</sub>
    </td>
    <td align="center" width="50%">
      <!-- DROP SCREENSHOT: replace assets/idle-creep-brake.jpg with a Manual or Clutch shot if desired -->
      <img src="assets/idle-creep-brake.jpg" alt="Idle creep and brake lights" width="100%"><br>
      <sub><b>Manual and idle creep.</b> Neutral between 1st and Reverse, clutch bite, and hill roll.</sub>
    </td>
  </tr>
</table>
</div>

---

### Brake heat and fade

Brake temperature scales with live vehicle mass, road speed, brake pressure, outside air temperature, rain, and wet-road spray. Thermal capacities, emissivity, and fade ceilings follow [Brembo Carbon Ceramic vs. Cast Iron disc data](https://www.brembo.com/en/motorsport/50motorsport/innovation-carbon-ceramic-disc). Front and rear rotors heat at different rates based on each car's live AWD, RWD, or FWD brake bias. Heavy braking heats the rotors until they glow, pulses the left trigger, lights the HUD heat badge, and reduces stopping power until airflow cools them down.

#### Drivetrain brake bias and rotor profiles

Select a rotor profile in the Assists tab (Native Auto stays vanilla):

- **Carbon Ceramic.** High thermal capacity and fastest cooling. Fade starts at 780°C / 1436°F and caps at 75% braking power.
- **Cast Iron (Street).** Balanced street and track compound. Fade starts at 500°C / 932°F and caps at 50% braking power.
- **Heavy Heat Soak.** Thin rotor profile that heats quickly and retains heat longest. Fade starts at 380°C / 716°F and caps at 30% braking power.

<div align="center">

| Drivetrain | Front brake share | Rear brake share | Rear rotor mass |
| :--- | :---: | :---: | :---: |
| AWD | 63% | 37% | 65% of front |
| RWD | 66% | 34% | 65% of front |
| FWD | 70% | 30% | 62% of front |
| Motorbike | 78% | 22% | 50% of front |
| Heavy truck (6 to 8 wheels) | 45% | 55% | 85% of front |

</div>

#### Weather and ambient temperature recovery

The mod reads outside air temperature live from the game, so changes from time of day, weather shifts, elevation, or snow mods scale convective cooling continuously. Wet spray uses whichever moisture source is strongest while rolling: light rain, wet road puddles, or heavy rain. That wet-spray bonus compounds on top of the current air temperature rate. In the table below, `>=` means at or above that temperature and `<=` means at or below.

<div align="center">

| Condition | Carbon Ceramic | Cast Iron (Street) | Heavy Heat Soak |
| :--- | :---: | :---: | :---: |
| Hot air (>= 38°C / >= 100°F), dry | 0.95x | 0.95x | 0.95x |
| Normal air (20°C to 30°C / 68°F to 86°F), dry | 1.00x | 1.00x | 1.00x |
| Cold air (<= 10°C / <= 50°F), dry | 1.05x to 1.09x | 1.05x to 1.09x | 1.05x to 1.09x |
| Light rain (compounds with air temperature) | +8% | +6% | +4% |
| Wet road puddles, rolling (compounds with air temperature) | +11% | +8% | +6% |
| Heavy rain (compounds with air temperature) | +15% | +12% | +8% |
| Shallow creek or flooded road crossing (clear or rain) | up to 2.50x | up to 2.50x | up to 2.50x |
| Example: cold air (5°C / 41°F) and heavy rain | 1.23x | 1.20x | 1.16x |

</div>

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="assets/brake-heat-front.jpg" alt="Front rotors glowing hot first with BRK FADE HUD badge" width="100%"><br>
      <sub><b>Initial hard braking.</b> Front rotors glow hot first while the rear rotors stay cool.</sub>
    </td>
    <td align="center" width="50%">
      <img src="assets/brake-heat-track.jpg" alt="Front and rear rotors glowing hot after sustained track braking" width="100%"><br>
      <sub><b>Sustained track run.</b> Rear rotors catch up per vehicle as brake fade takes hold.</sub>
    </td>
  </tr>
</table>
</div>

---

### Exhaust dynamics and tunnel reverb

Exhaust pops, bangs, and backfires route through the vehicle's engine audio channel so tunnels, underpasses, and tight streets add real spatial reverb instead of flat external audio. Ten times per second, raycasts measure nearby roofs and walls to scale reverb, punch, and bass drop on a non-linear soft-knee curve. Quiet crackles stay dry, medium pops bloom smoothly, and full backfires hit hardest.

- **Pops and overrun burble.** Configure burst count, timing, minimum RPM, and supplemental flames or smoke.
- **Exhaust valves and volume.** Open valves in Sport or Manual mode for +3.5 dB, and adjust continuous exhaust volume up to +8.0 dB.

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="assets/exhaust-tunnel.jpg" alt="Exhaust flames and backfire inside a tunnel with spatial reverb" width="100%"><br>
      <sub><b>In-game tunnel backfire.</b> Pops, bangs, and flames reverberate through tunnels and underpasses.</sub>
    </td>
    <td align="center" width="50%">
      <img src="assets/exhaust-reverb-diagram.jpg" alt="Tunnel acoustics diagram showing engine audio channel routing with direct sound, early reflections, and tunnel reverb" width="100%"><br>
      <sub><b>Engine audio channel routing.</b> Backfires inherit real wall reflections and spatial reverb decay instead of playing flat.</sub>
    </td>
  </tr>
</table>
</div>

#### Exhaust dynamics presets and acoustic response

Select an acoustic preset in the Exhaust tab to scale the curve below:

- **Subtle (0.55x).** Light tunnel reflection and bass drop for a stock-leaning sound.
- **Realistic (1.00x).** Balanced spatial reverb and punch (values shown below).
- **Loud (1.35x).** Heavy tunnel echo and deeper backfire punch, capped at +24 dB and -380 cents.

<div align="center">

| Environment | Enclosure | Direct / Reflection | Reverb send | Bass drop |
| :--- | :---: | :---: | :---: | :---: |
| Open road | 0.00 | 0 dB / 0 dB | 1.0x | 0 cents |
| Single wall | 0.20 | +0.8 dB / +6.8 dB | 2.4x | -60 cents |
| Narrow street | 0.40 | +1.6 dB / +9.6 dB | 3.8x | -120 cents |
| Overpass | 0.70 | +2.8 dB / +13.8 dB | 5.9x | -210 cents |
| Tunnel or garage | 1.00 | +4.0 dB / +18.0 dB | 8.0x | -300 cents |

</div>

---

### Engine wear

Normal driving and upshifting cause zero wear, and every gear change resets the wear timer. In Manual mode, sustained abuse lowers engine health until the hood smokes, stopping at a 10% floor so the car never randomly explodes. Wear is optional and scales from 0.1x to 5.0x in the Assists tab.

<p align="center">
  <img src="assets/engine-wear.jpg" alt="Engine smoking in daylight from sustained redline abuse with ENG 69% in Engine and Climate Sensors" width="100%"><br>
  <sub><b>Engine wear from abuse.</b> Sustained limiter holds and bad shifts drop engine health until the engine smokes.</sub>
</p>

#### Wear triggers (at 1.0x scale)

<div align="center">

| Trigger | Grace | Wear | Notes |
| :--- | :---: | :---: | :--- |
| Normal driving and shifts | N/A | 0% | Resets on every shift; top gear exempt |
| Redline hold | 3.5 s | 0.8% / s | Ramps to 1.6x over 10 s; Soft 0.55x, Hard 1.15x |
| Neutral or clutch rev-bomb | 2.5 s | 0.92% / s | Ramps to 1.6x over 10 s |
| Mechanical over-rev (> 122%) | 0.5 s | 1.2% to 2.4% / s | Scales with overspin |
| Over-rev downshift | None | 0.25% to 1.5% | Refused downshift adds 0.2% grind |
| Moving Reverse slam (> 5 mph) | None | 0.3% to 1.8% | Scales with forward speed |
| Hot coolant (> 105°C / 221°F) | None | 1.0x to 1.5x | Multiplies redline wear up to 130°C / 266°F |

</div>

---

### Performance and driving assists

- **Launch control and burnouts.** Pick Classic, Sport, or Aggressive launch control with turbo spool, plus two-pedal or line-lock standing burnouts.
- **Per-wheel ABS, TCS, ESC, and PSP.** Choose Sport or Full intervention levels with cornering brake control, power-slide protection, and live HUD status badges.
- **Controller trigger haptics.** Feel rev-limiter shift cues scaled per car and gear, plus three selectable left-trigger brake-fade vibration patterns.
- **DriveLab coexistence.** When [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) is installed alongside NativeTransmission, overlapping options such as tire heat, rear-wheel steering, and drift assist hide automatically so DriveLab handles them.

---

### HUD and telemetry

Choose from 10 gauge styles that theme both the main tachometer and every telemetry card in real time. You can change accent, needle, and text colors, switch between 5 fonts, toggle status badges (`ABS`, `TCS`, `ESC`, `PSP`, `LC READY`, `BRK FADE`), and preview changes live inside the Pause Menu.

<p align="center">
  <img src="assets/hud-designs.png" alt="NativeTransmission 10 HUD designs" width="100%">
</p>

Enable any of 8 scalable and movable telemetry widgets: Shift Light LEDs, Pedal Bars, Turbo Boost, Fuel Gauge, Engine and Climate Sensors, Drift Angle and Timer, G-Force Globe, and Drag Timers for 0 to 60, 0 to 100, and quarter-mile runs. Turbo Boost hides automatically on naturally aspirated and electric cars. Engine and Climate Sensors displays live HP and lb-ft or BHP and Nm output, coolant and brake rotor temperatures, engine health, tire slip, battery volts, and outside air temperature.

<p align="center">
  <img src="assets/hud-full-telemetry.jpg" alt="Full telemetry HUD layout" width="100%">
</p>

> [!TIP]
> Custom HUD authors can read live gear, RPM, brake temperatures, and assist bitflags directly from `NativeTransmission_GetTelemetryV1`. See [docs/TELEMETRY_API.md](docs/TELEMETRY_API.md).

## In-game settings

All options live in 7 Pause Menu tabs under VISE Plugins, Native Transmission. Changes take effect immediately and save to `NativeTransmission.ini`.

| Tab | Options |
| --- | --- |
| Transmission | Drive mode, start gear, idle creep, Sport mode, clutch bite and dumping, engine braking, heavy truck range and splitter |
| Performance | Launch control and turbo spool, line-lock and standing burnouts, rev limiter, free-rev audio pitch, rev-limiter haptics |
| Exhaust | Exhaust pops and bangs, overrun burble, flames and smoke, open and close exhaust valves, engine and exhaust volume |
| Assists | Brake heat and fade profiles, fade trigger vibration, per-wheel ABS, Sport and Full TCS and ESC, engine wear, stall, auto-clutch, phone auto-switch |
| HUD and Gauges | 10 HUD designs, accent, needle, and text colors, HUD font, status badge strip, speed, temperature, and Imperial or Metric power units, telemetry widget toggles |
| HUD Layout | Live scale and X/Y placement for core gauge, speedometer, shift light, pedals, status badges, and collective telemetry stack |
| Controls | Live gamepad and keyboard rebinding, Hands-Off mode-switch combo, and per-setting reset to defaults |

> [!NOTE]
> You can also edit `NativeTransmission.ini` by hand while the game runs; every key is listed in [NativeTransmission.ini.example](NativeTransmission.ini.example). Logs go to `vise.log` under `[NativeTransmission]`.

## Releases

See [CHANGELOG.md](CHANGELOG.md) for the full release history.

<a id="build-from-source"></a>
## Build from source ![Static Badge](https://img.shields.io/badge/Devs-o?color=purple)

Requires Visual Studio 2022 or newer (MSVC C++20) and CMake 3.24 or newer:

```powershell
git clone https://github.com/0xAuro/NativeTransmission.git
cd NativeTransmission
cmake -B build -A x64 -DMT_BUILD_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Copy `build\Release\NativeTransmission.asi` and `NativeTransmission.ini.example` (renamed to `NativeTransmission.ini`) into `plugins/`.

## Credits

NativeTransmission builds on these projects:

- NativeTransmission development and maintenance by [@0xAuro](https://github.com/0xAuro).
- [Kerosene](https://github.com/ACDevkit/Kerosene) by ACDevkit (MIT). Drivetrain and ECS accessors, mid-function telemetry, audio, and per-wheel brake hooks, launch control, overrun burble, exhaust flame and smoke research, turbo boost and sensor probing, and heavy truck drivetrain ideas (crediting VIper Manual Transmission for upstream drivetrain research).
- [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) by DriveLab contributors (MIT). Continuous exhaust and engine volume mixer hook, per-wheel TCS, Look-Ahead Drift Assist, tyre heat, rear-wheel steering, and impulse-trigger grip, TCS, and ABS haptics.
- [Eq-Transmission-control](https://github.com/MonolithBI/Eq-Transmission-control) by MonolithBI (GPL-3.0-or-later). Standalone VISE C++ plugin layout, SDL3 and keyboard hooks, camera-menu prompt, and ImGui tachometer HUD.
- [Manual-6](https://github.com/jackonick/Manual-6) by jackonick (GPL-3.0-or-later). Original manual gearbox logic, game RVA and offset research, and the `larp-gauge` dial design.
- Button prompt icons from [Kenney Input Prompts](https://kenney.nl/assets/input-prompts) (CC0 1.0 Public Domain), adapted via [@thyaguster](https://github.com/thyaguster) (MIT).

See [CREDITS.md](CREDITS.md) for full dependency credits.

## License

GPL-3.0-or-later. Not affiliated with the game's rights holder. This repository ships no game files, assets, saves, or proprietary SDK binaries. See [LICENSE](LICENSE).
