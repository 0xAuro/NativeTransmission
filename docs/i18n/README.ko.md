<p align="center">
  <img src="https://raw.githubusercontent.com/0xAuro/NativeTransmission/refs/heads/main/assets/icon.jpg" alt="NativeTransmission Logo" width="100">
</p>

<h1 align="center">NativeTransmission</h1>

<p align="center">
  수동 및 리얼 오토(PRNDS) 변속, 동적 브레이크 발열과 페이드, 터널 배기 잔향, 엔진 마모, 주행 보조 기능, 10가지 HUD 디자인을 추가하는 독립형 <a href="https://github.com/letilav0/VISE">VISE</a> 플러그인입니다. 모든 옵션은 일시정지 메뉴에서 실시간으로 적용됩니다.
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
  <a href="README.ru.md">Русский</a> | <strong>한국어</strong> | <a href="README.ja.md">日本語</a> | <a href="README.zh.md">简体中文</a> | <a href="README.zh-tw.md">繁體中文</a> | <a href="README.tr.md">Türkçe</a>
</p>

<div align="center">
<table>
  <tr>
    <td><a href="#설치"><strong>설치</strong></a></td>
    <td><a href="#조작법"><strong>조작법</strong></a></td>
    <td><a href="#주요-기능"><strong>주요 기능</strong></a></td>
    <td><a href="#게임-내-설정"><strong>게임 내 설정</strong></a></td>
    <td><a href="#build-from-source"><strong>소스에서 빌드하기</strong></a></td>
    <td><a href="#크레딧"><strong>크레딧</strong></a></td>
  </tr>
</table>
</div>

## 설치

