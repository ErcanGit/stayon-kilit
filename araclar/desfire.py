"""MIFARE DESFire EV2/EV3 — StayOn kartının ihtiyacı kadarı (docs/Protokol.md bölüm 7).

Kilit (okuma), kart yazıcı (yazma) ve testlerdeki sanal kart aynı tanımı kullanır:

- Anahtar türetme: NXP AN10922, AES-128. Girdi = UID (7) + AID (3) + "StayOn" (6) = 16 bayt; CMAC girdisi
  0x01 + girdi (17 bayt). Standart CMAC'ın son blok dolgusu bu uzunlukta AN10922'nin 32 baytlık dolgusuyla aynıdır.
- Kimlik doğrulama: AuthenticateEV2First (0x71); oturum anahtarları SV1/SV2 ile CMAC'tan.
- Güvenli mesajlaşma (EV2): komut sayacı, TI, şifreli (CommMode.Full) ya da yalnız MAC'li veri; MAC'in tek
  sıradaki 8 baytı (MACt).
- Komutlar ISO 7816-4 kılıfında gider: 90 INS 00 00 Lc veri 00 → yanıt veri 91 durum.

ÖNEMLİ: Bu dosya NXP belgelerinden yazıldı; okuyucu, yazıcı ve sanal kart birbiriyle tutarlıdır ama gerçek bir
DESFire EV3 kartla henüz denenmedi. İlk gerçek kartta (F1 masa denemesi) uyumsuzluk çıkarsa düzeltme önce
burada yapılır, vektörler yeniden üretilir, kilit (lib/kilit_protokol/src/desfire.*) aynı vektörlerle izler.
"""
import os
import struct
from dataclasses import dataclass, field

from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
from cryptography.hazmat.primitives.ciphers.algorithms import AES
from cryptography.hazmat.primitives.cmac import CMAC

# StayOn uygulaması
AID = bytes([0x53, 0x54, 0x4B])      # kart üzerinde bu sırayla (LSB önce gönderilir)
SISTEM_KIMLIGI = b"StayOn"
DOSYA_NO = 0x01
DOSYA_UZ = 64
ANAHTAR_UYGULAMA = 0                 # uygulama ana anahtarı: yalnız StayOn / kart yazıcı
ANAHTAR_OKUMA = 1                    # okuma anahtarı: kilitler
ANAHTAR_SURUMU = 0x01
ANAHTAR_AYARI_1 = 0x0B               # ana anahtar değişebilir, liste serbest, oluştur/sil ana anahtarla, ayar değişebilir
ANAHTAR_AYARI_2 = 0x82               # AES, 2 anahtar
ERISIM = 0x1000                      # okuma: anahtar 1; yazma, okuma-yazma, değiştirme: anahtar 0
ILETISIM_TAM = 0x03                  # CommMode.Full

# Komutlar
SELECT = 0x5A
AUTH_EV2_FIRST = 0x71
EK_CERCEVE = 0xAF
CREATE_APP = 0xCA
CREATE_STD = 0xCD
CHANGE_KEY = 0xC4
READ_DATA = 0xAD
WRITE_DATA = 0x8D

# Durum kodları
TAMAM = 0x00
EK = 0xAF
YETKI_YOK = 0x9D
KIMLIK_HATASI = 0xAE
UZUNLUK_HATASI = 0x7E
BUTUNLUK_HATASI = 0x1E
UYGULAMA_YOK = 0xA0
ZATEN_VAR = 0xDE
DOSYA_YOK = 0xF0
SINIR_HATASI = 0xBE
KOMUT_HATASI = 0x1C


class DesfireHatasi(Exception):
    def __init__(self, ileti: str, durum: int | None = None):
        super().__init__(ileti if durum is None else f"{ileti} (durum {durum:02X})")
        self.durum = durum


# ---- Temel şifre işlevleri -------------------------------------------------------------------------------------

def _ecb(anahtar: bytes, blok: bytes) -> bytes:
    e = Cipher(algorithms.AES(anahtar), modes.ECB()).encryptor()
    return e.update(blok) + e.finalize()


def cbc_sifrele(anahtar: bytes, iv: bytes, veri: bytes) -> bytes:
    e = Cipher(algorithms.AES(anahtar), modes.CBC(iv)).encryptor()
    return e.update(veri) + e.finalize()


