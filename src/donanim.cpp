// Kalıcı kayıt, saat, motor, gösterge, anahtarlar ve pil ölçümü.
#include "donanim.h"
#include <Adafruit_LittleFS.h>
#include <InternalFileSystem.h>
#include "pinler.h"

using namespace Adafruit_LittleFS_Namespace;
using namespace kilit;

// =====================================================================================================
// Kalıcı kayıt: önce /kilit.yeni'ye tam yazılır, sonra /kilit.bin ile yer değiştirir. Elektrik yarıda
// kesilirse açılışta hangisi sağlamsa (CRC) o okunur.
// =====================================================================================================
namespace kalici {

static const char* const DOSYA = "/kilit.bin";
static const char* const YENI = "/kilit.yeni";

bool baslat() { return InternalFS.begin(); }

static bool oku(const char* yol, KaliciKayit& k) {
  File f = InternalFS.open(yol, FILE_O_READ);
  if (!f) return false;
  uint8_t b[KAYIT_UZ];
  const int n = f.read(b, sizeof(b));
  f.close();
  // F0 kaydı (v1, 64 bayt) da okunur; ilk kaydetmede v2 olarak yazılır.
  const bool tamam = (n == (int)KAYIT_UZ || n == (int)KAYIT_V1_UZ) && kayitOku(b, (size_t)n, k);
  memset(b, 0, sizeof(b));
  return tamam;
}

bool yukle(KaliciKayit& k) { return oku(DOSYA, k) || oku(YENI, k); }

bool kaydet(const KaliciKayit& k) {
  uint8_t b[KAYIT_UZ];
  kayitYaz(k, b);
  InternalFS.remove(YENI);  // FILE_O_WRITE sona ekler; önce sil
  File f = InternalFS.open(YENI, FILE_O_WRITE);
  if (!f) return false;
  const size_t n = f.write(b, sizeof(b));
  f.close();
  memset(b, 0, sizeof(b));
  if (n != KAYIT_UZ) return false;
  KaliciKayit dogrula;
  if (!oku(YENI, dogrula)) return false;
  InternalFS.remove(DOSYA);
  return InternalFS.rename(YENI, DOSYA);
}

void sil() {
  InternalFS.remove(YENI);
  InternalFS.remove(DOSYA);
}

}  // namespace kalici

// =====================================================================================================
// Saat: Adafruit çekirdeğinde millis() FreeRTOS tikinden, o da RTC1'den (32,768 kHz) gelir; uykuda da sayar.
// =====================================================================================================
namespace saat {

static uint32_t taban = 0;    // Unix sn
static uint32_t tabanMs = 0;  // taban'ın millis() karşılığı

static void ilerlet() {
  if (taban == 0) return;  // ayarlanmamış saat sayılmaz (protokol: 0 = hiç ayarlanmadı)
  const uint32_t gecenSn = (millis() - tabanMs) / 1000;
  taban += gecenSn;
  tabanMs += gecenSn * 1000;
}

void baslat(uint32_t kayitli) {
  taban = kayitli;
  tabanMs = millis();
}

uint32_t simdi() {
  ilerlet();
  return taban;
}

void ileriAl(uint32_t yeni) {
  ilerlet();
  if (yeni > taban) {
    taban = yeni;
    tabanMs = millis();
  }
}

void sifirla() {
  taban = 0;
  tabanMs = millis();
}

}  // namespace saat

