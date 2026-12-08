"""Kart protokolü ve DESFire katmanı testleri. Çalıştır: python -m pytest araclar/test_kart.py"""
import itertools
import json
from pathlib import Path
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import pytest  # noqa: E402

import desfire as d  # noqa: E402
import kart_protokol as kp  # noqa: E402
import kilit_protokol as p  # noqa: E402

UID = bytes.fromhex("04a1b2c3d4e580")
K_OKU = bytes(range(16))
K_YAZ = bytes(range(16, 32))
K_PER = bytes(range(32, 48))
ODA = bytes.fromhex("000102030405060708090a0b0c0d0e0f")
LOBI = bytes.fromhex("f0e0d0c0b0a090807060504030201000")
BASKA = bytes(16)
T = 1796000000


def test_nxp_ornekleri():
    k = d.turet(bytes.fromhex("00112233445566778899AABBCCDDEEFF"), bytes.fromhex("04782E21801D80"),
                bytes.fromhex("3042F5"), b"NXP Abu")
    assert k.hex() == "a8dd63a3b89d54b37ca802473fda9175"          # AN10922
    e, m = d.oturum_anahtarlari(bytes(16), bytes.fromhex("B04D0787C93EE0CC8CACC8E86F16C6FE"),
                                bytes.fromhex("FA659AD0DCA738DD65DC7DC38612AD81"))
    assert e.hex() == "63dc07286289a7a6c0334ca31c314a04"          # AN12343
    assert m.hex() == "774f26743ece6af5033b6ae8522946f6"


def test_dolgu():
    for n in range(40):
        v = bytes(range(n))
        dl = d.dolgu(v)
        assert len(dl) % 16 == 0 and d.dolgu_kaldir(dl) == v


def _hazir_kart(kayit):
    kart = d.SanalKart(UID)
    o = d.Okuyucu(kart)
    assert d.kart_yaz(o, d.turet(K_YAZ, UID), d.turet(K_OKU, UID), kayit) == "yeni"
    return kart


def test_yaz_oku_yeniden_yaz():
    k1 = kp.misafir_paketle(UID, 7, T, T + 86400, 1, [ODA, LOBI])
    kart = _hazir_kart(k1)
    assert d.kart_oku(d.Okuyucu(kart), d.turet(K_OKU, UID)) == k1
    k2 = kp.misafir_paketle(UID, 8, T, T + 86400, 2, [ODA])
    assert d.kart_yaz(d.Okuyucu(kart), d.turet(K_YAZ, UID), d.turet(K_OKU, UID), k2) == "yeniden"
    assert d.kart_oku(d.Okuyucu(kart), d.turet(K_OKU, UID)) == k2


def test_okuma_anahtari_yazamaz():
    kart = _hazir_kart(kp.misafir_paketle(UID, 7, T, T + 86400, 1, [ODA]))
    o = d.Okuyucu(kart)
    o.uygulama_sec(d.AID)
    o.dogrula(d.ANAHTAR_OKUMA, d.turet(K_OKU, UID))
    with pytest.raises(d.DesfireHatasi) as h:
        o.yaz(d.DOSYA_NO, 0, bytes(64))
    assert h.value.durum == d.YETKI_YOK


def test_yanlis_anahtar_ve_kopya_kart():
    kart = _hazir_kart(kp.misafir_paketle(UID, 7, T, T + 86400, 1, [ODA]))
    with pytest.raises(d.DesfireHatasi):
        d.kart_oku(d.Okuyucu(kart), d.turet(BASKA, UID))
    kopya = d.SanalKart(UID)                       # aynı UID, uygulama yok
    with pytest.raises(d.DesfireHatasi) as h:
        d.kart_oku(d.Okuyucu(kopya), d.turet(K_OKU, UID))
    assert h.value.durum == d.UYGULAMA_YOK


def test_mac_bozulursa_okuyucu_reddeder():
    kart = _hazir_kart(kp.misafir_paketle(UID, 7, T, T + 86400, 1, [ODA]))

    def bozan(a):
        y = kart(a)
        return bytes([y[0] ^ 1]) + y[1:] if a[1] == d.READ_DATA else y
    with pytest.raises(d.DesfireHatasi):
        d.kart_oku(d.Okuyucu(bozan), d.turet(K_OKU, UID))