def cbc_coz(anahtar: bytes, iv: bytes, veri: bytes) -> bytes:
    d = Cipher(algorithms.AES(anahtar), modes.CBC(iv)).decryptor()
    return d.update(veri) + d.finalize()


def cmac(anahtar: bytes, veri: bytes) -> bytes:
    c = CMAC(AES(anahtar))
    c.update(veri)
    return c.finalize()


def mact(anahtar: bytes, veri: bytes) -> bytes:
    """EV2 MAC: CMAC'ın 1, 3, 5 … 15. baytları (8 bayt)."""
    return cmac(anahtar, veri)[1::2]


def dolgu(veri: bytes) -> bytes:
    """ISO/IEC 9797-1 yöntem 2: 0x80 ve sıfırlar; tam blokta da bir blok eklenir."""
    return veri + b"\x80" + b"\x00" * ((15 - len(veri)) % 16)


def dolgu_kaldir(veri: bytes) -> bytes | None:
    i = len(veri) - 1
    while i >= 0 and veri[i] == 0:
        i -= 1
    if i < 0 or veri[i] != 0x80 or len(veri) - i > 16:
        return None
    return veri[:i]


def crc32_desfire(veri: bytes) -> bytes:
    """DESFire CRC32: başlangıç 0xFFFFFFFF, son tersleme yok (JAMCRC), küçük uçlu."""
    c = 0xFFFFFFFF
    for b in veri:
        c ^= b
        for _ in range(8):
            c = (c >> 1) ^ (0xEDB88320 & -(c & 1))
    return struct.pack("<I", c & 0xFFFFFFFF)


def sola_dondur(b: bytes) -> bytes:
    return b[1:] + b[:1]


def turet(ana: bytes, uid: bytes, aid: bytes = AID, sistem: bytes = SISTEM_KIMLIGI) -> bytes:
    """AN10922 AES-128 kart anahtarı türetme (UID 7 bayt). Girdi 31 baytı geçmez: CMAC dolgusu AN10922'ninkiyle aynı."""
    if len(ana) != 16 or len(uid) != 7 or len(aid) != 3 or len(uid + aid + sistem) > 31:
        raise ValueError("ana anahtar 16, UID 7, AID 3 bayt olmalı")
    return cmac(ana, b"\x01" + uid + aid + sistem)


def oturum_anahtarlari(anahtar: bytes, rnd_a: bytes, rnd_b: bytes) -> tuple[bytes, bytes]:
    """(KSesAuthENC, KSesAuthMAC). RndA[15] = rnd_a[0] (en anlamlı bayt önce)."""
    ortak = rnd_a[0:2] + bytes(x ^ y for x, y in zip(rnd_a[2:8], rnd_b[0:6])) + rnd_b[6:16] + rnd_a[8:16]
    sv1 = bytes([0xA5, 0x5A, 0x00, 0x01, 0x00, 0x80]) + ortak
    sv2 = bytes([0x5A, 0xA5, 0x00, 0x01, 0x00, 0x80]) + ortak
    return cmac(anahtar, sv1), cmac(anahtar, sv2)


@dataclass
class Oturum:
    """EV2 güvenli mesajlaşma durumu (iki taraf için aynı)."""
    enc: bytes
    mac: bytes
    ti: bytes
    sayac: int = 0

    def _ctr(self, n: int | None = None) -> bytes:
        return struct.pack("<H", self.sayac if n is None else n)

    def iv_komut(self) -> bytes:
        return _ecb(self.enc, b"\xA5\x5A" + self.ti + self._ctr() + b"\x00" * 8)

    def iv_yanit(self) -> bytes:
        """Komut sayacı ilerledikten sonra çağrılır."""
        return _ecb(self.enc, b"\x5A\xA5" + self.ti + self._ctr() + b"\x00" * 8)

    def komut_mac(self, ins: int, baslik: bytes, veri: bytes) -> bytes:
        return mact(self.mac, bytes([ins]) + self._ctr() + self.ti + baslik + veri)

    def yanit_mac(self, durum: int, veri: bytes) -> bytes:
        return mact(self.mac, bytes([durum]) + self._ctr() + self.ti + veri)


# ---- Okuyucu tarafı (kilit ve kart yazıcı) ---------------------------------------------------------------------

