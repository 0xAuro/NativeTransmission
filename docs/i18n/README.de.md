<p align="center">
  <img src="https://raw.githubusercontent.com/0xAuro/NativeTransmission/refs/heads/main/assets/icon.jpg" alt="NativeTransmission Logo" width="100">
</p>

<h1 align="center">NativeTransmission</h1>

<p align="center">
  Eigenständiges <a href="https://github.com/letilav0/VISE">VISE</a>-Plugin für manuelles Schalten und echte Automatik (PRNDS), dynamische Bremswärme und Bremsfading, Tunnel-Auspuffhall, Motorverschleiß, Fahrhilfen und 10 HUD-Designs. Jede Option lässt sich direkt im Pausenmenü live anpassen.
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
  <a href="../../README.md">English</a> | <a href="README.fr.md">Français</a> | <strong>Deutsch</strong> | <a href="README.it.md">Italiano</a> | <a href="README.es.md">Español</a> | <a href="README.pt.md">Português</a> | <a href="README.pl.md">Polski</a><br>
  <a href="README.ru.md">Русский</a> | <a href="README.ko.md">한국어</a> | <a href="README.ja.md">日本語</a> | <a href="README.zh.md">简体中文</a> | <a href="README.zh-tw.md">繁體中文</a> | <a href="README.tr.md">Türkçe</a>
</p>

<div align="center">
<table>
  <tr>
    <td><a href="#installation"><strong>Installation</strong></a></td>
    <td><a href="#steuerung"><strong>Steuerung</strong></a></td>
    <td><a href="#funktionen"><strong>Funktionen</strong></a></td>
    <td><a href="#einstellungen-im-spiel"><strong>Einstellungen im Spiel</strong></a></td>
    <td><a href="#build-from-source"><strong>Aus dem Quellcode kompilieren</strong></a></td>
    <td><a href="#danksagung"><strong>Danksagung</strong></a></td>
  </tr>
</table>
</div>

## Installation

