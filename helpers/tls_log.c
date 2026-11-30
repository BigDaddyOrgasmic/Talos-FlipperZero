#include "tls_log.h"

void tls_log_row_set(TlsLogRow* row, const TlsGrade* grade, const TlsReading* reading) {
    (void)row;
    (void)grade;
    (void)reading;
}

bool tls_log_format(const TlsLogRow* row, char* out, size_t out_sz) {
    (void)row;
    (void)out;
    (void)out_sz;
    return false;
}

bool tls_log_parse(const char* line, TlsLogRow* out) {
    (void)line;
    (void)out;
    return false;
}

bool tls_log_rom(const char* hex, uint8_t* out) {
    (void)hex;
    (void)out;
    return false;
}

void tls_neighbour_init(TlsNeighbour* n, const uint8_t* rom) {
    (void)n;
    (void)rom;
}

void tls_neighbour_offer(TlsNeighbour* n, const char* line) {
    (void)n;
    (void)line;
}

size_t tls_log_tail_offset(size_t file_size, size_t window) {
    (void)file_size;
    (void)window;
    return 0;
}
