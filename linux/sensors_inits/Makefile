# ==== ŚCIEŻKI Buildroota (dostosuj jeśli zmienisz wersję/katalog) ====
BR_OUT ?= /home/kamil/fpga/swis/axu2cga_linux/buildroot-2023.02.9/output
HOSTBIN := $(BR_OUT)/host/bin
CROSS_COMPILE ?= $(HOSTBIN)/aarch64-linux-
CC := $(CROSS_COMPILE)gcc

# ==== Flagi kompilacji ====
CFLAGS ?= -O2 -Wall -Wextra -lm
LDFLAGS ?=

# ==== Pliki źródłowe initów ====
PROGS := bme280_init mpu6050_init hmc5883l_init

all: $(PROGS)

bme280_init: bme280_init.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

mpu6050_init: mpu6050_init.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

hmc5883l_init: hmc5883l_init.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

clean:
	rm -f $(PROGS) *.o

.PHONY: all clean
