// Copyright (C) 2026 DIYLAB-DE
// This file is part of CYD-Radio, licensed under the GNU General Public License version 3, see LICENSE. Additional permissions under section 7 apply, see ADDITIONAL-PERMISSION.md.
// Console serial em português do Brasil (pt-BR).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "driver/uart.h"
#include "driver/uart_vfs.h"
#include "esp_log.h"
#include "esp_rom_crc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "app.h"
#include "audio_out.h"
#include "board.h"
#include "bt_audio.h"
#include "console.h"
#include "gfx.h"
#include "lcd.h"
#include "net.h"
#include "pages.h"
#include "radio.h"
#include "sdcard.h"
#include "sdlist.h"
#include "settings.h"
#include "stations.h"
#include "stats.h"
#include "text.h"
#include "touch.h"
#include "ui.h"
#include "utf8.h"

#define LINE_MAX_LEN 400  ///< longest command, enough for a station with name and address
#define RX_BUFFER    512  ///< receive buffer of the serial port
#define STACK_SIZE   4096 ///< stack of the console task
#define TASK_PRIO    2    ///< priority of the console task
#define RUN_MAX      256  ///< longest run in a screenshot, its length minus 1 fits into one byte
#define CLOSE_MS     300  ///< the DAC fades out and returns the transmit line of the console within this time
#define RESTART_MS   200  ///< time for the last output before a restart
#define TASKS_EXTRA  4    ///< spare entries for tasks that start during the query

static const char *TAG = "console";

// Arguments for the controller task, which only receives numbers. A further command overwrites them, so at least 100 ms should pass in between.
static char s_url[LINE_MAX_LEN];
static station_t s_add; ///< entry for cmd_add()

// ===================================================================
// Commands, executed in the controller task
// ===================================================================

static void print_id(const char *name, const uint64_t id[BOARD_ID_SOURCES])
{
    char miso[24], mosi[24];
    board_id_text(id[0], miso, sizeof miso);
    board_id_text(id[1], mosi, sizeof mosi);
    printf("ID %s: MISO %s | MOSI %s\n", name, miso, mosi);
}

static void print_sound(void)
{
    static const char *const states[] = { "nenhum aparelho escolhido", "desconectado", "conectando", "conectado", "canal de som aberto" }; // the order corresponds to bt_state_t
    audio_status_t st;
    audio_out_status(&st);
    printf("Som: escolhido %s, aberto %s", audio_out_name(app_output()), audio_out_name(st.active));
    if (st.wanted != st.active)
        printf(" -> %s", audio_out_name(st.wanted));
    printf(", %d amostras/s, %u buffers DMA vazios%s%s\n", st.rate, (unsigned)st.gaps, audio_out_muted() ? ", mudo" : "", st.failed ? ", ultima inicializacao falhou" : "");
    printf("Volume: I2S nivel %d, Bluetooth nivel %d, maximo %d\n", app_volume(OUT_I2S), app_volume(OUT_BLUETOOTH), VOLUME_MAX);
    if (st.active != OUT_BLUETOOTH)
        return;
    int peak, packets = bt_audio_tone_pkts(&peak);
    printf("Bluetooth: %s, aparelho \"%s\", enlace %s, volume controlado por %s, informado %d de 127, pacotes de som %d (maximo %d), %u ciclos perdidos\n",
           states[bt_audio_state()], bt_audio_peer_name(), bt_audio_link_up() ? "ativo" : "ausente",
           bt_audio_volume_remote() ? "o aparelho" : "a placa", bt_audio_volume_reported(), packets, peak, (unsigned)bt_audio_throttled());
}

