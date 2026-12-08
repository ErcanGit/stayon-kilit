"""docs/test-vektorleri.json dosyasını üretir. Çalıştır: python araclar/vektor_uret.py"""
import json
import os
from pathlib import Path

import desfire as d
import kart_protokol as kp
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


# ---- F1: kart -----------------------------------------------------------------------------------------------------
UID = bytes.fromhex("04a1b2c3d4e580")
K_OKU = bytes.fromhex("6b6f6b756d612d616e61687461722d31")
K_YAZ = bytes.fromhex("7961796d612d616e61687461722d2d32")
K_PER = bytes.fromhex("706572736f6e656c2d616e6168746172")
LOBI = BASKA


def _sabit(*parcalar: bytes):
    """Okuyucu ve sanal kart için sırayla verilen 'rastgele' değerler (transkript sabit olsun)."""
    kuyruk = list(parcalar)

    def ver(n: int) -> bytes:
        v = kuyruk.pop(0)
        assert len(v) == n
        return v
    return ver


def telefon_vektorleri() -> dict:
    """Bölüm 11: sanal UID'li misafir kaydı, sınama-yanıt. Kilit aynı kararları vermeli."""
    uid = bytes([kp.TEL_UID_ON_EK, 1, 2, 3, 4, 5, 6])
    kayit = kp.misafir_paketle(uid, 77, ZAMAN, ZAMAN + 86400, 5, [ANAHTAR, LOBI])
    personel = kp.personel_paketle(uid, kp.TUR_PERSONEL, 30, ZAMAN, ZAMAN + 86400, 0b110, K_PER)
    sinama = bytes.fromhex("5a0f1e2d3c4b69788796a5b4c3d2e1f0")
    baska_sinama = bytes.fromhex("00" * 15 + "01")
    k_oda, k_lobi = kp.telefon_oturum_anahtari(ANAHTAR, uid, kayit), kp.telefon_oturum_anahtari(LOBI, uid, kayit)
    istekler = {
        "oda": kp.telefon_istegi(kayit, uid, k_oda, sinama),
        "lobi": kp.telefon_istegi(kayit, uid, k_lobi, sinama),
        "baska_sinama": kp.telefon_istegi(kayit, uid, k_oda, baska_sinama),
        "personel": kp.telefon_istegi(personel, uid, kp.telefon_oturum_anahtari(K_PER, uid, personel), sinama),
    }
    istekler["kisa"] = istekler["oda"][:-1]
    bozuk = bytearray(istekler["oda"])
    bozuk[64] ^= 1                       # UID değişti: oturum anahtarı ve kayıt MAC'i tutmaz
    istekler["uid_bozuk"] = bytes(bozuk)
    anahtarlar = {"oda": ANAHTAR, "lobi": LOBI, "baska": bytes(16)}
    S = ZAMAN + 60
    durumlar = [  # ad, istek, kilit anahtarı, sınama var mı, saat, min_seri, kara[, sürgü]
        ("oda", "oda", "oda", 1, S, 0, []),
        ("lobi", "lobi", "lobi", 1, S, 99, []),
        ("lobi_yaniti_odada", "lobi", "oda", 1, S, 0, []),
        ("baska_kapi", "oda", "baska", 1, S, 0, []),
        ("sinama_yok", "oda", "oda", 0, S, 0, []),
        ("baska_sinama", "baska_sinama", "oda", 1, S, 0, []),
        ("personel_kaydi", "personel", "oda", 1, S, 0, []),
        ("kisa", "kisa", "oda", 1, S, 0, []),
        ("uid_bozuk", "uid_bozuk", "oda", 1, S, 0, []),
        ("suresi_doldu", "oda", "oda", 1, ZAMAN + 86400, 0, []),
        ("iptal", "oda", "oda", 1, S, 6, []),
        ("kara", "oda", "oda", 1, S, 0, [(77, ZAMAN + 99)]),
        ("surgulu", "oda", "oda", 1, S, 2, [], 1),            # seri ilerlemez
    ]
    kararlar = []
    for ad, istek, anahtar, sinama_var, saat, min_seri, kara, *ek in durumlar:
        surgu = ek[0] if ek else 0
        du = kp.KartDurumu(min_seri=min_seri, kara=list(kara))
        kod, yeni = kp.telefon_karar(istekler[istek], sinama if sinama_var else None, anahtarlar[anahtar], K_PER,
                                     saat, du, False, bool(surgu))
        kararlar.append({"ad": ad, "istek": istek, "anahtar": anahtar, "sinama_var": sinama_var, "saat": saat,
                         "min_seri": min_seri, "kara": [list(g) for g in kara], "surgu": surgu, "sonuc": kod,
                         "yeni_min_seri": yeni})
    beklenen = {k["ad"]: k["sonuc"] for k in kararlar}
    assert beklenen == {"oda": 0, "lobi": 0, "lobi_yaniti_odada": 12, "baska_kapi": 12, "sinama_yok": 20,
                        "baska_sinama": 12, "personel_kaydi": 12, "kisa": 11, "uid_bozuk": 12,
                        "suresi_doldu": 14, "iptal": 15, "kara": 16, "surgulu": 6}, beklenen
    return {"uid": uid.hex(), "kayit": kayit.hex(), "sinama": sinama.hex(),
            "oturum_anahtarlari": {"oda": k_oda.hex(), "lobi": k_lobi.hex()},
            "istekler": {k: v.hex() for k, v in istekler.items()},
            "kilit_anahtarlari": {k: v.hex() for k, v in anahtarlar.items()}, "kararlar": kararlar}