// =====================================================================================================
// Motor (DRV8837): IN1=1/IN2=0 açma, IN1=0/IN2=1 kapama, ikisi 0 serbest. nSLEEP yalnız darbede yüksek.
// Süreler deneme kilidinin motoruna göre ayarlanır (F0 masa motoru için tahmini).
// =====================================================================================================
namespace motor {

static constexpr uint32_t ACMA_DARBE_MS = 250;
static constexpr uint32_t ACIK_KALMA_MS = 5000;  // kol bu sürede çevrilir
static constexpr uint32_t KAPAMA_DARBE_MS = 250;

enum Evre : uint8_t { BOSTA, ACMA, ACIK, KAPAMA };
static Evre evre = BOSTA;
static uint32_t evreBasi = 0;

static void sur(bool in1, bool in2) {
  if (in1 || in2) {
    digitalWrite(pin::MOTOR_NSLEEP, HIGH);
    delayMicroseconds(50);  // tWAKE
  }
  digitalWrite(pin::MOTOR_IN1, in1 ? HIGH : LOW);
  digitalWrite(pin::MOTOR_IN2, in2 ? HIGH : LOW);
  if (!in1 && !in2) digitalWrite(pin::MOTOR_NSLEEP, LOW);
}

static void gec(Evre e) {
  evre = e;
  evreBasi = millis();
  sur(e == ACMA, e == KAPAMA);
}

void baslat() {
  pinMode(pin::MOTOR_IN1, OUTPUT);
  pinMode(pin::MOTOR_IN2, OUTPUT);
  pinMode(pin::MOTOR_NSLEEP, OUTPUT);
  sur(false, false);
  // Okuyucu kapalı başlar (PDOWN yüksek = güç kesik); okuyucu::baslat SPI'yi hazırlar.
  pinMode(pin::OKUYUCU_PDOWN, OUTPUT);
  digitalWrite(pin::OKUYUCU_PDOWN, HIGH);
}

bool ac() {
  // F0'da motor hatası algılanamaz (akım ölçümü yok); F2'de sürücü akımı/dil anahtarı ile denetlenir.
  if (evre == ACIK) {
    evreBasi = millis();  // zaten açık: süreyi uzat
  } else if (evre != ACMA) {
    gec(ACMA);
  }
  uyandir();
  return true;
}

void isle() {
  const uint32_t gecen = millis() - evreBasi;
  switch (evre) {
    case ACMA:
      if (gecen >= ACMA_DARBE_MS) gec(ACIK);
      break;
    case ACIK:
      if (gecen >= ACIK_KALMA_MS) gec(KAPAMA);
      break;
    case KAPAMA:
      if (gecen >= KAPAMA_DARBE_MS) gec(BOSTA);
      break;
    case BOSTA:
      break;
  }
}

bool calisiyor() { return evre != BOSTA; }

const char* durumAdi() {
  switch (evre) {
    case BOSTA: return "bosta";
    case ACMA: return "aciyor";
    case ACIK: return "acik";
    case KAPAMA: return "kapatiyor";
  }
  return "?";
}

}  // namespace motor

// =====================================================================================================
// Gösterge: yalnız kısa desenler (pille çalışan kilitte sürekli LED yok).
// =====================================================================================================
namespace gosterge {

static constexpr uint8_t K = 1, Y = 2, S = 4;  // kırmızı, yeşil, sarı

struct Adim {
  uint8_t ledler;
  uint16_t tonHz;  // 0 = sessiz
  uint16_t ms;
};

static const Adim D_ACILDI[] = {{Y, 2700, 120}, {Y, 0, 1380}};
static const Adim D_RET[] = {{K, 1800, 150}, {0, 0, 100}, {K, 1800, 150}, {0, 0, 100}, {K, 0, 150}};
static const Adim D_AYAR[] = {{Y, 2700, 60}};
static const Adim D_PIL[] = {{S, 0, 200}, {0, 0, 200}, {S, 0, 200}};
static const Adim D_ACILIS[] = {{K, 0, 150}, {Y, 0, 150}, {S, 0, 150}};

static const Adim* desen = nullptr;
static uint8_t adimSayisi = 0, adim = 0;
static uint32_t adimBasi = 0;

static void uygula(const Adim& a) {
  digitalWrite(pin::LED_KIRMIZI, (a.ledler & K) ? HIGH : LOW);
  digitalWrite(pin::LED_YESIL, (a.ledler & Y) ? HIGH : LOW);
  digitalWrite(pin::LED_SARI, (a.ledler & S) ? HIGH : LOW);
  if (a.tonHz) tone(pin::BUZZER, a.tonHz);
  else noTone(pin::BUZZER);
}

static void sondur() {
  const Adim kapali = {0, 0, 0};
  uygula(kapali);
  desen = nullptr;
}

void baslat() {
  pinMode(pin::LED_KIRMIZI, OUTPUT);
  pinMode(pin::LED_YESIL, OUTPUT);
  pinMode(pin::LED_SARI, OUTPUT);
  pinMode(pin::BUZZER, OUTPUT);
  digitalWrite(pin::BUZZER, LOW);
  sondur();
  goster(ACILIS);
}

#define DESEN(d) \
  desen = d;     \
  adimSayisi = sizeof(d) / sizeof(d[0])

void goster(Desen d) {
  switch (d) {
    case ACILDI: DESEN(D_ACILDI); break;
    case RET: DESEN(D_RET); break;
    case AYAR: DESEN(D_AYAR); break;
    case PIL_ZAYIF: DESEN(D_PIL); break;
    case ACILIS: DESEN(D_ACILIS); break;
    case YOK: sondur(); return;
  }
  adim = 0;
  adimBasi = millis();
  uygula(desen[0]);
}

void isle() {
  if (!desen) return;
  if (millis() - adimBasi < desen[adim].ms) return;
  if (++adim >= adimSayisi) {
    sondur();
    return;
  }
  adimBasi = millis();
  uygula(desen[adim]);
}

bool calisiyor() { return desen != nullptr; }

}  // namespace gosterge