def _karar(kayit, anahtar=ODA, saat=T + 60, durum=None, dnd=False, uid=UID, surgu=False):
    return kp.karar(uid, kayit, anahtar, K_PER, saat, durum or kp.KartDurumu(), dnd, surgu)


def test_misafir_kararlari():
    k = kp.misafir_paketle(UID, 7, T, T + 86400, 5, [ODA, LOBI])
    assert _karar(k) == (p.ACILDI, 5)                                         # oda: min_seri 5'e çıkar
    assert _karar(k, anahtar=LOBI, durum=kp.KartDurumu(min_seri=99)) == (p.ACILDI, 99)  # ortak kapı: seri yok
    assert _karar(k, anahtar=BASKA)[0] == kp.KART_YETKISIZ
    assert _karar(k, uid=bytes(7))[0] == kp.KART_YETKISIZ                     # başka karta kopyalanmış kayıt
    assert _karar(k, durum=kp.KartDurumu(min_seri=6))[0] == kp.KART_IPTAL
    assert _karar(k, saat=T - 1)[0] == kp.KART_ERKEN
    assert _karar(k, saat=T + 86400)[0] == kp.KART_SURESI_DOLDU
    assert _karar(k, saat=0)[0] == kp.KART_SAAT_YOK
    assert _karar(k, durum=kp.KartDurumu(kara=[(7, T + 99)]))[0] == kp.KART_KARA
    assert _karar(k, dnd=True)[0] == p.ACILDI                                 # misafir kendi odasına girer
    bozuk = bytearray(k)
    bozuk[63] = 1
    assert _karar(bytes(bozuk))[0] == kp.KART_BICIM
    bozuk = bytearray(k)
    bozuk[16] ^= 1                                                            # seri değiştirilmiş
    assert _karar(bytes(bozuk))[0] == kp.KART_YETKISIZ


def test_surgu():
    mis = kp.misafir_paketle(UID, 7, T, T + 86400, 5, [ODA, LOBI])
    per = kp.personel_paketle(UID, kp.TUR_PERSONEL, 30, T, T + 86400, 1, K_PER)
    ana = kp.personel_paketle(UID, kp.TUR_ANA, 31, T, T + 86400, 1, K_PER)
    assert _karar(mis, durum=kp.KartDurumu(min_seri=2), surgu=True) == (p.SURGULU, 2)   # eski kart iptal olmaz
    assert _karar(mis, anahtar=BASKA, surgu=True)[0] == kp.KART_YETKISIZ      # yetkisiz karta sürgü bilgisi verilmez
    assert _karar(per, surgu=True)[0] == p.SURGULU
    assert _karar(per, dnd=True, surgu=True)[0] == kp.KART_DND
    assert _karar(ana, surgu=True)[0] == kp.ANA_SURGULU                       # ana kart açar, ayrı kodla


def test_personel_ve_ana():
    per = kp.personel_paketle(UID, kp.TUR_PERSONEL, 30, T, T + 86400, 0b110, K_PER)
    ana = kp.personel_paketle(UID, kp.TUR_ANA, 31, T, T + 86400, 0b100, K_PER)
    assert _karar(per, durum=kp.KartDurumu(kat=1))[0] == p.ACILDI
    assert _karar(per, durum=kp.KartDurumu(kat=0))[0] == kp.KART_KAT
    assert _karar(per, durum=kp.KartDurumu(kat=1), dnd=True)[0] == kp.KART_DND
    assert _karar(ana, durum=kp.KartDurumu(kat=2), dnd=True)[0] == p.ACILDI
    assert _karar(ana, durum=kp.KartDurumu(kat=1))[0] == kp.KART_KAT
    sahte = kp.personel_paketle(UID, kp.TUR_ANA, 31, T, T + 86400, 2**64 - 1, BASKA)
    assert _karar(sahte)[0] == kp.KART_YETKISIZ
    assert _karar(per, durum=kp.KartDurumu(kat=1, min_seri=10)) == (p.ACILDI, 10)