def kart_vektorleri() -> dict:
    # FIPS-197 C.1 (AES-128 çözme) ve NIST SP 800-38A F.2.1 (CBC)
    fips = {"anahtar": "000102030405060708090a0b0c0d0e0f", "acik": "00112233445566778899aabbccddeeff",
            "sifreli": "69c4e0d86a7b0430d8cdb78070b4c55a"}
    assert d._ecb(bytes.fromhex(fips["anahtar"]), bytes.fromhex(fips["acik"])).hex() == fips["sifreli"]
    cbc = {"anahtar": RFC_ANAHTAR, "iv": "000102030405060708090a0b0c0d0e0f",
           "acik": RFC[3][0], "sifreli": "7649abac8119b246cee98e9b12e9197d5086cb9b507219ee95db113a917678b2"
                                         "73bed6b8e3c1743b7116e69e222295163ff1caa1681fac09120eca307586e1a7"}
    assert d.cbc_sifrele(bytes.fromhex(cbc["anahtar"]), bytes.fromhex(cbc["iv"]),
                         bytes.fromhex(cbc["acik"])).hex() == cbc["sifreli"]
    turetme = [
        {"ana": "00112233445566778899aabbccddeeff", "uid": "04782e21801d80", "aid": "3042f5",
         "sistem": b"NXP Abu".hex(), "anahtar": "a8dd63a3b89d54b37ca802473fda9175"},
        {"ana": K_OKU.hex(), "uid": UID.hex(), "aid": d.AID.hex(), "sistem": d.SISTEM_KIMLIGI.hex(),
         "anahtar": d.turet(K_OKU, UID).hex()},
    ]
    assert d.turet(*(bytes.fromhex(turetme[0][a]) for a in ("ana", "uid", "aid", "sistem"))).hex() == turetme[0]["anahtar"]
    rnd_a, rnd_b = bytes.fromhex("b04d0787c93ee0cc8cacc8e86f16c6fe"), bytes.fromhex("fa659ad0dca738dd65dc7dc38612ad81")
    enc, mac = d.oturum_anahtarlari(bytes(16), rnd_a, rnd_b)
    oturum = {"anahtar": "00" * 16, "rnd_a": rnd_a.hex(), "rnd_b": rnd_b.hex(), "enc": enc.hex(), "mac": mac.hex()}
    assert enc.hex() == "63dc07286289a7a6c0334ca31c314a04" and mac.hex() == "774f26743ece6af5033b6ae8522946f6"

    misafir = kp.misafir_paketle(UID, 7, ZAMAN, ZAMAN + 86400, 5, [ANAHTAR, LOBI])
    personel = kp.personel_paketle(UID, kp.TUR_PERSONEL, 30, ZAMAN, ZAMAN + 86400, 0b110, K_PER)
    ana = kp.personel_paketle(UID, kp.TUR_ANA, 31, ZAMAN, ZAMAN + 86400, 0b100, K_PER)
    kayitlar = {"misafir": misafir, "personel": personel, "ana": ana}
    seri_bozuk = bytearray(misafir)
    seri_bozuk[16] ^= 1
    dolgu_bozuk = bytearray(misafir)
    dolgu_bozuk[63] = 1
    kayitlar["misafir_seri_bozuk"] = bytes(seri_bozuk)
    kayitlar["misafir_dolgu_bozuk"] = bytes(dolgu_bozuk)
    anahtarlar = {"oda": ANAHTAR, "lobi": LOBI, "baska": bytes(16)}
    S = ZAMAN + 60
    durumlar = [  # ad, kayıt, kilit anahtarı, uid, saat, min_seri, kat, kara, dnd[, sürgü]
        ("misafir_oda", "misafir", "oda", UID, S, 0, 0, [], 0),
        ("misafir_oda_esit_seri", "misafir", "oda", UID, S, 5, 0, [], 0),
        ("misafir_iptal", "misafir", "oda", UID, S, 6, 0, [], 0),
        ("misafir_lobi_seri_yok", "misafir", "lobi", UID, S, 99, 0, [], 0),
        ("misafir_baska_kapi", "misafir", "baska", UID, S, 0, 0, [], 0),
        ("misafir_baska_uid", "misafir", "oda", bytes(7), S, 0, 0, [], 0),
        ("misafir_erken", "misafir", "oda", UID, ZAMAN - 1, 0, 0, [], 0),
        ("misafir_suresi_doldu", "misafir", "oda", UID, ZAMAN + 86400, 0, 0, [], 0),
        ("misafir_saat_yok", "misafir", "oda", UID, 0, 0, 0, [], 0),
        ("misafir_kara", "misafir", "oda", UID, S, 0, 0, [(3, 1), (7, ZAMAN + 99)], 0),
        ("misafir_dnd", "misafir", "oda", UID, S, 0, 0, [], 1),
        ("misafir_seri_bozuk", "misafir_seri_bozuk", "oda", UID, S, 0, 0, [], 0),
        ("misafir_dolgu_bozuk", "misafir_dolgu_bozuk", "oda", UID, S, 0, 0, [], 0),
        ("personel_kat", "personel", "oda", UID, S, 10, 1, [], 0),
        ("personel_yanlis_kat", "personel", "oda", UID, S, 0, 0, [], 0),
        ("personel_dnd", "personel", "oda", UID, S, 0, 2, [], 1),
        ("ana_dnd", "ana", "oda", UID, S, 0, 2, [], 1),
        ("ana_yanlis_kat", "ana", "oda", UID, S, 0, 1, [], 0),
        ("personel_kara", "personel", "oda", UID, S, 0, 1, [(30, ZAMAN)], 0),
        ("misafir_surgulu", "misafir", "oda", UID, S, 2, 0, [], 0, 1),          # seri ilerlemez
        ("misafir_iptal_surgulu", "misafir", "oda", UID, S, 6, 0, [], 0, 1),    # sürgü en son bakılır
        ("personel_surgulu", "personel", "oda", UID, S, 0, 2, [], 0, 1),
        ("personel_dnd_surgulu", "personel", "oda", UID, S, 0, 2, [], 1, 1),
        ("ana_surgulu", "ana", "oda", UID, S, 0, 2, [], 0, 1),                  # ana kart açar, ayrı kodla bildirir
        ("ana_dnd_surgulu", "ana", "oda", UID, S, 0, 2, [], 1, 1),
        ("ana_yanlis_kat_surgulu", "ana", "oda", UID, S, 0, 1, [], 0, 1),
    ]
    kararlar = []
    for ad, kayit, anahtar, uid, saat, min_seri, kat, kara, dnd, *ek in durumlar:
        surgu = ek[0] if ek else 0
        du = kp.KartDurumu(min_seri=min_seri, kat=kat, kara=list(kara))
        kod, yeni = kp.karar(uid, kayitlar[kayit], anahtarlar[anahtar], K_PER, saat, du, bool(dnd),
                             bool(surgu))
        kararlar.append({"ad": ad, "kayit": kayit, "anahtar": anahtar, "uid": uid.hex(), "saat": saat,
                         "min_seri": min_seri, "kat": kat, "kara": [list(g) for g in kara], "dnd": dnd,
                         "surgu": surgu,
                         "sonuc": kod, "yeni_min_seri": yeni})
    beklenen = {k["ad"]: k["sonuc"] for k in kararlar}
    assert beklenen == {
        "misafir_oda": 0, "misafir_oda_esit_seri": 0, "misafir_iptal": 15, "misafir_lobi_seri_yok": 0,
        "misafir_baska_kapi": 12, "misafir_baska_uid": 12, "misafir_erken": 13, "misafir_suresi_doldu": 14,
        "misafir_saat_yok": 19, "misafir_kara": 16, "misafir_dnd": 0, "misafir_seri_bozuk": 12,
        "misafir_dolgu_bozuk": 11, "personel_kat": 0, "personel_yanlis_kat": 17, "personel_dnd": 18, "ana_dnd": 0,
        "ana_yanlis_kat": 17, "personel_kara": 16, "misafir_surgulu": 6, "misafir_iptal_surgulu": 15,
        "personel_surgulu": 6, "personel_dnd_surgulu": 18, "ana_surgulu": 7, "ana_dnd_surgulu": 7,
        "ana_yanlis_kat_surgulu": 17}, beklenen

    # DESFire transkripti: kilidin okuması (sabit RndA, RndB, TI). Kilit testleri aynı APDU'ları göndermeli.
    kart = d.SanalKart(UID, rastgele=os.urandom)
    d.kart_yaz(d.Okuyucu(kart), d.turet(K_YAZ, UID), d.turet(K_OKU, UID), misafir)
    rnd_a2, rnd_b2, ti = bytes.fromhex("0f1e2d3c4b5a69788796a5b4c3d2e1f0"), bytes.fromhex(
        "8899aabbccddeeff0011223344556677"), bytes.fromhex("c0ffee01")
    kart.rastgele = _sabit(rnd_b2, ti)
    kayitci = d.Kayitci(kart)
    okunan = d.kart_oku(d.Okuyucu(kayitci, rastgele=_sabit(rnd_a2)), d.turet(K_OKU, UID))
    assert okunan == misafir
    okuma = {"uid": UID.hex(), "rnd_a": rnd_a2.hex(), "kayit": misafir.hex(),
             "adimlar": [{"giden": a.hex(), "gelen": y.hex()} for a, y in kayitci.adimlar]}
    # Kart olayı (olay yayınında 0x54): kartsız paket eski biçimin aynısı
    olay_anahtari, mac = bytes.fromhex("00112233445566778899aabbccddeeff"), bytes.fromhex("c0ffee123456")
    olaylar = []
    for ad, pil, kapi, surgu, sayac, kart in (
            ("kartsiz", 85, True, True, 7, None), ("acildi", 85, False, False, 8, (1, 0, 305419896)),
            ("kara_liste", 40, False, True, 9, (65535, kp.KART_KARA, 2147483647)),
            ("okunamadi", 0, True, False, 10, (2, kp.KART_OKUNAMADI, 0))):
        olaylar.append({"ad": ad, "anahtar": olay_anahtari.hex(), "mac": mac.hex(), "pil": pil, "kapi": kapi,
                        "surgu": surgu, "sayac": sayac, "kart": list(kart) if kart else None,
                        "paket": kp.olay_paketi(mac, olay_anahtari, pil, kapi, surgu, sayac, kart).hex(),
                        "metin": kp.kart_olayi_metni(*kart) if kart else None})
    assert olaylar[0]["paket"] == "411369d55988e307000000004d5cbd"
    return {"k_oku": K_OKU.hex(), "k_yaz": K_YAZ.hex(), "k_per": K_PER.hex(), "aes_coz": fips, "cbc": cbc,
            "telefon": telefon_vektorleri(),
            "turetme": turetme, "oturum": oturum, "kayitlar": {k: v.hex() for k, v in kayitlar.items()},
            "kilit_anahtarlari": {k: v.hex() for k, v in anahtarlar.items()}, "kararlar": kararlar,
            "okuma": okuma, "olaylar": olaylar}


