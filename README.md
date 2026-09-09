# Titresim Anomali Dedektoru

> 🚧 **Durum: Asama 6 / 7** — iki FreeRTOS gorevi + kuyruk, statik olusturma.
> Cikarim hatti `core/vad_pipeline.c` icinde TEK yerde: vad_sim ve ESP32
> gorevi ayni fonksiyonu cagirir. **69 test yesil.**

ESP32 uzerinde FreeRTOS ile calisan, INT8 quantized autoencoder kullanarak
donen makinelerde titresim anomalisi tespit eden kestirimci bakim projesi.

## Yaklasim

Fiziksel donanim kullanilmamaktadir. Dogrulama iki katmanlidir:

| Katman | Ne kanitlar |
|---|---|
| **macOS host + Unity** | Sinyal isleme, INT8 quantization ve anomali mantiginin dogrulugu |
| **Wokwi ESP32** | Ayni kodun FreeRTOS altinda, iki gorev ve bir kuyrukla, dinamik bellek kullanmadan kostugu |

Algoritmik hata ayiklama host'ta yapilir; Wokwi yalnizca hedefe entegrasyon kanitidir.

## Sonuclar (7-katlamali capraz dogrulama, 49 saglikli kayit)

Egitim yalnizca saglikli kayitlarla yapildi; model hicbir ariza ornegi gormedi.
Esik, saglikli dogrulama setinden hedef yanlis alarm oranina gore secildi.
Degerlendirme KAYIT bazlidir ve cihazdaki histerezis kuralini kullanir.

### Iki calisma noktasi

| Kural | Yanlis alarm | Imbalance | H-misalignment |
|---|---|---|---|
| Duyarli (2 ardisik pencere) | 8.2% | **84.6%** | **57.1%** |
| **Muhafazakar (3 ardisik pencere)** | **2.0%** | 78.5% | 43.7% |
| RMS 3-sigma baseline | 14.3% | 65.9% | 17.5% |

Autoencoder, baseline'i DAHA DUSUK yanlis alarm oraninda her iki ariza tipinde
de gecti; zor olan eksen kacikligi sinifinda fark 3.3 kat.

### Olculen, reddedilen fikirler

Her biri hipotez olarak kuruldu, ayni capraz dogrulama ile olculdu ve
sonuc iyilestirmedigi icin firmware'e ALINMADI:

| Fikir | Gerekce | Sonuc |
|---|---|---|
| Frekans alani oznitelikleri (1x/2x/3x harmonik) | Balanssizlik 1x, eksen kacikligi 2x harmonikte yasar | 256 orneklik pencerede cozunurluk 3.9 Hz - harmonikleri ayirmaya yetmiyor. Oznitelik sayisi 8->14 cikinca asiri ogrenme. FFT firmware'e girmedi. |
| Genlik ozniteliklerine log donusumu | rms/p2p birkac buyukluk mertebesine yayiliyor | Yanlis alarm 8.2% -> 12.2%, tespit dustu |
| Zayif ozniteligi (crest) atmak | Tek degiskenli ayrimi yalnizca 0.16 sigma | Tespit 84.6% -> 70.0% DUSTU: crest tek basina zayif ama kombinasyonda bilgi tasiyor |
| Darbogazi 2 veya 6 yapmak | Kapasite taramasi | Ikisi de daha kotu; 4 optimal |

### INT8 nicemleme

| | |
|---|---|
| Mimari | 8 -> 8 -> 4 -> 8 -> 8 |
| Parametre | 220 |
| Flash | **304 bayt** (agirlik int8 + bias int32) |
| Sema | per-tensor affine; agirliklar simetrik, aktivasyonlar asimetrik |
| Float -> INT8 siralama korunumu | Spearman **0.990** |

Python'daki nicemlenmis modelin ciktisi ile C implementasyonunun ciktisi
24 golden vektor uzerinde **birebir ayni** (192 int8 degerinin tamami).
Bu esitlik `test/test_golden.c` ile her `make test` kosusunda dogrulanir.

Kalibrasyonda persentil kirpmasi (%99.9 / %99.99) denendi ve daha kotu
cikti (Spearman 0.990 -> 0.946); min/max kaldi.

### Bulgular ve sinirlar

