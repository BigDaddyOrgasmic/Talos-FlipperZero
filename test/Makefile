CC     ?= cc
CFLAGS := -std=gnu11 -Wall -Wextra -Werror -O1 -g
CFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer
CFLAGS += -I ..

BIN_GRADE := host_grade_test
BIN_LOG   := host_log_test
BINARIES  := $(BIN_GRADE) $(BIN_LOG)

.PHONY: all run clean
all: run

$(BIN_GRADE): host_grade_test.c ../helpers/tls_grade.c ../helpers/tls_grade.h
	$(CC) $(CFLAGS) host_grade_test.c ../helpers/tls_grade.c -o $@

$(BIN_LOG): host_log_test.c ../helpers/tls_log.c ../helpers/tls_grade.c ../helpers/tls_log.h
	$(CC) $(CFLAGS) host_log_test.c ../helpers/tls_log.c ../helpers/tls_grade.c -o $@

run: $(BINARIES)
	./$(BIN_GRADE)
	./$(BIN_LOG)

clean:
	rm -rf $(BINARIES) $(BINARIES:%=%.dSYM)