static void print_radio(void)
{
    static const char *const nets[] = { "desligado", "conectando", "conectado", "configuracao" };            // the order corresponds to net_state_t
    static const char *const states[] = { "parado", "conectando", "enchendo buffer", "tocando", "erro" };     // the order corresponds to radio_state_t
    static const char *const cards[] = { "verificando", "nenhum", "ilegivel", "legivel", "ocupado" };        // the order corresponds to sd_state_t
    char first[APP_LINE_SIZE], second[APP_LINE_SIZE], name[STATION_NAME_SIZE];
    radio_status_t st;
    radio_get_status(&st);
    app_state(first, second);
    app_station_name(name, NULL);
    printf("Wi-Fi: %s, sinal %d dBm\n", nets[net_state()], net_rssi());
    printf("Emissora: %s, %s, tela \"%s\", \"%s\"\n", name, states[st.state], first, second);
    printf("Fluxo: %d kbit/s, %d Hz, %d canais, buffer %d %%, %u quadros, %u defeituosos, %u recargas, %u falhas\n",
           st.bitrate_kbps, st.sample_rate, st.channels, st.buf_pct, (unsigned)st.frames, (unsigned)st.dec_errors, (unsigned)st.rebuffers, (unsigned)st.pcm_gaps);
    printf("Cartao: %s, %d arquivos MP3, aleatorio %s\n", cards[sdcard_state()], sdcard_mp3_files(), settings_shuffle() ? "ligado" : "desligado");
}

static const char *position_name(void)
{
    return settings_rotated() ? "girada em 180 graus" : "posicao normal";
}

static void cmd_status(int a, int b)
{
    const board_info_t *info = board_info();
    printf("%s %s, pagina %s, idioma %s\n", APP_NAME, APP_VERSION, pages_get(ui_current())->name, text_language_code());
    printf("Placa: %s, %s (%s)\n", info->board->name, info->board->size, board_source_name(info->board_source));
    printf("Tela: %s (%s), resposta por %s, cores: %s, vermelho/azul: %s, imagem: %s\n", board_panel_name(info->panel), board_source_name(info->panel_source),
           !info->panel_answers ? "nenhuma linha" : info->panel_on_mosi ? "MOSI"
                                                                        : "MISO",
           settings_invert() ? "invertidas" : "normais", settings_swap_rb() ? "trocados" : "normais", position_name());
    print_id("D3", info->id_d3);
    print_id("04", info->id_04);
    printf("Sensor de toque: linhas proprias %u / %u (%s), barramento da tela %u / %u (%s)\n",
           info->touch[BOARD_CYD28].temp0, info->touch[BOARD_CYD28].temp1, info->touch[BOARD_CYD28].ok ? "responde" : "sem resposta",
           info->touch[BOARD_CYD24].temp0, info->touch[BOARD_CYD24].temp1, info->touch[BOARD_CYD24].ok ? "responde" : "sem resposta");
    touch_sample_t t;
    touch_read(&t);
    printf("Toque: bruto X %u, Y %u, Z1 %u, Z2 %u, pressao %u, %s, IRQ %d, %s, %u leituras fora da tecla\n", t.x, t.y, t.z1, t.z2, t.pressure,
           t.pressed ? "tocando" : "sem toque", touch_irq_level(), touch_calibrated() ? "calibrado" : "nao calibrado", ui_touch_outliers());
    touch_calib_t c;
    if (settings_calib(&c))
        printf("Calibracao: esquerda %d, direita %d, cima %d, baixo %d, eixos %s\n", c.left, c.right, c.top, c.bottom, c.swap ? "trocados" : "normais");
    print_sound();
    print_radio();
    stats_print_now();
}

static void cmd_page(int page, int b)
{
    ui_show((ui_page_id_t)page);
}

