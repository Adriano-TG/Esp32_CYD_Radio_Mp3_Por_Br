# Changelog

[CYD-Radio](README.md) > Changelog

> Registro de altera??es desta adapta??o por Adriano Tavares, baseado no projeto original CYD-Radio (DIYLAB-DE).

A version is named after the day of its release: `v<year>.<month>.<day>`, with a further number if there is more than one release on the same day. Upstream releases: [DIYLAB-DE/CYD-Radio](https://github.com/DIYLAB-DE/CYD-Radio/releases).


## Adapta??o pt-BR / CYD (Adriano Tavares)

Adapta??o desta c?pia para o ESP32-2432S028R (CYD), com foco em uso em portugu?s do Brasil.

### Altera??es principais

- Interface, logs e console serial em pt-BR (com ingl?s como idioma alternativo).
- Lista padr?o com 70 emissoras brasileiras (HTTP/MP3), priorizando emissoras do Cear?.
- Otimiza??es/ajustes para o CYD (tela ST7789/ILI9341, perfis de placa e fluxo de uso local).
- Nova op??o para **adicionar emissora digitando** (interface web e console `adicionar POSICAO | NOME | URL`).
- Nova op??o para **importar/adicionar emissoras pelo cart?o SD** (`radios.txt`/`radios.m3u`/`radios.m3u8`, via interface web "Do cart?o SD" e console `importar`), com pr?-visualiza??o/confirma??o na web e mesclagem segura (preserva favoritas ao atualizar URL existente).
- Documenta??o revisada com cr?ditos ao projeto original DIYLAB-DE.

## v26.12.29

First public version. It is made for the "Cheap Yellow Display" ESP32-2432S028R with 2.8 inch display, touchscreen and the display controller ILI9341, and has only been tested on this board.

### What it can do

- Internet radio in MP3 over Wi-Fi, with the title of the current song if the station sends it.
- 70 stored stations. The list can be edited, sorted, exported and imported in the web interface.
- Sound over Bluetooth to a speaker or headphones, or over five wires to a DAC module with the PCM5102.
- SD player for MP3 files: whole folders, progress bar, jumping within a title and shuffle over all titles. It also works without Wi-Fi.
- Operation by touch with station list, favourites, level meter and a big clock.
- Web interface for phone and computer: playback, stations, sound, Bluetooth, Wi-Fi, display and a screenshot.
- Setup of the Wi-Fi with a phone, through a Wi-Fi that the radio opens itself.
- English and German on the display and in the web interface.
- Web flasher that installs the firmware from the browser and keeps the stored data during an update.
- Illustrated guide for the first steps as a PDF, in [English](docs/CYD-Radio-First-Steps.pdf) and [German](docs/CYD-Radio-Erste-Schritte.pdf).

### Known limits

- Only MP3. Stations in AAC, HLS or other formats are rejected with a message.
- Stations with 320 kbit/s can drop out over Bluetooth. Over the DAC they do not have this problem.
- Stations with an `https://` address only play over the DAC.
- Only SD cards with FAT32, tested with 32 GB.
- No update over the web interface yet, new versions are installed by USB.
- The web interface has no password, and the Wi-Fi for the setup is open.

All limits and what has not been tested yet are listed in the [README](README.md#limits-of-this-version).

[Back to top](#changelog) | [CYD-Radio](README.md) | [Installation](docs/INSTALLATION.md)
