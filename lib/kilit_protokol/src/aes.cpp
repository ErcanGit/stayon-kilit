#include "aes.h"
#include <string.h>

namespace kilit {

static const uint8_t SBOX[256] = {
    0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b, 0xfe, 0xd7, 0xab, 0x76, 0xca, 0x82, 0xc9,
    0x7d, 0xfa, 0x59, 0x47, 0xf0, 0xad, 0xd4, 0xa2, 0xaf, 0x9c, 0xa4, 0x72, 0xc0, 0xb7, 0xfd, 0x93, 0x26, 0x36, 0x3f,
    0xf7, 0xcc, 0x34, 0xa5, 0xe5, 0xf1, 0x71, 0xd8, 0x31, 0x15, 0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a, 0x07,
    0x12, 0x80, 0xe2, 0xeb, 0x27, 0xb2, 0x75, 0x09, 0x83, 0x2c, 0x1a, 0x1b, 0x6e, 0x5a, 0xa0, 0x52, 0x3b, 0xd6, 0xb3,
    0x29, 0xe3, 0x2f, 0x84, 0x53, 0xd1, 0x00, 0xed, 0x20, 0xfc, 0xb1, 0x5b, 0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58,
    0xcf, 0xd0, 0xef, 0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f, 0x50, 0x3c, 0x9f, 0xa8, 0x51, 0xa3,
    0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5, 0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff, 0xf3, 0xd2, 0xcd, 0x0c, 0x13, 0xec, 0x5f,
    0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d, 0x64, 0x5d, 0x19, 0x73, 0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88,
    0x46, 0xee, 0xb8, 0x14, 0xde, 0x5e, 0x0b, 0xdb, 0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c, 0xc2, 0xd3, 0xac,
    0x62, 0x91, 0x95, 0xe4, 0x79, 0xe7, 0xc8, 0x37, 0x6d, 0x8d, 0xd5, 0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a,
    0xae, 0x08, 0xba, 0x78, 0x25, 0x2e, 0x1c, 0xa6, 0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f, 0x4b, 0xbd, 0x8b, 0x8a, 0x70,
    0x3e, 0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e, 0x61, 0x35, 0x57, 0xb9, 0x86, 0xc1, 0x1d, 0x9e, 0xe1, 0xf8, 0x98, 0x11,
    0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55, 0x28, 0xdf, 0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42,
    0x68, 0x41, 0x99, 0x2d, 0x0f, 0xb0, 0x54, 0xbb, 0x16};

static uint8_t xtime(uint8_t x) { return (uint8_t)((x << 1) ^ ((x & 0x80) ? 0x1b : 0x00)); }

Aes128::Aes128(const uint8_t anahtar[16]) {
  static const uint8_t RCON[10] = {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0x1b, 0x36};
  memcpy(rk_, anahtar, 16);
  for (int i = 4; i < 44; ++i) {
    uint8_t t[4];
    memcpy(t, &rk_[(i - 1) * 4], 4);
    if (i % 4 == 0) {
      uint8_t u = t[0];
      t[0] = (uint8_t)(SBOX[t[1]] ^ RCON[i / 4 - 1]);
      t[1] = SBOX[t[2]];
      t[2] = SBOX[t[3]];
      t[3] = SBOX[u];
    }
    for (int j = 0; j < 4; ++j) rk_[i * 4 + j] = (uint8_t)(rk_[(i - 4) * 4 + j] ^ t[j]);
  }
}

void Aes128::sifrele(const uint8_t girdi[16], uint8_t cikti[16]) const {
  uint8_t s[16];
  for (int i = 0; i < 16; ++i) s[i] = (uint8_t)(girdi[i] ^ rk_[i]);
  for (int tur = 1; tur <= 10; ++tur) {
    uint8_t t[16];
    // SubBytes + ShiftRows (sütun öncelikli durum dizisi)
    for (int c = 0; c < 4; ++c)
      for (int r = 0; r < 4; ++r) t[c * 4 + r] = SBOX[s[((c + r) % 4) * 4 + r]];
    if (tur != 10) {
      for (int c = 0; c < 4; ++c) {
        uint8_t* k = &t[c * 4];
        uint8_t a0 = k[0], a1 = k[1], a2 = k[2], a3 = k[3];
        uint8_t hep = (uint8_t)(a0 ^ a1 ^ a2 ^ a3);
        k[0] = (uint8_t)(a0 ^ hep ^ xtime((uint8_t)(a0 ^ a1)));
        k[1] = (uint8_t)(a1 ^ hep ^ xtime((uint8_t)(a1 ^ a2)));
        k[2] = (uint8_t)(a2 ^ hep ^ xtime((uint8_t)(a2 ^ a3)));
        k[3] = (uint8_t)(a3 ^ hep ^ xtime((uint8_t)(a3 ^ a0)));
      }
    }
    for (int i = 0; i < 16; ++i) s[i] = (uint8_t)(t[i] ^ rk_[tur * 16 + i]);
  }
  memcpy(cikti, s, 16);
}

// Ters S-kutusu SBOX'tan bir kez üretilir (tabloyu ikinci kez yazmamak için).
static const uint8_t* tersSbox() {
  static uint8_t ters[256];
  static bool hazir = false;
  if (!hazir) {
    for (int i = 0; i < 256; ++i) ters[SBOX[i]] = (uint8_t)i;
    hazir = true;
  }
  return ters;
}

static uint8_t carp(uint8_t a, uint8_t b) {
  uint8_t r = 0;
  while (b) {
    if (b & 1) r ^= a;
    a = xtime(a);
    b >>= 1;
  }
  return r;
}

void Aes128::coz(const uint8_t girdi[16], uint8_t cikti[16]) const {
  const uint8_t* IS = tersSbox();
  uint8_t s[16];
  for (int i = 0; i < 16; ++i) s[i] = (uint8_t)(girdi[i] ^ rk_[160 + i]);
  for (int tur = 9; tur >= 0; --tur) {
    uint8_t t[16];
    // InvShiftRows + InvSubBytes: şifrelemedeki t[c*4+r] = S[s[((c+r)%4)*4+r]] eşlemesinin tersi.
    for (int c = 0; c < 4; ++c)
      for (int r = 0; r < 4; ++r) t[((c + r) % 4) * 4 + r] = IS[s[c * 4 + r]];
    for (int i = 0; i < 16; ++i) t[i] ^= rk_[tur * 16 + i];
    if (tur != 0) {
      for (int c = 0; c < 4; ++c) {
        uint8_t* k = &t[c * 4];
        const uint8_t a0 = k[0], a1 = k[1], a2 = k[2], a3 = k[3];
        k[0] = (uint8_t)(carp(a0, 14) ^ carp(a1, 11) ^ carp(a2, 13) ^ carp(a3, 9));
        k[1] = (uint8_t)(carp(a0, 9) ^ carp(a1, 14) ^ carp(a2, 11) ^ carp(a3, 13));
        k[2] = (uint8_t)(carp(a0, 13) ^ carp(a1, 9) ^ carp(a2, 14) ^ carp(a3, 11));
        k[3] = (uint8_t)(carp(a0, 11) ^ carp(a1, 13) ^ carp(a2, 9) ^ carp(a3, 14));
      }
    }
    memcpy(s, t, 16);
  }
  memcpy(cikti, s, 16);
}

bool cbcSifrele(const uint8_t anahtar[16], const uint8_t iv[16], const uint8_t* g, size_t uz, uint8_t* c) {
  if (uz % 16) return false;
  Aes128 aes(anahtar);
  uint8_t x[16];
  memcpy(x, iv, 16);
  for (size_t i = 0; i < uz; i += 16) {
    for (int j = 0; j < 16; ++j) x[j] ^= g[i + j];
    aes.sifrele(x, x);
    memcpy(c + i, x, 16);
  }
  return true;
}

bool cbcCoz(const uint8_t anahtar[16], const uint8_t iv[16], const uint8_t* g, size_t uz, uint8_t* c) {
  if (uz % 16) return false;
  Aes128 aes(anahtar);
  uint8_t onceki[16], blok[16];
  memcpy(onceki, iv, 16);
  for (size_t i = 0; i < uz; i += 16) {
    memcpy(blok, g + i, 16);
    aes.coz(blok, c + i);
    for (int j = 0; j < 16; ++j) c[i + j] ^= onceki[j];
    memcpy(onceki, blok, 16);
  }
  return true;
}

// RFC 4493 alt anahtar türetme: sola bir bit kaydır, taşma varsa 0x87 ile XOR.
static void altAnahtar(const uint8_t g[16], uint8_t c[16]) {
  const uint8_t tasma = (uint8_t)(g[0] & 0x80);
  for (int i = 0; i < 15; ++i) c[i] = (uint8_t)((g[i] << 1) | (g[i + 1] >> 7));
  c[15] = (uint8_t)(g[15] << 1);
  if (tasma) c[15] ^= 0x87;
}

void cmac(const uint8_t anahtar[16], const uint8_t* veri, size_t uz, uint8_t etiket[16]) {
  Aes128 aes(anahtar);
  uint8_t L[16] = {0}, K1[16], K2[16];
  aes.sifrele(L, L);
  altAnahtar(L, K1);
  altAnahtar(K1, K2);

  const size_t n = uz == 0 ? 1 : (uz + 15) / 16;  // blok sayısı
  const bool tam = uz != 0 && uz % 16 == 0;
  uint8_t X[16] = {0};
  for (size_t b = 0; b + 1 < n; ++b) {
    for (int j = 0; j < 16; ++j) X[j] ^= veri[b * 16 + j];
    aes.sifrele(X, X);
  }
  uint8_t son[16] = {0};
  const size_t kalan = uz - (n - 1) * 16;
  for (size_t j = 0; j < kalan; ++j) son[j] = veri[(n - 1) * 16 + j];
  if (tam) {
    for (int j = 0; j < 16; ++j) son[j] ^= K1[j];
  } else {
    son[kalan] = 0x80;
    for (int j = 0; j < 16; ++j) son[j] ^= K2[j];
  }
  for (int j = 0; j < 16; ++j) X[j] ^= son[j];
  aes.sifrele(X, etiket);
}

// CBC-MAC (T) ve CTR akışı ortak hazırlık.
static void ccmMac(const Aes128& aes, const uint8_t* nonce, size_t nonceUz, const uint8_t* ek, size_t ekUz,
                   const uint8_t* acik, size_t uz, size_t etiketUz, uint8_t T[16]) {
  const size_t L = 15 - nonceUz;
  uint8_t b[16] = {0};
  b[0] = (uint8_t)((ekUz ? 0x40 : 0) | (((etiketUz - 2) / 2) << 3) | (L - 1));
  memcpy(&b[1], nonce, nonceUz);
  size_t q = uz;
  for (size_t i = 0; i < L; ++i) { b[15 - i] = (uint8_t)(q & 0xff); q >>= 8; }
  aes.sifrele(b, T);

  if (ekUz) {
    uint8_t blok[16] = {0};
    size_t n = 0;
    blok[n++] = (uint8_t)(ekUz >> 8);
    blok[n++] = (uint8_t)ekUz;
    size_t i = 0;
    while (i < ekUz) {
      while (n < 16 && i < ekUz) blok[n++] = ek[i++];
      if (n == 16 || i == ekUz) {
        for (size_t j = 0; j < 16; ++j) T[j] ^= blok[j];
        aes.sifrele(T, T);
        memset(blok, 0, 16);
        n = 0;
      }
    }
  }
  for (size_t i = 0; i < uz; i += 16) {
    size_t parca = uz - i < 16 ? uz - i : 16;
    for (size_t j = 0; j < parca; ++j) T[j] ^= acik[i + j];
    aes.sifrele(T, T);
  }
}

static void ctrBlok(const Aes128& aes, const uint8_t* nonce, size_t nonceUz, uint32_t sayac, uint8_t S[16]) {
  const size_t L = 15 - nonceUz;
  uint8_t a[16] = {0};
  a[0] = (uint8_t)(L - 1);
  memcpy(&a[1], nonce, nonceUz);
  for (size_t i = 0; i < L; ++i) { a[15 - i] = (uint8_t)(sayac & 0xff); sayac >>= 8; }
  aes.sifrele(a, S);
}

static void ctrUygula(const Aes128& aes, const uint8_t* nonce, size_t nonceUz, const uint8_t* g, size_t uz,
                      uint8_t* c) {
  uint8_t S[16];
  for (size_t i = 0; i < uz; i += 16) {
    ctrBlok(aes, nonce, nonceUz, (uint32_t)(i / 16 + 1), S);
    size_t parca = uz - i < 16 ? uz - i : 16;
    for (size_t j = 0; j < parca; ++j) c[i + j] = (uint8_t)(g[i + j] ^ S[j]);
  }
}

bool ccmCoz(const uint8_t anahtar[16], const uint8_t* nonce, size_t nonceUz, const uint8_t* ek, size_t ekUz,
            const uint8_t* sifreli, size_t uz, const uint8_t* etiket, size_t etiketUz, uint8_t* acik) {
  if (nonceUz < 7 || nonceUz > 13 || etiketUz < 4 || etiketUz > 16 || (etiketUz & 1)) return false;
  Aes128 aes(anahtar);
  ctrUygula(aes, nonce, nonceUz, sifreli, uz, acik);
  uint8_t T[16], S0[16];
  ccmMac(aes, nonce, nonceUz, ek, ekUz, acik, uz, etiketUz, T);
  ctrBlok(aes, nonce, nonceUz, 0, S0);
  uint8_t fark = 0;
  for (size_t i = 0; i < etiketUz; ++i) fark |= (uint8_t)((T[i] ^ S0[i]) ^ etiket[i]);
  return fark == 0;
}

void ccmSifrele(const uint8_t anahtar[16], const uint8_t* nonce, size_t nonceUz, const uint8_t* ek, size_t ekUz,
                const uint8_t* acik, size_t uz, uint8_t* sifreli, uint8_t* etiket, size_t etiketUz) {
  Aes128 aes(anahtar);
  uint8_t T[16], S0[16];
  ccmMac(aes, nonce, nonceUz, ek, ekUz, acik, uz, etiketUz, T);
  ctrBlok(aes, nonce, nonceUz, 0, S0);
  for (size_t i = 0; i < etiketUz; ++i) etiket[i] = (uint8_t)(T[i] ^ S0[i]);
  ctrUygula(aes, nonce, nonceUz, acik, uz, sifreli);
}

}  // namespace kilit
