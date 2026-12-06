"""Kilit atölye aracı: StayOn'dan indirilen anahtar listesini kilit kartlarına USB'den yazar.

Akış (README bölüm 7):
  1. StayOn › Entegrasyonlar › Kapı kilidi › Kilitler: kilitler listeden eklenir, "Anahtarı olmayanlara üret" ile
     `kilit-anahtarlari-<tarih>.csv` (oda;mac;anahtar) indirilir.
  2. Atölyede:  python araclar/kilit_atolye.py yaz kilit-anahtarlari-2026-12-05.csv --surekli
     Takılan her kartın MAC'i `durum` ile okunur, listede o MAC'in satırı bulunur (yanlış odaya yazılamaz).
     Kilit anahtarı ve (yoksa üretilen) olay anahtarı yazılır, `durum` ile doğrulanır; listeye olay anahtarı ve
     yazıldığı zaman eklenir. Ekran "Kilide '101' etiketi yapıştırın" der.
  3. python araclar/kilit_atolye.py gateway kilit-anahtarlari-2026-12-05.csv
     → `kilit-gateway.csv` (oda;kilit_mac;kilit_olay_anahtari). Gateway ayarlar sayfası › Kurulum › CSV içe aktar.
     Kapı sensörü ve diğer sütunlara dokunmaz.
  4. Bütün kilitler yazılınca anahtar listesi ve gateway CSV'si silinir: ikisi de anahtar içerir.

Gereken: Python 3.9+ ve pyserial (PlatformIO ile gelir; yoksa `pip install pyserial`).
"""
from __future__ import annotations

import argparse
import csv
import datetime as _dt
import io
import os
import re
import secrets
import sys
import time
from pathlib import Path
from typing import Callable, Optional

MAC_DESENI = re.compile(r"^([0-9A-F]{2}:){5}[0-9A-F]{2}$")
ANAHTAR_DESENI = re.compile(r"^[0-9a-fA-F]{32}$")
# nRF52840 USB (Adafruit çekirdeği, TinyUSB) ve nRF52840-DK'nın J-Link sanal seri portu
KILIT_VIDLERI = {0x239A, 0x1366}
SUTUNLAR = ["oda", "mac", "anahtar", "olay_anahtari", "yazildi"]
GATEWAY_SUTUNLARI = ["oda", "kilit_mac", "kilit_olay_anahtari"]


class AtolyeHatasi(Exception):
    pass


def mac_duzelt(mac: str) -> str:
    duz = re.sub(r"[^0-9A-Fa-f]", "", mac or "").upper()
    if len(duz) != 12:
        raise AtolyeHatasi(f"MAC adresi hatalı: {mac!r}")
    return ":".join(duz[i:i + 2] for i in range(0, 12, 2))


# --------------------------------------------------------------------------------------------------------------------
# Liste


