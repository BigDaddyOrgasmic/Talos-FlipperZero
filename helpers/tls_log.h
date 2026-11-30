/**
 * Talos's keyring log row: the on-disk CSV, as data.
 *
 * Deliberately free of every Flipper header, so the parser and the neighbour
 * search are compiled for the host and pinned by test/host_log_test.c. The file
 * is plain text a user may edit, so a malformed line is skipped rather than
 * shown as garbage.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "tls_grade.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Longest line any row can produce, newline and NUL included. */
#define TLS_LOG_LINE_MAX 128u

#define TLS_LOG_NAME_MAX  28u
#define TLS_LOG_BAND_MAX  12u
#define TLS_LOG_PROTO_MAX 16u
#define TLS_LOG_ROM_HEX   17u /* 16 hex digits and a NUL */

typedef struct {
    uint16_t year;
    uint8_t month, day, hour, minute;
    char letter[4];
    char band[TLS_LOG_BAND_MAX];
    bool scored;
    int16_t score;
    char proto[TLS_LOG_PROTO_MAX];
    char rom[TLS_LOG_ROM_HEX];
    char name[TLS_LOG_NAME_MAX];
} TlsLogRow;

/** Fill a row from a finished grade. The date is the caller's, so this stays
 *  free of the RTC. */
void tls_log_row_set(TlsLogRow* row, const TlsGrade* grade, const TlsReading* reading);

/** Format a row as one CSV line with a trailing newline. False when it would
 *  not fit, having written as much as it could. */
bool tls_log_format(const TlsLogRow* row, char* out, size_t out_sz);

/** Parse one line. False on anything malformed: wrong field count, a ROM that
 *  is not 16 hex digits, or a field outside its range. */
bool tls_log_parse(const char* line, TlsLogRow* out);

/** 16 hex digits back into 8 ROM bytes. False on anything else. */
bool tls_log_rom(const char* hex, uint8_t* out);

/** Nearest logged serial of the same family, as an accumulator so the file walk
 *  stays in the store and the arithmetic stays testable. */
typedef struct {
    uint8_t family;
    uint64_t mine;
    uint64_t best;
    bool found;
} TlsNeighbour;

void tls_neighbour_init(TlsNeighbour* n, const uint8_t* rom);
void tls_neighbour_offer(TlsNeighbour* n, const char* line);

/** Bytes to skip so only the last `window` bytes of a file are read. */
size_t tls_log_tail_offset(size_t file_size, size_t window);

#ifdef __cplusplus
}
#endif
