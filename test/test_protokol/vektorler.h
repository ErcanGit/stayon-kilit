// OTOMATİK ÜRETİLDİ: araclar/vektor_baslik.py, kaynak docs/test-vektorleri.json. Elle düzenlemeyin.
#pragma once
#include <stdint.h>

static const int VEKTOR_SURUM = 1;

struct RfcOrnek { const char* mesaj; const char* cmac; };
static const char* const RFC_ANAHTAR = "2b7e151628aed2a6abf7158809cf4f3c";
static const RfcOrnek RFC_ORNEKLER[] = {
    {"", "bb1d6929e95937287fa37d129b756746"},
    {"6bc1bee22e409f96e93d7e117393172a", "070a16b46b4d4144f79bdd9dd04a287c"},
    {"6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e5130c81c46a35ce411", "dfa66747de9ae63030ca32611497c827"},
    {"6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e5130c81c46a35ce411e5fbc1191a0a52eff69f2445df4f9b17ad2b417be66c3710", "51f0bebf7e3b9d92fc49741779363cfe"},
};

struct KomutVektor {
  const char* ad; const char* anahtar; uint8_t islem; uint32_t sayac; uint32_t zaman; uint16_t gecerlilik;
  const char* veri; const char* paket;
};
static const KomutVektor KOMUTLAR[] = {
    {"ac", "000102030405060708090a0b0c0d0e0f", 1, 1u, 1796000000u, 30, "", "01010100000000c90c6b1e0000075782e118aba185"},
    {"ac_buyuk_sayac", "000102030405060708090a0b0c0d0e0f", 1, 4000000000u, 1796000005u, 30, "", "010100286bee05c90c6b1e00002ed046be0ff9bea5"},
    {"dnd_ac", "000102030405060708090a0b0c0d0e0f", 2, 2u, 1796000010u, 30, "01", "0102020000000ac90c6b1e000101ef1fc0670e1a416b"},
    {"dnd_kapat", "000102030405060708090a0b0c0d0e0f", 2, 3u, 1796000020u, 30, "00", "01020300000014c90c6b1e000100f4c3f2e251c6117e"},
};

static const char* const DOGRULAMA_ANAHTAR = "000102030405060708090a0b0c0d0e0f";
struct DogrulamaVektor {
  const char* ad; const char* paket; uint32_t son_sayac; uint32_t kilit_saati;
  uint8_t sonuc; uint32_t yeni_sayac; uint32_t yeni_saat;
};
static const DogrulamaVektor DOGRULAMA[] = {
    {"ilk_komut_saat_ayarlanir", "01010a00000000c90c6b1e0000553bb3aaca1ebb77", 0u, 0u, 0, 10u, 1796000000u},
    {"saat_geride_ileri_alinir", "01010a00000000c90c6b1e0000553bb3aaca1ebb77", 5u, 1795996400u, 0, 10u, 1796000000u},
    {"saat_pencere_icinde", "01010a00000000c90c6b1e0000553bb3aaca1ebb77", 5u, 1796000030u, 0, 10u, 1796000030u},
    {"sure_doldu", "01010a00000000c90c6b1e0000553bb3aaca1ebb77", 5u, 1796000031u, 3, 5u, 1796000031u},
    {"tekrar_esit", "01010a00000000c90c6b1e0000553bb3aaca1ebb77", 10u, 1796000000u, 2, 10u, 1796000000u},
    {"tekrar_kucuk", "01010a00000000c90c6b1e0000553bb3aaca1ebb77", 11u, 1796000000u, 2, 11u, 1796000000u},
    {"baska_anahtar", "01010a00000000c90c6b1e0000e8b5a45f5ca98c68", 0u, 1796000000u, 1, 0u, 1796000000u},
    {"bozuk_mac", "01010a00000000c90c6b1e0000553bb3aaca1ebb76", 0u, 1796000000u, 1, 0u, 1796000000u},
    {"kisa", "01010a00000000c90c6b", 0u, 1796000000u, 4, 0u, 1796000000u},
    {"uzun", "01010a00000000c90c6b1e0000553bb3aaca1ebb7700", 0u, 1796000000u, 4, 0u, 1796000000u},
    {"yanlis_surum", "02010a00000000c90c6b1e0000553bb3aaca1ebb77", 0u, 1796000000u, 4, 0u, 1796000000u},
    {"bilinmeyen_islem", "01070b00000000c90c6b1e0000257cd473580756b5", 0u, 1796000000u, 4, 0u, 1796000000u},
};

struct SonucVektor { uint8_t kod; uint32_t sayac; const char* paket; const char* metin; };
static const SonucVektor SONUCLAR[] = {
    {0, 1u, "0001000000", "0:1"},
    {2, 10u, "020a000000", "2:10"},
    {9, 4000000000u, "0900286bee", "9:4000000000"},
};
