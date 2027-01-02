<p align="center">
  <img src="https://raw.githubusercontent.com/0xAuro/NativeTransmission/refs/heads/main/assets/icon.jpg" alt="NativeTransmission Logo" width="100">
</p>

<h1 align="center">NativeTransmission</h1>

<p align="center">
  Plugin <a href="https://github.com/letilav0/VISE">VISE</a> autonome qui ajoute les boîtes Manuelle et Auto Réelle (PRNDS), la chauffe et l'évanouissement dynamiques des freins, la réverbération d'échappement en tunnel, l'usure du moteur, des aides à la conduite et 10 styles de HUD. Chaque option s'applique en direct depuis le menu Pause.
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
  <a href="../../README.md">English</a> | <strong>Français</strong> | <a href="README.de.md">Deutsch</a> | <a href="README.it.md">Italiano</a> | <a href="README.es.md">Español</a> | <a href="README.pt.md">Português</a> | <a href="README.pl.md">Polski</a><br>
  <a href="README.ru.md">Русский</a> | <a href="README.ko.md">한국어</a> | <a href="README.ja.md">日本語</a> | <a href="README.zh.md">简体中文</a> | <a href="README.zh-tw.md">繁體中文</a> | <a href="README.tr.md">Türkçe</a>
</p>

<div align="center">
<table>
  <tr>
    <td><a href="#installation"><strong>Installation</strong></a></td>
    <td><a href="#commandes"><strong>Commandes</strong></a></td>
    <td><a href="#fonctionnalités"><strong>Fonctionnalités</strong></a></td>
    <td><a href="#paramètres-en-jeu"><strong>Paramètres en jeu</strong></a></td>
    <td><a href="#build-from-source"><strong>Compiler depuis les sources</strong></a></td>
    <td><a href="#crédits"><strong>Crédits</strong></a></td>
  </tr>
</table>
</div>

## Installation

