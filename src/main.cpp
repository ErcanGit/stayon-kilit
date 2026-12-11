// StayOn kilit ana kartı — F1 yazılımı (nRF52840).
// Akış: BLE "komut" yazılır → lib/kilit_protokol::dogrula (biçim → imza → tekrar → süre) → kabulse sayaç ve saat
// ÖNCE kalıcı belleğe yazılır, SONRA motor çalışır → "sonuc" bildirimi. Anahtar değişiklikleri BTHome şifreli
// yayınla duyurulur.
// Telefon (bölüm 11): telefon bağlanır, "sinama"yı okur, "telefon"a kayıt + sanal UID + yanıt yazar → telefonKarar
// (kart kararının aynısı + sınama yanıtı) → kabulse motor; sonuç "sonuc" bildirimiyle döner. Ağ gerekmez.
// Kart (F1): okuyucu yoklanır → DESFire okuma (desfire::kartOku) → kartKarar → kabulse (min_seri değiştiyse önce
// kaydedilir) motor. Kart kuralları imzalı BLE ayarlarıyla (işlem 3–6) değişir. Ayrıntı: docs/Protokol.md.
#include <Arduino.h>
#include "desfire.h"
#include "donanim.h"

using namespace kilit;

KaliciKayit kayit;

static SemaphoreHandle_t uyanSemafor = nullptr;
static uint16_t sonPilMv = 0;
static uint32_t sonPilOlcumMs = 0;
static uint32_t sonDurumYazMs = 0;
static constexpr uint32_t PIL_OLCUM_ARALIGI_MS = 10UL * 60 * 1000;
static constexpr uint32_t SAAT_KAYIT_ARALIGI_SN = 3600;
static constexpr uint8_t PIL_ZAYIF_YUZDE = 15;
static constexpr uint32_t KART_YOKLAMA_MS = 300;     // F1 masa denemesi; F2'de LPCD + IRQ
static constexpr uint32_t AYNI_KART_BEKLEME_MS = 2000;
static uint32_t sonYoklamaMs = 0;
static uint32_t sonKartMs = 0;
static uint8_t sonKartUid[7] = {0};
static KartOlayi sonKartOlayi;   // olay yayınında (StayOn kapı olayları); açılışta no 0

void uyandir() {
  if (!uyanSemafor) return;
  if (__get_IPSR() != 0) {
    BaseType_t uyandirildi = pdFALSE;
    xSemaphoreGiveFromISR(uyanSemafor, &uyandirildi);
    portYIELD_FROM_ISR(uyandirildi);
  } else {
    xSemaphoreGive(uyanSemafor);
  }
}

bool kayitKaydet() {
  kayit.saat = saat::simdi() > kayit.saat ? saat::simdi() : kayit.saat;
  return kalici::kaydet(kayit);
}

// Gizlilik sürgüsü içeriden atılı mı. Anahtarlar okunamadıysa atılı sayılmaz (kapı yine açılabilsin).
static bool surgulu() {
  const anahtarlar::Durum& a = anahtarlar::simdiki();
  return a.okundu && a.surgu;
}

static OlayDurumu olayDurumu() {
  const anahtarlar::Durum& a = anahtarlar::simdiki();
  OlayDurumu d;
  d.pilYuzde = pilYuzdesi(sonPilMv);
  // Kaynak kurulumda seçilir (konsol "kapi"); ayarsızsa kapı bilinmiyor, 0x1A yayınlanmaz.
  const KapiBilgisi k = kapiDurumu(kayit.kapiKaynagi, kayit.kapiTers, a.okundu, a.dil, a.kapi);
  d.kapiBiliniyor = k.biliniyor;
  d.kapiAcik = k.acik;
  d.surguKilitli = surgulu();
  d.kart = sonKartOlayi;
  return d;
}

void olayYenile() { ble::olayYayinla(olayDurumu()); }

