#pragma once
// Olay yayını (docs/Protokol.md bölüm 5): BTHome v2 şifreli hizmet verisi (UUID 0xFCD2). RCU'nun BLE kapı
// sensörü için kullandığı biçimin aynısı (stayon-rcu/lib/kurallar/src/bthome.*):
//   [aygıt bilgisi][şifreli nesneler][sayaç 4][MIC 4]
//   AES-CCM, nonce = MAC (6, görünen sırayla) + d2 fc + aygıt bilgisi + sayaç (4, küçük uçlu), etiket 4 bayt.
#include <stddef.h>
#include <stdint.h>

namespace kilit {

constexpr uint16_t BTHOME_UUID = 0xFCD2;
constexpr uint8_t BTHOME_BILGI_SIFRELI = 0x41;  // sürüm 2 (bit 5–7) + şifreli (bit 0)
constexpr size_t OLAY_NESNE_UZ = 6;              // 0x01 pil, 0x1A kapı, 0x20 kilit — her biri 1 bayt
constexpr size_t OLAY_PAKET_UZ = 1 + OLAY_NESNE_UZ + 8;  // 15

struct OlayDurumu {
  uint8_t pilYuzde = 0;    // 0–100
  bool kapiAcik = false;   // 0x1A: 0 kapalı, 1 açık
  bool surguKilitli = false;  // 0x20 BTHome anlamıyla: 0 kilitli (sürgü atılmış), 1 açık
};

// Şifreli BTHome hizmet verisini (UUID'siz) üretir; uzunluk OLAY_PAKET_UZ.
// mac görünen sırayla (AA:BB:.. → {AA,BB,..}).
size_t olayPaketi(const uint8_t mac[6], const uint8_t anahtar[16], const OlayDurumu& d, uint32_t sayac,
                  uint8_t cikti[OLAY_PAKET_UZ]);

// 4 × AA (6 V) için kaba yüzde: 4,0 V = %0, 6,0 V = %100 (F2'de gerçek boşalma eğrisiyle değişir).
uint8_t pilYuzdesi(uint16_t pilMv);

}  // namespace kilit
