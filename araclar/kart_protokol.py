"""StayOn kart kaydı ve kilidin kart kararı — Python referansı (docs/Protokol.md bölüm 6).

Kartta (DESFire uygulaması 53 54 4B, dosya 1) 64 baytlık tek kayıt durur. Kayıt StayOn'da imzalanır:

- Misafir kartı: odanın kilidi ve en çok 4 ortak kapı için birer MAC; her MAC o kilidin kendi anahtarıyla
  (BLE komutlarını imzalayan anahtar). Bir kilit ele geçirilirse yalnız o kapı için kart üretilebilir.
- Personel ve ana kart: otel genelindeki K_per ile tek MAC ve 64 bitlik kat maskesi.

Kart kaydı UID'ye bağlıdır (MAC girdisinde UID var): kayıt başka karta kopyalanırsa tutmaz.
"""
import struct
from dataclasses import dataclass, field

from kilit_protokol import (ACILDI, ISLEM_KARA_EKLE, ISLEM_KARA_TEMIZLE, ISLEM_KAT, ISLEM_SERI, MOTOR,
                            SURGULU, _esit, cmac)

KAYIT_SURUM = 1
KAYIT_UZ = 64
BASLIK_UZ = 20
MAC_UZ = 8
MISAFIR_EN_COK = 5             # 1 oda + 4 ortak kapı
ON_EK = b"STK1"

TUR_MISAFIR, TUR_PERSONEL, TUR_ANA = 1, 2, 3
TUR_ADLARI = {TUR_MISAFIR: "misafir", TUR_PERSONEL: "personel", TUR_ANA: "ana"}

KARA_KAPASITE = 32

# Kart sonuç kodları (BLE komut kodlarıyla çakışmaz: 0 açıldı, 5 motor, 6 sürgülü ortak)
ANA_SURGULU = 7       # ana kart sürgülü kapıda kabul edildi, motor çalıştı (0 gibi açıldı sayılır)
KART_OKUNAMADI = 10   # StayOn kartı değil ya da DESFire oturumu kurulamadı
KART_BICIM = 11
KART_YETKISIZ = 12    # bu kapı için MAC yok / tutmadı
KART_ERKEN = 13
KART_SURESI_DOLDU = 14
KART_IPTAL = 15       # misafir serisi kilidin alt sınırının altında (yeni kart basıldı)
KART_KARA = 16
KART_KAT = 17
KART_DND = 18         # personel kartı, "rahatsız etmeyin" açıkken
KART_SAAT_YOK = 19    # kilidin saati ayarlanmamış; süre denetlenemez
TEL_SINAMA = 20       # telefon: geçerli sınama yok (okunmadı, kullanıldı ya da süresi doldu)
KART_SONUC_ADLARI = {
    ACILDI: "açıldı", MOTOR: "motor", SURGULU: "sürgülü", ANA_SURGULU: "sürgülüyken ana kart",
    KART_OKUNAMADI: "okunamadı", KART_BICIM: "biçim", KART_YETKISIZ: "yetkisiz",
    KART_ERKEN: "erken", KART_SURESI_DOLDU: "süresi doldu", KART_IPTAL: "iptal", KART_KARA: "kara liste",
    KART_KAT: "kat", KART_DND: "rahatsız etmeyin", KART_SAAT_YOK: "saat yok", TEL_SINAMA: "sınama yok",
}

# Telefon anahtarı (bölüm 11): misafir kart kaydının aynısı, sanal UID'yle; sahiplik sınama-yanıtla kanıtlanır.
TEL_ON_EK = b"STT1"           # oturum anahtarı türetme
TEL_YANIT_ON_EK = b"STT2"     # sınama yanıtı
SINAMA_UZ = 16
TEL_ISTEK_UZ = 64 + 7 + 8     # kayıt | uid | yanıt
TEL_UID_ON_EK = 0xF5          # StayOn'un verdiği sanal UID'lerin ilk baytı (fiziksel DESFire UID'leri 0x04)



@dataclass(frozen=True)
class Kayit:
    tur: int
    adet: int
    kart_id: int
    baslangic: int
    bitis: int
    seri: int
    macler: tuple[bytes, ...] = ()   # misafir
    kat_maskesi: int = 0             # personel / ana
    mac: bytes = b""                 # personel / ana


@dataclass
class KartDurumu:
    """Kilidin kartla ilgili kalıcı durumu (kalici_kayit v2'de saklanır)."""
    min_seri: int = 0
    kat: int = 0
    kara: list[tuple[int, int]] = field(default_factory=list)   # (kart_id, bitis)


