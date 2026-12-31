// Copyright (C) 2026 DIYLAB-DE
// This file is part of CYD-Radio, licensed under the GNU General Public License version 3, see LICENSE. Additional permissions under section 7 apply, see ADDITIONAL-PERMISSION.md.

#ifndef SDLIST_H
#define SDLIST_H

#include <stdbool.h>
#include <stdint.h>
#include "stations.h"

// Reads a station list from the root of the SD card (`radios.txt`, `radios.m3u` or `radios.m3u8`), merges it into the present list and keeps the result ready for stations_replace_commit() / app_apply_import(). Needs stations_init() and sdcard_init().

/**
 * @brief Reasons for refusing the list from the SD card
 */
typedef enum
{
    SDLIST_OK,         ///< the new list is ready to be committed
    SDLIST_BUSY,       ///< the card is in use at the moment
    SDLIST_NO_CARD,    ///< no readable card
    SDLIST_NO_FILE,    ///< none of the accepted file names exists
    SDLIST_READ_ERROR, ///< the file could not be read
    SDLIST_EMPTY,      ///< the file contains no station
    SDLIST_CHARS,      ///< a text contains control characters or is not valid UTF-8
    SDLIST_ADDRESS,    ///< the address does not begin with http:// or https://
    SDLIST_NAMELESS,   ///< an entry has an address but no name
    SDLIST_LONG,       ///< a name or address is too long, or the line is too long
    SDLIST_FULL,       ///< more than `STATIONS_SLOTS` entries
    SDLIST_STORAGE,    ///< the new list cannot be stored
    SDLIST_NO_MEM      ///< not enough memory to read the card
} sdlist_error_t;

/**
 * @brief Result of preparing a list from the SD card
 */
typedef struct
{
    sdlist_error_t error;                    ///< reason for the refusal, SDLIST_OK if the list was staged
    int line;                                ///< line in the file the error is about, 0 for none
    int count;                               ///< number of entries in the file
    int added;                               ///< new stations placed in empty slots
    int updated;                             ///< entries whose address was already in the list
    int replaced;                            ///< new stations that took the place of existing ones
    int used;                                ///< number of stations in the resulting list
    int favourites;                          ///< number of favourites in the resulting list
    uint8_t changed[STATIONS_SLOTS / 8 + 1]; ///< one bit for each slot that differs from the present list, slot 0 is the lowest bit of the first byte
    char file[16];                           ///< name of the file that was read, "" if none
} sdlist_result_t;

/**
 * @brief Reads the list from the SD card, merges it and keeps the result ready
 * @param result Filled with the outcome. On success the new list is staged and only stations_replace_commit() puts it into effect; the caller must apply or discard it
 *
 * A previous staged list is discarded first. An address that is already in the list updates its entry in the same slot and keeps its favourite mark. New addresses go to the first empty slots, then replace occupied slots from the highest non-favourite down, then favourites from the highest down. Replaced entries are not favourites. The file must contain at most `STATIONS_SLOTS` entries.
 */
void sdlist_prepare(sdlist_result_t *result);

/**
 * @brief Returns a short name of an error for the web interface
 */
const char *sdlist_error_name(sdlist_error_t error);

/**
 * @brief Returns a message in Brazilian Portuguese for the serial console
 */
const char *sdlist_error_text(sdlist_error_t error);

#endif // SDLIST_H