// Run-length encoded picture: one line "Z<row> " per row with groups of six hexadecimal digits, four for the colour in RGB565 and two for the length minus 1. A row equal to the previous one is just "=".
static void cmd_shot(int a, int b)
{
    uint16_t px[LCD_WIDTH];
    uint32_t last = 0;
    // The data line of the DAC is the transmit line of the console. The controller opens the output again after the picture, the station then starts anew.
    if (audio_out_ready(OUT_I2S))
    {
        audio_out_select(OUT_NONE);
        vTaskDelay(pdMS_TO_TICKS(CLOSE_MS));
    }
    printf("SHOT %d %d\n", LCD_WIDTH, LCD_HEIGHT);
    for (int y = 0; y < LCD_HEIGHT; y++)
    {
        if (!lcd_read_row(y, px))
        {
            printf("SHOT-FEHLER linha %d ilegivel\n", y);
            return;
        }
        uint32_t crc = esp_rom_crc32_le(0, (const uint8_t *)px, sizeof px);
        printf("Z%d ", y);
        if (y > 0 && crc == last)
        {
            printf("=\n");
            continue;
        }
        last = crc;
        for (int x = 0; x < LCD_WIDTH;)
        {
            int n = 1;
            while (x + n < LCD_WIDTH && n < RUN_MAX && px[x + n] == px[x])
                n++;
            printf("%04X%02X", px[x], n - 1);
            x += n;
        }
        printf("\n");
    }
    printf("SHOT-ENDE\n");
}

static void cmd_colors(int invert, int swap)
{
    if (invert)
        settings_set_invert(!settings_invert());
    if (swap)
        settings_set_swap_rb(!settings_swap_rb());
    lcd_apply_colors();
    printf("Cores: %s, vermelho/azul: %s\n", settings_invert() ? "invertidas" : "normais", settings_swap_rb() ? "trocados" : "normais");
}

static void cmd_rotate(int a, int b)
{
    ui_rotate();
    printf("Imagem: %s\n", position_name());
}

static void cmd_restart(int a, int b)
{
    printf("Reiniciando\n");
    vTaskDelay(pdMS_TO_TICKS(RESTART_MS));
    app_restart();
}

static void cmd_board(int board, int b)
{
    settings_set_board(board);
    cmd_restart(0, 0);
}

static void cmd_panel(int panel, int b)
{
    settings_set_panel(panel);
    cmd_restart(0, 0);
}

static void cmd_calib_clear(int a, int b)
{
    touch_calib_clear();
    printf("Calibracao apagada\n");
    ui_show(PAGE_CALIBRATE);
}

static void cmd_tap(int x, int y)
{
    ui_simulate_tap(x, y);
}

static void cmd_raw(int x, int y)
{
    ui_simulate_raw(x, y);
}

// ===================================================================
// Commands for the radio, executed in the controller task
// ===================================================================

static void print_result(bool ok)
{
    printf("%s\n", ok ? "OK" : "Nao permitido neste estado");
}

static void cmd_play(int on, int b)
{
    app_play(on != 0);
    print_result(true);
}

static void print_station(void)
{
    char name[STATION_NAME_SIZE];
    app_station_name(name, NULL);
    printf("%d: %s\n", app_station() + 1, name);
}

static void cmd_step(int dir, int b)
{
    app_step(dir);
    print_station();
}

static void cmd_station(int number, int b)
{
    if (!stations_used(number - 1))
    {
        printf("Posicao %d esta vazia\n", number);
        return;
    }
    app_select_station(number - 1);
    print_station();
}

static void cmd_url(int a, int b)
{
    app_play_url(s_url);
    print_result(true);
}

static void cmd_add(int slot, int b)
{
    station_t old;
    char name[STATION_NAME_SIZE];
    stations_read(slot, &old);
    s_add.preset = old.preset; // overwriting a favourite keeps its mark
    if (!app_edit_station(slot, &s_add))
    {
        printf("Nao foi possivel salvar a emissora\n");
        return;
    }
    stations_name(slot, name, NULL);
    printf("Posicao %d: %s%s\n", slot + 1, name, stations_favourite(slot) ? " *" : "");
}

static void cmd_import_apply(int a, int b)
{
    if (!app_apply_import())
    {
        printf("Nao foi possivel aplicar a lista\n");
        return;
    }
    printf("Lista do cartao SD aplicada: %d emissoras, %d favoritas\n", stations_count(false), stations_count(true));
}

