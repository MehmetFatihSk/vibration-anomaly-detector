# Test Plani

## Uc dogrulama katmani

| Katman | Arac | Neyi kanitlar |
|---|---|---|
| Birim testleri | Unity, macOS/Linux | Her modulun sozlesmesine uydugunu |
| Uctan uca golden | Unity + Python referansi | C'nin Python ile AYNI sayilari urettigini |
| Simulasyon | `vad_sim` | Gercek MAFAULDA kayitlarinin dogru siniflandirildigini |

Buna ek olarak `tools/check_rules.py` mimari kurallari (dinamik bellek
yok, `core/` donanimdan bagimsiz) her CI kosusunda denetler.

## Test dosyalari

| Dosya | Test | Kapsam |
|---|---|---|
| `test_ring_buffer.c` | 11 | Sarma, uzerine yazma, kronolojik sira, sinir degerleri |
| `test_features.c` | 10 | rms/p2p/crest/zcr, elle hesaplanmis beklenen degerlerle |
| `test_quant.c` | 11 | Yuvarlama kurali, doygunluk, NaN/sonsuz, gidis-donus hatasi |
| `test_model.c` | 11 | Dense katman: zero_point, yeniden olcekleme, ReLU tabani |
| `test_anomaly.c` | 14 | MSE, cift esik histerezisi, ardisik pencere sayimi |
| `test_golden.c` | 6 | Katmanlarin Python ile bit-exact esitligi (24 vektor) |
| `test_pipeline.c` | 7 | **Ham pencereden hata degerine kadar tum hat** (6 pencere) |
| `test_task_logic.c` | 11 | Jitter takibi, dusen ornek sayimi, kuyruk zirvesi, zaman sarmasi, pencere temposu |
| **toplam** | **81** | |

## Beklenen degerler nereden geliyor

**Elle hesaplananlar.** `test_features.c` icindeki kare dalga, rampa ve
sabit sinyal ornekleri kagit uzerinde hesaplandi. Implementasyondan
turetilmis olsalardi test kendi hatasini onaylardi.

**Python referansindan uretilenler.** `golden_vectors.h` ve
`golden_pipeline.h` dosyalarini `ml/15_export_ensemble.py` uretir. Python
tarafi C'nin aritmetigini birebir taklit eder: int64 birikim, float32
ara degerler, "half away from zero" yuvarlama.

## En kritik test

`test_pipeline.c` icindeki `test_uctan_uca_python_ile_esitlesir`.

Kapsadigi zincir: oznitelik cikarimi -> oznitelik secimi ->
standartlastirma -> INT8 nicemleme -> 4 dense katman -> yeniden uretim
hatasi. Alti gercek MAFAULDA penceresi uzerinde Python'un urettigi hata
degeriyle C'nin urettigi deger karsilastirilir.

Bu test gecerse "egittigim model cihazda da ayni karari veriyor" cumlesi
kanitlanmis olur. Duserse su dorttunden biri ayrismistir:

- yuvarlama kurali (half-away-from-zero vs banker yuvarlamasi)
- zero_point'in ne zaman eklendigi
- ReLU'nun alt siniri (0 mi, out_zp mi)
- agirlik yerlesimi ([out][in] mi [in][out] mu)

## Derleyici ayarlari

```
-Wall -Wextra -Werror -Wshadow -Wconversion -Wpedantic
-fsanitize=address,undefined
```

`-Werror` her uyariyi hataya cevirir. AddressSanitizer tampon tasmasini,
UndefinedBehaviorSanitizer tanimsiz davranisi (aralik disi tamsayi
donusumu gibi) calisma aninda yakalar. Tum testler bu bayraklarla kosar.

## Kapsam disinda kalanlar

- **HAL katmani** (`hal_imu`, `hal_led`) birim testi yoktur: donanima
  baglidir. Dogrulamasi hedefte kosumla yapilir.
- **FreeRTOS kabugu** (gorev olusturma, `vTaskDelayUntil`, `xQueueSend`)
  test edilmez: gercek cekirdegi gerektirir. Ancak gorev dosyalari artik
  YALNIZCA bu kabuktan ibarettir - karar mantigi `task_logic.c` ve
  `vad_pipeline.c` icine tasindi ve ikisi de test edilmistir.
- **Gercek zamanlama** (jitter, yigin tepe kullanimi) hedefte kosum
  gerektirir; olculmemistir ve README'de acikca belirtilmistir.
- **Python egitim hatti** birim testi yoktur; ciktisi golden vektorler
  araciligiyla dolayli olarak dogrulanir.

## Calistirma

```
make test          # tum birim testleri
make sim           # uctan uca simulasyon
python3 tools/check_rules.py
```
