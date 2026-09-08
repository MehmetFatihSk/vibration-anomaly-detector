# Titresim Anomali Dedektoru

> 🚧 **Durum: Asama 3 / 7 tamamlandi** — sinyal isleme, INT8 nicemleme, dense katman
> cekirdegi ve anomali karari hazir (58 test yesil). Sirada gercek veriyle egitim var.

ESP32 uzerinde FreeRTOS ile calisan, INT8 quantized autoencoder kullanarak
donen makinelerde titresim anomalisi tespit eden kestirimci bakim projesi.

## Yaklasim

Fiziksel donanim kullanilmamaktadir. Dogrulama iki katmanlidir:

| Katman | Ne kanitlar |
|---|---|
| **macOS host + Unity** | Sinyal isleme, INT8 quantization ve anomali mantiginin dogrulugu |
| **Wokwi ESP32** | Ayni kodun FreeRTOS altinda, iki gorev ve bir kuyrukla, dinamik bellek kullanmadan kostugu |

Algoritmik hata ayiklama host'ta yapilir; Wokwi yalnizca hedefe entegrasyon kanitidir.

## Tasarim kurallari

- `core/` altinda **dinamik bellek yok**. Moduller bellek ayirmaz; depolamayi cagiran taraf verir.
- `core/` donanimdan ve isletim sisteminden **tamamen bagimsizdir** (`Arduino.h`, `freertos/*`, `malloc`, `printf` kullanilmaz).
- Her modul once **API sozlesmesi (.h)**, sonra **kirmizi test**, sonra implementasyon seklinde yazilir.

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
