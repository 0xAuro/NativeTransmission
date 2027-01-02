<p align="center">
  <img src="https://raw.githubusercontent.com/0xAuro/NativeTransmission/refs/heads/main/assets/icon.jpg" alt="NativeTransmission Logo" width="100">
</p>

<h1 align="center">NativeTransmission</h1>

<p align="center">
  Plugin independiente para <a href="https://github.com/letilav0/VISE">VISE</a> que añade cambio Manual y Automático Real (PRNDS), calentamiento y fatiga dinámica de frenos, reverberación de escape en túneles, desgaste del motor, ayudas a la conducción y 10 diseños de HUD. Cada ajuste se aplica al instante desde el menú de Pausa.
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
  <a href="../../README.md">English</a> | <a href="README.fr.md">Français</a> | <a href="README.de.md">Deutsch</a> | <a href="README.it.md">Italiano</a> | <strong>Español</strong> | <a href="README.pt.md">Português</a> | <a href="README.pl.md">Polski</a><br>
  <a href="README.ru.md">Русский</a> | <a href="README.ko.md">한국어</a> | <a href="README.ja.md">日本語</a> | <a href="README.zh.md">简体中文</a> | <a href="README.zh-tw.md">繁體中文</a> | <a href="README.tr.md">Türkçe</a>
</p>

<div align="center">
<table>
  <tr>
    <td><a href="#instalación"><strong>Instalación</strong></a></td>
    <td><a href="#controles"><strong>Controles</strong></a></td>
    <td><a href="#características"><strong>Características</strong></a></td>
    <td><a href="#ajustes-dentro-del-juego"><strong>Ajustes dentro del juego</strong></a></td>
    <td><a href="#build-from-source"><strong>Compilar desde el código fuente</strong></a></td>
    <td><a href="#créditos"><strong>Créditos</strong></a></td>
  </tr>
</table>
</div>

## Instalación

