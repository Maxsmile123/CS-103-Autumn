CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -Werror -g

TARGET = memory10
SOURCES = main.c allocator.c records.c
HEADERS = allocator.h records.h

$(TARGET): $(SOURCES) $(HEADERS)
	$(CC) $(CFLAGS) $(SOURCES) -o $(TARGET)

.PHONY: clean

clean:
	rm -f $(TARGET)