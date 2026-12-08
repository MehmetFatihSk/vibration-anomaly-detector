# Mimari

## Temel karar: tek kaynak, iki hedef

`core/` altindaki saf C99 kodu iki farkli derleyiciden gecer:

```
                    core/  (saf C99, donanimsiz)
                      |
        +-------------+-------------+
        |                           |
   clang (macOS)              xtensa-gcc (ESP32)
        |                           |
   Unity testleri              FreeRTOS gorevleri
   vad_sim                     Wokwi / gercek kart
```

Bu ayrim projenin butun dogrulama stratejisinin dayanagi. Algoritma
host'ta test edilir - orada hata ayiklamak, sinir degerlerini denemek ve
saniyede binlerce senaryo kosturmak mumkundur. Hedefteki kosum yalnizca
"ayni kod donanimda da calisiyor" iddiasini kanitlar.

`tools/check_rules.py` bu ayrimi yaptirima cevirir: `core/` icinde
`Arduino.h`, `freertos/`, `stdio.h` veya dinamik tahsis bulunursa CI duser.

## Veri akisi

```
  MPU6050 (I2C, +/-16g, 1 kHz)          <- gercek donanim
  veya flash playback                   <- Wokwi demosu
        |
        v  vad_sample_t {x, y, z} int16
  +-------------------+
  | Task_Sensor       |  oncelik 5, cekirdek 0
  | 1 kHz, kisa is    |
  +-------------------+
        |  kuyruk (64 x 6 bayt)
        v
  +-------------------+
  | Task_Inference    |  oncelik 2, cekirdek 1
  |                   |
  | vad_ring_buffer   |  son 256 ornek
  |   |               |
  |   v  256 x 3 int16
  | vad_pipeline      |  <-- TEK HAT, vad_sim de bunu cagirir
  |   vad_features    |  12 oznitelik (float)
  |   [secim + mu/sd] |  8 oznitelik (x ekseni haric)
  |   vad_quant       |  int8
  |   vad_model x4    |  8-8-4-8-8 dense, INT8
  |   vad_anomaly     |  yeniden uretim hatasi (MSE)
  |   |               |
  |   v  float hata
  | vad_anomaly       |  cift esik + ardisik pencere sayimi
  +-------------------+
        |
        v
      LED (GPIO 2)
```

## Modul sorumluluklari

| Modul | Sorumluluk | Bellek |
|---|---|---|
| `vad_ring_buffer` | Son N ornegi tutar, dolunca en eskinin uzerine yazar | cagiran verir |
| `vad_features` | 256 ornekten 12 oznitelik (rms, p2p, crest, zcr x 3 eksen) | durumsuz |
| `vad_quant` | float <-> int8 affine donusum; **yuvarlama kuralinin tek tanimi** | durumsuz |
| `vad_model` | INT8 dense katman cekirdegi (TFLite Micro yerine) | agirliklar flash'ta |
| `vad_anomaly` | Yeniden uretim hatasi + cift esik + kayan pencerede K/N karari | cagiran verir |
| `vad_pipeline` | Yukaridakileri tek zincirde birlestirir | cagiran verir |
| `vad_commission` | Makineye ozel esik ogrenir, saglikli olmayan devreye almayi reddeder | cagiran verir |
| `hal_imu` | MPU6050 I2C surucusu + flash playback kaynagi | statik |
| `hal_led` | Alarm LED'i | - |

## Bellek sozlesmesi

`core/` modulleri bellek AYIRAMAZ. Depolamayi daima cagiran verir:

```c
static vad_sample_t storage[256];
vad_ring_buffer_t   rb;
vad_rb_init(&rb, storage, 256);
```

Bu bir uslup tercihi degil, yapisal bir garanti: modulun bellek ayiracak
bir yolu yoktur. "malloc kullanmayacagim" sozu yerine "malloc
kullanamam" durumu.

Ayrintili olcumler: [MEMORY_BUDGET.md](MEMORY_BUDGET.md)

## Karar kurali: kayan pencerede K/N

Alarm, son `window_n` pencerenin en az `trigger_k`'si esigi astiginda
verilir. Gecmis 32 bitlik bir maskede tutulur; ek bellek gerekmez.

`trigger_k == window_n` ozel hali "ust uste N pencere" kuralidir, yani
tek mekanizma ikisini de kapsar. K < N secildiginde kural ariza
sinyalindeki kisa bosluklara dayanikli olur.

Secilen deger 3/5. Olculen fark (devreye alma ile, 7 katlamali CV):
"ust uste 3" ile ayni yanlis alarm ve ayni gecikmede eksen kacikligi
tespiti %65.3'ten %67.3'e cikiyor.

Alarmin KAPANMASI ayri bir kurala baglidir: `consecutive_off` kadar
ardisik pencere `threshold_off`un altinda kalmalidir. Acilma ve kapanma
kosullarinin farkli olmasi (Schmitt tetigi) esigin eteginde alarmin
acilip kapanmasini onler.

