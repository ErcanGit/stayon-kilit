#pragma once
// StayOn kilit protokolü, sürüm 1 (docs/Protokol.md). Arduino'ya bağımlı değildir: kilitte ve bilgisayardaki
// birim testlerinde aynı kod çalışır. Referans uygulama araclar/kilit_protokol.py; davranış ona birebir uyar ve
// docs/test-vektorleri.json ile kanıtlanır (test/test_protokol).
#include <stddef.h>
#include <stdint.h>

namespace kilit {

constexpr uint8_t SURUM = 1;
constexpr uint8_t ISLEM_AC = 1;
constexpr uint8_t ISLEM_DND = 2;
// F1 (kartla açma): kart kurallarını değiştiren imzalı ayarlar (kart_kaydi.h ayarUygula).
constexpr uint8_t ISLEM_SERI = 3;          // veri = seri (4); misafir kartı alt sınırı, yalnız yükseltir
constexpr uint8_t ISLEM_KARA_EKLE = 4;     // veri = n × (kart_id 4, bitis 4), 1 ≤ n ≤ 8
constexpr uint8_t ISLEM_KARA_TEMIZLE = 5;  // veri boş
constexpr uint8_t ISLEM_KAT = 6;           // veri = kat (1), 0–63
constexpr size_t KARA_EN_COK_EKLE = 8;
constexpr uint8_t EN_COK_KAT = 63;
constexpr uint16_t VARSAYILAN_GECERLILIK = 30;  // sn
constexpr size_t MAC_UZ = 8;
constexpr size_t BASLIK_UZ = 13;  // surum, islem, sayac(4), zaman(4), gecerlilik(2), veri_uz
constexpr size_t EN_COK_VERI = 64;
constexpr size_t EN_COK_KOMUT = BASLIK_UZ + EN_COK_VERI + MAC_UZ;  // 85
constexpr size_t SONUC_UZ = 5;
constexpr size_t DURUM_UZ = 14;

// Sonuç kodları (kilit → RCU). ULASILAMADI kilitten değil RCU'dan gelir.
enum Sonuc : uint8_t {
  ACILDI = 0,
  IMZA = 1,
  TEKRAR = 2,
  SURE = 3,
  BICIM = 4,
  MOTOR = 5,
  SURGULU = 6,  // 0.4.0: "aç" kabul edildi ama sürgü içeriden atılı; motor çalıştırılmadı (0.5.0: kart ve telefon da)
  ULASILAMADI = 9,
};

const char* sonucAdi(uint8_t kod);

struct Komut {
  uint8_t islem = 0;
  uint32_t sayac = 0;
  uint32_t zaman = 0;
  uint16_t gecerlilik = 0;
  uint8_t veriUz = 0;
  uint8_t veri[EN_COK_VERI] = {0};
};

// Kilidin kalıcı durumundan karara giren iki alan.
struct KilitSayaclari {
  uint32_t sonSayac = 0;   // son kabul edilen komutun sayacı; 0 = hiç komut kabul edilmedi
  uint32_t saat = 0;       // kilidin saati, Unix sn (UTC); 0 = hiç ayarlanmadı
};

// İmzaya bakmadan biçimi çözer (Python `coz`). Bozuksa false. İşlem kodunu denetlemez.
bool coz(const uint8_t* paket, size_t uz, Komut& k);

// İşleme göre veri uzunluğu ve değeri (Python `veri_gecerli`); bilinmeyen işlem false.
bool veriGecerli(uint8_t islem, const uint8_t* veri, size_t uz);

// Kilidin kararı (Python `dogrula`). Sıra: biçim → imza (sabit sürede) → tekrar → süre.
// Kabulde (ACILDI) s güncellenir: sonSayac = komutun sayacı, saat = max(saat, zaman); saat hiç geri gitmez.
// Retlerde s değişmez. Kabul edilen komut k'ya yazılır (işlemi yürütmek için). MOTOR kodunu bu işlev üretmez:
// işlemi yürüten kod verir.
Sonuc dogrula(const uint8_t anahtar[16], const uint8_t* paket, size_t uz, KilitSayaclari& s, Komut& k);

// İmzalı komut üretir (StayOn'un yaptığı; testler ve masa denemesi için). Yazılan uzunluk; sınır dışıysa 0.
// cikti en az EN_COK_KOMUT bayt olmalı.
size_t paketle(const uint8_t anahtar[16], uint8_t islem, uint32_t sayac, uint32_t zaman, uint16_t gecerlilik,
               const uint8_t* veri, size_t veriUz, uint8_t* cikti);

// Komutun sayacı (imzaya bakmadan); paket 6 bayttan kısaysa false.
bool sayacAl(const uint8_t* paket, size_t uz, uint32_t& sayac);

// Sonuç bildirimi: kod(1) | sayac(4).
void sonucPaketle(uint8_t kod, uint32_t sayac, uint8_t cikti[SONUC_UZ]);
bool sonucCoz(const uint8_t* veri, size_t uz, uint8_t& kod, uint32_t& sayac);

// Surgu alanı (durum içinde): 0 açık, 1 kilitli, 255 bilinmiyor.
constexpr uint8_t SURGU_ACIK = 0;
constexpr uint8_t SURGU_KILITLI = 1;
constexpr uint8_t SURGU_BILINMIYOR = 255;

struct Durum {
  uint16_t pilMv = 0;
  uint8_t surumAna = 0, surumAra = 0, surumYama = 0;
  uint32_t sonSayac = 0;
  uint32_t saat = 0;
  uint8_t surgu = SURGU_BILINMIYOR;
};

// durum özelliği (14 bayt): pil_mv(2) | ana(1) | ara(1) | yama(1) | son_sayac(4) | saat(4) | surgu(1).
void durumPaketle(const Durum& d, uint8_t cikti[DURUM_UZ]);

// Sabit sürede karşılaştırma (uzunluk farkı da sonucu bozar).
bool sabitEsit(const uint8_t* a, size_t aUz, const uint8_t* b, size_t bUz);

// "0011..ff" → bayt. Tam uzunlukta ve geçerli onaltılıksa true (büyük/küçük harf fark etmez).
bool hexCoz(const char* metin, uint8_t* cikti, size_t uz);

// Küçük uçlu yardımcılar.
inline void yaz16(uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
inline void yaz32(uint8_t* p, uint32_t v) {
  p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
inline uint16_t oku16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
inline uint32_t oku32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

}  // namespace kilit
