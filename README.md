# StayOn kilit ana kartı yazılımı

Otel kilidinin mevcut ana kartı yerine takılan StayOn uyumlu kartın (nRF52840) yazılımı. Kapı açma komutu StayOn
bulutunda kilide özel 16 baytlık anahtarla **AES-128-CMAC** imzalanır; gateway ve oda ünitesi (RCU) komutu
olduğu gibi BLE ile kilide taşır. Kilit imzayı, artan sayacı ve geçerlilik süresini doğrular, motoru çalıştırır,
sonucu bildirir. Sürgü, kapı ve pil değişiklikleri şifreli BTHome yayınıyla RCU'ya duyurulur.

- Protokol (üç tarafın sözleşmesi): [docs/Protokol.md](docs/Protokol.md)
- Test vektörleri: [docs/test-vektorleri.json](docs/test-vektorleri.json) — `python araclar/vektor_uret.py` üretir
- Python referans uygulaması: [araclar/kilit_protokol.py](araclar/kilit_protokol.py)
- Tasarım ve donanım: `stayon-rcu/docs/Kilit-Modulu-Prototip-Taslagi.md`

**Durum: F0 + F1 yazılımı (0.6.0).** İmzalı telefon/konsol açması, DND ayarı, DESFire kartla çevrimdışı açma (CLRC663),
kart serisi, kara liste, kart olayı yayını, ağ yokken telefonla açma ve kapı kaynağı ayarı (tetik dili / hall, 0.6.0) yazıldı. Yazılım güncelleme ve düşük güçlü kart
algılama F2'de. Donanım henüz alınmadı: kod derlenir ve protokol birim testlerinden geçer, kartta denenmedi.

## 1. Derleme ve test

