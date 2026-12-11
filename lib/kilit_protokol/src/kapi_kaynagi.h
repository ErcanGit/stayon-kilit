#pragma once
// Kapının açık / kapalı bilgisinin kaynağı (kurulumda kilit gövdesine göre seçilir, kalıcı kayıtta durur).
// Arduino'ya bağımlı değil: karar birim testinde denenir.
//
//   AYARSIZ  kaynak seçilmedi: kapı bilinmiyor, olay yayınında 0x1A nesnesi yok (RCU kendi kontağına düşer)
//   DIL      ana dil anahtarı. Ana dil yaylıdır, kapı açıkken de dışarıdadır: yalnız eski davranış için yedek
//   TETIK    yardımcı (tetik) dil anahtarı: dil karşılık sacına basınca kontak kapanır = kapı kapalı
//   HALL     alın sacının arkasında hall sensörü (açık-drenaj çıkış), karşılıkta mıknatıs: mıknatıs varken
//            çıkış düşük = kapı kapalı
//
// TETIK ve HALL aynı girişi (KAPI) kullanır; ters, gövdeye ya da mıknatıs yönüne göre anlamı çevirir.
#include <stdint.h>

namespace kilit {

enum KapiKaynagi : uint8_t { KAPI_AYARSIZ = 0, KAPI_DIL = 1, KAPI_TETIK = 2, KAPI_HALL = 3 };

struct KapiBilgisi {
  bool biliniyor = false;
  bool acik = false;
};

// okundu: anahtarlar en az bir kez okundu mu. dil / kapiGirisi: girişin "etkin" (kontak kapalı) olup olmadığı.
inline KapiBilgisi kapiDurumu(uint8_t kaynak, bool ters, bool okundu, bool dil, bool kapiGirisi) {
  KapiBilgisi b;
  if (!okundu) return b;
  bool kapali;
  switch (kaynak) {
    case KAPI_DIL: kapali = dil; break;
    case KAPI_TETIK:
    case KAPI_HALL: kapali = kapiGirisi; break;
    default: return b;  // ayarsız ya da bilinmeyen değer
  }
  b.biliniyor = true;
  b.acik = !(kapali != ters);
  return b;
}

inline const char* kapiKaynagiAdi(uint8_t k) {
  switch (k) {
    case KAPI_DIL: return "dil";
    case KAPI_TETIK: return "tetik";
    case KAPI_HALL: return "hall";
    default: return "yok";
  }
}

}  // namespace kilit