static void cmd_output(int out, int b)
{
    app_set_output((audio_output_t)out);
    print_result(true);
}

static void cmd_volume(int step, int b)
{
    app_set_volume(step);
    printf("Nivel %d\n", app_volume(app_output()));
}

static void cmd_mute(int on, int b)
{
    audio_out_mute(on != 0);
    print_result(true);
}

static void cmd_shuffle(int on, int b)
{
    app_set_shuffle(on);
    print_result(true);
}

static void cmd_language(int lang, int b)
{
    app_set_language((text_lang_t)lang);
    print_result(true);
}

static void cmd_scan(int on, int b)
{
    print_result(app_bt_scan(on != 0));
}

static void cmd_scan_exclusive(int on, int b)
{
    bt_audio_scan_exclusive(on != 0);
    print_result(true);
}

static void cmd_high_power(int high, int b)
{
    bt_audio_high_power(high != 0);
    print_result(true);
}

static bt_dev_t s_devs[BT_SCAN_MAX]; ///< devices found, for cmd_list() and cmd_select(), which only run in the controller task

static void cmd_list(int a, int b)
{
    if (!audio_out_ready(OUT_BLUETOOTH))
    {
        print_result(false);
        return;
    }
    int n = bt_audio_scan_results(s_devs, BT_SCAN_MAX);
    printf("%d aparelhos%s\n", n, bt_audio_scanning() ? ", busca em andamento" : "");
    for (int i = 0; i < n; i++)
        printf("%d: %s, %d dBm\n", i + 1, s_devs[i].name, s_devs[i].rssi);
}

static void cmd_select(int number, int b)
{
    print_result(app_bt_ready() && number >= 1 && number <= bt_audio_scan_results(s_devs, BT_SCAN_MAX) && app_bt_select(&s_devs[number - 1]));
}

static void cmd_forget(int a, int b)
{
    print_result(app_bt_forget());
}

// ===================================================================
// Commands that need no controller
// ===================================================================

static void print_tasks(void)
{
    static const char states[] = { 'L', 'B', 'W', 'S', 'G' }; // running, ready, blocked, suspended, deleted
    const UBaseType_t max = uxTaskGetNumberOfTasks() + TASKS_EXTRA;
    configRUN_TIME_COUNTER_TYPE total;
    TaskStatus_t *t = malloc(max * sizeof *t);
    if (!t)
    {
        printf("Memoria insuficiente\n");
        return;
    }
    const UBaseType_t n = uxTaskGetSystemState(t, max, &total);
    for (UBaseType_t i = 0; i < n; i++)
    {
        const int core = t[i].xCoreID == tskNO_AFFINITY ? -1 : (int)t[i].xCoreID;
        printf("%-16s nucleo %2d, prio %2u, pilha livre %5u, estado %c, tempo %u ms\n", t[i].pcTaskName, core, (unsigned)t[i].uxCurrentPriority,
               (unsigned)t[i].usStackHighWaterMark, t[i].eCurrentState < sizeof states ? states[t[i].eCurrentState] : '?', (unsigned)(t[i].ulRunTimeCounter / 1000));
    }
    free(t);
}

static void print_stations(void)
{
    char name[STATION_NAME_SIZE];
    for (int i = 0; i < stations_count(false); i++)
    {
        const int slot = stations_at(i, false);
        stations_name(slot, name, NULL);
        printf("%d: %s%s\n", slot + 1, name, stations_favourite(slot) ? " *" : "");
    }
}

// ===================================================================
// Input
// ===================================================================