class AnahtarListesi:
    """StayOn'un indirdiği CSV (oda;mac;anahtar), araç olay_anahtari ve yazildi sütunlarını ekler.
    Her karttan sonra geçici dosyaya yazılıp yerine taşınır: araç yarıda kesilse de liste bozulmaz."""

    def __init__(self, yol: Path, satirlar: list[dict]):
        self.yol, self.satirlar = yol, satirlar

    @classmethod
    def oku(cls, yol: Path) -> "AnahtarListesi":
        metin = yol.read_text(encoding="utf-8-sig")
        satirlar = [s for s in metin.splitlines() if s.strip()]
        if not satirlar:
            raise AtolyeHatasi(f"{yol.name} boş")
        ayrac = ";" if satirlar[0].count(";") >= satirlar[0].count(",") else ","
        okuyucu = csv.DictReader(satirlar, delimiter=ayrac)
        basliklar = [(a or "").strip().lower() for a in (okuyucu.fieldnames or [])]
        if not {"oda", "mac", "anahtar"} <= set(basliklar):
            raise AtolyeHatasi(f"{yol.name}: ilk satırda oda, mac ve anahtar sütunları olmalı (StayOn'dan indirilen dosya)")
        liste = []
        for ham in okuyucu:
            s = {(k or "").strip().lower(): (v or "").strip() for k, v in ham.items() if k}
            if s.get("oda"):
                liste.append({a: s.get(a, "") for a in SUTUNLAR})
        return cls(yol, liste)

    def denetle(self) -> list[str]:
        hatalar, odalar, maclar = [], set(), set()
        for no, s in enumerate(self.satirlar, start=2):
            try:
                mac = mac_duzelt(s["mac"])
            except AtolyeHatasi as e:
                hatalar.append(f"{no}. satır ({s['oda']}): {e}")
                mac = None
            if not ANAHTAR_DESENI.match(s["anahtar"]):
                hatalar.append(f"{no}. satır ({s['oda']}): anahtar 32 onaltılık karakter olmalı")
            if s["olay_anahtari"] and not ANAHTAR_DESENI.match(s["olay_anahtari"]):
                hatalar.append(f"{no}. satır ({s['oda']}): olay anahtarı 32 onaltılık karakter olmalı")
            if s["oda"] in odalar:
                hatalar.append(f"{no}. satır: oda {s['oda']} listede iki kez var")
            if mac and mac in maclar:
                hatalar.append(f"{no}. satır: MAC {mac} listede iki kez var")
            odalar.add(s["oda"])
            if mac:
                maclar.add(mac)
        return hatalar

    def bul(self, mac: str) -> Optional[dict]:
        mac = mac_duzelt(mac)
        return next((s for s in self.satirlar if mac_duzelt(s["mac"]) == mac), None)

    def yaz(self) -> None:
        cikti = io.StringIO()
        w = csv.DictWriter(cikti, fieldnames=SUTUNLAR, delimiter=";", lineterminator="\r\n")
        w.writeheader()
        w.writerows(self.satirlar)
        gecici = self.yol.with_name(self.yol.name + ".yaziliyor")
        gecici.write_text("﻿" + cikti.getvalue(), encoding="utf-8")
        os.replace(gecici, self.yol)

    def kalan(self) -> list[dict]:
        return [s for s in self.satirlar if not s["yazildi"]]


# --------------------------------------------------------------------------------------------------------------------
# Kilit konsolu (src/konsol.cpp)


def durum_coz(satirlar: list[str]) -> dict:
    """`durum` çıktısı → {"mac", "anahtar", "olay_anahtari", "surum", "sayac"}; anahtar alanları True/False."""
    d: dict = {}
    for s in satirlar:
        ad, _, deger = s.partition(" ")
        deger = deger.strip()
        if s.startswith("olay anah."):
            d["olay_anahtari"] = s[len("olay anah."):].strip().startswith("var")
        elif ad == "mac" and deger:
            d["mac"] = mac_duzelt(deger.split()[0])
        elif ad == "anahtar":
            d["anahtar"] = deger.startswith("var")
        elif ad == "surum":
            d["surum"] = deger
        elif ad == "son" and deger.startswith("sayac"):
            d["sayac"] = int(deger.split()[-1])
    if "mac" not in d or "anahtar" not in d or "olay_anahtari" not in d:
        raise AtolyeHatasi("kilit 'durum' komutuna beklenen cevabı vermedi (kilit yazılımı mı yüklü?)")
    return d


class KilitKonsolu:
    """Kilidin USB seri konsolu, 115200. `baglanti` pyserial Serial ya da testte sahte kart (write/read)."""

    def __init__(self, baglanti):
        self.b = baglanti

    def _satirlar(self, sure: float, dur: Optional[Callable[[str], bool]] = None) -> list[str]:
        tampon, satirlar = b"", []
        son = time.monotonic() + sure
        while time.monotonic() < son:
            parca = self.b.read(512)
            if not parca:
                continue
            tampon += parca
            while b"\n" in tampon:
                ham, tampon = tampon.split(b"\n", 1)
                satir = ham.decode("utf-8", "replace").rstrip("\r")
                satirlar.append(satir)
                if dur and dur(satir):
                    return satirlar
        return satirlar

    def gonder(self, satir: str, sure: float, dur: Optional[Callable[[str], bool]] = None) -> list[str]:
        self.b.write((satir + "\n").encode("ascii"))
        return self._satirlar(sure, dur)

    def temizle(self) -> None:
        self.b.write(b"\n")
        self._satirlar(0.3)

    def durum(self) -> dict:
        return durum_coz(self.gonder("durum", 3.0, lambda s: s.startswith("ble ")))

    def anahtar_yaz(self, komut: str, anahtar: str) -> None:
        cevap = self.gonder(f"{komut} {anahtar}", 5.0, lambda s: s.startswith(("tamam", "hata", "HATA")))
        son = next((s for s in reversed(cevap) if s.startswith(("tamam", "hata", "HATA"))), None)
        if son is None:
            raise AtolyeHatasi(f"'{komut}' komutuna cevap gelmedi")
        if not son.startswith("tamam"):
            raise AtolyeHatasi(f"kilit '{komut}' komutunu kabul etmedi: {son}")


