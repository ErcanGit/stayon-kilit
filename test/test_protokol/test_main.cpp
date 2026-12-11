// Kilit protokolü birim testleri: docs/test-vektorleri.json'daki bütün durumlar (vektorler.h, otomatik üretilir)
// ve kilide özgü parçalar (durum, olay yayını, kalıcı kayıt).
#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "aes.h"
#include "desfire.h"
#include "kalici_kayit.h"
#include "kart_kaydi.h"
#include "kilit_protokol.h"
#include "olay_yayini.h"
#include "kapi_kaynagi.h"
#include "vektorler.h"

using namespace kilit;

static size_t hex(const char* m, uint8_t* c) {
  const size_t uz = strlen(m) / 2;
  TEST_ASSERT_TRUE_MESSAGE(hexCoz(m, c, uz), m);
  return uz;
}

#define N(dizi) (sizeof(dizi) / sizeof((dizi)[0]))

void setUp() {}
void tearDown() {}

static void test_vektor_surumu() { TEST_ASSERT_EQUAL_INT(SURUM, VEKTOR_SURUM); }

static void test_rfc4493() {
  uint8_t anahtar[16], mesaj[128], beklenen[16], etiket[16];
  hex(RFC_ANAHTAR, anahtar);
  TEST_ASSERT_EQUAL(4, N(RFC_ORNEKLER));
  for (size_t i = 0; i < N(RFC_ORNEKLER); ++i) {
    const size_t uz = hex(RFC_ORNEKLER[i].mesaj, mesaj);
    hex(RFC_ORNEKLER[i].cmac, beklenen);
    cmac(anahtar, mesaj, uz, etiket);
    TEST_ASSERT_EQUAL_HEX8_ARRAY_MESSAGE(beklenen, etiket, 16, RFC_ORNEKLER[i].mesaj);
  }
}

static void test_komutlar_paketle_ve_coz() {
  for (size_t i = 0; i < N(KOMUTLAR); ++i) {
    const KomutVektor& v = KOMUTLAR[i];
    uint8_t anahtar[16], veri[EN_COK_VERI], beklenen[EN_COK_KOMUT], paket[EN_COK_KOMUT];
    hex(v.anahtar, anahtar);
    const size_t veriUz = hex(v.veri, veri);
    const size_t uz = hex(v.paket, beklenen);
    TEST_ASSERT_EQUAL_MESSAGE(uz, paketle(anahtar, v.islem, v.sayac, v.zaman, v.gecerlilik, veri, veriUz, paket),
                              v.ad);
    TEST_ASSERT_EQUAL_HEX8_ARRAY_MESSAGE(beklenen, paket, uz, v.ad);

    Komut k;
    TEST_ASSERT_TRUE_MESSAGE(coz(beklenen, uz, k), v.ad);
    TEST_ASSERT_EQUAL(v.islem, k.islem);
    TEST_ASSERT_EQUAL_UINT32(v.sayac, k.sayac);
    TEST_ASSERT_EQUAL_UINT32(v.zaman, k.zaman);
    TEST_ASSERT_EQUAL_UINT16(v.gecerlilik, k.gecerlilik);
    TEST_ASSERT_EQUAL(veriUz, k.veriUz);
    if (veriUz) TEST_ASSERT_EQUAL_HEX8_ARRAY(veri, k.veri, veriUz);

    uint32_t s = 0;
    TEST_ASSERT_TRUE(sayacAl(beklenen, uz, s));
    TEST_ASSERT_EQUAL_UINT32(v.sayac, s);

    // Taze kilit (sayaç 0, saat 0) her komutu kabul eder.
    KilitSayaclari ks;
    Komut kabul;
    TEST_ASSERT_EQUAL_MESSAGE(ACILDI, dogrula(anahtar, beklenen, uz, ks, kabul), v.ad);
    TEST_ASSERT_EQUAL_UINT32(v.sayac, ks.sonSayac);
    TEST_ASSERT_EQUAL_UINT32(v.zaman, ks.saat);
  }
}

static void test_dogrulama() {
  uint8_t anahtar[16];
  hex(DOGRULAMA_ANAHTAR, anahtar);
  TEST_ASSERT_EQUAL(20, N(DOGRULAMA));
  for (size_t i = 0; i < N(DOGRULAMA); ++i) {
    const DogrulamaVektor& v = DOGRULAMA[i];
    uint8_t paket[EN_COK_KOMUT + 8];
    const size_t uz = hex(v.paket, paket);
    KilitSayaclari s;
    s.sonSayac = v.son_sayac;
    s.saat = v.kilit_saati;
    Komut k;
    char ileti[96];
    snprintf(ileti, sizeof(ileti), "%s: kod %d", v.ad, v.sonuc);
    TEST_ASSERT_EQUAL_MESSAGE(v.sonuc, dogrula(anahtar, paket, uz, s, k), ileti);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(v.yeni_sayac, s.sonSayac, v.ad);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(v.yeni_saat, s.saat, v.ad);
  }
}