static void help(void)
{
    printf("s estado | foto captura da tela | pagina NOME | toque X Y toque na tela | bruto X Y toque com valores brutos\n"
           "inverter inverter cores | rb trocar vermelho/azul | girar girar imagem 180 graus | placa auto|28|24 | tela auto|ili|st\n"
           "calibra apagar calibracao | reiniciar | idioma pt|en\n"
           "tocar | parar | proxima | anterior | emissora LISTA | emissora NUMERO | url ENDERECO | saida off|dac|bt | volume 0-20 | mudo off|on silencio digital | aleatorio off|on cartao SD em ordem aleatoria\n"
           "buscar [off] | listar | escolher NUMERO | esquecer | travabusca off|on sem conexoes recebidas durante a busca | potente off|on ate 9 em vez de 3 dBm\n"
           "adicionar POSICAO | NOME | URL cadastra ou substitui uma emissora (posicao 1 a 70) | importar carrega radios.txt, radios.m3u ou radios.m3u8 do cartao SD\n"
           "t tarefas | cartao verificar cartao SD\n"
           "Paginas:");
    for (int i = 0; i < PAGE_COUNT; i++)
        printf(" %s", pages_get(i)->name);
    printf("\n");
}

static void post(ui_fn_t fn, int a, int b)
{
    if (!ui_post(fn, a, b))
        printf("Controlador ocupado, comando descartado\n");
}

// Returns the index of a word in a list of alternatives or -1.
static int choice(const char *word, const char *const *list, int count)
{
    for (int i = 0; i < count; i++)
    {
        if (!strcmp(word, list[i]))
        {
            return i;
        }
    }
    return -1;
}

static void run_page(const char *name)
{
    for (int i = 0; i < PAGE_COUNT; i++)
    {
        if (!strcmp(name, pages_get(i)->name))
        {
            post(cmd_page, i, 0);
            return;
        }
    }
    printf("Pagina desconhecida\n");
}

static void run_position(ui_fn_t fn, const char *arg, int max_x, int max_y)
{
    int x, y;
    if (sscanf(arg, "%d %d", &x, &y) == 2 && x >= 0 && x <= max_x && y >= 0 && y <= max_y)
        post(fn, x, y);
    else
        printf("Informe dois numeros ate %d e %d\n", max_x, max_y);
}

static void add_usage(void)
{
    printf("Informe: adicionar POSICAO | NOME | URL  (posicao 1 a 70)\n");
}

// Parses "POSICAO | NOME | URL" and hands the entry to the controller.
static void run_add(char *arg)
{
    char *end;
    const long pos = strtol(arg, &end, 10);
    if (end == arg || pos < 1 || pos > STATIONS_SLOTS)
    {
        add_usage();
        return;
    }
    char *p = end;
    while (*p == ' ' || *p == '\t')
        p++;
    if (*p != '|')
    {
        add_usage();
        return;
    }
    p++;
    while (*p == ' ' || *p == '\t')
        p++;
    char *name = p, *bar = strchr(name, '|');
    if (!bar)
    {
        add_usage();
        return;
    }
    *bar++ = 0;
    size_t n = strlen(name);
    while (n > 0 && (name[n - 1] == ' ' || name[n - 1] == '\t'))
        name[--n] = 0;
    char *url = bar;
    while (*url == ' ' || *url == '\t')
        url++;
    size_t m = strlen(url);
    while (m > 0 && (url[m - 1] == ' ' || url[m - 1] == '\t'))
        url[--m] = 0;
    if (!name[0] || !url[0])
    {
        add_usage();
        return;
    }
    if (strlen(name) >= STATION_NAME_SIZE || strlen(url) >= STATION_URL_SIZE)
    {
        printf("Nome ou endereco longo demais\n");
        return;
    }
    station_t s;
    memset(&s, 0, sizeof s);
    utf8_copy(s.name, sizeof s.name, name);
    utf8_copy(s.url, sizeof s.url, url);
    stations_short_name(s.name, s.short_name);
    switch (stations_check(&s))
    {
    case STATION_OK: break;
    case STATION_ADDRESS:
    case STATION_NO_ADDRESS: printf("O endereco deve comecar com http:// ou https://\n"); return;
    case STATION_NAMELESS: printf("Falta o nome\n"); return;
    default: printf("Caracteres nao permitidos\n"); return;
    }
    s_add = s;
    post(cmd_add, (int)pos - 1, 0);
}

