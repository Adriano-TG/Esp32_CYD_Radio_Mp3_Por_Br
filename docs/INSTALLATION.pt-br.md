# Instala??o (pt-BR)

**Idioma / Language: Portugu?s (BR) | [English](INSTALLATION.md) | [Deutsch](INSTALLATION.de.md)**

[CYD-Radio](../README.md) > [Documenta??o](../README.md#documentacao) > Instala??o

## O que voc? precisa

- Placa **ESP32-2432S028R** (CYD), preferencialmente com controlador ILI9341 (testado).
- Cabo USB com dados.
- Wi-Fi 2,4 GHz.
- Caixa de som/fone Bluetooth **ou** m?dulo DAC (PCM5102).

## Gravar firmware (ESP-IDF)

No Windows (PowerShell), com ESP-IDF 5.5 instalado:

```powershell
$env:IDF_TOOLS_PATH="C:\esp\espressif"
$env:IDF_PYTHON_ENV_PATH="C:\esp\espressif\python_env\idf5.5_py3.11_env"
cd C:\esp\esp-idf
. .\export.ps1
cd "F:\esp32 cyd_MP3\CYD-Radio\radio"
idf.py -p COM5 flash monitor
```

> Ajuste a porta COM conforme seu PC.

## Primeira configura??o

1. Ligue a placa e toque em **Ajustar Wi-Fi**.
2. Conecte o celular/PC na rede `CYD-Radio` e abra `http://192.168.4.1`.
3. Escolha sua rede Wi-Fi e informe a senha.
4. O r?dio reinicia e conecta.

## Bluetooth

No menu **Bluetooth**, coloque sua caixa/fone em modo de pareamento e selecione o dispositivo.

## Cart?o SD

- Formato: FAT32.
- MP3 na raiz ou em pastas.
- Para importar lista de emissoras pelo SD, use arquivo `radios.txt`/`radios.m3u`/`radios.m3u8` na raiz (veja [Interface web](WEB-INTERFACE.pt-br.md)).

## Observa??es

- HTTPS de stream funciona apenas na sa?da DAC.
- O projeto original tamb?m documenta instala??o por web flasher/esptool: veja [INSTALLATION.md](INSTALLATION.md).
