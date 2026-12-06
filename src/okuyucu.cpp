// CLRC663 kart okuyucu (SPI): ISO 14443A seçim + ISO-DEP (T=CL) blok aktarımı. Kart protokolü (DESFire) ve
// kararlar lib/kilit_protokol'da; burası yalnız "kart var mı, UID ne, APDU gönder/al".
//
// DİKKAT: Donanımda denenmedi. Yazmaç adresleri ve LoadProtocol akışı NXP CLRC663 veri sayfasından (Rev. 4.x) ve
// NXP RC663 HAL'ından yazıldı; ilk masa denemesinde (CLRC663 + anten + DESFire EV3) doğrulanacak. Zamanlayıcı ve
// anten ayarları (DrvMode, TxAmp, RxAna) kartın anten devresine göre yeniden ayarlanır.
//
// Güç: okuyucu PDOWN yüksekken kapalıdır. F1 masa denemesi 300 ms aralıkla yoklar (pil için değil);
// F2'de CLRC663'ün düşük güçlü kart algılaması (LPCD) ve IRQ ile uyanma kullanılacak.
#include <SPI.h>
#include <nrf_soc.h>
#include "donanim.h"
#include "pinler.h"

namespace okuyucu {

// ---- Yazmaçlar ----
static constexpr uint8_t R_KOMUT = 0x00, R_FIFO_KONTROL = 0x02, R_FIFO_UZ = 0x03, R_FIFO = 0x05, R_IRQ0 = 0x06,
                         R_IRQ1 = 0x07, R_HATA = 0x0A, R_RX_BIT = 0x0C, R_T0_KONTROL = 0x0F, R_T0_YUKLE_Y = 0x10,
                         R_T0_YUKLE_D = 0x11, R_TX_CRC = 0x2C, R_RX_CRC = 0x2D, R_TX_BIT = 0x2E;
static constexpr uint8_t K_BOSTA = 0x00, K_ALVER = 0x07, K_PROTOKOL_YUKLE = 0x0D;
static constexpr uint8_t IRQ0_RX = 0x04, IRQ0_HATA = 0x02, IRQ1_T0 = 0x01;
static constexpr uint32_t SPI_HIZ = 4000000;

static SPISettings ayar(SPI_HIZ, MSBFIRST, SPI_MODE0);
static bool acik = false;
static uint8_t blokNo = 0;
static uint16_t kartCerceve = 32;  // FSC: kartın kabul ettiği en büyük çerçeve (ATS'ten)

static void yaz(uint8_t r, uint8_t v) {
  SPI.beginTransaction(ayar);
  digitalWrite(pin::OKUYUCU_NSS, LOW);
  SPI.transfer((uint8_t)(r << 1));
  SPI.transfer(v);
  digitalWrite(pin::OKUYUCU_NSS, HIGH);
  SPI.endTransaction();
}

static uint8_t oku(uint8_t r) {
  SPI.beginTransaction(ayar);
  digitalWrite(pin::OKUYUCU_NSS, LOW);
  SPI.transfer((uint8_t)((r << 1) | 1));
  const uint8_t v = SPI.transfer(0);
  digitalWrite(pin::OKUYUCU_NSS, HIGH);
  SPI.endTransaction();
  return v;
}

// Zaman aşımı: T0, 211,875 kHz saatle (13,56 MHz / 64); ms cinsinden.
static void zamanAsimi(uint16_t ms) {
  const uint32_t tik = (uint32_t)ms * 212;
  const uint16_t y = tik > 0xFFFF ? 0xFFFF : (uint16_t)tik;
  yaz(R_T0_KONTROL, 0x98);  // tek atış, alım sonunda durur, 211,875 kHz
  yaz(R_T0_YUKLE_Y, (uint8_t)(y >> 8));
  yaz(R_T0_YUKLE_D, (uint8_t)y);
}

// Gönder ve al. sonBitler: son baytta gönderilecek bit sayısı (REQA için 7, yoksa 0).
static int alver(const uint8_t* g, size_t uz, uint8_t* a, size_t kap, uint8_t sonBitler, uint16_t ms) {
  yaz(R_KOMUT, K_BOSTA);
  yaz(R_FIFO_KONTROL, 0x10);  // FIFO boşalt
  yaz(R_IRQ0, 0x7F);          // kesme bayraklarını temizle
  yaz(R_IRQ1, 0x7F);
  yaz(R_TX_BIT, (uint8_t)(0x08 | (sonBitler & 7)));
  zamanAsimi(ms);
  for (size_t i = 0; i < uz; ++i) yaz(R_FIFO, g[i]);
  yaz(R_KOMUT, K_ALVER);
  const uint32_t bas = millis();
  for (;;) {
    const uint8_t i0 = oku(R_IRQ0), i1 = oku(R_IRQ1);
    if (i0 & IRQ0_HATA) return -1;
    if (i0 & IRQ0_RX) break;
    if ((i1 & IRQ1_T0) || millis() - bas > (uint32_t)ms + 20) return -1;
  }
  if (oku(R_HATA)) return -1;
  size_t n = oku(R_FIFO_UZ);
  if (n > kap) return -1;
  for (size_t i = 0; i < n; ++i) a[i] = oku(R_FIFO);
  return (int)n;
}

static void crc(bool ac) {
  yaz(R_TX_CRC, ac ? 0x19 : 0x18);  // ön değer 6363 (14443A), CRC16
  yaz(R_RX_CRC, ac ? 0x19 : 0x18);
}

static void kapat() {
  digitalWrite(pin::OKUYUCU_PDOWN, HIGH);
  acik = false;
}

static bool ac() {
  if (acik) return true;
  digitalWrite(pin::OKUYUCU_PDOWN, LOW);
  delay(3);
  yaz(R_KOMUT, K_BOSTA);
  yaz(R_FIFO_KONTROL, 0x10);
  yaz(R_FIFO, 0x00);  // LoadProtocol: TX = 0 (14443A 106), RX = 0
  yaz(R_FIFO, 0x00);
  yaz(R_KOMUT, K_PROTOKOL_YUKLE);
  delay(2);
  yaz(R_KOMUT, K_BOSTA);
  acik = true;
  return true;
}

void baslat() {
  pinMode(pin::OKUYUCU_NSS, OUTPUT);
  digitalWrite(pin::OKUYUCU_NSS, HIGH);
  pinMode(pin::OKUYUCU_PDOWN, OUTPUT);
  kapat();
  SPI.setPins(pin::OKUYUCU_MISO, pin::OKUYUCU_SCK, pin::OKUYUCU_MOSI);
  SPI.begin();
}

// ISO 14443-3A: REQA → ATQA, iki kaskat seviyesi (7 baytlık UID), SAK; sonra ISO-DEP için RATS.
bool kartBul(uint8_t uid[7], uint8_t& uidUz) {
  uidUz = 0;
  if (!ac()) return false;
  uint8_t y[32];
  crc(false);
  yaz(R_RX_BIT, 0x80);
  const uint8_t reqa = 0x26;
  if (alver(&reqa, 1, y, sizeof(y), 7, 2) != 2) return false;
  uint8_t sak = 0;
  for (uint8_t seviye = 0; seviye < 2; ++seviye) {
    const uint8_t sel = seviye == 0 ? 0x93 : 0x95;
    crc(false);
    const uint8_t anti[2] = {sel, 0x20};
    if (alver(anti, 2, y, sizeof(y), 0, 2) != 5) return false;
    if ((uint8_t)(y[0] ^ y[1] ^ y[2] ^ y[3]) != y[4]) return false;  // BCC
    uint8_t secim[7] = {sel, 0x70, y[0], y[1], y[2], y[3], y[4]};
    crc(true);
    if (alver(secim, 7, y + 8, sizeof(y) - 8, 0, 2) != 1) return false;
    sak = y[8];
    if (secim[2] == 0x88) {  // kaskat etiketi: UID devam ediyor
      memcpy(uid + uidUz, secim + 3, 3);
      uidUz += 3;
      if (!(sak & 0x04)) return false;
    } else {
      memcpy(uid + uidUz, secim + 2, 4);
      uidUz += 4;
      break;
    }
  }
  if (uidUz != 7 || !(sak & 0x20)) return false;  // DESFire: 7 bayt UID ve ISO-DEP desteği
  // RATS: FSDI 5 (64 bayt), CID 0
  const uint8_t rats[2] = {0xE0, 0x50};
  const int n = alver(rats, 2, y, sizeof(y), 0, 10);
  if (n < 1) return false;
  static const uint16_t FSC[9] = {16, 24, 32, 40, 48, 64, 96, 128, 256};
  kartCerceve = n >= 2 && (y[1] & 0x0F) <= 8 ? FSC[y[1] & 0x0F] : 32;
  blokNo = 0;
  return true;
}

// ISO 14443-4 I-blok aktarımı; WTX ve kart tarafı zincirleme desteklenir, okuyucu tarafı zincirleme yok
// (DESFire okuma komutlarımız 32 baytın altında).
size_t aktar(void*, const uint8_t* apdu, size_t uz, uint8_t* yanit, size_t kap) {
  if (!acik || uz + 3 > kartCerceve) return 0;
  uint8_t g[72], a[72];
  g[0] = (uint8_t)(0x02 | blokNo);
  memcpy(g + 1, apdu, uz);
  size_t gUz = uz + 1, topla = 0;
  crc(true);
  for (int deneme = 0; deneme < 8; ++deneme) {
    const int n = alver(g, gUz, a, sizeof(a), 0, 80);
    if (n < 1) return 0;
    const uint8_t pcb = a[0];
    if ((pcb & 0xF7) == 0xF2) {  // S(WTX): aynı değerle onayla
      g[0] = 0xF2;
      g[1] = a[1] & 0x3F;
      gUz = 2;
      continue;
    }
    if ((pcb & 0xE2) != 0x02) return 0;  // I-blok bekleniyordu
    blokNo ^= 1;
    if (topla + (size_t)(n - 1) > kap) return 0;
    memcpy(yanit + topla, a + 1, n - 1);
    topla += n - 1;
    if (!(pcb & 0x10)) return topla;  // zincir sonu
    g[0] = (uint8_t)(0xA2 | blokNo);  // R(ACK): devamını iste
    gUz = 1;
  }
  return 0;
}

void birak() {
  // S(DESELECT) ve alan kapatma
  if (acik) {
    const uint8_t d = 0xC2;
    uint8_t a[4];
    crc(true);
    alver(&d, 1, a, sizeof(a), 0, 5);
  }
  kapat();
}

void rastgele(void*, uint8_t* c, size_t n) {
  // SoftDevice açıkken donanım RNG'si sd_rand üzerinden; havuz boşsa bekler.
  size_t i = 0;
  while (i < n) {
    uint8_t hazir = 0;
    sd_rand_application_bytes_available_get(&hazir);
    if (!hazir) {
      delay(1);
      continue;
    }
    const uint8_t k = (uint8_t)((size_t)hazir < n - i ? hazir : n - i);
    if (sd_rand_application_vector_get(c + i, k) == NRF_SUCCESS) i += k;
  }
}

}  // namespace okuyucu