// Reads the station list from the card and hands the staged result to the controller.
static void run_import_sd(void)
{
    sdlist_result_t r;
    sdlist_prepare(&r);
    if (r.error != SDLIST_OK)
    {
        if (r.line > 0)
            printf("Importacao do cartao SD falhou na linha %d: %s\n", r.line, sdlist_error_text(r.error));
        else
            printf("Importacao do cartao SD falhou: %s\n", sdlist_error_text(r.error));
        return;
    }
    printf("Arquivo %s: %d novas, %d atualizadas, %d substituidas; %d emissoras, %d favoritas\n", r.file, r.added, r.updated, r.replaced, r.used, r.favourites);
    post(cmd_import_apply, 0, 0);
}

static const char *const s_switches[] = { "off", "on" }; // the order corresponds to false and true

// Handles the commands for Bluetooth. Returns false if the command is not one of them.
static bool run_bluetooth(const char *cmd, const char *arg)
{
    const int on = choice(arg, s_switches, 2);
    if (!strcmp(cmd, "buscar"))
        post(cmd_scan, on != 0, 0);
    else if (!strcmp(cmd, "travabusca") && on >= 0)
        post(cmd_scan_exclusive, on, 0);
    else if (!strcmp(cmd, "potente") && on >= 0)
        post(cmd_high_power, on, 0);
    else if (!strcmp(cmd, "listar"))
        post(cmd_list, 0, 0);
    else if (!strcmp(cmd, "escolher"))
        post(cmd_select, atoi(arg), 0);
    else if (!strcmp(cmd, "esquecer"))
        post(cmd_forget, 0, 0);
    else
        return false;
    return true;
}

// Handles the commands for tasks and card. Returns false if the command is not one of them.
static bool run_measurement(const char *cmd)
{
    if (!strcmp(cmd, "t"))
        print_tasks();
    else if (!strcmp(cmd, "cartao"))
        sdcard_check();
    else if (!strcmp(cmd, "importar"))
        run_import_sd();
    else
        return false;
    return true;
}

// Handles the commands for the playback. Returns false if the command is not one of them.
static bool run_playback(const char *cmd, const char *arg)
{
    static const char *const outputs[] = { "off", "dac", "bt" }; // the order corresponds to audio_output_t
    static const char *const languages[] = { "pt", "en" };       // the order corresponds to text_lang_t
    if (!strcmp(cmd, "tocar") || !strcmp(cmd, "parar"))
    {
        post(cmd_play, !strcmp(cmd, "tocar"), 0);
    }
    else if (!strcmp(cmd, "proxima") || !strcmp(cmd, "anterior"))
    {
        post(cmd_step, !strcmp(cmd, "proxima") ? 1 : -1, 0);
    }
    else if (!strcmp(cmd, "emissora") && !arg[0])
    {
        print_stations();
    }
    else if (!strcmp(cmd, "emissora"))
    {
        post(cmd_station, atoi(arg), 0);
    }
    else if (!strcmp(cmd, "url") && arg[0])
    {
        snprintf(s_url, sizeof s_url, "%s", arg);
        post(cmd_url, 0, 0);
    }
    else if (!strcmp(cmd, "saida") && choice(arg, outputs, OUT_COUNT) > OUT_NONE)
    {
        post(cmd_output, choice(arg, outputs, OUT_COUNT), 0);
    }
    else if (!strcmp(cmd, "volume") && arg[0] >= '0' && arg[0] <= '9')
    {
        post(cmd_volume, atoi(arg), 0);
    }
    else if (!strcmp(cmd, "mudo") && choice(arg, s_switches, 2) >= 0)
    {
        post(cmd_mute, choice(arg, s_switches, 2), 0);
    }
    else if (!strcmp(cmd, "aleatorio") && choice(arg, s_switches, 2) >= 0)
    {
        post(cmd_shuffle, choice(arg, s_switches, 2), 0);
    }
    else if (!strcmp(cmd, "idioma") && choice(arg, languages, LANG_COUNT) >= 0)
    {
        post(cmd_language, choice(arg, languages, LANG_COUNT), 0);
    }
    else
    {
        return false;
    }
    return true;
}

