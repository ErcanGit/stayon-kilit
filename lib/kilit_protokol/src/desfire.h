#pragma once
// DESFire EV2/EV3 okuyucu — kilidin ihtiyacı kadarı (docs/Protokol.md bölüm 7). Referans: araclar/desfire.py.
// Okuyucu çipten (PN532) bağımsızdır: APDU'lar `Aktar` geri çağrısıyla gider; testlerde kayıtlı transkript
// (docs/test-vektorleri.json kart.okuma) aynı yoldan oynatılır. Gerçek kartla henüz denenmedi.
#include <stddef.h>
#include <stdint.h>

namespace kilit {
namespace desfire {

constexpr uint8_t AID[3] = {0x53, 0x54, 0x4B};
constexpr uint8_t DOSYA_NO = 1;
constexpr size_t DOSYA_UZ = 64;
constexpr uint8_t ANAHTAR_OKUMA = 1;
constexpr size_t EN_COK_APDU = 64;
constexpr size_t EN_COK_YANIT = 96;  // 64 bayt veri + dolgu 16 + MAC 8 + durum 2 = 90

// apdu → yanit; yanıt uzunluğu, iletişim hatasında 0.
typedef size_t (*Aktar)(void* baglam, const uint8_t* apdu, size_t uz, uint8_t* yanit, size_t kapasite);
// n bayt rastgele (kilitte nRF52 donanım RNG'si).
typedef void (*Rastgele)(void* baglam, uint8_t* cikti, size_t n);

// AN10922 AES-128: CMAC(ana, 01 | uid(7) | aid(3) | sistem). sistemUz ≤ 21.
void turet(const uint8_t ana[16], const uint8_t uid[7], const uint8_t aid[3], const uint8_t* sistem,
           size_t sistemUz, uint8_t cikti[16]);
// StayOn: aid = AID, sistem = "StayOn".
void kartAnahtari(const uint8_t ana[16], const uint8_t uid[7], uint8_t cikti[16]);

// AuthenticateEV2First oturum anahtarları.
void oturumAnahtarlari(const uint8_t anahtar[16], const uint8_t rndA[16], const uint8_t rndB[16],
                       uint8_t enc[16], uint8_t mac[16]);

// Kilidin okuması: uygulamayı seç, okuma anahtarıyla (kartın UID'sine türetilmiş) doğrula, 64 baytlık
// kaydı CommMode.Full ile oku. Her adımda yanıt MAC'i denetlenir; herhangi bir hata false.
bool kartOku(Aktar aktar, void* aktarBaglam, Rastgele rastgele, void* rastgeleBaglam, const uint8_t okumaAnahtari[16],
             uint8_t kayit[DOSYA_UZ]);

}  // namespace desfire
}  // namespace kilit