Durum durumTopla() {
  Durum d;
  d.pilMv = sonPilMv;
  d.surumAna = KILIT_SURUM_ANA;
  d.surumAra = KILIT_SURUM_ARA;
  d.surumYama = KILIT_SURUM_YAMA;
  d.sonSayac = kayit.sonSayac;
  d.saat = saat::simdi();
  const anahtarlar::Durum& a = anahtarlar::simdiki();
  d.surgu = !a.okundu ? SURGU_BILINMIYOR : (a.surgu ? SURGU_KILITLI : SURGU_ACIK);
  return d;
}

static void pilOlc(bool olayaBildir) {
  const uint8_t onceki = pilYuzdesi(sonPilMv);
  sonPilMv = pil::olcMv();
  sonPilOlcumMs = millis();
  const uint8_t simdi = pilYuzdesi(sonPilMv);
  if (olayaBildir && simdi != onceki) olayYenile();
}

// Komutu karara bağlar ve yürütür; sonuç kodu döner.
static uint8_t komutIsle(const uint8_t* paket, uint16_t uz, uint32_t& sayac) {
  sayac = 0;
  sayacAl(paket, uz, sayac);
  Komut k;
  if (!kayit.anahtarVar) {
    // Anahtarsız kilit hiçbir imzayı doğrulayamaz (sıfır anahtar varsayılmaz).
    return coz(paket, uz, k) && veriGecerli(k.islem, k.veri, k.veriUz) ? IMZA : BICIM;
  }
  KilitSayaclari s;
  s.sonSayac = kayit.sonSayac;
  s.saat = saat::simdi();
  const Sonuc karar = dogrula(kayit.anahtar, paket, uz, s, k);
  if (karar != ACILDI) return karar;

  // Kabul: önce kalıcı belleğe (elektrik kesilirse aynı komut tekrar kullanılamasın), sonra işlem.
  kayit.sonSayac = s.sonSayac;
  saat::ileriAl(s.saat);
  if (k.islem == ISLEM_DND) kayit.dnd = k.veri[0] != 0;
  ayarUygula(kayit.kart, k.islem, k.veri, k.veriUz, saat::simdi());  // islem 3–6; diğerlerinde etkisiz
  if (!kayitKaydet()) {
    // Sayaç RAM'de ilerledi (bu açılışta tekrar yok) ama kalıcı değil: güvenli tarafta kal, işlem yürütülmez.
    Serial.println("HATA: kayit yazilamadi, islem yurutulmedi");
    return MOTOR;
  }
  if (k.islem == ISLEM_AC) {
    // Gizlilik sürgüsü dışarıdan açılmaz: motoru boşuna çalıştırma, "açıldı" deme. Sayaç yine tüketildi
    // (aynı komut tekrar kullanılamaz). Anahtarlar okunamadıysa eskisi gibi dener.
    if (surgulu()) return SURGULU;
    return motor::ac() ? ACILDI : MOTOR;
  }
  return ACILDI;  // DND ve kart ayarları kaydedildi
}

static uint8_t kartKabul(uint8_t kod, uint32_t yeniMinSeri);

