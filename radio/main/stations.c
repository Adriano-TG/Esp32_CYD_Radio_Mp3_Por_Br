// Copyright (C) 2026 DIYLAB-DE
// This file is part of CYD-Radio, licensed under the GNU General Public License version 3, see LICENSE. Additional permissions under section 7 apply, see ADDITIONAL-PERMISSION.md.

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "esp_err.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_rom_crc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "stations.h"
#include "utf8.h"

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

// The partition has two banks. The first sector of a bank contains the header and the journal of the favourites, the others contain the entries. A bank is valid once its header is stored, which happens after everything else.
#define PARTITION_NAME "stations"  ///< name in partitions.csv
#define BANKS          2           ///< number of banks
#define BANK_SIZE      0x8000      ///< bytes per bank
#define SECTOR_SIZE    0x1000      ///< smallest area that can be erased
#define RECORD_SIZE    352         ///< bytes per entry
#define JOURNAL_AT     32          ///< start of the journal in the bank
#define MAGIC          0x53445943u ///< identifier of a header
#define LAYOUT         1           ///< version of the layout
#define MARK_BYTES     12          ///< bytes for one bit per slot, rounded up to whole words
#define ERASED         0xFF        ///< content of an erased byte

/**
 * @brief Header of a bank
 */
typedef struct
{
    uint32_t magic;       ///< MAGIC
    uint16_t layout;      ///< LAYOUT
    uint16_t slots;       ///< STATIONS_SLOTS
    uint32_t sequence;    ///< the valid bank with the higher number applies
    uint32_t records_crc; ///< checksum of all entries
    uint32_t crc;         ///< checksum of the fields above
} header_t;

/**
 * @brief One bit per slot
 */
typedef struct
{
    uint8_t bits[MARK_BYTES]; ///< slot 0 is the lowest bit of the first byte
} marks_t;

/**
 * @brief Entry of the journal, the last undamaged one contains the present favourites
 */
typedef struct
{
    marks_t marks; ///< favourites
    uint32_t crc;  ///< checksum of the marks
} journal_t;

/**
 * @brief An entry as it is stored
 */
typedef struct
{
    station_t station;                               ///< content
    uint8_t unused[RECORD_SIZE - sizeof(station_t)]; ///< 0
} record_t;

#define JOURNAL_MAX ((SECTOR_SIZE - JOURNAL_AT) / (int)sizeof(journal_t)) ///< entries of the journal

_Static_assert(sizeof(record_t) == RECORD_SIZE, "entries have no padding");
_Static_assert(SECTOR_SIZE + STATIONS_SLOTS * RECORD_SIZE <= BANK_SIZE, "all entries fit into a bank");
_Static_assert(STATIONS_SLOTS <= 8 * MARK_BYTES, "every slot has a bit");

static const char *TAG = "stations";
static const esp_partition_t *s_part;
static SemaphoreHandle_t s_lock;     ///< protects everything below
static int s_bank;                   ///< bank that applies
static uint32_t s_sequence;          ///< its number
static int s_journal;                ///< next free entry of its journal
static marks_t s_used, s_favourites; ///< occupied slots and favourites
static volatile unsigned s_generation;

static bool s_replacing;     ///< the other bank is being written
static marks_t s_new_used;   ///< occupied slots of the new list
static marks_t s_new_marks;  ///< favourites of the new list
static marks_t s_new_stored; ///< slots of the new list that have been stored

