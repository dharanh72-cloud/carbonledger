# CarbonLedger (C) - build and test
CC      ?= gcc
# Warnings are errors in CI only (make CFLAGS="-Wall -Wextra -Werror -O2 -Iinclude"), so a newer
# compiler that adds a warning does not stop someone from building locally.
CFLAGS  ?= -Wall -Wextra -O2 -Iinclude
SRC      = $(wildcard src/*.c)

all: carbonledger

carbonledger: $(SRC) $(wildcard include/*.h)
	$(CC) $(CFLAGS) $(SRC) -o $@

test: carbonledger
	bash tests/smoke.sh ./carbonledger

clean:
	rm -f carbonledger carbonledger.exe carbonledger.dat

.PHONY: all test clean
