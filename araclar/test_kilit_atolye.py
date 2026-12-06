"""kilit_atolye.py testleri: sahte kart src/konsol.cpp'nin çıktısını taklit eder.
Çalıştırma: python -m pytest -q araclar/test_kilit_atolye.py"""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).parent))
import kilit_atolye as A  # noqa: E402

ANAHTAR_1 = "00112233445566778899aabbccddeeff"
ANAHTAR_2 = "ffeeddccbbaa99887766554433221100"


class SahteKart:
    """Kilit yazılımının USB konsolu (src/konsol.cpp durumYazdir / calistir)."""

    def __init__(self, mac="C0:11:22:33:44:55", sayac=7, bozuk_yazma=False):
        self.mac, self.sayac, self.bozuk = mac, sayac, bozuk_yazma
        self.anahtar = self.olay = None
        self.cikti, self.girdi = b"", b""

    def write(self, veri: bytes):
        self.girdi += veri
        while b"\n" in self.girdi:
            satir, self.girdi = self.girdi.split(b"\n", 1)
            self._calistir(satir.decode().strip())

    def read(self, n):
        parca, self.cikti = self.cikti[:n], self.cikti[n:]
        return parca

    def _yaz(self, s):
        self.cikti += (s + "\r\n").encode()

    def _calistir(self, s):
        komut, _, arg = s.partition(" ")
        if not komut:
            return
        if komut in ("anahtar", "olay_anahtari"):
            if not A.ANAHTAR_DESENI.match(arg.strip()):
                return self._yaz("hata: 32 onaltilik karakter bekleniyor")
            if self.bozuk:
                return self._yaz("HATA: kaydedilemedi")
            if komut == "anahtar":
                self.anahtar, self.sayac = arg.strip(), 0
                self._yaz("tamam: anahtar kaydedildi, son sayac 0")
            else:
                self.olay = arg.strip()
                self._yaz("tamam: olay anahtari kaydedildi")
        elif komut == "durum":
            for s in ("surum      0.1.0", f"mac        {self.mac} (rastgele statik)",
                      f"anahtar    {'var' if self.anahtar else 'YOK'}",
                      f"olay anah. {'var' if self.olay else 'YOK'}", f"son sayac  {self.sayac}",
                      "saat       0 (ayarlanmadi)", "dnd        kapali", "pil        3000 mV (%100)",
                      "anahtarlar kol 0 dil 0 surgu 0 mekanik 0 kurcalama 0", "motor      bos", "ble        yayinda"):
                self._yaz(s)
        else:
            self._yaz(f"bilinmeyen komut: {komut}")


def _liste(tmp_path, ek=""):
    yol = tmp_path / "kilit-anahtarlari.csv"
    yol.write_text("﻿oda;mac;anahtar\r\n1201;C0:11:22:33:44:55;" + ANAHTAR_1 + "\r\n1202;c0-11-22-33-44-56;"
                   + ANAHTAR_2 + "\r\n" + ek, encoding="utf-8")
    return yol


def test_durum_cozumu():
    k = SahteKart()
    d = A.KilitKonsolu(k).durum()
    assert d == {"surum": "0.1.0", "mac": "C0:11:22:33:44:55", "anahtar": False, "olay_anahtari": False, "sayac": 7}
    with pytest.raises(A.AtolyeHatasi, match="durum"):
        A.durum_coz(["bilinmeyen komut: durum"])


def test_karta_mac_ile_yazar_ve_listeyi_gunceller(tmp_path):
    yol = _liste(tmp_path)
    liste = A.AnahtarListesi.oku(yol)
    assert liste.denetle() == []
    kart = SahteKart(mac="C0:11:22:33:44:56")
    satir = A.karta_yaz(A.KilitKonsolu(kart), liste, bildir=lambda _: None)
    # 1202 satırı (MAC'e göre; listede ikinci sırada olsa da), sayaç sıfırlandı, olay anahtarı üretildi
    assert satir["oda"] == "1202" and kart.anahtar == ANAHTAR_2 and kart.sayac == 0
    assert A.ANAHTAR_DESENI.match(kart.olay) and satir["olay_anahtari"] == kart.olay and satir["yazildi"]
    tekrar = A.AnahtarListesi.oku(yol)            # dosyaya yazıldı
    assert tekrar.bul("C0:11:22:33:44:56")["olay_anahtari"] == kart.olay
    assert [s["oda"] for s in tekrar.kalan()] == ["1201"]
    # Aynı kart ikinci kez: --yeniden olmadan reddedilir; --yeniden ile aynı olay anahtarı korunur
    with pytest.raises(A.AtolyeHatasi, match="--yeniden"):
        A.karta_yaz(A.KilitKonsolu(kart), tekrar, bildir=lambda _: None)
    olay = kart.olay
    A.karta_yaz(A.KilitKonsolu(kart), tekrar, yeniden=True, bildir=lambda _: None)
    assert kart.olay == olay


def test_listede_olmayan_kart_ve_yazma_hatasi(tmp_path):
    liste = A.AnahtarListesi.oku(_liste(tmp_path))
    with pytest.raises(A.AtolyeHatasi, match="listede yok"):
        A.karta_yaz(A.KilitKonsolu(SahteKart(mac="AA:BB:CC:DD:EE:FF")), liste, bildir=lambda _: None)
    with pytest.raises(A.AtolyeHatasi, match="kabul etmedi"):
        A.karta_yaz(A.KilitKonsolu(SahteKart(bozuk_yazma=True)), liste, bildir=lambda _: None)
    assert all(not s["yazildi"] for s in A.AnahtarListesi.oku(liste.yol).satirlar)


def test_hatali_liste(tmp_path):
    liste = A.AnahtarListesi.oku(_liste(tmp_path, "1201;C0:11:22:33:44:57;" + ANAHTAR_1 + "\r\n1203;xyz;kisa\r\n"))
    hatalar = "\n".join(liste.denetle())
    assert "1201 listede iki kez" in hatalar and "MAC adresi hatalı" in hatalar and "32 onaltılık" in hatalar
    yol = tmp_path / "baska.csv"
    yol.write_text("oda;mac\n1201;C0:11:22:33:44:55\n", encoding="utf-8")
    with pytest.raises(A.AtolyeHatasi, match="anahtar sütun"):
        A.AnahtarListesi.oku(yol)


def test_gateway_csv(tmp_path):
    liste = A.AnahtarListesi.oku(_liste(tmp_path))
    kart = SahteKart()
    A.karta_yaz(A.KilitKonsolu(kart), liste, bildir=lambda _: None)
    metin = A.gateway_csv(liste)
    assert metin == f"oda;kilit_mac;kilit_olay_anahtari\n1201;C0:11:22:33:44:55;{kart.olay}\n"   # 1202 yazılmadı
    cikti = tmp_path / "kilit-gateway.csv"
    assert A.main(["gateway", str(liste.yol), "--cikti", str(cikti)]) == 0
    assert cikti.read_text(encoding="utf-8") == metin
    assert A.main(["denetle", str(liste.yol)]) == 0
