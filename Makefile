# pystd -- build the driver.
#
#   make            optimized build: ./pystd
#   make driver-san strict sanitized build: ./pystd-san
#   make clean
#
# Both builds use -std=c99 -Wall -Wextra -Werror. driver-san adds
# -fsanitize=address,undefined and halts on the first sanitizer error: this
# is the build the project's checks use, so undefined behaviour fails a
# check instead of passing silently.
#
# The checks never build the whole library at once: ref/build.sh builds one
# function (driver + that one src file) and stubs every other function with
# abort(), so a single-function pull request can be checked before the whole
# library is complete.

CC ?= cc
CSTD := -std=c99
WARN := -Wall -Wextra -Werror
SAN  := -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all
INC  := -Iinclude
SRC  := driver.c $(wildcard src/*.c)
HDR  := include/pystd.h

.PHONY: all clean
all: pystd

pystd: $(SRC) $(HDR)
	$(CC) $(CSTD) $(WARN) $(INC) -O2 $(SRC) -o pystd

pystd-san: $(SRC) $(HDR)
	$(CC) $(CSTD) $(WARN) $(INC) $(SAN) $(SRC) -o pystd-san

clean:
	rm -f pystd pystd-san