// Okuyucuyu yoklar; kart varsa okur ve karara bağlar. Sonuç kodu (kart yoksa -1); kartId kayıttaki kimlik.
static int kartIsle(uint32_t& kartId) {
  kartId = 0;
  uint8_t uid[7], uidUz = 0;
  if (!okuyucu::kartBul(uid, uidUz)) {
    okuyucu::birak();
    return -1;
  }
  // Kart alanda dururken tekrar tekrar açmasın.
  if (memcmp(uid, sonKartUid, 7) == 0 && millis() - sonKartMs < AYNI_KART_BEKLEME_MS) {
    sonKartMs = millis();
    okuyucu::birak();
    return -1;
  }
  memcpy(sonKartUid, uid, 7);
  sonKartMs = millis();
  if (!kayit.anahtarVar || !kayit.kartAnahtarlariVar) {
    okuyucu::birak();
    return KART_OKUNAMADI;
  }
  uint8_t kartAnahtari[16], k[desfire::DOSYA_UZ];
  desfire::kartAnahtari(kayit.kOku, uid, kartAnahtari);
  const bool okundu = desfire::kartOku(okuyucu::aktar, nullptr, okuyucu::rastgele, nullptr, kartAnahtari, k);
  memset(kartAnahtari, 0, sizeof(kartAnahtari));
  okuyucu::birak();
  if (!okundu) return KART_OKUNAMADI;

  kartId = kartKimligi(k);
  uint32_t yeniMinSeri = kayit.kart.minSeri;
  const uint8_t kod = kartKarar(uid, k, kayit.anahtar, kayit.kPer, saat::simdi(), kayit.kart, kayit.dnd, surgulu(),
                                yeniMinSeri);
  return kartKabul(kod, yeniMinSeri);
}

// Telefon anahtarı (bölüm 11): kart kararının aynısı, sınama yanıtı ek olarak denetlenir.
static uint8_t telefonIsle(const uint8_t* istek, uint16_t uz, const uint8_t* sinama, uint32_t& kartId) {
  kartId = uz >= KART_KAYIT_UZ ? kartKimligi(istek) : 0;
  if (!kayit.anahtarVar) return KART_OKUNAMADI;
  uint32_t yeniMinSeri = kayit.kart.minSeri;
  const uint8_t kod = telefonKarar(istek, uz, sinama, kayit.anahtar, kayit.kPer, saat::simdi(), kayit.kart, kayit.dnd,
                                   surgulu(), yeniMinSeri);
  return kartKabul(kod, yeniMinSeri);
}

// Kart ya da telefon kabul edildiyse: yeni misafir serisi motordan önce kalıcı olur, sonra motor.
static uint8_t kartKabul(uint8_t kod, uint32_t yeniMinSeri) {
  if (!kartKabulMu(kod)) return kod;
  if (yeniMinSeri != kayit.kart.minSeri) {
    // Yeni misafir kartı eskisini iptal eder: motordan önce kalıcı olsun.
    kayit.kart.minSeri = yeniMinSeri;
    if (!kayitKaydet()) {
      Serial.println("HATA: kayit yazilamadi, kapi acilmadi");
      return MOTOR;
    }
  }
  return motor::ac() ? kod : (uint8_t)MOTOR;
}

void setup() {
  Serial.begin(115200);
  uyanSemafor = xSemaphoreCreateBinary();

  // Çıkışları önce güvenli konuma al: motor sürücüsü uykuda, okuyucu kapalı.
  motor::baslat();
  gosterge::baslat();

  if (!kalici::baslat()) Serial.println("HATA: InternalFS acilamadi");
  if (!kalici::yukle(kayit)) kayit = KaliciKayit();
  saat::baslat(kayit.saat);

  anahtarlar::baslat();
  okuyucu::baslat();
  pilOlc(false);
  ble::baslat();
  olayYenile();
  ble::durumYaz(durumTopla());

  Serial.printf("StayOn kilit %d.%d.%d hazir (anahtar %s). 'yardim' yazin.\n", KILIT_SURUM_ANA, KILIT_SURUM_ARA,
                KILIT_SURUM_YAMA, kayit.anahtarVar ? "var" : "YOK");
}

