<p align="center">
  <img src="https://raw.githubusercontent.com/0xAuro/NativeTransmission/refs/heads/main/assets/icon.jpg" alt="NativeTransmission Logo" width="100">
</p>

<h1 align="center">NativeTransmission</h1>

<p align="center">
  Samodzielna wtyczka <a href="https://github.com/letilav0/VISE">VISE</a> dodająca manualną i realistyczną automatyczną skrzynię biegów (PRNDS), dynamiczne nagrzewanie i zanik hamulców, pogłos wydechu w tunelach, zużycie silnika, asysty jazdy oraz 10 stylów HUD. Każda opcja działa na żywo z poziomu menu pauzy.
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
  <a href="../../README.md">English</a> | <a href="README.fr.md">Français</a> | <a href="README.de.md">Deutsch</a> | <a href="README.it.md">Italiano</a> | <a href="README.es.md">Español</a> | <a href="README.pt.md">Português</a> | <strong>Polski</strong><br>
  <a href="README.ru.md">Русский</a> | <a href="README.ko.md">한국어</a> | <a href="README.ja.md">日本語</a> | <a href="README.zh.md">简体中文</a> | <a href="README.zh-tw.md">繁體中文</a> | <a href="README.tr.md">Türkçe</a>
</p>

<div align="center">
<table>
  <tr>
    <td><a href="#instalacja"><strong>Instalacja</strong></a></td>
    <td><a href="#sterowanie"><strong>Sterowanie</strong></a></td>
    <td><a href="#funkcje"><strong>Funkcje</strong></a></td>
    <td><a href="#ustawienia-w-grze"><strong>Ustawienia w grze</strong></a></td>
    <td><a href="#build-from-source"><strong>Kompilacja ze źródeł</strong></a></td>
    <td><a href="#podziękowania"><strong>Podziękowania</strong></a></td>
  </tr>
</table>
</div>

## Instalacja

