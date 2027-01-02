<p align="center">
  <img src="https://raw.githubusercontent.com/0xAuro/NativeTransmission/refs/heads/main/assets/icon.jpg" alt="NativeTransmission Logo" width="100">
</p>

<h1 align="center">NativeTransmission</h1>

<p align="center">
  Plugin <a href="https://github.com/letilav0/VISE">VISE</a> autonomo che aggiunge il cambio Manuale e Automatico Reale (PRNDS), calore e fading dinamico dei freni, riverbero allo scarico nei tunnel, usura del motore, aiuti alla guida e 10 stili HUD. Ogni opzione si aggiorna in tempo reale dal menu Pausa.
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
  <a href="../../README.md">English</a> | <a href="README.fr.md">Français</a> | <a href="README.de.md">Deutsch</a> | <strong>Italiano</strong> | <a href="README.es.md">Español</a> | <a href="README.pt.md">Português</a> | <a href="README.pl.md">Polski</a><br>
  <a href="README.ru.md">Русский</a> | <a href="README.ko.md">한국어</a> | <a href="README.ja.md">日本語</a> | <a href="README.zh.md">简体中文</a> | <a href="README.zh-tw.md">繁體中文</a> | <a href="README.tr.md">Türkçe</a>
</p>

<div align="center">
<table>
  <tr>
    <td><a href="#installazione"><strong>Installazione</strong></a></td>
    <td><a href="#comandi"><strong>Comandi</strong></a></td>
    <td><a href="#funzionalità"><strong>Funzionalità</strong></a></td>
    <td><a href="#impostazioni-in-gioco"><strong>Impostazioni in gioco</strong></a></td>
    <td><a href="#build-from-source"><strong>Compilazione da sorgente</strong></a></td>
    <td><a href="#crediti"><strong>Crediti</strong></a></td>
  </tr>
</table>
</div>

## Installazione

