
CC = gcc
CFLAGS = -Wall -Wextra -I/usr/include/postgresql
LDFLAGS = -lpq

SRC = main_autostock.c
BIN = main_autostock

all: $(BIN)

$(BIN): $(SRC)
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

run: $(BIN)
	./$(BIN)

clean:
	rm -f $(BIN)

.PHONY: all run clean
