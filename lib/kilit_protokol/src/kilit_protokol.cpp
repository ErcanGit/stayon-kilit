#include "kilit_protokol.h"
#include <string.h>
#include "aes.h"

namespace kilit {

const char* sonucAdi(uint8_t kod) {
  switch (kod) {
    case ACILDI: return "tamam";
    case IMZA: return "imza";
    case TEKRAR: return "tekrar";
    case SURE: return "sure";
    case BICIM: return "bicim";
    case MOTOR: return "motor";
    case SURGULU: return "surgulu";
    case ULASILAMADI: return "ulasilamadi";
  }
  return "?";
}

bool coz(const uint8_t* paket, size_t uz, Komut& k) {
  if (!paket || uz < BASLIK_UZ + MAC_UZ) return false;
  const uint8_t veriUz = paket[12];
  if (paket[0] != SURUM || veriUz > EN_COK_VERI || uz != BASLIK_UZ + veriUz + MAC_UZ) return false;
  k.islem = paket[1];
  k.sayac = oku32(paket + 2);
  k.zaman = oku32(paket + 6);
  k.gecerlilik = oku16(paket + 10);
  k.veriUz = veriUz;
  memcpy(k.veri, paket + BASLIK_UZ, veriUz);
  return true;
}

bool veriGecerli(uint8_t islem, const uint8_t* veri, size_t uz) {
  switch (islem) {
    case ISLEM_AC:
    case ISLEM_KARA_TEMIZLE: return uz == 0;
    case ISLEM_DND: return uz == 1 && veri[0] <= 1;
    case ISLEM_SERI: return uz == 4;
    case ISLEM_KARA_EKLE: return uz > 0 && uz <= 8 * KARA_EN_COK_EKLE && uz % 8 == 0;
    case ISLEM_KAT: return uz == 1 && veri[0] <= EN_COK_KAT;
  }
  return false;
}

Sonuc dogrula(const uint8_t anahtar[16], const uint8_t* paket, size_t uz, KilitSayaclari& s, Komut& k) {
  Komut c;
  // 1. Biçim
  if (!coz(paket, uz, c) || !veriGecerli(c.islem, c.veri, c.veriUz)) return BICIM;
  // 2. İmza
  uint8_t etiket[16];
  cmac(anahtar, paket, uz - MAC_UZ, etiket);
  const bool imzaTamam = sabitEsit(etiket, MAC_UZ, paket + uz - MAC_UZ, MAC_UZ);
  memset(etiket, 0, sizeof(etiket));
  if (!imzaTamam) return IMZA;
  // 3. Tekrar
  if (c.sayac <= s.sonSayac) return TEKRAR;
  // 4. Süre (taşmasın diye 64 bit)
  if ((uint64_t)s.saat > (uint64_t)c.zaman + c.gecerlilik) return SURE;
  // 5. Kabul
  s.sonSayac = c.sayac;
  if (c.zaman > s.saat) s.saat = c.zaman;
  k = c;
  return ACILDI;
}

size_t paketle(const uint8_t anahtar[16], uint8_t islem, uint32_t sayac, uint32_t zaman, uint16_t gecerlilik,
               const uint8_t* veri, size_t veriUz, uint8_t* cikti) {
  if (sayac == 0 || gecerlilik == 0 || veriUz > EN_COK_VERI || (veriUz && !veri)) return 0;
  cikti[0] = SURUM;
  cikti[1] = islem;
  yaz32(cikti + 2, sayac);
  yaz32(cikti + 6, zaman);
  yaz16(cikti + 10, gecerlilik);
  cikti[12] = (uint8_t)veriUz;
  if (veriUz) memcpy(cikti + BASLIK_UZ, veri, veriUz);
  const size_t govde = BASLIK_UZ + veriUz;
  uint8_t etiket[16];
  cmac(anahtar, cikti, govde, etiket);
  memcpy(cikti + govde, etiket, MAC_UZ);
  return govde + MAC_UZ;
}

bool sayacAl(const uint8_t* paket, size_t uz, uint32_t& sayac) {
  if (!paket || uz < 6) return false;
  sayac = oku32(paket + 2);
  return true;
}

void sonucPaketle(uint8_t kod, uint32_t sayac, uint8_t cikti[SONUC_UZ]) {
  cikti[0] = kod;
  yaz32(cikti + 1, sayac);
}

bool sonucCoz(const uint8_t* veri, size_t uz, uint8_t& kod, uint32_t& sayac) {
  if (!veri || uz != SONUC_UZ) return false;
  kod = veri[0];
  sayac = oku32(veri + 1);
  return true;
}

void durumPaketle(const Durum& d, uint8_t c[DURUM_UZ]) {
  yaz16(c, d.pilMv);
  c[2] = d.surumAna;
  c[3] = d.surumAra;
  c[4] = d.surumYama;
  yaz32(c + 5, d.sonSayac);
  yaz32(c + 9, d.saat);
  c[13] = d.surgu;
}

bool sabitEsit(const uint8_t* a, size_t aUz, const uint8_t* b, size_t bUz) {
  // Python _esit ile aynı: uzunluk farkı ve kısa olanın baytları. Uzunluklar gizli değildir; içerik
  // karşılaştırması ilk farkta durmaz.
  uint8_t fark = aUz != bUz ? 1 : 0;
  const size_t n = aUz < bUz ? aUz : bUz;
  for (size_t i = 0; i < n; ++i) fark |= (uint8_t)(a[i] ^ b[i]);
  return fark == 0;
}

static int hexDeger(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool hexCoz(const char* m, uint8_t* cikti, size_t uz) {
  if (!m || strlen(m) != uz * 2) return false;
  for (size_t i = 0; i < uz; ++i) {
    const int y = hexDeger(m[2 * i]), a = hexDeger(m[2 * i + 1]);
    if (y < 0 || a < 0) return false;
    cikti[i] = (uint8_t)((y << 4) | a);
  }
  return true;
}

}  // namespace kilit
