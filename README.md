# Titresim Anomali Dedektoru

[![CI](https://github.com/MehmetFatihSk/vibration-anomaly-detector/actions/workflows/ci.yml/badge.svg)](https://github.com/MehmetFatihSk/vibration-anomaly-detector/actions/workflows/ci.yml)

ESP32 uzerinde FreeRTOS ile calisan, **1.5 KB'lik 5 modelli INT8 autoencoder
toplulugu** kullanarak
donen makinelerde titresim anomalisi tespit eden kestirimci bakim projesi.

Model, gercek bir laboratuvar duzeneginden kaydedilmis
[MAFAULDA](https://www02.smt.ufrj.br/~offshore/mfs/) veri setiyle egitildi -
sentetik veri kullanilmadi.

> **Durum: Asama 6 / 7.** Algoritma, model ve firmware hazir; **81 test yesil**.
> Gorev mantigi da host'ta test ediliyor. Kalan: hedefte yigin ve jitter olcumu
> (bu iki deger su an tahmindir ve oyle isaretlenmistir).

---

## Sonuclar

7-katlamali capraz dogrulama, 49 saglikli kayit, **uc farkli rastgele tohumun
ortalamasi**. Egitim yalnizca saglikli verilerle yapildi; model hicbir ariza
ornegi gormedi. Degerlendirme KAYIT bazlidir ve cihazdaki histerezis kuralini
kullanir.

| Yontem | Yanlis alarm | Imbalance | H-misalignment |
|---|---|---|---|
| RMS 3-sigma baseline | 10.2% ±2.9 | 64.7% ±0.9 | 15.3% ±1.5 |
| Tek autoencoder | 7.5% ±1.0 | 78.9% ±2.4 | 53.7% ±6.0 |
| **5 modelli topluluk** | **7.5% ±1.0** | **85.6% ±1.2** | **58.2% ±0.2** |

Autoencoder, baseline'i **daha dusuk** yanlis alarm oraninda her iki ariza
tipinde de gecti; zor olan eksen kacikligi sinifinda fark **3.8 kat**.

### Neden uc tohum ortalamasi

49 kayitla egitilen bir model rastgele baslangica belirgin sekilde duyarli:
tek modelde eksen kacikligi tespiti tohuma gore **±6 puan** oynuyor. Tek bir
kosunun sonucunu raporlamak, sansli tohumu raporlamak olurdu.

Toplulugun asil degeri de burada: sapmayi 6.0'dan **0.2'ye** dusuruyor. Tek
modelin ancak sansli bir tohumda verdigi sonucu her seferinde veriyor.

### Olcum metodolojisinde duzeltilen bir hata

Ilk topluluk olcumu **veri sizdiriyordu**: katman k test edilirken toplulukta
yer alan modeller, egitimlerinde o katmanin kayitlarini gormus oluyordu. Bu,
yanlis alarmi yapay olarak %8.2'den %4.1'e dusuruyordu.

Duzeltildi (`ml/13_ensemble_clean.py`): topluluk uyeleri artik ayni egitim
setiyle, yalnizca farkli rastgele tohumlarla egitiliyor; hicbir uye test
katmanini gormuyor. Yukaridaki rakamlar duzeltilmis olculerdir.

### Sinirlar - dogrudan soylemek gerekirse

- **Eksen kacikligini ~%58 yakaliyoruz.** MPU6050'nin ~1 kHz bant genisligi
  bu ariza tipi icin yetersiz kaliyor.
- **Yanlis alarm orani saha icin yuksek** (%7.5). Sahadaki sistemler makine
  basina temel cizgi ogrenir; biz 12-61 Hz arasindaki 49 kaydi tek bir
  "normal" tanimina sikistirdik. Yanlis alarmin asil kaynagi bu.
- **Egitim verisi 49 kayitla sinirli.** MAFAULDA'nin saglikli sinifinin
  tamami budur; daha fazla indirmek egitim setini buyutmez.

## Uctan uca calisma

`sim/vad_sim.c`, cihazda kosacak zincirin AYNISINI host'ta calistirir - tek
fark verinin sensor yerine dosyadan gelmesi.

```
$ make sim
model: 5 modelli topluluk, 8-8-4-8-8 INT8 (1520 bayt) | esik 0.5400

saglikli_29.4912Hz.csv
  pencere 38 | hata ort 0.0822  maks 0.2238 | esik ustu 0
  zaman cizgisi: ......................................
  KARAR: sessiz

imbalance_35g_29.9008Hz.csv
  pencere 38 | hata ort 2.2970  maks 8.1847 | esik ustu 29
  zaman cizgisi: ......!AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
  KARAR: >>> ALARM <<<  (pencere 7'de tetiklendi)
```

Demo izleri ayni devirde (~29-30 Hz) secildi ki fark hizdan degil ariza
durumundan gelsin.

**Guvenlik payi:** saglikli kayitlarin tepe hatasi esigin %43'unde kaliyor.
Tek modelde bu oran %92'ydi - yani bir saglikli kayit yanlis alarma kil payi
uzaktaydi. Topluluk bu payi yaklasik yedi kat genisletti.

---

## Dogrulama stratejisi

Fiziksel donanim kullanilmadi. Dogrulama uc katmanlidir:

| Katman | Neyi kanitlar |
|---|---|
| **81 birim testi** (Unity, ASan + UBSan) | Her modulun sozlesmesine uydugunu |
| **Uctan uca golden test** | C'nin Python ile **ayni sayilari** urettigini |
| **ESP32 derlemesi + ELF olcumu** | Kodun hedefe sigdigini ve kaynak butcesini |

En kritik test `test_pipeline.c`: alti gercek MAFAULDA penceresini ham
ornekten hata degerine kadar gecirip Python referansiyla karsilastirir.
Gecmesi, "egittigim model cihazda da ayni karari veriyor" demektir.

Ayrintilar: [docs/TEST_PLAN.md](docs/TEST_PLAN.md)

---

## Bellek butcesi (ELF'ten olculdu)

| | Bayt |
|---|---|
| Dedektor kodu | ~2 360 |
| INT8 model (5 uye) | **1 520** |
| Dedektor tamponlari | 3 208 |
| FreeRTOS (2 gorev + kuyruk) | 8 356 |
| **Toplam RAM** | **33 372** (%10.2) |
| **Dinamik tahsis** | **yok** |

Ayrintilar: [docs/MEMORY_BUDGET.md](docs/MEMORY_BUDGET.md)

---

## Tasarim kurallari

Bu kurallar `tools/check_rules.py` ile **her CI kosusunda denetlenir** -
ihlal edilirse CI duser.

- `core/` altinda **dinamik bellek yok**. Moduller bellek ayirmaz; depolamayi
  cagiran verir. Bu bir soz degil, API'nin yapisal ozelligi.
- `core/` donanimdan ve isletim sisteminden **tamamen bagimsizdir**
  (`Arduino.h`, `freertos/*`, `stdio.h` kullanilmaz).
- Cikarim hatti (`vad_pipeline`) **tek yerde** tanimlidir; host simulatoru ve
  ESP32 gorevi ayni fonksiyonu cagirir.
- Her modul once **API sozlesmesi (.h)**, sonra **kirmizi test**, sonra
  implementasyon seklinde yazilir.

Mimari ve tasarim gerekceleri: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)

---

## Kurulum

```bash
make test                      # 81 birim testi (Unity, ASan + UBSan)
make sim                       # uctan uca simulasyon
python3 tools/check_rules.py   # mimari kural denetimi
```

ESP32 firmware icin ([PlatformIO](https://platformio.org/) gerekir):

```bash
pio run                        # derle
pio run --target size          # bellek kullanimi
```

Model egitimini yeniden uretmek icin:

```bash
python3 -m venv .venv
.venv/bin/python -m pip install numpy scipy
.venv/bin/python ml/01_extract.py      # veri seti indirildikten sonra
.venv/bin/python ml/02_preprocess.py
.venv/bin/python ml/03_train_autoencoder.py
.venv/bin/python ml/14_train_ensemble.py
.venv/bin/python ml/15_export_ensemble.py
```

Veri seti (~4 GB) repoda degildir; `ml/dataset_checksums.txt` indirilen
arsivlerin SHA-256 ozetlerini tutar.

---

## Klasor yapisi

```
core/        donanimsiz saf C99 - hem host testleri hem ESP32 derler
firmware/    ESP32'ye ozgu her sey (HAL, FreeRTOS gorevleri, model verisi)
test/        Unity birim testleri + Python'dan uretilen golden veriler
ml/          veri hatti, NumPy autoencoder egitimi, INT8 export
sim/         core/'u iz dosyalari uzerinde kosturan host simulatoru
tools/       mimari kural denetimi
docs/        mimari, bellek butcesi, test plani
```

---

## Lisans

MIT — bkz. [LICENSE](LICENSE). Unity test framework'u kendi MIT lisansiyla
`test/unity/LICENSE.txt` altinda dagitilir. MAFAULDA veri seti UFRJ
tarafindan yayinlanmaktadir.
