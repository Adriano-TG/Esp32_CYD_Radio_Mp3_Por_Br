// Copyright (C) 2026 DIYLAB-DE
// This file is part of CYD-Radio, licensed under the GNU General Public License version 3, see LICENSE. Additional permissions under section 7 apply, see ADDITIONAL-PERMISSION.md.

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "esp_heap_caps.h"

#include "sdlist.h"
#include "sdcard.h"
#include "utf8.h"

#define COUNT(a)   ((int)(sizeof(a) / sizeof((a)[0])))
#define LINE_SIZE  384 ///< longest meaningful line of a list file
#define READ_SIZE  128 ///< bytes read from the file at once
#define CARD_WAIT  20  ///< time to wait for the card before giving up

static const char *const s_files[] = { "radios.txt", "radios.m3u", "radios.m3u8" }; ///< accepted file names, in this order

/**
 * @brief One entry read from the file
 */
typedef struct
{
    char name[STATION_NAME_SIZE]; ///< name in UTF-8
    char url[STATION_URL_SIZE];   ///< address
} entry_t;

/**
 * @brief All working memory, kept off the task stacks
 */
typedef struct
{
    FATFS fs;                              ///< file system of the card
    FIL file;                              ///< list file
    char io[READ_SIZE];                    ///< buffer for reading the file
    char line[LINE_SIZE];                  ///< line being read
    entry_t *entries;                      ///< entries of the file, allocated as the file grows
    int capacity;                          ///< entries that fit into `entries`
    char pending[STATION_NAME_SIZE];       ///< name from #EXTINF for the next address
    bool has_pending;                      ///< pending holds a name
    int count;                             ///< entries read

    int8_t update[STATIONS_SLOTS];         ///< slot -> entry that updates it, -1 for none
    int8_t place[STATIONS_SLOTS];          ///< slot -> new entry placed there, -1 for none
    int8_t order[STATIONS_SLOTS];          ///< entries that are not updates yet
    bool skip[STATIONS_SLOTS];             ///< earlier duplicate of another entry
    bool matched[STATIONS_SLOTS];          ///< entry updates an existing slot
    station_t tmp;                         ///< entry being checked or read
    station_t out;                         ///< entry being stored
} work_t;

static void fail_parse(sdlist_result_t *r, sdlist_error_t error, int line)
{
    if (r->error == SDLIST_OK)
    {
        r->error = error;
        r->line = line;
    }
}

// Removes spaces at both ends of a text in place.
static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t')
        s++;
    char *end = s + strlen(s);
    while (end > s && (end[-1] == ' ' || end[-1] == '\t'))
        *--end = 0;
    return s;
}

// Takes the host of an address as a fallback name.
static void name_from_url(const char *url, char *name, size_t size)
{
    const char *p = strncmp(url, "https://", 8) == 0 ? url + 8 : url + 7;
    size_t n = 0;
    while (p[n] && p[n] != '/' && p[n] != ':' && p[n] != '?' && p[n] != '#' && n + 1 < size)
        n++;
    if (n == 0)
    {
        utf8_copy(name, size, url);
        return;
    }
    char host[STATION_NAME_SIZE];
    const size_t len = n < sizeof host - 1 ? n : sizeof host - 1;
    memcpy(host, p, len);
    host[len] = 0;
    utf8_copy(name, size, host);
}

