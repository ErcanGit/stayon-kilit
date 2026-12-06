# Protokol testlerini (pio test -e native) gcc kurmadan Docker içinde çalıştırır.
# Kullanım (depo kökünde):  powershell -ExecutionPolicy Bypass -File araclar\native-test-docker.ps1
$ErrorActionPreference = "Stop"
$kok = (Resolve-Path "$PSScriptRoot\..").Path
docker run --rm -v "${kok}:/src" -v stayon-kilit-pio:/root/.platformio -w /src python:3.12 `
  sh -c "pip install -q platformio && pio test -e native"
exit $LASTEXITCODE
