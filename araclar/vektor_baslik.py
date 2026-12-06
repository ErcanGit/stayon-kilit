"""docs/test-vektorleri.json → test/test_protokol/vektorler.h (C++ birim testleri için).

PlatformIO `native` ortamında her derlemeden önce kendiliğinden çalışır (platformio.ini: extra_scripts), böylece
testler her zaman JSON'daki güncel vektörleri kullanır. Elle: python araclar/vektor_baslik.py
"""
import json
import os

try:  # PlatformIO (SCons) içinden
    Import("env")  # noqa: F821
    KOK = env["PROJECT_DIR"]  # noqa: F821
except NameError:
    KOK = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

KAYNAK = os.path.join(KOK, "docs", "test-vektorleri.json")
HEDEF = os.path.join(KOK, "test", "test_protokol", "vektorler.h")


def s(m: str) -> str:
    return '"' + m + '"'


def uret() -> str:
    with open(KAYNAK, encoding="utf-8") as f:
        v = json.load(f)
    satir = [
        "// OTOMATİK ÜRETİLDİ: araclar/vektor_baslik.py, kaynak docs/test-vektorleri.json. Elle düzenlemeyin.",
        "#pragma once",
        "#include <stdint.h>",
        "",
        f"static const int VEKTOR_SURUM = {v['surum']};",
        "",
        "struct RfcOrnek { const char* mesaj; const char* cmac; };",
        f"static const char* const RFC_ANAHTAR = {s(v['rfc4493']['anahtar'])};",
        "static const RfcOrnek RFC_ORNEKLER[] = {",
    ]
    satir += [f"    {{{s(o['mesaj'])}, {s(o['cmac'])}}}," for o in v["rfc4493"]["ornekler"]]
    satir += [
        "};",
        "",
        "struct KomutVektor {",
        "  const char* ad; const char* anahtar; uint8_t islem; uint32_t sayac; uint32_t zaman; uint16_t gecerlilik;",
        "  const char* veri; const char* paket;",
        "};",
        "static const KomutVektor KOMUTLAR[] = {",
    ]
    satir += [
        f"    {{{s(k['ad'])}, {s(k['anahtar'])}, {k['islem']}, {k['sayac']}u, {k['zaman']}u, {k['gecerlilik']}, "
        f"{s(k['veri'])}, {s(k['paket'])}}},"
        for k in v["komutlar"]
    ]
    # Doğrulama vektörleri vektor_uret.py'deki ANAHTAR ile denetlenir; JSON'da ayrıca yazmadığı için komutların
    # anahtarı kullanılır (aynı değer).
    satir += [
        "};",
        "",
        f"static const char* const DOGRULAMA_ANAHTAR = {s(v['komutlar'][0]['anahtar'])};",
        "struct DogrulamaVektor {",
        "  const char* ad; const char* paket; uint32_t son_sayac; uint32_t kilit_saati;",
        "  uint8_t sonuc; uint32_t yeni_sayac; uint32_t yeni_saat;",
        "};",
        "static const DogrulamaVektor DOGRULAMA[] = {",
    ]
    satir += [
        f"    {{{s(d['ad'])}, {s(d['paket'])}, {d['son_sayac']}u, {d['kilit_saati']}u, {d['sonuc']}, "
        f"{d['yeni_sayac']}u, {d['yeni_saat']}u}},"
        for d in v["dogrulama"]
    ]
    satir += [
        "};",
        "",
        "struct SonucVektor { uint8_t kod; uint32_t sayac; const char* paket; const char* metin; };",
        "static const SonucVektor SONUCLAR[] = {",
    ]
    satir += [f"    {{{r['kod']}, {r['sayac']}u, {s(r['paket'])}, {s(r['metin'])}}}," for r in v["sonuclar"]]
    satir += ["};", ""]
    return "\n".join(satir)


icerik = uret()
eski = None
if os.path.exists(HEDEF):
    with open(HEDEF, encoding="utf-8") as f:
        eski = f.read()
if eski != icerik:  # değişmediyse dokunma (gereksiz yeniden derleme olmasın)
    os.makedirs(os.path.dirname(HEDEF), exist_ok=True)
    with open(HEDEF, "w", encoding="utf-8", newline="\n") as f:
        f.write(icerik)