static void test_sonuclar() {
  for (size_t i = 0; i < N(SONUCLAR); ++i) {
    const SonucVektor& v = SONUCLAR[i];
    uint8_t beklenen[SONUC_UZ], paket[SONUC_UZ];
    TEST_ASSERT_EQUAL(SONUC_UZ, hex(v.paket, beklenen));
    sonucPaketle(v.kod, v.sayac, paket);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(beklenen, paket, SONUC_UZ);
    uint8_t kod;
    uint32_t sayac;
    TEST_ASSERT_TRUE(sonucCoz(paket, SONUC_UZ, kod, sayac));
    TEST_ASSERT_EQUAL(v.kod, kod);
    TEST_ASSERT_EQUAL_UINT32(v.sayac, sayac);
    char metin[24];
    snprintf(metin, sizeof(metin), "%u:%lu", (unsigned)kod, (unsigned long)sayac);
    TEST_ASSERT_EQUAL_STRING(v.metin, metin);
  }
  uint8_t kod;
  uint32_t sayac;
  TEST_ASSERT_FALSE(sonucCoz((const uint8_t*)"\0\0\0\0", 4, kod, sayac));
}

// Bir komut kabul edilince aynısı ikinci kez reddedilir; reddedilen komut durumu değiştirmez.
static void test_tekrar_ve_saat_geri_gitmez() {
  uint8_t anahtar[16], p[EN_COK_KOMUT];
  hex(DOGRULAMA_ANAHTAR, anahtar);
  KilitSayaclari s;
  Komut k;
  size_t uz = paketle(anahtar, ISLEM_AC, 5, 2000, 30, nullptr, 0, p);
  TEST_ASSERT_EQUAL(ACILDI, dogrula(anahtar, p, uz, s, k));
  TEST_ASSERT_EQUAL(TEKRAR, dogrula(anahtar, p, uz, s, k));
  // Daha eski zamanlı ama yeni sayaçlı komut pencere içindeyse kabul; saat geri gitmez.
  uz = paketle(anahtar, ISLEM_AC, 6, 1990, 30, nullptr, 0, p);
  TEST_ASSERT_EQUAL(ACILDI, dogrula(anahtar, p, uz, s, k));
  TEST_ASSERT_EQUAL_UINT32(2000, s.saat);
  TEST_ASSERT_EQUAL_UINT32(6, s.sonSayac);
  // zaman + gecerlilik taşması: 64 bitte hesaplanır, süre dolmuş sayılmaz.
  s.saat = 0xFFFFFFF0u;
  uz = paketle(anahtar, ISLEM_AC, 7, 0xFFFFFFFFu, 0xFFFF, nullptr, 0, p);
  TEST_ASSERT_EQUAL(ACILDI, dogrula(anahtar, p, uz, s, k));
  TEST_ASSERT_EQUAL_UINT32(0xFFFFFFFFu, s.saat);
}

static void test_sabit_esit() {
  const uint8_t a[3] = {1, 2, 3}, b[3] = {1, 2, 4};
  TEST_ASSERT_TRUE(sabitEsit(a, 3, a, 3));
  TEST_ASSERT_FALSE(sabitEsit(a, 3, b, 3));
  TEST_ASSERT_FALSE(sabitEsit(a, 2, a, 3));
}

static void test_durum_paketi() {
  Durum d;
  d.pilMv = 5800;
  d.surumAna = 0;
  d.surumAra = 1;
  d.surumYama = 2;
  d.sonSayac = 4000000000u;
  d.saat = 1796000000u;
  d.surgu = SURGU_KILITLI;
  uint8_t c[DURUM_UZ], beklenen[DURUM_UZ];
  durumPaketle(d, c);
  hex("a816" "00" "01" "02" "00286bee" "00c90c6b" "01", beklenen);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(beklenen, c, DURUM_UZ);
}