[PlatformIO](https://platformio.org/) gerekir.

```powershell
pio run -e dk
```

nRF52840 DK için derler (`nordicnrf52`, kart `nrf52840_dk_adafruit`, Adafruit nRF52 Arduino çekirdeği + Bluefruit).
İlk derlemede platform ve araç zinciri iner (birkaç yüz MB).

```powershell
pio run -e dk -t upload
```

DK'ya J-Link ile yükler (DK'nın "Interface MCU" USB'si). Adafruit önyükleyicisi yüklüyse USB DFU da kullanılabilir.

```powershell
pio test -e native
```

Protokol birim testleri bilgisayarda çalışır, gcc gerekir. Testler `docs/test-vektorleri.json`'daki **bütün**
durumları (RFC 4493, komutlar, doğrulama, sonuçlar) çalıştırır; JSON'dan üretilen `test/test_protokol/vektorler.h`
her derlemeden önce `araclar/vektor_baslik.py` ile yenilenir. Bu makinede gcc yoksa Docker ile:

```powershell
powershell -ExecutionPolicy Bypass -File araclar\native-test-docker.ps1
```

**XIAO nRF52840:** kart tanımı parçalar gelince eklenecek (`env:xiao`). XIAO'nun pin eşlemesi DK'dan farklıdır;
`src/pinler.h`'ye XIAO bölümü yazılır.

## 2. USB seri konsol

115200 baud, satır sonu `\n` ya da `\r\n`.

| Komut | Ne yapar |
|---|---|
| `anahtar <32 hex>` | Kilit anahtarını (komut imzası) yazar. **Son sayaç 0'a döner** (yeni anahtar = yeni kimlik; StayOn sayacı 1'den başlatır). Anahtar hiçbir zaman geri yazdırılmaz |
| `olay_anahtari <32 hex>` | BTHome olay yayını anahtarı. Gateway'deki `kilit_olay_anahtari` ile aynı olmalı |
| `kart_anahtarlari <32 hex> <32 hex>` | Otelin kart anahtarları: K_oku ve K_per (Protokol bölüm 1) |
| `kat <0–63>` | Kilidin katı (personel kartı kapsamı) |
| `kapi <yok\|dil\|tetik\|hall> [ters]` | Kapı açık / kapalı bilgisinin kaynağı (kilit gövdesine göre). `tetik`: yardımcı dil anahtarı, `hall`: hall sensörü + mıknatıs (ikisi de J6, P1.07). `dil` ana dildir, kapı açıkken de dışarıda olduğu için önerilmez. `yok` (varsayılan): kapı nesnesi yayınlanmaz. `ters` etkin anlamını çevirir. `sifirla` bu ayarı silmez |
| `durum` | Sürüm, MAC (gateway kurulumuna yazılır), anahtar var/yok, son sayaç, saat, DND, pil, anahtarlar, kapı kaynağı ve durumu, motor |
| `ac` | İmzasız açma. **Yalnız geliştirme derlemesinde** (`-DKILIT_GELISTIRME=1`, `env:dk`'da açık) |
| `sifirla` | Anahtarlar, sayaç ve saat silinir (fabrika ayarı) |
| `yardim` | Komut listesi |

## 3. Ne yapar

| Parça | Dosya | Not |
|---|---|---|
| Protokol (taşınabilir C++) | `lib/kilit_protokol/src/kilit_protokol.*` | `dogrula`: biçim → imza (sabit sürede) → tekrar → süre; kabulde sayaç kaydedilir, saat = max(saat, zaman). Python `dogrula` ile birebir |
| AES-128, CMAC, CCM | `lib/kilit_protokol/src/aes.*` | `stayon-rcu/lib/kurallar/src/aes_ccm.*` kopyası + RFC 4493 CMAC |
| BTHome olay paketi | `lib/kilit_protokol/src/olay_yayini.*` | Nesneler 0x01 pil %, 0x1A kapı, 0x20 kilit (0 = sürgü atılmış), 0x54 kart olayı |
| Kalıcı kayıt biçimi | `lib/kilit_protokol/src/kalici_kayit.*` | 64 bayt, CRC32; anahtar, olay anahtarı, son sayaç, saat, BTHome sayacı, DND |
| Pin tablosu | `src/pinler.h` | Taslaktaki ana kart tablosu |
| GATT + yayın | `src/ble.cpp` | Servis `7b1e0001-…`: `komut` (yanıtlı yazma), `sonuc` (bildirim), `durum` (oku, 14 bayt), `sinama` ve `telefon` (ağ yokken telefonla açma). Yayın 1 sn, değişiklikte 3 sn boyunca 100 ms; 60 sn'de bir yenilenir |
| Motor, gösterge, anahtarlar, pil, saat, kalıcı bellek | `src/donanim.cpp` | DRV8837 zamanlı darbe; LED/buzzer kısa desenler; 5 giriş kesmeyle; InternalFileSystem |
| Kart kaydı ve DESFire | `lib/kilit_protokol/src/kart_kaydi.*`, `desfire.*` | Protokol bölüm 6, 7, 11 |
| Kart okuyucu (CLRC663) | `src/okuyucu.cpp` | 300 ms yoklama; LPCD F2'de. Donanımda denenmedi |
| Konsol | `src/konsol.cpp` | Bölüm 2 |

Komutun yolu: BLE `komut` yazılır → ana döngü uyanır → `dogrula` → kabulse sayaç ve saat **önce** kalıcı belleğe
yazılır, **sonra** motor çalışır → `sonuc` bildirimi (`kod | sayac`). Kayıt yazılamazsa işlem yürütülmez, kod `5`.

Saat: kabul edilen her komut imzalı zamanı taşır; kilidin saati bu zamana ileri alınır ve RTC tabanlı `millis()`
ile sayar. Saat 0 ise (hiç ayarlanmamış) sayılmaz. Açılışta en son kaydedilen saatten devam eder (en çok saatte bir
kaydedilir), yani elektrik kesintisinden sonra geride kalabilir ama hiç geri gitmez; ilk komutla düzelir.

BLE yayını: nRF52 SoftDevice tek yayın kümesi çalıştırdığı için BTHome hizmet verisi (UUID `0xFCD2`; 15 bayt, kart olayıyla 24)
bağlanılabilir yayının içindedir; 128 bit servis UUID'si ve ad tarama yanıtındadır. BTHome sayacı kalıcı
bellekte 64'lük adımlarla ayrılır: yeniden başlatmada da geri gitmez.

## 4. Donanım olmadan doğrulanan / donanım gerektiren

Doğrulanan: `pio test -e native` (22 test; bütün JSON vektörleri, durum paketi, BTHome paketinin Python
`cryptography` AESCCM ile bağımsız üretilmiş bir vektörle eşleşmesi, kalıcı kayıt CRC'si) ve `pio run -e dk`
derlemesi.

Kartta denenecekler:

- GATT: RCU'nun (NimBLE merkez) bağlanıp abone olması, komutun tek yazmada gitmesi ve bildirimin 3 sn içinde
  gelmesi. Varsayılan ATT MTU (23) yalnız 20 bayt yazdırır, F0 komutları 21–22 bayttır: **RCU bağlanınca MTU
  değişimi yapmalı** (protokolün en uzun komutu için ≥ 88; kilit 247'ye kadar kabul eder).
- BTHome yayınını RCU'nun mevcut çözücüsünün açması (adres türü **rastgele statik**; MAC `durum`'da görünür).
- Motor darbe süreleri (`ACMA_DARBE_MS`, `ACIK_KALMA_MS`, `KAPAMA_DARBE_MS`) deneme kilidinin motoruna göre.
- Anahtarların etkin seviyesi (`KILIT_ANAHTAR_ETKIN`); kapı girişinde tetik dili anahtarı ve hall sensörü (mıknatıs
  aralığı, çelik karşılık), gerekirse `kapi ... ters`.
- Pil ölçümü (10 MΩ / 4,7 MΩ bölücüyle ADC doğruluğu), pil yüzdesi eğrisi.
- Uyku akımı: anahtar kesmeleri GPIOTE IN olayı kullanır; yüksekse PORT/SENSE olayına geçilir (F2 ölçümü).
- DK'da P0.11/P0.12 (motor) ve P0.24/P0.25 (sarı LED, buzzer) DK düğmelerine bağlıdır; düğmelere basılmamalı.

## 5. Güvenlik notları

- Anahtarlar dahili flaşta (InternalFileSystem) düz durur. F2: ATECC608B (U5) ya da en azından
  APPROTECT + flaş koruması.
- USB konsoldan anahtar yazılabilir: üretim yazılımında USB konsol ve `ac` derlenmez; programlama yalnız SWD
  (TP1), ardından APPROTECT.
- Anahtarsız kilit hiçbir komutu kabul etmez (biçim geçerliyse `1` imza döner); sıfır anahtar varsayılmaz.
- Komutun kabulünde sayaç motordan önce kalıcı belleğe yazılır: elektrik kesilse de aynı komut tekrar kullanılamaz.

## 6. Dizin

```text
platformio.ini            ortamlar: dk (nRF52840 DK), native (testler)
lib/kilit_protokol/src/   taşınabilir protokol, AES/CMAC/CCM, BTHome paketi, kalıcı kayıt biçimi
src/                      kilit yazılımı (Arduino + Bluefruit)
test/test_protokol/       Unity testleri; vektorler.h otomatik üretilir
araclar/                  Python referans, vektör üretici, başlık üretici, Docker test betiği, atölye aracı
docs/                     protokol ve test vektörleri
```

## 7. Atölye: kilitlere toplu anahtar yazma

`araclar/kilit_atolye.py` StayOn'dan indirilen anahtar listesini kilit kartlarına USB konsolundan yazar.
Python 3.9+ ve pyserial gerekir; pyserial PlatformIO ile gelir.

1. **StayOn:** Entegrasyonlar › Kapı kilidi › Kilitler ekranında kilitleri **Listeden ekle** ile girin
   (`oda;MAC`). Sonra **Anahtarı olmayanlara üret** düğmesine basın. `kilit-anahtarlari-<tarih>.csv`
   (`oda;mac;anahtar`) iner.
2. **Kartlara yazma:**

   ```powershell
   python araclar\kilit_atolye.py yaz kilit-anahtarlari-2026-12-05.csv --surekli
   ```

   Araç takılan kartın MAC'ini `durum` ile okur ve listede **o MAC'in satırını** bulur; kart yanlış odaya
   yazılamaz, listede olmayan kart reddedilir. Kilit anahtarını yazar, kart başına rastgele bir olay
   anahtarı üretip onu da yazar, sonra `durum` ile doğrular (anahtar var, olay anahtarı var, sayaç 0).
   Listeye `olay_anahtari` ve `yazildi` sütunları eklenir. Her karttan sonra "Kilide '101' etiketi
   yapıştırın" der.
3. **Gateway:**

   ```powershell
   python araclar\kilit_atolye.py gateway kilit-anahtarlari-2026-12-05.csv
   ```

   `kilit-gateway.csv` (`oda;kilit_mac;kilit_olay_anahtari`) yazar; yalnız yazılmış kilitler girer. Gateway
   ayarlar sayfasında **Kurulum › CSV içe aktar** ile alın. Yalnız kilit sütunları değişir; kapı sensörü,
   düğme ve MQTT şifresi korunur.
4. Bütün kilitler bitince iki CSV'yi de silin: ikisi de anahtar içerir.

| Seçenek | Ne için |
|---|---|
| `--surekli` | Takılan her karta sırayla yazar; liste bitince ya da Ctrl+C ile durur |
| `--port COM7` | Belirli porttaki tek kartı yazar |
| `--yeniden` | Yazılmış kartı yeniden yazar (olay anahtarı aynı kalır) |
| `--takili-olani-al` | Araç açıldığında zaten takılı olan kartı da yazar |
| `denetle <liste>` | Listeyi denetler; yazılan ve kalan odaları sayar |

Kart USB portu Adafruit (VID 239A) ya da nRF52840-DK J-Link (VID 1366) olarak tanınır. DK'da konsol hangi USB'den
çıkıyorsa onu `--port` ile verin. Testler sahte kartla çalışır:
`python -m pytest -q araclar/test_kilit_atolye.py`.

## 8. Gateway'den USB ile yazılım ve kurulum

Kilit kartı gateway bilgisayarına USB ile takılır; gateway ayarlar sayfasında **Kurulum › 5. Kapı kilidi kartı**.

1. Yazılım paketi:

   ```powershell
   pio run -e dk
   python araclar\dfu_paketi.py dk
   ```

   `kilit-dk-<tarih>.zip` sayfada **Paket yükle** ile bir kez yüklenir.
2. Kart takılınca port satırı çıkar. Oda seçilir, **Yazılımı yükle** işaretlenir, istenirse StayOn'un ürettiği kilit
   anahtarı yapıştırılır, **Yaz**.
3. Gateway yazılımı Adafruit önyükleyicisiyle yükler (`adafruit-nrfutil dfu serial`), olay anahtarını yazar, MAC'i
   okur ve ikisini odanın ünitesine kaydeder. Kilit anahtarı yalnız karta iletilir, gateway saklamaz.

Yazılım yükleme yalnız Adafruit önyükleyicili kartlarda olur (XIAO nRF52840). nRF52840-DK J-Link olarak görünür;
ona yazılım `pio run -e dk -t upload` ile yüklenir, anahtarlar gateway'den yazılabilir. Önyükleyici paketi
imzalamaz: USB'ye erişen herkes yazılım yükleyebilir. Ürün kartında USB kapalı, yükleme SWD ile olacak (bölüm 5).
