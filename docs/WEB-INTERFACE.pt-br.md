# Interface web

**Idioma / Language: Portugu?s (BR) | [English](WEB-INTERFACE.md) | [Deutsch](WEB-INTERFACE.de.md)**

[CYD-Radio](../README.md) > [Documenta??o](../README.md#documentacao) > Interface web

[Como abrir](#como-abrir) | [Reproduzir](#reproduzir) | [Lista de emissoras](#lista-de-emissoras) | [Exportar e importar](#exportar-e-importar) | [Som](#som) | [Tela](#tela) | [Wi-Fi](#wi-fi) | [Seguran?a](#seguranca)

## Como abrir

Celular ou computador precisa estar na mesma rede Wi-Fi do r?dio. O endere?o aparece no menu **Wi-Fi** do r?dio (ex.: `http://192.168.1.23`). Digite no navegador com `http://` na frente. Em muitas redes dom?sticas, `http://cyd-radio` tamb?m funciona.

A p?gina tem quatro se??es: **R?dio**, **Som**, **Tela** e **Sistema**. O que voc? altera na web tamb?m altera no r?dio.

## Reproduzir

- As setas trocam de emissora; o bot?o central toca/para.
- O volume tem 20 passos.
- A estrela marca/desmarca favorita.
- A lista mostra favoritas e todas as emissoras (70 posi??es). Toque para tocar.

## Lista de emissoras

### Adicionar ou editar

- **Adicionar**: abre um formul?rio para digitar nome, endere?o (`http://` ou `https://`), nome curto (opcional) e favorita. Escolha a posi??o (1?70); se a posi??o j? estiver ocupada, a emissora ser? substitu?da.
- **Do cart?o SD**: l? um arquivo de lista na raiz do cart?o SD (`radios.txt`, `radios.m3u` ou `radios.m3u8`, o primeiro encontrado). A p?gina mostra um resumo (arquivo, novas/atualizadas/substitu?das, posi??es alteradas) e s? aplica ap?s confirma??o. Pare a reprodu??o do cart?o antes de importar.

Formatos aceitos no arquivo do SD (UTF-8 ou Latin-1, LF/CRLF):
- `Nome | URL` (uma emissora por linha; linhas come?ando com `#` s?o ignoradas)
- M3U (`#EXTINF:-1,Nome` seguido da linha com URL)
- Uma URL sozinha (o nome do host vira o nome da emissora)

Regras da mesclagem:
- URL j? existente: atualiza nome/nome curto na mesma posi??o e preserva a favorita.
- URL nova: ocupa posi??es vazias primeiro; depois substitui posi??es n?o favoritas de tr?s para frente; por ?ltimo substitui favoritas de tr?s para frente.
- Qualquer linha inv?lida cancela toda a importa??o e informa a linha do erro.

- **Editar**: permite alterar nome/endere?o/nome curto/favorita ou limpar a posi??o.
- **Ordenar**: arraste para mudar a ordem e salve.

**Endere?o:** o r?dio toca MP3. Prefira streams `http://` (128/192 kbit/s) para Bluetooth. Endere?os `https://` funcionam apenas pela sa?da DAC.

## Exportar e importar

- **Exportar** salva a lista em JSON (backup).
- **Importar** carrega um JSON exportado, mostra o resumo e s? aplica ap?s confirma??o.

## Som

- Troca sa?da entre Bluetooth e DAC.
- Busca dispositivos Bluetooth e permite esquecer o dispositivo salvo.

## Tela

- Mostra captura da tela do r?dio, brilho, rota??o e idioma.

## Wi-Fi

- Mostra redes e permite conectar informando a senha.

## Atualiza??o de firmware (OTA pela web)

Na aba **Sistema**, use **Atualizar firmware** para enviar o arquivo `cyd_radio.bin` pela rede Wi-Fi. O r?dio grava o firmware na parti??o OTA inativa e reinicia automaticamente. N?o desligue durante o envio/grava??o. Configura??es e emissoras s?o mantidas.

## Seguran?a

A interface web n?o tem senha. Use apenas na sua rede local e n?o exponha o r?dio para a internet (sem redirecionamento de porta).
