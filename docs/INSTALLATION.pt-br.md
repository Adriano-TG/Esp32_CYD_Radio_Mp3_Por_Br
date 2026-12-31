# Instalação (pt-BR)

**Idioma / Language: Português (BR) | [English](INSTALLATION.md) | [Deutsch](INSTALLATION.de.md)**

[CYD-Radio](../README.md) > [Documentação](../README.md#documentacao) > Instalação

> Esta versão é preparada para gravação manual do `.bin` (sem web flasher). As atualizações seguintes podem ser feitas pela própria interface web do rádio.

## O que você precisa

- Placa **ESP32-2432S028R** (CYD), preferencialmente com controlador ILI9341 (testado).
- Cabo USB com dados.
- Wi-Fi 2,4 GHz.
- Caixa de som/fone Bluetooth **ou** módulo DAC (PCM5102).

## Arquivo para gravar

Após o build, o binário principal fica em:

- `radio/build/cyd_radio.bin` (aplicativo)

Para gravação completa (placa nova), use também:

- `radio/build/bootloader/bootloader.bin` (0x1000)
- `radio/build/partition_table/partition-table.bin` (0x8000)
- `radio/build/ota_data_initial.bin` (0x3F0000)

## Gravar por USB (ESP-IDF / idf.py)

No Windows (PowerShell), com ESP-IDF 5.5 instalado:

```powershell
$env:IDF_TOOLS_PATH="C:\esp\espressif"
$env:IDF_PYTHON_ENV_PATH="C:\esp\espressif\python_env\idf5.5_py3.11_env"
cd C:\esp\esp-idf
. .\export.ps1
cd "C:\caminho\do\projeto\radio"
idf.py -p COM5 flash monitor
```

> Ajuste `COM5` para a porta da sua placa.

## Gravar só o .bin do app (esptool)

Se a placa já tem bootloader/partições corretas, você pode gravar apenas o app:

```powershell
python -m esptool --chip esp32 -p COM5 -b 460800 --before default_reset --after hard_reset write_flash 0x20000 radio\build\cyd_radio.bin
```

## Gravação completa (placa nova / apagada)

```powershell
python -m esptool --chip esp32 -p COM5 -b 460800 --before default_reset --after hard_reset write_flash --flash_mode dio --flash_size 4MB --flash_freq 80m 0x1000 radio\build\bootloader\bootloader.bin 0x8000 radio\build\partition_table\partition-table.bin 0x20000 radio\build\cyd_radio.bin 0x3F0000 radio\build\ota_data_initial.bin
```

## Atualizar via web (OTA)

Depois que o firmware desta versão já estiver instalado:

1. Conecte o PC/celular na mesma rede do rádio.
2. Abra a interface web do rádio (ex.: `http://cyd-radio` ou o IP mostrado no menu Wi-Fi).
3. Vá em **Sistema**.
4. Em **Atualizar firmware**, selecione o arquivo `cyd_radio.bin`.
5. Confirme e aguarde. O rádio grava o firmware e reinicia sozinho.

Observações:
- Não desligue o rádio durante o envio/gravação.
- Use o `cyd_radio.bin` desta mesma versão/projeto.
- As configurações e a lista de emissoras são mantidas (a partição de dados não é apagada).

## Primeira configuração

1. Ligue a placa e toque em **Ajustar Wi-Fi**.
2. Conecte o celular/PC na rede `CYD-Radio` e abra `http://192.168.4.1`.
3. Escolha sua rede Wi-Fi e informe a senha.
4. O rádio reinicia e conecta.

## Bluetooth

No menu **Bluetooth**, coloque sua caixa/fone em modo de pareamento e selecione o dispositivo.

## Cartão SD

- Formato: FAT32.
- MP3 na raiz ou em pastas.
- Para importar lista de emissoras pelo SD, use arquivo `radios.txt`/`radios.m3u`/`radios.m3u8` na raiz (veja [Interface web (pt-BR)](WEB-INTERFACE.pt-br.md)).

## Observações

- HTTPS de stream funciona apenas na saída DAC.
- O projeto original (DIYLAB-DE) documenta outros métodos; aqui a recomendação é gravação por `.bin`/USB e atualização pela web.