// Python cryptography AESCCM ile bağımsız üretilmiş paket (README "Olay yayını vektörü").
static void test_olay_paketi() {
  uint8_t anahtar[16], mac[6], beklenen[OLAY_PAKET_UZ], c[OLAY_PAKET_UZ];
  hex("00112233445566778899aabbccddeeff", anahtar);
  hex("c0ffee123456", mac);
  hex("411369d55988e307000000004d5cbd", beklenen);
  OlayDurumu d;
  d.pilYuzde = 85;
  d.kapiAcik = true;
  d.surguKilitli = true;  // BTHome 0x20 = 0
  TEST_ASSERT_EQUAL(OLAY_PAKET_UZ, olayPaketi(mac, anahtar, d, 7, c));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(beklenen, c, OLAY_PAKET_UZ);

  // Çözünce nesneler geri gelir (RCU'nun yaptığı).
  uint8_t nonce[13], acik[OLAY_NESNE_UZ];
  memcpy(nonce, mac, 6);
  nonce[6] = 0xd2;
  nonce[7] = 0xfc;
  nonce[8] = c[0];
  memcpy(nonce + 9, c + 1 + OLAY_NESNE_UZ, 4);
  TEST_ASSERT_TRUE(ccmCoz(anahtar, nonce, 13, nullptr, 0, c + 1, OLAY_NESNE_UZ, c + 11, 4, acik));
  const uint8_t nesneler[] = {0x01, 85, 0x1A, 1, 0x20, 0};
  TEST_ASSERT_EQUAL_HEX8_ARRAY(nesneler, acik, OLAY_NESNE_UZ);
}

// Kapı kaynağı ayarsızsa 0x1A nesnesi yok (13 bayt); beklenen Python AESCCM ile üretildi.
static void test_olay_paketi_kapisiz() {
  uint8_t anahtar[16], mac[6], beklenen[13], c[OLAY_PAKET_EN_COK];
  hex("00112233445566778899aabbccddeeff", anahtar);
  hex("c0ffee123456", mac);
  hex("411369ef58070000005cd599f9", beklenen);
  OlayDurumu d;
  d.pilYuzde = 85;
  d.kapiBiliniyor = false;
  d.kapiAcik = true;  // yok sayılır
  d.surguKilitli = true;
  TEST_ASSERT_EQUAL(13, olayPaketi(mac, anahtar, d, 7, c));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(beklenen, c, 13);
}

// Kapı kaynağı: ayarsız → bilinmiyor; dil / tetik / hall; ters anlamı çevirir; okunmamışsa bilinmiyor.
static void test_kapi_kaynagi() {
  KapiBilgisi b = kapiDurumu(KAPI_AYARSIZ, false, true, true, true);
  TEST_ASSERT_FALSE(b.biliniyor);
  b = kapiDurumu(KAPI_TETIK, false, false, true, true);
  TEST_ASSERT_FALSE(b.biliniyor);
  b = kapiDurumu(7, false, true, true, true);
  TEST_ASSERT_FALSE(b.biliniyor);
  // dil: dil anahtarı etkin = kapalı; kapı girişi yok sayılır
  b = kapiDurumu(KAPI_DIL, false, true, true, false);
  TEST_ASSERT_TRUE(b.biliniyor && !b.acik);
  b = kapiDurumu(KAPI_DIL, false, true, false, true);
  TEST_ASSERT_TRUE(b.biliniyor && b.acik);
  // tetik / hall: kapı girişi etkin = kapalı; dil yok sayılır
  const uint8_t kaynaklar[] = {KAPI_TETIK, KAPI_HALL};
  for (uint8_t k : kaynaklar) {
    b = kapiDurumu(k, false, true, false, true);
    TEST_ASSERT_TRUE(b.biliniyor && !b.acik);
    b = kapiDurumu(k, false, true, true, false);
    TEST_ASSERT_TRUE(b.biliniyor && b.acik);
    b = kapiDurumu(k, true, true, false, true);   // ters: etkin = açık
    TEST_ASSERT_TRUE(b.biliniyor && b.acik);
    b = kapiDurumu(k, true, true, false, false);
    TEST_ASSERT_TRUE(b.biliniyor && !b.acik);
  }
  TEST_ASSERT_EQUAL_STRING("yok", kapiKaynagiAdi(KAPI_AYARSIZ));
  TEST_ASSERT_EQUAL_STRING("hall", kapiKaynagiAdi(KAPI_HALL));
}

