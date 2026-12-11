# StayOn kilit protokolü (sürüm 1)

Durum: F0 (masa prototipi) + F1 kart yazılımı (bölüm 6–8, kart olayı bölüm 5, ortak kapılar bölüm 10; kartla ve
CLRC663'le henüz denenmedi). Tasarımın gerekçesi: `stayon-rcu/docs/Kilit-Modulu-Prototip-Taslagi.md`.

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
| K_oku (F1) | 16 bayt | Otel geneli: bütün kilitler + StayOn | DESFire okuma anahtarının kökü (karta UID ile türetilir) |
| K_yaz (F1) | 16 bayt | Yalnız StayOn | DESFire uygulama ana anahtarının kökü (kart yazma) |
| K_per (F1) | 16 bayt | Otel geneli: bütün kilitler + StayOn | Personel ve ana kart kaydının MAC'i |

Kilit anahtarı RCU'ya, gateway'e ve MQTT'ye hiç gitmez. Olay anahtarıyla kapı açılamaz. K_yaz hiçbir kilide ve
kart yazıcıya gitmez: yazıcı karta türetilmiş anahtarları StayOn'dan kart başına alır (bölüm 8).

Bilinen risk: K_oku ve K_per bütün kilitlerde aynıdır. Bir kilidin belleği okunursa personel/ana kart üretilebilir
(misafir kartı üretilemez: misafir kaydı her kilidin kendi anahtarıyla imzalı). Önlem F2'de ATECC608B: anahtarlar
çipten çıkmaz.

## 2. Komut (StayOn → RCU → kilit)

Bayt düzeni (tamsayılar küçük uçlu):

| Alan | Bayt | Açıklama |
|---|---|---|
| `surum` | 1 | `1` |
| `islem` | 1 | `1` aç, `2` DND ayarı; F1: `3` seri, `4` kara listeye ekle, `5` kara listeyi boşalt, `6` kat |
| `sayac` | 4 | Kilit başına artan, 1'den başlar. StayOn `lock_devices.counter` |
| `zaman` | 4 | StayOn'un saati, Unix saniye (UTC) |
| `gecerlilik` | 2 | Saniye; varsayılan 30 |
| `veri_uz` | 1 | 0–64 |
| `veri` | `veri_uz` | İşleme göre, aşağıdaki tablo |
| `mac` | 8 | AES-128-CMAC(kilit anahtarı, önceki bütün baytlar)'ın ilk 8 baytı |

| İşlem | `veri` | Etki (kabulde, kalıcı) |
|---|---|---|
| 1 aç | boş | Motor |
| 2 DND | 1 bayt: 0 kapalı, 1 açık | Personel kartı DND açıkken açmaz |
| 3 seri | `seri(4)` | Misafir kartı alt sınırı `min_seri = max(min_seri, seri)`; hiç düşmez |
| 4 kara ekle | n × `kart_id(4) bitis(4)`, 1 ≤ n ≤ 8 | Kara listeye ekler; var olanın bitişi güncellenir |
| 5 kara temizle | boş | Kara liste boşalır |
| 6 kat | 1 bayt, 0–63 | Kilidin katı (personel kartı kapsamı) |

Kara liste 32 girdilidir. Dolunca önce bitişi geçmiş girdiler atılır; yine doluysa bitişi en erken olan çıkar.
StayOn girdinin `bitis`'ini kartın bitişi verir: kart zaten süresi dolunca açmaz, girdi ondan sonra gereksizdir.

MQTT'de (StayOn kuyruğu → gateway → `stayon/oda/<kimlik>/set`) `{"kilit": "<base64>"}` olarak taşınır.

### Kilidin kararı

Sıra önemlidir; ilk tutmayan kural sonucu belirler:

1. **Biçim** — uzunluk, `surum`, `veri_uz`, `islem` ya da işleme göre `veri` geçersizse → `4`.
2. **İmza** — `mac` tutmazsa → `1` (sabit sürede karşılaştırılır).
3. **Tekrar** — `sayac` ≤ kilidin son kabul ettiği sayaç → `2`.
4. **Süre** — kilidin saati > `zaman + gecerlilik` → `3`.
5. Kabul: son sayaç = `sayac`, kilidin saati = max(kilidin saati, `zaman`). İşlem yürütülür
   (`aç`: motor; diğerleri: yukarıdaki tablo). Ayar önce kalıcı belleğe yazılır. Motor hatası → `5`, yoksa `0`.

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
| 6 | Sürgülü: `aç` kabul edildi (sayaç tüketildi) ama gizlilik sürgüsü içeriden atılı; motor çalıştırılmadı. Acil durumda ana kart (bölüm 6, kural 8) ya da mekanik acil anahtar kullanılır. Anahtarlar okunamadıysa kilit motoru dener (kilit 0.4.0) |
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
| `sinama` | `7b1e0005-3f4a-4c8e-9a51-5d7c0e2f6a10` | oku | 16 bayt tek kullanımlık sınama (bölüm 11) |
| `telefon` | `7b1e0006-3f4a-4c8e-9a51-5d7c0e2f6a10` | yaz (yanıtlı) | Telefon isteği, 79 bayt (bölüm 11) |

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
| Kapı | `0x1A` | 0 kapalı, 1 açık. Kilit 0.6.0'dan itibaren kapı kaynağı ayarsızsa (konsol `kapi yok`) **nesne yoktur**; paket 2 bayt kısalır, RCU kapıyı bilinmiyor sayar |
| Kilit (sürgü) | `0x20` | BTHome anlamıyla: **0 kilitli (sürgü atılmış)**, 1 açık |
| Kart olayı (F1) | `0x54` (ham veri), uzunluk 7 | `olay_no(2) \| kod(1) \| kart_id(4)`, küçük uçlu |

RCU bunları oda durumunda `surgu` (true = sürgülü) ve `kilit_pil` olarak yayınlar.

**Kart olayı (F1):** kilit her kart okumasından sonra (açıldı ya da reddedildi) son okumayı nesneye koyar ve hemen
yayınlar. `kod` bölüm 6'daki kart sonucudur; `kart_id` kayıttaki kimliktir (okunamadıysa 0, imza tutmadıysa
doğrulanmamış). `olay_no` her okumada bir artar (1–65535, sonra 1); kilit açılınca 1'den başlar, hiç okuma yoksa
nesne yayınlanmaz (paket F0'daki 15 bayttır). Reklam en çok 31 bayt: bayraklar 3 + hizmet verisi 4 + 24.
RCU numara değişince oda durumunda `kilit_kart: "<olay_no>:<kod>:<kart_id>"` yayınlar (RCU 1.3.0+); StayOn aynı
numarayı ikinci kez yazmaz, atlanan numaraları "duyulmadı" diye sayar, numara küçülürse kilidin yeniden başladığını
varsayar. Yayın tek olay taşır: art arda okumalarda RCU birini kaçırabilir.

## 6. Kart kaydı ve kilidin kart kararı (F1)

Kartta tek kayıt durur: 64 bayt, StayOn imzalar. Referans `araclar/kart_protokol.py`, kilit
`lib/kilit_protokol/src/kart_kaydi.*`.

Ortak başlık (20 bayt): `surum(1)=1 | tur(1) | adet(1) | 0(1) | kart_id(4) | baslangic(4) | bitis(4) | seri(4)`.
`tur`: 1 misafir, 2 personel, 3 ana. Kalan baytlar sıfır olmalı.

| Tür | Başlıktan sonra | MAC |
|---|---|---|
| Misafir | `adet` (1–5) × `mac(8)`; 0. girdi odanın kilidi, sonrakiler ortak kapılar | i. girdi: CMAC(o kilidin anahtarı, `"STK1" \| uid(7) \| başlık \| i`)[:8] |
| Personel / ana | `kat_maskesi(8)` (bit k = k. kat) `\| mac(8)`; `adet` ve `seri` 0 | CMAC(K_per, `"STK1" \| uid(7) \| başlık \| kat_maskesi`)[:8] |

UID MAC'e girdiği için kayıt başka karta kopyalanırsa tutmaz. Misafir MAC'i kilit anahtarıyla olduğu için bir kilit
ele geçirilse bile başka kapıya misafir kartı üretilemez.

Kilidin kararı (ilk tutmayan kural sonucu belirler):

1. **Biçim** → `11`.
2. **İmza** — misafir: girdilerden biri bu kilidin anahtarıyla tutmalı; personel/ana: K_per → `12`.
3. **Kara liste** — `kart_id` listede → `16`.
4. **Saat** — kilidin saati 0 (hiç ayarlanmamış) → `19`.
5. **Süre** — saat < `baslangic` → `13`; saat ≥ `bitis` → `14`.
6. Misafir, **odanın kilidi** (0. girdi): `seri < min_seri` → `15`; değilse kabulde `min_seri = seri` (yeni basılan kart
   eskisini ilk kullanımda iptal eder; kalıcı belleğe motordan önce yazılır). Ortak kapılarda seri denetlenmez.
7. Personel/ana: kilidin katı maskede yoksa → `17`. Personel ve DND açık → `18` (ana kart DND'yi geçer).
8. **Sürgü** (kilit 0.5.0) — misafir ya da personel, gizlilik sürgüsü içeriden atılı → `6`. Motor çalışmaz, `min_seri`
   değişmez. Ana kart (acil giriş) kabul edilir: motor çalışır, sonuç `0` yerine `7`; StayOn müdüre bildirir. Kapının
   açılması için kilit gövdesinde dış kol sürgüyü de geri çekmelidir. Anahtarlar okunamadıysa sürgü atılı sayılmaz.
9. Kabul → motor; `0` (sürgülüyken ana kart `7`) ya da `5`.

| Kod | Anlam |
|---|---|
| 6 | Kapı içeriden sürgülü (kural 8) |
| 7 | Sürgülüyken ana kartla açıldı: motor çalıştı (kural 8) |
| 10 | Okunamadı: StayOn kartı değil, UID 7 bayt değil, kilidin kart anahtarları yok ya da DESFire oturumu kurulamadı |
| 11 | Kayıt biçimi bozuk |
| 12 | Bu kapı için yetkisiz (MAC yok/tutmadı) |
| 13 | Henüz geçerli değil |
| 14 | Süresi doldu |
| 15 | İptal (yeni kart basılmış) |
| 16 | Kara listede |
| 17 | Kat yetkisi yok |
| 18 | DND açık (personel) |
| 19 | Kilidin saati yok |
| 20 | Telefon: geçerli sınama yok (bölüm 11) |

Misafir kartı iptali iki yoldan: (a) aynı odaya yeni kart basılınca serisi büyüktür, ilk kullanımda eskisini iptal
eder; (b) hemen gerekiyorsa (kayıp kart, erken çıkış) StayOn `3 seri` ya da `4 kara ekle` gönderir.

## 7. DESFire katmanı (F1)

MIFARE DESFire EV3 (EV2 uyumlu), AES. Referans `araclar/desfire.py`, kilit `lib/kilit_protokol/src/desfire.*`.

| Öğe | Değer |
|---|---|
| Uygulama | AID `53 54 4B` (gönderim sırası), 2 AES anahtarı, anahtar ayarı `0x0B` |
| Anahtar 0 (uygulama ana) | `turet(K_yaz, uid)` — yalnız StayOn / kart yazıcı |
| Anahtar 1 (okuma) | `turet(K_oku, uid)` — kilitler |
| Dosya 1 | Standart veri dosyası, 64 bayt, CommMode.Full, erişim `0x1000` (okuma: anahtar 1; yazma, değiştirme: 0) |
| Türetme | NXP AN10922 AES-128: CMAC(ana, `01 \| uid(7) \| aid(3) \| "StayOn"`) |
| Kimlik doğrulama | AuthenticateEV2First (`71`), oturum anahtarları SV1/SV2 |
| Güvenli mesajlaşma | EV2: komut sayacı, TI, şifreli veri + MACt (CMAC'ın tek sıradaki 8 baytı) |

Kilidin okuması: `SelectApplication` → `AuthenticateEV2First(1)` → `ReadData(1, 0, 64)` (Full). Her yanıtın MAC'i
denetlenir. Komutlar ISO 7816-4 kılıfında (`90 INS 00 00 Lc veri 00`) ISO-DEP üzerinden gider. UID 7 bayt
olmalıdır (rastgele UID kapalı kart).

Doğrulama: türetme NXP AN10922 örneğiyle, oturum anahtarları NXP AN12343 örneğiyle tutar (test vektörleri).
Okuyucu, yazıcı ve sanal kart birbiriyle tutarlıdır; **gerçek DESFire EV3 kartla henüz denenmedi.** İlk kartta
uyumsuzluk çıkarsa düzeltme önce `araclar/desfire.py`'de yapılır, vektörler yeniden üretilir.

## 8. Kart yazma (F1)

Kart yazıcı (resepsiyon, ACR1252U, gateway'e bağlı) ana anahtarları bilmez:

1. Yazıcı kartın UID'sini okur, StayOn'a gönderir.
2. StayOn kaydı imzalar ve bu karta türetilmiş iki anahtarı (anahtar 0, anahtar 1) döner.
3. Yazıcı boş kartta uygulamayı ve dosyayı kurar, anahtarları değiştirir; kayıtlı kartta yalnız anahtar 0 ile
   dosyayı yeniden yazar (`desfire.kart_yaz`).

Bir kartın türetilmiş anahtarı sızsa bile yalnız o kart etkilenir.

## 9. Sürümler

| Sürüm | Değişiklik |
|---|---|
| 1 | İlk sürüm: aç, DND ayarı, sonuç, durum, olay yayını |
| 1 + F1 | Komut biçimi aynı (`surum` 1); işlem 3–6, işleme göre veri denetimi, kart kaydı v1, DESFire katmanı. F0 kilidi işlem 3–6'ya `4` döner (StayOn reddi görünce denemeyi seyreltir, kilit listesinde uyarı gösterir) |
| 1 + F1 (kilit 0.3.0) | Olay yayınında kart olayı (bölüm 5, BTHome `0x54`); kartsız paket değişmedi |
| 1 + F1 (kilit 0.4.0) | Sonuç kodu `6` sürgülü. Eski kilit sürgülü odada `0` döner; StayOn kendi sürgü bilgisiyle personeli önceden uyarır. Telefon anahtarı (bölüm 11): `sinama` ve `telefon` nitelikleri, kart sonucu `20`, yayın adı `STK-xxxxxx` |
| 1 + F1 (kilit 0.5.0) | Kart ve telefon kararı da sürgüyü denetler (bölüm 6, kural 8; kod `6`), ana kart sürgülüyken `7` ile açar. Kart kaydı ve paketler değişmedi |
| 1 + F1 (kilit 0.6.0) | Kapı kaynağı ayarı (konsol `kapi`: tetik dili ya da hall sensörü, `ters`). Ayarsız kilitte olay yayınında kapı nesnesi `0x1A` yoktur (paket 2 bayt kısa); eski kilit kapıyı ana dilden yayınlar. Komutlar ve kart kaydı değişmedi |

## 10. Ortak kapılar (StayOn tarafı)

Lobi, havuz, spor salonu, personel koridoru gibi kapılar odaya bağlı değildir. Kilit aynı yazılımı çalıştırır;
farkı StayOn'dadır:

- Kapının yanına bir kapı ünitesi (RCU, yalnız kilit profiliyle) konur ve gateway'e oda numarası olmayan bir kimlikle
  (ör. `kapi-lobi`) bağlanır. StayOn ortak kapıya komutu bu kimliğe gönderir; ünitenin bildirdiği `kilit_sonuc`,
  `kilit_pil`, `kilit_kart` kilidin kendi kaydına yazılır.
- Misafir kartı: misafirlere açık en çok 4 ortak kapının MAC'i kayıtta odadan sonra gelir (bölüm 6). Ortak kapı seriyi
  denetlemez, bu yüzden kayıp kart ve erken çıkışta (kartın kalan süresi 6 saatten uzunsa) kart ortak kapıların kara
  listesine girer. Normal çıkışta kart çıkış günü öğlene kadar zaten geçerlidir.
- Personel ve ana kart: kilide ortak kapının katı yazılır (işlem 6); personel kartı kat maskesi bu katı içeriyorsa açar.

## 11. Telefon anahtarı (ağ yokken telefonla açma)

Telefon kilide Bluetooth ile doğrudan bağlanır; StayOn, gateway ve RCU gerekmez. Referans
`araclar/kart_protokol.py` (`telefon_*`), kilit `lib/kilit_protokol/src/kart_kaydi.*` (`telefonKarar`).

**Anahtar (StayOn verir, ağ varken):** misafir kartının aynısıdır (bölüm 6), yalnız UID fiziksel kartın değil,
StayOn'un ürettiği **sanal UID**'dir (7 bayt, ilk bayt `0xF5`; DESFire UID'leri `0x04` ile başlar). StayOn
konaklamanın serisini (bölüm 6, kural 6) kullanır: kart ve telefon birbirini iptal etmez, yeni konaklama ikisini
birden iptal eder. Telefon her kapı için ayrıca bir **oturum anahtarı** alır:

`K_tel = CMAC(o kilidin anahtarı, "STT1" | uid(7) | başlık(20))` (16 bayt)

Kilidin kendi anahtarı telefona hiç gitmez; K_tel yalnız bu kayıt ve bu kapı için geçerlidir.

**Açma:**

1. Telefon kapıyı yayın adıyla bulur: `STK-` + MAC'in son 3 baytı (büyük harf onaltılık; ör. `STK-334455`).
   StayOn bu adı anahtarla birlikte verir. (Web Bluetooth MAC göstermez; ad tarama yanıtındadır.)
2. Bağlanır, `sonuc` bildirimine abone olur, `sinama`yı okur (16 bayt rastgele; kilit her bağlantıda ve her
   denemeden sonra yenisini üretir, 30 sn geçerli, tek kullanımlık).
3. `telefon`a yazar: `kayit(64) | uid(7) | yanit(8)`, `yanit = CMAC(K_tel, "STT2" | sinama(16) | kayit(64))[:8]`.
4. Kilit karar verir, `sonuc` bildirimi `kod(1) | kart_id(4)` döner (komut sonucundaki sayaç yerine kart kimliği).

**Kilidin kararı:** sınama yok/eski/kullanılmış → `20`; uzunluk ya da kayıt biçimi → `11`; kayıt misafir değil ya
da yanıt tutmadı → `12`; sonra kart kararının aynısı (imza, kara liste, saat, süre, seri). Kabulde motor ve kart
olayı yayını (bölüm 5) kartla aynıdır: StayOn kapı olaylarında `kart_id` telefon anahtarını gösterir.

**Güvenlik notları:** Bağlantı şifresizdir; dinleyen biri kaydı ve UID'yi görür ama K_tel'i bilmediği için yeni
sınamaya yanıt üretemez, eski yanıt da sınama tükendiği için işe yaramaz. İptal kartla aynıdır (kara liste, seri);
ağ yokken kilide kara liste ulaşamaz, anahtar süresi (çıkış günü öğlen) sınır olur. Telefonu kapıdan uzakta tutup
bağlantıyı aktaran saldırı (relay) bu sürümde önlenmez.

Sonraki: yazılım güncelleme (F2).
