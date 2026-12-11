#pragma once
// Kilidin kalıcı kaydı (anahtarlar, son sayaç, saat). Biçim burada, dosyaya yazma src/kalici.cpp'de.
// Arduino'ya bağımlı değil: bozuk/eski kayıt reddi birim testinde denenir.
#include <stddef.h>
#include <stdint.h>
#include "kart_kaydi.h"

namespace kilit {

constexpr uint32_t KAYIT_SIHIR = 0x4B4C5453;  // "STLK"
constexpr uint8_t KAYIT_SURUM = 2;
constexpr size_t KAYIT_UZ = 384;
constexpr size_t KAYIT_V1_UZ = 64;  // F0 kaydı: okunur, ilk kayıtta v2 olarak yazılır

struct KaliciKayit {
  bool anahtarVar = false;
  uint8_t anahtar[16] = {0};       // kilit anahtarı (komut imzası)
  bool olayAnahtariVar = false;
  uint8_t olayAnahtari[16] = {0};  // BTHome olay yayını
  uint32_t sonSayac = 0;
  uint32_t saat = 0;               // en son kaydedilen saat (açılışta saat buradan devam eder)
  uint32_t olaySayac = 0;          // BTHome sayacının üst sınırı (açılışta buradan devam, hiç geri gitmez)
  bool dnd = false;
  // F1 kart
  bool kartAnahtarlariVar = false;
  uint8_t kOku[16] = {0};          // DESFire okuma ana anahtarı (kart anahtarı UID'ye türetilir)
  uint8_t kPer[16] = {0};          // personel / ana kart MAC anahtarı
  KartDurumu kart;                 // min_seri, kat, kara liste
  // Kapı kaynağı (kapi_kaynagi.h): kurulumda seçilir; eski kayıtta 0 = ayarsız
  uint8_t kapiKaynagi = 0;
  bool kapiTers = false;
};

// v2 bayt düzeni: sihir(4) surum(1) bayrak(1) anahtar(16) olay(16) son_sayac(4) saat(4) olay_sayac(4)
// k_oku(16) k_per(16) min_seri(4) kat(1) kara_adet(1) kara(32 × 8) kapi(1) ayrılmış(35) crc32(4) = 384.
// kapi: bit 0–1 kaynak (0 ayarsız, 1 dil, 2 tetik, 3 hall), bit 2 ters. Önceki v2 kayıtlarında 0 (ayarsız).
// bayrak: 1 anahtar, 2 olay anahtarı, 4 dnd, 8 kart anahtarları.
// v1 (64 bayt): ilk 50 bayt aynı, ayrılmış(10), crc32(4); kart alanları boş okunur.
void kayitYaz(const KaliciKayit& k, uint8_t cikti[KAYIT_UZ]);
bool kayitOku(const uint8_t* veri, size_t uz, KaliciKayit& k);

uint32_t crc32(const uint8_t* veri, size_t uz);

}  // namespace kilit
