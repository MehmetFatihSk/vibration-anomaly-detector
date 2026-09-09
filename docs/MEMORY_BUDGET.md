# Bellek Butcesi

Olcum kaynagi: `.pio/build/esp32dev/firmware.elf`, `xtensa-esp32-elf-nm` ve
`-size` ile. Tahmin degil, baglanmis ikili dosyadan okunmustur.

Hedef: ESP32 (esp32dev), 320 KB dahili SRAM, 1.25 MB uygulama bolumu.

## Toplam (Arduino framework dahil)

| Surum | RAM | Flash |
|---|---|---|
| Asama 5 - tek loop() | 25 028 B (7.6%) | 321 685 B (24.5%) |
| **Asama 6 - iki FreeRTOS gorevi** | **33 372 B (10.2%)** | **322 821 B (24.6%)** |
| **FreeRTOS'un bedeli** | **+8 344 B** | **+1 136 B** |

Bu rakamlarin buyuk kismi Arduino framework'une aittir. Asagisi dedektorun
kendi payidir.

## Dedektorun payi - Flash

| Bilesen | Bayt |
|---|---|
| `vad_features_extract` | 451 |
| `vad_dense_forward` | 253 |
| `vad_anomaly_error` | 157 |
| `vad_rb_copy_window` | 131 |
| `vad_anomaly_update` | 122 |
| `vad_quantize_array` | 93 |
| `vad_rb_push` | 90 |
| `vad_anomaly_init` | 77 |
| `vad_quantize_scalar` | 75 |
| `vad_round_saturate_int8` | 58 |
| `vad_rb_init` | 49 |
| diger `vad_*` | 58 |
| `hal_*` (I2C surucusu + LED) | 246 |
| `loop()` + `setup()` | ~500 |
| **kod toplami** | **~2 360** |
| INT8 model (agirlik + bias) | **304** |
| **dedektor toplami** | **~2 664** |
| *demo oynatma verisi (uretimde olmaz)* | *30 000* |

Oynatma verisi yalnizca Wokwi demosu icindir: gercek donanimda veri
sensorden gelir ve bu 30 KB tamamen ortadan kalkar.

## Dedektorun payi - Statik RAM

| Tampon | Bayt | Ne |
|---|---|---|
| `rb_storage` | 1 536 | halka tampon (256 ornek x 3 eksen x 2 bayt) |
| `win` | 1 536 | duzlestirilmis pencere kopyasi |
| `feats` | 48 | 12 oznitelik (float) |
| `xn` | 32 | standartlastirilmis model girdisi |
| `qin`, `buf_a`, `buf_b` | 24 | INT8 giris + iki ara katman tamponu |
| `rb`, `det` | 32 | halka tampon ve dedektor durumu |
| sayaclar / bayraklar | 17 | tempo ve durum |
| **toplam** | **3 225** | ESP32'nin 320 KB SRAM'inin **%1'i** |

## FreeRTOS'un bedeli (Asama 6)

| Nesne | Bayt |
|---|---|
| `s_infer_stack` - cikarim gorevi yigini | 4 608 |
| `s_sensor_stack` - sensor gorevi yigini | 2 560 |
| `s_queue_storage` - 64 ornek x 6 B | 384 |
| 2 x gorev kontrol blogu (TCB) | 688 |
| kuyruk kontrol yapisi | 84 |
| olcum sayaclari | 32 |
| **toplam** | **8 356** |

Iki gorev yigini bu bedelin **%86'si**. FreeRTOS'un maliyeti CPU degil
bellektir: baglam degisimi 240 MHz'de birkac mikrosaniye surer ve saniyede
1000 ornekte CPU'nun %1'inden azini tutar.

> **Yigin boyutlari su an TAHMINDIR.** `uxTaskGetStackHighWaterMark()` ile
> gercek tepe kullanim olculduginde daraltilacak ve bu tablo guncellenecek.
> Olcum, kodun hedefte (Wokwi veya gercek kart) kosmasini gerektirir.

## Kuyrukta ne tasindigi - bilincli bir tercih

| Secenek | Ogeler | Toplam |
|---|---|---|
| Tam pencere | 2 x 1 536 B | 3 072 B |
| **Tek ornek** | **64 x 6 B** | **384 B** |

Tek ornek secildi: 8 kat ucuz, ve yuksek oncelikli sensor gorevini hafif
tutuyor. Pencere olusturma ve oznitelik cikarimi dusuk oncelikli gorevde
kaliyor - RTOS'un temel ilkesi.

**Dinamik tahsis: yok.** `malloc`, `new` veya bunlara donusen hicbir cagri
`core/` veya `firmware/src/` altinda kullanilmaz. Gorevler
`xTaskCreateStaticPinnedToCore`, kuyruk `xQueueCreateStatic` ile
kurulur; FreeRTOS'un kendi heap'i hic devreye girmez. Bu bir kural degil, API
tasariminin sonucudur: `core/` modulleri bellek AYIRAMAZ, depolamayi
cagiran taraf verir.

## Bilincli bir takas

`rb_storage` ve `win` neredeyse ayni veriyi tutar; `win`, halka tamponun
duzlestirilmis kopyasidir. Kopyalamadan, sarma (wraparound) farkindaligiyla
oznitelik hesaplamak 1 536 bayt kazandirirdi.

Kopyalamayi bilerek sectik: `vad_features_extract` boylece duz bir dizi
uzerinde calisiyor, modulo aritmetigi bilmiyor ve elle hesaplanmis test
verileriyle dogrulanabiliyor. 3 225 baytin 320 KB icindeki payi %1 oldugu
icin bu takas rahatlikla karsilanabilir. Bellek daralsaydi ilk burasi
optimize edilirdi.