def karta_yaz(konsol: KilitKonsolu, liste: AnahtarListesi, yeniden: bool = False,
              bildir: Callable[[str], None] = print) -> dict:
    """Takılı kartın MAC'ine göre listedeki satırı yazar ve doğrular. Dönüş: yazılan satır."""
    konsol.temizle()
    d = konsol.durum()
    satir = liste.bul(d["mac"])
    if satir is None:
        raise AtolyeHatasi(f"{d['mac']} MAC'li kart listede yok. StayOn'da bu MAC ile kilit eklenip anahtar "
                           "üretilmeli (ya da kart yanlış).")
    if satir["yazildi"] and not yeniden:
        raise AtolyeHatasi(f"{d['mac']} (oda {satir['oda']}) {satir['yazildi']} tarihinde yazılmış; yeniden yazmak "
                           "için --yeniden")
    if not satir["olay_anahtari"]:
        satir["olay_anahtari"] = secrets.token_hex(16)
    bildir(f"{d['mac']} → oda {satir['oda']}: anahtarlar yazılıyor…")
    konsol.anahtar_yaz("anahtar", satir["anahtar"])
    konsol.anahtar_yaz("olay_anahtari", satir["olay_anahtari"])
    son = konsol.durum()
    if son["mac"] != d["mac"] or not son["anahtar"] or not son["olay_anahtari"] or son.get("sayac", 0) != 0:
        raise AtolyeHatasi("yazmadan sonra 'durum' beklenen gibi değil (anahtar var, olay anahtarı var, sayaç 0)")
    satir["yazildi"] = _dt.datetime.now().strftime("%Y-%m-%d %H:%M")
    liste.yaz()
    return satir


# --------------------------------------------------------------------------------------------------------------------
# Port


def kilit_portlari() -> set[str]:
    from serial.tools import list_ports

    return {p.device for p in list_ports.comports() if p.vid in KILIT_VIDLERI}


def karti_bekle(onceki: set[str], sure: Optional[float] = None) -> str:
    son = None if sure is None else time.monotonic() + sure
    while son is None or time.monotonic() < son:
        simdi = kilit_portlari()
        yeni = sorted(simdi - onceki)
        if yeni:
            time.sleep(1.0)   # Windows sürücüsü portu hazırlasın
            return yeni[0]
        onceki &= simdi       # çıkarılan port yeniden takılırsa yeni sayılsın
        time.sleep(0.5)
    raise AtolyeHatasi("kart takılmadı (süre doldu)")


def cikarilmasini_bekle(port: str) -> None:
    while port in kilit_portlari():
        time.sleep(0.5)


def port_ac(port: str, sure: float = 10.0):
    import serial

    son, hata = time.monotonic() + sure, None
    while time.monotonic() < son:
        try:
            s = serial.Serial()
            s.port, s.baudrate, s.timeout = port, 115200, 0.1
            s.dtr = True       # TinyUSB seri, DTR açık değilse yazmaz
            s.open()
            return s
        except Exception as e:  # port henüz hazır değil
            hata = e
            time.sleep(0.3)
    raise AtolyeHatasi(f"{port} açılamadı: {hata}")


# --------------------------------------------------------------------------------------------------------------------
# Komutlar


def _liste(yol: str) -> AnahtarListesi:
    liste = AnahtarListesi.oku(Path(yol))
    hatalar = liste.denetle()
    if hatalar:
        raise AtolyeHatasi("liste hatalı:\n  " + "\n  ".join(hatalar))
    return liste


