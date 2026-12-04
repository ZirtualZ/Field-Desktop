CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -Wpedantic
PKG_CONFIG ?= pkg-config
WEBKIT_CFLAGS = $(shell $(PKG_CONFIG) --cflags gtk+-3.0 webkit2gtk-4.1)
WEBKIT_LIBS = $(shell $(PKG_CONFIG) --libs gtk+-3.0 webkit2gtk-4.1)

.PHONY: all clean

all: webkit-shell

webkit-shell: main.c
	$(CC) $(CFLAGS) $(WEBKIT_CFLAGS) -std=c11 -o $@ $< $(WEBKIT_LIBS)

clean:
	rm -f webkit-shell