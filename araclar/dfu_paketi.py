"""Derlenmiş kilit yazılımından USB yükleme paketi (DFU .zip) üretir.

    pio run -e <ortam>
    python araclar/dfu_paketi.py <ortam>            → kilit-<ortam>-<tarih>.zip

Paket gateway ayarlar sayfasında Kurulum › Kapı kilidi kartı › "Paket yükle" ile yüklenir; gateway kartlara
Adafruit önyükleyicisi üzerinden (adafruit-nrfutil dfu serial) yükler. Önyükleyicisi olmayan kart (nRF52840-DK,
J-Link) bu paketi kullanamaz; ona `pio run -e dk -t upload`.

PlatformIO'nun araç zinciri (arm-none-eabi-objcopy) ve tool-adafruit-nrfutil paketi kullanılır; ikisi ilk
derlemede iner. SoftDevice kimliği kart tanımından okunur (Adafruit çekirdeği 1.x: S140 6.1.1 = 0x00B6).
"""
from __future__ import annotations

import datetime as _dt
import json
import os
import subprocess
import sys
from pathlib import Path

KOK = Path(__file__).resolve().parent.parent
PIO = Path(os.environ.get("PLATFORMIO_CORE_DIR", Path.home() / ".platformio"))


def sd_kimligi(ortam: str) -> str:
    """platformio.ini'deki kart → platformun kart tanımı → build.softdevice.sd_fwid."""
    import configparser
    ini = configparser.ConfigParser()
    ini.read(KOK / "platformio.ini", encoding="utf-8")
    kart = ini[f"env:{ortam}"]["board"].split(";")[0].strip()
    for tanim in (PIO / "platforms").glob(f"*/boards/{kart}.json"):
        return json.loads(tanim.read_text(encoding="utf-8"))["build"]["softdevice"]["sd_fwid"]
    raise SystemExit(f"{kart} kart tanımı bulunamadı (önce: pio run -e {ortam})")


def main(argv: list[str]) -> int:
    ortam = argv[1] if len(argv) > 1 else "dk"
    derleme = KOK / ".pio" / "build" / ortam
    elf = derleme / "firmware.elf"
    if not elf.exists():
        raise SystemExit(f"{elf} yok: önce 'pio run -e {ortam}'")
    objcopy = next((PIO / "packages" / "toolchain-gccarmnoneeabi" / "bin").glob("arm-none-eabi-objcopy*"), None)
    nrfutil = PIO / "packages" / "tool-adafruit-nrfutil"
    if objcopy is None or not (nrfutil / "adafruit-nrfutil.py").exists():
        raise SystemExit("PlatformIO araç zinciri ya da tool-adafruit-nrfutil yok (önce: pio run -e " + ortam + ")")
    hex_ = derleme / "firmware.hex"
    subprocess.run([str(objcopy), "-O", "ihex", str(elf), str(hex_)], check=True)
    cikti = KOK / f"kilit-{ortam}-{_dt.date.today().isoformat()}.zip"
    ortam_degiskenleri = {**os.environ, "PYTHONPATH": str(nrfutil / "site-packages")}
    subprocess.run([sys.executable, str(nrfutil / "adafruit-nrfutil.py"), "dfu", "genpkg", "--dev-type", "0x0052",
                    "--sd-req", sd_kimligi(ortam), "--application", str(hex_), str(cikti)],
                   check=True, env=ortam_degiskenleri)
    print(f"{cikti.name} hazır. Gateway › Kurulum › Kapı kilidi kartı › Paket yükle.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