// Kart olayı (0x54) olay paketinde: vektörler Python referansından (kart_protokol.olay_paketi).
static void test_kart_olayi_paketi() {
  for (const OlayVektor& v : OLAYLAR) {
    uint8_t anahtar[16], mac[6], beklenen[OLAY_PAKET_EN_COK], c[OLAY_PAKET_EN_COK];
    hex(v.anahtar, anahtar);
    hex(v.mac, mac);
    const size_t uz = strlen(v.paket) / 2;
    hex(v.paket, beklenen);
    OlayDurumu d;
    d.pilYuzde = v.pil;
    d.kapiAcik = v.kapi;
    d.surguKilitli = v.surgu;
    d.kart.no = v.no;
    d.kart.kod = v.kod;
    d.kart.kartId = v.kart_id;
    TEST_ASSERT_EQUAL_MESSAGE(uz, olayPaketi(mac, anahtar, d, v.sayac, c), v.ad);
    TEST_ASSERT_EQUAL_HEX8_ARRAY_MESSAGE(beklenen, c, uz, v.ad);
  }
  TEST_ASSERT_EQUAL(1, sonrakiOlayNo(0xFFFF));
  TEST_ASSERT_EQUAL(2, sonrakiOlayNo(1));
  // Kayıttaki kart_id (doğrulanmadan); sürüm 1 değilse 0
  uint8_t k[KART_KAYIT_UZ] = {0};
  k[0] = 1;
  k[4] = 0x78; k[5] = 0x56; k[6] = 0x34; k[7] = 0x12;
  TEST_ASSERT_EQUAL_HEX32(0x12345678, kartKimligi(k));
  k[0] = 2;
  TEST_ASSERT_EQUAL_HEX32(0, kartKimligi(k));
}

static void test_pil_yuzdesi() {
  TEST_ASSERT_EQUAL(0, pilYuzdesi(3500));
  TEST_ASSERT_EQUAL(0, pilYuzdesi(4000));
  TEST_ASSERT_EQUAL(50, pilYuzdesi(5000));
  TEST_ASSERT_EQUAL(100, pilYuzdesi(6200));
}

static void test_kalici_kayit() {
  KaliciKayit k;
  k.anahtarVar = true;
  for (int i = 0; i < 16; ++i) { k.anahtar[i] = (uint8_t)i; k.olayAnahtari[i] = (uint8_t)(0xA0 + i); }
  k.olayAnahtariVar = true;
  k.sonSayac = 12345;
  k.saat = 1796000000u;
  k.olaySayac = 640;
  k.dnd = true;
  uint8_t b[KAYIT_UZ];
  kayitYaz(k, b);
  KaliciKayit o;
  TEST_ASSERT_TRUE(kayitOku(b, KAYIT_UZ, o));
  TEST_ASSERT_TRUE(o.anahtarVar && o.olayAnahtariVar && o.dnd);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(k.anahtar, o.anahtar, 16);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(k.olayAnahtari, o.olayAnahtari, 16);
  TEST_ASSERT_EQUAL_UINT32(12345, o.sonSayac);
  TEST_ASSERT_EQUAL_UINT32(1796000000u, o.saat);
  TEST_ASSERT_EQUAL_UINT32(640, o.olaySayac);
  // Kapı kaynağı varsayılan ayarsız; yazılıp okunur
  TEST_ASSERT_EQUAL(KAPI_AYARSIZ, o.kapiKaynagi);
  TEST_ASSERT_FALSE(o.kapiTers);
  {
    KaliciKayit kk = k;
    kk.kapiKaynagi = KAPI_HALL;
    kk.kapiTers = true;
    uint8_t bb[KAYIT_UZ];
    kayitYaz(kk, bb);
    TEST_ASSERT_EQUAL_HEX8(0x07, bb[344]);
    KaliciKayit oo;
    TEST_ASSERT_TRUE(kayitOku(bb, KAYIT_UZ, oo));
    TEST_ASSERT_EQUAL(KAPI_HALL, oo.kapiKaynagi);
    TEST_ASSERT_TRUE(oo.kapiTers);
  }
  // Tek bit bozulması ya da yanlış uzunluk: reddedilir ve hedef değişmez.
  b[40] ^= 1;
  KaliciKayit bos;
  TEST_ASSERT_FALSE(kayitOku(b, KAYIT_UZ, bos));
  TEST_ASSERT_FALSE(bos.anahtarVar);
  TEST_ASSERT_FALSE(kayitOku(b, KAYIT_UZ - 1, bos));
  TEST_ASSERT_EQUAL_HEX32(0xCBF43926u, crc32((const uint8_t*)"123456789", 9));
}

