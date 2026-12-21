# Host and device builds both use this file. The package makefile passes CC.
CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra
CPPFLAGS += -D_GNU_SOURCE
LDFLAGS ?=

TARGET = rediviva-splash
OBJS = splash.o puff.o dt_rotation.o rumble.o

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $(OBJS)

%.o: %.c rvbl.h rumble.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

rumble.o: rumble.c rumble.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ rumble.c

puff.o: puff.c puff.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ puff.c

dt_rotation.o: dt_rotation.c dt_rotation.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ dt_rotation.c

clean:
	rm -f $(OBJS) $(TARGET)
