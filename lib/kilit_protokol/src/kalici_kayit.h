#pragma once
// Kilidin kalıcı kaydı (anahtarlar, son sayaç, saat). Biçim burada, dosyaya yazma src/kalici.cpp'de.
// Arduino'ya bağımlı değil: bozuk/eski kayıt reddi birim testinde denenir.
#include <stddef.h>
#include <stdint.h>

namespace kilit {

constexpr uint32_t KAYIT_SIHIR = 0x4B4C5453;  // "STLK"
constexpr uint8_t KAYIT_SURUM = 1;
constexpr size_t KAYIT_UZ = 64;

struct KaliciKayit {
  bool anahtarVar = false;
  uint8_t anahtar[16] = {0};       // kilit anahtarı (komut imzası)
  bool olayAnahtariVar = false;
  uint8_t olayAnahtari[16] = {0};  // BTHome olay yayını
  uint32_t sonSayac = 0;
  uint32_t saat = 0;               // en son kaydedilen saat (açılışta saat buradan devam eder)
  uint32_t olaySayac = 0;          // BTHome sayacının üst sınırı (açılışta buradan devam, hiç geri gitmez)
  bool dnd = false;
};

// Bayt düzeni: sihir(4) surum(1) bayrak(1) anahtar(16) olay(16) son_sayac(4) saat(4) olay_sayac(4)
// ayrılmış(10) crc32(4) = 64.
void kayitYaz(const KaliciKayit& k, uint8_t cikti[KAYIT_UZ]);
bool kayitOku(const uint8_t* veri, size_t uz, KaliciKayit& k);

uint32_t crc32(const uint8_t* veri, size_t uz);

}  // namespace kilit
