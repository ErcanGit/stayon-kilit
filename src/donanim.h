#pragma once
// Kilidin donanım modülleri (Arduino/Bluefruit). Protokol kararları lib/kilit_protokol'da.
#include <Arduino.h>
#include "kalici_kayit.h"
#include "kapi_kaynagi.h"
#include "kart_kaydi.h"
#include "kilit_protokol.h"
#include "olay_yayini.h"

#define KILIT_SURUM_ANA 0
#define KILIT_SURUM_ARA 6
#define KILIT_SURUM_YAMA 0

// Ana döngüyü uyandırır (kesmeden ya da görevden çağrılabilir).
void uyandir();

// ---- Kalıcı kayıt (InternalFileSystem) ----
namespace kalici {
bool baslat();
bool yukle(kilit::KaliciKayit& k);
bool kaydet(const kilit::KaliciKayit& k);
void sil();
}  // namespace kalici

// ---- Yazılım saati: RTC tabanlı millis() ile sayar. 0 = ayarlanmamış (sayılmaz) ----
namespace saat {
void baslat(uint32_t kayitli);
uint32_t simdi();
void ileriAl(uint32_t yeni);  // yalnız ileri; geri gitmez
void sifirla();
}  // namespace saat

// ---- Motor: DRV8837, zamanlı darbe ----
namespace motor {
void baslat();
bool ac();          // açma döngüsünü başlatır (açma darbesi → açık bekleme → kapama darbesi)
void isle();
bool calisiyor();   // döngü sürüyor mu (hızlı uyanma gerekir)
const char* durumAdi();
}  // namespace motor

// ---- LED + buzzer kısa desenler ----
namespace gosterge {
enum Desen : uint8_t { YOK, ACILDI, RET, AYAR, PIL_ZAYIF, ACILIS };
void baslat();
void goster(Desen d);
void isle();
bool calisiyor();
}  // namespace gosterge

// ---- Kilidin anahtarları (6 giriş, kesmeyle) ----
namespace anahtarlar {
struct Durum {
  bool kol = false, dil = false, surgu = false, mekanik = false, kurcalama = false;
  bool kapi = false;  // J6: tetik dili ya da hall sensörü (kapi_kaynagi.h)
  bool okundu = false;
};
void baslat();
// Kararlı yeni durum varsa true (sıçrama süzülür).
bool isle(Durum& yeni);
const Durum& simdiki();
bool bekliyor();
}  // namespace anahtarlar

// ---- Pil ölçümü ----
namespace pil {
uint16_t olcMv();
}

// ---- BLE: GATT servisi + bağlanılabilir yayın + BTHome olay yayını ----
namespace ble {
void baslat();
// Bekleyen komut varsa kopyalar.
bool komutAl(uint8_t* paket, uint16_t& uz, uint16_t& baglanti);
void sonucGonder(uint16_t baglanti, uint8_t kod, uint32_t sayac);
void durumYaz(const kilit::Durum& d);
// Olay yayını içeriği değişti: yeniden şifreleyip yayınlar (3 sn sık, sonra 1 sn).
void olayYayinla(const kilit::OlayDurumu& d);
void isle(const kilit::OlayDurumu& d);
void macAl(uint8_t mac[6]);  // görünen sırayla
bool bagli();
// Telefon anahtarı (bölüm 11): bekleyen istek varsa kopyalar. sinama, isteğin yazıldığı anda geçerli olan sınamadır
// (yoksa sinamaVar false). Sınama her denemede tükenir; yenisi hemen üretilir.
bool telefonAl(uint8_t* istek, uint16_t& uz, uint16_t& baglanti, uint8_t sinama[kilit::SINAMA_UZ], bool& sinamaVar);
void telefonSonucu(uint16_t baglanti, uint8_t kod, uint32_t kartId);
void sinamaYenile();
}  // namespace ble

// ---- Kart okuyucu (CLRC663, src/okuyucu.cpp; donanımda denenmedi) ----
namespace okuyucu {
void baslat();
// Alanda ISO-DEP destekli, 7 bayt UID'li kart varsa seçer (sonra aktar kullanılabilir).
bool kartBul(uint8_t uid[7], uint8_t& uidUz);
// desfire::Aktar imzası
size_t aktar(void* baglam, const uint8_t* apdu, size_t uz, uint8_t* yanit, size_t kapasite);
void birak();  // kartı bırak, okuyucuyu kapat
// desfire::Rastgele imzası (nRF52 donanım RNG'si)
void rastgele(void* baglam, uint8_t* cikti, size_t n);
}  // namespace okuyucu

// ---- USB seri konsol ----
namespace konsol {
void isle();
}

// ---- main.cpp'deki ortak durum (konsol kullanır) ----
extern kilit::KaliciKayit kayit;
bool kayitKaydet();
void olayYenile();
kilit::Durum durumTopla();