// The built-in list. The short name is NULL if the name is short enough for both.
static const struct
{
    const char *name;       ///< name of the station
    const char *short_name; ///< short name
    const char *url;        ///< address of the stream or of a playlist
} s_builtin[] = {
    { "Rádio 93 FM", "93 FM", "http://zoeweb.net:8176/stream" },
    { "Tropical FM 98.7", "Tropical 98.7", "http://centova2.svdns.com.br:8315/stream" },
    { "Liderança FM 105.9", "Liderança 105.9", "http://stream.notoris.com.br:8472/stream" },
    { "Plus FM Sobral 105.1", "Plus Sobral", "http://webradio.amsolution.com.br/radio/8030/sobral" },
    { "Fortaleza FM 90.7", "Fortaleza 90.7", "http://cast62.sitehosting.com.br:8342/live" },
    { "Rádio Beach Park FM", "Beach Park", "http://radioideal.net:8026/;stream/1" },
    { "Alternativa FM Baixio", "Alternativa Baixio", "http://radio.saopaulo01.com.br:8050/stream" },
    { "FM Canaã 93.5", "Canaã 93.5", "http://stream1.svrdedicado.org/8006/stream" },
    { "Rádio Bossa Nova", "Bossa Nova", "http://54.38.43.201:8009/stream-128kmp3-BossaNovaBrazil" },
    { "Liga Samba", "Liga Samba", "http://srv1.braudio.com.br:7308/;stream.nsv" },
    { "Máquina do Tempo MPB", "Máquina MPB", "http://servidor28.brlogic.com:8032/live" },
    { "Batuta MPB", "Batuta MPB", "http://radioims.out.airtime.pro:8000/radioims_a" },
    { "Rádio Anos 80", "Anos 80", "http://live2.livemus.com.br:27400/live" },
    { "012 Rock News", "012 Rock", "http://9881.brasilstream.com.br/stream" },
    { "Transamérica Barreiras", "Transamérica", "http://servidor39.brlogic.com:8146/live" },
    { "Amazon Gospel", "Amazon Gospel", "http://directradios.net:8197/;" },
    { "Máquina do Tempo Internacional", "Máquina Int.", "http://servidor28.brlogic.com:8212/live" },
    { "Continental FM", "Continental FM", "http://cast4.audiostream.com.br:8650/mp3" },
    { "Só Kakarecos Classic Rock", "Kakarecos Rock", "http://sokakarecos.ddns.net:9030/rock128" },
    { "Batuta Clássicos", "Batuta Clássicos", "http://classicoims.out.airtime.pro:8000/classicoims_a" },
    { "Rádio Retrô Brasil", "Retrô Brasil", "http://s1.reliastream.com/proxy/radioret?mp=/stream:8076/;" },
    { "Caiçara Porto Alegre", "Caiçara POA", "http://cast4.audiostream.com.br:8654/mp3" },
    { "Difusora Manaus", "Difusora Manaus", "http://69.16.236.247:9300/;mp3" },
    { "Só Kakarecos Light", "Kakarecos Light", "http://sokakarecos.ddns.net:9005/" },
    { "CBN Grandes Lagos", "CBN Lagos", "http://stm10.conectastm.com:8276/stream" },
    { "91 Rock Curitiba", "91 Rock", "http://servidor40.brlogic.com:8044/live" },
    { "104 FM Porto Alegre", "104 POA", "http://cast4.audiostream.com.br:8651/mp3" },
    { "Rádio Só MPB", "Só MPB", "http://srv1.braudio.com.br:7008/stream" },
    { "Pão Diário", "Pão Diário", "http://servidor24.brlogic.com:8808/live?1662557159610" },
    { "Rock na Teia", "Rock na Teia", "http://s19.maxcast.com.br:8182/live" },
    { "Imprensa FM 101.5", "Imprensa FM", "http://rrdns-imprensafm.webnow.com.br/imprensafm64k.mp3" },
    { "Radio HighRise", "HighRise", "http://jpdofunk3.com.br:8242/stream" },
    { "Só Kakarecos Disco", "Kakarecos Disco", "http://sokakarecos.ddns.net:9000/disco128" },
    { "Dj Guu Ofc", "Dj Guu", "http://jpdofunk3.com.br:8262/stream" },
    { "FM Premium Porto Alegre", "FM Premium", "http://cast4.audiostream.com.br:8663/mp3" },
    { "Liberdade Porto Alegre", "Liberdade POA", "http://cast4.audiostream.com.br:8655/mp3" },
    { "Rádio Sergipe 95.9", "Rádio Sergipe", "http://08.stmip.net:8012/stream" },
    { "Continental AM 1120", "Continental AM", "http://streaming10.hstbr.net:8042/live" },
    { "Rádio Dence", "Rádio Dence", "http://servidor32.brlogic.com:8198/live" },
    { "Web Soul Radio", "Web Soul", "http://ic142561.radioca.st:8136/stream" },
    { "Rádio Estilo Leblon", "Estilo Leblon", "http://198.58.98.83:8193/stream" },
    { "Petrolina FM", "Petrolina FM", "http://hd4.matutos.com.br:8324/;stream.mp3" },
    { "94 FM Cordeiro", "94 FM Cordeiro", "http://s17.hstbr.net:8040/live?1601949995965" },
    { "Black Soul Marques", "Black Soul", "http://streaming12.hstbr.net:8128/live" },
    { "Rádio Águas de Contendas", "Águas Contendas", "http://cp-1.owh.radio.br:8430/radio-mp3" },
    { "Rádio Caturité", "Caturité", "http://radio01.logicahost.com.br:8255/;stream.nsv?1732909310643" },
    { "Rádio Sabiá FM 92.1", "Sabiá FM", "http://stm18.xcast.com.br:11414/stream" },
    { "Espiritismo BH", "Espiritismo BH", "http://paineldj4.com.br:8047/stream" },
    { "Radio Fut Music", "Fut Music", "http://stm4.voxhd.com.br:7086/" },
    { "Rádio Gospel Campinas", "Gospel Campinas", "http://centova.nardele.com.br:4343/stream.mp3" },
    { "Massa FM Caçador", "Massa Caçador", "http://sl.dnip.com.br:18520/" },
    { "Rádio Teresópolis", "Teresópolis", "http://cast3.hoost.com.br:8096/stream" },
    { "Web Ijuí", "Web Ijuí", "http://stm22.srvaudio.com.br:10282/;" },
    { "Radio Taquara", "Taquara", "http://r13.ciclano.io:8165/stream" },
    { "Universidade FM 106.9", "Universidade FM", "http://s26.maxcast.com.br:8280/live" },
    { "Voz News FM 100.9", "Voz News", "http://s01.transmissaodigital.com:7390/stream" },
    { "104 FM Natal", "104 Natal", "http://radios.braviahost.com.br:8000/radio.mp3" },
    { "Jovem Pan Osório", "JP Osório", "http://centova14.ciclanohost.com.br:8405/stream" },
    { "Rádio Bombou", "Rádio Bombou", "http://189.12.94.220/listen/r%C3%A1dio_bombou/radio.mp3" },
    { "Beira Mar", "Beira Mar", "http://sbr1.uppcast.info:9822/stream" },
    { "TOP POP Web Rádio", "TOP POP", "http://usa3.fastcast4u.com:1932/stream?type=http&nocache=4" },
    { "Fofinho Rock Club", "Fofinho Rock", "http://foreverinrock.radioca.st:9560/stream" },
    { "Rádio Difusora de Imbituba", "Difusora Imbituba", "http://r13.ciclano.io:8927/stream" },
    { "Rádio Cidade Jundiaí", "Cidade Jundiaí", "http://r18.ciclano.io:9693/stream?1653871323495" },
    { "Nova Mensagem FM", "Nova Mensagem", "http://servidor36.dnip.com.br:9810/" },
    { "Rádio Bom Sucesso 95.5", "Bom Sucesso", "http://euroticast5.euroti.com.br:8110/stream" },
    { "Rádio Viva 106.7", "Rádio Viva 106.7", "http://stm51.conectastm.com:11314/stream" },
    { "Cultura FM Catalão 101.1", "Cultura Catalão", "http://cast.hoost.com.br:9740/stream" },
    { "Radio Venceslau FM", "Venceslau FM", "http://servidor27-3.brlogic.com:8040/live?source=website" },
    { "Serra Verde FM", "Serra Verde", "http://40.160.24.87:10650/stream" },
};

