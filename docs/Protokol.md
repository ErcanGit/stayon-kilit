# StayOn kilit protokolü (sürüm 1)

Durum: F0 (masa prototipi). Tasarımın gerekçesi: `stayon-rcu/docs/Kilit-Modulu-Prototip-Taslagi.md`.

Bu belge üç tarafın ortak sözleşmesidir:

| Taraf | Ne yapar | Kod |
|---|---|---|
| StayOn | Komutu üretir ve kilidin anahtarıyla imzalar; sonucu teyit eder | `StayOn/backend/app/services/kilit_protokol.py` |
| RCU (oda ünitesi) | Komutu **olduğu gibi** kilide taşır, sonucu yayınlar. İmzalayamaz, değiştiremez | `stayon-rcu/src/kilit_baglanti.*` |
| Kilit | İmzayı, sayacı ve süreyi doğrular, motoru çalıştırır | `stayon-kilit/lib/kilit_protokol` |

Referans uygulama `araclar/kilit_protokol.py`; test vektörleri `docs/test-vektorleri.json`
(`python araclar/vektor_uret.py` üretir). **Protokol değişirse üç taraf ve vektörler birlikte değişir.**

## 1. Anahtarlar

| Anahtar | Uzunluk | Nerede | Ne için |
|---|---|---|---|
| Kilit anahtarı | 16 bayt | Kilit (korumalı bellek) + StayOn (şifreli, `lock_devices.key_enc`) | Komut imzası (AES-128-CMAC) |
| Olay anahtarı | 16 bayt | Kilit + gateway/RCU kurulumu (`kilit_olay_anahtari`) | Sürgü/kapı/pil yayınlarının şifresi (BTHome) |

Kilit anahtarı RCU'ya, gateway'e ve MQTT'ye hiç gitmez. Olay anahtarıyla kapı açılamaz.

## 2. Komut (StayOn → RCU → kilit)

Bayt düzeni (tamsayılar küçük uçlu):

| Alan | Bayt | Açıklama |
|---|---|---|
| `surum` | 1 | `1` |
| `islem` | 1 | `1` aç, `2` DND ayarı |
| `sayac` | 4 | Kilit başına artan, 1'den başlar. StayOn `lock_devices.counter` |
| `zaman` | 4 | StayOn'un saati, Unix saniye (UTC) |
| `gecerlilik` | 2 | Saniye; varsayılan 30 |
| `veri_uz` | 1 | 0–64 |
| `veri` | `veri_uz` | `aç`: boş. `DND`: 1 bayt, 0 kapalı / 1 açık |
| `mac` | 8 | AES-128-CMAC(kilit anahtarı, önceki bütün baytlar)'ın ilk 8 baytı |

MQTT'de (StayOn kuyruğu → gateway → `stayon/oda/<kimlik>/set`) `{"kilit": "<base64>"}` olarak taşınır.

### Kilidin kararı

Sıra önemlidir; ilk tutmayan kural sonucu belirler:

1. **Biçim** — uzunluk, `surum`, `veri_uz` ya da `islem` geçersizse → `4`.
2. **İmza** — `mac` tutmazsa → `1` (sabit sürede karşılaştırılır).
3. **Tekrar** — `sayac` ≤ kilidin son kabul ettiği sayaç → `2`.
4. **Süre** — kilidin saati > `zaman + gecerlilik` → `3`.
5. Kabul: son sayaç = `sayac`, kilidin saati = max(kilidin saati, `zaman`). İşlem yürütülür
   (`aç`: motor; `DND`: personel kartı uyarısı ayarı). Motor hatası → `5`, yoksa `0`.

Reddedilen komut kilitte hiçbir şeyi değiştirmez. Kilidin saati 0 ise (hiç ayarlanmamış) ilk geçerli komutla
ayarlanır; saat **hiç geri gitmez**. Ayrı bir saat eşitleme işlemi yoktur: her komut imzalı zamanı taşır.

## 3. Sonuç (kilit → RCU → StayOn)

GATT bildirimi, 5 bayt: `kod(1) | sayac(4)`.

| Kod | Anlam |
|---|---|
| 0 | Tamam (açıldı / ayar uygulandı) |
| 1 | İmza tutmadı |
| 2 | Tekrar (eski sayaç) |
| 3 | Süre doldu |
| 4 | Biçim hatası |
| 5 | Motor hatası |
| 9 | **RCU üretir:** kilide ulaşılamadı ya da 3 sn içinde sonuç gelmedi |

RCU sonucu oda durumunda `kilit_sonuc: "<kod>:<sayac>"` olarak yayınlar (gateway bunu StayOn'a iletir).
StayOn kendi gönderdiği sayacı görünce komutu teyit eder. Kod `9` iken sayaç, RCU'nun taşıdığı komutun sayacıdır.

## 4. GATT servisi (kilit)

Kilit 1 sn aralıkla bağlanılabilir yayın yapar.

| Öğe | UUID | Özellik | İçerik |
|---|---|---|---|
| Servis | `7b1e0001-3f4a-4c8e-9a51-5d7c0e2f6a10` | | |
| `komut` | `7b1e0002-3f4a-4c8e-9a51-5d7c0e2f6a10` | yaz (yanıtlı) | Bölüm 2 |
| `sonuc` | `7b1e0003-3f4a-4c8e-9a51-5d7c0e2f6a10` | bildirim | Bölüm 3 |
| `durum` | `7b1e0004-3f4a-4c8e-9a51-5d7c0e2f6a10` | oku | Bölüm 4.1 |

### 4.1 `durum` (14 bayt)

`pil_mv(2) | surum_ana(1) | surum_ara(1) | surum_yama(1) | son_sayac(4) | saat(4) | surgu(1)`
(`surgu`: 0 açık, 1 kilitli, 255 bilinmiyor).

RCU bir komutu şöyle taşır: bağlan → `sonuc` bildirimine abone ol → `komut`a yaz → bildirimi en çok 3 sn bekle →
bağlantıyı kapat. Aynı anda tek komut; RCU kuyruğu sıralar.

## 5. Olay yayını (kilit → RCU)

Sürgü, kapı ve pil değişiklikleri bağlantı beklemeden **BTHome v2 şifreli** reklamla duyurulur (RCU'nun BLE kapı
sensörü için zaten çözdüğü biçim: AES-CCM, nonce = MAC + UUID + aygıt bilgisi + sayaç, 4 bayt MIC). Anahtar:
olay anahtarı. Değişiklikte 3 sn boyunca sık, sonra her 60 sn'de bir yayınlanır.

| BTHome nesnesi | Kimlik | Değer |
|---|---|---|
| Pil | `0x01` | % |
| Kapı | `0x1A` | 0 kapalı, 1 açık |
| Kilit (sürgü) | `0x20` | BTHome anlamıyla: **0 kilitli (sürgü atılmış)**, 1 açık |

RCU bunları oda durumunda `surgu` (true = sürgülü) ve `kilit_pil` olarak yayınlar.

## 6. Sürümler

| Sürüm | Değişiklik |
|---|---|
| 1 | İlk sürüm: aç, DND ayarı, sonuç, durum, olay yayını |

F1'de eklenecekler: kara liste, Desfire kart doğrulama ayarları, yazılım güncelleme.