def apdu(ins: int, veri: bytes = b"") -> bytes:
    return bytes([0x90, ins, 0x00, 0x00]) + (bytes([len(veri)]) + veri if veri else b"") + b"\x00"


def yanit_coz(y: bytes) -> tuple[int, bytes]:
    if len(y) < 2 or y[-2] != 0x91:
        raise DesfireHatasi("geçersiz yanıt")
    return y[-1], y[:-2]


class Okuyucu:
    """`aktar(apdu) -> yanıt` üzerinden DESFire konuşur. Kilit yalnız `uygulama_sec`, `dogrula`, `oku` kullanır."""

    def __init__(self, aktar, rastgele=os.urandom):
        self.aktar = aktar
        self.rastgele = rastgele
        self.oturum: Oturum | None = None

    def _gonder(self, ins: int, veri: bytes = b"", beklenen=(TAMAM,)) -> tuple[int, bytes]:
        durum, govde = yanit_coz(self.aktar(apdu(ins, veri)))
        if durum not in beklenen:
            raise DesfireHatasi(f"komut {ins:02X} reddedildi", durum)
        return durum, govde

    def uygulama_sec(self, aid: bytes) -> None:
        self.oturum = None
        self._gonder(SELECT, aid)

    def dogrula(self, anahtar_no: int, anahtar: bytes) -> None:
        """AuthenticateEV2First."""
        self.oturum = None
        _, e_rnd_b = self._gonder(AUTH_EV2_FIRST, bytes([anahtar_no, 0x00]), beklenen=(EK,))
        if len(e_rnd_b) != 16:
            raise DesfireHatasi("RndB uzunluğu")
        rnd_b = cbc_coz(anahtar, b"\x00" * 16, e_rnd_b)
        rnd_a = self.rastgele(16)
        _, cevap = self._gonder(EK_CERCEVE, cbc_sifrele(anahtar, b"\x00" * 16, rnd_a + sola_dondur(rnd_b)))
        if len(cevap) != 32:
            raise DesfireHatasi("kimlik doğrulama yanıtı uzunluğu")
        acik = cbc_coz(anahtar, b"\x00" * 16, cevap)
        ti, rnd_a2 = acik[0:4], acik[4:20]
        if rnd_a2 != sola_dondur(rnd_a):
            raise DesfireHatasi("kart RndA'yı doğrulamadı")
        enc, mac = oturum_anahtarlari(anahtar, rnd_a, rnd_b)
        self.oturum = Oturum(enc, mac, ti)

    def _tam_komut(self, ins: int, baslik: bytes, acik_veri: bytes, yanit_sifreli: bool) -> bytes:
        o = self.oturum
        if o is None:
            raise DesfireHatasi("oturum yok")
        sifreli = cbc_sifrele(o.enc, o.iv_komut(), dolgu(acik_veri)) if acik_veri else b""
        m = o.komut_mac(ins, baslik, sifreli)
        durum, govde = yanit_coz(self.aktar(apdu(ins, baslik + sifreli + m)))
        if durum != TAMAM:
            self.oturum = None
            raise DesfireHatasi(f"komut {ins:02X} reddedildi", durum)
        o.sayac = (o.sayac + 1) & 0xFFFF
        if len(govde) < 8:
            raise DesfireHatasi("yanıt MAC'i yok")
        veri, gelen_mac = govde[:-8], govde[-8:]
        if o.yanit_mac(durum, veri) != gelen_mac:
            self.oturum = None
            raise DesfireHatasi("yanıt MAC'i tutmadı")
        if not yanit_sifreli or not veri:
            return veri
        acik = dolgu_kaldir(cbc_coz(o.enc, o.iv_yanit(), veri))
        if acik is None:
            raise DesfireHatasi("yanıt dolgusu bozuk")
        return acik

    def oku(self, dosya: int, konum: int, uz: int) -> bytes:
        """ReadData, CommMode.Full."""
        baslik = bytes([dosya]) + konum.to_bytes(3, "little") + uz.to_bytes(3, "little")
        veri = self._tam_komut(READ_DATA, baslik, b"", yanit_sifreli=True)
        if len(veri) != uz:
            raise DesfireHatasi("okunan uzunluk")
        return veri

    # ---- Yalnız kart yazıcı ----
    def yaz(self, dosya: int, konum: int, veri: bytes) -> None:
        baslik = bytes([dosya]) + konum.to_bytes(3, "little") + len(veri).to_bytes(3, "little")
        self._tam_komut(WRITE_DATA, baslik, veri, yanit_sifreli=False)

    def uygulama_olustur(self, aid: bytes) -> bool:
        """Kart düzeyinde (oturumsuz). Uygulama zaten varsa False."""
        durum, _ = self._gonder(CREATE_APP, aid + bytes([ANAHTAR_AYARI_1, ANAHTAR_AYARI_2]), beklenen=(TAMAM, ZATEN_VAR))
        return durum == TAMAM

    def dosya_olustur(self, dosya: int, uz: int) -> None:
        """CreateStdDataFile, CommMode.MAC (oturumla)."""
        o = self.oturum
        veri = bytes([dosya, ILETISIM_TAM]) + struct.pack("<H", ERISIM) + uz.to_bytes(3, "little")
        m = o.komut_mac(CREATE_STD, b"", veri)
        durum, govde = yanit_coz(self.aktar(apdu(CREATE_STD, veri + m)))
        if durum != TAMAM:
            self.oturum = None
            raise DesfireHatasi("dosya oluşturulamadı", durum)
        o.sayac = (o.sayac + 1) & 0xFFFF
        if govde != o.yanit_mac(durum, b""):
            self.oturum = None
            raise DesfireHatasi("yanıt MAC'i tutmadı")

    def anahtar_degistir(self, anahtar_no: int, yeni: bytes, eski: bytes, dogrulanan_no: int) -> None:
        """ChangeKey. Doğrulanan anahtar değişirse oturum biter (kart MAC'siz döner)."""
        o = self.oturum
        if anahtar_no == dogrulanan_no:
            acik = yeni + bytes([ANAHTAR_SURUMU])
        else:
            acik = bytes(x ^ y for x, y in zip(yeni, eski)) + bytes([ANAHTAR_SURUMU]) + crc32_desfire(yeni)
        baslik = bytes([anahtar_no])
        sifreli = cbc_sifrele(o.enc, o.iv_komut(), dolgu(acik))
        m = o.komut_mac(CHANGE_KEY, baslik, sifreli)
        durum, govde = yanit_coz(self.aktar(apdu(CHANGE_KEY, baslik + sifreli + m)))
        if durum != TAMAM:
            self.oturum = None
            raise DesfireHatasi("anahtar değiştirilemedi", durum)
        if anahtar_no == dogrulanan_no:
            self.oturum = None
            return
        o.sayac = (o.sayac + 1) & 0xFFFF
        if govde != o.yanit_mac(durum, b""):
            self.oturum = None
            raise DesfireHatasi("yanıt MAC'i tutmadı")


