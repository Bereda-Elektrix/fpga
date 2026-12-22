# ==== ŚCIEŻKI Buildroota ====
BR_OUT ?= /home/kamil/fpga/swis/axu2cga_linux/buildroot-2023.02.9/output
HOSTBIN := $(BR_OUT)/host/bin
CROSS_COMPILE ?= $(HOSTBIN)/aarch64-linux-
CC := $(CROSS_COMPILE)gcc

CFLAGS ?= -O2 -Wall -Wextra
LDFLAGS ?=

PROGS := socket_service

all: $(PROGS)

socket_service: socket_service.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

clean:
	rm -f $(PROGS) *.o
