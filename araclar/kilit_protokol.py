"""StayOn kilit komut protokolü — Python referans uygulaması (docs/Protokol.md).

Bu dosya protokolün tanımıdır: StayOn (backend/app/services/kilit_protokol.py) aynısını kullanır, kilit
yazılımı (lib/kilit_protokol) ve RCU testleri `docs/test-vektorleri.json` ile buna uyduğunu kanıtlar.
Protokol değişirse üçü birlikte değişir; vektörler `python araclar/vektor_uret.py` ile yeniden üretilir.
"""
import struct
from dataclasses import dataclass

from cryptography.hazmat.primitives.ciphers.algorithms import AES
from cryptography.hazmat.primitives.cmac import CMAC

SURUM = 1
ISLEM_AC = 1
ISLEM_DND = 2
# F1 (kartla açma): kilidin kart kurallarını değiştiren imzalı ayarlar
ISLEM_SERI = 3          # misafir kartı alt sınırı: veri = seri (4); yalnız yükseltir
ISLEM_KARA_EKLE = 4     # kara listeye ekle: veri = n × (kart_id 4, bitis 4), 1 ≤ n ≤ 8
ISLEM_KARA_TEMIZLE = 5  # kara listeyi boşalt: veri boş
ISLEM_KAT = 6           # kilidin katı (personel kartı kapsamı): veri = kat (1), 0–63
ISLEMLER = (ISLEM_AC, ISLEM_DND, ISLEM_SERI, ISLEM_KARA_EKLE, ISLEM_KARA_TEMIZLE, ISLEM_KAT)
KARA_EN_COK_EKLE = 8
EN_COK_KAT = 63
VARSAYILAN_GECERLILIK = 30          # sn
MAC_UZ = 8
BASLIK_UZ = 13                      # surum, islem, sayac(4), zaman(4), gecerlilik(2), veri_uz
EN_COK_VERI = 64

# Sonuç kodları (kilit → RCU). 9 kilitten değil RCU'dan gelir: kilide ulaşılamadı.
ACILDI, IMZA, TEKRAR, SURE, BICIM, MOTOR, SURGULU, ULASILAMADI = 0, 1, 2, 3, 4, 5, 6, 9
SONUC_ADLARI = {ACILDI: "tamam", IMZA: "imza", TEKRAR: "tekrar", SURE: "süre", BICIM: "biçim", MOTOR: "motor",
                SURGULU: "sürgülü", ULASILAMADI: "ulaşılamadı"}


@dataclass(frozen=True)
class Komut:
    islem: int
    sayac: int
    zaman: int
    gecerlilik: int
    veri: bytes


def cmac(anahtar: bytes, veri: bytes) -> bytes:
    c = CMAC(AES(anahtar))
    c.update(veri)
    return c.finalize()


def paketle(anahtar: bytes, islem: int, sayac: int, zaman: int, gecerlilik: int = VARSAYILAN_GECERLILIK,
            veri: bytes = b"") -> bytes:
    if len(anahtar) != 16:
        raise ValueError("anahtar 16 bayt olmalı")
    if not 0 < sayac < 2**32 or not 0 <= zaman < 2**32 or not 0 < gecerlilik < 2**16 or len(veri) > EN_COK_VERI:
        raise ValueError("alan sınır dışında")
    govde = struct.pack("<BBIIHB", SURUM, islem, sayac, zaman, gecerlilik, len(veri)) + veri
    return govde + cmac(anahtar, govde)[:MAC_UZ]


def veri_gecerli(islem: int, veri: bytes) -> bool:
    """İşleme göre veri uzunluğu ve değeri (biçim denetiminin parçası)."""
    if islem in (ISLEM_AC, ISLEM_KARA_TEMIZLE):
        return len(veri) == 0
    if islem == ISLEM_DND:
        return len(veri) == 1 and veri[0] in (0, 1)
    if islem == ISLEM_SERI:
        return len(veri) == 4
    if islem == ISLEM_KARA_EKLE:
        return 0 < len(veri) <= 8 * KARA_EN_COK_EKLE and len(veri) % 8 == 0
    if islem == ISLEM_KAT:
        return len(veri) == 1 and veri[0] <= EN_COK_KAT
    return False


def coz(paket: bytes) -> Komut | None:
    """İmzaya bakmadan biçimi çözer; bozuksa None."""
    if len(paket) < BASLIK_UZ + MAC_UZ:
        return None
    surum, islem, sayac, zaman, gecerlilik, veri_uz = struct.unpack_from("<BBIIHB", paket)
    if surum != SURUM or len(paket) != BASLIK_UZ + veri_uz + MAC_UZ or veri_uz > EN_COK_VERI:
        return None
    return Komut(islem, sayac, zaman, gecerlilik, paket[BASLIK_UZ:BASLIK_UZ + veri_uz])


def dogrula(anahtar: bytes, paket: bytes, son_sayac: int, kilit_saati: int) -> tuple[int, int, int]:
    """Kilidin kararı: (sonuç kodu, yeni son sayaç, yeni kilit saati).

    Sıra: biçim → imza → tekrar → süre. Kabul edilen komutta sayaç kaydedilir ve kilidin saati komuttaki
    zamana ilerletilir (hiç geri gitmez). Reddedilende hiçbir şey değişmez. Kilidin saati 0 ise ayarlanmamıştır.
    """
    k = coz(paket)
    if k is None or k.islem not in ISLEMLER or not veri_gecerli(k.islem, k.veri):
        return BICIM, son_sayac, kilit_saati
    govde = paket[:-MAC_UZ]
    if not _esit(cmac(anahtar, govde)[:MAC_UZ], paket[-MAC_UZ:]):
        return IMZA, son_sayac, kilit_saati
    if k.sayac <= son_sayac:
        return TEKRAR, son_sayac, kilit_saati
    if kilit_saati > k.zaman + k.gecerlilik:
        return SURE, son_sayac, kilit_saati
    return ACILDI, k.sayac, max(kilit_saati, k.zaman)


def sayac_al(paket: bytes) -> int | None:
    """Komutun sayacı (imzaya bakmadan); RCU "ulaşılamadı" sonucunda bu sayacı bildirir."""
    return struct.unpack_from("<I", paket, 2)[0] if len(paket) >= 6 else None


def sonuc_paketle(kod: int, sayac: int) -> bytes:
    return struct.pack("<BI", kod, sayac)


def sonuc_coz(veri: bytes) -> tuple[int, int] | None:
    if len(veri) != 5:
        return None
    return struct.unpack("<BI", veri)


def sonuc_metni(kod: int, sayac: int) -> str:
    """RCU'nun durumda yayınladığı biçim: "<kod>:<sayaç>"."""
    return f"{kod}:{sayac}"


def sonuc_metni_coz(metin: str) -> tuple[int, int] | None:
    try:
        a, b = metin.split(":")
        return int(a), int(b)
    except (ValueError, AttributeError):
        return None


def _esit(a: bytes, b: bytes) -> bool:
    fark = len(a) ^ len(b)
    for x, y in zip(a, b):
        fark |= x ^ y
    return fark == 0
