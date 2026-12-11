#include "kalici_kayit.h"
#include <string.h>
#include "kilit_protokol.h"

namespace kilit {

static constexpr size_t KAYIT_KAPI = 88 + 8 * KARA_KAPASITE;  // 344: kara listeden sonraki ilk bayt

uint32_t crc32(const uint8_t* p, size_t uz) {
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < uz; ++i) {
    c ^= p[i];
    for (int b = 0; b < 8; ++b) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
  }
  return ~c;
}

void kayitYaz(const KaliciKayit& k, uint8_t c[KAYIT_UZ]) {
  memset(c, 0, KAYIT_UZ);
  yaz32(c, KAYIT_SIHIR);
  c[4] = KAYIT_SURUM;
  c[5] = (uint8_t)((k.anahtarVar ? 1 : 0) | (k.olayAnahtariVar ? 2 : 0) | (k.dnd ? 4 : 0) |
                   (k.kartAnahtarlariVar ? 8 : 0));
  memcpy(c + 6, k.anahtar, 16);
  memcpy(c + 22, k.olayAnahtari, 16);
  yaz32(c + 38, k.sonSayac);
  yaz32(c + 42, k.saat);
  yaz32(c + 46, k.olaySayac);
  memcpy(c + 50, k.kOku, 16);
  memcpy(c + 66, k.kPer, 16);
  yaz32(c + 82, k.kart.minSeri);
  c[86] = k.kart.kat;
  const uint8_t adet = k.kart.karaAdet > KARA_KAPASITE ? KARA_KAPASITE : k.kart.karaAdet;
  c[87] = adet;
  for (uint8_t i = 0; i < adet; ++i) {
    yaz32(c + 88 + 8 * i, k.kart.kara[i].kartId);
    yaz32(c + 92 + 8 * i, k.kart.kara[i].bitis);
  }
  c[KAYIT_KAPI] = (uint8_t)((k.kapiKaynagi & 3) | (k.kapiTers ? 4 : 0));
  yaz32(c + KAYIT_UZ - 4, crc32(c, KAYIT_UZ - 4));
}

bool kayitOku(const uint8_t* v, size_t uz, KaliciKayit& k) {
  if (!v || uz < 6 || oku32(v) != KAYIT_SIHIR) return false;
  const bool v1 = v[4] == 1 && uz == KAYIT_V1_UZ;
  const bool v2 = v[4] == KAYIT_SURUM && uz == KAYIT_UZ;
  if (!(v1 || v2) || oku32(v + uz - 4) != crc32(v, uz - 4)) return false;
  KaliciKayit y;
  y.anahtarVar = v[5] & 1;
  y.olayAnahtariVar = v[5] & 2;
  y.dnd = v[5] & 4;
  memcpy(y.anahtar, v + 6, 16);
  memcpy(y.olayAnahtari, v + 22, 16);
  y.sonSayac = oku32(v + 38);
  y.saat = oku32(v + 42);
  y.olaySayac = oku32(v + 46);
  if (v2) {
    if (v[86] > 63 || v[87] > KARA_KAPASITE) return false;
    y.kartAnahtarlariVar = v[5] & 8;
    memcpy(y.kOku, v + 50, 16);
    memcpy(y.kPer, v + 66, 16);
    y.kart.minSeri = oku32(v + 82);
    y.kart.kat = v[86];
    y.kart.karaAdet = v[87];
    for (uint8_t i = 0; i < y.kart.karaAdet; ++i) {
      y.kart.kara[i].kartId = oku32(v + 88 + 8 * i);
      y.kart.kara[i].bitis = oku32(v + 92 + 8 * i);
    }
    y.kapiKaynagi = v[KAYIT_KAPI] & 3;
    y.kapiTers = v[KAYIT_KAPI] & 4;
  }
  k = y;
  return true;
}

}  // namespace kilit
