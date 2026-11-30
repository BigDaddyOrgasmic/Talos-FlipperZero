#include "tls_store.h"

#include "tls_log.h"

#include <furi_hal.h>
#include <storage/storage.h>
#include <toolbox/saved_struct.h>
#include <toolbox/stream/stream.h>
#include <toolbox/stream/file_stream.h>
#include <datetime/datetime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TLS_SETTINGS_PATH    APP_DATA_PATH("settings.bin")
#define TLS_LOG_PATH         APP_DATA_PATH("keyring.csv")
#define TLS_SETTINGS_MAGIC   0x7A
#define TLS_SETTINGS_VERSION 1

/* How many entries we hold in memory while scanning the file. The log itself
 * may grow without limit; only the newest slice is ever rendered, and the
 * neighbour search streams the whole file without buffering it. */
#define TLS_LOG_WINDOW 20

static void tls_store_ensure_dir(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, STORAGE_APP_DATA_PATH_PREFIX);
    furi_record_close(RECORD_STORAGE);
}

/* ------------------------------------------------------------ hold times --- */

static const uint32_t hold_ticks[TlsHoldCount] = {100, 200, 600}; /* 100 ms ticks */
static const char* const hold_labels[TlsHoldCount] = {"10 s", "20 s", "60 s"};

uint32_t tls_hold_ticks(uint8_t hold) {
    if(hold >= TlsHoldCount) hold = TlsHold20s;
    return hold_ticks[hold];
}

const char* tls_hold_label(uint8_t hold) {
    if(hold >= TlsHoldCount) hold = TlsHold20s;
    return hold_labels[hold];
}

/* ----------------------------------------------------------- settings ----- */

void tls_store_settings_save(const TalosSettings* s) {
    furi_assert(s);
    tls_store_ensure_dir();
    saved_struct_save(
        TLS_SETTINGS_PATH, s, sizeof(TalosSettings), TLS_SETTINGS_MAGIC, TLS_SETTINGS_VERSION);
}

void tls_store_settings_load(TalosSettings* s) {
    furi_assert(s);
    TalosSettings loaded;
    if(!saved_struct_load(
           TLS_SETTINGS_PATH,
           &loaded,
           sizeof(TalosSettings),
           TLS_SETTINGS_MAGIC,
           TLS_SETTINGS_VERSION)) {
        return; /* nothing valid on disk - the caller keeps its defaults */
    }
    /* Never let a file on the SD card index an array. */
    if(loaded.hold >= TlsHoldCount) loaded.hold = TlsHold20s;
    /* Booleans index a two-element label table and drive the value index, so
     * anything but 0 or 1 has to be normalised, not carried. */
    loaded.sound = loaded.sound ? true : false;
    loaded.vibro = loaded.vibro ? true : false;
    loaded.led = loaded.led ? true : false;
    loaded.logging = loaded.logging ? true : false;
    loaded.neighbours = loaded.neighbours ? true : false;
    *s = loaded;
}

/* -------------------------------------------------------------- log ------- */

