CC = gcc
CFLAGS-common = -std=gnu18 -Wall -Wextra -Werror -pedantic
CFLAGS = $(CFLAGS-common) -O2
CFLAGS-dbg = $(CFLAGS-common) -Og -ggdb -DDEBUG
TARGET = wsh
SRC = $(TARGET).c utils.c
HEADERS = $(TARGET).h utils.h

all: $(TARGET) $(TARGET)-dbg

$(TARGET): $(SRC) $(HEADERS)
	$(CC) $(CFLAGS) $(SRC) -o $@

$(TARGET)-dbg: $(SRC) $(HEADERS)
	$(CC) $(CFLAGS-dbg) $(SRC) -o $@

format:
	clang-format -i $(SRC) $(HEADERS)
	clang-tidy -fix $(SRC) -- $(CFLAGS-common)

clean:
	rm -f $(TARGET) $(TARGET)-dbg *.o

test:
	cd .. && rm -rf tests/ && git restore tests/ && cd tests && ./run-tests.sh -c -v

.PHONY: all clean format test
