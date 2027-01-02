<p align="center">
  <img src="https://raw.githubusercontent.com/0xAuro/NativeTransmission/refs/heads/main/assets/icon.jpg" alt="NativeTransmission Logo" width="100">
</p>

<h1 align="center">NativeTransmission</h1>

<p align="center">
  独立的 <a href="https://github.com/letilav0/VISE">VISE</a> 插件，提供手动挡与真实自动挡（PRNDS）、动态刹车发热与热衰减、隧道排气混响、发动机磨损、驾驶辅助以及 10 套 HUD 样式。所有选项均可在暂停菜单中实时生效。
</p>

---

<div align="center">

[![GitHub Downloads (all assets, all releases)](https://img.shields.io/github/downloads/0xAuro/NativeTransmission/total?label=Total%20Downloads&style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases)
[![GitHub Downloads (specific asset, latest release)](https://img.shields.io/github/downloads/0xAuro/NativeTransmission/latest/NativeTransmission-v0.10.0.zip?displayAssetName=false&style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases/tag/v0.10.0)
[![GitHub Release Date](https://img.shields.io/github/release-date/0xAuro/NativeTransmission?style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases/latest)
[![GitHub Release Version](https://img.shields.io/github/v/release/0xAuro/NativeTransmission?style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases/latest)

[![Mod size](https://img.shields.io/badge/Mod_Size-693.0_KiB-0891b2?style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/releases/tag/v0.10.0)
![GitHub repo size](https://img.shields.io/github/repo-size/0xAuro/NativeTransmission?style=for-the-badge)
[![GitHub Issues](https://img.shields.io/github/issues/0xAuro/NativeTransmission?style=for-the-badge)](https://github.com/0xAuro/NativeTransmission/issues)

[![GitHub License](https://img.shields.io/github/license/0xAuro/NativeTransmission?label=License&style=for-the-badge&logo=gnu&logoColor=white)](https://github.com/0xAuro/NativeTransmission/blob/main/LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)](https://github.com/0xAuro/NativeTransmission/blob/main/CMakeLists.txt)
[![VISE plugin](https://img.shields.io/static/v1?label=VISE&message=plugin&labelColor=555555&color=8B5CF6&style=for-the-badge)](https://github.com/letilav0/VISE)

</div>

<p align="center">
  <a href="../../README.md">English</a> | <a href="README.fr.md">Français</a> | <a href="README.de.md">Deutsch</a> | <a href="README.it.md">Italiano</a> | <a href="README.es.md">Español</a> | <a href="README.pt.md">Português</a> | <a href="README.pl.md">Polski</a><br>
  <a href="README.ru.md">Русский</a> | <a href="README.ko.md">한국어</a> | <a href="README.ja.md">日本語</a> | <strong>简体中文</strong> | <a href="README.zh-tw.md">繁體中文</a> | <a href="README.tr.md">Türkçe</a>
</p>

<div align="center">
<table>
  <tr>
    <td><a href="#安装"><strong>安装</strong></a></td>
    <td><a href="#操作方式"><strong>操作方式</strong></a></td>
    <td><a href="#功能特性"><strong>功能特性</strong></a></td>
    <td><a href="#游戏内设置"><strong>游戏内设置</strong></a></td>
    <td><a href="#build-from-source"><strong>从源码构建</strong></a></td>
    <td><a href="#致谢"><strong>致谢</strong></a></td>
  </tr>
</table>
</div>

## 安装

需要 Windows 10 或 11 x64、支持的游戏版本 `1.0.2.1` 以及 [VISE](https://github.com/letilav0/VISE) `v1.2.0+`（ABI 1.10 或更新版本）。

1. 从 [Releases](https://github.com/0xAuro/NativeTransmission/releases) 下载 `NativeTransmission-vX.Y.Z.zip`。
2. 将 `NativeTransmission.asi` 和 `NativeTransmission.ini` 解压到 `plugins/` 文件夹。
3. *可选：* 将 [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) 安装到 `mods/` 文件夹以获取单车真实调校和更多操控物理。两个模组启动时会自动互相检测并禁用重叠选项。

## 操作方式

默认同时支持手柄与键盘输入。你可以在暂停菜单的 VISE Plugins > Native Transmission > Controls 中实时重绑所有按键。

<p align="center">
  <img src="../../assets/controls.png" alt="NativeTransmission 按键控制表" width="100%">
</p>

## 功能特性

### 变速箱模式

随时在三种驾驶模式之间切换。

- **原生自动挡。** 保持游戏默认变速箱不变。
- **真实自动挡。** 新增 P、R、N、D、S 挡位选择，具备按齿比计算的怠速蠕行、运动模式动力区间保持、快速换挡、P 挡锁止与持续倒车灯。
- **手动挡。** 提供完整挡位控制，包括一挡与倒挡之间的空挡、弹离合、转速保持、驱动轮发动机制动，以及重型卡车高低挡、半挡切换和杰克刹车。

NPC 对话提示优先于共享换挡键，避免在打招呼或挑衅时误降挡。通话自动切换功能可在接打电话时将手动挡切为原生自动挡，挂断后自动恢复手动挡。

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/park-gear.jpg" alt="真实自动挡 PRNDS 与 P 挡" width="100%"><br>
      <sub><b>真实自动挡与 P 挡。</b> 怠速蠕行、运动模式以及持续倒车灯。</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/idle-creep-brake.jpg" alt="怠速蠕行与刹车灯" width="100%"><br>
      <sub><b>手动挡与怠速蠕行。</b> 一挡与倒挡之间的空挡、离合结合点以及坡道溜车。</sub>
    </td>
  </tr>
</table>
</div>

---

### 刹车发热与热衰减

刹车温度随车辆实时质量、车速、刹车踏板压力、车外气温、降雨和湿滑路面水花动态变化。热容量、辐射率与衰减上限参考 [Brembo 碳陶瓷与铸铁刹车盘数据](https://www.brembo.com/en/motorsport/50motorsport/innovation-carbon-ceramic-disc)。前后刹车盘会根据每辆车实时的 AWD、RWD 或 FWD 制动力分配以不同速率升温。重刹会使刹车盘发红发热、触发左扳机脉冲震动、点亮 HUD 高温提示，并降低制动力，直至气流将其冷却。

#### 驱动方式制动力分配与刹车盘配置

在 Assists 标签页选择刹车盘配置（原生自动挡保持原版）：

- **碳陶瓷。** 高热容量且散热最快。780°C / 1436°F 开始热衰减，最低保留 75% 制动力。
- **铸铁（街道）。** 兼顾街道与赛道的均衡方案。500°C / 932°F 开始热衰减，最低保留 50% 制动力。
- **重度积热。** 较薄的刹车盘设定，升温最快且散热最慢。380°C / 716°F 开始热衰减，制动力最低降至 30%。

<div align="center">

| 驱动方式 | 前轮制动力占比 | 后轮制动力占比 | 后刹车盘质量 |
| :--- | :---: | :---: | :---: |
| AWD | 63% | 37% | 前盘的 65% |
| RWD | 66% | 34% | 前盘的 65% |
| FWD | 70% | 30% | 前盘的 62% |
| 摩托车 | 78% | 22% | 前盘的 50% |
| 重型卡车（6 至 8 轮） | 45% | 55% | 前盘的 85% |

</div>

#### 天气与环境温度散热恢复

模组实时读取游戏内的车外气温，因此时间、天气变化、海拔或下雪模组都会持续影响对流冷却速率。行驶时的水冷加成取当前最强水分来源：小雨、路面积水或大雨，并叠加在环境气温冷却率之上。下表中 `>=` 表示大于等于，`<=` 表示小于等于。

<div align="center">

| 条件 | 碳陶瓷 | 铸铁（街道） | 重度积热 |
| :--- | :---: | :---: | :---: |
| 高温空气（>= 38°C / >= 100°F），干燥 | 0.95x | 0.95x | 0.95x |
| 常温空气（20°C 至 30°C / 68°F 至 86°F），干燥 | 1.00x | 1.00x | 1.00x |
| 低温空气（<= 10°C / <= 50°F），干燥 | 1.05x 至 1.09x | 1.05x 至 1.09x | 1.05x 至 1.09x |
| 小雨（与气温叠加） | +8% | +6% | +4% |
| 行驶中湿滑积水（与气温叠加） | +11% | +8% | +6% |
| 大雨（与气温叠加） | +15% | +12% | +8% |
| 浅溪或积水路段涉水（晴天或雨天） | 最高 2.50x | 最高 2.50x | 最高 2.50x |
| 示例：低温空气（5°C / 41°F）加大雨 | 1.23x | 1.20x | 1.16x |

</div>

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-front.jpg" alt="前刹车盘率先发红并触发 BRK FADE 提示" width="100%"><br>
      <sub><b>初次重刹。</b> 前刹车盘先发红升温，后刹车盘仍保持低温。</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-track.jpg" alt="持续赛道制动后前后刹车盘均发红" width="100%"><br>
      <sub><b>持续赛道驾驶。</b> 随着热衰减出现，后刹车盘按车辆特性逐渐追上温度。</sub>
    </td>
  </tr>
</table>
</div>

---

### 排气动态与隧道混响

排气放炮、回火与爆震声通过车辆发动机音频通道播放，因此在隧道、立交桥下和狭窄街道中会获得真实的空间混响，而非扁平的外部音效。每秒进行 10 次射线检测以测量周围顶部与墙面，通过平滑非线性曲线调节混响、冲击力和低频下潜。轻度噼啪声保持干脆，中等放炮自然散开，强力回火最具爆发力。

- **放炮与收油回火。** 可调节连发次数、间隔、最低转速以及额外的火焰和烟雾。
- **排气阀门与音量。** 在运动或手动模式下打开阀门可增加 +3.5 dB，并支持最高 +8.0 dB 的连续排气音量调节。

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-tunnel.jpg" alt="隧道内带空间混响的排气喷火与回火" width="100%"><br>
      <sub><b>隧道内回火。</b> 放炮、爆震与喷火在隧道和地下通道中真实回荡。</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-reverb-diagram.jpg" alt="展示发动机音频通道路由的隧道声学示意图，包含直达声、早期反射和隧道混响" width="100%"><br>
      <sub><b>发动机音频通道路由。</b> 回火直接继承真实墙面反射与空间混响衰减。</sub>
    </td>
  </tr>
</table>
</div>

#### 排气声学预设与响应

在 Exhaust 标签页选择声学预设以缩放下表曲线：

- **轻微（0.55x）。** 轻度隧道反射与低频下潜，风格更接近原厂。
- **写实（1.00x）。** 均衡的空间混响与冲击感（下表数值）。
- **响亮（1.35x）。** 强烈隧道回声与更深沉的回火重击，上限为 +24 dB 与 -380 cents。

<div align="center">

| 环境 | 封闭度 | 直达 / 反射 | 混响发送 | 低频下潜 |
| :--- | :---: | :---: | :---: | :---: |
| 开阔道路 | 0.00 | 0 dB / 0 dB | 1.0x | 0 cents |
| 单侧墙面 | 0.20 | +0.8 dB / +6.8 dB | 2.4x | -60 cents |
| 狭窄街道 | 0.40 | +1.6 dB / +9.6 dB | 3.8x | -120 cents |
| 高架桥下 | 0.70 | +2.8 dB / +13.8 dB | 5.9x | -210 cents |
| 隧道或车库 | 1.00 | +4.0 dB / +18.0 dB | 8.0x | -300 cents |

</div>

---

### 发动机磨损

正常驾驶与升挡不会造成任何磨损，每次换挡都会重置磨损计时器。在手动模式下，持续暴力驾驶会降低发动机健康度直至机盖冒烟，但会停在 10% 下限，确保车辆不会莫名爆炸。磨损功能可选，并可在 Assists 标签页按 0.1x 至 5.0x 调节倍率。

<p align="center">
  <img src="../../assets/engine-wear.jpg" alt="持续顶红线后白天发动机冒烟，Engine and Climate Sensors 显示 ENG 69%" width="100%"><br>
  <sub><b>暴力驾驶导致的发动机磨损。</b> 长时间顶断油和错误降挡会消耗发动机寿命直至冒烟。</sub>
</p>

#### 磨损触发条件（1.0x 倍率下）

<div align="center">

| 触发条件 | 宽限时间 | 磨损量 | 说明 |
| :--- | :---: | :---: | :--- |
| 正常驾驶与换挡 | 无 | 0% | 每次换挡重置；最高挡豁免 |
| 持续顶红线断油 | 3.5 秒 | 0.8% / 秒 | 10 秒内升至 1.6x；Soft 0.55x，Hard 1.15x |
| 空挡或踩离合猛轰油门 | 2.5 秒 | 0.92% / 秒 | 10 秒内升至 1.6x |
| 机械超转（> 122%） | 0.5 秒 | 1.2% 至 2.4% / 秒 | 随超转幅度递增 |
| 超转强行降挡 | 无 | 0.25% 至 1.5% | 被拒绝的降挡额外增加 0.2% 扫齿磨损 |
| 行驶中强挂倒挡（> 5 mph） | 无 | 0.3% 至 1.8% | 随前进车速递增 |
| 冷却液过热（> 105°C / 221°F） | 无 | 1.0x 至 1.5x | 在 130°C / 266°F 前倍增红线磨损 |

</div>

---

### 性能与驾驶辅助

- **弹射起步与原地烧胎。** 可选 Classic、Sport 或 Aggressive 弹射起步并伴随涡轮起压，支持双踏板或前轮锁止（line-lock）原地烧胎。
- **独立车轮 ABS、TCS、ESC 与 PSP。** 可选 Sport 或 Full 介入等级，包含弯道制动控制、动力侧滑保护与实时 HUD 状态标志。
- **手柄扳机触觉反馈。** 按车型与挡位缩放的断油换挡提示，以及三种可选的左扳机刹车热衰减震动模式。
- **与 DriveLab 共存。** 当同时安装 [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) 与 NativeTransmission 时，轮胎温度、后轮转向、漂移辅助等重叠项会自动隐藏，交由 DriveLab 接管。

---

### HUD 与遥测数据

提供 10 套仪表样式，可同时实时应用到主转速表和全部遥测卡片。支持自定义强调色、指针与文字颜色，切换 5 种字体，开关状态标志（`ABS`、`TCS`、`ESC`、`PSP`、`LC READY`、`BRK FADE`），并在暂停菜单中实时预览。

<p align="center">
  <img src="../../assets/hud-designs.png" alt="NativeTransmission 的 10 套 HUD 样式" width="100%">
</p>

可自由启用 8 个支持缩放和拖拽的遥测组件：换挡提示灯、踏板条、涡轮增压、油量表、发动机与气候传感器、漂移角度与计时器、G 值球，以及 0-60、0-100 与四分之一英里直线加速计时器。自然吸气与电动车型会自动隐藏涡轮增压表。发动机与气候传感器可实时显示 HP/lb-ft 或 BHP/Nm 输出、冷却液与刹车盘温度、发动机健康度、轮胎打滑、电瓶电压和车外气温。

<p align="center">
  <img src="../../assets/hud-full-telemetry.jpg" alt="完整遥测 HUD 布局" width="100%">
</p>

> [!TIP]
> 自定义 HUD 开发者可直接通过 `NativeTransmission_GetTelemetryV1` 读取实时挡位、转速、刹车温度与辅助标志位。详见 [docs/TELEMETRY_API.md](../../docs/TELEMETRY_API.md)。

## 游戏内设置

所有选项位于暂停菜单的 VISE Plugins > Native Transmission 下方的 7 个标签页中，修改立即生效并保存至 `NativeTransmission.ini`。

| 标签页 | 选项 |
| --- | --- |
| Transmission | 驾驶模式、起步挡位、怠速蠕行、运动模式、离合结合点与弹离合、发动机制动、重型卡车高低挡与半挡 |
| Performance | 弹射起步与涡轮起压、前轮锁止与原地烧胎、转速限制器、空挡轰油音调、断油扳机触觉 |
| Exhaust | 排气放炮与爆震、收油回火、火焰与烟雾、排气阀门开关、发动机与排气音量 |
| Assists | 刹车发热与热衰减配置、热衰减扳机震动、独立车轮 ABS、Sport/Full TCS 与 ESC、发动机磨损、熄火、自动离合、通话自动切换 |
| HUD and Gauges | 10 套 HUD 样式、强调色/指针/文字颜色、HUD 字体、状态标志栏、速度/温度及英制/公制动力单位、遥测组件开关 |
| HUD Layout | 主仪表、车速表、换挡提示灯、踏板、状态标志与遥测组件组的实时缩放和 X/Y 位置 |
| Controls | 手柄与键盘实时改键、免离手模式切换组合键以及单项恢复默认 |

> [!NOTE]
> 你也可以在游戏运行时手动编辑 `NativeTransmission.ini`；所有配置键名均列在 [NativeTransmission.ini.example](../../NativeTransmission.ini.example) 中。日志输出到 `vise.log` 下的 `[NativeTransmission]`。

## 版本历史

完整更新日志请参阅 [CHANGELOG.md](../../CHANGELOG.md)。

<a id="build-from-source"></a>
## 从源码构建 ![Static Badge](https://img.shields.io/badge/Devs-o?color=purple)

需要 Visual Studio 2022 或更新版本（MSVC C++20）以及 CMake 3.24 或更新版本：

```powershell
git clone https://github.com/0xAuro/NativeTransmission.git
cd NativeTransmission
cmake -B build -A x64 -DMT_BUILD_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

将 `build\Release\NativeTransmission.asi` 和 `NativeTransmission.ini.example`（重命名为 `NativeTransmission.ini`）复制到 `plugins/`。

## 致谢

NativeTransmission 基于以下项目构建：

- NativeTransmission 开发与维护：[@0xAuro](https://github.com/0xAuro)。
- ACDevkit 的 [Kerosene](https://github.com/ACDevkit/Kerosene)（MIT）。传动系统与 ECS 访问器、函数中段遥测/音频/单轮制动 Hook、弹射起步、收油回火、排气火焰与烟雾研究、涡轮增压与传感器探测，以及重型卡车传动思路（致谢 VIper Manual Transmission 的上游传动研究）。
- DriveLab 贡献者的 [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab)（MIT）。连续排气与发动机音量混音 Hook、单轮 TCS、Look-Ahead Drift Assist、轮胎发热、后轮转向，以及抓地力/TCS/ABS 脉冲扳机触觉。
- MonolithBI 的 [Eq-Transmission-control](https://github.com/MonolithBI/Eq-Transmission-control)（GPL-3.0-or-later）。独立 VISE C++ 插件框架、SDL3 与键盘 Hook、镜头菜单提示以及 ImGui 转速表 HUD。
- jackonick 的 [Manual-6](https://github.com/jackonick/Manual-6)（GPL-3.0-or-later）。最初的手动挡逻辑、游戏 RVA 与偏移研究以及 `larp-gauge` 表盘设计。
- 按键提示图标来自 [Kenney Input Prompts](https://kenney.nl/assets/input-prompts)（CC0 1.0 Public Domain），经由 [@thyaguster](https://github.com/thyaguster)（MIT）适配。

完整依赖致谢请见 [CREDITS.md](../../CREDITS.md)。

## 许可证

GPL-3.0-or-later。与游戏版权方无关联。本仓库不包含任何游戏文件、资源、存档或专有 SDK 二进制文件。详见 [LICENSE](../../LICENSE)。
