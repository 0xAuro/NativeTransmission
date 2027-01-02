<p align="center">
  <img src="https://raw.githubusercontent.com/0xAuro/NativeTransmission/refs/heads/main/assets/icon.jpg" alt="NativeTransmission Logo" width="100">
</p>

<h1 align="center">NativeTransmission</h1>

<p align="center">
  獨立的 <a href="https://github.com/letilav0/VISE">VISE</a> 外掛，提供手排與真實自排（PRNDS）、動態煞車升溫與熱衰退、隧道排氣殘響、引擎磨耗、駕駛輔助以及 10 套 HUD 風格。所有選項皆可在暫停選單中即時生效。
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
  <a href="README.ru.md">Русский</a> | <a href="README.ko.md">한국어</a> | <a href="README.ja.md">日本語</a> | <a href="README.zh.md">简体中文</a> | <strong>繁體中文</strong> | <a href="README.tr.md">Türkçe</a>
</p>

<div align="center">
<table>
  <tr>
    <td><a href="#安裝方式"><strong>安裝方式</strong></a></td>
    <td><a href="#操作說明"><strong>操作說明</strong></a></td>
    <td><a href="#功能介紹"><strong>功能介紹</strong></a></td>
    <td><a href="#遊戲內設定"><strong>遊戲內設定</strong></a></td>
    <td><a href="#build-from-source"><strong>從原始碼建置</strong></a></td>
    <td><a href="#致謝"><strong>致謝</strong></a></td>
  </tr>
</table>
</div>

## 安裝方式