def komut_yaz(a: argparse.Namespace) -> int:
    liste = _liste(a.liste)
    print(f"{len(liste.satirlar)} kilit, {len(liste.kalan())} yazılmamış.")
    if a.port:
        b = port_ac(a.port)
        try:
            s = karta_yaz(KilitKonsolu(b), liste, a.yeniden)
        finally:
            b.close()
        print(f"Tamam. Kilide '{s['oda']}' etiketi yapıştırın.")
        return 0
    onceki = set() if a.takili_olani_al else kilit_portlari()
    while True:
        print("Kilit kartını USB ile takın… (çıkmak için Ctrl+C)")
        port = karti_bekle(onceki)
        try:
            b = port_ac(port)
            try:
                s = karta_yaz(KilitKonsolu(b), liste, a.yeniden)
                print(f"Tamam. Kilide '{s['oda']}' etiketi yapıştırın. Kalan: {len(liste.kalan())}")
            finally:
                b.close()
        except AtolyeHatasi as e:
            print(f"HATA: {e}")
        if not a.surekli:
            return 0
        if not liste.kalan():
            print("Listedeki bütün kilitler yazıldı. Sıradaki adım: gateway CSV'si (kilit_atolye.py gateway).")
            return 0
        print("Kartı çıkarın.")
        cikarilmasini_bekle(port)
        onceki = kilit_portlari()


def gateway_csv(liste: AnahtarListesi) -> str:
    cikti = io.StringIO()
    w = csv.DictWriter(cikti, fieldnames=GATEWAY_SUTUNLARI, delimiter=";", lineterminator="\n")
    w.writeheader()
    for s in liste.satirlar:
        if s["yazildi"]:
            w.writerow({"oda": s["oda"], "kilit_mac": mac_duzelt(s["mac"]), "kilit_olay_anahtari": s["olay_anahtari"]})
    return cikti.getvalue()


def komut_gateway(a: argparse.Namespace) -> int:
    liste = _liste(a.liste)
    yazilan = len(liste.satirlar) - len(liste.kalan())
    if not yazilan:
        raise AtolyeHatasi("listede yazılmış kilit yok; önce 'yaz'")
    Path(a.cikti).write_text(gateway_csv(liste), encoding="utf-8")
    print(f"{a.cikti}: {yazilan} oda. Gateway ayarlar sayfası › Kurulum › CSV içe aktar. Dosya anahtar içerir: "
          "içe aktardıktan sonra silin.")
    if liste.kalan():
        print(f"Uyarı: {len(liste.kalan())} kilit henüz yazılmadı, dosyada yok: "
              + ", ".join(s["oda"] for s in liste.kalan()[:20]))
    return 0


def komut_denetle(a: argparse.Namespace) -> int:
    liste = _liste(a.liste)
    kalan = liste.kalan()
    print(f"{len(liste.satirlar)} kilit; yazılan {len(liste.satirlar) - len(kalan)}, kalan {len(kalan)}.")
    if kalan:
        print("Kalan odalar: " + ", ".join(s["oda"] for s in kalan[:50]) + (" …" if len(kalan) > 50 else ""))
    return 0


def ayristirici() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(description="StayOn kilit kartlarına anahtar yazar (atölye).")
    alt = p.add_subparsers(dest="komut", required=True)
    y = alt.add_parser("yaz", help="takılan kartlara listedeki anahtarları yazar")
    y.add_argument("liste", help="StayOn'dan indirilen kilit-anahtarlari-<tarih>.csv")
    y.add_argument("--surekli", action="store_true", help="takılan her karta sırayla yazar")
    y.add_argument("--port", help="belirli port (ör. COM7); verilirse bir kart yazılır")
    y.add_argument("--yeniden", action="store_true", help="yazılmış kartı yeniden yazar")
    y.add_argument("--takili-olani-al", action="store_true", help="araç açıldığında takılı olan kartı da yaz")
    y.set_defaults(f=komut_yaz)
    g = alt.add_parser("gateway", help="gateway için oda;kilit_mac;kilit_olay_anahtari CSV'si")
    g.add_argument("liste")
    g.add_argument("--cikti", default="kilit-gateway.csv")
    g.set_defaults(f=komut_gateway)
    d = alt.add_parser("denetle", help="listeyi denetler, kalanları sayar")
    d.add_argument("liste")
    d.set_defaults(f=komut_denetle)
    return p


def main(argv: Optional[list[str]] = None) -> int:
    a = ayristirici().parse_args(argv)
    try:
        return a.f(a)
    except AtolyeHatasi as e:
        print(f"HATA: {e}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print()
        return 130


if __name__ == "__main__":
    sys.exit(main())