bool tls_store_log_append(const TlsGrade* grade, const TlsReading* reading) {
    furi_assert(grade);
    furi_assert(reading);
    tls_store_ensure_dir();

    TlsLogRow row;
    tls_log_row_set(&row, grade, reading);

    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    row.year = (uint16_t)dt.year;
    row.month = dt.month;
    row.day = dt.day;
    row.hour = dt.hour;
    row.minute = dt.minute;

    char line[TLS_LOG_LINE_MAX];
    if(!tls_log_format(&row, line, sizeof(line))) return false;
    const size_t len = strlen(line);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    bool ok = false;
    if(storage_file_open(file, TLS_LOG_PATH, FSAM_WRITE, FSOM_OPEN_APPEND)) {
        ok = storage_file_write(file, line, len) == len;
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

/* Only the newest slice of the log is ever useful: a site survey is walked in
 * one sitting, and the log has no cap. Reading the tail bounds both the time
 * and the memory a grade costs. */
#define TLS_LOG_TAIL_BYTES (32u * 1024u)

/* Seek to the requested tail and drop the fragment the seek lands in. False
 * when there is nothing left to read. */
static bool log_tail_begin(Stream* stream, FuriString* line) {
    const size_t skip = tls_log_tail_offset(stream_size(stream), TLS_LOG_TAIL_BYTES);
    if(skip == 0) return true;
    if(!stream_seek(stream, (int32_t)skip, StreamOffsetFromStart)) return false;
    return stream_read_line(stream, line);
}

uint8_t tls_store_log_render(FuriString* out, uint8_t max) {
    furi_assert(out);
    if(max == 0) return 0;
    if(max > TLS_LOG_WINDOW) max = TLS_LOG_WINDOW;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    Stream* stream = file_stream_alloc(storage);
    /* On the heap: twenty entries is about 1.8 KB, and this runs on a 4 KB app
     * stack that the widget and FuriString are already drawing from. */
    TlsLogRow* ring = malloc(sizeof(TlsLogRow) * max);
    uint8_t count = 0;
    uint8_t head = 0;

    if(file_stream_open(stream, TLS_LOG_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        FuriString* line = furi_string_alloc();
        if(log_tail_begin(stream, line)) {
            while(stream_read_line(stream, line)) {
                TlsLogRow row;
                /* Anything that does not parse cleanly is skipped rather than
                 * shown as garbage. */
                if(!tls_log_parse(furi_string_get_cstr(line), &row)) continue;

                ring[head] = row;
                head = (uint8_t)((head + 1) % max);
                if(count < max) count++;
            }
        }
        furi_string_free(line);
    }

    stream_free(stream);
    furi_record_close(RECORD_STORAGE);

    /* Newest first: walk the ring backwards from the most recent write. */
    for(uint8_t i = 0; i < count; i++) {
        const uint8_t idx = (uint8_t)((head + max - 1 - i) % max);
        const TlsLogRow* e = &ring[idx];
        if(e->scored) {
            furi_string_cat_printf(
                out, "\e#%s  %d/100  %s\e#\n", e->letter, (int)e->score, e->band);
        } else {
            furi_string_cat_printf(out, "\e#--  %s\e#\n", e->band);
        }
        furi_string_cat_printf(
            out,
            "%s\n%s\n%02u-%02u %02u:%02u\n\n",
            e->name,
            e->rom,
            (unsigned)e->day,
            (unsigned)e->month,
            (unsigned)e->hour,
            (unsigned)e->minute);
    }

    free(ring);
    return count;
}

bool tls_store_log_clear(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    /* storage_simply_remove() reports success when the file was never there, so
     * ask first - otherwise "Cleared" would be claimed over an empty log. */
    const bool existed = storage_common_exists(storage, TLS_LOG_PATH);
    const bool removed = storage_simply_remove(storage, TLS_LOG_PATH);
    furi_record_close(RECORD_STORAGE);
    return existed && removed;
}

const char* tls_store_log_path(void) {
    return TLS_LOG_PATH;
}

bool tls_store_nearest_delta(const uint8_t* rom, uint8_t rom_len, uint64_t* out_delta) {
    furi_assert(rom);
    furi_assert(out_delta);
    if(rom_len < TLS_ROM_LEN) return false;

    TlsNeighbour near;
    tls_neighbour_init(&near, rom);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    Stream* stream = file_stream_alloc(storage);

    if(file_stream_open(stream, TLS_LOG_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        FuriString* line = furi_string_alloc();
        if(log_tail_begin(stream, line)) {
            while(stream_read_line(stream, line)) {
                tls_neighbour_offer(&near, furi_string_get_cstr(line));
            }
        }
        furi_string_free(line);
    }

    stream_free(stream);
    furi_record_close(RECORD_STORAGE);

    if(near.found) *out_delta = near.best;
    return near.found;
}