def _baslik(tur: int, adet: int, kart_id: int, baslangic: int, bitis: int, seri: int) -> bytes:
    return struct.pack("<BBBBIIII", KAYIT_SURUM, tur, adet, 0, kart_id, baslangic, bitis, seri)


def _mac(anahtar: bytes, uid: bytes, govde: bytes) -> bytes:
    return cmac(anahtar, ON_EK + uid + govde)[:MAC_UZ]


def _sinir(uid: bytes, kart_id: int, baslangic: int, bitis: int, seri: int) -> None:
    if len(uid) != 7:
        raise ValueError("UID 7 bayt olmalı")
    for d in (kart_id, baslangic, bitis, seri):
        if not 0 <= d < 2**32:
            raise ValueError("alan sınır dışında")
    if bitis <= baslangic:
        raise ValueError("bitiş başlangıçtan sonra olmalı")


def misafir_paketle(uid: bytes, kart_id: int, baslangic: int, bitis: int, seri: int,
                    kilit_anahtarlari: list[bytes]) -> bytes:
    """kilit_anahtarlari[0] odanın kilidi (seri burada denetlenir), sonrakiler ortak kapılar."""
    _sinir(uid, kart_id, baslangic, bitis, seri)
    if not 1 <= len(kilit_anahtarlari) <= MISAFIR_EN_COK or any(len(k) != 16 for k in kilit_anahtarlari):
        raise ValueError("1–5 adet 16 baytlık kilit anahtarı gerekir")
    b = _baslik(TUR_MISAFIR, len(kilit_anahtarlari), kart_id, baslangic, bitis, seri)
    macler = b"".join(_mac(k, uid, b + bytes([i])) for i, k in enumerate(kilit_anahtarlari))
    return (b + macler).ljust(KAYIT_UZ, b"\x00")


def personel_paketle(uid: bytes, tur: int, kart_id: int, baslangic: int, bitis: int, kat_maskesi: int,
                     k_per: bytes) -> bytes:
    _sinir(uid, kart_id, baslangic, bitis, 0)
    if tur not in (TUR_PERSONEL, TUR_ANA) or not 0 <= kat_maskesi < 2**64 or len(k_per) != 16:
        raise ValueError("tür, kat maskesi ya da K_per geçersiz")
    govde = _baslik(tur, 0, kart_id, baslangic, bitis, 0) + struct.pack("<Q", kat_maskesi)
    return (govde + _mac(k_per, uid, govde)).ljust(KAYIT_UZ, b"\x00")


def coz(kayit: bytes) -> Kayit | None:
    """İmzaya bakmadan biçimi çözer; bozuksa None. Kullanılmayan baytlar sıfır olmalı."""
    if len(kayit) != KAYIT_UZ:
        return None
    surum, tur, adet, ayrik, kart_id, bas, bit, seri = struct.unpack_from("<BBBBIIII", kayit)
    if surum != KAYIT_SURUM or ayrik != 0 or bit <= bas:
        return None
    if tur == TUR_MISAFIR:
        son = BASLIK_UZ + MAC_UZ * adet
        if not 1 <= adet <= MISAFIR_EN_COK or any(kayit[son:]):
            return None
        macler = tuple(kayit[BASLIK_UZ + MAC_UZ * i:BASLIK_UZ + MAC_UZ * (i + 1)] for i in range(adet))
        return Kayit(tur, adet, kart_id, bas, bit, seri, macler=macler)
    if tur in (TUR_PERSONEL, TUR_ANA):
        son = BASLIK_UZ + 8 + MAC_UZ
        if adet != 0 or seri != 0 or any(kayit[son:]):
            return None
        maske = struct.unpack_from("<Q", kayit, BASLIK_UZ)[0]
        return Kayit(tur, 0, kart_id, bas, bit, 0, kat_maskesi=maske, mac=kayit[BASLIK_UZ + 8:son])
    return None