static bool valid_slot(int slot)
{
    return slot >= 0 && slot < STATIONS_SLOTS;
}

static bool get_mark(const marks_t *m, int slot)
{
    return valid_slot(slot) && (m->bits[slot / 8] >> slot % 8 & 1);
}

static void set_mark(marks_t *m, int slot, bool on)
{
    if (on)
        m->bits[slot / 8] |= (uint8_t)(1 << slot % 8);
    else
        m->bits[slot / 8] &= (uint8_t)~(1 << slot % 8);
}

static uint32_t checksum(uint32_t crc, const void *data, size_t len)
{
    return esp_rom_crc32_le(crc, data, (uint32_t)len);
}

// ===================================================================
// Banks
// ===================================================================

static size_t bank_at(int bank)
{
    return (size_t)bank * BANK_SIZE;
}

static size_t record_at(int bank, int slot)
{
    return bank_at(bank) + SECTOR_SIZE + (size_t)slot * RECORD_SIZE;
}

static bool part_read(size_t at, void *data, size_t len)
{
    return s_part && esp_partition_read(s_part, at, data, len) == ESP_OK;
}

static bool part_write(size_t at, const void *data, size_t len)
{
    return s_part && esp_partition_write(s_part, at, data, len) == ESP_OK;
}

// Calculates the checksum of all entries of a bank and collects its marks.
static bool scan_records(int bank, uint32_t *crc, marks_t *used, marks_t *favourites)
{
    record_t r;
    *crc = 0;
    memset(used, 0, sizeof *used);
    memset(favourites, 0, sizeof *favourites);
    for (int i = 0; i < STATIONS_SLOTS; i++)
    {
        if (!part_read(record_at(bank, i), &r, sizeof r))
            return false;
        *crc = checksum(*crc, &r, sizeof r);
        set_mark(used, i, r.station.url[0] != 0);
        set_mark(favourites, i, r.station.preset);
    }
    return true;
}

