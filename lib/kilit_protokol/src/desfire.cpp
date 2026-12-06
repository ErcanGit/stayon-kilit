#include "desfire.h"
#include <string.h>
#include "aes.h"
#include "kilit_protokol.h"

namespace kilit {
namespace desfire {

static const uint8_t SISTEM[6] = {'S', 't', 'a', 'y', 'O', 'n'};
static const uint8_t SIFIR[16] = {0};

void turet(const uint8_t ana[16], const uint8_t uid[7], const uint8_t aid[3], const uint8_t* sistem, size_t sistemUz,
           uint8_t cikti[16]) {
  uint8_t g[32];
  if (sistemUz > 21) sistemUz = 21;
  g[0] = 0x01;
  memcpy(g + 1, uid, 7);
  memcpy(g + 8, aid, 3);
  memcpy(g + 11, sistem, sistemUz);
  cmac(ana, g, 11 + sistemUz, cikti);
}

void kartAnahtari(const uint8_t ana[16], const uint8_t uid[7], uint8_t cikti[16]) {
  turet(ana, uid, AID, SISTEM, sizeof(SISTEM), cikti);
}

void oturumAnahtarlari(const uint8_t k[16], const uint8_t a[16], const uint8_t b[16], uint8_t enc[16],
                       uint8_t mac[16]) {
  uint8_t sv[32];
  sv[2] = 0x00;
  sv[3] = 0x01;
  sv[4] = 0x00;
  sv[5] = 0x80;
  sv[6] = a[0];
  sv[7] = a[1];
  for (int i = 0; i < 6; ++i) sv[8 + i] = (uint8_t)(a[2 + i] ^ b[i]);
  memcpy(sv + 14, b + 6, 10);
  memcpy(sv + 24, a + 8, 8);
  sv[0] = 0xA5;
  sv[1] = 0x5A;
  cmac(k, sv, 32, enc);
  sv[0] = 0x5A;
  sv[1] = 0xA5;
  cmac(k, sv, 32, mac);
  memset(sv, 0, sizeof(sv));
}

static void solaDondur(const uint8_t g[16], uint8_t c[16]) {
  memcpy(c, g + 1, 15);
  c[15] = g[0];
}

// EV2 MAC: CMAC'ın tek sıradaki 8 baytı.
static void macT(const uint8_t anahtar[16], const uint8_t* v, size_t uz, uint8_t m[8]) {
  uint8_t t[16];
  cmac(anahtar, v, uz, t);
  for (int i = 0; i < 8; ++i) m[i] = t[2 * i + 1];
}

namespace {

struct Baglanti {
  Aktar aktar;
  void* baglam;
  uint8_t yanit[EN_COK_YANIT];
  size_t govdeUz;
  uint8_t durum;

  Baglanti(Aktar a, void* b) : aktar(a), baglam(b), govdeUz(0), durum(0xFF) {}