// Validates one entry and appends it to the work list.
static bool add_entry(work_t *w, const char *name, const char *url, int line, sdlist_result_t *r)
{
    if (!name[0])
    {
        fail_parse(r, SDLIST_NAMELESS, line);
        return false;
    }
    if (strlen(name) >= STATION_NAME_SIZE || strlen(url) >= STATION_URL_SIZE)
    {
        fail_parse(r, SDLIST_LONG, line);
        return false;
    }
    if (w->count >= STATIONS_SLOTS)
    {
        fail_parse(r, SDLIST_FULL, line);
        return false;
    }
    if (w->count >= w->capacity)
    {
        // Grown in steps, so that a short list needs only little memory
        const int capacity = w->capacity ? w->capacity * 2 > STATIONS_SLOTS ? STATIONS_SLOTS : w->capacity * 2 : 8;
        entry_t *bigger = heap_caps_realloc(w->entries, (size_t)capacity * sizeof *bigger, MALLOC_CAP_DMA);
        if (!bigger)
        {
            fail_parse(r, SDLIST_NO_MEM, line);
            return false;
        }
        w->entries = bigger;
        w->capacity = capacity;
    }
    entry_t *e = &w->entries[w->count];
    memset(e, 0, sizeof *e);
    utf8_copy(e->name, sizeof e->name, name);
    utf8_copy(e->url, sizeof e->url, url);
    memset(&w->tmp, 0, sizeof w->tmp);
    strcpy(w->tmp.name, e->name);
    strcpy(w->tmp.url, e->url);
    stations_short_name(w->tmp.name, w->tmp.short_name);
    switch (stations_check(&w->tmp))
    {
    case STATION_OK: break;
    case STATION_ADDRESS:
    case STATION_NO_ADDRESS: fail_parse(r, SDLIST_ADDRESS, line); return false;
    case STATION_NAMELESS: fail_parse(r, SDLIST_NAMELESS, line); return false;
    default: fail_parse(r, SDLIST_CHARS, line); return false;
    }
    w->count++;
    return true;
}

// Handles one complete line of the file.
static bool process_line(work_t *w, char *line, int line_no, bool too_long, bool bad_nul, sdlist_result_t *r)
{
    char *p = line;
    if (line_no == 1 && strncmp(p, "\xEF\xBB\xBF", 3) == 0)
        p += 3;
    p = trim(p);
    if (!p[0])
        return true;
    if (p[0] == '#')
    {
        if (strncasecmp(p, "#EXTINF", 7) == 0)
        {
            const char *comma = strchr(p, ',');
            if (comma)
            {
                utf8_copy(w->pending, sizeof w->pending, comma + 1);
                char *title = trim(w->pending);
                if (title != w->pending)
                    memmove(w->pending, title, strlen(title) + 1);
                w->has_pending = w->pending[0] != 0;
            }
        }
        return true;
    }
    if (bad_nul)
    {
        fail_parse(r, SDLIST_CHARS, line_no);
        return false;
    }
    if (too_long)
    {
        fail_parse(r, SDLIST_LONG, line_no);
        return false;
    }

    char *bar = strchr(p, '|');
    if (bar)
    {
        *bar++ = 0;
        char *name = trim(p), *url = trim(bar);
        w->has_pending = false;
        if (!url[0])
        {
            fail_parse(r, SDLIST_ADDRESS, line_no);
            return false;
        }
        return add_entry(w, name, url, line_no, r);
    }

    if (strncmp(p, "http://", 7) != 0 && strncmp(p, "https://", 8) != 0)
    {
        fail_parse(r, SDLIST_ADDRESS, line_no);
        return false;
    }
    if (strlen(p) >= STATION_URL_SIZE)
    {
        fail_parse(r, SDLIST_LONG, line_no);
        return false;
    }
    char name[STATION_NAME_SIZE];
    if (w->has_pending)
        utf8_copy(name, sizeof name, w->pending);
    else
        name_from_url(p, name, sizeof name);
    w->has_pending = false;
    return add_entry(w, name, p, line_no, r);
}

