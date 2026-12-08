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
    satir += kart(v["kart"])
    satir += telefon(v["kart"]["telefon"])
    return "\n".join(satir)


def telefon(t: dict) -> list[str]:
    """Bölüm 11: telefon anahtarı kararları."""
    satir = [
        "// ---- Telefon anahtarı ----",
        f"static const char* const TEL_UID = {s(t['uid'])};",
        f"static const char* const TEL_KAYIT = {s(t['kayit'])};",
        f"static const char* const TEL_SINAMA_HEX = {s(t['sinama'])};",
        f"static const char* const TEL_K_ODA = {s(t['oturum_anahtarlari']['oda'])};",
        f"static const char* const TEL_K_LOBI = {s(t['oturum_anahtarlari']['lobi'])};",
        "struct TelefonVektor {",
        "  const char* ad; const char* istek; const char* anahtar; uint8_t sinama_var; uint32_t saat;",
        "  uint32_t min_seri; uint8_t kara_adet; uint32_t kara[2][2]; uint8_t surgu; uint8_t sonuc; uint32_t yeni_min_seri;",
        "};",
        "static const TelefonVektor TELEFON_KARARLARI[] = {",
    ]
    for d in t["kararlar"]:
        assert len(d["kara"]) <= 2
        kara = ", ".join(f"{{{x}u, {y}u}}" for x, y in d["kara"]) or "{0u, 0u}"
        satir.append(f"    {{{s(d['ad'])}, {s(t['istekler'][d['istek']])}, {s(t['kilit_anahtarlari'][d['anahtar']])}, "
                     f"{d['sinama_var']}, {d['saat']}u, {d['min_seri']}u, {len(d['kara'])}, {{{kara}}}, {d['surgu']}, {d['sonuc']}, "
                     f"{d['yeni_min_seri']}u}},")
    satir += ["};", ""]
    return satir


def kart(k: dict) -> list[str]:
    """F1 kart vektörleri: AES çözme, CBC, anahtar türetme, oturum, kart kararları, DESFire okuma transkripti."""
    a, c, o = k["aes_coz"], k["cbc"], k["oturum"]
    satir = [
        "// ---- F1 kart ----",
        f"static const char* const K_OKU = {s(k['k_oku'])};",
        f"static const char* const K_PER = {s(k['k_per'])};",
        f"static const char* const AES_ANAHTAR = {s(a['anahtar'])};",
        f"static const char* const AES_ACIK = {s(a['acik'])};",
        f"static const char* const AES_SIFRELI = {s(a['sifreli'])};",
        f"static const char* const CBC_ANAHTAR = {s(c['anahtar'])};",
        f"static const char* const CBC_IV = {s(c['iv'])};",
        f"static const char* const CBC_ACIK = {s(c['acik'])};",
        f"static const char* const CBC_SIFRELI = {s(c['sifreli'])};",
        "struct TuretmeVektor {",
        "  const char* ana; const char* uid; const char* aid; const char* sistem; const char* anahtar;",
        "};",
        "static const TuretmeVektor TURETME[] = {",
    ]
    satir += [f"    {{{s(t['ana'])}, {s(t['uid'])}, {s(t['aid'])}, {s(t['sistem'])}, {s(t['anahtar'])}}},"
              for t in k["turetme"]]
    satir += [
        "};",
        f"static const char* const OTURUM_ANAHTAR = {s(o['anahtar'])};",
        f"static const char* const OTURUM_RND_A = {s(o['rnd_a'])};",
        f"static const char* const OTURUM_RND_B = {s(o['rnd_b'])};",
        f"static const char* const OTURUM_ENC = {s(o['enc'])};",
        f"static const char* const OTURUM_MAC = {s(o['mac'])};",
        "",
        "struct KartKararVektor {",
        "  const char* ad; const char* kayit; const char* anahtar; const char* uid; uint32_t saat; uint32_t min_seri;",
        "  uint8_t kat; uint8_t kara_adet; uint32_t kara[4][2]; uint8_t dnd; uint8_t surgu; uint8_t sonuc;",
        "  uint32_t yeni_min_seri;",
        "};",
        "static const KartKararVektor KART_KARARLARI[] = {",
    ]
    for d in k["kararlar"]:
        assert len(d["kara"]) <= 4
        kara = ", ".join(f"{{{x}u, {y}u}}" for x, y in d["kara"]) or "{0u, 0u}"
        satir.append(
            f"    {{{s(d['ad'])}, {s(k['kayitlar'][d['kayit']])}, {s(k['kilit_anahtarlari'][d['anahtar']])}, "
            f"{s(d['uid'])}, {d['saat']}u, {d['min_seri']}u, {d['kat']}, {len(d['kara'])}, {{{kara}}}, {d['dnd']}, "
            f"{d['surgu']}, {d['sonuc']}, {d['yeni_min_seri']}u}},")
    ok = k["okuma"]
    satir += [
        "};",
        "",
        "struct ApduAdim { const char* giden; const char* gelen; };",
        f"static const char* const OKUMA_UID = {s(ok['uid'])};",
        f"static const char* const OKUMA_RND_A = {s(ok['rnd_a'])};",
        f"static const char* const OKUMA_KAYIT = {s(ok['kayit'])};",
        "static const ApduAdim OKUMA_ADIMLARI[] = {",
    ]
    satir += [f"    {{{s(x['giden'])}, {s(x['gelen'])}}}," for x in ok["adimlar"]]
    satir += [
        "};",
        "",
        "struct OlayVektor {",
        "  const char* ad; const char* anahtar; const char* mac; uint8_t pil; uint8_t kapi; uint8_t surgu;",
        "  uint32_t sayac; uint16_t no; uint8_t kod; uint32_t kart_id; const char* paket; const char* metin;",
        "};",
        "static const OlayVektor OLAYLAR[] = {",
    ]
    for o in k["olaylar"]:
        no, kod, kid = o["kart"] or (0, 0, 0)
        satir.append(f"    {{{s(o['ad'])}, {s(o['anahtar'])}, {s(o['mac'])}, {o['pil']}, {int(o['kapi'])}, "
                     f"{int(o['surgu'])}, {o['sayac']}u, {no}, {kod}, {kid}u, {s(o['paket'])}, "
                     f"{s(o['metin'] or '')}}},")
    satir += ["};", ""]
    return satir


icerik = uret()
eski = None
if os.path.exists(HEDEF):
    with open(HEDEF, encoding="utf-8") as f:
        eski = f.read()
if eski != icerik:  # değişmediyse dokunma (gereksiz yeniden derleme olmasın)
    os.makedirs(os.path.dirname(HEDEF), exist_ok=True)
    with open(HEDEF, "w", encoding="utf-8", newline="\n") as f:
        f.write(icerik)