  // 90 INS 00 00 [Lc veri] 00 gönderir; yanıtı 91 durum ile ayırır.
  bool gonder(uint8_t ins, const uint8_t* veri, size_t uz) {
    uint8_t apdu[EN_COK_APDU];
    if (uz + 6 > sizeof(apdu)) return false;
    size_t n = 0;
    apdu[n++] = 0x90;
    apdu[n++] = ins;
    apdu[n++] = 0x00;
    apdu[n++] = 0x00;
    if (uz) {
      apdu[n++] = (uint8_t)uz;
      memcpy(apdu + n, veri, uz);
      n += uz;
    }
    apdu[n++] = 0x00;
    const size_t y = aktar(baglam, apdu, n, yanit, sizeof(yanit));
    if (y < 2 || y > sizeof(yanit) || yanit[y - 2] != 0x91) return false;
    durum = yanit[y - 1];
    govdeUz = y - 2;
    return true;
  }
};

}  // namespace

bool kartOku(Aktar aktar, void* ab, Rastgele rastgele, void* rb, const uint8_t k[16], uint8_t kayit[DOSYA_UZ]) {
  Baglanti b(aktar, ab);
  bool tamam = false;
  uint8_t rndA[16], rndB[16], x[32], y[32], enc[16], mac[16], ti[4], m[8];
  do {
    // 1. SelectApplication
    if (!b.gonder(0x5A, AID, 3) || b.durum != 0x00) break;
    // 2. AuthenticateEV2First(anahtar 1, PCDcap2 yok)
    const uint8_t auth[2] = {ANAHTAR_OKUMA, 0x00};
    if (!b.gonder(0x71, auth, 2) || b.durum != 0xAF || b.govdeUz != 16) break;
    cbcCoz(k, SIFIR, b.yanit, 16, rndB);
    rastgele(rb, rndA, 16);
    memcpy(x, rndA, 16);
    solaDondur(rndB, x + 16);
    cbcSifrele(k, SIFIR, x, 32, y);
    if (!b.gonder(0xAF, y, 32) || b.durum != 0x00 || b.govdeUz != 32) break;
    cbcCoz(k, SIFIR, b.yanit, 32, x);
    solaDondur(rndA, y);
    if (!sabitEsit(x + 4, 16, y, 16)) break;  // kart RndA'yı bilmiyor: anahtar yanlış
    memcpy(ti, x, 4);
    oturumAnahtarlari(k, rndA, rndB, enc, mac);
    // 3. ReadData(dosya 1, konum 0, 64 bayt), CommMode.Full. Komut sayacı 0.
    uint8_t baslik[7] = {DOSYA_NO, 0, 0, 0, (uint8_t)DOSYA_UZ, 0, 0};
    uint8_t mg[1 + 2 + 4 + 7];
    mg[0] = 0xAD;
    mg[1] = 0;
    mg[2] = 0;
    memcpy(mg + 3, ti, 4);
    memcpy(mg + 7, baslik, 7);
    macT(mac, mg, sizeof(mg), m);
    uint8_t komut[15];
    memcpy(komut, baslik, 7);
    memcpy(komut + 7, m, 8);
    if (!b.gonder(0xAD, komut, sizeof(komut)) || b.durum != 0x00) break;
    // Yanıt: şifreli (64 + 16 dolgu) | MAC(8). Sayaç artık 1.
    const size_t sifreliUz = DOSYA_UZ + 16;
    if (b.govdeUz != sifreliUz + 8) break;
    uint8_t ym[1 + 2 + 4 + sifreliUz];
    ym[0] = 0x00;
    ym[1] = 1;
    ym[2] = 0;
    memcpy(ym + 3, ti, 4);
    memcpy(ym + 7, b.yanit, sifreliUz);
    macT(mac, ym, sizeof(ym), m);
    if (!sabitEsit(m, 8, b.yanit + sifreliUz, 8)) break;
    uint8_t iv[16] = {0x5A, 0xA5};
    memcpy(iv + 2, ti, 4);
    iv[6] = 1;
    Aes128(enc).sifrele(iv, iv);
    uint8_t acik[sifreliUz];
    cbcCoz(enc, iv, b.yanit, sifreliUz, acik);
    // Dolgu: tam 16 baytlık 80 00..00 bloğu
    bool dolguTamam = acik[DOSYA_UZ] == 0x80;
    for (size_t i = DOSYA_UZ + 1; i < sifreliUz; ++i) dolguTamam = dolguTamam && acik[i] == 0;
    if (!dolguTamam) break;
    memcpy(kayit, acik, DOSYA_UZ);
    memset(acik, 0, sizeof(acik));
    tamam = true;
  } while (false);
  memset(enc, 0, sizeof(enc));
  memset(mac, 0, sizeof(mac));
  memset(rndA, 0, sizeof(rndA));
  return tamam;
}

}  // namespace desfire
}  // namespace kilit