Erfordert Windows 10 oder 11 x64, die unterstützte Spielversion `1.0.2.1` sowie [VISE](https://github.com/letilav0/VISE) `v1.2.0+` (ABI 1.10 oder neuer).

1. Lade `NativeTransmission-vX.Y.Z.zip` unter [Releases](https://github.com/0xAuro/NativeTransmission/releases) herunter.
2. Entpacke `NativeTransmission.asi` und `NativeTransmission.ini` in deinen Ordner `plugins/`.
3. *Optional:* Installiere [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) in deinen Ordner `mods/` für fahrzeugspezifische Real-World-Setups und zusätzliche Fahrphysik. Beide Mods erkennen sich beim Start automatisch und deaktivieren sich überschneidende Optionen.

## Steuerung

Gamepad und Tastatur funktionieren standardmäßig gleichzeitig. Jede Taste lässt sich live im Pausenmenü unter VISE Plugins, Native Transmission, Controls neu belegen.

<p align="center">
  <img src="../../assets/controls.png" alt="NativeTransmission Steuerungstabelle" width="100%">
</p>

## Funktionen

### Getriebemodi

Wechsle jederzeit zwischen drei Fahrmodi.

- **Native Auto.** Lässt das Standardgetriebe des Spiels unverändert.
- **Real Auto.** Fügt eine P-, R-, N-, D- und S-Wählstufe hinzu, inklusive übersetzungsabhängigem Standgas-Kriechen, Sport-Modus im Leistungsband, Schnellschalten, Parksperre und dauerhaft leuchtenden Rückfahrscheinwerfern.
- **Manuell.** Bietet volle Gangwahl mit Leerlauf zwischen dem 1. Gang und Rückwärtsgang, Kupplungsschnalzen, Drehzahlerhalt, Motorbremse an den angetriebenen Rädern sowie Gruppen- und Split-Schaltung mit Motorbremse (Jake Brake) für schwere Lkw.

NPC-Dialogeingaben haben Vorrang vor gemeinsam genutzten Schalttasten, damit du beim Grüßen oder Provozieren nicht versehentlich herunterschaltest. Die automatische Telefon-Umschaltung wechselt bei Anrufen von Manuell auf Native Auto und schaltet nach dem Auflegen wieder auf Manuell zurück.

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/park-gear.jpg" alt="Real Auto PRNDS und Parkstufe" width="100%"><br>
      <sub><b>Real Auto und Park.</b> Standgas-Kriechen, Sport-Modus und dauerhafte Rückfahrlichter.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/idle-creep-brake.jpg" alt="Standgas-Kriechen und Bremslichter" width="100%"><br>
      <sub><b>Manuell und Kriechen.</b> Leerlauf zwischen 1. Gang und Rückwärtsgang, Kupplungsschleifpunkt und Zurückrollen am Berg.</sub>
    </td>
  </tr>
</table>
</div>

---

### Bremswärme und Bremsfading

Die Bremstemperatur skaliert mit Fahrzeugmasse, Geschwindigkeit, Bremsdruck, Außentemperatur, Regen und Gischt auf nasser Fahrbahn. Wärmekapazität, Emissionsgrad und Fading-Grenzen orientieren sich an den [Brembo-Daten zu Carbon-Keramik- vs. Grauguss-Bremsscheiben](https://www.brembo.com/en/motorsport/50motorsport/innovation-carbon-ceramic-disc). Vordere und hintere Bremsscheiben erwärmen sich je nach aktiver AWD-, RWD- oder FWD-Bremsbalance unterschiedlich schnell. Starkes Bremsen bringt die Scheiben zum Glühen, lässt den linken Trigger pulsieren, aktiviert die HUD-Hitzeanzeige und verringert die Bremsleistung, bis der Fahrtwind sie wieder abkühlt.

#### Bremsbalance nach Antrieb und Scheibenprofile

Wähle ein Scheibenprofil im Reiter Assists (Native Auto bleibt unverändert):

- **Carbon-Keramik.** Hohe Wärmekapazität und schnellste Abkühlung. Fading beginnt ab 780°C / 1436°F und hält mindestens 75% Bremsleistung.
- **Grauguss (Straße).** Ausgewogener Straßen- und Rennstrecken-Kompromiss. Fading beginnt ab 500°C / 932°F und hält mindestens 50% Bremsleistung.
- **Starke Hitzestauung.** Dünnes Scheibenprofil, das schnell heiß wird und die Hitze am längsten speichert. Fading beginnt ab 380°C / 716°F und fällt bis auf 30% Bremsleistung ab.

<div align="center">

| Antriebsart | Bremsanteil vorn | Bremsanteil hinten | Hintere Scheibenmasse |
| :--- | :---: | :---: | :---: |
| AWD | 63% | 37% | 65% von vorn |
| RWD | 66% | 34% | 65% von vorn |
| FWD | 70% | 30% | 62% von vorn |
| Motorrad | 78% | 22% | 50% von vorn |
| Schwerer Lkw (6 bis 8 Räder) | 45% | 55% | 85% von vorn |

</div>

#### Wetter- und Umgebungstemperatur-Abkühlung

Die Mod liest die Außentemperatur live aus dem Spiel aus, sodass Tageszeit, Wetterwechsel, Höhenlage oder Schnee-Mods die konvektive Kühlung kontinuierlich anpassen. Bei Fahrt nutzt die Nasskühlung die jeweils stärkste Feuchtigkeitsquelle: leichter Regen, Pfützen oder Starkregen. Dieser Nassbonus wirkt zusätzlich zur Lufttemperatur-Kühlrate. In der folgenden Tabelle bedeutet `>=` größer oder gleich und `<=` kleiner oder gleich.

<div align="center">

| Bedingung | Carbon-Keramik | Grauguss (Straße) | Starke Hitzestauung |
| :--- | :---: | :---: | :---: |
| Heiße Luft (>= 38°C / >= 100°F), trocken | 0.95x | 0.95x | 0.95x |
| Normale Luft (20°C bis 30°C / 68°F bis 86°F), trocken | 1.00x | 1.00x | 1.00x |
| Kalte Luft (<= 10°C / <= 50°F), trocken | 1.05x bis 1.09x | 1.05x bis 1.09x | 1.05x bis 1.09x |
| Leichter Regen (zusätzlich zur Lufttemperatur) | +8% | +6% | +4% |
| Nasse Pfützen bei Fahrt (zusätzlich zur Lufttemperatur) | +11% | +8% | +6% |
| Starkregen (zusätzlich zur Lufttemperatur) | +15% | +12% | +8% |
| Flacher Bach oder überflutete Straße (trocken oder Regen) | bis zu 2.50x | bis zu 2.50x | bis zu 2.50x |
| Beispiel: kalte Luft (5°C / 41°F) und Starkregen | 1.23x | 1.20x | 1.16x |

</div>

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-front.jpg" alt="Vordere Bremsscheiben glühen zuerst mit HUD-Anzeige BRK FADE" width="100%"><br>
      <sub><b>Erstes starkes Bremsen.</b> Die vorderen Scheiben glühen zuerst auf, während die hinteren kühl bleiben.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-track.jpg" alt="Vordere und hintere Bremsscheiben glühen nach längerer Rennstreckenfahrt" width="100%"><br>
      <sub><b>Längere Rennbelastung.</b> Die hinteren Scheiben ziehen je nach Fahrzeug nach, während das Fading einsetzt.</sub>
    </td>
  </tr>
</table>
</div>

---

### Auspuffdynamik und Tunnelhall

Auspuffknallen, Schubblubbern und Fehlzündungen laufen über den Motorkanal des Fahrzeugs, sodass Tunnel, Unterführungen und enge Straßen echten Raumhall statt flacher externer Sounds erzeugen. Zehnmal pro Sekunde messen Raycasts nahe Decken und Wände und steuern Hall, Druck und Tiefbass-Absenkung über eine weiche, nichtlineare Kurve. Leises Knistern bleibt trocken, mittlere Pops öffnen sich geschmeidig und volle Fehlzündungen knallen am kräftigsten.

- **Knallen und Schubblubbern.** Stelle Anzahl der Salven, Timing, Mindestdrehzahl sowie zusätzliche Flammen oder Rauch ein.
- **Auspuffklappen und Lautstärke.** Öffne die Klappen im Sport- oder Manuell-Modus für +3.5 dB und passe die kontinuierliche Auspufflautstärke um bis zu +8.0 dB an.

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-tunnel.jpg" alt="Auspuffflammen und Fehlzündung im Tunnel mit Raumhall" width="100%"><br>
      <sub><b>Fehlzündung im Tunnel.</b> Pops, Knallen und Flammen hallen authentisch durch Tunnel und Unterführungen.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-reverb-diagram.jpg" alt="Diagramm zur Tunnelakustik mit Routing über den Motorkanal, Direktschall, Erstreflexionen und Hallfahne" width="100%"><br>
      <sub><b>Routing über den Motorkanal.</b> Fehlzündungen erhalten echte Wandreflexionen und räumlichen Nachhall statt flach abgespielt zu werden.</sub>
    </td>
  </tr>
</table>
</div>

#### Akustik-Voreinstellungen und Raumantwort

Wähle im Reiter Exhaust eine Akustik-Voreinstellung, um die folgende Kurve zu skalieren:

- **Dezent (0.55x).** Leichter Tunnelhall und moderate Bassabsenkung für einen seriennäheren Klang.
- **Realistisch (1.00x).** Ausgewogener Raumhall und Druck (Werte siehe Tabelle).
- **Laut (1.35x).** Kräftiges Tunnelecho und satterer Tiefbass, begrenzt auf +24 dB und -380 Cents.

<div align="center">

| Umgebung | Umschließung | Direkt / Reflexion | Hall-Anteil | Bassabsenkung |
| :--- | :---: | :---: | :---: | :---: |
| Freie Straße | 0.00 | 0 dB / 0 dB | 1.0x | 0 Cents |
| Einzelne Wand | 0.20 | +0.8 dB / +6.8 dB | 2.4x | -60 Cents |
| Enge Straße | 0.40 | +1.6 dB / +9.6 dB | 3.8x | -120 Cents |
| Unterführung | 0.70 | +2.8 dB / +13.8 dB | 5.9x | -210 Cents |
| Tunnel oder Garage | 1.00 | +4.0 dB / +18.0 dB | 8.0x | -300 Cents |

</div>

---

### Motorverschleiß

Normales Fahren und Hochschalten verursachen keinen Verschleiß, und jeder Gangwechsel setzt den Verschleißtimer zurück. Im Manuell-Modus senkt anhaltende Überlastung den Motorzustand, bis es unter der Haube raucht, stoppt aber bei mindestens 10%, damit das Fahrzeug nie zufällig explodiert. Der Verschleiß ist optional und lässt sich im Reiter Assists von 0.1x bis 5.0x skalieren.

<p align="center">
  <img src="../../assets/engine-wear.jpg" alt="Rauchender Motor bei Tageslicht nach anhaltendem Begrenzer-Fahren mit ENG 69% in Engine and Climate Sensors" width="100%"><br>
  <sub><b>Motorverschleiß durch Fehlbedienung.</b> Anhaltendes Begrenzerfahren und Verschalten senken die Motorhaltbarkeit bis zur Rauchentwicklung.</sub>
</p>

#### Verschleißauslöser (bei Skalierung 1.0x)

<div align="center">

| Auslöser | Schonfrist | Verschleiß | Hinweise |
| :--- | :---: | :---: | :--- |
| Normales Fahren und Schalten | — | 0% | Wird bei jedem Gangwechsel zurückgesetzt; höchster Gang ausgenommen |
| Halten am Begrenzer | 3.5 s | 0.8% / s | Steigt über 10 s auf 1.6x; Soft 0.55x, Hard 1.15x |
| Gasstöße im Leerlauf oder ausgekuppelt | 2.5 s | 0.92% / s | Steigt über 10 s auf 1.6x |
| Mechanisches Überdrehen (> 122%) | 0.5 s | 1.2% bis 2.4% / s | Skaliert mit der Überdrehzahl |
| Überdreh-Herunterschalten | Keine | 0.25% bis 1.5% | Abgelehntes Herunterschalten verursacht 0.2% Kratzen |
| Rückwärtsgang während der Fahrt (> 5 mph) | Keine | 0.3% bis 1.8% | Skaliert mit der Vorwärtsgeschwindigkeit |
| Heißes Kühlmittel (> 105°C / 221°F) | Keine | 1.0x bis 1.5x | Multipliziert Begrenzer-Verschleiß bis 130°C / 266°F |

</div>

---

### Performance und Fahrhilfen

- **Launch Control und Burnouts.** Wähle zwischen Classic, Sport und Aggressive Launch Control mit Turboladedruckaufbau sowie Zweipedal- oder Line-Lock-Burnouts im Stand.
- **Radselektives ABS, TCS, ESC und PSP.** Wähle Sport- oder Voll-Eingriff mit Kurvenbremskontrolle, Übersteuer-Schutz und Live-Statusanzeigen im HUD.
- **Trigger-Haptik am Controller.** Spüre drehzahlabhängige Schaltimpulse je Fahrzeug und Gang sowie drei wählbare Vibrationsmuster am linken Trigger bei Bremsfading.
- **Zusammenarbeit mit DriveLab.** Ist [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) parallel zu NativeTransmission installiert, werden doppelte Optionen wie Reifenwärme, Hinterachslenkung und Drift-Assistent automatisch ausgeblendet, sodass DriveLab sie übernimmt.

---

### HUD und Telemetrie

Wähle aus 10 Instrumenten-Designs, die sowohl den Hauptdrehzahlmesser als auch alle Telemetriekarten in Echtzeit gestalten. Akzent-, Zeiger- und Textfarben lassen sich anpassen, 5 Schriftarten stehen zur Wahl, Status-Badges (`ABS`, `TCS`, `ESC`, `PSP`, `LC READY`, `BRK FADE`) können ein- oder ausgeblendet werden, und alle Änderungen sind live im Pausenmenü sichtbar.

<p align="center">
  <img src="../../assets/hud-designs.png" alt="Die 10 HUD-Designs von NativeTransmission" width="100%">
</p>

Aktiviere beliebig viele der 8 skalier- und verschiebbaren Telemetrie-Widgets: Schaltblitz-LEDs, Pedalbalken, Turboladedruck, Tankanzeige, Motor- und Klimasensoren, Driftwinkel und -timer, G-Kräfte-Anzeige sowie Drag-Timer für 0–60, 0–100 und Viertelmeile. Die Ladedruckanzeige blendet sich bei Saug- und Elektrofahrzeugen automatisch aus. Die Motor- und Klimasensoren zeigen Live-Leistung in HP und lb-ft oder BHP und Nm, Kühlmittel- und Bremsscheibentemperaturen, Motorzustand, Reifenschlupf, Batteriespannung und Außentemperatur.

<p align="center">
  <img src="../../assets/hud-full-telemetry.jpg" alt="Vollständiges Telemetrie-HUD-Layout" width="100%">
</p>

> [!TIP]
> Entwickler eigener HUDs können Gang, Drehzahl, Bremstemperaturen und Assistenz-Bitflags direkt über `NativeTransmission_GetTelemetryV1` auslesen. Siehe [docs/TELEMETRY_API.md](../../docs/TELEMETRY_API.md).

## Einstellungen im Spiel

Alle Optionen befinden sich in 7 Reitern im Pausenmenü unter VISE Plugins, Native Transmission. Änderungen wirken sofort und werden in `NativeTransmission.ini` gespeichert.

| Reiter | Optionen |
| --- | --- |
| Transmission | Fahrmodus, Startgang, Standgas-Kriechen, Sport-Modus, Kupplungsschleifpunkt und -schnalzen, Motorbremse, Lkw-Gruppe und Splitter |
| Performance | Launch Control und Turbodruckaufbau, Line-Lock und Burnouts im Stand, Drehzahlbegrenzer, Leerlauf-Tonhöhe, Begrenzer-Haptik |
| Exhaust | Auspuffknallen, Schubblubbern, Flammen und Rauch, Auspuffklappen öffnen/schließen, Motor- und Auspufflautstärke |
| Assists | Bremswärme- und Fading-Profile, Fading-Trigger-Vibration, radselektives ABS, Sport- und Voll-TCS/ESC, Motorverschleiß, Abwürgen, Auto-Kupplung, Telefon-Umschaltung |
| HUD and Gauges | 10 HUD-Designs, Akzent-, Zeiger- und Textfarben, HUD-Schriftart, Status-Badge-Leiste, Geschwindigkeits-, Temperatur- und imperiale/metrische Leistungseinheiten, Telemetrie-Widgets |
| HUD Layout | Live-Skalierung und X/Y-Position für Hauptinstrument, Tacho, Schaltblitz, Pedale, Status-Badges und Telemetrie-Block |
| Controls | Live-Tastenbelegung für Gamepad und Tastatur, Hands-Off-Moduswechsel-Kombination und Zurücksetzen einzelner Optionen |

> [!NOTE]
> Du kannst `NativeTransmission.ini` auch während des Spiels manuell bearbeiten; alle Schlüssel stehen in [NativeTransmission.ini.example](../../NativeTransmission.ini.example). Protokolle landen in `vise.log` unter `[NativeTransmission]`.

## Versionen

Die vollständige Versionshistorie findest du in [CHANGELOG.md](../../CHANGELOG.md).

<a id="build-from-source"></a>
## Aus dem Quellcode kompilieren ![Static Badge](https://img.shields.io/badge/Devs-o?color=purple)

Erfordert Visual Studio 2022 oder neuer (MSVC C++20) und CMake 3.24 oder neuer:

```powershell
git clone https://github.com/0xAuro/NativeTransmission.git
cd NativeTransmission
cmake -B build -A x64 -DMT_BUILD_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Kopiere `build\Release\NativeTransmission.asi` und `NativeTransmission.ini.example` (umbenannt in `NativeTransmission.ini`) in `plugins/`.

## Danksagung

NativeTransmission baut auf diesen Projekten auf:

- Entwicklung und Pflege von NativeTransmission durch [@0xAuro](https://github.com/0xAuro).
- [Kerosene](https://github.com/ACDevkit/Kerosene) von ACDevkit (MIT). Antriebsstrang- und ECS-Zugriffe, Mid-Function-Telemetrie-, Audio- und radselektive Brems-Hooks, Launch Control, Schubblubbern, Forschung zu Auspuffflammen und Rauch, Turbo- und Sensor-Auslesung sowie Ideen für schwere Lkw-Getriebe (mit Dank an VIper Manual Transmission für Vorarbeiten am Antriebsstrang).
- [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) von den DriveLab-Mitwirkenden (MIT). Kontinuierlicher Mixer-Hook für Auspuff- und Motorlautstärke, radselektives TCS, Look-Ahead Drift Assist, Reifenwärme, Hinterachslenkung sowie Impuls-Trigger-Haptik für Grip, TCS und ABS.
- [Eq-Transmission-control](https://github.com/MonolithBI/Eq-Transmission-control) von MonolithBI (GPL-3.0-or-later). Eigenständiger VISE-C++-Plugin-Aufbau, SDL3- und Tastatur-Hooks, Kameramenü-Hinweis und ImGui-Drehzahlmesser.
- [Manual-6](https://github.com/jackonick/Manual-6) von jackonick (GPL-3.0-or-later). Ursprüngliche Handschaltlogik, RVA- und Offset-Forschung sowie das `larp-gauge`-Zifferblattdesign.
- Tastensymbole aus [Kenney Input Prompts](https://kenney.nl/assets/input-prompts) (CC0 1.0 Public Domain), angepasst über [@thyaguster](https://github.com/thyaguster) (MIT).

Vollständige Abhängigkeitsangaben stehen in [CREDITS.md](../../CREDITS.md).

## Lizenz

GPL-3.0-or-later. Keine Verbindung zum Rechteinhaber des Spiels. Dieses Repository enthält keine Spieldateien, Assets, Spielstände oder proprietären SDK-Binärdateien. Siehe [LICENSE](../../LICENSE).