static void test_kalici_kayit_v2_kart() {
  KaliciKayit k;
  k.anahtarVar = true;
  k.kartAnahtarlariVar = true;
  for (int i = 0; i < 16; ++i) { k.kOku[i] = (uint8_t)(0x10 + i); k.kPer[i] = (uint8_t)(0x30 + i); }
  k.kart.minSeri = 77;
  k.kart.kat = 12;
  for (uint32_t i = 0; i < KARA_KAPASITE; ++i) karaEkle(k.kart, 1000 + i, 2000 + i, 0);
  uint8_t b[KAYIT_UZ];
  kayitYaz(k, b);
  KaliciKayit o;
  TEST_ASSERT_TRUE(kayitOku(b, KAYIT_UZ, o));
  TEST_ASSERT_TRUE(o.kartAnahtarlariVar);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(k.kOku, o.kOku, 16);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(k.kPer, o.kPer, 16);
  TEST_ASSERT_EQUAL_UINT32(77, o.kart.minSeri);
  TEST_ASSERT_EQUAL(12, o.kart.kat);
  TEST_ASSERT_EQUAL(KARA_KAPASITE, o.kart.karaAdet);
  TEST_ASSERT_EQUAL_UINT32(1031, o.kart.kara[31].kartId);
  TEST_ASSERT_EQUAL_UINT32(2031, o.kart.kara[31].bitis);

  // F0 (v1, 64 bayt) kaydı okunur; kart alanları boş gelir.
  uint8_t v1[KAYIT_V1_UZ] = {0};
  yaz32(v1, KAYIT_SIHIR);
  v1[4] = 1;
  v1[5] = 1 | 4 | 8;  // v1'de 8 biti anlamsız: yok sayılmalı
  for (int i = 0; i < 16; ++i) v1[6 + i] = (uint8_t)i;
  yaz32(v1 + 38, 55);
  yaz32(v1 + 42, 1796000000u);
  yaz32(v1 + 60, crc32(v1, 60));
  KaliciKayit e;
  TEST_ASSERT_TRUE(kayitOku(v1, KAYIT_V1_UZ, e));
  TEST_ASSERT_TRUE(e.anahtarVar && e.dnd);
  TEST_ASSERT_FALSE(e.kartAnahtarlariVar);
  TEST_ASSERT_EQUAL_UINT32(55, e.sonSayac);
  TEST_ASSERT_EQUAL(0, e.kart.karaAdet);
  // Uzunluk ile sürüm uyuşmazsa red.
  TEST_ASSERT_FALSE(kayitOku(b, KAYIT_V1_UZ, e));
  v1[4] = 2;
  yaz32(v1 + 60, crc32(v1, 60));
  TEST_ASSERT_FALSE(kayitOku(v1, KAYIT_V1_UZ, e));
}

// ---- F1 kart ----

static void test_aes_coz_ve_cbc() {
  uint8_t k[16], a[16], c[16], x[16];
  hex(AES_ANAHTAR, k);
  hex(AES_ACIK, a);
  hex(AES_SIFRELI, c);
  Aes128 aes(k);
  aes.sifrele(a, x);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(c, x, 16);
  aes.coz(c, x);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(a, x, 16);

  uint8_t ck[16], iv[16], acik[64], sifreli[64], y[64];
  hex(CBC_ANAHTAR, ck);
  hex(CBC_IV, iv);
  TEST_ASSERT_EQUAL(64, hex(CBC_ACIK, acik));
  hex(CBC_SIFRELI, sifreli);
  TEST_ASSERT_TRUE(cbcSifrele(ck, iv, acik, 64, y));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(sifreli, y, 64);
  TEST_ASSERT_TRUE(cbcCoz(ck, iv, sifreli, 64, y));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(acik, y, 64);
  TEST_ASSERT_FALSE(cbcCoz(ck, iv, sifreli, 63, y));
}

static void test_anahtar_turetme_ve_oturum() {
  for (size_t i = 0; i < N(TURETME); ++i) {
    uint8_t ana[16], uid[7], aid[3], sistem[21], beklenen[16], k[16];
    hex(TURETME[i].ana, ana);
    hex(TURETME[i].uid, uid);
    hex(TURETME[i].aid, aid);
    const size_t su = hex(TURETME[i].sistem, sistem);
    hex(TURETME[i].anahtar, beklenen);
    desfire::turet(ana, uid, aid, sistem, su, k);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(beklenen, k, 16);
  }
  // StayOn kısayolu ikinci vektörle aynı
  uint8_t ana[16], uid[7], beklenen[16], k[16];
  hex(TURETME[1].ana, ana);
  hex(TURETME[1].uid, uid);
  hex(TURETME[1].anahtar, beklenen);
  desfire::kartAnahtari(ana, uid, k);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(beklenen, k, 16);

  uint8_t ok[16], a[16], b[16], enc[16], mac[16], e[16], m[16];
  hex(OTURUM_ANAHTAR, ok);
  hex(OTURUM_RND_A, a);
  hex(OTURUM_RND_B, b);
  hex(OTURUM_ENC, enc);
  hex(OTURUM_MAC, mac);
  desfire::oturumAnahtarlari(ok, a, b, e, m);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(enc, e, 16);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(mac, m, 16);
}