def test_ayarlar_ve_kara_liste():
    du = kp.KartDurumu()
    kp.ayar_uygula(du, p.ISLEM_SERI, kp.seri_verisi(4), T)
    kp.ayar_uygula(du, p.ISLEM_SERI, kp.seri_verisi(2), T)
    assert du.min_seri == 4
    kp.ayar_uygula(du, p.ISLEM_KAT, b"\x05", T)
    assert du.kat == 5
    for i in range(kp.KARA_KAPASITE):
        kp.kara_ekle(du, i, T + 1000 + i, T)
    kp.kara_ekle(du, 3, T + 5000, T)                     # var olan: bitiş güncellenir
    assert len(du.kara) == kp.KARA_KAPASITE and (3, T + 5000) in du.kara
    kp.kara_ekle(du, 100, T + 9000, T)                   # dolu: bitişi en erken olan (0) çıkar
    assert (0, T + 1000) not in du.kara and (100, T + 9000) in du.kara
    kp.kara_ekle(du, 101, T + 9000, T + 1010)            # süresi geçmişler (1..9) temizlenir
    assert len(du.kara) == kp.KARA_KAPASITE - 9 + 1
    kp.ayar_uygula(du, p.ISLEM_KARA_TEMIZLE, b"", T)
    assert du.kara == []
    kp.ayar_uygula(du, p.ISLEM_KARA_EKLE, kp.kara_verisi([(1, 2), (3, 4)]), T)
    assert du.kara == [(1, 2), (3, 4)]


@pytest.mark.parametrize("islem,veri,gecerli", [
    (p.ISLEM_AC, b"", True), (p.ISLEM_AC, b"\x00", False), (p.ISLEM_SERI, b"\x01\x00\x00\x00", True),
    (p.ISLEM_SERI, b"\x01", False), (p.ISLEM_KARA_EKLE, b"", False), (p.ISLEM_KARA_EKLE, bytes(8), True),
    (p.ISLEM_KARA_EKLE, bytes(64), True), (p.ISLEM_KARA_EKLE, bytes(12), False), (p.ISLEM_KAT, b"\x3f", True),
    (p.ISLEM_KAT, b"\x40", False), (p.ISLEM_DND, b"\x02", False), (p.ISLEM_KARA_TEMIZLE, b"", True), (7, b"", False),
])
def test_veri_gecerli(islem, veri, gecerli):
    assert p.veri_gecerli(islem, veri) is gecerli


def test_rastgele_kayitlar_biçim_disinda_kalmaz():
    """Kart kaydında tek bayt değişikliği asla ACILDI vermez."""
    k = kp.misafir_paketle(UID, 7, T, T + 86400, 5, [ODA])
    for i, x in itertools.product(range(64), (1, 0x80)):
        b = bytearray(k)
        b[i] ^= x
        assert _karar(bytes(b))[0] != p.ACILDI


def test_kart_olayi_vektorleri_ve_metin():
    v = json.loads((Path(__file__).resolve().parent.parent / "docs" / "test-vektorleri.json").read_text("utf-8"))
    for o in v["kart"]["olaylar"]:
        kart = tuple(o["kart"]) if o["kart"] else None
        paket = kp.olay_paketi(bytes.fromhex(o["mac"]), bytes.fromhex(o["anahtar"]), o["pil"], o["kapi"],
                               o["surgu"], o["sayac"], kart)
        assert paket.hex() == o["paket"], o["ad"]
        if kart:
            assert kp.kart_olayi_metni_coz(o["metin"]) == kart
            assert kp.kart_olayi_coz(kp.kart_olayi_paketle(*kart)) == kart
    assert len(kp.olay_paketi(bytes(6), bytes(16), 1, False, False, 1, (1, 0, 1))) == 24   # reklam 31 baytı aşmaz
    for bozuk in ("", "1:0", "0:0:5", "70000:0:1", "1:256:1", "1:0:4294967296", "a:b:c", "1:0:-1"):
        assert kp.kart_olayi_metni_coz(bozuk) is None, bozuk
