# nazwa Twojego pliku C (zmień, jeśli inna):
obj-m += fir_simple_drv.o

# ŚCIEŻKA do drzewa kernela z Buildroota:
KDIR ?= /home/kamil/fpga/swis/axu2cga_linux/buildroot-2023.02.9/output/build/linux-custom

# Prefiks toolchaina Buildroot (masz już aarch64-linux-gcc w output/host/bin)
CROSS_COMPILE ?= /home/kamil/fpga/swis/axu2cga_linux/buildroot-2023.02.9/output/host/bin/aarch64-linux-
ARCH := arm64

PWD  := $(shell pwd)

all:
	$(MAKE) -C $(KDIR) M=$(PWD) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) clean