// =====================================================================================================
// Anahtarlar: iç çekme + CHANGE kesmesi; kesme yalnız bayrak kaldırıp döngüyü uyandırır, okuma 30 ms sıçrama
// süresinden sonra döngüde yapılır.
// Not (F2 güç ölçümü): attachInterrupt GPIOTE IN olayı kullanır; uyku akımı yüksek çıkarsa PORT/SENSE olayına
// geçilmeli.
// =====================================================================================================
namespace anahtarlar {

static const uint8_t PINLER[6] = {pin::KOL, pin::DIL, pin::SURGU, pin::MEKANIK_ANAHTAR, pin::KURCALAMA, pin::KAPI};
static constexpr uint32_t SICRAMA_MS = 30;

static volatile bool degisti = true;  // açılışta bir kez oku
static volatile uint32_t degismeMs = 0;
static Durum durum;

static void kesme() {
  degisti = true;
  degismeMs = millis();
  uyandir();
}

void baslat() {
  for (uint8_t p : PINLER) {
    pinMode(p, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(p), kesme, CHANGE);
  }
  degismeMs = millis();
}

static bool etkin(uint8_t p) { return digitalRead(p) == KILIT_ANAHTAR_ETKIN; }

bool isle(Durum& yeni) {
  if (!degisti || millis() - degismeMs < SICRAMA_MS) return false;
  degisti = false;
  Durum d;
  d.kol = etkin(pin::KOL);
  d.dil = etkin(pin::DIL);
  d.surgu = etkin(pin::SURGU);
  d.mekanik = etkin(pin::MEKANIK_ANAHTAR);
  d.kurcalama = etkin(pin::KURCALAMA);
  d.kapi = etkin(pin::KAPI);
  d.okundu = true;
  const bool fark = !durum.okundu || d.kol != durum.kol || d.dil != durum.dil || d.surgu != durum.surgu ||
                    d.mekanik != durum.mekanik || d.kurcalama != durum.kurcalama ||
                    d.kapi != durum.kapi;
  durum = d;
  if (fark) yeni = d;
  return fark;
}

const Durum& simdiki() { return durum; }

bool bekliyor() { return degisti; }

}  // namespace anahtarlar

// =====================================================================================================
// Pil: 10 MΩ / 4,7 MΩ bölücü, iç referans 0,6 V × 6 = 3,6 V tam ölçek, 12 bit. Bölücü yüksek empedanslı; 100 nF
// kondansatör örnekleme için yükü tutar, örnekleme süresi en uzun (40 µs) seçilir.
// =====================================================================================================
namespace pil {

uint16_t olcMv() {
  analogReference(AR_INTERNAL);  // 0,6 V, kazanç 1/6 → 3,6 V
  analogReadResolution(12);
  analogSampleTime(40);
  uint32_t toplam = 0;
  for (int i = 0; i < 4; ++i) toplam += analogRead(pin::PIL);
  const uint32_t adcMv = (toplam / 4) * 3600UL / 4095UL;
  return (uint16_t)(adcMv * (pin::PIL_BOLUCU_UST_KOHM + pin::PIL_BOLUCU_ALT_KOHM) / pin::PIL_BOLUCU_ALT_KOHM);
}

}  // namespace pil