// Reads a header, returns false if the bank is not valid.
static bool load_header(int bank, header_t *h)
{
    uint32_t crc;
    marks_t used, favourites;
    if (!part_read(bank_at(bank), h, sizeof *h) || h->magic != MAGIC || h->layout != LAYOUT || h->slots != STATIONS_SLOTS || h->crc != checksum(0, h, offsetof(header_t, crc)))
        return false;
    return scan_records(bank, &crc, &used, &favourites) && crc == h->records_crc;
}

// Takes the favourites from the last undamaged entry of the journal and finds the next free one. An entry interrupted by a power failure stays behind damaged and is skipped.
static void load_journal(void)
{
    journal_t j;
    s_journal = 0;
    for (int i = 0; i < JOURNAL_MAX; i++)
    {
        if (!part_read(bank_at(s_bank) + JOURNAL_AT + (size_t)i * sizeof j, &j, sizeof j))
            return;
        const uint8_t *raw = (const uint8_t *)&j;
        size_t n = 0;
        while (n < sizeof j && raw[n] == ERASED)
            n++;
        if (n == sizeof j)
            continue;
        s_journal = i + 1;
        if (j.crc == checksum(0, &j.marks, sizeof j.marks))
        {
            s_favourites = j.marks;
        }
    }
}

// Finds the bank that applies and loads its marks.
static bool load(void)
{
    bool found = false;
    for (int i = 0; i < BANKS; i++)
    {
        header_t h;
        if (!load_header(i, &h) || (found && (int32_t)(h.sequence - s_sequence) < 0))
            continue;
        found = true;
        s_bank = i;
        s_sequence = h.sequence;
    }
    uint32_t crc;
    if (!found || !scan_records(s_bank, &crc, &s_used, &s_favourites))
        return false;
    load_journal();
    return true;
}

// ===================================================================
// Replacing the list, the caller holds the lock
// ===================================================================

static bool all_stored(void)
{
    for (int i = 0; i < STATIONS_SLOTS; i++)
    {
        if (!get_mark(&s_new_stored, i))
        {
            return false;
        }
    }
    return true;
}