Richiede Windows 10 o 11 x64, build supportata `1.0.2.1` e [VISE](https://github.com/letilav0/VISE) `v1.2.0+` (ABI 1.10 o successiva).

1. Scarica `NativeTransmission-vX.Y.Z.zip` da [Releases](https://github.com/0xAuro/NativeTransmission/releases).
2. Estrai `NativeTransmission.asi` e `NativeTransmission.ini` nella cartella `plugins/`.
3. *Facoltativo:* installa [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) nella cartella `mods/` per tarature realistiche per singolo veicolo e fisica di guida aggiuntiva. Le due mod si rilevano automaticamente all'avvio e disattivano le opzioni sovrapposte.

## Comandi

Controller e tastiera funzionano insieme per impostazione predefinita. Puoi riassegnare ogni tasto in tempo reale nel menu Pausa, in VISE Plugins, Native Transmission, Controls.

<p align="center">
  <img src="../../assets/controls.png" alt="Tabella dei comandi di NativeTransmission" width="100%">
</p>

## Funzionalità

### Modalità di trasmissione

Passa in qualsiasi momento tra tre modalità di guida.

- **Auto nativo.** Lascia invariato il cambio originale del gioco.
- **Auto reale.** Aggiunge il selettore P, R, N, D e S con trascinamento al minimo basato sul rapporto, modalità Sport in fascia di potenza, cambiate rapide, blocco Park e luci di retromarcia persistenti.
- **Manuale.** Offre controllo completo delle marce con la folle tra prima e retromarcia, stacco brusco della frizione, mantenimento dei giri, freno motore sulle ruote motrici e cambio con ridotte e splitter per mezzi pesanti con freno motore Jake.

I comandi di dialogo con gli NPC hanno priorità sui tasti di cambiata condivisi, così non scali marcia mentre saluti o provochi qualcuno. Il cambio automatico al telefono passa da Manuale ad Auto nativo durante le chiamate e ripristina il Manuale quando riagganci.

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/park-gear.jpg" alt="Auto reale PRNDS e posizione Park" width="100%"><br>
      <sub><b>Auto reale e Park.</b> Trascinamento al minimo, modalità Sport e luci di retromarcia persistenti.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/idle-creep-brake.jpg" alt="Trascinamento al minimo e luci di stop" width="100%"><br>
      <sub><b>Manuale e trascinamento al minimo.</b> Folle tra prima e retromarcia, punto di stacco della frizione e arretramento in salita.</sub>
    </td>
  </tr>
</table>
</div>

---

### Calore e fading dei freni

La temperatura dei freni varia in base alla massa reale del veicolo, velocità, pressione sul pedale, temperatura esterna, pioggia e spruzzi d'acqua su asfalto bagnato. Capacità termiche, emissività e soglie di fading seguono i [dati Brembo sui dischi Carbon-Ceramici vs Ghisa](https://www.brembo.com/en/motorsport/50motorsport/innovation-carbon-ceramic-disc). I dischi anteriori e posteriori si scaldano a velocità diverse in base alla ripartizione frenante AWD, RWD o FWD di ogni vettura. Frenate intense fanno diventare incandescenti i dischi, fanno pulsare il grilletto sinistro, accendono la spia di calore sull'HUD e riducono la potenza frenante finché il flusso d'aria non li raffredda.

#### Ripartizione frenante e profili dei dischi

Seleziona un profilo dischi nella scheda Assists (Auto nativo resta invariato):

- **Carbon-Ceramici.** Alta capacità termica e raffreddamento più rapido. Il fading inizia a 780°C / 1436°F e mantiene almeno il 75% della potenza frenante.
- **Ghisa (Strada).** Mescola equilibrata per strada e pista. Il fading inizia a 500°C / 932°F e mantiene almeno il 50% della potenza frenante.
- **Forte accumulo termico.** Profilo di disco sottile che si scalda in fretta e trattiene il calore più a lungo. Il fading inizia a 380°C / 716°F e scende fino al 30% della potenza frenante.

<div align="center">

| Trazione | Frenata anteriore | Frenata posteriore | Massa dischi posteriori |
| :--- | :---: | :---: | :---: |
| AWD | 63% | 37% | 65% dell'anteriore |
| RWD | 66% | 34% | 65% dell'anteriore |
| FWD | 70% | 30% | 62% dell'anteriore |
| Moto | 78% | 22% | 50% dell'anteriore |
| Camion pesante (6-8 ruote) | 45% | 55% | 85% dell'anteriore |

</div>

#### Meteo e raffreddamento per temperatura ambiente

La mod legge in tempo reale la temperatura esterna del gioco, quindi ora del giorno, meteo, altitudine o mod neve modulano di continuo il raffreddamento convettivo. In movimento, gli spruzzi usano la fonte di umidità più forte: pioggia leggera, pozzanghere o pioggia intensa. Questo bonus si somma all'effetto della temperatura dell'aria. Nella tabella sotto, `>=` indica maggiore o uguale e `<=` minore o uguale.

<div align="center">

| Condizione | Carbon-Ceramici | Ghisa (Strada) | Forte accumulo |
| :--- | :---: | :---: | :---: |
| Aria calda (>= 38°C / >= 100°F), asciutto | 0.95x | 0.95x | 0.95x |
| Aria normale (20°C - 30°C / 68°F - 86°F), asciutto | 1.00x | 1.00x | 1.00x |
| Aria fredda (<= 10°C / <= 50°F), asciutto | 1.05x - 1.09x | 1.05x - 1.09x | 1.05x - 1.09x |
| Pioggia leggera (si somma alla temperatura dell'aria) | +8% | +6% | +4% |
| Pozzanghere in movimento (si somma alla temperatura dell'aria) | +11% | +8% | +6% |
| Pioggia intensa (si somma alla temperatura dell'aria) | +15% | +12% | +8% |
| Guado basso o strada allagata (sereno o pioggia) | fino a 2.50x | fino a 2.50x | fino a 2.50x |
| Esempio: aria fredda (5°C / 41°F) e pioggia intensa | 1.23x | 1.20x | 1.16x |

</div>

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-front.jpg" alt="Dischi anteriori incandescenti per primi con spia HUD BRK FADE" width="100%"><br>
      <sub><b>Prima frenata decisa.</b> I dischi anteriori si arroventano per primi mentre i posteriori restano freschi.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-track.jpg" alt="Dischi anteriori e posteriori incandescenti dopo frenate prolungate in pista" width="100%"><br>
      <sub><b>Uso intenso in pista.</b> I dischi posteriori raggiungono la temperatura per singolo veicolo mentre subentra il fading.</sub>
    </td>
  </tr>
</table>
</div>

---

### Dinamica allo scarico e riverbero nei tunnel

Scoppiettii, botti e ritorni di fiamma passano dal canale audio motore del veicolo, così tunnel, sottopassi e vie strette aggiungono un vero riverbero spaziale invece di un suono esterno piatto. Dieci volte al secondo, i raycast misurano soffitti e pareti circostanti per scalare riverbero, impatto e profondità dei bassi su una curva morbida non lineare. I piccoli scoppiettii restano secchi, i botti medi si aprono con naturalezza e i ritorni pieni colpiscono con la massima forza.

- **Scoppiettii e borbottio in rilascio.** Configura numero di raffiche, cadenza, giri minimi e fiamme o fumo aggiuntivi.
- **Valvole e volume dello scarico.** Apri le valvole in modalità Sport o Manuale per +3.5 dB e regola il volume continuo dello scarico fino a +8.0 dB.

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-tunnel.jpg" alt="Fiamme allo scarico e ritorno in un tunnel con riverbero spaziale" width="100%"><br>
      <sub><b>Ritorno di fiamma in tunnel.</b> Scoppiettii, botti e fiamme risuonano nei tunnel e nei sottopassi.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-reverb-diagram.jpg" alt="Schema acustico in tunnel che mostra il routing sul canale audio motore con suono diretto, prime riflessioni e riverbero" width="100%"><br>
      <sub><b>Routing sul canale audio motore.</b> I ritorni ereditano riflessioni reali delle pareti e decadimento spaziale del riverbero.</sub>
    </td>
  </tr>
</table>
</div>

#### Preset acustici dello scarico

Seleziona un preset nella scheda Exhaust per scalare la curva seguente:

- **Discreto (0.55x).** Leggera riflessione in tunnel e calo dei bassi contenuto per un suono più vicino all'originale.
- **Realistico (1.00x).** Riverbero spaziale e impatto equilibrati (valori in tabella).
- **Forte (1.35x).** Eco marcato in tunnel e botti più profondi, con tetto a +24 dB e -380 cents.

<div align="center">

| Ambiente | Chiusura | Diretto / Riflessione | Mandata riverbero | Calo bassi |
| :--- | :---: | :---: | :---: | :---: |
| Strada aperta | 0.00 | 0 dB / 0 dB | 1.0x | 0 cents |
| Parete singola | 0.20 | +0.8 dB / +6.8 dB | 2.4x | -60 cents |
| Strada stretta | 0.40 | +1.6 dB / +9.6 dB | 3.8x | -120 cents |
| Sottopasso | 0.70 | +2.8 dB / +13.8 dB | 5.9x | -210 cents |
| Tunnel o garage | 1.00 | +4.0 dB / +18.0 dB | 8.0x | -300 cents |

</div>

---

### Usura del motore

La guida normale e le cambiate a salire non causano alcuna usura e ogni cambio marcia azzera il timer. In modalità Manuale, gli abusi prolungati riducono la salute del motore fino a far fumare il cofano, fermandosi al minimo del 10% così l'auto non esplode mai casualmente. L'usura è facoltativa e regolabile da 0.1x a 5.0x nella scheda Assists.

<p align="center">
  <img src="../../assets/engine-wear.jpg" alt="Motore fumante di giorno dopo abusi prolungati al limitatore con ENG 69% in Engine and Climate Sensors" width="100%"><br>
  <sub><b>Usura motore da abuso.</b> Lunghe soste al limitatore e scalate errate degradano il motore fino al fumo.</sub>
</p>

#### Cause di usura (a scala 1.0x)

<div align="center">

| Causa | Tolleranza | Usura | Note |
| :--- | :---: | :---: | :--- |
| Guida normale e cambiate | N/D | 0% | Si azzera a ogni cambiata; marcia più alta esclusa |
| Sosta al limitatore | 3.5 s | 0.8% / s | Sale a 1.6x in 10 s; Soft 0.55x, Hard 1.15x |
| Sgasate in folle o a frizione premuta | 2.5 s | 0.92% / s | Sale a 1.6x in 10 s |
| Fuorigiri meccanico (> 122%) | 0.5 s | 1.2% - 2.4% / s | Scala con l'eccesso di giri |
| Scalata in fuorigiri | Nessuna | 0.25% - 1.5% | Una scalata rifiutata aggiunge 0.2% di grattata |
| Retromarcia in movimento (> 5 mph) | Nessuna | 0.3% - 1.8% | Scala con la velocità in avanti |
| Liquido caldo (> 105°C / 221°F) | Nessuna | 1.0x - 1.5x | Moltiplica l'usura al limitatore fino a 130°C / 266°F |

</div>

---

### Prestazioni e aiuti alla guida

- **Launch control e burnout.** Scegli tra launch control Classic, Sport o Aggressive con precarica del turbo, più burnout da fermo a due pedali o con line-lock.
- **ABS, TCS, ESC e PSP per singola ruota.** Scegli l'intervento Sport o Completo con controllo frenata in curva, protezione contro il sovrasterzo di potenza e spie HUD in tempo reale.
- **Feedback aptico sui grilletti.** Senti gli avvisi di cambiata al limitatore tarati per auto e marcia, più tre pattern di vibrazione selezionabili sul grilletto sinistro per il fading dei freni.
- **Coesistenza con DriveLab.** Quando [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) è installato insieme a NativeTransmission, le opzioni sovrapposte come temperatura gomme, ruote posteriori sterzanti e drift assist si nascondono automaticamente per lasciarle gestire a DriveLab.

---

### HUD e telemetria

Scegli fra 10 stili di strumenti che personalizzano in tempo reale sia il contagiri principale sia tutte le schede telemetriche. Puoi modificare i colori di accento, lancetta e testo, scegliere tra 5 font, attivare o nascondere i badge di stato (`ABS`, `TCS`, `ESC`, `PSP`, `LC READY`, `BRK FADE`) e vedere l'anteprima dal vivo nel menu Pausa.

<p align="center">
  <img src="../../assets/hud-designs.png" alt="I 10 stili HUD di NativeTransmission" width="100%">
</p>

Attiva qualsiasi combinazione di 8 widget telemetrici ridimensionabili e spostabili: LED di cambiata, barre pedali, pressione turbo, indicatore carburante, sensori motore e clima, angolo e timer di drift, sfera G-Force e cronometri drag per 0-60, 0-100 e quarto di miglio. La pressione turbo si nasconde automaticamente su auto aspirate ed elettriche. I sensori motore e clima mostrano potenza in tempo reale in HP e lb-ft oppure BHP e Nm, temperature di liquido e dischi freno, salute del motore, slittamento gomme, tensione batteria e temperatura esterna.

<p align="center">
  <img src="../../assets/hud-full-telemetry.jpg" alt="Layout completo dell'HUD di telemetria" width="100%">
</p>

> [!TIP]
> Gli autori di HUD personalizzati possono leggere marcia, giri, temperature dei freni e bitflag degli aiuti direttamente da `NativeTransmission_GetTelemetryV1`. Consulta [docs/TELEMETRY_API.md](../../docs/TELEMETRY_API.md).

## Impostazioni in gioco

Tutte le opzioni si trovano in 7 schede del menu Pausa sotto VISE Plugins, Native Transmission. Le modifiche hanno effetto immediato e vengono salvate in `NativeTransmission.ini`.

| Scheda | Opzioni |
| --- | --- |
| Transmission | Modalità di guida, marcia iniziale, trascinamento al minimo, modalità Sport, stacco e rilascio frizione, freno motore, ridotte e splitter camion |
| Performance | Launch control e precarica turbo, line-lock e burnout da fermo, limitatore, tono audio in folle, feedback aptico al limitatore |
| Exhaust | Scoppiettii e botti allo scarico, borbottio in rilascio, fiamme e fumo, apertura/chiusura valvole, volume motore e scarico |
| Assists | Profili calore e fading freni, vibrazione grilletto, ABS per ruota, TCS ed ESC Sport o Completo, usura motore, spegnimento, frizione auto, cambio auto al telefono |
| HUD and Gauges | 10 stili HUD, colori di accento, lancetta e testo, font HUD, barra badge di stato, unità di velocità, temperatura e potenza imperiali o metriche, selezione widget telemetria |
| HUD Layout | Scala e posizione X/Y dal vivo per strumento principale, tachimetro, LED di cambiata, pedali, badge di stato e blocco telemetria |
| Controls | Riassegnazione dal vivo per controller e tastiera, combinazione cambio modalità rapido e ripristino per singola voce |

> [!NOTE]
> Puoi modificare `NativeTransmission.ini` anche manualmente mentre il gioco è avviato; ogni chiave è elencata in [NativeTransmission.ini.example](../../NativeTransmission.ini.example). I log vengono scritti in `vise.log` sotto `[NativeTransmission]`.

## Rilasci

Consulta [CHANGELOG.md](../../CHANGELOG.md) per la cronologia completa delle versioni.

<a id="build-from-source"></a>
## Compilazione da sorgente ![Static Badge](https://img.shields.io/badge/Devs-o?color=purple)

Richiede Visual Studio 2022 o successivo (MSVC C++20) e CMake 3.24 o successivo:

```powershell
git clone https://github.com/0xAuro/NativeTransmission.git
cd NativeTransmission
cmake -B build -A x64 -DMT_BUILD_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Copia `build\Release\NativeTransmission.asi` e `NativeTransmission.ini.example` (rinominato in `NativeTransmission.ini`) in `plugins/`.

## Crediti

NativeTransmission si basa su questi progetti:

- Sviluppo e manutenzione di NativeTransmission a cura di [@0xAuro](https://github.com/0xAuro).
- [Kerosene](https://github.com/ACDevkit/Kerosene) di ACDevkit (MIT). Accessori drivetrain ed ECS, hook di telemetria mid-function, audio e frenata per singola ruota, launch control, borbottio in rilascio, ricerca su fiamme e fumo allo scarico, lettura turbo e sensori, e idee per trasmissioni di mezzi pesanti (con credito a VIper Manual Transmission per la ricerca a monte sulla trasmissione).
- [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) dei collaboratori DriveLab (MIT). Hook mixer continuo per volume scarico e motore, TCS per ruota, Look-Ahead Drift Assist, calore gomme, ruote posteriori sterzanti e feedback aptico sui grilletti per aderenza, TCS e ABS.
- [Eq-Transmission-control](https://github.com/MonolithBI/Eq-Transmission-control) di MonolithBI (GPL-3.0-or-later). Struttura plugin C++ VISE autonoma, hook SDL3 e tastiera, prompt del menu fotocamera e contagiri HUD ImGui.
- [Manual-6](https://github.com/jackonick/Manual-6) di jackonick (GPL-3.0-or-later). Logica originale del cambio manuale, ricerca di RVA e offset del gioco e design del quadrante `larp-gauge`.
- Icone dei tasti tratte da [Kenney Input Prompts](https://kenney.nl/assets/input-prompts) (CC0 1.0 Public Domain), adattate tramite [@thyaguster](https://github.com/thyaguster) (MIT).

Vedi [CREDITS.md](../../CREDITS.md) per i crediti completi delle dipendenze.

## Licenza

GPL-3.0-or-later. Non affiliato al titolare dei diritti del gioco. Questo repository non distribuisce file di gioco, asset, salvataggi o binari SDK proprietari. Vedi [LICENSE](../../LICENSE).
