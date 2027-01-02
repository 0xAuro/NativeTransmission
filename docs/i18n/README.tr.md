<p align="center">
  <img src="https://raw.githubusercontent.com/0xAuro/NativeTransmission/refs/heads/main/assets/icon.jpg" alt="NativeTransmission Logo" width="100">
</p>

<h1 align="center">NativeTransmission</h1>

<p align="center">
  Manuel ve Gerçek Otomatik (PRNDS) vites, dinamik fren ısınması ve fren zayıflaması, tünel egzoz yankısı, motor aşınması, sürüş destekleri ve 10 farklı HUD tasarımı ekleyen bağımsız <a href="https://github.com/letilav0/VISE">VISE</a> eklentisi. Tüm ayarlar Duraklatma Menüsünden anlık olarak uygulanır.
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
  <a href="README.ru.md">Русский</a> | <a href="README.ko.md">한국어</a> | <a href="README.ja.md">日本語</a> | <a href="README.zh.md">简体中文</a> | <a href="README.zh-tw.md">繁體中文</a> | <strong>Türkçe</strong>
</p>

<div align="center">
<table>
  <tr>
    <td><a href="#kurulum"><strong>Kurulum</strong></a></td>
    <td><a href="#kontroller"><strong>Kontroller</strong></a></td>
    <td><a href="#özellikler"><strong>Özellikler</strong></a></td>
    <td><a href="#oyun-içi-ayarlar"><strong>Oyun içi ayarlar</strong></a></td>
    <td><a href="#build-from-source"><strong>Kaynaktan derleme</strong></a></td>
    <td><a href="#emeği-geçenler"><strong>Emeği geçenler</strong></a></td>
  </tr>
</table>
</div>

## Kurulum

