# Esp32_CYD_Radio_Mp3_Por_Br

Rádio web MP3 para **ESP32-2432S028R (Cheap Yellow Display / CYD)** com tela touch, Bluetooth A2DP, player SD, interface web e OTA — versão em português (pt-BR) por Adriano-TG, baseada no projeto original DIYLAB-DE.

**Idioma: Português (Brasil) + English (documentação técnica também em inglês)** | Projeto original: [DIYLAB-DE/CYD-Radio](https://github.com/DIYLAB-DE/CYD-Radio)

**GitHub topics (sugestão):** `esp32`, `cyd`, `cheap-yellow-display`, `esp32-2432s028r`, `internet-radio`, `mp3`, `bluetooth-a2dp`, `esp-idf`, `iot`, `sd-card`, `web-ui`, `ota`, `pt-br`

[Instalação (pt-BR)](docs/INSTALLATION.pt-br.md) | [Installation (EN)](docs/INSTALLATION.md) | [Interface web (pt-BR)](docs/WEB-INTERFACE.pt-br.md) | [Web interface (EN)](docs/WEB-INTERFACE.md) | [Guia do usuário](docs/USER-GUIDE.md) | [Como funciona](docs/HOW-IT-WORKS.md)

O CYD-Radio transforma o "Cheap Yellow Display" em um rádio de internet com tela sensível ao toque. A placa amarela é todo o hardware existente: ela busca a emissora pelo Wi-Fi, decodifica o áudio, **envia** o som por Bluetooth para sua caixa de som ou fone de ouvido, reproduz arquivos MP3 de um cartão SD e serve sua própria interface web ao mesmo tempo. Se preferir um cabo, conecte um pequeno módulo DAC e ouça pelo aparelho de som.

Esta versão foi adaptada e otimizada para o CYD (ESP32-2432S028R) por **Adriano Tavares**, com interface, logs, console serial, documentação e lista padrão de emissoras **em português do Brasil (pt-BR)**, mantendo o inglês como idioma alternativo. A lista embutida traz 70 emissoras brasileiras com stream MP3 por HTTP (transmissões HTTPS continuam funcionando apenas pela saída DAC). Também inclui melhoria para adicionar emissoras digitando na interface web/console ou importando uma lista pelo cartão SD.

## Instalação (sem web flasher)

Grave o firmware pelo USB com `esptool`/ESP-IDF usando o arquivo `.bin` do build. Depois, as próximas atualizações podem ser feitas pela própria interface web do rádio (aba **Sistema** -> **Atualizar firmware**), enviando o `cyd_radio.bin`.

Guia completo: [Instalação (pt-BR)](docs/INSTALLATION.pt-br.md) | [Installation (EN)](docs/INSTALLATION.md).

[<img src="docs/images/radio.jpg" alt="CYD-Radio tocando uma emissora, com um módulo DAC conectado e um tigre de brinquedo atrás" width="720">](docs/USER-GUIDE.md)

> **Testado somente em uma placa:** a **ESP32-2432S028R** com tela de 2,8 polegadas, tela sensível ao toque e controlador de display **ILI9341**. O número está impresso no verso. Outras placas da série e versões com o controlador ST7789 não foram **testadas**; podem mostrar cores erradas ou nenhuma imagem.

| Como reconhecer sua placa | O que significa |
|---|---|
| `ESP32-2432S028R` no verso, **um** conector USB (micro USB) | a versão original, geralmente com ILI9341. Esta é a testada |
| o mesmo número, mas **dois** conectores USB (micro USB e USB-C) | muitas vezes uma versão mais recente com ST7789, **não testada** |
| outro número, por exemplo `ESP32-2432S024R` ou `ESP32-3248S035R` | outra placa da série, **não testada** |

A quantidade de conectores USB é uma pista, não uma prova, porque os vendedores não informam o controlador do display. As versões são comparadas na [coleção da comunidade CYD](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display/blob/main/cyd.md) e nas [definições de placa do rzeldent](https://github.com/rzeldent/platformio-espressif32-sunton).

Nesta página: [O que tem de especial](#o-que-tem-de-especial) | [O que ele faz](#o-que-ele-faz) | [Imagens](#imagens) | [Início rápido](#inicio-rapido) | [A história do CYD](#a-historia-do-cyd) | [Como funciona](#como-funciona) | [Adicionar emissoras](#adicionar-emissoras-digitando-ou-pelo-cartao-sd) | [Documentação](#documentacao) | [Limites desta versão](#limites-desta-versao) | [Licença](#licenca)

## O que tem de especial

Um ESP32 consegue tocar rádio de internet e enviar som por Bluetooth. Também consegue mostrar uma interface de toque, ler um cartão SD e responder a um navegador. A parte difícil é fazer tudo isso em uma única placa que não tem memória adicional. É isto que as tarefas precisam dividir:

| O que existe | Quanto |
|---|---|
| Memória do chip | 520 KB, sem o chip de memória adicional (PSRAM) que muitas outras placas trazem |
| Livre com Wi-Fi e Bluetooth conectados, sem nada tocando | cerca de 67 KB, medido |
| Livre enquanto uma emissora de 320 kbit/s toca por Bluetooth | 35 a 40 KB, às vezes apenas 19 KB, medido |
| Para comparar: um segundo de som pronto | 172 KB, calculado |
| Para comparar: uma imagem completa da tela | 150 KB, calculado |
| Antenas para Wi-Fi e Bluetooth | uma; as duas se revezam |
| Flash para programa, emissoras e ajustes | 4 MB |

Nem um segundo de som nem uma única imagem cabem na memória livre. Mesmo assim funciona graças a muitas pequenas decisões:

- **A reserva é mantida onde é pequena.** O rádio guarda a música ainda comprimida em MP3. Apenas 52 milissegundos ficam como som pronto.
- **A tela é desenhada sem memória de imagem.** Uma faixa de quatro linhas é tudo o que ela precisa: 2,5 KB em vez de 150.
- **70 emissoras não ocupam memória.** A lista fica na flash e é lida diretamente de lá. A página da interface web faz o mesmo.
- **O cartão SD é reproduzido sem uma lista.** Ordem, pastas e até a sequência aleatória são calculadas quando necessárias, seja qual for a quantidade de faixas no cartão.
- **O Bluetooth só funciona quando é usado.** Com um DAC, a memória dele fica livre, e é isso que possibilita emissoras com https.
- **Os números podem ser conferidos.** [Como funciona](docs/HOW-IT-WORKS.md) explica de onde vêm: medidos na placa, calculados ou lidos no código-fonte. O que não foi testado também está listado, em [Limites](#limites-desta-versao).

## O que ele faz

- **Rádio de internet em MP3** com o título da música atual, quando a emissora o envia. 70 emissoras já vêm armazenadas (padrão brasileiro) e todas podem ser alteradas.
- **Som por Bluetooth** para caixa de som ou fone: procurar, tocar, pronto. A partir daí o rádio se conecta sozinho.
- **Som por DAC**, se você preferir cabo: cinco fios até um módulo com PCM5102, sem solda na placa. Veja [Conectar um DAC](docs/INSTALLATION.md#connect-a-dac).
- **Sua própria música no cartão SD**: tocar pastas inteiras, avançar dentro da faixa, embaralhar todas as faixas. Também funciona sem Wi-Fi.
- **Operação por toque** com teclas grandes, lista de emissoras, favoritas e um relógio amplo.
- **Interface web** para celular e computador: operar o rádio, editar, ordenar, exportar e importar emissoras, salvar uma captura de tela.
- **Configuração sem computador**: o rádio abre seu próprio Wi-Fi; você informa sua rede pelo celular.
- **Português e inglês**, selecionáveis no aparelho e na interface web.
- **Tela discreta** sem animações. Só o medidor de nível se move com o som.

## Imagens

As imagens da tela foram feitas em um PC com o código de desenho do rádio, ampliadas três vezes. Todas mostram dados de exemplo. Clique em uma imagem para abri-la em tamanho real.

| Ouvir uma emissora | Escolher uma emissora | Menu |
|---|---|---|
| [![Tela principal tocando](docs/images/display-main-en.png)](docs/images/display-main-en.png) | [![Lista de emissoras com favoritas](docs/images/display-stations-en.png)](docs/images/display-stations-en.png) | [![Menu com som, Bluetooth, Wi-Fi, ajustes, cartão SD e informações](docs/images/display-menu-en.png)](docs/images/display-menu-en.png) |
| **Tocar o cartão SD** | **Escolher uma pasta** | **Encontrar uma caixa de som** |
| [![Player SD com barra de progresso](docs/images/display-player-en.png)](docs/images/display-player-en.png) | [![Pastas do cartão SD com uma tecla de reprodução cada](docs/images/display-folders-en.png)](docs/images/display-folders-en.png) | [![Lista de aparelhos Bluetooth encontrados](docs/images/display-devices-en.png)](docs/images/display-devices-en.png) |

| Interface web no computador | No celular |
|---|---|
| [<img src="docs/images/web-radio-en.png" alt="Interface web com a emissora atual, favoritas e todas as emissoras" width="560">](docs/images/web-radio-en.png) | [<img src="docs/images/web-phone-en.png" alt="Interface web no celular" width="220">](docs/images/web-phone-en.png) |

## Início rápido

1. **Instale o firmware.** Conecte a placa ao computador por USB e abra o [gravador web](https://diylab-de.github.io/CYD-Radio/). As outras formas estão descritas em [Instalação](docs/INSTALLATION.md).
2. **Ajuste o toque.** O rádio inicia em português e mostra quatro cruzes, uma após a outra. Toque cada uma com uma caneta e segure brevemente.
3. **Configure o Wi-Fi.** Escolha a rede Wi-Fi **CYD-Radio** no celular, abra `http://192.168.4.1` no navegador, escolha sua rede e digite a senha.
4. **Escolha a saída de som.** Coloque a caixa de som ou o fone em modo de pareamento. Na tela, toque na lista no canto inferior direito, depois no ícone de menu no topo, em **Bluetooth** e em **Procurar aparelho**, e selecione o dispositivo.
5. **Toque.** Volte à tela principal e toque no triângulo, ou escolha uma emissora na lista.

Para mudar para o inglês, escolha **Ajustes** e **Idioma** no menu.

| Tecla na tela principal | Efeito |
|---|---|
| setas com uma barra | emissora anterior ou seguinte |
| quadrado ou triângulo | parar ou tocar |
| sinal de menos e de mais | volume |
| lista | todas as emissoras; de lá, ao menu |
| estrela no canto superior direito | torna a emissora atual favorita |

## A história do CYD

A placa tem um nome um tanto desajeitado: ESP32-2432S028R. Em maio de 2023, Brian Lough sugeriu chamá-la de "Cheap Yellow Display", CYD para abreviar, e publicou uma [coleção de informações e exemplos](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display) no GitHub. A [primeira versão de sua descrição](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display/commit/94d1a4a5) já explicava a ideia: o hardware era bom e custava cerca de 15 dólares com frete, mas quase não havia documentação, apenas um link para um arquivo compactado. Uma comunidade preencheria essa lacuna em conjunto.

Funcionou. Em outubro de 2023, o [Hackaday noticiou](https://hackaday.com/2023/10/28/cheap-yellow-display-builds-community-through-hardware) a placa e o conhecimento que se acumulava em torno dela. Em agosto de 2025, a [Elektor a descreveu](https://www.elektormagazine.com/news/cheap-yellow-display-board) como uma das placas ESP32 mais comentadas dos últimos anos e a ofereceu em um pacote com um livro de mais de 200 páginas.

Há bons motivos para sua popularidade:

- **Tudo está em uma única placa.** ESP32, tela, toque, slot de cartão e USB já vêm conectados. Nada precisa ser soldado antes de o primeiro programa rodar.
- **É barata o bastante para testar ideias.** Cerca de 15 dólares compravam um pequeno computador com tela colorida sensível ao toque quando a coleção começou.
- **Não está sozinha.** A [lista de projetos](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display/blob/main/PROJECTS.md) tem mais de 50 entradas, entre telas para serviços de música e impressoras 3D, estações meteorológicas, painéis para casa inteligente e emuladores de antigos computadores e consoles.
- **Continua inspirando novas ideias.** Só em 2026 o Hackaday a mostrou como [agenda de bolso](https://hackaday.com/2026/09/26/cheap-yellow-display-dreams-of-pda), como [enciclopédia offline](https://hackaday.com/2026/08/29/wikipedia-on-a-cheap-yellow-display) e como [televisão minúscula](https://hackaday.com/2026/09/17/your-cyd-is-now-a-telly).

Seu ponto fraco também é conhecido: ela não tem memória adicional. Há quem [solde um chip de memória nela](https://hackaday.com/2026/05/30/cheap-yellow-display-with-boosted-psram-turned-snazzy-emulator-station) por esse motivo. O CYD-Radio segue o caminho oposto e se contenta com o que existe.

## Como funciona

```mermaid
%%{init: {"flowchart": {"rankSpacing": 32, "nodeSpacing": 36, "subGraphTitleMargin": {"top": 4, "bottom": 18}}}}%%
flowchart TB
    ST([Emissora na internet]) -->|MP3 pelo Wi-Fi| NET
    SD([Cartão SD]) -->|Arquivos MP3| NET
    subgraph BOARD["Cheap Yellow Display com o ESP32"]
        NET["Buscar a música<br>extrair os títulos"] --> B1[("Buffer MP3<br>8 KB")]
        B1 --> DEC["Decodificar MP3<br>44,1 kHz estéreo"]
        DEC --> B2[("Buffer de som<br>9 KB, 52 ms")]
        B2 --> OUT{"Saída de som"}
        TCH[Toque] --> CTL["Controlador<br>um só lugar decide"]
        CTL --> DSP[Tela]
        CTL <--> WEB[Servidor web]
        CTL -->|qual emissora, qual título| NET
    end
    OUT -->|por Bluetooth| SP(["Caixa de som,<br>fone"])
    OUT -->|por cinco fios| DAC(["DAC e aparelho de som"])
    WEB <-->|página web pelo Wi-Fi| PH([Celular ou computador])
```

**Wi-Fi e a antena compartilhada.** Wi-Fi e Bluetooth usam a mesma faixa de 2,4 GHz, e o chip tem apenas uma antena para eles. Ela alterna entre os dois tão rapidamente que ambos parecem funcionar ao mesmo tempo. O que se perde no meio é reenviado. Detalhes: [Uma antena](docs/HOW-IT-WORKS.md#one-antenna-for-two-radio-systems), [Entrando no Wi-Fi](docs/HOW-IT-WORKS.md#getting-into-the-wi-fi)

**Buscar a música e manter uma reserva.** Uma emissora é um download que nunca termina. O rádio a solicita como um navegador solicita uma página e extrai os títulos das músicas misturados ao som. Os dados MP3 vão para um buffer de 8 KB. A 128 kbit/s isso é meio segundo de música, suficiente para atravessar pequenas falhas. Títulos do cartão SD seguem o mesmo caminho. Detalhes: [O caminho do som](docs/HOW-IT-WORKS.md#the-path-of-the-sound), [Buscando o stream](docs/HOW-IT-WORKS.md#fetching-the-stream)

**Decodificar MP3.** O decodificador transforma os dados comprimidos em som pronto, seja o que for que a emissora envie. O poder de processamento não é a dificuldade: isso consome cerca de um quinto de um dos dois núcleos do processador. Mas o decodificador precisa de 31 KB de memória e, por isso, só é carregado enquanto algo está tocando. Detalhes: [O decodificador só quando é necessário](docs/HOW-IT-WORKS.md#the-decoder-only-when-it-is-needed)

**Duas saídas.** Pelo Bluetooth, o rádio assume o papel de um celular: procura a caixa de som, pareia com ela, comprime o som novamente e o envia. Pelo DAC, envia o som pronto por fios até um módulo que o transforma em sinal para o aparelho de som. Apenas uma das duas funciona por vez. Detalhes: [O rádio como fonte Bluetooth](docs/HOW-IT-WORKS.md#the-radio-as-a-bluetooth-source), [O DAC como segunda saída](docs/HOW-IT-WORKS.md#the-dac-as-the-second-way)

**Cartão SD.** Barra de progresso, avanço e ordem aleatória funcionam sem uma lista de títulos na memória. O rádio se orienta pelo cartão com anotações muito pequenas. Detalhes: [Música do cartão SD](docs/HOW-IT-WORKS.md#music-from-the-sd-card)

**Controlador, tela e interface web.** Toque, interface web e as teclas do aparelho apenas deixam mensagens, e um único lugar no programa decide o que acontece. Apenas os campos da tela que mudaram são desenhados. A interface web é enviada diretamente da flash. Detalhes: [Visão geral](docs/HOW-IT-WORKS.md#overview), [Uma tela sem memória de imagem](docs/HOW-IT-WORKS.md#a-display-without-a-picture-memory), [Uma interface web sem extras](docs/HOW-IT-WORKS.md#a-web-interface-without-extras)

## Documentação

| Tema | Página |
|---|---|
| Da placa nova até a primeira emissora, com muitas imagens | [Primeiros passos (PDF)](docs/CYD-Radio-First-Steps.pdf) |
| Placa, firmware, DAC, primeira inicialização, Wi-Fi e caixa de som | [Instalação](docs/INSTALLATION.md) |
| Teclas, telas, player SD e menu | [Guia do usuário](docs/USER-GUIDE.md) |
| Lista de emissoras, favoritas, exportar e importar, captura de tela | [Interface web](docs/WEB-INTERFACE.md) |
| Wi-Fi, Bluetooth, interface web, cartão SD e MP3 ao mesmo tempo em um chip pequeno | [Como funciona](docs/HOW-IT-WORKS.md) |
| Compilação, estrutura do código, ferramentas, interface | [Desenvolvimento](docs/DEVELOPMENT.md) |
| O que há de novo em cada versão | [Changelog](CHANGELOG.md) |
| Quando algo não funciona | [Solução de problemas](docs/TROUBLESHOOTING.md) |
| Origem e licenças de componentes de terceiros | [Licenças](docs/LICENSES.md) |

## Compilação e instalação por USB (ESP-IDF)

O firmware é um projeto ESP-IDF 5.5. Com o ambiente ESP-IDF configurado:

```bash
cd radio
idf.py set-target esp32
idf.py build
idf.py -p COM3 flash monitor
```

Para regravar também a partição da lista de emissoras:

```bash
idf.py -p COM3 flash
```

Depois da primeira gravação, o próprio monitor serial exibe o log em português. O console serial lista os comandos disponíveis quando você digita uma linha vazia; entre eles estão `s`, `tocar`, `parar`, `proxima`, `anterior`, `emissora 3`, `url http://...`, `saida bt`, `volume 15`, `aleatorio on`, `listar`, `idioma pt`, `pagina menu`, `tela auto`, `placa auto`, `calibra`, `reiniciar`, `adicionar` e `importar`.

## Adicionar emissoras digitando ou pelo cartão SD

Há três formas de incluir ou trocar emissoras. As alterações são gravadas na flash e continuam valendo depois de reiniciar ou regravar o firmware (a partição `stations` não é apagada pelo `idf.py flash`).

- **Pela interface web, digitando:** na aba Rádio, toque em **Adicionar**. Escolha a posição (1 a 70), informe o nome e o endereço (`http://` ou `https://`), opcionalmente um nome curto e se é favorita, e salve. Se a posição já estiver ocupada, a emissora anterior é substituída.
- **Pelo console serial:** `adicionar POSICAO | NOME | URL` cadastra ou substitui uma emissora na posição indicada (ex.: `adicionar 10 | Minha FM | http://servidor:8000/stream`). A marca de favorita da posição é mantida. `importar` faz a mesclagem do arquivo do cartão SD descrita abaixo e aplica o resultado.
- **Pelo cartão SD:** grave na raiz do cartão um arquivo chamado `radios.txt`, `radios.m3u` ou `radios.m3u8` (o primeiro encontrado nessa ordem é usado) e toque em **Do cartão SD** na interface web ou digite `importar` no console. A interface web mostra um resumo com contadores e posições alteradas e pergunta antes de aplicar; o console aplica direto. Pare a reprodução do cartão antes, pois o cartão precisa estar livre.

Formatos aceitos no arquivo (UTF-8 ou Latin-1, com quebras de linha LF ou CRLF):

```text
# comentário (linhas que começam com # são ignoradas)
Rádio Beach Park FM | http://radioideal.net:8026/;stream/1
Minha FM | http://exemplo.com/stream
http://outra.emissora.com:8000/stream
```

- `Nome | URL` é o formato principal, uma emissora por linha.
- Também é aceito M3U: uma linha `#EXTINF:-1,Nome` (ou `#EXTINF:123,Nome`) define o nome da URL da linha seguinte; `#EXTM3U` e outros comentários são ignorados.
- Uma URL sozinha, sem nome, usa o nome do servidor como nome da emissora (ex.: `exemplo.com`).
- O arquivo pode ter no máximo 70 emissoras e precisa conter pelo menos uma. Nomes e endereços seguem os mesmos limites da interface (nome até 63 bytes em UTF-8, endereço até 255 caracteres, `http://` ou `https://`).

Como a mesclagem funciona:

1. Emissoras cujo endereço já existe na lista atualizam nome e nome curto na mesma posição, mantendo a favorita. Se o arquivo repetir um endereço, vale a última entrada.
2. Emissoras novas ocupam primeiro as posições vazias em ordem crescente; se não houver, substituem as posições ocupadas **não favoritas** a partir da última (70 para baixo); por último, substituem as **favoritas**, também a partir da última. A posição substituída deixa de ser favorita.
3. Qualquer erro no arquivo (linha inválida, endereço fora do padrão `http://`/`https://`, texto longo ou caractere não permitido) cancela a importação inteira e informa o número da linha.

## Limites desta versão

- **Somente uma placa foi testada**, a ESP32-2432S028R com ILI9341. Veja a tabela no topo desta página.
- **Somente MP3.** Emissoras em AAC, HLS ou outros formatos são recusadas com uma mensagem e permanecem na lista. O player SD também reproduz apenas arquivos MP3.
- **Emissoras de 320 kbit/s podem falhar por Bluetooth**, sobretudo quando há muito tráfego no Wi-Fi. Pelo DAC não existe esse problema. A 128 e 192 kbit/s não faltou som por Bluetooth em testes de um minuto cada.
- **https somente pelo DAC.** Por Bluetooth a memória não é suficiente; o rádio informa isso.
- **O conector de alto-falante da placa não é usado.** O som sai por Bluetooth ou DAC. Um módulo PCM5102 foi testado; outros módulos não.
- **Cartão SD com FAT32.** Um SanDisk Ultra de 32 GB foi testado. Cartões maiores não foram testados e em geral precisam ser reformatados, pois vêm com exFAT.
- **Ainda não há atualização pela interface web.** Novas versões são instaladas por USB.
- **A interface web não tem senha.** Qualquer pessoa na sua rede Wi-Fi pode operar o rádio. Ele não deve ficar na internet; não configure redirecionamento de porta para ele.
- **O Wi-Fi de configuração é aberto.** Durante a configuração, sua senha de Wi-Fi viaja sem criptografia pelo ar.
- **Somente 2,4 GHz.** O ESP32 não conhece Wi-Fi de 5 GHz.
- **A instalação só foi testada com Firefox no Linux.** Lá a primeira instalação em uma placa totalmente apagada e as atualizações funcionam com o gravador web. Chrome e Edge não foram testados com uma placa real, nem Windows ou macOS.
- **Nem tudo foi testado.** Ainda em aberto estão, por exemplo, reprodução por muitas horas, pastas com centenas de títulos, remoção do cartão durante a reprodução e a interface web em navegadores diferentes do Chrome. Até agora foi usada apenas uma caixa de som Bluetooth.
- **Logs e console serial estão em português.** São destinados ao desenvolvimento e não são necessários para ouvir música.

## Autoria e créditos / Credits

- **Adaptação desta versão (pt-BR + CYD):** Adriano Tavares — otimização para ESP32-2432S028R (CYD), tradução/localização pt-BR, ajustes de usabilidade e recursos de cadastro/importação de emissoras (web, console e cartão SD).
- **Projeto original:** [CYD-Radio](https://github.com/DIYLAB-DE/CYD-Radio) por **DIYLAB-DE**. Copyright (C) 2026 DIYLAB-DE.
- **Licença original preservada:** GPL-3.0 + permissões adicionais do projeto original (Helix/ESP-IDF). Esta adaptação mantém os avisos de licença e os créditos dos autores/bibliotecas de terceiros.
- **Original project:** CYD-Radio by DIYLAB-DE. This adaptation by Adriano Tavares keeps the original license and third-party credits.

## Licença

- **CYD-Radio**: [GNU GPL v3](LICENSE)
- **Permissões adicionais**: [ADDITIONAL-PERMISSION.md](ADDITIONAL-PERMISSION.md)
- Bibliotecas e fontes de terceiros mantêm suas próprias licenças; veja [Licenças](docs/LICENSES.md).

[Voltar ao topo](#esp32_cyd_radio_mp3_por_br) | [Instalação](docs/INSTALLATION.md) | [Guia do usuário](docs/USER-GUIDE.md) | [Como funciona](docs/HOW-IT-WORKS.md)