def karar(uid: bytes, kayit: bytes, kilit_anahtari: bytes, k_per: bytes, saat: int, durum: KartDurumu,
          dnd: bool, surgu: bool = False) -> tuple[int, int]:
    """Kilidin kart kararı: (sonuç kodu, yeni min_seri).

    Sıra: biçim → imza → kara liste → saat → süre → (misafir, oda girişi) seri → (personel/ana) kat →
    (personel) DND → (misafir/personel) sürgü. Sürgülüyken seri ilerlemez; ana kart sürgüde de kabul edilir (ANA_SURGULU).
    Odanın kilidinde geçerli misafir kartının serisi min_seri'den büyükse min_seri ona çıkar:
    yeni basılan kart eski kartı ilk kullanımda iptal eder. Ortak kapılarda seri denetlenmez.
    """
    k = coz(kayit)
    if k is None or len(uid) != 7:
        return KART_BICIM, durum.min_seri
    sira = -1
    if k.tur == TUR_MISAFIR:
        baslik = kayit[:BASLIK_UZ]
        for i, m in enumerate(k.macler):
            if _esit(_mac(kilit_anahtari, uid, baslik + bytes([i])), m):
                sira = i
                break
        if sira < 0:
            return KART_YETKISIZ, durum.min_seri
    elif not _esit(_mac(k_per, uid, kayit[:BASLIK_UZ + 8]), k.mac):
        return KART_YETKISIZ, durum.min_seri
    if any(kid == k.kart_id for kid, _ in durum.kara):
        return KART_KARA, durum.min_seri
    if saat == 0:
        return KART_SAAT_YOK, durum.min_seri
    if saat < k.baslangic:
        return KART_ERKEN, durum.min_seri
    if saat >= k.bitis:
        return KART_SURESI_DOLDU, durum.min_seri
    if k.tur == TUR_MISAFIR:
        if sira == 0 and k.seri < durum.min_seri:
            return KART_IPTAL, durum.min_seri
        if surgu:
            return SURGULU, durum.min_seri
        return ACILDI, k.seri if sira == 0 else durum.min_seri
    if not (k.kat_maskesi >> durum.kat) & 1:
        return KART_KAT, durum.min_seri
    if k.tur == TUR_PERSONEL and dnd:
        return KART_DND, durum.min_seri
    if surgu:
        return (ANA_SURGULU if k.tur == TUR_ANA else SURGULU), durum.min_seri
    return ACILDI, durum.min_seri


# ---- Telefon anahtarı (bölüm 11) ----------------------------------------------------------------------------

def telefon_oturum_anahtari(kilit_anahtari: bytes, uid: bytes, kayit: bytes) -> bytes:
    """K_tel = CMAC(kilit anahtarı, "STT1" | uid(7) | başlık(20)). StayOn her kapı için telefona verir; kilit
    kendi anahtarından aynısını türetir. Kilidin anahtarı telefona hiç gitmez."""
    if len(kilit_anahtari) != 16 or len(uid) != 7 or len(kayit) < BASLIK_UZ:
        raise ValueError("anahtar 16, UID 7 bayt, kayıt en az başlık kadar olmalı")
    return cmac(kilit_anahtari, TEL_ON_EK + uid + kayit[:BASLIK_UZ])


def telefon_yaniti(k_tel: bytes, sinama: bytes, kayit: bytes) -> bytes:
    return cmac(k_tel, TEL_YANIT_ON_EK + sinama + kayit)[:MAC_UZ]


def telefon_istegi(kayit: bytes, uid: bytes, k_tel: bytes, sinama: bytes) -> bytes:
    """Telefonun kilidin `telefon` niteliğine yazdığı 79 bayt."""
    return kayit + uid + telefon_yaniti(k_tel, sinama, kayit)


def telefon_karar(istek: bytes, sinama: bytes | None, kilit_anahtari: bytes, k_per: bytes, saat: int,
                  durum: KartDurumu, dnd: bool, surgu: bool = False) -> tuple[int, int]:
    """Kilidin telefon kararı: sınama → biçim → yalnız misafir → yanıt → kart kararının aynısı (bölüm 6)."""
    if sinama is None or len(sinama) != SINAMA_UZ:
        return TEL_SINAMA, durum.min_seri
    if len(istek) != TEL_ISTEK_UZ:
        return KART_BICIM, durum.min_seri
    kayit, uid, yanit = istek[:KAYIT_UZ], istek[KAYIT_UZ:KAYIT_UZ + 7], istek[KAYIT_UZ + 7:]
    k = coz(kayit)
    if k is None:
        return KART_BICIM, durum.min_seri
    if k.tur != TUR_MISAFIR:
        return KART_YETKISIZ, durum.min_seri
    k_tel = telefon_oturum_anahtari(kilit_anahtari, uid, kayit)
    if not _esit(telefon_yaniti(k_tel, sinama, kayit), yanit):
        return KART_YETKISIZ, durum.min_seri
    return karar(uid, kayit, kilit_anahtari, k_per, saat, durum, dnd, surgu)


# ---- İmzalı BLE ayarlarının kart durumuna etkisi (islem 3–6, dogrula ACILDI dedikten sonra) ---------------------

