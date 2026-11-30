#include "tls_log.h"

#include <stdio.h>
#include <string.h>

#define TLS_LOG_FIELDS 12

/* Commas and newlines would split a field in two. The name comes from the
 * grader's tables, but the file is plain text a user may edit, so it is
 * sanitised on the way out rather than trusted on the way back in. */
static void csv_safe(char* out, size_t out_sz, const char* in) {
    size_t n = 0;
    for(; in[n] != '\0' && n + 1 < out_sz; n++) {
        const char c = in[n];
        out[n] = (c == ',' || c == '\n' || c == '\r') ? ' ' : c;
    }
    out[n] = '\0';
}

/* Unbroken hex, so one field holds a whole ROM. */
static void rom_hex(char* out, size_t out_sz, const uint8_t* data, uint8_t len) {
    static const char digits[] = "0123456789ABCDEF";
    size_t n = 0;
    for(uint8_t i = 0; i < len && n + 2 < out_sz; i++) {
        out[n++] = digits[data[i] >> 4];
        out[n++] = digits[data[i] & 0x0F];
    }
    out[n] = '\0';
}

static int hex_nibble(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    if(c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

void tls_log_row_set(TlsLogRow* row, const TlsGrade* grade, const TlsReading* reading) {
    if(row == NULL || grade == NULL || reading == NULL) return;
    memset(row, 0, sizeof(*row));
    csv_safe(row->letter, sizeof(row->letter), grade->letter);
    csv_safe(row->band, sizeof(row->band), tls_band_label(grade->band));
    csv_safe(row->proto, sizeof(row->proto), tls_proto_label(reading->proto));
    csv_safe(row->name, sizeof(row->name), grade->name);
    row->scored = grade->scored;
    row->score = (int16_t)grade->score;
    rom_hex(row->rom, sizeof(row->rom), reading->data, reading->data_len);
    if(row->rom[0] == '\0') snprintf(row->rom, sizeof(row->rom), "-");
}

bool tls_log_format(const TlsLogRow* row, char* out, size_t out_sz) {
    if(row == NULL || out == NULL || out_sz == 0) return false;
    const int n = snprintf(
        out,
        out_sz,
        "%04u-%02u-%02u,%02u:%02u,%s,%s,%u,%d,%s,%s,%s\n",
        (unsigned)row->year,
        (unsigned)row->month,
        (unsigned)row->day,
        (unsigned)row->hour,
        (unsigned)row->minute,
        row->letter,
        row->band,
        row->scored ? 1u : 0u,
        (int)row->score,
        row->proto,
        row->rom,
        row->name);
    return n > 0 && (size_t)n < out_sz;
}

bool tls_log_rom(const char* hex, uint8_t* out) {
    if(hex == NULL || out == NULL) return false;
    if(strlen(hex) != TLS_ROM_LEN * 2) return false;
    for(uint8_t i = 0; i < TLS_ROM_LEN; i++) {
        const int hi = hex_nibble(hex[i * 2]);
        const int lo = hex_nibble(hex[i * 2 + 1]);
        if(hi < 0 || lo < 0) return false;
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return true;
}

bool tls_log_parse(const char* line, TlsLogRow* out) {
    if(line == NULL || out == NULL) return false;

    unsigned year, month, day, hour, minute, scored;
    int score;
    char letter[4] = {0};
    char band[TLS_LOG_BAND_MAX] = {0};
    char proto[TLS_LOG_PROTO_MAX] = {0};
    char rom[TLS_LOG_ROM_HEX] = {0};
    char name[TLS_LOG_NAME_MAX] = {0};

    /* Widths are one less than each buffer, so sscanf cannot overrun; a line
     * that does not fill all twelve fields is skipped, not guessed at. */
    if(sscanf(
           line,
           "%u-%u-%u,%u:%u,%3[^,],%11[^,],%u,%d,%15[^,],%16[^,],%27[^\r\n]",
           &year,
           &month,
           &day,
           &hour,
           &minute,
           letter,
           band,
           &scored,
           &score,
           proto,
           rom,
           name) != TLS_LOG_FIELDS) {
        return false;
    }

    if(month < 1 || month > 12) return false;
    if(day < 1 || day > 31) return false;
    if(hour > 23 || minute > 59) return false;
    if(score < -1 || score > 100) return false;

    memset(out, 0, sizeof(*out));
    out->year = (uint16_t)year;
    out->month = (uint8_t)month;
    out->day = (uint8_t)day;
    out->hour = (uint8_t)hour;
    out->minute = (uint8_t)minute;
    out->score = (int16_t)score;
    out->scored = scored != 0;
    snprintf(out->letter, sizeof(out->letter), "%s", letter);
    snprintf(out->band, sizeof(out->band), "%s", band);
    snprintf(out->proto, sizeof(out->proto), "%s", proto);
    snprintf(out->rom, sizeof(out->rom), "%s", rom);
    snprintf(out->name, sizeof(out->name), "%s", name);
    return true;
}

void tls_neighbour_init(TlsNeighbour* n, const uint8_t* rom) {
    if(n == NULL || rom == NULL) return;
    n->family = rom[0];
    n->mine = tls_rom_serial(rom);
    n->best = 0;
    n->found = false;
}

void tls_neighbour_offer(TlsNeighbour* n, const char* line) {
    if(n == NULL || line == NULL) return;

    TlsLogRow row;
    uint8_t other[TLS_ROM_LEN];
    if(!tls_log_parse(line, &row)) return;
    if(!tls_log_rom(row.rom, other)) return;
    if(other[0] != n->family) return;

    const uint64_t theirs = tls_rom_serial(other);
    if(theirs == n->mine) return; /* the same key, read again */

    const uint64_t delta = (theirs > n->mine) ? (theirs - n->mine) : (n->mine - theirs);
    if(!n->found || delta < n->best) {
        n->best = delta;
        n->found = true;
    }
}

size_t tls_log_tail_offset(size_t file_size, size_t window) {
    return (file_size > window) ? file_size - window : 0;
}
