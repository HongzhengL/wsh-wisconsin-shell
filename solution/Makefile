CC = gcc
CFLAGS-common = -std=gnu18 -Wall -Wextra -Werror -pedantic
CFLAGS = $(CFLAGS-common) -O2
CFLAGS-dbg = $(CFLAGS-common) -Og -ggdb -DDEBUG
TARGET = wsh
SRC = $(TARGET).c
all: $(TARGET) $(TARGET)-dbg

$(TARGET): $(SRC) $(TARGET).h
	$(CC) $(CFLAGS) $< -o $@

$(TARGET)-dbg: $(SRC) $(TARGET).h
	$(CC) $(CFLAGS-dbg) $< -o $@

format:
	clang-format -i $(SRC) $(TARGET).h
	clang-tidy $(SRC) -- $(CFLAGS)

clean:
	rm -f $(TARGET) $(TARGET)-dbg *.o

test:
	cd .. && git restore tests/ && cd tests && ./run-tests.sh -c -v

.PHONY: all clean format test