## Devreye alma (makineye ozel esik)

Tek bir gomulu esigin butun makineler icin kullanilmasi yanlis alarm
uretiyordu: yeniden uretim hatasi ile donus hizi arasinda +0.48 korelasyon
olculdu. `vad_commission` modulu, cihaz acilista makineyi saglikli
varsayarak izler ve esigi o makinenin tepe hatasindan turetir:

    esik = (devreye alma suresince gorulen tepe hata) x 1.5

Olculen kazanc (capraz dogrulama): yanlis alarm %7.5 -> %2.0, balanssizlik
tespiti %85.6 -> %98.0, eksen kacikligi %58.2 -> %67.3.

Devreye alma ARIZALI bir makinede yapilirsa esik ariza seviyesine kalibre
olur ve cihaz sessizce ise yaramaz hale gelir. Onlem: fabrika esigi UST
SINIR olarak verilir; asilirsa devreye alma reddedilir, fabrika esigine
donulur ve durum raporlanir.

Modul durum tutar ama bellek ayirmaz; durum cagiranin verdigi struct
icindedir.

## Neden topluluk

49 saglikli kayitla egitilen tek model rastgele baslangica belirgin sekilde
duyarli: capraz dogrulamada eksen kacikligi tespiti tohuma gore +/-6 puan
oynuyordu. Ayni veriyle yalnizca farkli tohumlarla egitilmis 5 uyenin
hatalari ortalaninca sapma **0.2 puana** iniyor ve tespit yukseliyor.

`vad_ensemble_run` oznitelik cikarimini BIR KEZ yapar (en pahali adim odur),
sonra her uyeyi ayni oznitelikler uzerinde kosturur. Bu yuzden 5 uyenin
maliyeti 5 kat degil, yalnizca 5 kucuk model cikarimi kadardir.

Maliyet: +1 216 bayt flash, RAM degismez (uyeler ara tamponlari paylasir).

## Neden TFLite Micro degil

Elle yazilmis INT8 cekirdegi tercih edildi. Gerekceler:

1. **Arena yok.** TFLite Micro bir tensor arena ister; boyutu tahmin
   edilir ve yanlis tahmin calisma zamaninda patlar. Bizde ara tamponlar
   derleme zamaninda bellidir.
2. **Cikarim kodu test edilebilir.** `vad_dense_forward` Unity ile birim
   testine tabidir; hazir kutuphaneyle bu soylenemezdi.
3. **304 bayt model, ~250 bayt cekirdek.** Kutuphane bagimliligi bu
   olcekte kazandirdigindan cok maliyet getirirdi.

Bedeli: yalnizca dense katman destekleniyor. Bu model icin yeterli.

## Gorev dosyalari yalnizca isletim sistemi kabugudur

`task_sensor.cpp` ve `task_inference.cpp` icinde karar mantigi YOKTUR.
Sadece zamanlama cagrilari, kuyruk baglantisi ve HAL erisimi bulunur.
Mantik iki yerde ve ikisi de host'ta test edilir:

| Ne | Nerede | Test |
|---|---|---|
| Jitter, dusen ornek, kuyruk zirvesi | `task_logic.c` | `test_task_logic.c` |
| Pencere temposu (hop sayimi) | `task_logic.c` | `test_task_logic.c` |
| Cikarim zinciri | `core/vad_pipeline.c` | `test_pipeline.c` |

Kuyruga erisim `vad_queue_if_t` arayuzu uzerindendir: gercek gorev
FreeRTOS kuyrugunu baglar, test sahte bir kuyruk baglar. Boylece
"kuyruk dolunca ornek dusurulur ve sayilir" davranisi donanim olmadan
dogrulanabiliyor.

## Neden Task_Sensor kuyrukta beklemez

`xQueueSend(..., 0)` - bekleme suresi sifir. Yuksek oncelikli gorev
bloke olursa butun zamanlama garantisi coker. Kuyruk doluysa ornek
dusurulur **ve sayilir**; sessizce kaybolmaz, olculebilir bir saglik
gostergesi olur.

## Bilinen sinirlar

- **Eksen kacikliginin ~yarisi kaciriliyor.** MPU6050'nin ~1 kHz bant
  genisligi bu ariza tipinin imzasini tasiyan frekanslari yakalamakta
  yetersiz kaliyor. Olculdu ve raporlandi, gizlenmedi.
- **x ekseni kullanilmiyor.** Doz-yanit testi verideki x ekseni farkinin
  ariza siddetiyle olceklenmedigini gosterdi (basamak seklinde) -
  fiziksel imza degil, olasilikla kayit duzenegi farki.
- **Yigin boyutlari henuz olculmedi.** `uxTaskGetStackHighWaterMark`
  cagrilari kodda hazir; hedefte kosum gerektiriyor.