Wymaga systemu Windows 10 lub 11 x64, obsługiwanej wersji gry `1.0.2.1` oraz [VISE](https://github.com/letilav0/VISE) `v1.2.0+` (ABI 1.10 lub nowsze).

1. Pobierz `NativeTransmission-vX.Y.Z.zip` ze strony [Releases](https://github.com/0xAuro/NativeTransmission/releases).
2. Wypakuj `NativeTransmission.asi` i `NativeTransmission.ini` do folderu `plugins/`.
3. *Opcjonalnie:* zainstaluj [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) w folderze `mods/`, aby uzyskać realistyczne nastawy dla poszczególnych pojazdów i rozszerzoną fizykę jazdy. Oba mody wykrywają się automatycznie przy starcie i wyłączają pokrywające się opcje.

## Sterowanie

Kontroler i klawiatura działają jednocześnie domyślnie. Każdy przycisk można zmienić na żywo w menu pauzy: VISE Plugins, Native Transmission, Controls.

<p align="center">
  <img src="../../assets/controls.png" alt="Tabela sterowania NativeTransmission" width="100%">
</p>

## Funkcje

### Tryby skrzyni biegów

Przełączaj między trzema trybami jazdy w dowolnym momencie.

- **Native Auto.** Pozostawia domyślną skrzynię biegów gry bez zmian.
- **Real Auto.** Dodaje selektor P, R, N, D i S z pełzaniem na biegu jałowym zależnym od przełożenia, trybem Sport trzymającym zakres mocy, szybkimi zmianami, blokadą Park oraz stałymi światłami cofania.
- **Manual.** Zapewnia pełną kontrolę nad biegami z luzem między 1. biegiem a wstecznym, strzałem ze sprzęgła, podtrzymaniem obrotów, hamowaniem silnikiem na kołach napędzanych oraz zakresem i półbiegami (splitter) w ciężarówkach z hamulcem silnikowym Jake.

Podpowiedzi dialogowe z NPC mają priorytet nad współdzielonymi klawiszami zmiany biegów, dzięki czemu nie zredukujesz biegu podczas witania lub prowokowania przechodniów. Automatyczne przełączanie przy telefonie zmienia tryb z Manual na Native Auto na czas rozmowy i wraca do Manual po rozłączeniu.

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/park-gear.jpg" alt="Real Auto PRNDS i pozycja Park" width="100%"><br>
      <sub><b>Real Auto i Park.</b> Pełzanie na biegu jałowym, tryb Sport i stałe światła cofania.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/idle-creep-brake.jpg" alt="Pełzanie na biegu jałowym i światła stop" width="100%"><br>
      <sub><b>Manual i pełzanie.</b> Luz między 1. biegiem a wstecznym, punkt brania sprzęgła i staczanie się pod górę.</sub>
    </td>
  </tr>
</table>
</div>

---

### Nagrzewanie i zanik hamulców

Temperatura hamulców zależy od rzeczywistej masy pojazdu, prędkości, siły hamowania, temperatury otoczenia, deszczu i wody z mokrej nawierzchni. Pojemności cieplne, emisyjność i granice zaniku (fadingu) opierają się na [danych Brembo dla tarcz węglowo-ceramicznych i żeliwnych](https://www.brembo.com/en/motorsport/50motorsport/innovation-carbon-ceramic-disc). Przednie i tylne tarcze nagrzewają się w różnym tempie w zależności od rozkładu siły hamowania AWD, RWD lub FWD danego auta. Mocne hamowanie rozgrzewa tarcze do czerwoności, uruchamia pulsowanie lewego spustu, zapala ikonę przegrzania w HUD i osłabia hamowanie, dopóki przepływ powietrza ich nie schłodzi.

#### Rozkład hamowania i profile tarcz

Wybierz profil tarcz w zakładce Assists (Native Auto pozostaje bez zmian):

- **Węglowo-ceramiczne.** Wysoka pojemność cieplna i najszybsze chłodzenie. Zanik zaczyna się przy 780°C / 1436°F i zachowuje minimum 75% siły hamowania.
- **Żeliwne (drogowe).** Zrównoważony zestaw na ulicę i tor. Zanik zaczyna się przy 500°C / 932°F i zachowuje minimum 50% siły hamowania.
- **Silne kumulowanie ciepła.** Cienki profil tarcz, który szybko się grzeje i najdłużej trzyma temperaturę. Zanik zaczyna się przy 380°C / 716°F i spada do 30% siły hamowania.

<div align="center">

| Napęd | Udział przodu | Udział tyłu | Masa tylnych tarcz |
| :--- | :---: | :---: | :---: |
| AWD | 63% | 37% | 65% przednich |
| RWD | 66% | 34% | 65% przednich |
| FWD | 70% | 30% | 62% przednich |
| Motocykl | 78% | 22% | 50% przednich |
| Ciężka ciężarówka (6–8 kół) | 45% | 55% | 85% przednich |

</div>

#### Pogoda i chłodzenie zależne od temperatury powietrza

Mod odczytuje temperaturę powietrza na żywo z gry, więc pora dnia, pogoda, wysokość lub mody ze śniegiem płynnie zmieniają tempo chłodzenia. Podczas jazdy chłodzenie wodą korzysta z najsilniejszego źródła wilgoci: lekkiego deszczu, kałuż lub ulewy. Bonus ten nakłada się na wpływ temperatury powietrza. W poniższej tabeli `>=` oznacza wartość większą lub równą, a `<=` mniejszą lub równą.

<div align="center">

| Warunki | Węglowo-ceramiczne | Żeliwne (drogowe) | Silne kumulowanie |
| :--- | :---: | :---: | :---: |
| Gorące powietrze (>= 38°C / >= 100°F), sucho | 0.95x | 0.95x | 0.95x |
| Normalne powietrze (20°C do 30°C / 68°F do 86°F), sucho | 1.00x | 1.00x | 1.00x |
| Zimne powietrze (<= 10°C / <= 50°F), sucho | 1.05x do 1.09x | 1.05x do 1.09x | 1.05x do 1.09x |
| Lekki deszcz (łączy się z temperaturą powietrza) | +8% | +6% | +4% |
| Kałuże podczas jazdy (łączy się z temperaturą powietrza) | +11% | +8% | +6% |
| Ulewny deszcz (łączy się z temperaturą powietrza) | +15% | +12% | +8% |
| Płytki strumień lub zalana droga (pogodnie lub deszcz) | do 2.50x | do 2.50x | do 2.50x |
| Przykład: zimne powietrze (5°C / 41°F) i ulewa | 1.23x | 1.20x | 1.16x |

</div>

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-front.jpg" alt="Przednie tarcze rozgrzane do czerwoności jako pierwsze z ikoną BRK FADE na HUD" width="100%"><br>
      <sub><b>Pierwsze mocne hamowanie.</b> Przednie tarcze rozgrzewają się jako pierwsze, podczas gdy tylne pozostają chłodne.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-track.jpg" alt="Przednie i tylne tarcze rozgrzane po dłuższej jeździe torowej" width="100%"><br>
      <sub><b>Dłuższa jazda na torze.</b> Tylne tarcze doganiają temperaturę w zależności od pojazdu, gdy pojawia się zanik.</sub>
    </td>
  </tr>
</table>
</div>

---

### Dynamika wydechu i pogłos w tunelach

Strzały z wydechu, bulgotanie i płomienie przechodzą przez kanał audio silnika pojazdu, dzięki czemu tunele, wiadukty i wąskie ulice dodają prawdziwy pogłos przestrzenny zamiast płaskiego dźwięku z zewnątrz. Dziesięć razy na sekundę raycasty mierzą pobliskie stropy i ściany, skalując pogłos, uderzenie i głębię basu według płynnej krzywej nieliniowej. Ciche trzaski pozostają suche, średnie strzały otwierają się miękko, a pełne wystrzały uderzają najmocniej.

- **Strzały i bulgot przy odpuszczaniu gazu.** Ustaw liczbę serii, odstępy, minimalne obroty oraz dodatkowe płomienie i dym.
- **Klapy i głośność wydechu.** Otwieraj klapy w trybie Sport lub Manual dla +3.5 dB i reguluj ciągłą głośność wydechu do +8.0 dB.

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-tunnel.jpg" alt="Płomienie z wydechu i strzał w tunelu z pogłosem przestrzennym" width="100%"><br>
      <sub><b>Strzał z wydechu w tunelu.</b> Strzały, trzaski i płomienie odbijają się echem w tunelach i przejazdach.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-reverb-diagram.jpg" alt="Schemat akustyki tunelu pokazujący trasowanie kanałem silnika z dźwiękiem bezpośrednim, wczesnymi odbiciami i pogłosem" width="100%"><br>
      <sub><b>Trasowanie kanałem audio silnika.</b> Wystrzały dziedziczą prawdziwe odbicia od ścian i przestrzenny zanik pogłosu.</sub>
    </td>
  </tr>
</table>
</div>

#### Presety akustyczne wydechu

Wybierz preset w zakładce Exhaust, aby przeskalować poniższą krzywą:

- **Subtelny (0.55x).** Delikatne odbicie w tunelu i lekkie obniżenie basu dla brzmienia zbliżonego do serii.
- **Realistyczny (1.00x).** Zrównoważony pogłos przestrzenny i uderzenie (wartości poniżej).
- **Głośny (1.35x).** Mocne echo w tunelu i głębsze uderzenie basu, ograniczone do +24 dB i -380 centów.

<div align="center">

| Otoczenie | Zabudowa | Bezpośredni / Odbicie | Wysyłka pogłosu | Obniżenie basu |
| :--- | :---: | :---: | :---: | :---: |
| Otwarta droga | 0.00 | 0 dB / 0 dB | 1.0x | 0 centów |
| Jedna ściana | 0.20 | +0.8 dB / +6.8 dB | 2.4x | -60 centów |
| Wąska ulica | 0.40 | +1.6 dB / +9.6 dB | 3.8x | -120 centów |
| Wiadukt | 0.70 | +2.8 dB / +13.8 dB | 5.9x | -210 centów |
| Tunel lub garaż | 1.00 | +4.0 dB / +18.0 dB | 8.0x | -300 centów |

</div>

---

### Zużycie silnika

Normalna jazda i zmiany biegów w górę nie powodują żadnego zużycia, a każda zmiana biegu zeruje licznik. W trybie Manual długotrwałe katowanie obniża kondycję silnika aż do dymu spod maski, zatrzymując się na progu 10%, więc auto nigdy nie wybuchnie losowo. Zużycie jest opcjonalne i skalowane od 0.1x do 5.0x w zakładce Assists.

<p align="center">
  <img src="../../assets/engine-wear.jpg" alt="Dymiący silnik w świetle dziennym po długim trzymaniu na odcince z ENG 69% w Engine and Climate Sensors" width="100%"><br>
  <sub><b>Zużycie silnika od katowania.</b> Długie trzymanie na odcince i błędne redukcje obniżają sprawność silnika aż do pojawienia się dymu.</sub>
</p>

#### Czynniki zużycia (przy skali 1.0x)

<div align="center">

| Czynnik | Margines | Zużycie | Uwagi |
| :--- | :---: | :---: | :--- |
| Normalna jazda i zmiany biegów | Nie dotyczy | 0% | Zeruje się przy każdej zmianie; najwyższy bieg wyłączony |
| Trzymanie na odcince | 3.5 s | 0.8% / s | Rośnie do 1.6x przez 10 s; Soft 0.55x, Hard 1.15x |
| Gazowanie na luzie lub sprzęgle | 2.5 s | 0.92% / s | Rośnie do 1.6x przez 10 s |
| Mechaniczne przekręcenie (> 122%) | 0.5 s | 1.2% do 2.4% / s | Skaluje się z nadmiarem obrotów |
| Redukcja z przekręceniem | Brak | 0.25% do 1.5% | Odrzucona redukcja dodaje 0.2% zgrzytu |
| Wbicie wstecznego w ruchu (> 5 mph) | Brak | 0.3% do 1.8% | Skaluje się z prędkością jazdy do przodu |
| Gorący płyn chłodniczy (> 105°C / 221°F) | Brak | 1.0x do 1.5x | Mnoży zużycie na odcince do 130°C / 266°F |

</div>

---

### Osiągi i asysty jazdy

- **Launch control i palenie gumy.** Wybierz procedurę startu Classic, Sport lub Aggressive z budowaniem doładowania turbo, a także palenie gumy w miejscu na dwa pedały lub z line-lockiem.
- **ABS, TCS, ESC i PSP na każde koło.** Wybierz poziom interwencji Sport lub Pełny z kontrolą hamowania w zakręcie, ochroną przed uślizgiem pod gazem i ikonami statusu na żywo w HUD.
- **Haptyka spustów kontrolera.** Czuj impulsy zmiany biegu przy odcince dopasowane do auta i biegu oraz trzy wzory wibracji lewego spustu przy zaniku hamulców.
- **Współpraca z DriveLab.** Gdy [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) jest zainstalowany razem z NativeTransmission, pokrywające się opcje takie jak temperatura opon, skrętna tylna oś i asystent driftu ukrywają się automatycznie, oddając sterowanie DriveLab.

---

### HUD i telemetria

Wybierz spośród 10 stylów zegarów, które na żywo zmieniają wygląd głównego obrotomierza oraz wszystkich kart telemetrii. Możesz zmieniać kolory akcentu, wskazówki i tekstu, wybierać spośród 5 czcionek, przełączać ikony statusu (`ABS`, `TCS`, `ESC`, `PSP`, `LC READY`, `BRK FADE`) i podglądać zmiany na żywo w menu pauzy.

<p align="center">
  <img src="../../assets/hud-designs.png" alt="10 stylów HUD w NativeTransmission" width="100%">
</p>

Włącz dowolne z 8 skalowalnych i przesuwanych widżetów telemetrii: diody zmiany biegów, paski pedałów, doładowanie turbo, wskaźnik paliwa, czujniki silnika i klimatu, kąt i stoper driftu, wskaźnik przeciążeń G oraz stopery drag dla 0–60, 0–100 i ćwierć mili. Wskaźnik turbo znika automatycznie w autach wolnossących i elektrycznych. Czujniki silnika i klimatu pokazują moc na żywo w HP i lb-ft lub BHP i Nm, temperaturę płynu i tarcz hamulcowych, stan silnika, poślizg opon, napięcie akumulatora i temperaturę zewnętrzną.

<p align="center">
  <img src="../../assets/hud-full-telemetry.jpg" alt="Pełny układ HUD z telemetrią" width="100%">
</p>

> [!TIP]
> Autorzy własnych HUD-ów mogą odczytywać bieg, obroty, temperatury hamulców i flagi asyst bezpośrednio przez `NativeTransmission_GetTelemetryV1`. Zobacz [docs/TELEMETRY_API.md](../../docs/TELEMETRY_API.md).

## Ustawienia w grze

Wszystkie opcje mieszczą się w 7 zakładkach menu pauzy w sekcji VISE Plugins, Native Transmission. Zmiany działają natychmiast i zapisują się w `NativeTransmission.ini`.

| Zakładka | Opcje |
| --- | --- |
| Transmission | Tryb jazdy, bieg startowy, pełzanie na jałowym, tryb Sport, punkt brania i strzał sprzęgła, hamowanie silnikiem, zakres i splitter dla ciężarówek |
| Performance | Launch control i doładowanie turbo, line-lock i palenie gumy, ogranicznik obrotów, tonacja dźwięku na luzie, haptyka odcinki |
| Exhaust | Strzały z wydechu, bulgot przy odpuszczaniu gazu, płomienie i dym, otwieranie i zamykanie klap, głośność silnika i wydechu |
| Assists | Profile nagrzewania i zaniku hamulców, wibracje spustu, ABS na koło, Sport/Pełny TCS i ESC, zużycie silnika, gaśnięcie, auto-sprzęgło, przełączanie przy telefonie |
| HUD and Gauges | 10 stylów HUD, kolory akcentu, wskazówki i tekstu, czcionka HUD, pasek statusu, jednostki prędkości, temperatury i mocy (imperialne lub metryczne), widżety telemetrii |
| HUD Layout | Skala i pozycja X/Y na żywo dla głównego zegara, prędkościomierza, diod zmiany biegu, pedałów, ikon statusu i bloku telemetrii |
| Controls | Przypisywanie przycisków pada i klawiatury na żywo, skrót zmiany trybu bez odrywania rąk oraz reset pojedynczych ustawień |

> [!NOTE]
> Plik `NativeTransmission.ini` można też edytować ręcznie w trakcie działania gry; wszystkie klucze znajdziesz w [NativeTransmission.ini.example](../../NativeTransmission.ini.example). Logi trafiają do `vise.log` pod tagiem `[NativeTransmission]`.

## Wydania

Pełną historię zmian znajdziesz w [CHANGELOG.md](../../CHANGELOG.md).

<a id="build-from-source"></a>
## Kompilacja ze źródeł ![Static Badge](https://img.shields.io/badge/Devs-o?color=purple)

Wymaga Visual Studio 2022 lub nowszego (MSVC C++20) oraz CMake 3.24 lub nowszego:

```powershell
git clone https://github.com/0xAuro/NativeTransmission.git
cd NativeTransmission
cmake -B build -A x64 -DMT_BUILD_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Skopiuj `build\Release\NativeTransmission.asi` oraz `NativeTransmission.ini.example` (po zmianie nazwy na `NativeTransmission.ini`) do `plugins/`.

## Podziękowania

NativeTransmission opiera się na poniższych projektach:

- Rozwój i utrzymanie NativeTransmission: [@0xAuro](https://github.com/0xAuro).
- [Kerosene](https://github.com/ACDevkit/Kerosene) autorstwa ACDevkit (MIT). Dostęp do układu napędowego i ECS, hooki mid-function dla telemetrii, audio i hamowania poszczególnych kół, launch control, bulgot wydechu, badania nad płomieniami i dymem, odczyt turbo i czujników oraz pomysły na skrzynie ciężarówek (z podziękowaniem dla VIper Manual Transmission za wcześniejsze badania napędu).
- [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) autorstwa współtwórców DriveLab (MIT). Hook ciągłego miksera głośności wydechu i silnika, TCS na każde koło, Look-Ahead Drift Assist, nagrzewanie opon, skrętna tylna oś oraz haptyka spustów dla przyczepności, TCS i ABS.
- [Eq-Transmission-control](https://github.com/MonolithBI/Eq-Transmission-control) autorstwa MonolithBI (GPL-3.0-or-later). Układ samodzielnej wtyczki C++ dla VISE, hooki SDL3 i klawiatury, podpowiedź menu kamery oraz obrotomierz HUD w ImGui.
- [Manual-6](https://github.com/jackonick/Manual-6) autorstwa jackonick (GPL-3.0-or-later). Pierwotna logika skrzyni manualnej, badania RVA i offsetów gry oraz wygląd tarczy `larp-gauge`.
- Ikony przycisków z [Kenney Input Prompts](https://kenney.nl/assets/input-prompts) (CC0 1.0 Public Domain), zaadaptowane przez [@thyaguster](https://github.com/thyaguster) (MIT).

Pełna lista zależności znajduje się w [CREDITS.md](../../CREDITS.md).

## Licencja

GPL-3.0-or-later. Projekt nie jest powiązany z właścicielem praw do gry. Repozytorium nie zawiera żadnych plików gry, zasobów, zapisów ani zastrzeżonych binariów SDK. Zobacz [LICENSE](../../LICENSE).