def kart_yaz(okuyucu: Okuyucu, uygulama_anahtari: bytes, okuma_anahtari: bytes, kayit: bytes) -> str:
    """Kartı hazırlar ya da yeniden yazar. Dönüş: "yeni" (boş karta uygulama kuruldu) ya da "yeniden".

    Anahtarlar bu kartın UID'sine türetilmiş olmalıdır (StayOn verir; ana anahtarlar yazıcıya gelmez).
    Boş kart: varsayılan PICC ayarı uygulama oluşturmaya izin verir; yeni uygulamanın anahtarları sıfırdır.
    """
    if len(kayit) != DOSYA_UZ:
        raise ValueError("kayıt 64 bayt olmalı")
    okuyucu.uygulama_sec(b"\x00\x00\x00")
    yeni = okuyucu.uygulama_olustur(AID)
    okuyucu.uygulama_sec(AID)
    if yeni:
        sifir = b"\x00" * 16
        okuyucu.dogrula(ANAHTAR_UYGULAMA, sifir)
        okuyucu.dosya_olustur(DOSYA_NO, DOSYA_UZ)
        okuyucu.anahtar_degistir(ANAHTAR_OKUMA, okuma_anahtari, sifir, ANAHTAR_UYGULAMA)
        okuyucu.anahtar_degistir(ANAHTAR_UYGULAMA, uygulama_anahtari, sifir, ANAHTAR_UYGULAMA)
    okuyucu.dogrula(ANAHTAR_UYGULAMA, uygulama_anahtari)
    okuyucu.yaz(DOSYA_NO, 0, kayit)
    return "yeni" if yeni else "yeniden"


