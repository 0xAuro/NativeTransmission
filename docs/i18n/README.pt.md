<p align="center">
  <img src="https://raw.githubusercontent.com/0xAuro/NativeTransmission/refs/heads/main/assets/icon.jpg" alt="NativeTransmission Logo" width="100">
</p>

<h1 align="center">NativeTransmission</h1>

<p align="center">
  Plugin independente para <a href="https://github.com/letilav0/VISE">VISE</a> que adiciona câmbio Manual e Automático Real (PRNDS), aquecimento e fadiga dinâmica dos freios, reverberação de escapamento em túneis, desgaste do motor, assistências de direção e 10 estilos de HUD. Cada opção atualiza ao vivo pelo menu de Pausa.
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
  <a href="../../README.md">English</a> | <a href="README.fr.md">Français</a> | <a href="README.de.md">Deutsch</a> | <a href="README.it.md">Italiano</a> | <a href="README.es.md">Español</a> | <strong>Português</strong> | <a href="README.pl.md">Polski</a><br>
  <a href="README.ru.md">Русский</a> | <a href="README.ko.md">한국어</a> | <a href="README.ja.md">日本語</a> | <a href="README.zh.md">简体中文</a> | <a href="README.zh-tw.md">繁體中文</a> | <a href="README.tr.md">Türkçe</a>
</p>

<div align="center">
<table>
  <tr>
    <td><a href="#instalação"><strong>Instalação</strong></a></td>
    <td><a href="#controles"><strong>Controles</strong></a></td>
    <td><a href="#recursos"><strong>Recursos</strong></a></td>
    <td><a href="#configurações-no-jogo"><strong>Configurações no jogo</strong></a></td>
    <td><a href="#build-from-source"><strong>Compilar a partir do código-fonte</strong></a></td>
    <td><a href="#créditos"><strong>Créditos</strong></a></td>
  </tr>
</table>
</div>

## Instalação