// Takes over from a replacement that is complete and only waits for its commit.
static bool begin(void)
{
    if (!s_part || (s_replacing && !all_stored()))
        return false;
    s_replacing = true;
    memset(&s_new_used, 0, sizeof s_new_used);
    memset(&s_new_marks, 0, sizeof s_new_marks);
    memset(&s_new_stored, 0, sizeof s_new_stored);
    return true;
}

// Does not need the lock, only the one who has called begin() uses the other bank.
static bool erase(void)
{
    const esp_err_t e = esp_partition_erase_range(s_part, bank_at(1 - s_bank), BANK_SIZE);
    if (e != ESP_OK)
        ESP_LOGE(TAG, "Falha ao apagar: %s", esp_err_to_name(e));
    return e == ESP_OK;
}

static bool put(int slot, const station_t *s)
{
    record_t r = { 0 };
    if (!s_replacing || !valid_slot(slot) || get_mark(&s_new_stored, slot) || stations_check(s) != STATION_OK)
        return false;
    // Copied text by text, so that nothing behind the terminators is stored
    snprintf(r.station.short_name, sizeof r.station.short_name, "%s", s->short_name);
    snprintf(r.station.name, sizeof r.station.name, "%s", s->name);
    snprintf(r.station.url, sizeof r.station.url, "%s", s->url);
    r.station.preset = s->preset;
    set_mark(&s_new_stored, slot, true);
    set_mark(&s_new_used, slot, s->url[0] != 0);
    set_mark(&s_new_marks, slot, s->preset);
    return part_write(record_at(1 - s_bank, slot), &r, sizeof r);
}

static bool commit(void)
{
    marks_t used, favourites;
    header_t h = { .magic = MAGIC, .layout = LAYOUT, .slots = STATIONS_SLOTS, .sequence = s_sequence + 1 };
    if (!s_replacing)
        return false;
    s_replacing = false;
    if (!all_stored())
        return false;
    const int bank = 1 - s_bank;
    if (!scan_records(bank, &h.records_crc, &used, &favourites) || memcmp(&used, &s_new_used, sizeof used) != 0 || memcmp(&favourites, &s_new_marks, sizeof favourites) != 0)
    {
        ESP_LOGE(TAG, "A nova lista foi salva corrompida");
        return false;
    }
    h.crc = checksum(0, &h, offsetof(header_t, crc));
    if (!part_write(bank_at(bank), &h, sizeof h) || !load_header(bank, &h))
    {
        ESP_LOGE(TAG, "Falha ao mudar para a nova lista");
        return false;
    }
    s_bank = bank;
    s_sequence = h.sequence;
    s_journal = 0;
    s_used = used;
    s_favourites = favourites;
    s_generation = s_generation + 1;
    return true;
}

// Writes the list into the other bank, its journal is empty afterwards. `order` contains the present slot of every new entry, NULL keeps the order. The new entry `slot` gets the content `s`, NULL changes none.
static bool rewrite(const uint8_t *order, int slot, const station_t *s)
{
    record_t r;
    if (!begin())
        return false;
    bool ok = erase();
    for (int i = 0; ok && i < STATIONS_SLOTS; i++)
    {
        const int from = order ? order[i] : i;
        const bool replaced = s && i == slot;
        ok = replaced || part_read(record_at(s_bank, from), &r, sizeof r);
        r.station.preset = get_mark(&s_favourites, from);
        ok = ok && put(i, replaced ? s : &r.station);
    }
    if (!ok)
        s_replacing = false;
    return ok && commit();
}

// ===================================================================
// Interface
// ===================================================================

static void lock(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
}

static void unlock(void)
{
    xSemaphoreGive(s_lock);
}

