<p align="center">
  <img src="https://raw.githubusercontent.com/0xAuro/NativeTransmission/refs/heads/main/assets/icon.jpg" alt="NativeTransmission Logo" width="100">
</p>

<h1 align="center">NativeTransmission</h1>

<p align="center">
  マニュアルおよびリアルオートマチック（PRNDS）変速、動的なブレーキ発熱とフェード、トンネル内の排気リバーブ、エンジン摩耗、運転アシスト、10種類のHUDデザインを追加する独立型 <a href="https://github.com/letilav0/VISE">VISE</a> プラグインです。すべての設定はポーズメニューからリアルタイムに反映されます。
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
  <a href="README.ru.md">Русский</a> | <a href="README.ko.md">한국어</a> | <strong>日本語</strong> | <a href="README.zh.md">简体中文</a> | <a href="README.zh-tw.md">繁體中文</a> | <a href="README.tr.md">Türkçe</a>
</p>

<div align="center">
<table>
  <tr>
    <td><a href="#インストール"><strong>インストール</strong></a></td>
    <td><a href="#操作方法"><strong>操作方法</strong></a></td>
    <td><a href="#主な機能"><strong>主な機能</strong></a></td>
    <td><a href="#ゲーム内設定"><strong>ゲーム内設定</strong></a></td>
    <td><a href="#build-from-source"><strong>ソースからビルド</strong></a></td>
    <td><a href="#クレジット"><strong>クレジット</strong></a></td>
  </tr>
</table>
</div>

## インストール

