#include "olay_yayini.h"
#include <string.h>
#include "aes.h"
#include "kilit_protokol.h"

namespace kilit {

size_t olayPaketi(const uint8_t mac[6], const uint8_t anahtar[16], const OlayDurumu& d, uint32_t sayac,
                  uint8_t cikti[OLAY_PAKET_UZ]) {
  // BTHome nesneleri kimliğe göre artan sırada olmalı.
  const uint8_t nesneler[OLAY_NESNE_UZ] = {
      0x01, (uint8_t)(d.pilYuzde > 100 ? 100 : d.pilYuzde),
      0x1A, (uint8_t)(d.kapiAcik ? 1 : 0),
      0x20, (uint8_t)(d.surguKilitli ? 0 : 1),
  };
  uint8_t s[4];
  yaz32(s, sayac);
  uint8_t nonce[13];
  memcpy(nonce, mac, 6);
  nonce[6] = (uint8_t)(BTHOME_UUID & 0xff);
  nonce[7] = (uint8_t)(BTHOME_UUID >> 8);
  nonce[8] = BTHOME_BILGI_SIFRELI;
  memcpy(&nonce[9], s, 4);
  cikti[0] = BTHOME_BILGI_SIFRELI;
  ccmSifrele(anahtar, nonce, sizeof(nonce), nullptr, 0, nesneler, OLAY_NESNE_UZ, cikti + 1,
             cikti + 1 + OLAY_NESNE_UZ + 4, 4);
  memcpy(cikti + 1 + OLAY_NESNE_UZ, s, 4);
  return OLAY_PAKET_UZ;
}

uint8_t pilYuzdesi(uint16_t mv) {
  if (mv <= 4000) return 0;
  if (mv >= 6000) return 100;
  return (uint8_t)((mv - 4000) / 20);
}

}  // namespace kilit