Requer Windows 10 ou 11 x64, build compatível `1.0.2.1` e [VISE](https://github.com/letilav0/VISE) `v1.2.0+` (ABI 1.10 ou mais recente).

1. Baixe `NativeTransmission-vX.Y.Z.zip` em [Releases](https://github.com/0xAuro/NativeTransmission/releases).
2. Extraia `NativeTransmission.asi` e `NativeTransmission.ini` na sua pasta `plugins/`.
3. *Opcional:* instale o [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) na sua pasta `mods/` para acertos realistas por veículo e física de dirigibilidade extra. Os dois mods se detectam na inicialização e desativam opções sobrepostas automaticamente.

## Controles

Controle e teclado funcionam ao mesmo tempo por padrão. Você pode reatribuir qualquer botão ao vivo no menu de Pausa em VISE Plugins, Native Transmission, Controls.

<p align="center">
  <img src="../../assets/controls.png" alt="Tabela de controles do NativeTransmission" width="100%">
</p>

## Recursos

### Modos de transmissão

Alterne entre três modos de condução a qualquer momento.

- **Automático nativo.** Mantém o câmbio original do jogo intocado.
- **Automático real.** Adiciona seletor P, R, N, D e S com avanço em marcha lenta conforme a relação, modo Sport mantendo a faixa de potência, trocas rápidas, trava Park e luzes de ré persistentes.
- **Manual.** Dá controle total das marchas com ponto morto entre a 1.ª e a ré, soltura brusca da embreagem, retenção de giro, freio motor nas rodas motrizes e caixa reduzida com splitter e freio motor Jake para caminhões pesados.

Os comandos de diálogo com NPCs têm prioridade sobre teclas compartilhadas para evitar reduções acidentais ao cumprimentar ou provocar alguém. A troca automática ao telefone muda de Manual para Automático nativo durante chamadas e restaura o Manual ao desligar.

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/park-gear.jpg" alt="Automático real PRNDS e posição Park" width="100%"><br>
      <sub><b>Automático real e Park.</b> Avanço em marcha lenta, modo Sport e luzes de ré persistentes.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/idle-creep-brake.jpg" alt="Avanço em marcha lenta e luzes de freio" width="100%"><br>
      <sub><b>Manual e marcha lenta.</b> Ponto morto entre 1.ª e ré, ponto de acoplamento da embreagem e recuo em subidas.</sub>
    </td>
  </tr>
</table>
</div>

---

### Aquecimento e fadiga dos freios

A temperatura dos freios varia com a massa real do veículo, velocidade, pressão no pedal, temperatura externa, chuva e spray de água em pista molhada. Capacidades térmicas, emissividade e limites de fadiga seguem os [dados da Brembo de discos Carbono-Cerâmica vs. Ferro Fundido](https://www.brembo.com/en/motorsport/50motorsport/innovation-carbon-ceramic-disc). Os discos dianteiros e traseiros aquecem em ritmos diferentes conforme a distribuição de frenagem AWD, RWD ou FWD de cada carro. Frenagens fortes fazem os discos brilharem em brasa, pulsam o gatilho esquerdo, acendem o indicador de calor no HUD e reduzem a força de frenagem até o fluxo de ar resfriá-los.

#### Distribuição de frenagem e perfis de disco

Escolha um perfil de disco na aba Assists (Automático nativo permanece original):

- **Carbono-Cerâmica.** Alta capacidade térmica e resfriamento mais rápido. A fadiga começa em 780°C / 1436°F e mantém no mínimo 75% de força de frenagem.
- **Ferro Fundido (Rua).** Composto equilibrado para rua e pista. A fadiga começa em 500°C / 932°F e mantém no mínimo 50% de força de frenagem.
- **Alto acúmulo térmico.** Perfil de disco fino que aquece rápido e retém calor por mais tempo. A fadiga começa em 380°C / 716°F e cai até 30% de força de frenagem.

<div align="center">

| Tração | Frenagem dianteira | Frenagem traseira | Massa dos discos traseiros |
| :--- | :---: | :---: | :---: |
| AWD | 63% | 37% | 65% do dianteiro |
| RWD | 66% | 34% | 65% do dianteiro |
| FWD | 70% | 30% | 62% do dianteiro |
| Motocicleta | 78% | 22% | 50% do dianteiro |
| Caminhão pesado (6 a 8 rodas) | 45% | 55% | 85% do dianteiro |

</div>

#### Clima e resfriamento pela temperatura ambiente

O mod lê a temperatura externa diretamente do jogo, então mudanças de horário, clima, altitude ou mods de neve ajustam o resfriamento convectivo continuamente. Em movimento, o resfriamento por umidade usa a fonte mais forte: chuva leve, poças ou chuva forte. Esse bônus se soma à taxa da temperatura do ar. Na tabela abaixo, `>=` significa maior ou igual e `<=` menor ou igual.

<div align="center">

| Condição | Carbono-Cerâmica | Ferro Fundido (Rua) | Alto acúmulo |
| :--- | :---: | :---: | :---: |
| Ar quente (>= 38°C / >= 100°F), seco | 0.95x | 0.95x | 0.95x |
| Ar normal (20°C a 30°C / 68°F a 86°F), seco | 1.00x | 1.00x | 1.00x |
| Ar frio (<= 10°C / <= 50°F), seco | 1.05x a 1.09x | 1.05x a 1.09x | 1.05x a 1.09x |
| Chuva leve (soma-se à temperatura do ar) | +8% | +6% | +4% |
| Poças na pista rodando (soma-se à temperatura do ar) | +11% | +8% | +6% |
| Chuva forte (soma-se à temperatura do ar) | +15% | +12% | +8% |
| Riacho raso ou pista alagada (tempo limpo ou chuva) | até 2.50x | até 2.50x | até 2.50x |
| Exemplo: ar frio (5°C / 41°F) e chuva forte | 1.23x | 1.20x | 1.16x |

</div>

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-front.jpg" alt="Discos dianteiros incandescentes primeiro com indicador HUD BRK FADE" width="100%"><br>
      <sub><b>Primeira frenagem forte.</b> Os discos dianteiros aquecem primeiro enquanto os traseiros permanecem frios.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-track.jpg" alt="Discos dianteiros e traseiros incandescentes após uso prolongado em pista" width="100%"><br>
      <sub><b>Sequência prolongada em pista.</b> Os discos traseiros acompanham por veículo conforme a fadiga entra em ação.</sub>
    </td>
  </tr>
</table>
</div>

---

### Dinâmica de escapamento e reverberação em túneis

Estalos, estouros e pipocos passam pelo canal de áudio do motor do veículo, fazendo com que túneis, passagens inferiores e ruas estreitas adicionem reverberação espacial real em vez de som externo chapado. Dez vezes por segundo, raycasts medem tetos e paredes próximos para ajustar reverberação, impacto e graves em uma curva progressiva não linear. Estalos leves ficam secos, estouros médios abrem com suavidade e estouros fortes batem com máxima presença.

- **Pipocos e borbulho na desaceleração.** Configure número de rajadas, cadência, RPM mínimo e chamas ou fumaça adicionais.
- **Válvulas e volume do escapamento.** Abra as válvulas no modo Sport ou Manual para +3.5 dB e ajuste o volume contínuo do escapamento em até +8.0 dB.

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-tunnel.jpg" alt="Chamas no escapamento e estouro dentro de um túnel com reverberação espacial" width="100%"><br>
      <sub><b>Estouro no túnel.</b> Pipocos, estouros e chamas reverberam por túneis e viadutos.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-reverb-diagram.jpg" alt="Diagrama acústico de túnel mostrando roteamento pelo canal do motor com som direto, reflexões iniciais e cauda de reverberação" width="100%"><br>
      <sub><b>Roteamento no canal de áudio do motor.</b> Os estouros herdam reflexões reais de paredes e decaimento espacial.</sub>
    </td>
  </tr>
</table>
</div>

#### Predefinições acústicas do escapamento

Escolha uma predefinição na aba Exhaust para escalar a curva abaixo:

- **Sutil (0.55x).** Reflexo suave em túneis e queda moderada de graves para um som mais próximo do original.
- **Realista (1.00x).** Reverberação espacial e impacto equilibrados (valores abaixo).
- **Alto (1.35x).** Eco intenso em túneis e graves mais profundos, com limite em +24 dB e -380 cents.

<div align="center">

| Ambiente | Confinamento | Direto / Reflexão | Envio de reverb | Queda de graves |
| :--- | :---: | :---: | :---: | :---: |
| Estrada aberta | 0.00 | 0 dB / 0 dB | 1.0x | 0 cents |
| Parede única | 0.20 | +0.8 dB / +6.8 dB | 2.4x | -60 cents |
| Rua estreita | 0.40 | +1.6 dB / +9.6 dB | 3.8x | -120 cents |
| Viaduto / passagem | 0.70 | +2.8 dB / +13.8 dB | 5.9x | -210 cents |
| Túnel ou garagem | 1.00 | +4.0 dB / +18.0 dB | 8.0x | -300 cents |

</div>

---

### Desgaste do motor

Dirigir normalmente e subir marchas não gera desgaste, e cada troca zera o temporizador. No modo Manual, abusos prolongados reduzem a integridade do motor até sair fumaça do capô, parando no mínimo de 10% para que o carro nunca exploda aleatoriamente. O desgaste é opcional e ajustável de 0.1x a 5.0x na aba Assists.

<p align="center">
  <img src="../../assets/engine-wear.jpg" alt="Motor soltando fumaça à luz do dia após abuso prolongado no corte com ENG 69% em Engine and Climate Sensors" width="100%"><br>
  <sub><b>Desgaste por abuso.</b> Segurar o corte de giro e errar reduções reduz a saúde do motor até começar a fumar.</sub>
</p>

#### Causas de desgaste (na escala 1.0x)

<div align="center">

| Causa | Tolerância | Desgaste | Observações |
| :--- | :---: | :---: | :--- |
| Condução normal e trocas | N/A | 0% | Zera a cada troca; última marcha isenta |
| Segurar no corte de giro | 3.5 s | 0.8% / s | Sobe para 1.6x em 10 s; Soft 0.55x, Hard 1.15x |
| Acelerar no ponto morto ou embreagem | 2.5 s | 0.92% / s | Sobe para 1.6x em 10 s |
| Sobregiro mecânico (> 122%) | 0.5 s | 1.2% a 2.4% / s | Escala com o excesso de rotação |
| Redução em sobregiro | Nenhuma | 0.25% a 1.5% | Redução recusada adiciona 0.2% de arranhada |
| Engatar ré em movimento (> 5 mph) | Nenhuma | 0.3% a 1.8% | Escala com a velocidade para frente |
| Líquido quente (> 105°C / 221°F) | Nenhuma | 1.0x a 1.5x | Multiplica desgaste no corte até 130°C / 266°F |

</div>

---

### Desempenho e assistências de direção

- **Launch control e burnouts.** Escolha launch control Classic, Sport ou Aggressive com enchimento do turbo, além de burnouts parados com dois pedais ou line-lock.
- **ABS, TCS, ESC e PSP por roda.** Escolha intervenção Sport ou Completa com controle de frenagem em curvas, proteção contra deslize sob aceleração e indicadores ao vivo no HUD.
- **Háptica nos gatilhos do controle.** Sinta alertas de troca no corte calibrados por carro e marcha, mais três padrões de vibração no gatilho esquerdo para fadiga dos freios.
- **Convivência com DriveLab.** Quando o [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) está instalado junto ao NativeTransmission, opções repetidas como aquecimento de pneus, esterçamento traseiro e assistência de drift são ocultadas automaticamente para que o DriveLab cuide delas.

---

### HUD e telemetria

Escolha entre 10 estilos de mostradores que aplicam o tema em tempo real tanto ao conta-giros principal quanto a todos os cartões de telemetria. Você pode alterar cores de destaque, ponteiro e texto, alternar entre 5 fontes, mostrar ou ocultar badges de status (`ABS`, `TCS`, `ESC`, `PSP`, `LC READY`, `BRK FADE`) e ver as mudanças ao vivo dentro do menu de Pausa.

<p align="center">
  <img src="../../assets/hud-designs.png" alt="Os 10 estilos de HUD do NativeTransmission" width="100%">
</p>

Ative qualquer combinação dos 8 widgets de telemetria redimensionáveis e móveis: LEDs de troca de marcha, barras de pedais, pressão de turbo, medidor de combustível, sensores de motor e clima, ângulo e cronômetro de drift, esfera de força G e cronômetros de arrancada para 0-60, 0-100 e quarto de milha. A pressão de turbo se oculta automaticamente em carros aspirados e elétricos. Os sensores de motor e clima exibem potência ao vivo em HP e lb-ft ou BHP e Nm, temperaturas do líquido de arrefecimento e dos discos de freio, saúde do motor, patinação dos pneus, tensão da bateria e temperatura externa.

<p align="center">
  <img src="../../assets/hud-full-telemetry.jpg" alt="Layout completo do HUD de telemetria" width="100%">
</p>

> [!TIP]
> Autores de HUD personalizados podem ler marcha, RPM, temperaturas de freio e flags de assistência diretamente via `NativeTransmission_GetTelemetryV1`. Veja [docs/TELEMETRY_API.md](../../docs/TELEMETRY_API.md).

## Configurações no jogo

Todas as opções ficam em 7 abas do menu de Pausa em VISE Plugins, Native Transmission. As alterações entram em vigor na hora e são salvas em `NativeTransmission.ini`.

| Aba | Opções |
| --- | --- |
| Transmission | Modo de condução, marcha inicial, avanço em marcha lenta, modo Sport, acoplamento e soltura de embreagem, freio motor, caixa reduzida e splitter de caminhões |
| Performance | Launch control e enchimento de turbo, line-lock e burnouts parados, limitador de giro, tom de áudio em neutro, háptica do limitador |
| Exhaust | Estalos e estouros de escapamento, borbulho em desaceleração, chamas e fumaça, abrir e fechar válvulas, volume de motor e escapamento |
| Assists | Perfis de calor e fadiga dos freios, vibração no gatilho, ABS por roda, TCS e ESC Sport ou Completo, desgaste do motor, estol, embreagem automática, troca automática ao telefone |
| HUD and Gauges | 10 estilos de HUD, cores de destaque, ponteiro e texto, fonte do HUD, faixa de badges de status, unidades de velocidade, temperatura e potência imperiais ou métricas, widgets de telemetria |
| HUD Layout | Escala e posição X/Y ao vivo para mostrador principal, velocímetro, luz de troca, pedais, badges de status e bloco de telemetria |
| Controls | Reatribuição ao vivo para controle e teclado, combinação de troca rápida de modo e restauração por configuração |

> [!NOTE]
> Você também pode editar `NativeTransmission.ini` manualmente com o jogo aberto; todas as chaves estão em [NativeTransmission.ini.example](../../NativeTransmission.ini.example). Os registros vão para `vise.log` sob `[NativeTransmission]`.

## Versões

Veja [CHANGELOG.md](../../CHANGELOG.md) para o histórico completo de lançamentos.

<a id="build-from-source"></a>
## Compilar a partir do código-fonte ![Static Badge](https://img.shields.io/badge/Devs-o?color=purple)

Requer Visual Studio 2022 ou mais recente (MSVC C++20) e CMake 3.24 ou mais recente:

```powershell
git clone https://github.com/0xAuro/NativeTransmission.git
cd NativeTransmission
cmake -B build -A x64 -DMT_BUILD_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Copie `build\Release\NativeTransmission.asi` e `NativeTransmission.ini.example` (renomeado para `NativeTransmission.ini`) para `plugins/`.

## Créditos

NativeTransmission se baseia nestes projetos:

- Desenvolvimento e manutenção do NativeTransmission por [@0xAuro](https://github.com/0xAuro).
- [Kerosene](https://github.com/ACDevkit/Kerosene) por ACDevkit (MIT). Acessores de trem de força e ECS, hooks mid-function de telemetria, áudio e freio por roda, launch control, borbulho em desaceleração, pesquisa de chamas e fumaça de escapamento, leitura de turbo e sensores e ideias de transmissão para caminhões pesados (creditando VIper Manual Transmission pela pesquisa anterior de trem de força).
- [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) pelos contribuidores do DriveLab (MIT). Hook de mixer contínuo de volume de escapamento e motor, TCS por roda, Look-Ahead Drift Assist, aquecimento de pneus, esterçamento traseiro e háptica nos gatilhos para aderência, TCS e ABS.
- [Eq-Transmission-control](https://github.com/MonolithBI/Eq-Transmission-control) por MonolithBI (GPL-3.0-or-later). Estrutura independente de plugin C++ para VISE, hooks de SDL3 e teclado, aviso do menu de câmera e tacômetro HUD em ImGui.
- [Manual-6](https://github.com/jackonick/Manual-6) por jackonick (GPL-3.0-or-later). Lógica original de câmbio manual, pesquisa de RVA e offsets do jogo e o design do mostrador `larp-gauge`.
- Ícones de botões de [Kenney Input Prompts](https://kenney.nl/assets/input-prompts) (CC0 1.0 Public Domain), adaptados via [@thyaguster](https://github.com/thyaguster) (MIT).

Veja [CREDITS.md](../../CREDITS.md) para os créditos completos de dependências.

## Licença

GPL-3.0-or-later. Sem afiliação com o detentor dos direitos do jogo. Este repositório não distribui arquivos do jogo, assets, saves ou binários de SDK proprietários. Veja [LICENSE](../../LICENSE).