Nécessite Windows 10 ou 11 x64, la version prise en charge `1.0.2.1` et [VISE](https://github.com/letilav0/VISE) `v1.2.0+` (ABI 1.10 ou plus récent).

1. Téléchargez `NativeTransmission-vX.Y.Z.zip` depuis [Releases](https://github.com/0xAuro/NativeTransmission/releases).
2. Extrayez `NativeTransmission.asi` et `NativeTransmission.ini` dans votre dossier `plugins/`.
3. *Facultatif :* installez [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) dans votre dossier `mods/` pour des réglages réalistes par véhicule et une physique de tenue de route étendue. Les deux mods se détectent automatiquement au démarrage et désactivent les options en doublon.

## Commandes

La manette et le clavier fonctionnent simultanément par défaut. Vous pouvez réaffecter chaque touche en direct dans le menu Pause, sous VISE Plugins, Native Transmission, Controls.

<p align="center">
  <img src="../../assets/controls.png" alt="Tableau des commandes NativeTransmission" width="100%">
</p>

## Fonctionnalités

### Modes de transmission

Basculez à tout moment entre trois modes de conduite.

- **Auto natif.** Laisse la boîte de vitesses d'origine intacte.
- **Auto réelle.** Ajoute un sélecteur P, R, N, D et S avec rampage au ralenti selon le rapport, maintien dans la plage de puissance en mode Sport, passages rapides, verrouillage Parking et feux de recul persistants.
- **Manuelle.** Offre un contrôle total des rapports avec le point mort entre la 1re et la marche arrière, le lâcher d'embrayage brusque, le maintien du régime, le frein moteur sur les roues motrices, ainsi que les gammes et le doubleur pour poids lourds avec frein moteur Jake.

Les invites de dialogue avec les PNJ ont la priorité sur les touches partagées afin d'éviter de rétrograder en saluant ou en provoquant quelqu'un. Le basculement automatique au téléphone passe de Manuelle à Auto natif pendant un appel, puis rétablit le mode Manuel lorsque vous raccrochez.

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/park-gear.jpg" alt="Boîte Auto réelle PRNDS et rapport Park" width="100%"><br>
      <sub><b>Auto réelle et Park.</b> Rampage au ralenti, mode Sport et feux de recul persistants.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/idle-creep-brake.jpg" alt="Rampage au ralenti et feux stop" width="100%"><br>
      <sub><b>Manuelle et rampage au ralenti.</b> Point mort entre la 1re et la marche arrière, point de patinage et recul en pente.</sub>
    </td>
  </tr>
</table>
</div>

---

### Chauffe et évanouissement des freins

La température des freins évolue selon la masse réelle du véhicule, la vitesse, la pression de freinage, la température extérieure, la pluie et les projections d'eau sur chaussée mouillée. Les capacités thermiques, l'émissivité et les plafonds d'évanouissement s'appuient sur les [données de disques Brembo Carbone-Céramique vs Fonte](https://www.brembo.com/en/motorsport/50motorsport/innovation-carbon-ceramic-disc). Les disques avant et arrière chauffent à des rythmes différents selon la répartition de freinage AWD, RWD ou FWD de chaque véhicule. Un freinage appuyé fait rougir les disques, fait vibrer la gâchette gauche, allume le témoin de chauffe du HUD et réduit la puissance de freinage jusqu'à ce que le flux d'air les refroidisse.

#### Répartition de freinage et profils de disques

Choisissez un profil de disques dans l'onglet Assists (le mode Auto natif reste d'origine) :

- **Carbone-Céramique.** Forte capacité thermique et refroidissement le plus rapide. L'évanouissement débute à 780°C / 1436°F et conserve au minimum 75% de puissance de freinage.
- **Fonte (Route).** Compromis équilibré route et circuit. L'évanouissement débute à 500°C / 932°F et conserve au minimum 50% de puissance de freinage.
- **Forte accumulation thermique.** Profil de disque fin qui chauffe vite et retient la chaleur longtemps. L'évanouissement débute à 380°C / 716°F et descend jusqu'à 30% de puissance de freinage.

<div align="center">

| Transmission | Part de freinage avant | Part de freinage arrière | Masse des disques arrière |
| :--- | :---: | :---: | :---: |
| AWD | 63% | 37% | 65% de l'avant |
| RWD | 66% | 34% | 65% de l'avant |
| FWD | 70% | 30% | 62% de l'avant |
| Moto | 78% | 22% | 50% de l'avant |
| Poids lourd (6 à 8 roues) | 45% | 55% | 85% de l'avant |

</div>

#### Météo et récupération selon la température ambiante

Le mod lit en direct la température extérieure du jeu : l'heure, la météo, l'altitude ou les mods de neige font varier en continu le refroidissement convectif. En roulant, les projections humides utilisent la source la plus forte : pluie fine, flaques sur la route ou forte pluie. Ce bonus s'ajoute au taux lié à la température de l'air. Dans le tableau ci-dessous, `>=` signifie supérieur ou égal et `<=` signifie inférieur ou égal.

<div align="center">

| Condition | Carbone-Céramique | Fonte (Route) | Forte accumulation |
| :--- | :---: | :---: | :---: |
| Air chaud (>= 38°C / >= 100°F), sec | 0.95x | 0.95x | 0.95x |
| Air tempéré (20°C à 30°C / 68°F à 86°F), sec | 1.00x | 1.00x | 1.00x |
| Air froid (<= 10°C / <= 50°F), sec | 1.05x à 1.09x | 1.05x à 1.09x | 1.05x à 1.09x |
| Pluie fine (se cumule avec la température de l'air) | +8% | +6% | +4% |
| Flaques sur la chaussée en roulant (se cumule avec l'air) | +11% | +8% | +6% |
| Forte pluie (se cumule avec la température de l'air) | +15% | +12% | +8% |
| Gué peu profond ou route inondée (temps sec ou pluie) | jusqu'à 2.50x | jusqu'à 2.50x | jusqu'à 2.50x |
| Exemple : air froid (5°C / 41°F) et forte pluie | 1.23x | 1.20x | 1.16x |

</div>

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-front.jpg" alt="Disques avant rougeoyants en premier avec le badge HUD BRK FADE" width="100%"><br>
      <sub><b>Premier freinage appuyé.</b> Les disques avant rougissent en premier tandis que l'arrière reste frais.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-track.jpg" alt="Disques avant et arrière rougeoyants après un roulage soutenu sur circuit" width="100%"><br>
      <sub><b>Session soutenue.</b> Les disques arrière rattrapent selon le véhicule à mesure que l'évanouissement s'installe.</sub>
    </td>
  </tr>
</table>
</div>

---

### Dynamique d'échappement et réverbération en tunnel

Les détonations, crépitements et retours de flamme passent par le canal audio moteur du véhicule : les tunnels, passages souterrains et rues étroites ajoutent ainsi une vraie réverbération spatiale au lieu d'un son plat. Dix fois par seconde, des lancers de rayons mesurent les plafonds et murs voisins pour ajuster la réverbération, l'impact et la profondeur des graves sur une courbe progressive. Les petits crépitements restent secs, les détonations moyennes s'ouvrent progressivement et les gros retours frappent le plus fort.

- **Détonations et borborygmes à la décélération.** Réglez le nombre de salves, le timing, le régime minimal et les flammes ou la fumée supplémentaires.
- **Clapets et volume d'échappement.** Ouvrez les clapets en mode Sport ou Manuel pour +3.5 dB, et ajustez le volume continu de l'échappement jusqu'à +8.0 dB.

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-tunnel.jpg" alt="Flammes d'échappement et retour dans un tunnel avec réverbération spatiale" width="100%"><br>
      <sub><b>Retour d'échappement en tunnel.</b> Détonations, bangs et flammes résonnent dans les tunnels et passages souterrains.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-reverb-diagram.jpg" alt="Schéma acoustique en tunnel montrant le routage par le canal moteur avec son direct, réflexions précoces et réverbération" width="100%"><br>
      <sub><b>Routage sur le canal audio moteur.</b> Les retours héritent des vraies réflexions murales et de la traînée de réverbération spatiale.</sub>
    </td>
  </tr>
</table>
</div>

#### Préréglages acoustiques d'échappement

Sélectionnez un préréglage dans l'onglet Exhaust pour moduler la courbe ci-dessous :

- **Subtil (0.55x).** Légère réverbération en tunnel et baisse des graves modérée pour un rendu proche de l'origine.
- **Réaliste (1.00x).** Réverbération spatiale et impact équilibrés (valeurs ci-dessous).
- **Fort (1.35x).** Écho de tunnel prononcé et retours plus profonds, plafonnés à +24 dB et -380 cents.

<div align="center">

| Environnement | Confinement | Direct / Réflexion | Envoi réverbération | Baisse des graves |
| :--- | :---: | :---: | :---: | :---: |
| Route dégagée | 0.00 | 0 dB / 0 dB | 1.0x | 0 cents |
| Mur unique | 0.20 | +0.8 dB / +6.8 dB | 2.4x | -60 cents |
| Rue étroite | 0.40 | +1.6 dB / +9.6 dB | 3.8x | -120 cents |
| Passage couvert | 0.70 | +2.8 dB / +13.8 dB | 5.9x | -210 cents |
| Tunnel ou garage | 1.00 | +4.0 dB / +18.0 dB | 8.0x | -300 cents |

</div>

---

### Usure du moteur

La conduite normale et les montées de rapport ne provoquent aucune usure, et chaque changement de vitesse réinitialise le compteur d'usure. En mode Manuel, les abus prolongés réduisent la santé du moteur jusqu'à faire fumer le capot, avec un plancher à 10% afin que le véhicule n'explose jamais de façon aléatoire. L'usure est facultative et réglable de 0.1x à 5.0x dans l'onglet Assists.

<p align="center">
  <img src="../../assets/engine-wear.jpg" alt="Moteur fumant en plein jour après un maintien prolongé au rupteur avec ENG 69% dans Engine and Climate Sensors" width="100%"><br>
  <sub><b>Usure moteur par abus.</b> Les maintiens prolongés au rupteur et les mauvais rétrogradages dégradent le moteur jusqu'à la fumée.</sub>
</p>

#### Déclencheurs d'usure (échelle 1.0x)

<div align="center">

| Déclencheur | Délai de grâce | Usure | Remarques |
| :--- | :---: | :---: | :--- |
| Conduite normale et passages | N/A | 0% | Réinitialisé à chaque passage ; dernier rapport exempté |
| Maintien au rupteur | 3.5 s | 0.8% / s | Monte jusqu'à 1.6x sur 10 s ; Soft 0.55x, Hard 1.15x |
| Coups de gaz au point mort ou débrayé | 2.5 s | 0.92% / s | Monte jusqu'à 1.6x sur 10 s |
| Surrégime mécanique (> 122%) | 0.5 s | 1.2% à 2.4% / s | Proportionnel au surrégime |
| Rétrogradage en surrégime | Aucun | 0.25% à 1.5% | Un rétrogradage refusé ajoute 0.2% de craquement |
| Passage en marche arrière en roulant (> 5 mph) | Aucun | 0.3% à 1.8% | Proportionnel à la vitesse vers l'avant |
| Liquide de refroidissement chaud (> 105°C / 221°F) | Aucun | 1.0x à 1.5x | Multiplie l'usure au rupteur jusqu'à 130°C / 266°F |

</div>

---

### Performances et aides à la conduite

- **Launch control et burnouts.** Choisissez le launch control Classic, Sport ou Aggressive avec mise en pression du turbo, ainsi que les burnouts sur place à deux pédales ou par line-lock.
- **ABS, TCS, ESC et PSP par roue.** Choisissez le niveau d'intervention Sport ou Complet avec contrôle de freinage en courbe, protection contre les glissades à l'accélération et témoins en direct sur le HUD.
- **Retour haptique des gâchettes.** Ressentez les repères de passage de rapport au rupteur adaptés à chaque véhicule et rapport, ainsi que trois profils de vibration sur la gâchette gauche en cas d'évanouissement des freins.
- **Cohabitation avec DriveLab.** Lorsque [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) est installé avec NativeTransmission, les options en doublon comme la chauffe des pneus, les roues arrière directrices et l'aide au drift se masquent automatiquement pour laisser DriveLab les gérer.

---

### HUD et télémétrie

Choisissez parmi 10 styles de compteurs qui habillent en temps réel le compte-tours principal et toutes les cartes de télémétrie. Vous pouvez modifier les couleurs d'accentuation, d'aiguille et de texte, basculer entre 5 polices, afficher ou masquer les badges d'état (`ABS`, `TCS`, `ESC`, `PSP`, `LC READY`, `BRK FADE`) et prévisualiser vos réglages en direct dans le menu Pause.

<p align="center">
  <img src="../../assets/hud-designs.png" alt="Les 10 styles de HUD de NativeTransmission" width="100%">
</p>

Activez librement 8 widgets de télémétrie redimensionnables et déplaçables : LEDs de changement de rapport, barres de pédales, pression turbo, jauge de carburant, capteurs moteur et climat, angle et chrono de drift, sphère de force G et chronomètres de drag pour le 0-60, le 0-100 et le quart de mile. La pression turbo se masque automatiquement sur les véhicules atmosphériques et électriques. Le module capteurs moteur et climat affiche la puissance en direct en HP et lb-ft ou BHP et Nm, la température du liquide de refroidissement et des disques de frein, la santé du moteur, le patinage des pneus, la tension batterie et la température extérieure.

<p align="center">
  <img src="../../assets/hud-full-telemetry.jpg" alt="Disposition complète du HUD de télémétrie" width="100%">
</p>

> [!TIP]
> Les créateurs de HUD personnalisés peuvent lire directement le rapport, le régime, la température des freins et les indicateurs d'aides via `NativeTransmission_GetTelemetryV1`. Voir [docs/TELEMETRY_API.md](../../docs/TELEMETRY_API.md).

## Paramètres en jeu

Toutes les options sont regroupées dans 7 onglets du menu Pause sous VISE Plugins, Native Transmission. Les changements prennent effet immédiatement et sont enregistrés dans `NativeTransmission.ini`.

| Onglet | Options |
| --- | --- |
| Transmission | Mode de conduite, rapport de départ, rampage au ralenti, mode Sport, point de patinage et lâcher d'embrayage, frein moteur, gammes et doubleur poids lourds |
| Performance | Launch control et pression turbo, line-lock et burnouts sur place, rupteur, tonalité moteur à vide, retour haptique au rupteur |
| Exhaust | Détonations et bangs d'échappement, borborygmes à la décélération, flammes et fumée, ouverture et fermeture des clapets, volume moteur et échappement |
| Assists | Profils de chauffe et d'évanouissement des freins, vibration de gâchette, ABS par roue, TCS et ESC Sport ou Complet, usure moteur, calage, embrayage auto, bascule auto au téléphone |
| HUD and Gauges | 10 styles de HUD, couleurs d'accentuation, d'aiguille et de texte, police du HUD, barre de badges d'état, unités de vitesse, température et puissance impériales ou métriques, sélection des widgets de télémétrie |
| HUD Layout | Échelle et position X/Y en direct pour le compteur principal, le tachymètre, les LEDs de rapport, les pédales, les badges d'état et le bloc de télémétrie |
| Controls | Réaffectation en direct manette et clavier, combinaison de changement de mode sans lâcher le volant et réinitialisation par paramètre |

> [!NOTE]
> Vous pouvez également modifier `NativeTransmission.ini` à la main pendant que le jeu tourne ; chaque clé est documentée dans [NativeTransmission.ini.example](../../NativeTransmission.ini.example). Les journaux sont écrits dans `vise.log` sous `[NativeTransmission]`.

## Versions

Consultez [CHANGELOG.md](../../CHANGELOG.md) pour l'historique complet des versions.

<a id="build-from-source"></a>
## Compiler depuis les sources ![Static Badge](https://img.shields.io/badge/Devs-o?color=purple)

Nécessite Visual Studio 2022 ou plus récent (MSVC C++20) et CMake 3.24 ou plus récent :

```powershell
git clone https://github.com/0xAuro/NativeTransmission.git
cd NativeTransmission
cmake -B build -A x64 -DMT_BUILD_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Copiez `build\Release\NativeTransmission.asi` et `NativeTransmission.ini.example` (renommé en `NativeTransmission.ini`) dans `plugins/`.

## Crédits

NativeTransmission s'appuie sur ces projets :

- Développement et maintenance de NativeTransmission par [@0xAuro](https://github.com/0xAuro).
- [Kerosene](https://github.com/ACDevkit/Kerosene) par ACDevkit (MIT). Accesseurs de transmission et ECS, hooks de télémétrie en milieu de fonction, audio et freinage par roue, launch control, borborygmes à la décélération, recherches sur les flammes et la fumée d'échappement, sondes turbo et capteurs, ainsi que les idées de transmission poids lourds (avec crédit à VIper Manual Transmission pour les recherches initiales sur la transmission).
- [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) par les contributeurs de DriveLab (MIT). Hook de mixage continu du volume moteur et échappement, TCS par roue, Look-Ahead Drift Assist, chauffe des pneus, roues arrière directrices et retours haptiques de gâchette pour l'adhérence, le TCS et l'ABS.
- [Eq-Transmission-control](https://github.com/MonolithBI/Eq-Transmission-control) par MonolithBI (GPL-3.0-or-later). Structure de plugin C++ VISE autonome, hooks SDL3 et clavier, invite de menu caméra et compte-tours ImGui.
- [Manual-6](https://github.com/jackonick/Manual-6) par jackonick (GPL-3.0-or-later). Logique initiale de boîte manuelle, recherches d'offsets et RVA du jeu, et design du cadran `larp-gauge`.
- Icônes d'invites de touches issues de [Kenney Input Prompts](https://kenney.nl/assets/input-prompts) (CC0 1.0 Public Domain), adaptées via [@thyaguster](https://github.com/thyaguster) (MIT).

Consultez [CREDITS.md](../../CREDITS.md) pour la liste complète des dépendances.

## Licence

GPL-3.0-or-later. Sans affiliation avec le détenteur des droits du jeu. Ce dépôt ne distribue aucun fichier du jeu, ressource, sauvegarde ou binaire SDK propriétaire. Voir [LICENSE](../../LICENSE).
