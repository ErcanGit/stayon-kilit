#pragma once
// F1 kart kaydı ve kilidin kart kararı (docs/Protokol.md bölüm 6). Referans: araclar/kart_protokol.py;
// davranış docs/test-vektorleri.json "kart" bölümüyle kanıtlanır. Arduino'ya bağımlı değildir.
#include <stddef.h>
#include <stdint.h>

namespace kilit {

constexpr uint8_t KART_KAYIT_SURUM = 1;
constexpr size_t KART_KAYIT_UZ = 64;
constexpr size_t KART_BASLIK_UZ = 20;
constexpr size_t KART_MAC_UZ = 8;
constexpr uint8_t MISAFIR_EN_COK = 5;  // 1 oda + 4 ortak kapı
constexpr size_t KARA_KAPASITE = 32;

enum KartTuru : uint8_t { TUR_MISAFIR = 1, TUR_PERSONEL = 2, TUR_ANA = 3 };

// Kart sonuç kodları; 0 (ACILDI) ve 5 (MOTOR) komut kodlarıyla ortaktır.
enum KartSonuc : uint8_t {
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
};

const char* kartSonucAdi(uint8_t kod);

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
// seri (misafir, oda) → kat (personel/ana) → DND (personel).
uint8_t kartKarar(const uint8_t uid[7], const uint8_t kayit[KART_KAYIT_UZ], const uint8_t kilitAnahtari[16],
                  const uint8_t kPer[16], uint32_t saat, const KartDurumu& d, bool dnd, uint32_t& yeniMinSeri);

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
