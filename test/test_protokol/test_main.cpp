// Kilit protokolü birim testleri: docs/test-vektorleri.json'daki bütün durumlar (vektorler.h, otomatik üretilir)
// ve kilide özgü parçalar (durum, olay yayını, kalıcı kayıt).
#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "aes.h"
#include "kalici_kayit.h"
#include "kilit_protokol.h"
#include "olay_yayini.h"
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
  TEST_ASSERT_EQUAL(12, N(DOGRULAMA));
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
  // Tek bit bozulması ya da yanlış uzunluk: reddedilir ve hedef değişmez.
  b[40] ^= 1;
  KaliciKayit bos;
  TEST_ASSERT_FALSE(kayitOku(b, KAYIT_UZ, bos));
  TEST_ASSERT_FALSE(bos.anahtarVar);
  TEST_ASSERT_FALSE(kayitOku(b, KAYIT_UZ - 1, bos));
  TEST_ASSERT_EQUAL_HEX32(0xCBF43926u, crc32((const uint8_t*)"123456789", 9));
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
  RUN_TEST(test_tekrar_ve_saat_geri_gitmez);
  RUN_TEST(test_sabit_esit);
  RUN_TEST(test_durum_paketi);
  RUN_TEST(test_olay_paketi);
  RUN_TEST(test_pil_yuzdesi);
  RUN_TEST(test_kalici_kayit);
  RUN_TEST(test_hex);
  return UNITY_END();
}
