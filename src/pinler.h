#pragma once
// Ana kart pin tablosu (stayon-rcu/docs/Kilit-Modulu-Prototip-Taslagi.md, "Ana kart bağlantıları ve pin tablosu").
//
// nrf52840_dk_adafruit (pca10056) varyantında Arduino pin numarası = port × 32 + pin (P0.xx → xx, P1.xx → 32 + xx),
// bu yüzden tablo doğrudan yazılır. XIAO nRF52840'ta eşleme farklıdır: parçalar gelince aşağıya XIAO bölümü eklenir.
//
// DK üzerinde dikkat (masa denemesi): P0.11/P0.12 (motor IN1/IN2) DK'nın Düğme 1/2'sine, P0.24/P0.25 Düğme 3/4'e,
// P0.13–P0.16 (okuyucu SPI, F1) DK'nın LED1–4'üne bağlıdır. Düğmelere basmayın; F1'de okuyucu bağlanırken
// DK LED'lerinin köprüleri (SB) kesilir ya da SPI başka pinlere alınır.
#include <stdint.h>

#define KILIT_PIN(port, pin) ((port) * 32 + (pin))

namespace pin {

// Pil gerilimi: R3/R4 = 10 MΩ / 4,7 MΩ bölücü, P0.02 = AIN0
constexpr uint8_t PIL = KILIT_PIN(0, 2);
constexpr uint32_t PIL_BOLUCU_UST_KOHM = 10000;
constexpr uint32_t PIL_BOLUCU_ALT_KOHM = 4700;

// U2 CLRC663 kart okuyucu (F1; F0'da kullanılmaz, yalnız kapalı tutulur)
constexpr uint8_t OKUYUCU_SCK = KILIT_PIN(0, 13);
constexpr uint8_t OKUYUCU_MOSI = KILIT_PIN(0, 14);
constexpr uint8_t OKUYUCU_MISO = KILIT_PIN(0, 15);
constexpr uint8_t OKUYUCU_NSS = KILIT_PIN(0, 16);
constexpr uint8_t OKUYUCU_IRQ = KILIT_PIN(0, 17);
constexpr uint8_t OKUYUCU_PDOWN = KILIT_PIN(0, 20);

// U5 ATECC608B (F1+; F0'da anahtar InternalFileSystem'de)
constexpr uint8_t I2C_SDA = KILIT_PIN(0, 26);
constexpr uint8_t I2C_SCL = KILIT_PIN(0, 27);

// U3 DRV8837 motor sürücü
constexpr uint8_t MOTOR_IN1 = KILIT_PIN(0, 11);  // açma yönü
constexpr uint8_t MOTOR_IN2 = KILIT_PIN(0, 12);  // kapama yönü
constexpr uint8_t MOTOR_NSLEEP = KILIT_PIN(1, 6);  // motor dururken düşük (sürücü uykuda)

// J3 anahtarlar (seri 10 kΩ + U6 ESD; iç çekme, kesmeyle uyandırır). Kontak kapalı = düşük.
constexpr uint8_t KOL = KILIT_PIN(1, 1);
constexpr uint8_t DIL = KILIT_PIN(1, 2);          // kapı kapandı / kilitlendi
constexpr uint8_t SURGU = KILIT_PIN(1, 3);        // gizlilik sürgüsü
constexpr uint8_t MEKANIK_ANAHTAR = KILIT_PIN(1, 4);  // acil açılış
constexpr uint8_t KURCALAMA = KILIT_PIN(1, 5);
// J6 kapı (3 pin: 3V3, KAPI, GND; seri 10 kΩ + ESD). Tetik dili anahtarı KAPI–GND arasına; açık-drenaj hall
// sensörü 3V3 ile beslenir, çıkışı KAPI'ya. İkisi de iç çekmeyle okunur; hangisinin takılı olduğu kalıcı ayardadır
// (konsol "kapi"). Mıknatıs / tetik basılıyken giriş düşük = etkin.
constexpr uint8_t KAPI = KILIT_PIN(1, 7);

// J4 gösterge
constexpr uint8_t LED_KIRMIZI = KILIT_PIN(0, 22);
constexpr uint8_t LED_YESIL = KILIT_PIN(0, 23);
constexpr uint8_t LED_SARI = KILIT_PIN(0, 24);
constexpr uint8_t BUZZER = KILIT_PIN(0, 25);  // Q1 üzerinden, PWM

// P0.06 UART TX (TP5) hata ayıklama: F0'da konsol USB'den (Serial); üretimde kapalı.
constexpr uint8_t UART_TX = KILIT_PIN(0, 6);

}  // namespace pin

// Anahtar girişlerinin "etkin" (kontak kapalı) anlamı. Deneme kilidi gelince her biri doğrulanmalı:
// bazı kilitlerde sürgü anahtarı NC'dir. Ters ise ilgili değeri HIGH yapın.
#ifndef KILIT_ANAHTAR_ETKIN
#define KILIT_ANAHTAR_ETKIN LOW
#endif