static void test_kart_kararlari() {
  uint8_t kPer[16];
  hex(K_PER, kPer);
  for (size_t i = 0; i < N(KART_KARARLARI); ++i) {
    const KartKararVektor& v = KART_KARARLARI[i];
    uint8_t kayit[KART_KAYIT_UZ], anahtar[16], uid[7];
    TEST_ASSERT_EQUAL(KART_KAYIT_UZ, hex(v.kayit, kayit));
    hex(v.anahtar, anahtar);
    hex(v.uid, uid);
    KartDurumu d;
    d.minSeri = v.min_seri;
    d.kat = v.kat;
    d.karaAdet = v.kara_adet;
    for (uint8_t j = 0; j < v.kara_adet; ++j) d.kara[j] = KaraGirdi{v.kara[j][0], v.kara[j][1]};
    uint32_t yeni = 0;
    const uint8_t kod = kartKarar(uid, kayit, anahtar, kPer, v.saat, d, v.dnd != 0, v.surgu != 0, yeni);
    TEST_ASSERT_EQUAL_MESSAGE(v.sonuc, kod, v.ad);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(v.yeni_min_seri, yeni, v.ad);
  }
}

static void test_telefon_kararlari() {
  uint8_t kPer[16], sinama[SINAMA_UZ], uid[7], kayit[KART_KAYIT_UZ], oda[16], k[16], beklenen[16];
  hex(K_PER, kPer);
  hex(TEL_SINAMA_HEX, sinama);
  hex(TEL_UID, uid);
  TEST_ASSERT_EQUAL(KART_KAYIT_UZ, hex(TEL_KAYIT, kayit));
  for (size_t i = 0; i < N(TELEFON_KARARLARI); ++i) {
    const TelefonVektor& v = TELEFON_KARARLARI[i];
    uint8_t istek[TEL_ISTEK_UZ + 1], anahtar[16];
    const size_t uz = hex(v.istek, istek);
    hex(v.anahtar, anahtar);
    KartDurumu d;
    d.minSeri = v.min_seri;
    d.karaAdet = v.kara_adet;
    for (uint8_t j = 0; j < v.kara_adet; ++j) d.kara[j] = KaraGirdi{v.kara[j][0], v.kara[j][1]};
    uint32_t yeni = 0;
    const uint8_t kod = telefonKarar(istek, uz, v.sinama_var ? sinama : nullptr, anahtar, kPer, v.saat, d, false,
                                     v.surgu != 0, yeni);
    TEST_ASSERT_EQUAL_MESSAGE(v.sonuc, kod, v.ad);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(v.yeni_min_seri, yeni, v.ad);
    if (!strcmp(v.ad, "oda")) memcpy(oda, anahtar, 16);
  }
  // Oturum anahtarı türetmesi StayOn'un telefona verdiğiyle aynı
  telefonOturumAnahtari(oda, uid, kayit, k);
  hex(TEL_K_ODA, beklenen);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(beklenen, k, 16);
}

static void test_kart_paketleme() {
  // vektor_uret.py: misafir(UID, 7, ZAMAN, ZAMAN+86400, 5, [oda, lobi]); personel(30, maske 0b110); ana(31, 0b100)
  uint8_t uid[7], kPer[16], ad[2][16], c[KART_KAYIT_UZ], beklenen[KART_KAYIT_UZ];
  hex(OKUMA_UID, uid);
  hex(K_PER, kPer);
  const KartKararVektor* misafir = nullptr;
  const KartKararVektor* lobi = nullptr;
  const KartKararVektor* personel = nullptr;
  const KartKararVektor* ana = nullptr;
  for (size_t i = 0; i < N(KART_KARARLARI); ++i) {
    const char* a = KART_KARARLARI[i].ad;
    if (!strcmp(a, "misafir_oda")) misafir = &KART_KARARLARI[i];
    if (!strcmp(a, "misafir_lobi_seri_yok")) lobi = &KART_KARARLARI[i];
    if (!strcmp(a, "personel_kat")) personel = &KART_KARARLARI[i];
    if (!strcmp(a, "ana_dnd")) ana = &KART_KARARLARI[i];
  }
  TEST_ASSERT_NOT_NULL(misafir);
  TEST_ASSERT_NOT_NULL(lobi);
  TEST_ASSERT_NOT_NULL(personel);
  TEST_ASSERT_NOT_NULL(ana);
  hex(misafir->anahtar, ad[0]);
  hex(lobi->anahtar, ad[1]);
  hex(misafir->kayit, beklenen);
  TEST_ASSERT_TRUE(misafirPaketle(uid, 7, 1796000000u, 1796086400u, 5, ad, 2, c));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(beklenen, c, KART_KAYIT_UZ);
  hex(OKUMA_KAYIT, beklenen);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(beklenen, c, KART_KAYIT_UZ);
  hex(personel->kayit, beklenen);
  TEST_ASSERT_TRUE(personelPaketle(uid, TUR_PERSONEL, 30, 1796000000u, 1796086400u, 0b110, kPer, c));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(beklenen, c, KART_KAYIT_UZ);
  hex(ana->kayit, beklenen);
  TEST_ASSERT_TRUE(personelPaketle(uid, TUR_ANA, 31, 1796000000u, 1796086400u, 0b100, kPer, c));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(beklenen, c, KART_KAYIT_UZ);
  TEST_ASSERT_FALSE(misafirPaketle(uid, 7, 10, 10, 5, ad, 1, c));  // bitiş = başlangıç
  TEST_ASSERT_FALSE(misafirPaketle(uid, 7, 1, 10, 5, ad, 6, c));   // 5'ten çok kapı
}

