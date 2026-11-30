/**
 * Host tests for Talos's keyring log row.
 *
 * The CSV is the one file Talos both writes and reads back, on a card the user
 * can edit, and it feeds the neighbourhood penalty. It is plain C so this file
 * can exist; every malformed shape below is a line the device must skip rather
 * than display.
 *
 *   make -C test
 */
#include "../helpers/tls_log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks = 0;
static unsigned failures = 0;

#define CHECK(cond, ...)                                  \
    do {                                                  \
        checks++;                                         \
        if(!(cond)) {                                     \
            failures++;                                   \
            printf("  FAIL %s:%d  ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                          \
            printf("\n");                                 \
        }                                                 \
    } while(0)

#define CHECK_EQ_INT(got, want, ...)                                        \
    do {                                                                    \
        checks++;                                                           \
        if((long)(got) != (long)(want)) {                                   \
            failures++;                                                     \
            printf("  FAIL %s:%d  ", __FILE__, __LINE__);                   \
            printf(__VA_ARGS__);                                            \
            printf(" (got %ld, want %ld)\n", (long)(got), (long)(want));    \
        }                                                                   \
    } while(0)

#define CHECK_EQ_STR(got, want, ...)                                        \
    do {                                                                    \
        checks++;                                                           \
        if(strcmp((got), (want)) != 0) {                                    \
            failures++;                                                     \
            printf("  FAIL %s:%d  ", __FILE__, __LINE__);                   \
            printf(__VA_ARGS__);                                            \
            printf(" (got \"%s\", want \"%s\")\n", (got), (want));          \
        }                                                                   \
    } while(0)

/* A grade and a reading that fill every column of a row. */
static void sample(TlsGrade* g, TlsReading* r) {
    memset(g, 0, sizeof(*g));
    memset(r, 0, sizeof(*r));
    r->proto = TlsProtoDallas;
    r->data_len = 8;
    r->data[0] = 0x01;
    for(int i = 1; i <= 6; i++) r->data[i] = (uint8_t)i;
    r->data[7] = tls_crc8(r->data, 7);
    r->crc_ok = true;
    g->scored = true;
    g->score = 22;
    g->band = TlsBandCloneable;
    snprintf(g->letter, sizeof(g->letter), "F");
    snprintf(g->name, sizeof(g->name), "DS1990A / DS2401");
}

static void fill_row(TlsLogRow* row) {
    TlsGrade g;
    TlsReading r;
    sample(&g, &r);
    tls_log_row_set(row, &g, &r);
    row->year = 2026;
    row->month = 11;
    row->day = 30;
    row->hour = 5;
    row->minute = 4;
}

static void test_round_trip(void) {
    printf("Round trip\n");

    TlsLogRow row;
    fill_row(&row);
    char line[TLS_LOG_LINE_MAX] = {0};
    CHECK(tls_log_format(&row, line, sizeof(line)), "a full row must fit");

    TlsLogRow back = {0};
    CHECK(tls_log_parse(line, &back), "our own line must parse");
    CHECK_EQ_INT(back.year, 2026, "year");
    CHECK_EQ_INT(back.month, 11, "month");
    CHECK_EQ_INT(back.day, 30, "day");
    CHECK_EQ_INT(back.hour, 5, "hour");
    CHECK_EQ_INT(back.minute, 4, "minute");
    CHECK_EQ_STR(back.letter, "F", "letter");
    CHECK_EQ_STR(back.band, "CLONEABLE", "band");
    CHECK_EQ_INT(back.scored, 1, "scored");
    CHECK_EQ_INT(back.score, 22, "score");
    CHECK_EQ_STR(back.proto, "Dallas 1-Wire", "proto");
    CHECK_EQ_STR(back.rom, "01010203040506BD", "rom");
    CHECK_EQ_STR(back.name, "DS1990A / DS2401", "name");
}

static void test_line_budget(void) {
    printf("Worst case line width\n");

    TlsLogRow row;
    fill_row(&row);
    row.year = 65535;
    row.score = -32768;
    snprintf(row.name, sizeof(row.name), "ABCDEFGHIJKLMNOPQRSTUVWXYZ0");
    snprintf(row.band, sizeof(row.band), "NOT A KEY");
    snprintf(row.proto, sizeof(row.proto), "Dallas 1-Wire");

    char line[TLS_LOG_LINE_MAX] = {0};
    CHECK(tls_log_format(&row, line, sizeof(line)), "the widest row must fit TLS_LOG_LINE_MAX");
    const size_t len = strlen(line);
    CHECK(len > 0, "the formatter must write something");
    CHECK(len < TLS_LOG_LINE_MAX, "and must be NUL-terminated inside it");
    if(len > 0) CHECK(line[len - 1] == '\n', "every line ends with a newline");
}

static void test_rejects(void) {
    printf("Malformed lines\n");

    TlsLogRow row = {0};
    const char* good = "2026-11-30,05:04,F,CLONEABLE,1,22,Dallas 1-Wire,01D0000000,DS1990A";
    CHECK(tls_log_parse(good, &row), "the control line parses");
    CHECK(tls_log_parse("2026-11-30,05:04,F,CLONEABLE,1,22,Dallas 1-Wire,01D0000000,DS1990A\r", &row),
          "a CRLF line parses");
    CHECK(!tls_log_parse("2026-11-30,05:04,F,CLONEABLE,1,22,Dallas 1-Wire,01D0000000", &row),
          "eleven fields rejected");
    CHECK(tls_log_parse("2026-11-30,05:04,F,CLONEABLE,1,22,Dallas 1-Wire,01D0000000,DS1990A,extra", &row),
          "a trailing column stays in the name");
    CHECK_EQ_STR(row.name, "DS1990A,extra", "and is not lost");
    CHECK(!tls_log_parse("2026-13-30,05:04,F,CLONEABLE,1,22,Dallas 1-Wire,01D0000000,DS1990A", &row),
          "month 13 rejected");
    CHECK(!tls_log_parse("2026-11-30,24:04,F,CLONEABLE,1,22,Dallas 1-Wire,01D0000000,DS1990A", &row),
          "hour 24 rejected");
    CHECK(!tls_log_parse("2026-11-30,05:60,F,CLONEABLE,1,22,Dallas 1-Wire,01D0000000,DS1990A", &row),
          "minute 60 rejected");
    CHECK(!tls_log_parse("2026-11-30,05:04,F,CLONEABLE,1,101,Dallas 1-Wire,01D0000000,DS1990A", &row),
          "score 101 rejected");
    uint8_t out[TLS_ROM_LEN];
    CHECK(tls_log_parse("2026-11-30,05:04,F,CLONEABLE,1,22,Dallas 1-Wire,01D000Z000,DS1990A", &row),
          "a malformed ROM field is still a parseable row");
    CHECK(!tls_log_rom(row.rom, out), "but it does not convert to bytes");
    CHECK(!tls_log_parse("", &row), "empty line rejected");
    CHECK(!tls_log_parse(NULL, &row), "NULL line rejected");
}

static void test_rom(void) {
    printf("ROM field\n");

    uint8_t out[TLS_ROM_LEN];
    CHECK(tls_log_rom("01010203040506BD", out), "16 hex digits parse");
    CHECK_EQ_INT(out[0], 0x01, "first byte");
    CHECK_EQ_INT(out[6], 0x06, "last byte");
    CHECK(!tls_log_rom("01D0", out), "4 hex digits are not a ROM");
    CHECK(!tls_log_rom("01010203040506BDA", out), "17 hex digits are not a ROM");
    CHECK(!tls_log_rom("-", out), "a dash is not a ROM");

    /* A Cyfral row is well formed but has no ROM of its own. */
    TlsLogRow row = {0};
    CHECK(tls_log_parse("2026-11-30,05:04,F,REPLAYABLE,1,0,Cyfral,5AA5,Cyfral", &row),
          "a 2-byte intercom row still parses");
    CHECK(!tls_log_rom(row.rom, out), "but its field is not a ROM");
}

static void test_neighbour(void) {
    printf("Neighbour accumulator\n");

    uint8_t mine[TLS_ROM_LEN];
    CHECK(tls_log_rom("0100000000000000", mine), "seed ROM");
    TlsNeighbour n;
    tls_neighbour_init(&n, mine);
    CHECK_EQ_INT(n.found, 0, "nothing found yet");

    tls_neighbour_offer(&n, "2026-11-30,05:04,F,CLONEABLE,1,22,Dallas 1-Wire,0100000000000000,self");
    CHECK_EQ_INT(n.found, 0, "the same serial is not a neighbour");

    tls_neighbour_offer(&n, "2026-11-30,05:04,F,CLONEABLE,1,22,Dallas 1-Wire,FF00000000000000,other family");
    CHECK_EQ_INT(n.found, 0, "a different family is ignored");

    tls_neighbour_offer(&n, "2026-11-30,05:04,F,CLONEABLE,1,22,Dallas 1-Wire,0109000000000000,nine away");
    CHECK_EQ_INT(n.found, 1, "a same-family serial is found");
    CHECK_EQ_INT(n.best, 9, "delta recorded");

    tls_neighbour_offer(&n, "2026-11-30,05:04,F,CLONEABLE,1,22,Dallas 1-Wire,0103000000000000,three away");
    CHECK_EQ_INT(n.best, 3, "the nearest wins");

    tls_neighbour_offer(&n, "garbage");
    CHECK_EQ_INT(n.best, 3, "an unparsable line changes nothing");
}

static void test_tail_offset(void) {
    printf("Tail offset\n");

    CHECK_EQ_INT(tls_log_tail_offset(0, 100), 0, "empty file");
    CHECK_EQ_INT(tls_log_tail_offset(60, 100), 0, "file shorter than the window");
    CHECK_EQ_INT(tls_log_tail_offset(100, 100), 0, "exactly the window");
    CHECK_EQ_INT(tls_log_tail_offset(101, 100), 1, "one byte over");
    CHECK_EQ_INT(tls_log_tail_offset(1000, 100), 900, "large file");
    CHECK_EQ_INT(tls_log_tail_offset(10, 0), 10, "zero window");
}

int main(void) {
    printf("\nTalos log row\n=============\n\n");

    test_round_trip();
    test_line_budget();
    test_rejects();
    test_rom();
    test_neighbour();
    test_tail_offset();

    printf("\n%u checks, %u failures\n\n", checks, failures);
    if(failures) {
        printf("FAILED\n");
        return 1;
    }
    printf("OK\n");
    return 0;
}
