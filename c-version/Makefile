# CarbonLedger (C) - build and test
CC      ?= gcc
# Warnings are errors in CI only (make CFLAGS="-Wall -Wextra -Werror -O2 -Iinclude"), so a newer
# compiler that adds a warning does not stop someone from building locally.
CFLAGS  ?= -Wall -Wextra -O2 -Iinclude
SRC      = $(wildcard src/*.c)
LIBSRC   = $(filter-out src/main.c,$(SRC))

all: carbonledger

carbonledger: $(SRC) $(wildcard include/*.h)
	$(CC) $(CFLAGS) $(SRC) -o $@

test_sha256: tests/test_sha256.c $(LIBSRC) $(wildcard include/*.h)
	$(CC) $(CFLAGS) tests/test_sha256.c $(LIBSRC) -o $@

test: carbonledger test_sha256
	./test_sha256
	bash tests/smoke.sh ./carbonledger

clean:
	rm -f carbonledger carbonledger.exe test_sha256 test_sha256.exe carbonledger.dat carbonledger.anchor

.PHONY: all test clean
