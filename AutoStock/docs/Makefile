
CC = gcc
CFLAGS = -Wall -Wextra -I/usr/include/postgresql
LDFLAGS = -lpq

SRC = src/main_autostock.c
BIN = src/main_autostock

all: $(BIN)

$(BIN): $(SRC)
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

run: $(BIN)
	./$(BIN)

clean:
	rm -f $(BIN)

.PHONY: all run clean

