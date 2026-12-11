#include "olay_yayini.h"
#include <string.h>
#include "aes.h"
#include "kilit_protokol.h"

namespace kilit {

size_t olayPaketi(const uint8_t mac[6], const uint8_t anahtar[16], const OlayDurumu& d, uint32_t sayac,
                  uint8_t cikti[OLAY_PAKET_EN_COK]) {
  // BTHome nesneleri kimliğe göre artan sırada olmalı.
  uint8_t nesneler[OLAY_NESNE_UZ + 2 + KART_OLAYI_UZ];
  size_t n = 0;
  nesneler[n++] = 0x01;
  nesneler[n++] = (uint8_t)(d.pilYuzde > 100 ? 100 : d.pilYuzde);
  if (d.kapiBiliniyor) {  // kapı kaynağı ayarsızsa nesne yok: RCU kapıyı "bilinmiyor" sayar
    nesneler[n++] = 0x1A;
    nesneler[n++] = (uint8_t)(d.kapiAcik ? 1 : 0);
  }
  nesneler[n++] = 0x20;
  nesneler[n++] = (uint8_t)(d.surguKilitli ? 0 : 1);
  if (d.kart.no != 0) {
    nesneler[n++] = BTHOME_HAM;
    nesneler[n++] = (uint8_t)KART_OLAYI_UZ;
    nesneler[n++] = (uint8_t)(d.kart.no & 0xff);
    nesneler[n++] = (uint8_t)(d.kart.no >> 8);
    nesneler[n++] = d.kart.kod;
    yaz32(&nesneler[n], d.kart.kartId);
    n += 4;
  }
  uint8_t s[4];
  yaz32(s, sayac);
  uint8_t nonce[13];
  memcpy(nonce, mac, 6);
  nonce[6] = (uint8_t)(BTHOME_UUID & 0xff);
  nonce[7] = (uint8_t)(BTHOME_UUID >> 8);
  nonce[8] = BTHOME_BILGI_SIFRELI;
  memcpy(&nonce[9], s, 4);
  cikti[0] = BTHOME_BILGI_SIFRELI;
  ccmSifrele(anahtar, nonce, sizeof(nonce), nullptr, 0, nesneler, n, cikti + 1, cikti + 1 + n + 4, 4);
  memcpy(cikti + 1 + n, s, 4);
  return 1 + n + 8;
}

uint8_t pilYuzdesi(uint16_t mv) {
  if (mv <= 4000) return 0;
  if (mv >= 6000) return 100;
  return (uint8_t)((mv - 4000) / 20);
}

}  // namespace kilit