Windows 10 veya 11 x64, desteklenen sürüm `1.0.2.1` ve [VISE](https://github.com/letilav0/VISE) `v1.2.0+` (ABI 1.10 veya üzeri) gerektirir.

1. [Releases](https://github.com/0xAuro/NativeTransmission/releases) sayfasından `NativeTransmission-vX.Y.Z.zip` dosyasını indirin.
2. `NativeTransmission.asi` ve `NativeTransmission.ini` dosyalarını `plugins/` klasörüne çıkarın.
3. *İsteğe bağlı:* Araç bazlı gerçekçi ayarlar ve ek yol tutuş fiziği için [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) modunu `mods/` klasörüne kurabilirsiniz. İki mod başlangıçta birbirini algılar ve çakışan seçenekleri otomatik olarak kapatır.

## Kontroller

Varsayılan olarak kontrolcü ve klavye aynı anda çalışır. Duraklatma Menüsünde VISE Plugins, Native Transmission, Controls altından her tuşu canlı olarak yeniden atayabilirsiniz.

<p align="center">
  <img src="../../assets/controls.png" alt="NativeTransmission kontrol tablosu" width="100%">
</p>

## Özellikler

### Şanzıman modları

İstediğiniz zaman üç sürüş modu arasında geçiş yapın.

- **Varsayılan Otomatik (Native Auto).** Oyunun standart şanzımanına dokunmaz.
- **Gerçek Otomatik (Real Auto).** Oran tabanlı rölanti yürümesi, Sport modunda güç bandını koruma, hızlı geçişler, Park kilidi ve sürekli yanan geri vites lambalarıyla P, R, N, D ve S seçicisi ekler.
- **Manuel.** 1. vites ile geri vites arasında Boş (N), debriyaj tokatlama, devir koruma, tahrik tekerleklerinde motor freni ile ağır kamyonlar için takviye (range/splitter) vites ve Jake freni dahil tam vites kontrolü sunar.

NPC diyalog komutları ortak vites tuşlarına göre önceliklidir; böylece selam verirken veya kışkırtırken yanlışlıkla vites düşürmezsiniz. Telefonda Otomatik Geçiş, arama sırasında Manuel modu Native Auto moduna alır ve telefonu kapattığınızda tekrar Manuel moda döner.

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/park-gear.jpg" alt="Gerçek Otomatik PRNDS ve Park vitesi" width="100%"><br>
      <sub><b>Gerçek Otomatik ve Park.</b> Rölanti yürümesi, Sport modu ve sürekli geri vites lambaları.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/idle-creep-brake.jpg" alt="Rölanti yürümesi ve fren lambaları" width="100%"><br>
      <sub><b>Manuel ve rölanti yürümesi.</b> 1. vites ile geri vites arası boş, debriyaj kavrama noktası ve yokuşta kayma.</sub>
    </td>
  </tr>
</table>
</div>

---

### Fren ısınması ve zayıflaması

Fren sıcaklığı aracın anlık ağırlığı, hızı, fren basıncı, dış hava sıcaklığı, yağmur ve ıslak yol sıçramasına göre ölçeklenir. Isı kapasitesi, ışıma ve zayıflama eşikleri [Brembo Karbon Seramik ve Dökme Demir disk verilerini](https://www.brembo.com/en/motorsport/50motorsport/innovation-carbon-ceramic-disc) temel alır. Ön ve arka diskler her aracın anlık AWD, RWD veya FWD fren dağılımına göre farklı hızlarda ısınır. Sert frenleme diskleri kor rengine getirir, sol tetikte titreşim başlatır, HUD sıcaklık uyarısını yakar ve hava akışı onları soğutana kadar durma gücünü düşürür.

#### Çekişe göre fren dağılımı ve disk profilleri

Assists sekmesinden bir disk profili seçin (Native Auto varsayılan kalır):

- **Karbon Seramik.** Yüksek ısı kapasitesi ve en hızlı soğuma. Zayıflama 780°C / 1436°F değerinde başlar ve fren gücünü en az %75 seviyesinde tutar.
- **Dökme Demir (Cadde).** Cadde ve pist için dengeli yapı. Zayıflama 500°C / 932°F değerinde başlar ve fren gücünü en az %50 seviyesinde tutar.
- **Yüksek Isı Tutma.** Çabuk ısınan ve ısıyı uzun süre tutan ince disk profili. Zayıflama 380°C / 716°F değerinde başlar ve fren gücü %30 seviyesine kadar düşer.

<div align="center">

| Çekiş | Ön fren payı | Arka fren payı | Arka disk kütlesi |
| :--- | :---: | :---: | :---: |
| AWD | %63 | %37 | Önün %65'i |
| RWD | %66 | %34 | Önün %65'i |
| FWD | %70 | %30 | Önün %62'si |
| Motosiklet | %78 | %22 | Önün %50'si |
| Ağır kamyon (6-8 tekerlek) | %45 | %55 | Önün %85'i |

</div>

#### Hava durumu ve ortam sıcaklığı soğuması

Mod, dış hava sıcaklığını oyundan canlı olarak okur; bu nedenle günün saati, hava değişimi, rakım veya kar modları hava soğutmasını sürekli etkiler. Hareket halindeyken ıslak soğuma en güçlü nem kaynağını kullanır: hafif yağmur, su birikintileri veya sağanak. Bu ıslak soğuma bonusu mevcut hava sıcaklığı oranının üzerine eklenir. Aşağıdaki tabloda `>=` büyük veya eşit, `<=` küçük veya eşit anlamına gelir.

<div align="center">

| Koşul | Karbon Seramik | Dökme Demir (Cadde) | Yüksek Isı Tutma |
| :--- | :---: | :---: | :---: |
| Sıcak hava (>= 38°C / >= 100°F), kuru | 0.95x | 0.95x | 0.95x |
| Normal hava (20°C - 30°C / 68°F - 86°F), kuru | 1.00x | 1.00x | 1.00x |
| Soğuk hava (<= 10°C / <= 50°F), kuru | 1.05x - 1.09x | 1.05x - 1.09x | 1.05x - 1.09x |
| Hafif yağmur (hava sıcaklığına eklenir) | +%8 | +%6 | +%4 |
| Hareket halinde su birikintileri (hava sıcaklığına eklenir) | +%11 | +%8 | +%6 |
| Sağanak yağmur (hava sıcaklığına eklenir) | +%15 | +%12 | +%8 |
| Sığ dere veya su basmış yol geçişi (açık veya yağmurlu) | 2.50x'e kadar | 2.50x'e kadar | 2.50x'e kadar |
| Örnek: soğuk hava (5°C / 41°F) ve sağanak yağmur | 1.23x | 1.20x | 1.16x |

</div>

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-front.jpg" alt="Önce ön diskler kor rengine dönerken BRK FADE HUD göstergesi yanıyor" width="100%"><br>
      <sub><b>İlk sert frenleme.</b> Arka diskler serin kalırken önce ön diskler kızarır.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/brake-heat-track.jpg" alt="Uzun pist sürüşü sonrası ön ve arka diskler kızarmış" width="100%"><br>
      <sub><b>Uzun pist temposu.</b> Fren zayıflaması başladıkça arka diskler de araca göre sıcaklığa yetişir.</sub>
    </td>
  </tr>
</table>
</div>

---

### Egzoz dinamiği ve tünel yankısı

Egzoz patlamaları, çıtırtılar ve alevli geri tepmeler aracın motor ses kanalı üzerinden yönlendirilir; böylece tüneller, alt geçitler ve dar sokaklar düz harici ses yerine gerçek mekânsal yankı ekler. Saniyede on kez yapılan ışın taramaları yakındaki tavan ve duvarları ölçerek yankıyı, vuruşu ve bas derinliğini yumuşak bir doğrusal olmayan eğride ölçekler. Hafif çıtırtılar kuru kalır, orta patlamalar doğal biçimde açılır, tam geri tepmeler en güçlü etkiyi verir.

- **Patlamalar ve gaz kesme hırıltısı.** Patlama sayısı, zamanlama, minimum devir ve ek alev ya da duman ayarlanabilir.
- **Egzoz valfleri ve ses seviyesi.** Sport veya Manuel modda valfleri açarak +3.5 dB kazanın ve sürekli egzoz sesini +8.0 dB'ye kadar ayarlayın.

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-tunnel.jpg" alt="Mekânsal yankılı tünel içinde egzoz alevi ve patlama" width="100%"><br>
      <sub><b>Tünel içinde geri tepme.</b> Patlamalar, gümlemeler ve alevler tünellerde ve alt geçitlerde yankılanır.</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../assets/exhaust-reverb-diagram.jpg" alt="Doğrudan ses, erken yansımalar ve tünel yankısıyla motor ses kanalı yönlendirmesini gösteren akustik şema" width="100%"><br>
      <sub><b>Motor ses kanalı yönlendirmesi.</b> Geri tepmeler düz çalmak yerine gerçek duvar yansımalarını ve yankı sönümünü devralır.</sub>
    </td>
  </tr>
</table>
</div>

#### Egzoz akustik ön ayarları ve tepkisi

Aşağıdaki eğriyi ölçeklemek için Exhaust sekmesinden bir ön ayar seçin:

- **Hafif (0.55x).** Fabrika çıkışına yakın bir ses için hafif tünel yansıması ve bas düşüşü.
- **Gerçekçi (1.00x).** Dengeli mekânsal yankı ve vuruş (aşağıdaki tablo değerleri).
- **Yüksek (1.35x).** Güçlü tünel yankısı ve daha derin patlama vuruşu (+24 dB ve -380 cent ile sınırlı).

<div align="center">

| Ortam | Kapalılık | Doğrudan / Yansıma | Yankı gönderimi | Bas düşüşü |
| :--- | :---: | :---: | :---: | :---: |
| Açık yol | 0.00 | 0 dB / 0 dB | 1.0x | 0 cent |
| Tek duvar | 0.20 | +0.8 dB / +6.8 dB | 2.4x | -60 cent |
| Dar sokak | 0.40 | +1.6 dB / +9.6 dB | 3.8x | -120 cent |
| Üst geçit altı | 0.70 | +2.8 dB / +13.8 dB | 5.9x | -210 cent |
| Tünel veya garaj | 1.00 | +4.0 dB / +18.0 dB | 8.0x | -300 cent |

</div>

---

### Motor aşınması

Normal sürüş ve vites büyütme hiçbir aşınma yaratmaz; her vites değişimi aşınma sayacını sıfırlar. Manuel modda uzun süreli zorlama kaputtan duman çıkana kadar motor sağlığını düşürür, ancak araç rastgele patlamasın diye %10 tabanında durur. Aşınma isteğe bağlıdır ve Assists sekmesinde 0.1x ile 5.0x arasında ayarlanabilir.

<p align="center">
  <img src="../../assets/engine-wear.jpg" alt="Uzun süre kesicide tutma sonrası gündüz duman çıkaran motor ve Engine and Climate Sensors üzerinde ENG 69%" width="100%"><br>
  <sub><b>Zorlamadan kaynaklı motor aşınması.</b> Uzun süre kesicide tutmak ve hatalı vites küçültmek motoru duman çıkarana kadar yıpratır.</sub>
</p>

#### Aşınma tetikleyicileri (1.0x ölçeğinde)

<div align="center">

| Tetikleyici | Tolerans | Aşınma | Notlar |
| :--- | :---: | :---: | :--- |
| Normal sürüş ve vites geçişleri | Yok | %0 | Her vites değişiminde sıfırlanır; en üst vites muaf |
| Kesicide tutma | 3.5 sn | %0.8 / sn | 10 sn içinde 1.6x'e çıkar; Soft 0.55x, Hard 1.15x |
| Boşta veya debriyajda gaz verme | 2.5 sn | %0.92 / sn | 10 sn içinde 1.6x'e çıkar |
| Mekanik aşırı devir (> %122) | 0.5 sn | %1.2 - %2.4 / sn | Aşırı devirle orantılı artar |
| Aşırı devirle vites küçültme | Yok | %0.25 - %1.5 | Reddedilen küçültme %0.2 dişli sürtmesi ekler |
| Giderken geri vitese zorlama (> 5 mph) | Yok | %0.3 - %1.8 | İleri hızla orantılı artar |
| Sıcak soğutma suyu (> 105°C / 221°F) | Yok | 1.0x - 1.5x | 130°C / 266°F değerine kadar kesici aşınmasını çarpar |

</div>

---

### Performans ve sürüş destekleri

- **Kalkış kontrolü ve lastik yakma.** Turbo doldurmalı Classic, Sport veya Aggressive kalkış kontrolü ile çift pedal veya line-lock sabit lastik yakma seçenekleri.
- **Tekerlek bazlı ABS, TCS, ESC ve PSP.** Viraj fren kontrolü, gazda kayma koruması ve canlı HUD göstergeleriyle Sport veya Full müdahale seviyesi.
- **Kontrolcü tetik titreşimi.** Araç ve vitese göre ölçeklenen kesici vites değiştirme uyarıları ile fren zayıflaması için üç seçilebilir sol tetik titreşim deseni.
- **DriveLab ile birlikte çalışma.** [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) NativeTransmission ile birlikte kurulduğunda lastik ısısı, arka aks yönlendirme ve drift desteği gibi ortak seçenekler otomatik gizlenir ve kontrol DriveLab'e bırakılır.

---

### HUD ve telemetri

Hem ana devir saatini hem de tüm telemetri kartlarını anlık olarak giydiren 10 gösterge stilinden birini seçin. Vurgu, ibre ve metin renklerini değiştirebilir, 5 yazı tipi arasında geçiş yapabilir, durum rozetlerini (`ABS`, `TCS`, `ESC`, `PSP`, `LC READY`, `BRK FADE`) açıp kapatabilir ve değişiklikleri Duraklatma Menüsünde canlı önizleyebilirsiniz.

<p align="center">
  <img src="../../assets/hud-designs.png" alt="NativeTransmission 10 HUD tasarımı" width="100%">
</p>

Ölçeklenebilir ve taşınabilir 8 telemetri bileşeninden istediklerinizi açın: Vites Işığı LED'leri, Pedal Çubukları, Turbo Basıncı, Yakıt Göstergesi, Motor ve İklim Sensörleri, Drift Açısı ve Sayacı, G-Kuvveti Küresi ve 0-60, 0-100 ile çeyrek mil Drag Sayaçları. Turbo Basıncı atmosferik ve elektrikli araçlarda otomatik olarak gizlenir. Motor ve İklim Sensörleri canlı HP/lb-ft veya BHP/Nm gücünü, soğutma suyu ve fren diski sıcaklıklarını, motor sağlığını, lastik kaymasını, akü voltajını ve dış hava sıcaklığını gösterir.

<p align="center">
  <img src="../../assets/hud-full-telemetry.jpg" alt="Tam telemetri HUD düzeni" width="100%">
</p>

> [!TIP]
> Özel HUD geliştiricileri canlı vites, devir, fren sıcaklıkları ve destek bit bayraklarını doğrudan `NativeTransmission_GetTelemetryV1` üzerinden okuyabilir. Bkz. [docs/TELEMETRY_API.md](../../docs/TELEMETRY_API.md).

## Oyun içi ayarlar

Tüm seçenekler Duraklatma Menüsünde VISE Plugins, Native Transmission altındaki 7 sekmede yer alır. Değişiklikler anında uygulanır ve `NativeTransmission.ini` dosyasına kaydedilir.

| Sekme | Seçenekler |
| --- | --- |
| Transmission | Sürüş modu, başlangıç vitesi, rölanti yürümesi, Sport modu, debriyaj kavrama ve tokatlama, motor freni, ağır kamyon range ve splitter |
| Performance | Kalkış kontrolü ve turbo doldurma, line-lock ve sabit lastik yakma, devir kesici, boşta gaz sesi tonu, kesici titreşimi |
| Exhaust | Egzoz patlamaları, gaz kesme hırıltısı, alev ve duman, egzoz valfleri açma/kapama, motor ve egzoz ses seviyesi |
| Assists | Fren ısınması ve zayıflama profilleri, zayıflama tetik titreşimi, tekerlek bazlı ABS, Sport ve Full TCS/ESC, motor aşınması, stop etme, otomatik debriyaj, telefonda otomatik geçiş |
| HUD and Gauges | 10 HUD tasarımı, vurgu/ibre/metin renkleri, HUD yazı tipi, durum rozet şeridi, hız/sıcaklık ve emperyal veya metrik güç birimleri, telemetri bileşenleri |
| HUD Layout | Ana gösterge, hız göstergesi, vites ışığı, pedallar, durum rozetleri ve toplu telemetri bloğu için canlı ölçek ve X/Y konumu |
| Controls | Canlı kontrolcü ve klavye tuş atama, el bırakmadan mod değiştirme kombinasyonu ve ayar bazlı varsayılana sıfırlama |

> [!NOTE]
> Oyun çalışırken `NativeTransmission.ini` dosyasını elle de düzenleyebilirsiniz; tüm anahtarlar [NativeTransmission.ini.example](../../NativeTransmission.ini.example) dosyasında listelenmiştir. Günlükler `vise.log` içinde `[NativeTransmission]` başlığı altında kaydedilir.

## Sürümler

Tam sürüm geçmişi için [CHANGELOG.md](../../CHANGELOG.md) dosyasına bakın.

<a id="build-from-source"></a>
## Kaynaktan derleme ![Static Badge](https://img.shields.io/badge/Devs-o?color=purple)

Visual Studio 2022 veya üzeri (MSVC C++20) ve CMake 3.24 veya üzeri gerekir:

```powershell
git clone https://github.com/0xAuro/NativeTransmission.git
cd NativeTransmission
cmake -B build -A x64 -DMT_BUILD_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

`build\Release\NativeTransmission.asi` ve `NativeTransmission.ini.example` (`NativeTransmission.ini` olarak yeniden adlandırılmış) dosyalarını `plugins/` içine kopyalayın.

## Emeği geçenler

NativeTransmission şu projeler üzerine inşa edilmiştir:

- NativeTransmission geliştirme ve bakımı: [@0xAuro](https://github.com/0xAuro).
- ACDevkit tarafından [Kerosene](https://github.com/ACDevkit/Kerosene) (MIT). Aktarma organı ve ECS erişimcileri, fonksiyon ortası telemetri, ses ve tekerlek bazlı fren kancaları, kalkış kontrolü, gaz kesme hırıltısı, egzoz alev ve duman araştırması, turbo ve sensör okumaları ile ağır kamyon şanzıman fikirleri (üst akış aktarma araştırması için VIper Manual Transmission'a teşekkürler).
- DriveLab katkıcıları tarafından [DriveLab](https://codefloe.com/eswrg1243124srg/DriveLab) (MIT). Sürekli egzoz ve motor ses mikseri kancası, tekerlek bazlı TCS, Look-Ahead Drift Assist, lastik ısısı, arka tekerlek yönlendirmesi ve tutuş, TCS ile ABS için tetik titreşimleri.
- MonolithBI tarafından [Eq-Transmission-control](https://github.com/MonolithBI/Eq-Transmission-control) (GPL-3.0-or-later). Bağımsız VISE C++ eklenti düzeni, SDL3 ve klavye kancaları, kamera menüsü istemi ve ImGui devir göstergesi HUD.
- jackonick tarafından [Manual-6](https://github.com/jackonick/Manual-6) (GPL-3.0-or-later). Özgün manuel şanzıman mantığı, oyun RVA ve offset araştırması ve `larp-gauge` kadran tasarımı.
- Tuş simgeleri [Kenney Input Prompts](https://kenney.nl/assets/input-prompts) (CC0 1.0 Public Domain) kaynağından alınmış ve [@thyaguster](https://github.com/thyaguster) (MIT) aracılığıyla uyarlanmıştır.

Tüm bağımlılık bilgileri için [CREDITS.md](../../CREDITS.md) dosyasına bakın.

## Lisans

GPL-3.0-or-later. Oyunun hak sahibiyle bağlantısı yoktur. Bu depo hiçbir oyun dosyası, varlık, kayıt dosyası veya tescilli SDK ikili dosyası barındırmaz. Bkz. [LICENSE](../../LICENSE).