def main() -> None:
    for m, beklenen in RFC:
        assert p.cmac(bytes.fromhex(RFC_ANAHTAR), bytes.fromhex(m)).hex() == beklenen, "RFC 4493 tutmadı"
    komutlar = []
    for ad, islem, sayac, zaman, gec, veri in (
        ("ac", p.ISLEM_AC, 1, ZAMAN, 30, b""),
        ("ac_buyuk_sayac", p.ISLEM_AC, 4000000000, ZAMAN + 5, 30, b""),
        ("dnd_ac", p.ISLEM_DND, 2, ZAMAN + 10, 30, b"\x01"),
        ("dnd_kapat", p.ISLEM_DND, 3, ZAMAN + 20, 30, b"\x00"),
        ("seri", p.ISLEM_SERI, 4, ZAMAN + 30, 30, kp.seri_verisi(12)),
        ("kara_ekle", p.ISLEM_KARA_EKLE, 5, ZAMAN + 40, 30, kp.kara_verisi([(7, ZAMAN + 86400), (9, ZAMAN + 3600)])),
        ("kara_temizle", p.ISLEM_KARA_TEMIZLE, 6, ZAMAN + 50, 30, b""),
        ("kat", p.ISLEM_KAT, 7, ZAMAN + 60, 30, b"\x03"),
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
        ("ac_veri_var", p.paketle(ANAHTAR, p.ISLEM_AC, 12, ZAMAN, 30, b"\x00"), 0, ZAMAN),
        ("dnd_deger_2", p.paketle(ANAHTAR, p.ISLEM_DND, 13, ZAMAN, 30, b"\x02"), 0, ZAMAN),
        ("seri_kisa", p.paketle(ANAHTAR, p.ISLEM_SERI, 14, ZAMAN, 30, b"\x01"), 0, ZAMAN),
        ("kara_ekle_bos", p.paketle(ANAHTAR, p.ISLEM_KARA_EKLE, 15, ZAMAN, 30, b""), 0, ZAMAN),
        ("kara_ekle_eksik", p.paketle(ANAHTAR, p.ISLEM_KARA_EKLE, 16, ZAMAN, 30, bytes(12)), 0, ZAMAN),
        ("kara_ekle_dolu", p.paketle(ANAHTAR, p.ISLEM_KARA_EKLE, 17, ZAMAN, 30, bytes(64)), 0, ZAMAN),
        ("kat_64", p.paketle(ANAHTAR, p.ISLEM_KAT, 18, ZAMAN, 30, b"\x40"), 0, ZAMAN),
        ("kat_63", p.paketle(ANAHTAR, p.ISLEM_KAT, 19, ZAMAN, 30, b"\x3f"), 0, ZAMAN),
    ]
    dogrulama = []
    for ad, paket, son, saat in durumlar:
        kod, yeni_sayac, yeni_saat = p.dogrula(ANAHTAR, paket, son, saat)
        dogrulama.append({"ad": ad, "paket": paket.hex(), "son_sayac": son, "kilit_saati": saat,
                          "sonuc": kod, "yeni_sayac": yeni_sayac, "yeni_saat": yeni_saat})
    beklenen = {d["ad"]: d["sonuc"] for d in dogrulama}
    assert beklenen == {"ilk_komut_saat_ayarlanir": 0, "saat_geride_ileri_alinir": 0, "saat_pencere_icinde": 0,
                        "sure_doldu": 3, "tekrar_esit": 2, "tekrar_kucuk": 2, "baska_anahtar": 1, "bozuk_mac": 1,
                        "kisa": 4, "uzun": 4, "yanlis_surum": 4, "bilinmeyen_islem": 4, "ac_veri_var": 4,
                        "dnd_deger_2": 4, "seri_kisa": 4, "kara_ekle_bos": 4, "kara_ekle_eksik": 4,
                        "kara_ekle_dolu": 0, "kat_64": 4, "kat_63": 0}, beklenen
    sonuclar = [{"kod": k, "sayac": s, "paket": p.sonuc_paketle(k, s).hex(), "metin": p.sonuc_metni(k, s)}
                for k, s in ((0, 1), (2, 10), (9, 4000000000), (6, 42))]
    cikti = {"aciklama": "StayOn kilit protokolü test vektörleri (docs/Protokol.md). araclar/vektor_uret.py üretir.",
             "surum": p.SURUM, "rfc4493": {"anahtar": RFC_ANAHTAR, "ornekler": [{"mesaj": m, "cmac": c} for m, c in RFC]},
             "komutlar": komutlar, "dogrulama": dogrulama, "sonuclar": sonuclar, "kart": kart_vektorleri()}
    yol = Path(__file__).resolve().parent.parent / "docs" / "test-vektorleri.json"
    yol.write_text(json.dumps(cikti, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print("Yazıldı:", yol)


if __name__ == "__main__":
    main()