// Returns the length of the UTF-8 character at the beginning of a text, 0 if it is not valid. A terminator ends every character early.
static int character(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    if (p[0] < 0x80)
        return 1;
    const int n = p[0] >= 0xF0 ? 4 : p[0] >= 0xE0 ? 3
                                                  : 2;
    if (p[0] < 0xC2 || p[0] > 0xF4)
        return 0;
    for (int i = 1; i < n; i++)
    {
        if ((p[i] & 0xC0) != 0x80)
        {
            return 0;
        }
    }
    // Longer forms than necessary, surrogates and values above U+10FFFF
    if ((p[0] == 0xE0 && p[1] < 0xA0) || (p[0] == 0xED && p[1] > 0x9F) || (p[0] == 0xF0 && p[1] < 0x90) || (p[0] == 0xF4 && p[1] > 0x8F))
        return 0;
    return n;
}

static bool text_valid(const char *s, size_t size)
{
    const char *const end = memchr(s, 0, size);
    while (end && s < end)
    {
        const int n = character(s);
        if (n == 0 || (unsigned char)*s < 0x20 || *s == 0x7F)
            return false;
        s += n;
    }
    return end;
}

station_check_t stations_check(const station_t *s)
{
    if (!text_valid(s->short_name, sizeof s->short_name))
        return STATION_SHORT_CHARS;
    if (!text_valid(s->name, sizeof s->name))
        return STATION_NAME_CHARS;
    if (!text_valid(s->url, sizeof s->url))
        return STATION_URL_CHARS;
    const bool named = s->short_name[0] || s->name[0];
    if (!s->url[0])
        return named || s->preset ? STATION_NO_ADDRESS : STATION_OK;
    const char *rest = strncmp(s->url, "http://", 7) == 0 ? s->url + 7 : strncmp(s->url, "https://", 8) == 0 ? s->url + 8
                                                                                                             : "";
    if (!rest[0])
        return STATION_ADDRESS;
    return named ? STATION_OK : STATION_NAMELESS;
}

void stations_short_name(const char *name, char short_name[STATION_SHORT_SIZE])
{
    utf8_copy(short_name, STATION_SHORT_SIZE, name ? name : "");
    size_t n = strlen(short_name);
    while (n > 0 && short_name[n - 1] == ' ')
        short_name[--n] = 0;
}

bool stations_read(int slot, station_t *s)
{
    lock();
    const bool ok = valid_slot(slot) && part_read(record_at(s_bank, slot), s, sizeof *s);
    if (ok)
        s->preset = get_mark(&s_favourites, slot);
    unlock();
    if (!ok)
        memset(s, 0, sizeof *s);
    return ok;
}

void stations_name(int slot, char *name, char *short_name)
{
    struct
    {
        char short_name[STATION_SHORT_SIZE];
        char name[STATION_NAME_SIZE];
    } n = { 0 };

    _Static_assert(offsetof(station_t, name) == STATION_SHORT_SIZE, "both names are at the beginning of an entry");
    lock();
    if (!valid_slot(slot) || !part_read(record_at(s_bank, slot), &n, sizeof n))
        memset(&n, 0, sizeof n);
    unlock();
    strcpy(name, n.name[0] ? n.name : n.short_name);
    if (short_name)
        strcpy(short_name, n.short_name);
}

bool stations_used(int slot)
{
    return get_mark(&s_used, slot);
}

bool stations_favourite(int slot)
{
    return get_mark(&s_favourites, slot);
}

bool stations_set_favourite(int slot, bool on)
{
    lock();
    bool ok = get_mark(&s_used, slot);
    if (ok && get_mark(&s_favourites, slot) != on)
    {
        journal_t j = { .marks = s_favourites };
        set_mark(&j.marks, slot, on);
        j.crc = checksum(0, &j.marks, sizeof j.marks);
        ok = s_journal < JOURNAL_MAX || rewrite(NULL, 0, NULL);
        if (ok)
        {
            ok = part_write(bank_at(s_bank) + JOURNAL_AT + (size_t)s_journal * sizeof j, &j, sizeof j);
            s_journal++;
        }
        if (ok)
        {
            s_favourites = j.marks;
            s_generation = s_generation + 1;
        }
    }
    unlock();
    return ok;
}