// Reads and validates the whole file.
static bool read_list(work_t *w, sdlist_result_t *r)
{
    int line_no = 1;
    size_t len = 0;
    bool too_long = false, bad_nul = false;
    for (;;)
    {
        UINT got = 0;
        if (f_read(&w->file, w->io, sizeof w->io, &got) != FR_OK)
        {
            fail_parse(r, SDLIST_READ_ERROR, line_no);
            return false;
        }
        if (got == 0)
            break;
        for (UINT i = 0; i < got; i++)
        {
            const char c = w->io[i];
            if (c == '\n')
            {
                w->line[len] = 0;
                if (!process_line(w, w->line, line_no, too_long, bad_nul, r))
                    return false;
                line_no++;
                len = 0;
                too_long = bad_nul = false;
            }
            else if (c == '\r')
            {
                // line ends may be CRLF
            }
            else if (c == 0)
            {
                bad_nul = true;
            }
            else if (len + 1 < sizeof w->line)
            {
                w->line[len++] = c;
            }
            else
            {
                too_long = true;
            }
        }
    }
    if (len > 0 || too_long || bad_nul)
    {
        w->line[len] = 0;
        if (!process_line(w, w->line, line_no, too_long, bad_nul, r))
            return false;
    }
    return true;
}

// Merges the entries into the present list and stages the result.
static void merge_and_stage(work_t *w, sdlist_result_t *r)
{
    const int count = w->count;
    memset(w->update, -1, sizeof w->update);
    memset(w->place, -1, sizeof w->place);
    memset(w->skip, 0, sizeof w->skip);
    memset(w->matched, 0, sizeof w->matched);

    // Of equal addresses in the file, the last one counts
    for (int i = 0; i < count; i++)
    {
        for (int j = i + 1; j < count; j++)
        {
            if (strcmp(w->entries[i].url, w->entries[j].url) == 0)
            {
                w->skip[i] = true;
                break;
            }
        }
    }

    // Addresses that are already in the list update their slots
    int updated = 0;
    for (int slot = 0; slot < STATIONS_SLOTS; slot++)
    {
        stations_read(slot, &w->tmp);
        if (!w->tmp.url[0])
            continue;
        for (int i = 0; i < count; i++)
        {
            if (w->skip[i] || w->matched[i] || strcmp(w->entries[i].url, w->tmp.url) != 0)
                continue;
            w->update[slot] = (int8_t)i;
            w->matched[i] = true;
            updated++;
            break;
        }
    }

    int pending = 0;
    for (int i = 0; i < count; i++)
    {
        if (!w->skip[i] && !w->matched[i])
            w->order[pending++] = (int8_t)i;
    }

    // New addresses: free slots first, then occupied non-favourites from the end, then favourites from the end
    int next = 0, added = 0, replaced = 0;
    for (int slot = 0; slot < STATIONS_SLOTS && next < pending; slot++)
    {
        if (!stations_used(slot) && w->update[slot] < 0)
        {
            w->place[slot] = w->order[next++];
            added++;
        }
    }
    for (int slot = STATIONS_SLOTS - 1; slot >= 0 && next < pending; slot--)
    {
        if (stations_used(slot) && !stations_favourite(slot) && w->update[slot] < 0)
        {
            w->place[slot] = w->order[next++];
            replaced++;
        }
    }
    for (int slot = STATIONS_SLOTS - 1; slot >= 0 && next < pending; slot--)
    {
        if (stations_used(slot) && stations_favourite(slot) && w->update[slot] < 0)
        {
            w->place[slot] = w->order[next++];
            replaced++;
        }
    }
    if (next < pending)
    {
        fail_parse(r, SDLIST_FULL, 0);
        return;
    }

    r->count = count;
    r->added = added;
    r->updated = updated;
    r->replaced = replaced;
    memset(r->changed, 0, sizeof r->changed);
    if (!stations_replace_begin())
    {
        r->error = SDLIST_STORAGE;
        return;
    }

    int used = 0, favourites = 0;
    for (int slot = 0; slot < STATIONS_SLOTS; slot++)
    {
        stations_read(slot, &w->tmp);
        const entry_t *e = w->update[slot] >= 0 ? &w->entries[w->update[slot]] : w->place[slot] >= 0 ? &w->entries[w->place[slot]] : NULL;
        if (e)
        {
            memset(&w->out, 0, sizeof w->out);
            utf8_copy(w->out.name, sizeof w->out.name, e->name);
            utf8_copy(w->out.url, sizeof w->out.url, e->url);
            stations_short_name(w->out.name, w->out.short_name);
            // An address that stays keeps its favourite mark, a new address in the slot does not
            w->out.preset = w->update[slot] >= 0 && w->tmp.preset;
        }
        else
        {
            w->out = w->tmp;
        }
        if (w->out.url[0])
        {
            used++;
            if (w->out.preset)
                favourites++;
        }
        if (strcmp(w->out.short_name, w->tmp.short_name) != 0 || strcmp(w->out.name, w->tmp.name) != 0 || strcmp(w->out.url, w->tmp.url) != 0 || w->out.preset != w->tmp.preset)
            r->changed[slot / 8] |= (uint8_t)(1 << slot % 8);
        if (!stations_replace_put(slot, &w->out))
        {
            stations_replace_cancel();
            r->error = SDLIST_STORAGE;
            return;
        }
    }
    r->used = used;
    r->favourites = favourites;
    r->error = SDLIST_OK;
}