static void test_tek_bayt_bozulmasi_acmaz() {
  uint8_t uid[7], kPer[16], oda[16], kayit[KART_KAYIT_UZ];
  hex(OKUMA_UID, uid);
  hex(K_PER, kPer);
  hex(KART_KARARLARI[0].anahtar, oda);
  hex(OKUMA_KAYIT, kayit);
  KartDurumu d;
  uint32_t yeni;
  TEST_ASSERT_EQUAL(ACILDI, kartKarar(uid, kayit, oda, kPer, 1796000060u, d, false, false, yeni));
  // Odanın kilidi için: lobi MAC'i (bayt 28–35) dışındaki her bayt. Lobi MAC'ini bozmak yalnız lobiyi kapatır.
  for (size_t i = 0; i < KART_KAYIT_UZ; ++i) {
    if (i >= KART_BASLIK_UZ + KART_MAC_UZ && i < KART_BASLIK_UZ + 2 * KART_MAC_UZ) continue;
    static const uint8_t BITLER[2] = {0x01, 0x80};
    for (uint8_t x : BITLER) {
      kayit[i] ^= x;
      TEST_ASSERT_NOT_EQUAL(ACILDI, kartKarar(uid, kayit, oda, kPer, 1796000060u, d, false, false, yeni));
      kayit[i] ^= x;
    }
  }
}

static void test_ayar_ve_kara_liste() {
  KartDurumu d;
  uint8_t v[64];
  yaz32(v, 4);
  ayarUygula(d, ISLEM_SERI, v, 4, 0);
  yaz32(v, 2);
  ayarUygula(d, ISLEM_SERI, v, 4, 0);
  TEST_ASSERT_EQUAL_UINT32(4, d.minSeri);
  v[0] = 5;
  ayarUygula(d, ISLEM_KAT, v, 1, 0);
  TEST_ASSERT_EQUAL(5, d.kat);
  const uint32_t T = 1796000000u;
  for (uint32_t i = 0; i < KARA_KAPASITE; ++i) karaEkle(d, i, T + 1000 + i, T);
  karaEkle(d, 3, T + 5000, T);
  TEST_ASSERT_EQUAL(KARA_KAPASITE, d.karaAdet);
  TEST_ASSERT_EQUAL_UINT32(T + 5000, d.kara[3].bitis);
  karaEkle(d, 100, T + 9000, T);  // dolu: bitişi en erken olan (0) çıkar
  TEST_ASSERT_EQUAL(KARA_KAPASITE, d.karaAdet);
  TEST_ASSERT_EQUAL_UINT32(1, d.kara[0].kartId);
  TEST_ASSERT_EQUAL_UINT32(100, d.kara[KARA_KAPASITE - 1].kartId);
  karaEkle(d, 101, T + 9000, T + 1010);  // süresi geçmişler (1..9) temizlenir
  TEST_ASSERT_EQUAL(KARA_KAPASITE - 9 + 1, d.karaAdet);
  ayarUygula(d, ISLEM_KARA_TEMIZLE, v, 0, T);
  TEST_ASSERT_EQUAL(0, d.karaAdet);
  yaz32(v, 1);
  yaz32(v + 4, 2);
  yaz32(v + 8, 3);
  yaz32(v + 12, 4);
  ayarUygula(d, ISLEM_KARA_EKLE, v, 16, T);
  TEST_ASSERT_EQUAL(2, d.karaAdet);
  TEST_ASSERT_EQUAL_UINT32(3, d.kara[1].kartId);
  TEST_ASSERT_EQUAL_UINT32(4, d.kara[1].bitis);
}