int stations_count(bool favourites)
{
    int n = 0;
    for (int i = 0; i < STATIONS_SLOTS; i++)
        n += get_mark(favourites ? &s_favourites : &s_used, i);
    return n;
}

int stations_at(int index, bool favourites)
{
    for (int i = 0; i < STATIONS_SLOTS; i++)
    {
        if (get_mark(favourites ? &s_favourites : &s_used, i) && index-- == 0)
        {
            return i;
        }
    }
    return -1;
}

int stations_index(int slot, bool favourites)
{
    const marks_t *m = favourites ? &s_favourites : &s_used;
    int n = 0;
    if (!get_mark(m, slot))
        return -1;
    for (int i = 0; i < slot; i++)
        n += get_mark(m, i);
    return n;
}

int stations_step(int slot, int dir)
{
    for (int i = 1; i <= STATIONS_SLOTS; i++)
    {
        const int next = (slot + i * dir + i * STATIONS_SLOTS) % STATIONS_SLOTS;
        if (get_mark(&s_used, next))
        {
            return next;
        }
    }
    return slot;
}

unsigned stations_generation(void)
{
    return s_generation;
}

bool stations_write(int slot, const station_t *s)
{
    if (!valid_slot(slot))
        return false;
    lock();
    const bool ok = rewrite(NULL, slot, s);
    unlock();
    return ok;
}

bool stations_reorder(const uint8_t order[STATIONS_SLOTS])
{
    marks_t seen = { 0 };
    for (int i = 0; i < STATIONS_SLOTS; i++)
    {
        if (!valid_slot(order[i]) || get_mark(&seen, order[i]))
            return false;
        set_mark(&seen, order[i], true);
    }
    lock();
    const bool ok = rewrite(order, 0, NULL);
    unlock();
    return ok;
}

bool stations_replace_begin(void)
{
    lock();
    bool ok = begin();
    unlock();
    if (!ok)
        return false;
    ok = erase();
    if (!ok)
        stations_replace_cancel();
    return ok;
}

bool stations_replace_put(int slot, const station_t *s)
{
    lock();
    const bool ok = put(slot, s);
    unlock();
    return ok;
}

bool stations_replace_commit(void)
{
    lock();
    const bool ok = commit();
    unlock();
    return ok;
}

void stations_replace_cancel(void)
{
    lock();
    s_replacing = false;
    unlock();
}

static bool store_builtin(void)
{
    station_t s;
    if (!stations_replace_begin())
        return false;
    bool ok = true;
    for (int i = 0; ok && i < STATIONS_SLOTS; i++)
    {
        memset(&s, 0, sizeof s);
        if (i < COUNT(s_builtin))
        {
            snprintf(s.name, sizeof s.name, "%s", s_builtin[i].name);
            snprintf(s.short_name, sizeof s.short_name, "%s", s_builtin[i].short_name ? s_builtin[i].short_name : s_builtin[i].name);
            snprintf(s.url, sizeof s.url, "%s", s_builtin[i].url);
        }
        ok = stations_replace_put(i, &s);
    }
    if (!ok)
        stations_replace_cancel();
    return ok && stations_replace_commit();
}

void stations_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(s_lock ? ESP_OK : ESP_ERR_NO_MEM);
    s_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, PARTITION_NAME);
    if (!s_part || s_part->size < BANKS * BANK_SIZE)
    {
        ESP_LOGE(TAG, "Particao %s ausente", PARTITION_NAME);
        s_part = NULL;
        return;
    }
    if (load())
    {
        ESP_LOGI(TAG, "Lista de emissoras: versao %u, %d emissoras, %d favoritas", (unsigned)s_sequence, stations_count(false), stations_count(true));
        return;
    }
    ESP_LOGI(TAG, "Nenhuma lista salva; configurando a lista embutida");
    if (!store_builtin())
        ESP_LOGE(TAG, "A lista de emissoras embutida nao esta gravada");
}
