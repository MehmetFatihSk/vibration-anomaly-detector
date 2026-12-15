# Bellek Butcesi

Olcum kaynagi: `.pio/build/esp32dev/firmware.elf`, `xtensa-esp32-elf-nm` ve
`-size` ile. Tahmin degil, baglanmis ikili dosyadan okunmustur.

Hedef: ESP32 (esp32dev), 320 KB dahili SRAM, 1.25 MB uygulama bolumu.

Olcumler `espressif32@7.1.2` arac zinciriyle alinmistir. Surum
platformio.ini icinde sabitlenmistir; sabitlenmeseydi rakamlar platform
guncellendikce sessizce kayardi.

## Toplam (Arduino framework dahil)

| Surum | RAM | Flash |
|---|---|---|
| Asama 5 - tek loop() | 25 028 B (7.6%) | 321 685 B (24.5%) |
| Asama 6 - iki FreeRTOS gorevi | 33 372 B (10.2%) | 322 821 B (24.6%) |
| **Asama 6 + 5 uyeli topluluk** | **33 396 B (10.2%)** | **325 789 B (24.9%)** |

Iki gecisin maliyeti:

| | RAM | Flash |
|---|---|---|
| FreeRTOS'a gecis | **+8 344 B** | +1 136 B |
| Tek modelden topluluga | **+24 B** | +2 968 B |

Toplulugun RAM'e neredeyse hic dokunmamasi tasarim geregi: uyeler SIRAYLA
kosar ve ayni ara tamponlari paylasir. Artan 24 bayt yalnizca topluluk
yapisi ve isaretcilerdir.

Bu rakamlarin buyuk kismi Arduino framework'une aittir. Asagisi dedektorun
kendi payidir.

## Dedektorun payi - Flash (ELF'ten olculdu)

| Bilesen | Bayt |
|---|---|
| `vad_features_extract` | 451 |
| `vad_dense_forward` | 253 |
| `vad_pipeline_from_features` | 225 |
| `vad_sensor_on_sample` | 224 |
| `vad_ensemble_run` | 175 |
| `vad_anomaly_error` | 157 |
| `hal_imu_init` | 134 |
| `vad_rb_copy_window` | 131 |
| diger `vad_*` / `hal_*` | ~606 |
| `task_sensor` + `task_inference` + `loop`/`setup` | ~1 150 |
| **kod toplami** | **~3 500** |
| Model verisi: 5 uye agirlik + bias + katman tablolari + mu/sd | **2 848** |
| **dedektor toplami** | **~6 350** |
| *demo oynatma verisi (uretimde olmaz)* | *30 000* |

Ham INT8 agirlik ve bias'lar bunun 1 520 baytini olusturuyor; kalani katman
tanimlayici tablolari ve normalizasyon parametreleri.

Topluluk tek modele gore ~3 KB daha fazla flash tutuyor. Karsiliginda
saglikli kayitlarin esige olan guvenlik payi %8'den %57'ye cikiyor ve
capraz dogrulamada tespit sapmasi 6.0 puandan 0.2'ye iniyor.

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

## Projenin toplam statik RAM'i (olculdu)

| | Bayt |
|---|---|
| Dedektor tamponlari (ring buffer, pencere, ara diziler) | 3 208 |
| FreeRTOS (2 gorev yigini + kuyruk + TCB'ler) | 8 356 |
| Topluluk yapisi ve sayaclar | ~77 |
| **toplam** | **11 641** |

ESP32'nin 320 KB dahili SRAM'inin **%3.6'si**. Geri kalan RAM kullanimi
Arduino framework'une aittir.