def kara_ekle(durum: KartDurumu, kart_id: int, bitis: int, saat: int) -> None:
    """Varsa bitişi günceller. Dolunca önce süresi geçmişler atılır, yine doluysa bitişi en erken olan."""
    for i, (kid, _) in enumerate(durum.kara):
        if kid == kart_id:
            durum.kara[i] = (kart_id, bitis)
            return
    if len(durum.kara) >= KARA_KAPASITE and saat:
        durum.kara[:] = [g for g in durum.kara if g[1] > saat]
    if len(durum.kara) >= KARA_KAPASITE:
        en_erken = min(range(len(durum.kara)), key=lambda j: (durum.kara[j][1], j))
        del durum.kara[en_erken]
    durum.kara.append((kart_id, bitis))


def ayar_uygula(durum: KartDurumu, islem: int, veri: bytes, saat: int) -> None:
    """Doğrulanmış komutun etkisi. `saat` komut kabul edildikten sonraki kilit saatidir."""
    if islem == ISLEM_SERI:
        durum.min_seri = max(durum.min_seri, struct.unpack("<I", veri)[0])
    elif islem == ISLEM_KARA_EKLE:
        for j in range(0, len(veri), 8):
            kid, bit = struct.unpack_from("<II", veri, j)
            kara_ekle(durum, kid, bit, saat)
    elif islem == ISLEM_KARA_TEMIZLE:
        durum.kara.clear()
    elif islem == ISLEM_KAT:
        durum.kat = veri[0]


def kara_verisi(girdiler: list[tuple[int, int]]) -> bytes:
    return b"".join(struct.pack("<II", kid, bit) for kid, bit in girdiler)


def seri_verisi(seri: int) -> bytes:
    return struct.pack("<I", seri)


# ── Kart olayı (Protokol.md bölüm 5): kilidin olay yayınında BTHome ham veri nesnesi 0x54 ──
BTHOME_UUID = 0xFCD2
BTHOME_BILGI_SIFRELI = 0x41
BTHOME_HAM = 0x54
KART_OLAYI_UZ = 7          # olay_no(2) | kod(1) | kart_id(4)


def kart_olayi_paketle(no: int, kod: int, kart_id: int) -> bytes:
    return struct.pack("<HBI", no, kod, kart_id)


def kart_olayi_coz(veri: bytes) -> tuple[int, int, int] | None:
    if len(veri) != KART_OLAYI_UZ:
        return None
    no, kod, kart_id = struct.unpack("<HBI", veri)
    return (no, kod, kart_id) if no else None


def kart_olayi_metni(no: int, kod: int, kart_id: int) -> str:
    """RCU'nun oda durumunda yayınladığı `kilit_kart` alanı: "<olay_no>:<kod>:<kart_id>"."""
    return f"{no}:{kod}:{kart_id}"


def kart_olayi_metni_coz(metin: str) -> tuple[int, int, int] | None:
    parca = str(metin or "").split(":")
    if len(parca) != 3 or not all(p.isdigit() for p in parca):
        return None
    no, kod, kart_id = (int(p) for p in parca)
    if not (1 <= no <= 0xFFFF and kod <= 255 and kart_id <= 0xFFFFFFFF):
        return None
    return no, kod, kart_id


def olay_paketi(mac: bytes, anahtar: bytes, pil: int, kapi_acik: bool | None, surgu_kilitli: bool, sayac: int,
                kart: tuple[int, int, int] | None = None) -> bytes:
    """Kilidin şifreli BTHome hizmet verisi (UUID'siz): bilgi | şifreli nesneler | sayaç(4) | MIC(4).
    mac görünen sırayla. kart = (olay_no, kod, kart_id); no 0 ya da None ise nesne eklenmez.
    kapi_acik None: kilidin kapı kaynağı ayarsız, 0x1A nesnesi yok."""
    from cryptography.hazmat.primitives.ciphers.aead import AESCCM
    kapi = b"" if kapi_acik is None else bytes([0x1A, 1 if kapi_acik else 0])
    nesneler = bytes([0x01, min(pil, 100)]) + kapi + bytes([0x20, 0 if surgu_kilitli else 1])
    if kart and kart[0]:
        nesneler += bytes([BTHOME_HAM, KART_OLAYI_UZ]) + kart_olayi_paketle(*kart)
    s = struct.pack("<I", sayac)
    nonce = mac + struct.pack("<H", BTHOME_UUID) + bytes([BTHOME_BILGI_SIFRELI]) + s
    sifreli = AESCCM(anahtar, tag_length=4).encrypt(nonce, nesneler, None)
    return bytes([BTHOME_BILGI_SIFRELI]) + sifreli[:-4] + s + sifreli[-4:]
