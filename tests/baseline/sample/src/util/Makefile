# Builds the deliberately broken file; used by the top-level "broken" target.
CC ?= cc
CFLAGS ?=
WARN = -Wall

broken:
	$(CC) $(WARN) $(CFLAGS) -I../../include -c broken.c -o broken.o

.PHONY: broken
