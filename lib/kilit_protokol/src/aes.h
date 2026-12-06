#pragma once
#include <stddef.h>
#include <stdint.h>

namespace kilit {

// Taşınabilir AES-128 (yalnız şifreleme yönü), AES-CMAC (RFC 4493) ve AES-CCM (RFC 3610).
// stayon-rcu/lib/kurallar/src/aes_ccm.* kopyasıdır (CMAC eklendi); hem kilitte hem testlerde aynı kod çalışır.
class Aes128 {
 public:
  explicit Aes128(const uint8_t anahtar[16]);
  void sifrele(const uint8_t girdi[16], uint8_t cikti[16]) const;

 private:
  uint8_t rk_[176];
};

// AES-128-CMAC (RFC 4493): 16 baytlık etiket.
void cmac(const uint8_t anahtar[16], const uint8_t* veri, size_t uz, uint8_t etiket[16]);

// CCM çözme ve doğrulama. nonceUz 7..13, etiketUz 4..16 (çift). Doğrulama tutmazsa false; acik yazılmış olabilir,
// kullanılmamalıdır.
bool ccmCoz(const uint8_t anahtar[16], const uint8_t* nonce, size_t nonceUz, const uint8_t* ek, size_t ekUz,
            const uint8_t* sifreli, size_t uz, const uint8_t* etiket, size_t etiketUz, uint8_t* acik);

// CCM şifreleme (testlerde ve sensör benzetiminde).
void ccmSifrele(const uint8_t anahtar[16], const uint8_t* nonce, size_t nonceUz, const uint8_t* ek, size_t ekUz,
                const uint8_t* acik, size_t uz, uint8_t* sifreli, uint8_t* etiket, size_t etiketUz);

}  // namespace kilit
