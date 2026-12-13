# KScope baseline sample project.
#   make         - builds the sample cleanly
#   make broken  - recurses into src/util and fails with one warning and one error
CC ?= cc
CFLAGS ?=
WARN = -Wall
SRCS = src/main.c src/shapes.c src/util/log.c src/util/strutil.c

all: sample

sample: $(SRCS)
	$(CC) $(WARN) $(CFLAGS) -Iinclude -o $@ $(SRCS)

broken:
	$(MAKE) -C src/util broken CC="$(CC)" CFLAGS="$(CFLAGS)"

clean:
	rm -f sample src/util/*.o cscope.* tags

.PHONY: all broken clean
