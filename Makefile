CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -std=c11 -D_POSIX_C_SOURCE=200809L
LDFLAGS ?= -lm

.PHONY: test clean

test: auto_test
	./auto_test

auto_test: examples/auto_test.c sk_auto.h
	$(CC) $(CFLAGS) -I. examples/auto_test.c -o auto_test $(LDFLAGS)

clean:
	rm -f auto_test *.o *.out