- **x ekseni cikarildi.** Doz-yanit testi (6g-35g yuk taramasi) x eksenindeki
  farkin yukle olceklenmedigini, basamak seklinde oldugunu gosterdi - fiziksel
  bir ariza imzasi degil, olasilikla kayit duzenegi farki. Cikarilinca
  performans artti.
- **Eksen kacikliginin ~yarisi kaciriliyor.** MPU6050'nin ~1 kHz bant genisligi
  bu ariza tipi icin sinirli kaliyor.
- Katlamalar arasi standart sapma +/-16-20 puan: 49 saglikli kayit az.
  En dogrudan iyilestirme yolu daha fazla saglikli veri.

## Tasarim kurallari

- `core/` altinda **dinamik bellek yok**. Moduller bellek ayirmaz; depolamayi cagiran taraf verir.
- `core/` donanimdan ve isletim sisteminden **tamamen bagimsizdir** (`Arduino.h`, `freertos/*`, `malloc`, `printf` kullanilmaz).
- Her modul once **API sozlesmesi (.h)**, sonra **kirmizi test**, sonra implementasyon seklinde yazilir.
- Cikarim hatti (`vad_pipeline`) TEK yerde tanimlidir. Host simulatoru ve
  ESP32 gorevi ayni fonksiyonu cagirir; kopyalanmis hat kabul edilmez.

## Uctan uca calisma (make sim)

`sim/vad_sim.c`, cihazda kosacak zincirin AYNISINI host'ta calistirir - tek fark
verinin sensor yerine dosyadan gelmesi. Ayni `core/` kaynaklari, ayni
`model_data.h`, dinamik bellek yok.

```
$ make sim
model: 8-8-4-8-8 INT8 (220 parametre, 304 bayt) | esik 0.2272 | alarm icin 2 ardisik pencere
----------------------------------------------------------------------
saglikli_29.4912Hz.csv
  pencere 38 | hata ort 0.0508  maks 0.2096 | esik 0.2272 | esik ustu 0
  zaman cizgisi: ......................................
  KARAR: sessiz

imbalance_35g_29.9008Hz.csv
  pencere 38 | hata ort 1.1393  maks 3.5702 | esik 0.2272 | esik ustu 30
  zaman cizgisi: !AAAAAAAAAAAAAA.!AAAAAAAAAAAAAAAAAAAAA
  KARAR: >>> ALARM <<<  (pencere 2'de tetiklendi)
```

Demo izleri (~29-30 Hz, yani ayni devirde) repoda: hiz farki degil ariza
durumu olculsun diye. Saglikli ve arizali arasindaki yeniden uretim hatasi
farki 15-25 kat; alarm 2 pencerede, yaklasik 380 ms icinde tetikleniyor.

## Bellek butcesi (ESP32'de olculdu)

Baglanmis ELF'ten okundu, tahmin degil - ayrinti: [docs/MEMORY_BUDGET.md](docs/MEMORY_BUDGET.md)

| | Dedektorun payi |
|---|---|
| Kod | ~2 360 B |
| INT8 model | 304 B |
| Statik RAM (dedektor) | 3 208 B |
| FreeRTOS (2 gorev + kuyruk) | 8 356 B |
| Dinamik tahsis | **yok** |

Toplam firmware: RAM %7.6, Flash %24.5 (buyuk kismi Arduino framework).

## Kurulum

```
make fetch-unity   # Unity test framework'unu test/unity/ altina indirir (bir kez)
make test          # tum birim testlerini derler ve kosar
make clean
```

Python tarafi icin:

```
python3 -m venv .venv
.venv/bin/python -m pip install numpy scipy
```

## Klasor yapisi

```
core/        donanimsiz saf C99 - hem firmware hem host testleri derler
firmware/    ESP32'ye ozgu her sey (PlatformIO + Wokwi)
test/        macOS host birim testleri (Unity)
ml/          NumPy tabanli egitim ve INT8 export hatti
sim/         core/'u CSV uzerinde kosturan native simulator
docs/        mimari, bellek butcesi, test plani
```

## Lisans

MIT — bkz. [LICENSE](LICENSE). Unity test framework'u kendi MIT lisansiyla
`test/unity/LICENSE.txt` altinda dagitilir.