需要 Windows 10 或 11 x64、支援的遊戲版本 `1.0.2.1` 以及 [VISE](https://github.com/letilav0/VISE) `v1.2.0+`（ABI 1.10 或更新版本）。

1. 前往 [Releases](https://github.com/0xAuro/NativeTransmission/releases) 下載 `NativeTransmission-vX.Y.Z.zip`。
2. 將 `NativeTransmission.asi` 與 `NativeTransmission.ini` 解壓縮至 `plugins/` 資料夾。
3. *選用：* 將 [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) 安裝至 `mods/` 資料夾，以獲得單車真實調校與進階操控物理。兩個模組在啟動時會自動偵測彼此並停用重疊選項。

## 操作說明

預設可同時使用手把與鍵盤輸入。你可以在暫停選單的 VISE Plugins > Native Transmission > Controls 中即時重新綁定所有按鍵。

<p align="center">
  <img src="../../assets/controls.png" alt="NativeTransmission 按鍵控制表" width="100%">
</p>

## 功能介紹

### 變速箱模式

隨時在三種駕駛模式之間切換。

- **原生自排。** 保持遊戲預設變速箱不變。
- **真實自排。** 新增 P、R、N、D、S 檔位選擇，具備依齒比計算的怠速蠕行、運動模式動力區間維持、快速換檔、P 檔鎖定以及持續倒車燈。
- **手排。** 提供完整檔位掌控，包含一檔與倒檔之間的空檔、彈離合、轉速維持、驅動輪引擎煞車，以及重型卡車高低檔、半檔切換與傑克煞車。

NPC 對話提示優先於共用換檔鍵，避免在打招呼或挑釁時誤降檔。通話自動切換會在接聽電話時將手排暫切為原生自排，掛斷後自動恢復手排。

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/park-gear.jpg" alt="真實自排 PRNDS 與 P 檔" width="100%"><br>
      <sub><b>真實自排與 P 檔。</b> 怠速蠕行、運動模式與持續倒車燈。</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/idle-creep-brake.jpg" alt="怠速蠕行與煞車燈" width="100%"><br>
      <sub><b>手排與怠速蠕行。</b> 一檔與倒檔間的空檔、離合接合點與斜坡溜車。</sub>
    </td>
  </tr>
</table>
</div>

---

### 煞車升溫與熱衰退

煞車溫度會隨車輛即時重量、車速、煞車踏板壓力、室外氣溫、降雨與濕滑路面水花動態變化。熱容量、放射率與衰退上限依據 [Brembo 碳陶瓷與鑄鐵碟盤數據](https://www.brembo.com/en/motorsport/50motorsport/innovation-carbon-ceramic-disc) 設計。前後碟盤會依每輛車即時的 AWD、RWD 或 FWD 煞車分配以不同速率升溫。重煞會讓碟盤燒紅發亮、觸發左扳機脈衝震動、點亮 HUD 高溫徽章並降低制動力，直到氣流將其冷卻。

#### 驅動方式煞車分配與碟盤設定

在 Assists 分頁選擇碟盤設定（原生自排維持原版）：

- **碳陶瓷。** 高熱容量且散熱最快。780°C / 1436°F 開始熱衰退，最低保留 75% 制動力。
- **鑄鐵（街道）。** 兼顧街道與賽道的均衡配方。500°C / 932°F 開始熱衰退，最低保留 50% 制動力。
- **高度積熱。** 較薄的碟盤設定，升溫最快且蓄熱最久。380°C / 716°F 開始熱衰退，制動力最低降至 30%。

<div align="center">

| 驅動方式 | 前輪煞車占比 | 後輪煞車占比 | 後碟盤質量 |
| :--- | :---: | :---: | :---: |
| AWD | 63% | 37% | 前碟的 65% |
| RWD | 66% | 34% | 前碟的 65% |
| FWD | 70% | 30% | 前碟的 62% |
| 機車 | 78% | 22% | 前碟的 50% |
| 重型卡車（6 至 8 輪） | 45% | 55% | 前碟的 85% |

</div>

#### 天氣與環境溫度散熱恢復

模組會即時讀取遊戲內的室外氣溫，因此時間、天氣變化、海拔或下雪模組都會持續影響對流冷卻效率。行駛中的水冷加成採用當下最強的水氣來源：小雨、路面積水或大雨，並疊加在環境氣溫冷卻率之上。下表中 `>=` 代表大於或等於，`<=` 代表小於或等於。

<div align="center">

| 條件 | 碳陶瓷 | 鑄鐵（街道） | 高度積熱 |
| :--- | :---: | :---: | :---: |
| 高溫空氣（>= 38°C / >= 100°F），乾燥 | 0.95x | 0.95x | 0.95x |
| 常溫空氣（20°C 至 30°C / 68°F 至 86°F），乾燥 | 1.00x | 1.00x | 1.00x |
| 低溫空氣（<= 10°C / <= 50°F），乾燥 | 1.05x 至 1.09x | 1.05x 至 1.09x | 1.05x 至 1.09x |
| 小雨（與氣溫疊加） | +8% | +6% | +4% |
| 行駛中濕滑積水（與氣溫疊加） | +11% | +8% | +6% |
| 大雨（與氣溫疊加） | +15% | +12% | +8% |
| 淺溪或淹水路段涉水（晴天或雨天） | 最高 2.50x | 最高 2.50x | 最高 2.50x |
| 範例：低溫空氣（5°C / 41°F）加大雨 | 1.23x | 1.20x | 1.16x |

</div>

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-front.jpg" alt="前碟盤率先燒紅並亮起 BRK FADE HUD 徽章" width="100%"><br>
      <sub><b>初次重煞。</b> 前碟盤率先燒紅升溫，後碟盤仍維持低溫。</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-track.jpg" alt="持續賽道煞車後前後碟盤皆燒紅" width="100%"><br>
      <sub><b>持續賽道操駕。</b> 隨著熱衰退出現，後碟盤依車輛特性逐漸跟上溫度。</sub>
    </td>
  </tr>
</table>
</div>

---

### 排氣動態與隧道殘響

排氣放炮、燃爆與回火聲會透過車輛引擎音訊通道輸出，讓隧道、地下道與狹窄街道呈現真實空間殘響，而非扁平的外部音效。每秒執行 10 次射線偵測來量測周圍頂部與牆面，以平滑非線性曲線調整殘響、衝擊力與低頻下潛。輕微噼啪聲維持俐落，中度放炮自然擴散，強烈回火則最具震撼力。

- **放炮與收油回火。** 可自訂連發次數、節奏、最低轉速與額外火焰或煙霧。
- **排氣閥門與音量。** 在運動或手排模式下開啟閥門可增加 +3.5 dB，並支援最高 +8.0 dB 的連續排氣音量調整。

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-tunnel.jpg" alt="隧道內帶有空間殘響的排氣噴火與回火" width="100%"><br>
      <sub><b>隧道內回火。</b> 放炮、燃爆與火焰在隧道與地下道中真實迴盪。</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-reverb-diagram.jpg" alt="展示引擎音訊通道路由的隧道聲學示意圖，包含直達聲、早期反射與隧道殘響" width="100%"><br>
      <sub><b>引擎音訊通道路由。</b> 回火直接承襲真實牆面反射與空間殘響衰減。</sub>
    </td>
  </tr>
</table>
</div>

#### 排氣聲學預設與空間回應

在 Exhaust 分頁選擇聲學預設即可縮放下表曲線：

- **內斂（0.55x）。** 輕度隧道反射與低頻下潛，較接近原廠聲浪。
- **寫實（1.00x）。** 均衡的空間殘響與衝擊感（如下表數值）。
- **大聲（1.35x）。** 明顯隧道回音與更深沉的回火重擊，上限為 +24 dB 與 -380 cents。

<div align="center">

| 環境 | 封閉度 | 直達 / 反射 | 殘響傳送 | 低頻下潛 |
| :--- | :---: | :---: | :---: | :---: |
| 開闊道路 | 0.00 | 0 dB / 0 dB | 1.0x | 0 cents |
| 單側牆面 | 0.20 | +0.8 dB / +6.8 dB | 2.4x | -60 cents |
| 狹窄街道 | 0.40 | +1.6 dB / +9.6 dB | 3.8x | -120 cents |
| 高架橋下 | 0.70 | +2.8 dB / +13.8 dB | 5.9x | -210 cents |
| 隧道或車庫 | 1.00 | +4.0 dB / +18.0 dB | 8.0x | -300 cents |

</div>

---

### 引擎磨耗

正常駕駛與升檔不會造成任何磨耗，且每次換檔都會重設磨耗計時器。在手排模式下，長時間過度操駕會降低引擎健康度直到引擎蓋冒煙，但會停在 10% 下限，避免車輛無故爆炸。磨耗為選用功能，可在 Assists 分頁依 0.1x 至 5.0x 調整倍率。

<p align="center">
  <img src="../../assets/engine-wear.jpg" alt="長時間頂紅線後白天引擎冒煙，Engine and Climate Sensors 顯示 ENG 69%" width="100%"><br>
  <sub><b>過度操駕造成的引擎磨耗。</b> 長時間頂斷油與失誤降檔會損耗引擎壽命直到冒煙。</sub>
</p>

#### 磨耗觸發條件（1.0x 倍率下）

<div align="center">

| 觸發條件 | 寬限時間 | 磨耗量 | 說明 |
| :--- | :---: | :---: | :--- |
| 正常駕駛與換檔 | 無 | 0% | 每次換檔重設；最高檔位豁免 |
| 持續頂紅線斷油 | 3.5 秒 | 0.8% / 秒 | 10 秒內升至 1.6x；Soft 0.55x，Hard 1.15x |
| 空檔或踩離合拉轉 | 2.5 秒 | 0.92% / 秒 | 10 秒內升至 1.6x |
| 機械超轉（> 122%） | 0.5 秒 | 1.2% 至 2.4% / 秒 | 隨超轉幅度遞增 |
| 超轉強行降檔 | 無 | 0.25% 至 1.5% | 被拒絕的降檔額外增加 0.2% 掃齒磨耗 |
| 行進間硬掛倒檔（> 5 mph） | 無 | 0.3% 至 1.8% | 隨前進車速遞增 |
| 冷卻液過熱（> 105°C / 221°F） | 無 | 1.0x 至 1.5x | 在 130°C / 266°F 前倍增紅線磨耗 |

</div>

---

### 性能與駕駛輔助

- **彈射起步與原地燒胎。** 可選 Classic、Sport 或 Aggressive 彈射起步並搭配渦輪蓄壓，以及雙踏板或前輪鎖定（line-lock）原地燒胎。
- **獨立四輪 ABS、TCS、ESC 與 PSP。** 可選 Sport 或 Full 介入等級，具備彎道煞車控制、動力側滑保護與即時 HUD 狀態徽章。
- **手把扳機觸覺回饋。** 依車款與檔位調整的斷油換檔提示，加上三種可選的左扳機煞車熱衰退震動模式。
- **與 DriveLab 共存。** 同時安裝 [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) 與 NativeTransmission 時，輪胎溫度、後輪轉向與甩尾輔助等重疊選項會自動隱藏，交由 DriveLab 處理。

---

### HUD 與遙測資訊

提供 10 套儀表風格，可即時套用至主轉速表與所有遙測卡片。你可以自訂強調色、指針與文字顏色、切換 5 種字體、開關狀態徽章（`ABS`、`TCS`、`ESC`、`PSP`、`LC READY`、`BRK FADE`），並在暫停選單內即時預覽效果。

<p align="center">
  <img src="../../assets/hud-designs.png" alt="NativeTransmission 的 10 套 HUD 設計" width="100%">
</p>

自由啟用 8 種可縮放與移動的遙測小工具：換檔指示燈、踏板條、渦輪增壓、油量表、引擎與氣候感測器、甩尾角度與計時器、G 值球，以及 0-60、0-100 與四分之一英里直線加速計時器。自然進氣與電動車會自動隱藏渦輪增壓表。引擎與氣候感測器會即時顯示 HP/lb-ft 或 BHP/Nm 輸出、冷卻液與煞車碟盤溫度、引擎健康度、輪胎打滑、電瓶電壓與室外氣溫。

<p align="center">
  <img src="../../assets/hud-full-telemetry.jpg" alt="完整遙測 HUD 版面配置" width="100%">
</p>

> [!TIP]
> 自訂 HUD 作者可直接透過 `NativeTransmission_GetTelemetryV1` 讀取即時檔位、轉速、煞車溫度與輔助旗標。請參閱 [docs/TELEMETRY_API.md](../../docs/TELEMETRY_API.md)。

## 遊戲內設定

所有選項皆位於暫停選單的 VISE Plugins > Native Transmission 下方 7 個分頁中，修改會立即套用並儲存至 `NativeTransmission.ini`。

| 分頁 | 選項 |
| --- | --- |
| Transmission | 駕駛模式、起步檔位、怠速蠕行、運動模式、離合接合點與彈離合、引擎煞車、重型卡車高低檔與半檔 |
| Performance | 彈射起步與渦輪蓄壓、前輪鎖定與原地燒胎、轉速限制器、空檔拉轉音調、斷油扳機觸覺 |
| Exhaust | 排氣放炮與燃爆、收油回火、火焰與煙霧、排氣閥門開關、引擎與排氣音量 |
| Assists | 煞車升溫與熱衰退設定、熱衰退扳機震動、獨立車輪 ABS、Sport/Full TCS 與 ESC、引擎磨耗、熄火、自動離合、通話自動切換 |
| HUD and Gauges | 10 套 HUD 風格、強調色/指針/文字顏色、HUD 字體、狀態徽章列、速度/溫度與英制/公制動力單位、遙測小工具開關 |
| HUD Layout | 主儀表、時速表、換檔指示燈、踏板、狀態徽章與整合遙測區的即時縮放與 X/Y 位置 |
| Controls | 手把與鍵盤即時重新綁定、免離手模式切換組合鍵以及個別項目重設 |

> [!NOTE]
> 你也可以在遊戲執行時手動編輯 `NativeTransmission.ini`；所有鍵名都列於 [NativeTransmission.ini.example](../../NativeTransmission.ini.example)。日誌會寫入 `vise.log` 中的 `[NativeTransmission]`。

## 版本紀錄

完整更新歷史請參閱 [CHANGELOG.md](../../CHANGELOG.md)。

<a id="build-from-source"></a>
## 從原始碼建置 ![Static Badge](https://img.shields.io/badge/Devs-o?color=purple)

需要 Visual Studio 2022 或更新版本（MSVC C++20）以及 CMake 3.24 或更新版本：

```powershell
git clone https://github.com/0xAuro/NativeTransmission.git
cd NativeTransmission
cmake -B build -A x64 -DMT_BUILD_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

將 `build\Release\NativeTransmission.asi` 與 `NativeTransmission.ini.example`（重新命名為 `NativeTransmission.ini`）複製至 `plugins/`。

## 致謝

NativeTransmission 建構於以下專案之上：

- NativeTransmission 開發與維護：[@0xAuro](https://github.com/0xAuro)。
- ACDevkit 的 [Kerosene](https://github.com/ACDevkit/Kerosene)（MIT）。傳動系統與 ECS 存取器、函式中段遙測/音訊/單輪煞車 Hook、彈射起步、收油回火、排氣火焰與煙霧研究、渦輪增壓與感測器探測，以及重型卡車傳動構想（致謝 VIper Manual Transmission 的上游傳動研究）。
- DriveLab 貢獻者的 [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab)（MIT）。連續排氣與引擎音量混音 Hook、單輪 TCS、Look-Ahead Drift Assist、輪胎升溫、後輪轉向，以及抓地力/TCS/ABS 脈衝扳機觸覺。
- MonolithBI 的 [Eq-Transmission-control](https://github.com/MonolithBI/Eq-Transmission-control)（GPL-3.0-or-later）。獨立 VISE C++ 外掛架構、SDL3 與鍵盤 Hook、鏡頭選單提示與 ImGui 轉速表 HUD。
- jackonick 的 [Manual-6](https://github.com/jackonick/Manual-6)（GPL-3.0-or-later）。最初的手排變速箱邏輯、遊戲 RVA 與偏移研究以及 `larp-gauge` 錶盤設計。
- 按鍵提示圖示出自 [Kenney Input Prompts](https://kenney.nl/assets/input-prompts)（CC0 1.0 Public Domain），透過 [@thyaguster](https://github.com/thyaguster)（MIT）改編。

完整相依項目致謝請見 [CREDITS.md](../../CREDITS.md)。

## 授權條款

GPL-3.0-or-later。與遊戲版權持有者無關。本儲存庫不包含任何遊戲檔案、素材、存檔或專有 SDK 二進位檔案。請參閱 [LICENSE](../../LICENSE)。
