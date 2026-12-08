# Titreşim Anomali Dedektörü

[![CI](https://github.com/MehmetFatihSk/vibration-anomaly-detector/actions/workflows/ci.yml/badge.svg)](https://github.com/MehmetFatihSk/vibration-anomaly-detector/actions/workflows/ci.yml)

> **Durum: Aşama 6 / 7.** Algoritma, model ve firmware hazır; **104 test yeşil**.
> Kalan: hedef donanımda yığın ve jitter ölçümü (bu iki değer şu an tahmindir
> ve öyle işaretlenmiştir).

---

## Bu proje ne işe yarıyor?

Dönen makineler — motorlar, pompalar, fanlar — bozulmadan önce **titreşim
karakterlerini değiştirir**. Balanssızlık, eksen kaçıklığı, rulman aşınması;
hepsi makine tamamen durmadan çok önce titreşime yansır.

**Kestirimci bakım**, bu erken sinyali yakalayıp arızayı önceden haber verme
işidir. Beklenmedik bir duruş yerine planlı bir bakım anlamına gelir.
Geleneksel çözümler pahalı ölçüm cihazları ve uzman yorumu gerektirir.

Bu proje aynı işi **birkaç dolarlık bir mikrodenetleyicide**, bulut bağlantısı
olmadan, cihazın kendi üzerinde yapmayı deniyor.

### Nasıl çalışıyor?

```
  Makine titreşir
        ↓
  ① İvmeölçer saniyede 1000 ölçüm alır
        ↓
  ② Son 256 ölçüm (0,25 saniye) bir pencerede tutulur
        ↓
  ③ Pencere 12 sayıya indirgenir
     (titreşim şiddeti, darbe sivriliği, salınım hızı)
        ↓
  ④ Yapay sinir ağı bu 12 sayıyı yeniden üretmeye çalışır
        ↓
  ⑤ Üretemezse — "bunu tanımıyorum" derse — alarm çalar
```

Kritik nokta dördüncü adımda: model **yalnızca sağlıklı makineyle** eğitiliyor,
hiçbir arıza örneği görmüyor. Sağlıklı titreşimi yeniden üretmeyi öğreniyor.
Arızalı bir sinyal geldiğinde yeniden üretemiyor ve hata büyüyor.

Anomali tanımı bu yüzden "şu arızaya benziyor" değil, **"öğrendiğim normale
benzemiyor"**. Bunun pratik faydası, daha önce hiç görülmemiş bir arıza
tipinin de yakalanabilmesidir.

### Teknik olarak neyi gösteriyor?

| | |
|---|---|
| **Gömülü yapay zekâ** | 1,5 KB'lik INT8 nicemlenmiş autoencoder topluluğu, ESP32 üzerinde |
| **Gerçek zamanlı işletim sistemi** | FreeRTOS, iki görev, çekirdeklere sabitlenmiş, statik tahsis |
| **Test odaklı gömülü geliştirme** | 89 test, sanitizer'lar açık, CI mimari kuralları denetliyor |
| **Donanımsız doğrulama** | Fiziksel kart olmadan, üç katmanlı doğrulama stratejisiyle |
| **Gerçek veri** | [MAFAULDA](https://www02.smt.ufrj.br/~offshore/mfs/) laboratuvar kayıtları — sentetik veri kullanılmadı |

---

## Sonuçlar

7 katlamalı çapraz doğrulama, 49 sağlıklı kayıt, **üç farklı rastgele tohumun
ortalaması**. Eğitim yalnızca sağlıklı verilerle yapıldı; model hiçbir arıza
örneği görmedi. Değerlendirme **kayıt bazlıdır** ve cihazdaki histerezis
kuralını kullanır.

| Yöntem | Yanlış alarm | Balanssızlık | Eksen kaçıklığı |
|---|---|---|---|
| RMS 3-sigma referansı | %10,2 ±2,9 | %64,7 ±0,9 | %15,3 ±1,5 |
| Tek autoencoder | %7,5 ±1,0 | %78,9 ±2,4 | %53,7 ±6,0 |
| 5 modelli topluluk | %7,5 ±1,0 | %85,6 ±1,2 | %58,2 ±0,2 |
| Topluluk + devreye alma | %2,0 | %98,0 | %67,3 |
| **+ 3/5 karar kuralı** | **%0,0** | %95,9 | %67,3 |

Autoencoder, basit RMS eşiğini **daha düşük** yanlış alarm oranında her iki
arıza tipinde de geçti. Makineye özel eşik öğrenmesi (devreye alma) eklenince
yanlış alarm **3,75 kat** düştü ve tespit oranları her iki sınıfta da yükseldi.

### Karar kuralı: kayan pencerede K/N

Alarm tek bir pencereye bakarak verilmez. Son **5 pencerenin en az 3'ü**
eşiği aşarsa alarm verilir.

Önceki kural "üst üste N pencere" idi ve kırılgandı: arıza sinyalindeki tek
bir boşluk sayacı sıfırlıyordu. K/N kuralı bu boşluklara dayanıklıdır ve
"üst üste N" onun özel halidir (K = N).

Ölçülen fark (devreye alma kalibrasyonu ile, 7 katlamalı çapraz doğrulama):

| Kural | Yanlış alarm | Balanssızlık | Eksen kaçıklığı | Gecikme |
|---|---|---|---|---|
| üst üste 2 | %2,0 | %98,0 | %67,3 | 2 pencere |
| üst üste 3 | %0,0 | %95,9 | %65,3 | 3 pencere |
| **3 / 5** | **%0,0** | %95,9 | **%67,3** | 3 pencere |

3/5, "üst üste 3" ile aynı yanlış alarm ve aynı gecikmede eksen kaçıklığı
tespitini 2 puan yukarı taşıyor.

> %0,0 değeri 49 kayıttan 0'ı demektir; ölçüm çözünürlüğünün tabanıdır.
> %0 ile %1 ayırt edilemez.

### Devreye alma: makineye özel eşik

Tek bir gömülü eşiği bütün makineler için kullanmak yanlış alarm üretiyordu.
Ölçüldü: yeniden üretim hatası ile dönüş hızı arasında **+0,48 korelasyon**
var; yüksek devirli sağlıklı makineler eşiğe yaklaşıyor.

Çözüm, saha sistemlerinin standart yöntemi: cihaz kurulduğunda makineyi
sağlıklı olduğu varsayılan bir süre izler ve eşiğini **o makinenin kendi**
hata dağılımından belirler.

```
eşik = (devreye alma süresince görülen tepe hata) × 1,5
```

**Sessiz başarısızlık riski ve önlemi.** Devreye alma arızalı bir makinede
yapılırsa eşik çok yukarı kaçar ve cihaz arızayı hiçbir zaman göremez — fark
edilmesi en zor hata tipi. Bu yüzden fabrika eşiği **üst sınır** olarak
kullanılır: öğrenilen eşik bu sınırı aşarsa devreye alma **reddedilir**,
fabrika eşiğine dönülür ve durum raporlanır. Sessiz değil gürültülü
başarısızlık.

Bu davranış hem birim testleriyle hem de entegrasyon testiyle doğrulanmıştır.

> Veri setindeki "makineler" aslında aynı tezgâhın farklı devirleridir. Gerçek
> sahada makineler arası fark daha büyük olacağından bu kazanç iyimser bir
> tahmindir; mekanizma doğru, büyüklüğü sahada değişebilir.

### Neden üç tohumun ortalaması

49 kayıtla eğitilen bir model rastgele başlangıç değerlerine belirgin biçimde
duyarlıdır: tek modelde eksen kaçıklığı tespiti tohuma göre **±6 puan**
oynuyor. Tek bir koşunun sonucunu raporlamak, şanslı tohumu raporlamak olurdu.

Topluluğun asıl değeri de burada: sapmayı 6,0'dan **0,2'ye** düşürüyor. Tek
modelin ancak şanslı bir tohumda verdiği sonucu her seferinde veriyor.

### Ölçüm metodolojisinde düzeltilen bir hata

İlk topluluk ölçümü **veri sızdırıyordu**: katman *k* test edilirken toplulukta
yer alan modeller, eğitimlerinde o katmanın kayıtlarını görmüş oluyordu. Bu,
yanlış alarm oranını yapay olarak %8,2'den %4,1'e düşürüyordu.

Düzeltildi (`ml/13_ensemble_clean.py`): topluluk üyeleri artık aynı eğitim
setiyle, yalnızca farklı rastgele tohumlarla eğitiliyor; hiçbir üye test
katmanını görmüyor. Yukarıdaki rakamlar düzeltilmiş ölçümlerdir.

### Sınırlar — doğrudan söylemek gerekirse

- **Eksen kaçıklığının ancak %58'i yakalanıyor.** MPU6050'nin yaklaşık 1 kHz
  bant genişliği bu arıza tipinin imzası için yetersiz kalıyor.
- **Yanlış alarm ölçüm tabanına indi ama bu "sıfır" demek değil.** 49 sağlıklı
  kayıttan hiçbiri alarm vermedi; bu çözünürlükte %0 ile %1 ayırt edilemez.
  Saha için gereken oran çok daha düşüktür ve kayıtlar 5 saniyelik olduğu için
  dakikalar ölçeğindeki davranış bu veriyle ölçülemez.
- **Eğitim verisi 49 kayıtla sınırlı.** MAFAULDA'nın sağlıklı sınıfının tamamı
  budur; daha fazla veri indirmek eğitim setini büyütmez.
- **Kod hedef donanımda hiç çalıştırılmadı.** Derleniyor ve bellek ayak izi
  gerçek ELF dosyasından ölçüldü, ancak görev yığını ve zamanlama düzensizliği
  (jitter) ölçülmedi.

---

## Uçtan uca çalışma

`sim/vad_sim.c`, cihazda koşacak zincirin **aynısını** bilgisayarda çalıştırır.
Tek fark, verinin sensör yerine dosyadan gelmesidir.

```
$ make sim SIM_ARGS=-c10
model: 5 modelli topluluk, 8-8-4-8-8 INT8 (1520 bayt) | fabrika eşiği 0.5400
devreye alma: ilk 10 pencere (makineye özel eşik öğrenilir)

saglikli_29.4912Hz.csv
  pencere 38 | hata ort 0.0822  maks 0.2238 | esik 0.3358 | eşik üstü 0
  devreye alma: tamam, esik makineye gore ogrenildi
  zaman çizgisi: cccccccccc............................
  KARAR: sessiz

imbalance_35g_29.9008Hz.csv
  pencere 38 | hata ort 2.2970  maks 8.1847 | esik 0.5400 | eşik üstü 29
  devreye alma: REDDEDILDI (makine saglikli gorunmuyor) -> fabrika esigi
  zaman çizgisi: cccccccccc!AAAAAAAAAAAAAAAAAAAAAAAAAAA
  KARAR: >>> ALARM <<<  (pencere 12'de tetiklendi)
```

İlk on pencere (`c`) devreye almadır. Sağlıklı makinede eşik 0,5400'den
0,3358'e **sıkılaşıyor**; arızalı makinede devreye alma reddedilip fabrika
eşiğine dönülüyor ve alarm yine çalıyor.

Demo kayıtları aynı devirde (~29–30 Hz) seçildi; böylece fark hızdan değil
arıza durumundan geliyor.

**Güvenlik payı:** sağlıklı kayıtların tepe hatası eşiğin %43'ünde kalıyor.
Tek modelde bu oran %92'ydi — yani sağlıklı bir kayıt yanlış alarma kıl payı
uzaktaydı. Topluluk bu payı yaklaşık yedi kat genişletti.

---

## Doğrulama stratejisi

Fiziksel donanım kullanılmadı. Doğrulama üç katmanlıdır:

| Katman | Neyi kanıtlıyor |
|---|---|
| **104 test** (Unity, ASan + UBSan) | Her modülün sözleşmesine uyduğunu ve modüllerin doğru bağlandığını |
| **Uçtan uca golden test** | C kodunun Python referansıyla **aynı sayıları** ürettiğini |
| **ESP32 derlemesi + ELF ölçümü** | Kodun hedefe sığdığını ve kaynak bütçesini |

En kritik test `test_pipeline.c`: altı gerçek MAFAULDA penceresini ham
örnekten hata değerine kadar geçirip Python referansıyla karşılaştırır.
Geçmesi, "eğittiğim model cihazda da aynı kararı veriyor" demektir.

İkinci olarak `test_integration.c` zincirin tamamını doğrular: flash'a gömülü
gerçek kaydın sağlıklı yarısında alarm çalmadığını, arızalı yarısında en fazla
8 pencerede çaldığını.

Ayrıntılar: [docs/TEST_PLAN.md](docs/TEST_PLAN.md)

---

## Bellek bütçesi

Tahmin değil, bağlanmış ELF dosyasından okunmuştur.

| Bileşen | Bayt |
|---|---|
| Dedektör kodu | ~3 500 |
| Model verisi (5 üye) | 2 848 |
| Dedektör tamponları | 3 208 |
| FreeRTOS (2 görev + kuyruk) | 8 356 |
| **Toplam RAM** | **33 396** (%10,2) |
| **Toplam Flash** | **325 789** (%24,9) |
| **Dinamik tahsis** | **yok** |

Ayrıntılar: [docs/MEMORY_BUDGET.md](docs/MEMORY_BUDGET.md)

---

## Tasarım kuralları

Bu kurallar `tools/check_rules.py` ile **her CI koşusunda denetlenir**; ihlal
edilirse CI düşer.

- `core/` altında **dinamik bellek yoktur**. Modüller bellek ayırmaz,
  depolamayı çağıran taraf verir. Bu bir söz değil, API'nin yapısal
  özelliğidir: modülün bellek ayıracak bir yolu yoktur.
- `core/` donanımdan ve işletim sisteminden **tamamen bağımsızdır**
  (`Arduino.h`, FreeRTOS başlıkları ve `stdio.h` kullanılmaz).
- Çıkarım hattı (`vad_pipeline`) **tek yerde** tanımlıdır; bilgisayardaki
  simülatör ve ESP32 görevi aynı fonksiyonu çağırır.
- Her modül önce **API sözleşmesi (.h)**, sonra **başarısız test**, sonra
  uygulama sırasıyla yazılır.

Mimari ve tasarım gerekçeleri: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)

---

## Kurulum

```bash
make test                      # 104 test (Unity, ASan + UBSan)
make sim                       # uçtan uca simülasyon
make sim SIM_ARGS=-c10         # devreye alma ile
python3 tools/check_rules.py   # mimari kural denetimi
```

ESP32 firmware'i için [PlatformIO](https://platformio.org/) gerekir:

```bash
pio run                        # derle
pio run --target size          # bellek kullanımı
```

Model eğitimini yeniden üretmek için:

```bash
python3 -m venv .venv
.venv/bin/python -m pip install numpy scipy
.venv/bin/python ml/01_extract.py      # veri seti indirildikten sonra
.venv/bin/python ml/02_preprocess.py
.venv/bin/python ml/03_train_autoencoder.py
.venv/bin/python ml/14_train_ensemble.py
.venv/bin/python ml/15_export_ensemble.py
```

Veri seti (~4 GB) depoda yer almaz; `ml/dataset_checksums.txt` indirilen
arşivlerin SHA-256 özetlerini tutar.

---

## Klasör yapısı

```
core/        donanımsız saf C99 — hem bilgisayar testleri hem ESP32 derler
firmware/    ESP32'ye özgü her şey (HAL, FreeRTOS görevleri, model verisi)
test/        Unity testleri + Python'dan üretilen golden veriler
ml/          veri hattı, NumPy ile autoencoder eğitimi, INT8 dışa aktarım
sim/         core/ kodunu kayıt dosyaları üzerinde koşturan simülatör
tools/       mimari kural denetimi
docs/        mimari, bellek bütçesi, test planı
```

---

## Lisans

MIT — bkz. [LICENSE](LICENSE). Unity test çatısı kendi MIT lisansıyla
`test/unity/LICENSE.txt` altında dağıtılır. MAFAULDA veri seti UFRJ
tarafından yayımlanmaktadır.