Windows 10 または 11 x64、対応ビルド `1.0.2.1`、[VISE](https://github.com/letilav0/VISE) `v1.2.0+`（ABI 1.10以降）が必要です。

1. [Releases](https://github.com/0xAuro/NativeTransmission/releases) から `NativeTransmission-vX.Y.Z.zip` をダウンロードします。
2. `NativeTransmission.asi` と `NativeTransmission.ini` を `plugins/` フォルダに展開します。
3. *任意:* 実車ベースの車両別チューニングや追加ハンドリング物理を使う場合は、[DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) を `mods/` フォルダに導入してください。両MODは起動時に互いを検出し、重複するオプションを自動で無効化します。

## 操作方法

デフォルトでゲームパッドとキーボードの両方を同時に使用できます。ポーズメニューの VISE Plugins > Native Transmission > Controls から、すべてのボタンをリアルタイムに再設定できます。

<p align="center">
  <img src="../../assets/controls.png" alt="NativeTransmission 操作一覧表" width="100%">
</p>

## 主な機能

### トランスミッションモード

3つの走行モードをいつでも切り替えられます。

- **ネイティブオート。** ゲーム標準のトランスミッションをそのまま維持します。
- **リアルオート。** P・R・N・D・Sセレクターを追加し、ギア比に応じたクリープ現象、パワーバンドを保つスポーツモード、クイックシフト、パーキングロック、常時点灯バックランプを備えます。
- **マニュアル。** 1速とリバースの間のニュートラル、クラッチ蹴り、回転数保持、駆動輪のエンジンブレーキ、さらに大型トラック向けのレンジ・スプリッター変速とジェイクブレーキに対応します。

NPCとの会話プロンプトは共有のシフトキーより優先されるため、挨拶や挑発の際に誤ってシフトダウンしません。通話時自動切替を有効にすると、通話中はマニュアルからネイティブオートへ切り替わり、通話終了後にマニュアルへ戻ります。

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/park-gear.jpg" alt="リアルオート PRNDS とパーキングギア" width="100%"><br>
      <sub><b>リアルオートとパーキング。</b> クリープ現象、スポーツモード、常時点灯バックランプに対応。</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/idle-creep-brake.jpg" alt="クリープ現象とブレーキランプ" width="100%"><br>
      <sub><b>マニュアルとクリープ。</b> 1速とRの間のニュートラル、半クラッチ、坂道での後退を再現。</sub>
    </td>
  </tr>
</table>
</div>

---

### ブレーキ発熱とフェード

ブレーキ温度は車両の実重量、速度、ブレーキ踏力、外気温、雨、濡れた路面の跳ね水に応じて変化します。熱容量・放射率・フェード上限は [Bremboのカーボンセラミック対鋳鉄ディスクのデータ](https://www.brembo.com/en/motorsport/50motorsport/innovation-carbon-ceramic-disc) に準拠しています。前後ローターは各車のAWD・RWD・FWD制動配分に応じて異なる速度で発熱します。強いブレーキングを続けるとローターが赤熱し、左トリガーが振動してHUDの発熱バッジが点灯し、走行風で冷えるまで制動力が低下します。

#### 駆動方式別の制動配分とロータープロファイル

Assistsタブでロータープロファイルを選択できます（ネイティブオートは標準のまま）：

- **カーボンセラミック。** 高い熱容量と最速の冷却性能。780°C / 1436°Fでフェードが始まり、制動力は最低75%を維持します。
- **鋳鉄（ストリート）。** 公道とサーキットのバランス型。500°C / 932°Fでフェードが始まり、制動力は最低50%を維持します。
- **高ヒートソーク。** 発熱が速く熱が抜けにくい薄型ローター設定。380°C / 716°Fでフェードが始まり、制動力は30%まで低下します。

<div align="center">

| 駆動方式 | フロント制動配分 | リア制動配分 | リアローター質量 |
| :--- | :---: | :---: | :---: |
| AWD | 63% | 37% | フロントの65% |
| RWD | 66% | 34% | フロントの65% |
| FWD | 70% | 30% | フロントの62% |
| バイク | 78% | 22% | フロントの50% |
| 大型トラック（6〜8輪） | 45% | 55% | フロントの85% |

</div>

#### 天候と外気温による冷却回復

MODはゲーム内の外気温をリアルタイムに読み取るため、時間帯・天候・標高・雪MODの変化に応じて対流冷却が連続的に調整されます。走行中の水冷効果は小雨・水たまり・豪雨のうち最も強い水分源が使われ、外気温による冷却率に加算されます。下表の `>=` は以上、`<=` は以下を意味します。

<div align="center">

| 条件 | カーボンセラミック | 鋳鉄（ストリート） | 高ヒートソーク |
| :--- | :---: | :---: | :---: |
| 高温（>= 38°C / >= 100°F）、乾燥 | 0.95x | 0.95x | 0.95x |
| 常温（20°C〜30°C / 68°F〜86°F）、乾燥 | 1.00x | 1.00x | 1.00x |
| 低温（<= 10°C / <= 50°F）、乾燥 | 1.05x〜1.09x | 1.05x〜1.09x | 1.05x〜1.09x |
| 小雨（外気温と合算） | +8% | +6% | +4% |
| 走行中の水たまり（外気温と合算） | +11% | +8% | +6% |
| 豪雨（外気温と合算） | +15% | +12% | +8% |
| 浅い小川・冠水路の通過（晴れ・雨問わず） | 最大 2.50x | 最大 2.50x | 最大 2.50x |
| 例：低温（5°C / 41°F）＋豪雨 | 1.23x | 1.20x | 1.16x |

</div>

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-front.jpg" alt="フロントローターが先に赤熱しHUDにBRK FADEバッジが点灯した様子" width="100%"><br>
      <sub><b>初期のハードブレーキング。</b> リアが冷えたままフロントローターから先に赤熱します。</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-track.jpg" alt="連続サーキット走行後に前後ローターが赤熱した様子" width="100%"><br>
      <sub><b>連続したサーキット走行。</b> フェードが進むにつれ、車両特性に応じてリアローターも高温になります。</sub>
    </td>
  </tr>
</table>
</div>

---

### 排気ダイナミクスとトンネルリバーブ

アフターファイアやバブリング音は車両のエンジン音声チャンネルを経由するため、トンネル・高架下・狭い通りで平板な外部音ではなく立体的な空間残響が加わります。毎秒10回のレイキャストで周囲の天井や壁を測定し、非線形ソフトニーカーブで残響・迫力・低音の深みを調整します。小さなクラックルは乾いたまま、中程度のポップは滑らかに広がり、強いバックファイアほど重厚に響きます。

- **ポップ音と減速バブリング。** 連続回数、間隔、最低回転数、追加の炎や煙を設定できます。
- **排気バルブと音量。** スポーツまたはマニュアルモードでバルブを開放すると +3.5 dB になり、連続排気音量も最大 +8.0 dB まで調整可能です。

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-tunnel.jpg" alt="空間リバーブが効いたトンネル内での排気炎とバックファイア" width="100%"><br>
      <sub><b>トンネル内のバックファイア。</b> ポップ音・破裂音・炎がトンネルや高架下でリアルに反響します。</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-reverb-diagram.jpg" alt="直接音・初期反射音・トンネル残響を示すエンジン音声チャンネルルーティング図" width="100%"><br>
      <sub><b>エンジン音声チャンネル経由。</b> バックファイアが壁面反射と自然な空間減衰をそのまま引き継ぎます。</sub>
    </td>
  </tr>
</table>
</div>

#### 排気音響プリセットと空間応答

Exhaustタブでプリセットを選ぶと下表のカーブ全体がスケーリングされます：

- **控えめ（0.55x）。** 純正寄りのサウンドに向けた軽めのトンネル反射と低音低下。
- **リアル（1.00x）。** バランスの取れた空間リバーブと迫力（下表の基準値）。
- **大音量（1.35x）。** 濃いトンネル反響と重低音のパンチ（上限 +24 dB、-380 cents）。

<div align="center">

| 環境 | 閉塞度 | 直接音 / 反射音 | リバーブ送信 | 低音シフト |
| :--- | :---: | :---: | :---: | :---: |
| 開けた道路 | 0.00 | 0 dB / 0 dB | 1.0x | 0 cents |
| 片側の壁 | 0.20 | +0.8 dB / +6.8 dB | 2.4x | -60 cents |
| 狭い通り | 0.40 | +1.6 dB / +9.6 dB | 3.8x | -120 cents |
| 高架下 | 0.70 | +2.8 dB / +13.8 dB | 5.9x | -210 cents |
| トンネル・車庫 | 1.00 | +4.0 dB / +18.0 dB | 8.0x | -300 cents |

</div>

---

### エンジン摩耗

通常走行や適切なシフトアップでは摩耗せず、変速のたびに摩耗タイマーがリセットされます。マニュアルモードで過負荷を続けるとボンネットから煙が出るまでエンジン状態が低下しますが、突然爆発しないよう下限は10%で止まります。摩耗は任意機能で、Assistsタブから0.1x〜5.0xの範囲で倍率を調整できます。

<p align="center">
  <img src="../../assets/engine-wear.jpg" alt="長時間のレブリミット保持後にEngine and Climate SensorsでENG 69%と表示され昼間にエンジンから白煙が上がっている様子" width="100%"><br>
  <sub><b>過負荷によるエンジン摩耗。</b> 長時間のリミッター当てや無理なシフト操作でエンジンが劣化し煙が出ます。</sub>
</p>

#### 摩耗の発生条件（倍率1.0x時）

<div align="center">

| 条件 | 猶予時間 | 摩耗量 | 備考 |
| :--- | :---: | :---: | :--- |
| 通常走行・通常の変速 | なし | 0% | 変速ごとにリセット、最高速ギアは対象外 |
| レブリミット張り付き | 3.5秒 | 0.8% / 秒 | 10秒で1.6xまで上昇、Soft 0.55x / Hard 1.15x |
| ニュートラル・クラッチ空ぶかし | 2.5秒 | 0.92% / 秒 | 10秒で1.6xまで上昇 |
| 機械的オーバーレブ（> 122%） | 0.5秒 | 1.2%〜2.4% / 秒 | 超過回転数に応じて増加 |
| オーバーレブ・シフトダウン | なし | 0.25%〜1.5% | 拒否されたシフトダウンはギア鳴り0.2%を加算 |
| 走行中のリバース投入（> 5 mph） | なし | 0.3%〜1.8% | 前進速度に応じて増加 |
| 冷却水高温（> 105°C / 221°F） | なし | 1.0x〜1.5x | 130°C / 266°Fまでレブリミット摩耗を倍増 |

</div>

---

### パフォーマンスと運転アシスト

- **ローンチコントロールとバーンアウト。** ターボスプール付きのClassic・Sport・Aggressiveローンチコントロールに加え、ツーペダルまたはラインロックによる停止バーンアウトを選択できます。
- **各輪独立のABS・TCS・ESC・PSP。** コーナリングブレーキ制御、パワースライド保護、リアルタイムHUDバッジ付きのSportまたはFull介入レベルを選べます。
- **コントローラートリガー触覚フィードバック。** 車種・ギア別に調整されたレブリミット変速キューと、ブレーキフェード用の3種類の左トリガー振動パターンを搭載。
- **DriveLabとの共存。** [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) を併用すると、タイヤ温度・後輪操舵・ドリフトアシストなど重複する項目が自動で非表示になり、DriveLab側が制御します。

---

### HUDとテレメトリ

メインのタコメーターとすべてのテレメトリカードをリアルタイムに着せ替えられる10種類のメーターデザインを用意。アクセント・針・文字色の変更、5種類のフォント切替、ステータスバッジ（`ABS`、`TCS`、`ESC`、`PSP`、`LC READY`、`BRK FADE`）の表示切替ができ、ポーズメニュー内で即座にプレビューできます。

<p align="center">
  <img src="../../assets/hud-designs.png" alt="NativeTransmissionの10種類のHUDデザイン" width="100%">
</p>

サイズ変更・移動が可能な8種類のテレメトリウィジェットを自由に有効化できます：シフトライトLED、ペダルバー、ターボブースト、燃料計、エンジン＆気候センサー、ドリフト角＆タイマー、Gフォースグローブ、0-60・0-100・クォーターマイルのドラッグタイマー。ターボブーストは自然吸気車とEVでは自動的に隠れます。エンジン＆気候センサーはリアルタイムのHP/lb-ftまたはBHP/Nm出力、冷却水とブレーキローター温度、エンジン状態、タイヤスリップ、バッテリー電圧、外気温を表示します。

<p align="center">
  <img src="../../assets/hud-full-telemetry.jpg" alt="フルテレメトリHUDレイアウト" width="100%">
</p>

> [!TIP]
> カスタムHUD作者は `NativeTransmission_GetTelemetryV1` からギア、RPM、ブレーキ温度、アシストのビットフラグを直接取得できます。詳細は [docs/TELEMETRY_API.md](../../docs/TELEMETRY_API.md) を参照してください。

## ゲーム内設定

すべての設定はポーズメニューの VISE Plugins > Native Transmission 内にある7つのタブにまとまっています。変更は即座に反映され、`NativeTransmission.ini` に保存されます。

| タブ | 項目 |
| --- | --- |
| Transmission | 走行モード、発進ギア、クリープ現象、スポーツモード、クラッチミートと蹴り、エンジンブレーキ、大型トラックのレンジ＆スプリッター |
| Performance | ローンチコントロールとターボスプール、ラインロックとバーンアウト、レブリミッター、空ぶかし音程、リミッター触覚振動 |
| Exhaust | 排気ポップ＆バング、減速バブリング、炎と煙、排気バルブ開閉、エンジンと排気の音量 |
| Assists | ブレーキ発熱・フェードプロファイル、フェード時トリガー振動、各輪ABS、Sport/Full TCS・ESC、エンジン摩耗、エンスト、オートクラッチ、通話時自動切替 |
| HUD and Gauges | 10種類のHUDデザイン、アクセント・針・文字色、HUDフォント、ステータスバッジ列、速度・温度・ヤードポンド法/メートル法出力単位、テレメトリウィジェット切替 |
| HUD Layout | メインゲージ、スピードメーター、シフトライト、ペダル、ステータスバッジ、テレメトリ一括スタックのリアルタイム拡大縮小とX/Y配置 |
| Controls | ゲームパッドとキーボードのリアルタイムキー設定、ハンズオフモード切替コンボ、項目ごとの初期化 |

> [!NOTE]
> ゲーム起動中に `NativeTransmission.ini` を手動で編集することもできます。全キーは [NativeTransmission.ini.example](../../NativeTransmission.ini.example) に記載されています。ログは `vise.log` の `[NativeTransmission]` に出力されます。

## リリース

完全な更新履歴は [CHANGELOG.md](../../CHANGELOG.md) を参照してください。

<a id="build-from-source"></a>
## ソースからビルド ![Static Badge](https://img.shields.io/badge/Devs-o?color=purple)

Visual Studio 2022以降（MSVC C++20）とCMake 3.24以降が必要です：

```powershell
git clone https://github.com/0xAuro/NativeTransmission.git
cd NativeTransmission
cmake -B build -A x64 -DMT_BUILD_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

`build\Release\NativeTransmission.asi` と `NativeTransmission.ini.example`（`NativeTransmission.ini` にリネーム）を `plugins/` にコピーします。

## クレジット

NativeTransmissionは以下のプロジェクトを基盤としています：

- NativeTransmissionの開発とメンテナンス：[@0xAuro](https://github.com/0xAuro)。
- ACDevkitによる [Kerosene](https://github.com/ACDevkit/Kerosene)（MIT）。駆動系およびECSアクセサ、ミッドファンクションのテレメトリ・オーディオ・各輪ブレーキフック、ローンチコントロール、減速バブリング、排気の炎と煙の研究、ターボブーストとセンサー調査、大型トラック駆動系のアイデア（上流の駆動系研究としてVIper Manual Transmissionをクレジット）。
- DriveLab貢献者による [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab)（MIT）。連続排気・エンジン音量ミキサーフック、各輪TCS、Look-Ahead Drift Assist、タイヤ発熱、後輪操舵、グリップ・TCS・ABS用インパルストリガー触覚フィードバック。
- MonolithBIによる [Eq-Transmission-control](https://github.com/MonolithBI/Eq-Transmission-control)（GPL-3.0-or-later）。独立型VISE C++プラグイン構成、SDL3およびキーボードフック、カメラメニュープロンプト、ImGuiタコメーターHUD。
- jackonickによる [Manual-6](https://github.com/jackonick/Manual-6)（GPL-3.0-or-later）。初期のマニュアルギアボックス処理、RVA・オフセット解析、`larp-gauge` ダイヤルデザイン。
- [Kenney Input Prompts](https://kenney.nl/assets/input-prompts)（CC0 1.0 Public Domain）のボタンアイコン、[@thyaguster](https://github.com/thyaguster)（MIT）経由で適用。

依存関係の完全なクレジットは [CREDITS.md](../../CREDITS.md) を参照してください。

## ライセンス

GPL-3.0-or-later。ゲームの権利保有者とは無関係です。このリポジトリにはゲームファイル、アセット、セーブデータ、プロプライエタリなSDKバイナリは一切含まれていません。詳細は [LICENSE](../../LICENSE) を参照してください。