static void run(char *line)
{
    static const char *const boards[] = { "28", "24", "auto" };  // the order corresponds to board_id_t
    static const char *const panels[] = { "ili", "st", "auto" }; // the order corresponds to panel_t
    char *arg = strchr(line, ' ');
    if (arg)
        *arg++ = 0;
    else
        arg = line + strlen(line);

    if (!strcmp(line, "s"))
    {
        post(cmd_status, 0, 0);
    }
    else if (!strcmp(line, "foto"))
    {
        post(cmd_shot, 0, 0);
    }
    else if (!strcmp(line, "pagina"))
    {
        run_page(arg);
    }
    else if (!strcmp(line, "toque"))
    {
        run_position(cmd_tap, arg, LCD_WIDTH - 1, LCD_HEIGHT - 1);
    }
    else if (!strcmp(line, "bruto"))
    {
        run_position(cmd_raw, arg, TOUCH_RAW_MAX, TOUCH_RAW_MAX);
    }
    else if (!strcmp(line, "inverter"))
    {
        post(cmd_colors, 1, 0);
    }
    else if (!strcmp(line, "rb"))
    {
        post(cmd_colors, 0, 1);
    }
    else if (!strcmp(line, "girar"))
    {
        post(cmd_rotate, 0, 0);
    }
    else if (!strcmp(line, "placa") && choice(arg, boards, BOARD_COUNT + 1) >= 0)
    {
        int i = choice(arg, boards, BOARD_COUNT + 1);
        post(cmd_board, i < BOARD_COUNT ? i : SETTINGS_AUTO, 0);
    }
    else if (!strcmp(line, "tela") && choice(arg, panels, PANEL_COUNT + 1) >= 0)
    {
        int i = choice(arg, panels, PANEL_COUNT + 1);
        post(cmd_panel, i < PANEL_COUNT ? i : SETTINGS_AUTO, 0);
    }
    else if (!strcmp(line, "calibra"))
    {
        post(cmd_calib_clear, 0, 0);
    }
    else if (!strcmp(line, "reiniciar"))
    {
        post(cmd_restart, 0, 0);
    }
    else if (!strcmp(line, "adicionar"))
    {
        run_add(arg);
    }
    else if (!run_playback(line, arg) && !run_bluetooth(line, arg) && !run_measurement(line))
    {
        help();
    }
}

static void console_task(void *arg)
{
    static char line[LINE_MAX_LEN];
    size_t len = 0;
    for (;;)
    {
        uint8_t c;
        if (uart_read_bytes(UART_NUM_0, &c, 1, portMAX_DELAY) != 1)
            continue;
        if (c == '\n' || c == '\r')
        {
            line[len] = 0;
            if (len)
            {
                printf("> %s\n", line);
                run(line);
            }
            len = 0;
        }
        else if (len < sizeof line - 1 && c >= 0x20)
        {
            line[len++] = (char)c;
        }
    }
}

void console_start(void)
{
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, RX_BUFFER, 0, 0, NULL, 0));
    uart_vfs_dev_use_driver(UART_NUM_0); // output waits without occupying the processor
    if (xTaskCreatePinnedToCore(console_task, "console", STACK_SIZE, NULL, TASK_PRIO, NULL, 1) != pdPASS)
        ESP_LOGE(TAG, "Console nao iniciado, memoria insuficiente");
}