void loop() {
  // Bekleme: işler sürerken 10 ms, konsol açıkken 50 ms, yoksa 1 sn (kesme ya da BLE yazması uyandırır).
  // Kart yoklaması (F1) için en çok KART_YOKLAMA_MS uyunur.
  const bool etkin = motor::calisiyor() || gosterge::calisiyor() || anahtarlar::bekliyor();
  xSemaphoreTake(uyanSemafor, pdMS_TO_TICKS(etkin ? 10 : (Serial ? 50 : KART_YOKLAMA_MS)));

  konsol::isle();

  uint8_t paket[EN_COK_KOMUT + 1];
  uint16_t uz = 0, baglanti = 0;
  if (ble::komutAl(paket, uz, baglanti)) {
    uint32_t sayac = 0;
    const uint8_t kod = komutIsle(paket, uz, sayac);
    ble::sonucGonder(baglanti, kod, sayac);
    gosterge::goster(kod == ACILDI ? (paket[1] == ISLEM_AC ? gosterge::ACILDI : gosterge::AYAR) : gosterge::RET);
    Serial.printf("komut: sayac %lu -> %u (%s)\n", (unsigned long)sayac, kod, sonucAdi(kod));
    ble::durumYaz(durumTopla());
  }

  uint8_t istek[TEL_ISTEK_UZ + 1], sinama[SINAMA_UZ];
  bool sinamaVar = false;
  if (ble::telefonAl(istek, uz, baglanti, sinama, sinamaVar)) {
    uint32_t kartId = 0;
    const uint8_t kod = telefonIsle(istek, uz, sinamaVar ? sinama : nullptr, kartId);
    ble::sinamaYenile();                 // sonraki deneme yeni sınamayla
    ble::telefonSonucu(baglanti, kod, kartId);
    sonKartOlayi.no = sonrakiOlayNo(sonKartOlayi.no);
    sonKartOlayi.kod = kod;
    sonKartOlayi.kartId = kartId;
    olayYenile();                        // RCU duyarsa StayOn kapı olaylarına yazar (ağ gelince)
    gosterge::goster(kod == ACILDI ? gosterge::ACILDI : gosterge::RET);
    Serial.printf("telefon: kart %lu -> %u (%s)\n", (unsigned long)kartId, kod, kartSonucAdi(kod));
    ble::durumYaz(durumTopla());
  }

  if (millis() - sonYoklamaMs >= KART_YOKLAMA_MS && !motor::calisiyor()) {
    sonYoklamaMs = millis();
    uint32_t kartId = 0;
    const int kod = kartIsle(kartId);
    if (kod >= 0) {
      sonKartOlayi.no = sonrakiOlayNo(sonKartOlayi.no);
      sonKartOlayi.kod = (uint8_t)kod;
      sonKartOlayi.kartId = kartId;
      olayYenile();   // RCU duysun → StayOn kapı olayları
      gosterge::goster(kartKabulMu((uint8_t)kod) ? gosterge::ACILDI : gosterge::RET);
      Serial.printf("kart: %02X%02X%02X%02X%02X%02X%02X -> %d (%s)\n", sonKartUid[0], sonKartUid[1], sonKartUid[2],
                    sonKartUid[3], sonKartUid[4], sonKartUid[5], sonKartUid[6], kod, kartSonucAdi((uint8_t)kod));
      ble::durumYaz(durumTopla());
    }
  }

  anahtarlar::Durum yeni;
  if (anahtarlar::isle(yeni)) {
    Serial.printf("anahtarlar: kol %d dil %d surgu %d mekanik %d kurcalama %d kapi %d\n", yeni.kol, yeni.dil,
                  yeni.surgu, yeni.mekanik, yeni.kurcalama, yeni.kapi);
    olayYenile();
    ble::durumYaz(durumTopla());
  }

  motor::isle();
  gosterge::isle();
  ble::isle(olayDurumu());

  if (millis() - sonPilOlcumMs >= PIL_OLCUM_ARALIGI_MS && !motor::calisiyor()) {
    pilOlc(true);
    if (pilYuzdesi(sonPilMv) < PIL_ZAYIF_YUZDE) gosterge::goster(gosterge::PIL_ZAYIF);
  }
  if (saat::simdi() >= kayit.saat + SAAT_KAYIT_ARALIGI_SN && kayit.saat != 0) kayitKaydet();
  if (ble::bagli() && millis() - sonDurumYazMs >= 1000) {
    sonDurumYazMs = millis();
    ble::durumYaz(durumTopla());
  }
}
