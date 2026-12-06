"""docs/test-vektorleri.json dosyasını üretir. Çalıştır: python araclar/vektor_uret.py"""
import json
from pathlib import Path

import kilit_protokol as p

# RFC 4493 bölüm 4 (AES-128-CMAC)
RFC_ANAHTAR = "2b7e151628aed2a6abf7158809cf4f3c"
RFC = [
    ("", "bb1d6929e95937287fa37d129b756746"),
    ("6bc1bee22e409f96e93d7e117393172a", "070a16b46b4d4144f79bdd9dd04a287c"),
    ("6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e5130c81c46a35ce411",
     "dfa66747de9ae63030ca32611497c827"),
    ("6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e5130c81c46a35ce411e5fbc1191a0a52ef"
     "f69f2445df4f9b17ad2b417be66c3710", "51f0bebf7e3b9d92fc49741779363cfe"),
]
ANAHTAR = bytes.fromhex("000102030405060708090a0b0c0d0e0f")
BASKA = bytes.fromhex("f0e0d0c0b0a090807060504030201000")
ZAMAN = 1796000000          # 2026 Kasım sonu


def main() -> None:
    for m, beklenen in RFC:
        assert p.cmac(bytes.fromhex(RFC_ANAHTAR), bytes.fromhex(m)).hex() == beklenen, "RFC 4493 tutmadı"
    komutlar = []
    for ad, islem, sayac, zaman, gec, veri in (
        ("ac", p.ISLEM_AC, 1, ZAMAN, 30, b""),
        ("ac_buyuk_sayac", p.ISLEM_AC, 4000000000, ZAMAN + 5, 30, b""),
        ("dnd_ac", p.ISLEM_DND, 2, ZAMAN + 10, 30, b"\x01"),
        ("dnd_kapat", p.ISLEM_DND, 3, ZAMAN + 20, 30, b"\x00"),
    ):
        komutlar.append({"ad": ad, "anahtar": ANAHTAR.hex(), "islem": islem, "sayac": sayac, "zaman": zaman,
                         "gecerlilik": gec, "veri": veri.hex(),
                         "paket": p.paketle(ANAHTAR, islem, sayac, zaman, gec, veri).hex()})
    ac = p.paketle(ANAHTAR, p.ISLEM_AC, 10, ZAMAN)
    bozuk_mac = ac[:-1] + bytes([ac[-1] ^ 1])
    yanlis_surum = bytes([2]) + ac[1:]
    bilinmeyen_islem = p.paketle(ANAHTAR, 7, 11, ZAMAN)
    durumlar = [
        ("ilk_komut_saat_ayarlanir", ac, 0, 0),
        ("saat_geride_ileri_alinir", ac, 5, ZAMAN - 3600),
        ("saat_pencere_icinde", ac, 5, ZAMAN + 30),
        ("sure_doldu", ac, 5, ZAMAN + 31),
        ("tekrar_esit", ac, 10, ZAMAN),
        ("tekrar_kucuk", ac, 11, ZAMAN),
        ("baska_anahtar", p.paketle(BASKA, p.ISLEM_AC, 10, ZAMAN), 0, ZAMAN),
        ("bozuk_mac", bozuk_mac, 0, ZAMAN),
        ("kisa", ac[:10], 0, ZAMAN),
        ("uzun", ac + b"\x00", 0, ZAMAN),
        ("yanlis_surum", yanlis_surum, 0, ZAMAN),
        ("bilinmeyen_islem", bilinmeyen_islem, 0, ZAMAN),
    ]
    dogrulama = []
    for ad, paket, son, saat in durumlar:
        kod, yeni_sayac, yeni_saat = p.dogrula(ANAHTAR, paket, son, saat)
        dogrulama.append({"ad": ad, "paket": paket.hex(), "son_sayac": son, "kilit_saati": saat,
                          "sonuc": kod, "yeni_sayac": yeni_sayac, "yeni_saat": yeni_saat})
    beklenen = {d["ad"]: d["sonuc"] for d in dogrulama}
    assert beklenen == {"ilk_komut_saat_ayarlanir": 0, "saat_geride_ileri_alinir": 0, "saat_pencere_icinde": 0,
                        "sure_doldu": 3, "tekrar_esit": 2, "tekrar_kucuk": 2, "baska_anahtar": 1, "bozuk_mac": 1,
                        "kisa": 4, "uzun": 4, "yanlis_surum": 4, "bilinmeyen_islem": 4}, beklenen
    sonuclar = [{"kod": k, "sayac": s, "paket": p.sonuc_paketle(k, s).hex(), "metin": p.sonuc_metni(k, s)}
                for k, s in ((0, 1), (2, 10), (9, 4000000000))]
    cikti = {"aciklama": "StayOn kilit protokolü test vektörleri (docs/Protokol.md). araclar/vektor_uret.py üretir.",
             "surum": p.SURUM, "rfc4493": {"anahtar": RFC_ANAHTAR, "ornekler": [{"mesaj": m, "cmac": c} for m, c in RFC]},
             "komutlar": komutlar, "dogrulama": dogrulama, "sonuclar": sonuclar}
    yol = Path(__file__).resolve().parent.parent / "docs" / "test-vektorleri.json"
    yol.write_text(json.dumps(cikti, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print("Yazıldı:", yol)


if __name__ == "__main__":
    main()