Requiere Windows 10 u 11 x64, la versión compatible `1.0.2.1` y [VISE](https://github.com/letilav0/VISE) `v1.2.0+` (ABI 1.10 o superior).

1. Descarga `NativeTransmission-vX.Y.Z.zip` desde [Releases](https://github.com/0xAuro/NativeTransmission/releases).
2. Extrae `NativeTransmission.asi` y `NativeTransmission.ini` en tu carpeta `plugins/`.
3. *Opcional:* instala [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) en tu carpeta `mods/` para ajustes realistas por vehículo y física de manejo adicional. Ambos mods se detectan automáticamente al iniciar y desactivan las opciones duplicadas.

## Controles

Mando y teclado funcionan al mismo tiempo por defecto. Puedes reasignar cualquier botón en vivo desde el menú de Pausa, en VISE Plugins, Native Transmission, Controls.

<p align="center">
  <img src="../../assets/controls.png" alt="Tabla de controles de NativeTransmission" width="100%">
</p>

## Características

### Modos de transmisión

Alterna entre tres modos de conducción en cualquier momento.

- **Automático nativo.** Deja la caja de cambios original del juego intacta.
- **Automático real.** Añade selector P, R, N, D y S con avance al ralentí según la relación, modo Sport en banda de potencia, cambios rápidos, bloqueo Park y luces de marcha atrás persistentes.
- **Manual.** Te da control total de las marchas con punto muerto entre 1.ª y marcha atrás, suelta brusca de embrague, retención de revoluciones, freno motor en las ruedas motrices y cambio con gamas y divisor para camiones pesados con freno motor Jake.

Los avisos de diálogo con NPC tienen prioridad sobre las teclas compartidas para evitar reducir de marcha al saludar o provocar a alguien. El cambio automático al teléfono pasa de Manual a Automático nativo durante las llamadas y vuelve a Manual al colgar.

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/park-gear.jpg" alt="Automático real PRNDS y posición Park" width="100%"><br>
      <sub><b>Automático real y Park.</b> Avance al ralentí, modo Sport y luces de marcha atrás persistentes.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/idle-creep-brake.jpg" alt="Avance al ralentí y luces de freno" width="100%"><br>
      <sub><b>Manual y avance al ralentí.</b> Punto muerto entre 1.ª y marcha atrás, mordida de embrague y caída en pendiente.</sub>
    </td>
  </tr>
</table>
</div>

---

### Calor y fatiga de frenos

La temperatura de los frenos escala según la masa real del vehículo, la velocidad, la presión de frenado, la temperatura exterior, la lluvia y el agua levantada en calzada mojada. Las capacidades térmicas, la emisividad y los límites de fatiga siguen los [datos de discos Brembo Carbono-Cerámicos frente a Hierro Fundido](https://www.brembo.com/en/motorsport/50motorsport/innovation-carbon-ceramic-disc). Los discos delanteros y traseros se calientan a distinto ritmo según el reparto de frenada AWD, RWD o FWD de cada coche. Las frenadas fuertes ponen los discos al rojo vivo, hacen pulsar el gatillo izquierdo, encienden el indicador de calor del HUD y reducen la capacidad de frenado hasta que el flujo de aire los enfría.

#### Reparto de frenada y perfiles de discos

Elige un perfil de discos en la pestaña Assists (Automático nativo se mantiene original):

- **Carbono-Cerámicos.** Alta capacidad térmica y enfriamiento más rápido. La fatiga empieza a 780°C / 1436°F y mantiene un mínimo del 75% de frenada.
- **Hierro Fundido (Calle).** Compuesto equilibrado para calle y circuito. La fatiga empieza a 500°C / 932°F y mantiene un mínimo del 50% de frenada.
- **Alta acumulación térmica.** Perfil de disco fino que se calienta rápido y retiene el calor más tiempo. La fatiga empieza a 380°C / 716°F y cae hasta el 30% de frenada.

<div align="center">

| Tracción | Frenada delantera | Frenada trasera | Masa de discos traseros |
| :--- | :---: | :---: | :---: |
| AWD | 63% | 37% | 65% del delantero |
| RWD | 66% | 34% | 65% del delantero |
| FWD | 70% | 30% | 62% del delantero |
| Motocicleta | 78% | 22% | 50% del delantero |
| Camión pesado (6 a 8 ruedas) | 45% | 55% | 85% del delantero |

</div>

#### Clima y enfriamiento por temperatura ambiente

El mod lee la temperatura exterior del juego en tiempo real, por lo que la hora del día, el clima, la altitud o los mods de nieve ajustan de forma continua el enfriamiento por convección. Al rodar, el enfriamiento por agua usa la fuente más intensa: lluvia ligera, charcos o lluvia fuerte. Esa bonificación se combina con la tasa de temperatura del aire. En la tabla siguiente, `>=` significa igual o superior y `<=` igual o inferior.

<div align="center">

| Condición | Carbono-Cerámicos | Hierro Fundido (Calle) | Alta acumulación |
| :--- | :---: | :---: | :---: |
| Aire cálido (>= 38°C / >= 100°F), seco | 0.95x | 0.95x | 0.95x |
| Aire templado (20°C a 30°C / 68°F a 86°F), seco | 1.00x | 1.00x | 1.00x |
| Aire frío (<= 10°C / <= 50°F), seco | 1.05x a 1.09x | 1.05x a 1.09x | 1.05x a 1.09x |
| Lluvia ligera (se combina con la temperatura del aire) | +8% | +6% | +4% |
| Charcos al rodar (se combina con la temperatura del aire) | +11% | +8% | +6% |
| Lluvia fuerte (se combina con la temperatura del aire) | +15% | +12% | +8% |
| Arroyo poco profundo o calzada inundada (despejado o lluvia) | hasta 2.50x | hasta 2.50x | hasta 2.50x |
| Ejemplo: aire frío (5°C / 41°F) y lluvia fuerte | 1.23x | 1.20x | 1.16x |

</div>

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-front.jpg" alt="Discos delanteros al rojo vivo primero con aviso HUD BRK FADE" width="100%"><br>
      <sub><b>Frenada fuerte inicial.</b> Los discos delanteros brillan primero mientras los traseros siguen fríos.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-track.jpg" alt="Discos delanteros y traseros al rojo tras frenadas sostenidas en circuito" width="100%"><br>
      <sub><b>Tanda sostenida en pista.</b> Los discos traseros alcanzan temperatura según el vehículo al entrar la fatiga.</sub>
    </td>
  </tr>
</table>
</div>

---

### Dinámica de escape y reverberación en túneles

Los petardeos, explosiones y llamaradas pasan por el canal de audio del motor del vehículo, de modo que túneles, pasos subterráneos y calles estrechas añaden reverberación espacial real en lugar de un sonido plano. Diez veces por segundo, los raycasts miden techos y muros cercanos para ajustar reverberación, pegada y caída de graves mediante una curva suave no lineal. Los chisporroteos suaves se mantienen secos, los petardeos medios se expanden con naturalidad y las explosiones fuertes golpean con mayor intensidad.

- **Petardeos y borboteo en retención.** Ajusta cantidad de ráfagas, ritmo, RPM mínimas y llamas o humo adicionales.
- **Válvulas y volumen del escape.** Abre las válvulas en modo Sport o Manual para +3.5 dB y regula el volumen continuo del escape hasta +8.0 dB.

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-tunnel.jpg" alt="Llamas de escape y petardeo dentro de un túnel con reverberación espacial" width="100%"><br>
      <sub><b>Petardeo en túnel.</b> Petardeos, explosiones y llamas resuenan en túneles y pasos subterráneos.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-reverb-diagram.jpg" alt="Diagrama acústico de túnel mostrando el enrutado por el canal de motor con sonido directo, reflexiones tempranas y reverberación" width="100%"><br>
      <sub><b>Enrutado por el canal de audio del motor.</b> Los petardeos heredan reflexiones reales de paredes y decaimiento espacial.</sub>
    </td>
  </tr>
</table>
</div>

#### Preajustes acústicos del escape

Elige un preajuste en la pestaña Exhaust para escalar la curva inferior:

- **Sutil (0.55x).** Reflejo suave en túnel y caída de graves ligera para un sonido cercano al de serie.
- **Realista (1.00x).** Reverberación espacial y pegada equilibradas (valores en la tabla).
- **Fuerte (1.35x).** Eco marcado en túnel y golpe de graves más profundo, limitado a +24 dB y -380 cents.

<div align="center">

| Entorno | Encierro | Directo / Reflexión | Envío de reverb | Caída de graves |
| :--- | :---: | :---: | :---: | :---: |
| Carretera abierta | 0.00 | 0 dB / 0 dB | 1.0x | 0 cents |
| Un muro | 0.20 | +0.8 dB / +6.8 dB | 2.4x | -60 cents |
| Calle estrecha | 0.40 | +1.6 dB / +9.6 dB | 3.8x | -120 cents |
| Paso elevado | 0.70 | +2.8 dB / +13.8 dB | 5.9x | -210 cents |
| Túnel o garaje | 1.00 | +4.0 dB / +18.0 dB | 8.0x | -300 cents |

</div>

---

### Desgaste del motor

La conducción normal y subir de marcha no generan desgaste, y cada cambio reinicia el temporizador. En modo Manual, el abuso sostenido reduce la salud del motor hasta que sale humo del capó, deteniéndose en un mínimo del 10% para que el coche nunca explote al azar. El desgaste es opcional y se ajusta de 0.1x a 5.0x en la pestaña Assists.

<p align="center">
  <img src="../../assets/engine-wear.jpg" alt="Motor echando humo a plena luz del día tras abusar del corte con ENG 69% en Engine and Climate Sensors" width="100%"><br>
  <sub><b>Desgaste del motor por abuso.</b> Mantener el corte o reducir mal deteriora el motor hasta provocar humo.</sub>
</p>

#### Causas de desgaste (a escala 1.0x)

<div align="center">

| Causa | Margen | Desgaste | Notas |
| :--- | :---: | :---: | :--- |
| Conducción normal y cambios | N/A | 0% | Se reinicia en cada cambio; última marcha exenta |
| Mantener el corte de inyección | 3.5 s | 0.8% / s | Sube a 1.6x en 10 s; Soft 0.55x, Hard 1.15x |
| Acelerones en punto muerto o desembragado | 2.5 s | 0.92% / s | Sube a 1.6x en 10 s |
| Sobrerégimen mecánico (> 122%) | 0.5 s | 1.2% a 2.4% / s | Escala según el exceso de giro |
| Reducción con sobrerégimen | Ninguno | 0.25% a 1.5% | Una reducción rechazada añade 0.2% de rascado |
| Meter marcha atrás en movimiento (> 5 mph) | Ninguno | 0.3% a 1.8% | Escala según la velocidad hacia delante |
| Refrigerante caliente (> 105°C / 221°F) | Ninguno | 1.0x a 1.5x | Multiplica el desgaste al corte hasta 130°C / 266°F |

</div>

---

### Rendimiento y ayudas a la conducción

- **Launch control y burnouts.** Elige launch control Classic, Sport o Aggressive con carga del turbo, además de burnouts en parado a dos pedales o con line-lock.
- **ABS, TCS, ESC y PSP por rueda.** Selecciona intervención Sport o Completa con control de frenada en curva, protección contra derrapes de potencia e indicadores en vivo en el HUD.
- **Háptica en gatillos del mando.** Siente avisos de cambio en el corte ajustados a cada coche y marcha, además de tres patrones de vibración en el gatillo izquierdo para la fatiga de frenos.
- **Coexistencia con DriveLab.** Cuando [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) está instalado junto a NativeTransmission, las opciones repetidas como temperatura de neumáticos, dirección trasera y asistente de derrape se ocultan automáticamente para que las gestione DriveLab.

---

### HUD y telemetría

Elige entre 10 estilos de relojes que aplican tema en tiempo real tanto al tacómetro principal como a todas las tarjetas de telemetría. Puedes cambiar colores de acento, aguja y texto, elegir entre 5 fuentes, mostrar u ocultar las insignias de estado (`ABS`, `TCS`, `ESC`, `PSP`, `LC READY`, `BRK FADE`) y previsualizar cambios en vivo desde el menú de Pausa.

<p align="center">
  <img src="../../assets/hud-designs.png" alt="Los 10 diseños de HUD de NativeTransmission" width="100%">
</p>

Activa cualquiera de los 8 widgets de telemetría escalables y movibles: LEDs de cambio, barras de pedales, presión de turbo, nivel de combustible, sensores de motor y clima, ángulo y cronómetro de drift, esfera de fuerzas G y cronómetros drag para 0-60, 0-100 y cuarto de milla. La presión de turbo se oculta automáticamente en coches atmosféricos y eléctricos. Los sensores de motor y clima muestran potencia en vivo en HP y lb-ft o BHP y Nm, temperaturas de refrigerante y discos de freno, salud del motor, deslizamiento de neumáticos, voltaje de batería y temperatura exterior.

<p align="center">
  <img src="../../assets/hud-full-telemetry.jpg" alt="Distribución completa del HUD de telemetría" width="100%">
</p>

> [!TIP]
> Los creadores de HUD personalizados pueden leer marcha, RPM, temperaturas de frenos y banderas de ayudas directamente desde `NativeTransmission_GetTelemetryV1`. Consulta [docs/TELEMETRY_API.md](../../docs/TELEMETRY_API.md).

## Ajustes dentro del juego

Todas las opciones están en 7 pestañas del menú de Pausa bajo VISE Plugins, Native Transmission. Los cambios se aplican al instante y se guardan en `NativeTransmission.ini`.

| Pestaña | Opciones |
| --- | --- |
| Transmission | Modo de conducción, marcha inicial, avance al ralentí, modo Sport, mordida y suelta de embrague, freno motor, gamas y divisor de camiones |
| Performance | Launch control y carga de turbo, line-lock y burnouts en parado, limitador de RPM, tono en punto muerto, háptica del limitador |
| Exhaust | Petardeos y explosiones de escape, borboteo en retención, llamas y humo, abrir y cerrar válvulas, volumen de motor y escape |
| Assists | Perfiles de calor y fatiga de frenos, vibración en gatillo, ABS por rueda, TCS y ESC Sport o Completo, desgaste del motor, calado, embrague automático, cambio automático al teléfono |
| HUD and Gauges | 10 diseños de HUD, colores de acento, aguja y texto, fuente del HUD, tira de insignias de estado, unidades de velocidad, temperatura y potencia imperiales o métricas, widgets de telemetría |
| HUD Layout | Escala y posición X/Y en vivo para el reloj principal, velocímetro, luz de cambio, pedales, insignias de estado y bloque de telemetría |
| Controls | Reasignación en vivo para mando y teclado, combinación de cambio de modo rápido y restablecimiento por ajuste |

> [!NOTE]
> También puedes editar `NativeTransmission.ini` a mano con el juego abierto; todas las claves aparecen en [NativeTransmission.ini.example](../../NativeTransmission.ini.example). Los registros se guardan en `vise.log` bajo `[NativeTransmission]`.

## Versiones

Consulta [CHANGELOG.md](../../CHANGELOG.md) para ver el historial completo de versiones.

<a id="build-from-source"></a>
## Compilar desde el código fuente ![Static Badge](https://img.shields.io/badge/Devs-o?color=purple)

Requiere Visual Studio 2022 o superior (MSVC C++20) y CMake 3.24 o superior:

```powershell
git clone https://github.com/0xAuro/NativeTransmission.git
cd NativeTransmission
cmake -B build -A x64 -DMT_BUILD_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Copia `build\Release\NativeTransmission.asi` y `NativeTransmission.ini.example` (renombrado a `NativeTransmission.ini`) en `plugins/`.

## Créditos

NativeTransmission se apoya en estos proyectos:

- Desarrollo y mantenimiento de NativeTransmission por [@0xAuro](https://github.com/0xAuro).
- [Kerosene](https://github.com/ACDevkit/Kerosene) por ACDevkit (MIT). Accesos de transmisión y ECS, hooks mid-function de telemetría, audio y frenado por rueda, launch control, borboteo en retención, investigación de llamas y humo de escape, sondas de turbo y sensores, e ideas de transmisión para camiones pesados (con crédito a VIper Manual Transmission por la investigación previa de transmisión).
- [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) por los colaboradores de DriveLab (MIT). Hook de mezclador continuo de volumen de escape y motor, TCS por rueda, Look-Ahead Drift Assist, temperatura de neumáticos, dirección trasera y háptica de gatillos para agarre, TCS y ABS.
- [Eq-Transmission-control](https://github.com/MonolithBI/Eq-Transmission-control) por MonolithBI (GPL-3.0-or-later). Estructura independiente de plugin C++ para VISE, hooks de SDL3 y teclado, aviso del menú de cámara y tacómetro HUD con ImGui.
- [Manual-6](https://github.com/jackonick/Manual-6) por jackonick (GPL-3.0-or-later). Lógica original de cambio manual, investigación de RVA y offsets del juego, y el diseño de esfera `larp-gauge`.
- Iconos de botones de [Kenney Input Prompts](https://kenney.nl/assets/input-prompts) (CC0 1.0 Public Domain), adaptados mediante [@thyaguster](https://github.com/thyaguster) (MIT).

Consulta [CREDITS.md](../../CREDITS.md) para ver los créditos completos de dependencias.

## Licencia

GPL-3.0-or-later. Sin afiliación con el titular de los derechos del juego. Este repositorio no incluye archivos del juego, recursos, partidas guardadas ni binarios de SDK propietarios. Consulta [LICENSE](../../LICENSE).
