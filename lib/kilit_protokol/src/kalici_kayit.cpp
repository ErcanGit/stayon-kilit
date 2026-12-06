#include "kalici_kayit.h"
#include <string.h>
#include "kilit_protokol.h"

namespace kilit {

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
  c[5] = (uint8_t)((k.anahtarVar ? 1 : 0) | (k.olayAnahtariVar ? 2 : 0) | (k.dnd ? 4 : 0));
  memcpy(c + 6, k.anahtar, 16);
  memcpy(c + 22, k.olayAnahtari, 16);
  yaz32(c + 38, k.sonSayac);
  yaz32(c + 42, k.saat);
  yaz32(c + 46, k.olaySayac);
  yaz32(c + 60, crc32(c, 60));
}

bool kayitOku(const uint8_t* v, size_t uz, KaliciKayit& k) {
  if (!v || uz != KAYIT_UZ) return false;
  if (oku32(v) != KAYIT_SIHIR || v[4] != KAYIT_SURUM || oku32(v + 60) != crc32(v, 60)) return false;
  KaliciKayit y;
  y.anahtarVar = v[5] & 1;
  y.olayAnahtariVar = v[5] & 2;
  y.dnd = v[5] & 4;
  memcpy(y.anahtar, v + 6, 16);
  memcpy(y.olayAnahtari, v + 22, 16);
  y.sonSayac = oku32(v + 38);
  y.saat = oku32(v + 42);
  y.olaySayac = oku32(v + 46);
  k = y;
  return true;
}

}  // namespace kilit
