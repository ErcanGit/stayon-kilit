#pragma once
#include <stddef.h>
#include <stdint.h>

namespace kilit {

// Taşınabilir AES-128, AES-CMAC (RFC 4493), AES-CCM (RFC 3610) ve CBC (DESFire güvenli mesajlaşma).
// stayon-rcu/lib/kurallar/src/aes_ccm.* kopyasıdır (CMAC eklendi); hem kilitte hem testlerde aynı kod çalışır.
class Aes128 {
 public:
  explicit Aes128(const uint8_t anahtar[16]);
  void sifrele(const uint8_t girdi[16], uint8_t cikti[16]) const;
  void coz(const uint8_t girdi[16], uint8_t cikti[16]) const;  // FIPS-197 ters şifre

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

// CBC; uz 16'nın katı olmalı (değilse false). girdi ile cikti aynı tampon olabilir.
bool cbcSifrele(const uint8_t anahtar[16], const uint8_t iv[16], const uint8_t* girdi, size_t uz, uint8_t* cikti);
bool cbcCoz(const uint8_t anahtar[16], const uint8_t iv[16], const uint8_t* girdi, size_t uz, uint8_t* cikti);

}  // namespace kilit
