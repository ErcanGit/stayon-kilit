// USB seri konsol (115200). Kurulum ve masa denemesi içindir; ürün yazılımında USB konsol kapalıdır
// (README "Güvenlik notları").
//   anahtar <32 hex>        kilit anahtarı (komut imzası); son sayacı sıfırlar
//   olay_anahtari <32 hex>  BTHome olay yayını anahtarı
//   kart_anahtarlari <K_oku 32 hex> <K_per 32 hex>   DESFire okuma ve personel kartı anahtarları (otel geneli)
//   kat <0-63>              kilidin katı (personel kartı kapsamı); kurulumdan sonra imzalı BLE ayarıyla da değişir
//   kapi <yok|dil|tetik|hall> [ters]   kapı açık/kapalı bilgisinin kaynağı (kilit gövdesine göre, kapi_kaynagi.h)
//   durum                   kimlik, sayaç, saat, anahtarlar, pil
//   ac                      imzasız açma (yalnız KILIT_GELISTIRME derlemesinde)
//   sifirla                 anahtarlar, sayaç ve saat silinir (fabrika ayarı)
#include "donanim.h"

using namespace kilit;

namespace konsol {

static char satir[112];
static size_t uz = 0;

static void yardim() {
  Serial.println("komutlar: anahtar <32 hex> | olay_anahtari <32 hex> | kart_anahtarlari <32 hex> <32 hex> |");
  Serial.println("          kat <0-63> | kapi <yok|dil|tetik|hall> [ters] | durum | ac | sifirla | yardim");
}

static bool anahtarOku(const char* arg, uint8_t hedef[16]) {
  uint8_t a[16];
  if (!arg || !hexCoz(arg, a, 16)) {
    Serial.println("hata: 32 onaltilik karakter bekleniyor");
    return false;
  }
  memcpy(hedef, a, 16);
  memset(a, 0, sizeof(a));
  return true;
}

static void durumYazdir() {
  uint8_t mac[6];
  ble::macAl(mac);
  const Durum d = durumTopla();
  const anahtarlar::Durum& a = anahtarlar::simdiki();
  Serial.printf("surum      %d.%d.%d\n", d.surumAna, d.surumAra, d.surumYama);
  Serial.printf("mac        %02X:%02X:%02X:%02X:%02X:%02X (rastgele statik)\n", mac[0], mac[1], mac[2], mac[3],
                mac[4], mac[5]);
  Serial.printf("anahtar    %s\n", kayit.anahtarVar ? "var" : "YOK");
  Serial.printf("olay anah. %s\n", kayit.olayAnahtariVar ? "var" : "YOK");
  Serial.printf("son sayac  %lu\n", (unsigned long)d.sonSayac);
  Serial.printf("saat       %lu%s\n", (unsigned long)d.saat, d.saat ? "" : " (ayarlanmadi)");
  Serial.printf("dnd        %s\n", kayit.dnd ? "acik" : "kapali");
  Serial.printf("kart anah. %s\n", kayit.kartAnahtarlariVar ? "var" : "YOK");
  Serial.printf("kart       kat %u, min seri %lu, kara liste %u/%u\n", kayit.kart.kat,
                (unsigned long)kayit.kart.minSeri, kayit.kart.karaAdet, (unsigned)KARA_KAPASITE);
  Serial.printf("pil        %u mV (%%%u)\n", d.pilMv, pilYuzdesi(d.pilMv));
  Serial.printf("anahtarlar kol %d dil %d surgu %d mekanik %d kurcalama %d kapi %d\n", a.kol, a.dil, a.surgu,
                a.mekanik, a.kurcalama, a.kapi);
  const KapiBilgisi k = kapiDurumu(kayit.kapiKaynagi, kayit.kapiTers, a.okundu, a.dil, a.kapi);
  Serial.printf("kapi       kaynak %s%s, %s\n", kapiKaynagiAdi(kayit.kapiKaynagi), kayit.kapiTers ? " (ters)" : "",
                !k.biliniyor ? "bilinmiyor" : (k.acik ? "acik" : "kapali"));
  Serial.printf("motor      %s\n", motor::durumAdi());
  Serial.printf("ble        %s\n", ble::bagli() ? "bagli" : "yayinda");
}

static void calistir(char* s) {
  while (*s == ' ') ++s;
  char* arg = strchr(s, ' ');
  if (arg) {
    *arg++ = 0;
    while (*arg == ' ') ++arg;
  }
  if (!*s) return;

  if (!strcmp(s, "anahtar")) {
    if (!anahtarOku(arg, kayit.anahtar)) return;
    // Yeni anahtar = yeni kimlik: StayOn sayacı 1'den başlatır. Eski anahtarla imzalı komutlar zaten tutmaz.
    kayit.anahtarVar = true;
    kayit.sonSayac = 0;
    Serial.println(kayitKaydet() ? "tamam: anahtar kaydedildi, son sayac 0" : "HATA: kaydedilemedi");
  } else if (!strcmp(s, "olay_anahtari")) {
    if (!anahtarOku(arg, kayit.olayAnahtari)) return;
    kayit.olayAnahtariVar = true;
    Serial.println(kayitKaydet() ? "tamam: olay anahtari kaydedildi" : "HATA: kaydedilemedi");
    olayYenile();
  } else if (!strcmp(s, "kart_anahtarlari")) {
    char* ikinci = arg ? strchr(arg, ' ') : nullptr;
    if (ikinci) *ikinci++ = 0;
    uint8_t oku[16], per[16];
    if (!anahtarOku(arg, oku) || !anahtarOku(ikinci, per)) return;
    memcpy(kayit.kOku, oku, 16);
    memcpy(kayit.kPer, per, 16);
    memset(oku, 0, sizeof(oku));
    memset(per, 0, sizeof(per));
    kayit.kartAnahtarlariVar = true;
    Serial.println(kayitKaydet() ? "tamam: kart anahtarlari kaydedildi" : "HATA: kaydedilemedi");
  } else if (!strcmp(s, "kat")) {
    char* son = nullptr;
    const long kat = arg ? strtol(arg, &son, 10) : -1;
    if (!arg || son == arg || *son || kat < 0 || kat > EN_COK_KAT) {
      Serial.println("hata: 0-63 arasi kat bekleniyor");
      return;
    }
    kayit.kart.kat = (uint8_t)kat;
    Serial.println(kayitKaydet() ? "tamam: kat kaydedildi" : "HATA: kaydedilemedi");
  } else if (!strcmp(s, "kapi")) {
    char* ikinci = arg ? strchr(arg, ' ') : nullptr;
    if (ikinci) {
      *ikinci++ = 0;
      while (*ikinci == ' ') ++ikinci;
    }
    int kaynak = -1;
    for (uint8_t i = KAPI_AYARSIZ; i <= KAPI_HALL; ++i)
      if (arg && !strcmp(arg, kapiKaynagiAdi(i))) kaynak = i;
    const bool ters = ikinci && !strcmp(ikinci, "ters");
    if (kaynak < 0 || (ikinci && *ikinci && !ters)) {
      Serial.println("hata: kapi <yok|dil|tetik|hall> [ters] bekleniyor");
      return;
    }
    kayit.kapiKaynagi = (uint8_t)kaynak;
    kayit.kapiTers = ters;
    Serial.println(kayitKaydet() ? "tamam: kapi kaynagi kaydedildi" : "HATA: kaydedilemedi");
    if (kaynak == KAPI_DIL) Serial.println("uyari: ana dil kapi acikken de disarida; tetik ya da hall onerilir");
    olayYenile();
  } else if (!strcmp(s, "durum")) {
    durumYazdir();
  } else if (!strcmp(s, "ac")) {
#ifdef KILIT_GELISTIRME
    motor::ac();
    gosterge::goster(gosterge::ACILDI);
    Serial.println("tamam: imzasiz acma (gelistirme)");
#else
    Serial.println("hata: bu yazilimda yok");
#endif
  } else if (!strcmp(s, "sifirla")) {
    kalici::sil();
    // Olay sayacının ayrılmış üst sınırı korunur: BTHome sayacı sıfırlamada da geri gitmez.
    // Kapı kaynağı donanıma bağlıdır (gövde, sensör), anahtar değildir: korunur.
    const uint32_t olaySayac = kayit.olaySayac;
    const uint8_t kapiKaynagi = kayit.kapiKaynagi;
    const bool kapiTers = kayit.kapiTers;
    kayit = KaliciKayit();
    kayit.olaySayac = olaySayac;
    kayit.kapiKaynagi = kapiKaynagi;
    kayit.kapiTers = kapiTers;
    saat::sifirla();
    kayitKaydet();
    olayYenile();
    Serial.println("tamam: anahtarlar, sayac, saat ve kart ayarlari silindi");
  } else if (!strcmp(s, "yardim") || !strcmp(s, "?")) {
    yardim();
  } else {
    Serial.printf("bilinmeyen komut: %s\n", s);
    yardim();
  }
}

void isle() {
  while (Serial.available()) {
    const int c = Serial.read();
    if (c == '\r' || c == '\n') {
      satir[uz] = 0;
      if (uz) calistir(satir);
      uz = 0;
    } else if (uz + 1 < sizeof(satir)) {
      satir[uz++] = (char)c;
    }
  }
}

}  // namespace konsol
