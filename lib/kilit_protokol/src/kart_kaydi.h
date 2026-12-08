#pragma once
// F1 kart kaydı ve kilidin kart kararı (docs/Protokol.md bölüm 6). Referans: araclar/kart_protokol.py;
// davranış docs/test-vektorleri.json "kart" bölümüyle kanıtlanır. Arduino'ya bağımlı değildir.
#include <stddef.h>
#include <stdint.h>

#include "kilit_protokol.h"

namespace kilit {

constexpr uint8_t KART_KAYIT_SURUM = 1;
constexpr size_t KART_KAYIT_UZ = 64;
constexpr size_t KART_BASLIK_UZ = 20;
constexpr size_t KART_MAC_UZ = 8;
constexpr uint8_t MISAFIR_EN_COK = 5;  // 1 oda + 4 ortak kapı
constexpr size_t KARA_KAPASITE = 32;

enum KartTuru : uint8_t { TUR_MISAFIR = 1, TUR_PERSONEL = 2, TUR_ANA = 3 };

// Kart sonuç kodları; 0 (ACILDI), 5 (MOTOR) ve 6 (SURGULU) komut kodlarıyla ortaktır.
enum KartSonuc : uint8_t {
  ANA_SURGULU = 7,  // ana kart sürgülü kapıda kabul edildi, motor çalışır (StayOn müdüre bildirir)
  KART_OKUNAMADI = 10,
  KART_BICIM = 11,
  KART_YETKISIZ = 12,
  KART_ERKEN = 13,
  KART_SURESI_DOLDU = 14,
  KART_IPTAL = 15,
  KART_KARA = 16,
  KART_KAT = 17,
  KART_DND = 18,
  KART_SAAT_YOK = 19,
  TEL_SINAMA = 20,  // telefon: geçerli sınama yok (okunmadı, kullanıldı ya da süresi doldu)
};

// Telefon anahtarı (docs/Protokol.md bölüm 11): misafir kart kaydı + sanal UID + sınama yanıtı.
constexpr size_t SINAMA_UZ = 16;
constexpr size_t TEL_ISTEK_UZ = KART_KAYIT_UZ + 7 + KART_MAC_UZ;  // 79
constexpr uint8_t TEL_UID_ON_EK = 0xF5;

const char* kartSonucAdi(uint8_t kod);
// Kart kabul edildi mi (motor çalışır): ACILDI ya da ANA_SURGULU.
inline bool kartKabulMu(uint8_t kod) { return kod == ACILDI || kod == ANA_SURGULU; }

struct KaraGirdi {
  uint32_t kartId;
  uint32_t bitis;
};

// Kilidin kartla ilgili kalıcı durumu (kalici_kayit v2).
struct KartDurumu {
  uint32_t minSeri = 0;
  uint8_t kat = 0;
  uint8_t karaAdet = 0;
  KaraGirdi kara[KARA_KAPASITE] = {};
};

struct KartKaydi {
  uint8_t tur = 0, adet = 0;
  uint32_t kartId = 0, baslangic = 0, bitis = 0, seri = 0;
  uint64_t katMaskesi = 0;
};

// İmzaya bakmadan biçimi çözer (Python `coz`); bozuksa false.
bool kartCoz(const uint8_t kayit[KART_KAYIT_UZ], KartKaydi& k);

// Kilidin kararı (Python `karar`). Dönüş sonuç kodu; yeniMinSeri kabul edilen misafir kartının odadaki
// serisiyle yükselebilir (çağıran kalıcı belleğe yazar). Sıra: biçim → imza → kara liste → saat → süre →
// seri (misafir, oda) → kat (personel/ana) → DND (personel) → sürgü (misafir/personel; ana kartta ANA_SURGULU).
// Sürgülüyken yeniMinSeri değişmez.
uint8_t kartKarar(const uint8_t uid[7], const uint8_t kayit[KART_KAYIT_UZ], const uint8_t kilitAnahtari[16],
                  const uint8_t kPer[16], uint32_t saat, const KartDurumu& d, bool dnd, bool surgu,
                  uint32_t& yeniMinSeri);

// K_tel = CMAC(kilit anahtarı, "STT1" | uid(7) | başlık(20)) (Python telefon_oturum_anahtari).
void telefonOturumAnahtari(const uint8_t kilitAnahtari[16], const uint8_t uid[7], const uint8_t kayit[KART_KAYIT_UZ],
                           uint8_t kTel[16]);
// yanıt = CMAC(K_tel, "STT2" | sınama(16) | kayıt(64))[:8] (Python telefon_yaniti).
void telefonYaniti(const uint8_t kTel[16], const uint8_t sinama[SINAMA_UZ], const uint8_t kayit[KART_KAYIT_UZ],
                   uint8_t yanit[KART_MAC_UZ]);
// Kilidin telefon kararı (Python telefon_karar): sınama (nullptr = yok) → biçim → yalnız misafir → yanıt →
// kartKarar. istek = kayıt(64) | uid(7) | yanıt(8).
uint8_t telefonKarar(const uint8_t* istek, size_t uz, const uint8_t* sinama, const uint8_t kilitAnahtari[16],
                     const uint8_t kPer[16], uint32_t saat, const KartDurumu& d, bool dnd, bool surgu,
                  uint32_t& yeniMinSeri);

// Olay bildirimi için kayıttaki kart_id (doğrulanmadan; sürüm 1 değilse 0).
uint32_t kartKimligi(const uint8_t kayit[KART_KAYIT_UZ]);

// Doğrulanmış komutun (islem 3–6) etkisi (Python `ayar_uygula`); diğer işlemler yok sayılır.
void ayarUygula(KartDurumu& d, uint8_t islem, const uint8_t* veri, size_t uz, uint32_t saat);
void karaEkle(KartDurumu& d, uint32_t kartId, uint32_t bitis, uint32_t saat);

// Kayıt üretimi (StayOn'un işi; testler ve masa denemesi için).
bool misafirPaketle(const uint8_t uid[7], uint32_t kartId, uint32_t baslangic, uint32_t bitis, uint32_t seri,
                    const uint8_t (*kilitAnahtarlari)[16], uint8_t adet, uint8_t cikti[KART_KAYIT_UZ]);
bool personelPaketle(const uint8_t uid[7], uint8_t tur, uint32_t kartId, uint32_t baslangic, uint32_t bitis,
                     uint64_t katMaskesi, const uint8_t kPer[16], uint8_t cikti[KART_KAYIT_UZ]);

}  // namespace kilit
