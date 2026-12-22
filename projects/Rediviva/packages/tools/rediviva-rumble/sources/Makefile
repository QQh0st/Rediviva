# Host and device builds both use this file. The package makefile passes CC.
CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra
CPPFLAGS += -D_GNU_SOURCE
LDFLAGS ?=

TARGET = rediviva-rumble-pulse

.PHONY: all clean

all: $(TARGET)

$(TARGET): pulse.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ pulse.c

clean:
	rm -f $(TARGET)