// Kayıtlı transkripti oynatan sahte okuyucu: gidenler birebir tutmalı.
struct Oynatici {
  size_t adim = 0;
  bool uyusmazlik = false;
  int bozulacakAdim = -1;
};

static size_t oynat(void* b, const uint8_t* apdu, size_t uz, uint8_t* yanit, size_t kap) {
  Oynatici& o = *static_cast<Oynatici*>(b);
  if (o.adim >= N(OKUMA_ADIMLARI)) return 0;
  uint8_t beklenen[128];
  const size_t bu = hex(OKUMA_ADIMLARI[o.adim].giden, beklenen);
  if (bu != uz || memcmp(beklenen, apdu, uz) != 0) {
    o.uyusmazlik = true;
    return 0;
  }
  const size_t yu = hex(OKUMA_ADIMLARI[o.adim].gelen, yanit);
  TEST_ASSERT_TRUE(yu <= kap);
  if ((int)o.adim == o.bozulacakAdim) yanit[0] ^= 1;
  ++o.adim;
  return yu;
}

static void sabitRndA(void*, uint8_t* c, size_t n) {
  TEST_ASSERT_EQUAL(16, n);
  hex(OKUMA_RND_A, c);
}

static void test_desfire_okuma_transkripti() {
  uint8_t kOku[16], uid[7], k[16], kayit[64], beklenen[64];
  hex(K_OKU, kOku);
  hex(OKUMA_UID, uid);
  hex(OKUMA_KAYIT, beklenen);
  desfire::kartAnahtari(kOku, uid, k);
  Oynatici o;
  TEST_ASSERT_TRUE(desfire::kartOku(oynat, &o, sabitRndA, nullptr, k, kayit));
  TEST_ASSERT_FALSE(o.uyusmazlik);
  TEST_ASSERT_EQUAL(N(OKUMA_ADIMLARI), o.adim);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(beklenen, kayit, 64);

  // Yanıtlardan biri bozulursa (RndB, kart kanıtı, şifreli veri) okuma reddedilir.
  for (int bozuk = 1; bozuk < (int)N(OKUMA_ADIMLARI); ++bozuk) {
    Oynatici b;
    b.bozulacakAdim = bozuk;
    TEST_ASSERT_FALSE(desfire::kartOku(oynat, &b, sabitRndA, nullptr, k, kayit));
  }
  // Yanlış anahtar: kart kanıtı tutmaz.
  k[0] ^= 1;
  Oynatici y;
  TEST_ASSERT_FALSE(desfire::kartOku(oynat, &y, sabitRndA, nullptr, k, kayit));
}

static void test_hex() {
  uint8_t b[2];
  TEST_ASSERT_TRUE(hexCoz("aB0f", b, 2));
  TEST_ASSERT_EQUAL_HEX8(0xAB, b[0]);
  TEST_ASSERT_EQUAL_HEX8(0x0F, b[1]);
  TEST_ASSERT_FALSE(hexCoz("abc", b, 2));
  TEST_ASSERT_FALSE(hexCoz("zz00", b, 2));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_vektor_surumu);
  RUN_TEST(test_rfc4493);
  RUN_TEST(test_komutlar_paketle_ve_coz);
  RUN_TEST(test_dogrulama);
  RUN_TEST(test_sonuclar);
  RUN_TEST(test_telefon_kararlari);
  RUN_TEST(test_tekrar_ve_saat_geri_gitmez);
  RUN_TEST(test_sabit_esit);
  RUN_TEST(test_durum_paketi);
  RUN_TEST(test_olay_paketi);
  RUN_TEST(test_olay_paketi_kapisiz);
  RUN_TEST(test_kapi_kaynagi);
  RUN_TEST(test_kart_olayi_paketi);
  RUN_TEST(test_pil_yuzdesi);
  RUN_TEST(test_kalici_kayit);
  RUN_TEST(test_hex);
  RUN_TEST(test_kalici_kayit_v2_kart);
  RUN_TEST(test_aes_coz_ve_cbc);
  RUN_TEST(test_anahtar_turetme_ve_oturum);
  RUN_TEST(test_kart_kararlari);
  RUN_TEST(test_kart_paketleme);
  RUN_TEST(test_tek_bayt_bozulmasi_acmaz);
  RUN_TEST(test_ayar_ve_kara_liste);
  RUN_TEST(test_desfire_okuma_transkripti);
  return UNITY_END();
}