void sdlist_prepare(sdlist_result_t *result)
{
    memset(result, 0, sizeof *result);
    stations_replace_cancel();

    work_t *w = heap_caps_calloc(1, sizeof *w, MALLOC_CAP_DMA);
    if (!w)
    {
        result->error = SDLIST_NO_MEM;
        return;
    }
    const sd_state_t state = sdcard_open_wait(&w->fs, CARD_WAIT);
    if (state == SD_BUSY)
    {
        result->error = SDLIST_BUSY;
        free(w);
        return;
    }
    if (state != SD_READABLE)
    {
        result->error = SDLIST_NO_CARD;
        free(w);
        return;
    }

    bool opened = false, ok = false;
    for (int i = 0; i < COUNT(s_files); i++)
    {
        char path[20];
        snprintf(path, sizeof path, "/%s", s_files[i]);
        if (f_open(&w->file, path, FA_READ) == FR_OK)
        {
            opened = true;
            snprintf(result->file, sizeof result->file, "%s", s_files[i]);
            break;
        }
    }
    if (!opened)
    {
        result->error = SDLIST_NO_FILE;
    }
    else if (read_list(w, result))
    {
        if (w->count == 0)
            result->error = SDLIST_EMPTY;
        else
            ok = true;
    }
    if (opened)
        f_close(&w->file);
    sdcard_close();

    if (ok)
        merge_and_stage(w, result);
    free(w->entries);
    free(w);
}

const char *sdlist_error_name(sdlist_error_t error)
{
    static const char *const names[] = { "ok", "cardBusy", "noCard", "noFile", "readError", "empty", "chars", "address", "nameless", "long", "full", "storage", "noMem" }; // the order corresponds to sdlist_error_t
    return error >= 0 && error < COUNT(names) ? names[error] : "storage";
}

const char *sdlist_error_text(sdlist_error_t error)
{
    static const char *const texts[] = {
        "Ok",
        "Cartao SD em uso, pare a reproducao do cartao",
        "Sem cartao SD legivel",
        "Arquivo radios.txt, radios.m3u ou radios.m3u8 nao encontrado no cartao SD",
        "Falha ao ler o arquivo",
        "O arquivo nao contem nenhuma emissora",
        "Caracteres nao permitidos ou texto invalido",
        "O endereco deve comecar com http:// ou https://",
        "Falta o nome da emissora",
        "Texto longo demais",
        "O arquivo tem mais de 70 emissoras",
        "Nao foi possivel salvar a lista",
        "Memoria insuficiente para ler o cartao SD",
    }; // the order corresponds to sdlist_error_t
    return error >= 0 && error < COUNT(texts) ? texts[error] : texts[COUNT(texts) - 1];
}