Windows 10 또는 11 x64, 지원 빌드 `1.0.2.1`, [VISE](https://github.com/letilav0/VISE) `v1.2.0+` (ABI 1.10 이상)가 필요합니다.

1. [Releases](https://github.com/0xAuro/NativeTransmission/releases)에서 `NativeTransmission-vX.Y.Z.zip`을 다운로드합니다.
2. `NativeTransmission.asi`와 `NativeTransmission.ini`를 `plugins/` 폴더에 압축 해제합니다.
3. *선택 사항:* 차량별 실차 기반 튜닝과 추가 핸들링 물리를 원하면 [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab)을 `mods/` 폴더에 설치하세요. 두 모드는 시작 시 서로를 감지하고 겹치는 옵션을 자동으로 비활성화합니다.

## 조작법

기본적으로 게임패드와 키보드 입력이 동시에 작동합니다. 일시정지 메뉴의 VISE Plugins > Native Transmission > Controls에서 모든 버튼을 실시간으로 변경할 수 있습니다.

<p align="center">
  <img src="../../assets/controls.png" alt="NativeTransmission 조작표" width="100%">
</p>

## 주요 기능

### 변속기 모드

언제든지 세 가지 주행 모드 사이를 전환할 수 있습니다.

- **네이티브 오토.** 게임 기본 변속기를 그대로 유지합니다.
- **리얼 오토.** P, R, N, D, S 셀렉터를 추가하며 기어비 기반 공회전 크리핑, 스포츠 모드 파워밴드 유지, 빠른 변속, 파킹 잠금, 상시 후진등을 지원합니다.
- **수동.** 1단과 후진 사이의 중립, 클러치 킥, 회전수 유지, 구동륜 엔진 브레이크, 대형 트럭용 레인지·스플리터 변속 및 제이크 브레이크를 포함한 완전한 기어 제어를 제공합니다.

NPC 대화 프롬프트는 공유된 변속 키보다 우선하므로 인사나 도발 중 의도치 않게 저단 변속되지 않습니다. 통화 중 자동 전환 기능을 켜면 전화가 걸려올 때 수동에서 네이티브 오토로 전환되고 통화가 끝나면 다시 수동으로 돌아옵니다.

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/park-gear.jpg" alt="리얼 오토 PRNDS 및 파킹 기어" width="100%"><br>
      <sub><b>리얼 오토 및 파킹.</b> 공회전 크리핑, 스포츠 모드, 상시 후진등을 지원합니다.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/idle-creep-brake.jpg" alt="공회전 크리핑 및 브레이크등" width="100%"><br>
      <sub><b>수동 및 공회전 크리핑.</b> 1단과 후진 사이 중립, 클러치 반클러치 지점, 오르막 밀림을 구현합니다.</sub>
    </td>
  </tr>
</table>
</div>

---

### 브레이크 발열과 페이드

브레이크 온도는 실시간 차량 중량, 주행 속도, 제동 압력, 외기 온도, 비, 젖은 노면 물보라에 따라 변합니다. 열용량, 방사율, 페이드 한계는 [Brembo 카본 세라믹 대 주철 디스크 데이터](https://www.brembo.com/en/motorsport/50motorsport/innovation-carbon-ceramic-disc)를 따릅니다. 전륜과 후륜 로터는 각 차량의 실시간 AWD, RWD, FWD 제동 배분에 따라 서로 다른 속도로 가열됩니다. 강한 제동을 반복하면 로터가 붉게 달아오르고 왼쪽 트리거가 진동하며 HUD 발열 배지가 켜지고, 주행풍으로 식을 때까지 제동력이 줄어듭니다.

#### 구동 방식별 제동 배분 및 로터 프로필

Assists 탭에서 로터 프로필을 선택할 수 있습니다(네이티브 오토는 기본 상태 유지):

- **카본 세라믹.** 높은 열용량과 가장 빠른 냉각. 780°C / 1436°F에서 페이드가 시작되며 제동력은 최소 75%로 유지됩니다.
- **주철(스트리트).** 공도와 서킷에 균형 잡힌 구성. 500°C / 932°F에서 페이드가 시작되며 제동력은 최소 50%로 유지됩니다.
- **강한 열 축적.** 빠르게 달아오르고 열이 오래 남는 얇은 로터 프로필. 380°C / 716°F에서 페이드가 시작되며 제동력이 30%까지 떨어집니다.

<div align="center">

| 구동 방식 | 전륜 제동 비율 | 후륜 제동 비율 | 후륜 로터 질량 |
| :--- | :---: | :---: | :---: |
| AWD | 63% | 37% | 전륜의 65% |
| RWD | 66% | 34% | 전륜의 65% |
| FWD | 70% | 30% | 전륜의 62% |
| 오토바이 | 78% | 22% | 전륜의 50% |
| 대형 트럭 (6~8륜) | 45% | 55% | 전륜의 85% |

</div>

#### 날씨 및 외기 온도 냉각 회복

모드가 게임의 외기 온도를 실시간으로 읽어 시간대, 날씨 변화, 고도, 눈 모드에 따라 대류 냉각 속도를 연속 조절합니다. 주행 중 젖은 노면 냉각은 약한 비, 물웅덩이, 폭우 중 가장 강한 수분원을 사용하며 현재 외기 온도 냉각률에 중첩됩니다. 아래 표에서 `>=`는 이상, `<=`는 이하를 뜻합니다.

<div align="center">

| 조건 | 카본 세라믹 | 주철(스트리트) | 강한 열 축적 |
| :--- | :---: | :---: | :---: |
| 더운 공기 (>= 38°C / >= 100°F), 건조 | 0.95x | 0.95x | 0.95x |
| 보통 공기 (20°C~30°C / 68°F~86°F), 건조 | 1.00x | 1.00x | 1.00x |
| 찬 공기 (<= 10°C / <= 50°F), 건조 | 1.05x~1.09x | 1.05x~1.09x | 1.05x~1.09x |
| 약한 비 (외기 온도 효과에 중첩) | +8% | +6% | +4% |
| 주행 중 젖은 노면 물웅덩이 (외기 온도 효과에 중첩) | +11% | +8% | +6% |
| 폭우 (외기 온도 효과에 중첩) | +15% | +12% | +8% |
| 얕은 개울 또는 침수 도로 통과 (맑음·비 모두) | 최대 2.50x | 최대 2.50x | 최대 2.50x |
| 예시: 찬 공기(5°C / 41°F) + 폭우 | 1.23x | 1.20x | 1.16x |

</div>

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-front.jpg" alt="전륜 로터가 먼저 달아오르고 BRK FADE HUD 배지가 켜진 모습" width="100%"><br>
      <sub><b>초기 급제동.</b> 후륜 로터는 식어 있는 상태에서 전륜 로터가 먼저 달아오릅니다.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-track.jpg" alt="연속 서킷 주행 후 전후륜 로터가 모두 달아오른 모습" width="100%"><br>
      <sub><b>지속적인 서킷 주행.</b> 페이드가 진행되면서 차량 특성에 따라 후륜 로터 온도도 따라 올라옵니다.</sub>
    </td>
  </tr>
</table>
</div>

---

### 배기 다이내믹스 및 터널 잔향

배기 팝콘, 뱅, 백파이어가 차량의 엔진 오디오 채널을 통해 출력되므로 터널, 지하도, 좁은 골목에서 평면적인 외부 효과음이 아닌 실제 공간 잔향이 더해집니다. 초당 10회 레이캐스트로 주변 천장과 벽을 측정해 비선형 소프트니 곡선으로 잔향, 타격감, 저음 깊이를 조절합니다. 작은 크래클은 담백하게, 중간 팝은 자연스럽게 퍼지며 강한 백파이어가 가장 묵직하게 울립니다.

- **팝콘 및 감속 버블.** 연속 횟수, 타이밍, 최소 RPM, 추가 화염 및 연기를 설정할 수 있습니다.
- **배기 밸브 및 볼륨.** 스포츠 또는 수동 모드에서 밸브를 열어 +3.5 dB를 더하고 연속 배기 볼륨을 최대 +8.0 dB까지 조절할 수 있습니다.

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-tunnel.jpg" alt="공간 잔향이 적용된 터널 내 배기 화염 및 백파이어" width="100%"><br>
      <sub><b>터널 내 백파이어.</b> 팝콘, 뱅, 화염이 터널과 지하도에서 입체적으로 울려 퍼집니다.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-reverb-diagram.jpg" alt="직접음, 초기 반사음, 터널 잔향을 보여주는 엔진 오디오 채널 라우팅 음향 다이어그램" width="100%"><br>
      <sub><b>엔진 오디오 채널 라우팅.</b> 백파이어가 평면 재생 대신 실제 벽면 반사와 공간 잔향 감쇠를 그대로 반영합니다.</sub>
    </td>
  </tr>
</table>
</div>

#### 배기 음향 프리셋 및 응답 특성

Exhaust 탭에서 음향 프리셋을 선택해 아래 곡선을 조절할 수 있습니다:

- **은은함 (0.55x).** 순정에 가까운 사운드를 위한 약한 터널 반사음과 저음 하강.
- **현실적 (1.00x).** 균형 잡힌 공간 잔향과 타격감(아래 표 기준).
- **강함 (1.35x).** 짙은 터널 에코와 묵직한 백파이어 타격감(최대 +24 dB, -380 cents 제한).

<div align="center">

| 환경 | 밀폐도 | 직접음 / 반사음 | 잔향 송신 | 저음 하강 |
| :--- | :---: | :---: | :---: | :---: |
| 개방 도로 | 0.00 | 0 dB / 0 dB | 1.0x | 0 cents |
| 한쪽 벽 | 0.20 | +0.8 dB / +6.8 dB | 2.4x | -60 cents |
| 좁은 도로 | 0.40 | +1.6 dB / +9.6 dB | 3.8x | -120 cents |
| 고가 아래 | 0.70 | +2.8 dB / +13.8 dB | 5.9x | -210 cents |
| 터널 또는 차고 | 1.00 | +4.0 dB / +18.0 dB | 8.0x | -300 cents |

</div>

---

### 엔진 마모

일반 주행과 정상적인 고단 변속에서는 마모가 전혀 발생하지 않으며, 변속할 때마다 마모 타이머가 초기화됩니다. 수동 모드에서 무리한 주행을 지속하면 보닛에서 연기가 날 때까지 엔진 상태가 떨어지며, 차량이 무작위로 폭발하지 않도록 최소 10%에서 멈춥니다. 마모 기능은 선택 사항이며 Assists 탭에서 0.1x부터 5.0x까지 배율을 조절할 수 있습니다.

<p align="center">
  <img src="../../assets/engine-wear.jpg" alt="장시간 레드라인 유지 후 Engine and Climate Sensors에 ENG 69%가 표시되며 낮에 엔진에서 연기가 나는 모습" width="100%"><br>
  <sub><b>과부하로 인한 엔진 마모.</b> 장시간 리미터 유지와 무리한 변속은 엔진 내구도를 떨어뜨려 연기를 유발합니다.</sub>
</p>

#### 마모 발생 조건 (1.0x 배율 기준)

<div align="center">

| 조건 | 유예 시간 | 마모율 | 비고 |
| :--- | :---: | :---: | :--- |
| 일반 주행 및 변속 | 해당 없음 | 0% | 매 변속마다 초기화, 최고 단수 제외 |
| 레드라인 유지 | 3.5초 | 0.8% / 초 | 10초에 걸쳐 1.6x까지 증가, Soft 0.55x / Hard 1.15x |
| 중립·클러치 공회전 레브 | 2.5초 | 0.92% / 초 | 10초에 걸쳐 1.6x까지 증가 |
| 기계적 오버레브 (> 122%) | 0.5초 | 1.2%~2.4% / 초 | 초과 회전수에 비례 |
| 오버레브 다운시프트 | 없음 | 0.25%~1.5% | 거부된 다운시프트는 0.2% 기어 갈림 추가 |
| 주행 중 후진 강제 체결 (> 5 mph) | 없음 | 0.3%~1.8% | 전진 속도에 비례 |
| 냉각수 과열 (> 105°C / 221°F) | 없음 | 1.0x~1.5x | 130°C / 266°F까지 레드라인 마모 배수 적용 |

</div>

---

### 퍼포먼스 및 주행 보조

- **런치 컨트롤 및 번아웃.** 터보 스풀을 지원하는 Classic, Sport, Aggressive 런치 컨트롤과 투페달 또는 라인락 정지 번아웃을 선택할 수 있습니다.
- **바퀴별 ABS, TCS, ESC, PSP.** 코너링 브레이크 제어, 파워 슬라이드 보호, 실시간 HUD 상태 배지와 함께 Sport 또는 Full 개입 단계를 선택할 수 있습니다.
- **컨트롤러 트리거 햅틱.** 차량과 기어별로 스케일링된 리미터 변속 신호와 왼쪽 트리거의 3가지 브레이크 페이드 진동 패턴을 제공합니다.
- **DriveLab 공존.** [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab)이 함께 설치되어 있으면 타이어 발열, 후륜 조향, 드리프트 어시스트처럼 겹치는 옵션이 자동으로 숨겨져 DriveLab이 담당합니다.

---

### HUD 및 텔레메트리

메인 타코미터와 모든 텔레메트리 카드에 실시간으로 적용되는 10가지 게이지 스타일 중 원하는 디자인을 선택하세요. 강조색, 바늘색, 텍스트 색상을 바꾸고 5가지 글꼴을 전환하며 상태 배지(`ABS`, `TCS`, `ESC`, `PSP`, `LC READY`, `BRK FADE`)를 켜거나 끌 수 있고, 일시정지 메뉴에서 변경 사항을 바로 미리 볼 수 있습니다.

<p align="center">
  <img src="../../assets/hud-designs.png" alt="NativeTransmission의 10가지 HUD 디자인" width="100%">
</p>

크기와 위치를 조절할 수 있는 8가지 텔레메트리 위젯을 자유롭게 켜세요: 시프트 라이트 LED, 페달 바, 터보 부스트, 연료 게이지, 엔진 및 기후 센서, 드리프트 각도 및 타이머, G-포스 글로브, 0-60·0-100·쿼터마일 드래그 타이머. 터보 부스트는 자연흡기 및 전기차에서 자동으로 숨겨집니다. 엔진 및 기후 센서는 실시간 HP/lb-ft 또는 BHP/Nm 출력, 냉각수 및 브레이크 로터 온도, 엔진 상태, 타이어 슬립, 배터리 전압, 외기 온도를 표시합니다.

<p align="center">
  <img src="../../assets/hud-full-telemetry.jpg" alt="전체 텔레메트리 HUD 레이아웃" width="100%">
</p>

> [!TIP]
> 커스텀 HUD 제작자는 `NativeTransmission_GetTelemetryV1`에서 기어, RPM, 브레이크 온도, 어시스트 비트플래그를 직접 읽을 수 있습니다. [docs/TELEMETRY_API.md](../../docs/TELEMETRY_API.md)를 참고하세요.

## 게임 내 설정

모든 옵션은 일시정지 메뉴의 VISE Plugins > Native Transmission 아래 7개 탭에 있습니다. 변경 사항은 즉시 적용되며 `NativeTransmission.ini`에 저장됩니다.

| 탭 | 옵션 |
| --- | --- |
| Transmission | 주행 모드, 출발 기어, 공회전 크리핑, 스포츠 모드, 클러치 물림 및 킥, 엔진 브레이크, 대형 트럭 레인지·스플리터 |
| Performance | 런치 컨트롤 및 터보 스풀, 라인락 및 정지 번아웃, 레브 리미터, 공회전 배기음 피치, 리미터 햅틱 |
| Exhaust | 배기 팝콘·뱅, 감속 버블, 화염 및 연기, 배기 밸브 개폐, 엔진 및 배기 볼륨 |
| Assists | 브레이크 발열·페이드 프로필, 페이드 트리거 진동, 바퀴별 ABS, Sport/Full TCS 및 ESC, 엔진 마모, 시동 꺼짐, 오토 클러치, 통화 중 자동 전환 |
| HUD and Gauges | 10가지 HUD 디자인, 강조·바늘·텍스트 색상, HUD 글꼴, 상태 배지 바, 속도·온도·영국식/미터법 출력 단위, 텔레메트리 위젯 토글 |
| HUD Layout | 메인 게이지, 속도계, 시프트 라이트, 페달, 상태 배지, 통합 텔레메트리 스택의 실시간 크기 및 X/Y 위치 |
| Controls | 게임패드·키보드 실시간 키 재설정, 핸즈오프 모드 전환 조합, 항목별 기본값 복원 |

> [!NOTE]
> 게임 실행 중 `NativeTransmission.ini`를 직접 편집할 수도 있으며 모든 키 목록은 [NativeTransmission.ini.example](../../NativeTransmission.ini.example)에 있습니다. 로그는 `vise.log`의 `[NativeTransmission]` 항목에 기록됩니다.

## 릴리스

전체 버전 기록은 [CHANGELOG.md](../../CHANGELOG.md)에서 확인할 수 있습니다.

<a id="build-from-source"></a>
## 소스에서 빌드하기 ![Static Badge](https://img.shields.io/badge/Devs-o?color=purple)

Visual Studio 2022 이상(MSVC C++20)과 CMake 3.24 이상이 필요합니다:

```powershell
git clone https://github.com/0xAuro/NativeTransmission.git
cd NativeTransmission
cmake -B build -A x64 -DMT_BUILD_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

`build\Release\NativeTransmission.asi`와 `NativeTransmission.ini.example`(`NativeTransmission.ini`로 이름 변경)을 `plugins/`에 복사합니다.

## 크레딧

NativeTransmission은 다음 프로젝트를 기반으로 합니다:

- NativeTransmission 개발 및 유지보수: [@0xAuro](https://github.com/0xAuro).
- ACDevkit의 [Kerosene](https://github.com/ACDevkit/Kerosene) (MIT). 구동계 및 ECS 접근자, 미드펑션 텔레메트리·오디오·바퀴별 브레이크 훅, 런치 컨트롤, 감속 버블, 배기 화염 및 연기 연구, 터보 부스트 및 센서 프로빙, 대형 트럭 구동계 아이디어(초기 구동계 연구로 VIper Manual Transmission 크레딧).
- DriveLab 기여자들의 [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) (MIT). 연속 배기 및 엔진 볼륨 믹서 훅, 바퀴별 TCS, Look-Ahead Drift Assist, 타이어 발열, 후륜 조향, 그립·TCS·ABS 임펄스 트리거 햅틱.
- MonolithBI의 [Eq-Transmission-control](https://github.com/MonolithBI/Eq-Transmission-control) (GPL-3.0-or-later). 독립형 VISE C++ 플러그인 구조, SDL3 및 키보드 훅, 카메라 메뉴 프롬프트, ImGui 타코미터 HUD.
- jackonick의 [Manual-6](https://github.com/jackonick/Manual-6) (GPL-3.0-or-later). 초기 수동 변속기 로직, 게임 RVA 및 오프셋 연구, `larp-gauge` 다이얼 디자인.
- [Kenney Input Prompts](https://kenney.nl/assets/input-prompts) (CC0 1.0 Public Domain)의 버튼 프롬프트 아이콘, [@thyaguster](https://github.com/thyaguster) (MIT)를 통해 적용.

전체 의존성 크레딧은 [CREDITS.md](../../CREDITS.md)를 참고하세요.

## 라이선스

GPL-3.0-or-later. 게임 권리 보유자와 무관합니다. 이 저장소는 게임 파일, 에셋, 세이브 또는 독점 SDK 바이너리를 포함하지 않습니다. [LICENSE](../../LICENSE)를 참고하세요.
