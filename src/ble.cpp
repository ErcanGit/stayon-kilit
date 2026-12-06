// BLE: kilit servisi (docs/Protokol.md bölüm 4) ve yayın (bölüm 5).
//
// nRF52 SoftDevice aynı anda tek yayın kümesi çalıştırır; bu yüzden BTHome olay verisi bağlanılabilir yayının
// içinde taşınır: yayın paketi = bayraklar + hizmet verisi (FCD2 + 15 bayt şifreli BTHome), tarama yanıtı =
// 128 bit servis UUID + ad. RCU'nun mevcut BTHome dinleyicisi bunu doğrudan görür.
#include <bluefruit.h>
#include "donanim.h"

using namespace kilit;

namespace ble {

// UUID'ler küçük uçlu bayt sırasıyla (metindeki sıranın tersi). 7b1e000X-3f4a-4c8e-9a51-5d7c0e2f6a10
#define KILIT_UUID(x) \
  {0x10, 0x6a, 0x2f, 0x0e, 0x7c, 0x5d, 0x51, 0x9a, 0x8e, 0x4c, 0x4a, 0x3f, (x), 0x00, 0x1e, 0x7b}
static const uint8_t UUID_SERVIS[16] = KILIT_UUID(0x01);
static const uint8_t UUID_KOMUT[16] = KILIT_UUID(0x02);
static const uint8_t UUID_SONUC[16] = KILIT_UUID(0x03);
static const uint8_t UUID_DURUM[16] = KILIT_UUID(0x04);

static BLEService servis(UUID_SERVIS);
static BLECharacteristic komutChr(UUID_KOMUT);
static BLECharacteristic sonucChr(UUID_SONUC);
static BLECharacteristic durumChr(UUID_DURUM);

static constexpr uint16_t ARALIK_HIZLI = 160;   // × 0,625 ms = 100 ms (değişiklikten sonra 3 sn)
static constexpr uint16_t ARALIK_YAVAS = 1600;  // × 0,625 ms = 1 sn
static constexpr uint16_t HIZLI_SURE_SN = 3;
static constexpr uint32_t KALP_ATISI_MS = 60UL * 1000;
static constexpr uint32_t OLAY_SAYAC_ADIMI = 64;  // kalıcı belleğe bu adımlarla ayrılır

// Komut kutusu: BLE görevi doldurur, ana döngü boşaltır. Aynı anda tek komut (RCU sıralar).
static volatile bool komutVar = false;
static uint8_t komutPaket[EN_COK_KOMUT + 1];
static uint16_t komutUz = 0;
static uint16_t komutBaglanti = BLE_CONN_HANDLE_INVALID;

static uint32_t olaySayac = 0;
static uint32_t sonYayinMs = 0;

static void komutYazildi(uint16_t baglanti, BLECharacteristic* chr, uint8_t* veri, uint16_t uz) {
  (void)chr;
  if (komutVar) return;  // önceki işlenmeden ikinci komut: yok sayılır, RCU 3 sn sonra "9" üretir
  // Fazla uzun paket biçim hatasıdır; kesilip kabul edilmesin diye bir bayt fazlası saklanır.
  komutUz = uz > sizeof(komutPaket) ? sizeof(komutPaket) : uz;
  memcpy(komutPaket, veri, komutUz);
  komutBaglanti = baglanti;
  komutVar = true;
  uyandir();
}

static void baglandi(uint16_t baglanti) {
  (void)baglanti;
  Serial.println("ble: baglanti");
}

static void koptu(uint16_t baglanti, uint8_t neden) {
  (void)baglanti;
  Serial.printf("ble: koptu (0x%02X)\n", neden);
}

void macAl(uint8_t mac[6]) {
  uint8_t a[6];
  Bluefruit.getAddr(a);  // küçük uçlu (a[0] en düşük bayt)
  for (int i = 0; i < 6; ++i) mac[i] = a[5 - i];
}

bool bagli() { return Bluefruit.connected() > 0; }

void baslat() {
  Bluefruit.configPrphBandwidth(BANDWIDTH_MAX);  // ATT MTU 247: 21+ baytlık komut tek yazmada sığar
  Bluefruit.begin(1, 0);
  Bluefruit.setTxPower(0);
  Bluefruit.setName("StayOn Kilit");
  Bluefruit.autoConnLed(false);
  Bluefruit.Periph.setConnectCallback(baglandi);
  Bluefruit.Periph.setDisconnectCallback(koptu);

  servis.begin();

  komutChr.setProperties(CHR_PROPS_WRITE);
  komutChr.setPermission(SECMODE_NO_ACCESS, SECMODE_OPEN);
  komutChr.setMaxLen(EN_COK_KOMUT + 1);
  komutChr.setWriteCallback(komutYazildi);
  komutChr.begin();

  sonucChr.setProperties(CHR_PROPS_NOTIFY);
  sonucChr.setPermission(SECMODE_OPEN, SECMODE_NO_ACCESS);
  sonucChr.setFixedLen(SONUC_UZ);
  sonucChr.begin();

  durumChr.setProperties(CHR_PROPS_READ);
  durumChr.setPermission(SECMODE_OPEN, SECMODE_NO_ACCESS);
  durumChr.setFixedLen(DURUM_UZ);
  durumChr.begin();

  Bluefruit.ScanResponse.addService(servis);
  Bluefruit.ScanResponse.addName();
  Bluefruit.Advertising.restartOnDisconnect(true);
  Bluefruit.Advertising.setInterval(ARALIK_HIZLI, ARALIK_YAVAS);
  Bluefruit.Advertising.setFastTimeout(HIZLI_SURE_SN);

  olaySayac = kayit.olaySayac;  // önceki açılışta ayrılan aralığın üstünden devam (hiç geri gitmez)
}

bool komutAl(uint8_t* paket, uint16_t& uz, uint16_t& baglanti) {
  if (!komutVar) return false;
  uz = komutUz;
  memcpy(paket, komutPaket, uz);
  baglanti = komutBaglanti;
  komutVar = false;
  return true;
}

void sonucGonder(uint16_t baglanti, uint8_t kod, uint32_t sayac) {
  uint8_t b[SONUC_UZ];
  sonucPaketle(kod, sayac, b);
  sonucChr.write(b, sizeof(b));
  if (baglanti != BLE_CONN_HANDLE_INVALID) sonucChr.notify(baglanti, b, sizeof(b));
}

void durumYaz(const Durum& d) {
  uint8_t b[DURUM_UZ];
  durumPaketle(d, b);
  durumChr.write(b, sizeof(b));
}

void olayYayinla(const OlayDurumu& d) {
  if (olaySayac >= kayit.olaySayac) {
    kayit.olaySayac = olaySayac + OLAY_SAYAC_ADIMI;
    kayitKaydet();
  }
  const uint32_t sayac = olaySayac++;

  Bluefruit.Advertising.stop();
  Bluefruit.Advertising.clearData();
  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  if (kayit.olayAnahtariVar) {
    uint8_t mac[6];
    macAl(mac);
    uint8_t veri[2 + OLAY_PAKET_EN_COK];
    veri[0] = (uint8_t)(BTHOME_UUID & 0xff);
    veri[1] = (uint8_t)(BTHOME_UUID >> 8);
    const size_t uz = olayPaketi(mac, kayit.olayAnahtari, d, sayac, veri + 2);
    Bluefruit.Advertising.addData(BLE_GAP_AD_TYPE_SERVICE_DATA, veri, (uint8_t)(2 + uz));
  }
  // Bağlıyken yayın yok; bağlantı kopunca yeni veriyle yeniden başlar.
  if (!bagli()) Bluefruit.Advertising.start(0);
  sonYayinMs = millis();
}

void isle(const OlayDurumu& d) {
  // 60 sn'de bir sayaç ilerletilip yeniden yayınlanır (kaybolan olaya karşı ve RCU'nun "son görülme" bilgisi).
  if (millis() - sonYayinMs >= KALP_ATISI_MS) olayYayinla(d);
}

}  // namespace ble
