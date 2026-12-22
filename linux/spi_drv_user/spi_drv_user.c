#include <stdio.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <string.h>

#define DEV_NODE "/dev/axi_spidrv"

/* Zgodne z Twoim sterownikiem */
#define SPIDRV_IOC_MAGIC 'i'
struct spidrv_transaction_rw {
    uint8_t reg_addr;   // dla SPI: bit7=1 oznacza READ
    uint8_t rw_data;    // in: byte do wysłania po adresie; out: odczytany byte
};
#define SPIDRV_IOC_RW_TRANSFER _IOWR(SPIDRV_IOC_MAGIC, 0x01, struct spidrv_transaction_rw)

int main(void) {
    int fd = open(DEV_NODE, O_RDWR);
    if (fd < 0) { perror("open /dev/axi_spidrv"); return 1; }

    struct spidrv_transaction_rw tr = {
        .reg_addr = (uint8_t)(0xD0 | 0x80),  // BME280 ID z bitem READ
        .rw_data  = 0x00                     // dummy byte do clockowania
    };

    if (ioctl(fd, SPIDRV_IOC_RW_TRANSFER, &tr) < 0) {
        fprintf(stderr, "ioctl RW_TRANSFER failed: %s\n", strerror(errno));
        close(fd);
        return 2;
    }

    printf("BME ID = 0x%02X  %s\n",
           tr.rw_data,
           (tr.rw_data == 0x60 ? "(BME280 OK)" :
            tr.rw_data == 0x58 ? "(BMP280)" : "(?)"));

    close(fd);
    return 0;
}
