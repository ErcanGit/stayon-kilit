#include "kart_kaydi.h"
#include <string.h>
#include "aes.h"
#include "kilit_protokol.h"

namespace kilit {

static const uint8_t ON_EK[4] = {'S', 'T', 'K', '1'};

const char* kartSonucAdi(uint8_t kod) {
  switch (kod) {
    case ACILDI: return "acildi";
    case MOTOR: return "motor";
    case SURGULU: return "surgulu";
    case ANA_SURGULU: return "surguluyken ana kart";
    case KART_OKUNAMADI: return "okunamadi";
    case KART_BICIM: return "bicim";
    case KART_YETKISIZ: return "yetkisiz";
    case KART_ERKEN: return "erken";
    case KART_SURESI_DOLDU: return "suresi doldu";
    case KART_IPTAL: return "iptal";
    case KART_KARA: return "kara liste";
    case KART_KAT: return "kat";
    case KART_DND: return "rahatsiz etmeyin";
    case KART_SAAT_YOK: return "saat yok";
    case TEL_SINAMA: return "sinama yok";
  }
  return "?";
}

// MAC = CMAC(anahtar, "STK1" | uid(7) | govde)[:8]; govde en çok 28 bayt (başlık + kat maskesi).
static void kartMac(const uint8_t anahtar[16], const uint8_t uid[7], const uint8_t* govde, size_t uz,
                    uint8_t mac[KART_MAC_UZ]) {
  uint8_t g[4 + 7 + 32];
  memcpy(g, ON_EK, 4);
  memcpy(g + 4, uid, 7);
  memcpy(g + 11, govde, uz);
  uint8_t etiket[16];
  cmac(anahtar, g, 11 + uz, etiket);
  memcpy(mac, etiket, KART_MAC_UZ);
}

void telefonOturumAnahtari(const uint8_t kilitAnahtari[16], const uint8_t uid[7], const uint8_t kayit[KART_KAYIT_UZ],
                           uint8_t kTel[16]) {
  uint8_t g[4 + 7 + KART_BASLIK_UZ] = {'S', 'T', 'T', '1'};
  memcpy(g + 4, uid, 7);
  memcpy(g + 11, kayit, KART_BASLIK_UZ);
  cmac(kilitAnahtari, g, sizeof(g), kTel);
}

void telefonYaniti(const uint8_t kTel[16], const uint8_t sinama[SINAMA_UZ], const uint8_t kayit[KART_KAYIT_UZ],
                   uint8_t yanit[KART_MAC_UZ]) {
  uint8_t g[4 + SINAMA_UZ + KART_KAYIT_UZ] = {'S', 'T', 'T', '2'};
  memcpy(g + 4, sinama, SINAMA_UZ);
  memcpy(g + 4 + SINAMA_UZ, kayit, KART_KAYIT_UZ);
  uint8_t etiket[16];
  cmac(kTel, g, sizeof(g), etiket);
  memcpy(yanit, etiket, KART_MAC_UZ);
}

uint8_t telefonKarar(const uint8_t* istek, size_t uz, const uint8_t* sinama, const uint8_t kilitAnahtari[16],
                     const uint8_t kPer[16], uint32_t saat, const KartDurumu& d, bool dnd, bool surgu,
                  uint32_t& yeniMinSeri) {
  yeniMinSeri = d.minSeri;
  if (!sinama) return TEL_SINAMA;
  if (!istek || uz != TEL_ISTEK_UZ) return KART_BICIM;
  const uint8_t* kayit = istek;
  const uint8_t* uid = istek + KART_KAYIT_UZ;
  KartKaydi k;
  if (!kartCoz(kayit, k)) return KART_BICIM;
  if (k.tur != TUR_MISAFIR) return KART_YETKISIZ;
  uint8_t kTel[16], yanit[KART_MAC_UZ];
  telefonOturumAnahtari(kilitAnahtari, uid, kayit, kTel);
  telefonYaniti(kTel, sinama, kayit, yanit);
  memset(kTel, 0, sizeof(kTel));
  if (!sabitEsit(yanit, KART_MAC_UZ, uid + 7, KART_MAC_UZ)) return KART_YETKISIZ;
  return kartKarar(uid, kayit, kilitAnahtari, kPer, saat, d, dnd, surgu, yeniMinSeri);
}

static bool sifirMi(const uint8_t* p, size_t uz) {
  uint8_t v = 0;
  for (size_t i = 0; i < uz; ++i) v |= p[i];
  return v == 0;
}

bool kartCoz(const uint8_t r[KART_KAYIT_UZ], KartKaydi& k) {
  KartKaydi y;
  y.tur = r[1];
  y.adet = r[2];
  y.kartId = oku32(r + 4);
  y.baslangic = oku32(r + 8);
  y.bitis = oku32(r + 12);
  y.seri = oku32(r + 16);
  if (r[0] != KART_KAYIT_SURUM || r[3] != 0 || y.bitis <= y.baslangic) return false;
  if (y.tur == TUR_MISAFIR) {
    if (y.adet < 1 || y.adet > MISAFIR_EN_COK) return false;
    const size_t son = KART_BASLIK_UZ + KART_MAC_UZ * y.adet;
    if (!sifirMi(r + son, KART_KAYIT_UZ - son)) return false;
  } else if (y.tur == TUR_PERSONEL || y.tur == TUR_ANA) {
    const size_t son = KART_BASLIK_UZ + 8 + KART_MAC_UZ;
    if (y.adet != 0 || y.seri != 0 || !sifirMi(r + son, KART_KAYIT_UZ - son)) return false;
    y.katMaskesi = (uint64_t)oku32(r + KART_BASLIK_UZ) | ((uint64_t)oku32(r + KART_BASLIK_UZ + 4) << 32);
  } else {
    return false;
  }
  k = y;
  return true;
}

uint32_t kartKimligi(const uint8_t r[KART_KAYIT_UZ]) { return r[0] == KART_KAYIT_SURUM ? oku32(r + 4) : 0; }

uint8_t kartKarar(const uint8_t uid[7], const uint8_t r[KART_KAYIT_UZ], const uint8_t kilitAnahtari[16],
                  const uint8_t kPer[16], uint32_t saat, const KartDurumu& d, bool dnd, bool surgu,
                  uint32_t& yeniMinSeri) {
  yeniMinSeri = d.minSeri;
  KartKaydi k;
  if (!kartCoz(r, k)) return KART_BICIM;
  int sira = -1;
  uint8_t mac[KART_MAC_UZ];
  if (k.tur == TUR_MISAFIR) {
    uint8_t govde[KART_BASLIK_UZ + 1];
    memcpy(govde, r, KART_BASLIK_UZ);
    for (uint8_t i = 0; i < k.adet && sira < 0; ++i) {
      govde[KART_BASLIK_UZ] = i;
      kartMac(kilitAnahtari, uid, govde, sizeof(govde), mac);
      if (sabitEsit(mac, KART_MAC_UZ, r + KART_BASLIK_UZ + KART_MAC_UZ * i, KART_MAC_UZ)) sira = i;
    }
    if (sira < 0) return KART_YETKISIZ;
  } else {
    kartMac(kPer, uid, r, KART_BASLIK_UZ + 8, mac);
    if (!sabitEsit(mac, KART_MAC_UZ, r + KART_BASLIK_UZ + 8, KART_MAC_UZ)) return KART_YETKISIZ;
  }
  for (uint8_t i = 0; i < d.karaAdet; ++i)
    if (d.kara[i].kartId == k.kartId) return KART_KARA;
  if (saat == 0) return KART_SAAT_YOK;
  if (saat < k.baslangic) return KART_ERKEN;
  if (saat >= k.bitis) return KART_SURESI_DOLDU;
  if (k.tur == TUR_MISAFIR) {
    if (sira == 0 && k.seri < d.minSeri) return KART_IPTAL;
    if (surgu) return SURGULU;
    if (sira == 0) yeniMinSeri = k.seri;
    return ACILDI;
  }
  if (!((k.katMaskesi >> d.kat) & 1)) return KART_KAT;
  if (k.tur == TUR_PERSONEL && dnd) return KART_DND;
  if (surgu) return k.tur == TUR_ANA ? (uint8_t)ANA_SURGULU : (uint8_t)SURGULU;
  return ACILDI;
}

void karaEkle(KartDurumu& d, uint32_t kartId, uint32_t bitis, uint32_t saat) {
  for (uint8_t i = 0; i < d.karaAdet; ++i) {
    if (d.kara[i].kartId == kartId) {
      d.kara[i].bitis = bitis;
      return;
    }
  }
  if (d.karaAdet >= KARA_KAPASITE && saat) {
    uint8_t n = 0;
    for (uint8_t i = 0; i < d.karaAdet; ++i)
      if (d.kara[i].bitis > saat) d.kara[n++] = d.kara[i];
    d.karaAdet = n;
  }
  if (d.karaAdet >= KARA_KAPASITE) {
    uint8_t en = 0;
    for (uint8_t i = 1; i < d.karaAdet; ++i)
      if (d.kara[i].bitis < d.kara[en].bitis) en = i;
    for (uint8_t i = en; i + 1 < d.karaAdet; ++i) d.kara[i] = d.kara[i + 1];
    --d.karaAdet;
  }
  d.kara[d.karaAdet++] = KaraGirdi{kartId, bitis};
}

void ayarUygula(KartDurumu& d, uint8_t islem, const uint8_t* veri, size_t uz, uint32_t saat) {
  switch (islem) {
    case ISLEM_SERI:
      if (uz == 4 && oku32(veri) > d.minSeri) d.minSeri = oku32(veri);
      break;
    case ISLEM_KARA_EKLE:
      for (size_t j = 0; j + 8 <= uz; j += 8) karaEkle(d, oku32(veri + j), oku32(veri + j + 4), saat);
      break;
    case ISLEM_KARA_TEMIZLE:
      d.karaAdet = 0;
      memset(d.kara, 0, sizeof(d.kara));
      break;
    case ISLEM_KAT:
      if (uz == 1 && veri[0] <= EN_COK_KAT) d.kat = veri[0];
      break;
  }
}

static void baslikYaz(uint8_t* c, uint8_t tur, uint8_t adet, uint32_t kartId, uint32_t bas, uint32_t bit,
                      uint32_t seri) {
  c[0] = KART_KAYIT_SURUM;
  c[1] = tur;
  c[2] = adet;
  c[3] = 0;
  yaz32(c + 4, kartId);
  yaz32(c + 8, bas);
  yaz32(c + 12, bit);
  yaz32(c + 16, seri);
}

bool misafirPaketle(const uint8_t uid[7], uint32_t kartId, uint32_t bas, uint32_t bit, uint32_t seri,
                    const uint8_t (*anahtarlar)[16], uint8_t adet, uint8_t c[KART_KAYIT_UZ]) {
  if (adet < 1 || adet > MISAFIR_EN_COK || bit <= bas) return false;
  memset(c, 0, KART_KAYIT_UZ);
  baslikYaz(c, TUR_MISAFIR, adet, kartId, bas, bit, seri);
  uint8_t govde[KART_BASLIK_UZ + 1];
  memcpy(govde, c, KART_BASLIK_UZ);
  for (uint8_t i = 0; i < adet; ++i) {
    govde[KART_BASLIK_UZ] = i;
    kartMac(anahtarlar[i], uid, govde, sizeof(govde), c + KART_BASLIK_UZ + KART_MAC_UZ * i);
  }
  return true;
}

bool personelPaketle(const uint8_t uid[7], uint8_t tur, uint32_t kartId, uint32_t bas, uint32_t bit,
                     uint64_t maske, const uint8_t kPer[16], uint8_t c[KART_KAYIT_UZ]) {
  if ((tur != TUR_PERSONEL && tur != TUR_ANA) || bit <= bas) return false;
  memset(c, 0, KART_KAYIT_UZ);
  baslikYaz(c, tur, 0, kartId, bas, bit, 0);
  yaz32(c + KART_BASLIK_UZ, (uint32_t)maske);
  yaz32(c + KART_BASLIK_UZ + 4, (uint32_t)(maske >> 32));
  kartMac(kPer, uid, c, KART_BASLIK_UZ + 8, c + KART_BASLIK_UZ + 8);
  return true;
}

}  // namespace kilit