def kart_oku(okuyucu: Okuyucu, okuma_anahtari: bytes) -> bytes:
    """Kilidin yaptığı: uygulamayı seç, okuma anahtarıyla doğrula, 64 baytlık kaydı şifreli oku."""
    okuyucu.uygulama_sec(AID)
    okuyucu.dogrula(ANAHTAR_OKUMA, okuma_anahtari)
    return okuyucu.oku(DOSYA_NO, 0, DOSYA_UZ)


# ---- Sanal kart (testler) --------------------------------------------------------------------------------------

@dataclass
class _Uygulama:
    anahtarlar: list[bytes]
    dosyalar: dict[int, tuple[int, int, bytearray]] = field(default_factory=dict)  # no → (iletişim, erişim, veri)


class SanalKart:
    """Okuyucu ve yazıcının testleri için DESFire EV3 benzetimi (yalnız kullandığımız komutlar).

    UID kopyalanmış bir kart da benzetilebilir: aynı UID, ama uygulama ya da anahtar yok.
    """

    def __init__(self, uid: bytes, rastgele=os.urandom):
        self.uid = uid
        self.rastgele = rastgele
        self.uygulamalar: dict[bytes, _Uygulama] = {}
        self.secili: bytes = b"\x00\x00\x00"
        self.oturum: Oturum | None = None
        self.dogrulanan: int | None = None
        self._bekleyen: tuple | None = None  # kimlik doğrulamanın ilk adımı

    def _y(self, durum: int, veri: bytes = b"") -> bytes:
        return veri + bytes([0x91, durum])

    def _hata(self, durum: int) -> bytes:
        self.oturum = None
        self.dogrulanan = None
        return self._y(durum)

    def __call__(self, a: bytes) -> bytes:
        if len(a) < 5 or a[0] != 0x90 or a[2:4] != b"\x00\x00":
            return self._y(KOMUT_HATASI)
        ins = a[1]
        veri = a[5:5 + a[4]] if len(a) > 5 else b""
        if ins != EK_CERCEVE:
            bekleyen, self._bekleyen = self._bekleyen, None
        else:
            bekleyen = self._bekleyen
            self._bekleyen = None
        if ins == SELECT:
            if len(veri) != 3 or (veri != b"\x00\x00\x00" and veri not in self.uygulamalar):
                return self._hata(UYGULAMA_YOK)
            self.secili, self.oturum, self.dogrulanan = veri, None, None
            return self._y(TAMAM)
        if ins == CREATE_APP:
            if self.secili != b"\x00\x00\x00" or len(veri) != 5:
                return self._hata(YETKI_YOK)
            if veri[:3] in self.uygulamalar:
                return self._y(ZATEN_VAR)
            self.uygulamalar[veri[:3]] = _Uygulama([b"\x00" * 16 for _ in range(veri[4] & 0x0F)])
            return self._y(TAMAM)
        uyg = self.uygulamalar.get(self.secili)
        if uyg is None:
            return self._hata(YETKI_YOK)
        if ins == AUTH_EV2_FIRST:
            if len(veri) < 1 or veri[0] >= len(uyg.anahtarlar):
                return self._hata(KIMLIK_HATASI)
            no = veri[0]
            rnd_b = self.rastgele(16)
            self.oturum, self.dogrulanan = None, None
            self._bekleyen = (no, rnd_b)
            return self._y(EK, cbc_sifrele(uyg.anahtarlar[no], b"\x00" * 16, rnd_b))
        if ins == EK_CERCEVE:
            if bekleyen is None or len(veri) != 32:
                return self._hata(KIMLIK_HATASI)
            no, rnd_b = bekleyen
            k = uyg.anahtarlar[no]
            acik = cbc_coz(k, b"\x00" * 16, veri)
            rnd_a, rnd_b2 = acik[:16], acik[16:]
            if rnd_b2 != sola_dondur(rnd_b):
                return self._hata(KIMLIK_HATASI)
            ti = self.rastgele(4)
            cevap = cbc_sifrele(k, b"\x00" * 16, ti + sola_dondur(rnd_a) + b"\x00" * 12)
            enc, mac = oturum_anahtarlari(k, rnd_a, rnd_b)
            self.oturum, self.dogrulanan = Oturum(enc, mac, ti), no
            return self._y(TAMAM, cevap)
        o = self.oturum
        if o is None:
            return self._hata(YETKI_YOK)
        if len(veri) < 8:
            return self._hata(UZUNLUK_HATASI)
        govde, gelen_mac = veri[:-8], veri[-8:]

        def mac_tut(baslik_uz: int) -> bool:
            return o.komut_mac(ins, govde[:baslik_uz], govde[baslik_uz:]) == gelen_mac

        def tamam(yanit_veri: bytes = b"", sifrele: bool = False) -> bytes:
            o.sayac = (o.sayac + 1) & 0xFFFF
            if sifrele:
                yanit_veri = cbc_sifrele(o.enc, o.iv_yanit(), dolgu(yanit_veri))
            return self._y(TAMAM, yanit_veri + o.yanit_mac(TAMAM, yanit_veri))

        def coz_veri(baslik_uz: int) -> bytes | None:
            s = govde[baslik_uz:]
            if not s or len(s) % 16:
                return None
            return dolgu_kaldir(cbc_coz(o.enc, o.iv_komut(), s))

        if ins == CREATE_STD:
            if not mac_tut(0):
                return self._hata(BUTUNLUK_HATASI)
            if self.dogrulanan != 0 or len(govde) != 7:
                return self._hata(YETKI_YOK)
            no, ilet, erisim, uz = govde[0], govde[1], struct.unpack("<H", govde[2:4])[0], int.from_bytes(govde[4:7], "little")
            if no in uyg.dosyalar:
                return self._hata(ZATEN_VAR)
            uyg.dosyalar[no] = (ilet, erisim, bytearray(uz))
            return tamam()
        if ins == CHANGE_KEY:
            if not mac_tut(1):
                return self._hata(BUTUNLUK_HATASI)
            if self.dogrulanan != 0:
                return self._hata(YETKI_YOK)
            no = govde[0]
            acik = coz_veri(1)
            if acik is None or no >= len(uyg.anahtarlar):
                return self._hata(BUTUNLUK_HATASI)
            if no == self.dogrulanan:
                if len(acik) != 17:
                    return self._hata(BUTUNLUK_HATASI)
                uyg.anahtarlar[no] = acik[:16]
                self.oturum, self.dogrulanan = None, None
                return self._y(TAMAM)
            if len(acik) != 21:
                return self._hata(BUTUNLUK_HATASI)
            yeni = bytes(x ^ y for x, y in zip(acik[:16], uyg.anahtarlar[no]))
            if crc32_desfire(yeni) != acik[17:21]:
                return self._hata(BUTUNLUK_HATASI)
            uyg.anahtarlar[no] = yeni
            return tamam()
        if ins in (READ_DATA, WRITE_DATA):
            if not mac_tut(7):
                return self._hata(BUTUNLUK_HATASI)
            no, konum, uz = govde[0], int.from_bytes(govde[1:4], "little"), int.from_bytes(govde[4:7], "little")
            if no not in uyg.dosyalar:
                return self._hata(DOSYA_YOK)
            ilet, erisim, icerik = uyg.dosyalar[no]
            if konum + uz > len(icerik):
                return self._hata(SINIR_HATASI)
            okuma, yazma, okuma_yazma = erisim >> 12, (erisim >> 8) & 0xF, (erisim >> 4) & 0xF
            if ins == READ_DATA:
                if self.dogrulanan not in (okuma, okuma_yazma):
                    return self._hata(YETKI_YOK)
                return tamam(bytes(icerik[konum:konum + uz]), sifrele=True)
            if self.dogrulanan not in (yazma, okuma_yazma):
                return self._hata(YETKI_YOK)
            acik = coz_veri(7)
            if acik is None or len(acik) != uz:
                return self._hata(BUTUNLUK_HATASI)
            icerik[konum:konum + uz] = acik
            return tamam()
        return self._hata(KOMUT_HATASI)


class Kayitci:
    """Okuyucu ile kart arasındaki APDU'ları kaydeder (test vektörü transkripti)."""

    def __init__(self, kart):
        self.kart = kart
        self.adimlar: list[tuple[bytes, bytes]] = []

    def __call__(self, a: bytes) -> bytes:
        y = self.kart(a)
        self.adimlar.append((a, y))
        return y
