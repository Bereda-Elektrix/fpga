#include <stdio.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <string.h>
#include <errno.h>

#define DEV_NODE "/dev/axi_iicdrv"
#define MPU6050_ADDR  0x68
#define HMC5883L_ADDR 0x1E
/* zgodne z driverem */
#define IICDRV_IOC_MAGIC 'i'
struct iicdrv_transaction_rw {
    uint8_t chip_addr;  /* 7-bit */
    uint8_t reg_addr;
    uint8_t rw_data;    /* out dla READ1 */
};
#define IICDRV_IOC_READ1  _IOWR(IICDRV_IOC_MAGIC, 0x01, struct iicdrv_transaction_rw)
#define IICDRV_IOC_WRITE1 _IOW (IICDRV_IOC_MAGIC, 0x02, struct iicdrv_transaction_rw)

static int read_byte(int fd, uint8_t dev7, uint8_t reg) {
    struct iicdrv_transaction_rw t = { .chip_addr=(uint8_t)(dev7&0x7F), .reg_addr=reg };
    if (ioctl(fd, IICDRV_IOC_READ1, &t) < 0) return -1;
    return t.rw_data;
}

static void write_byte(int fd, uint8_t dev7, uint8_t reg, uint8_t val) {
    struct iicdrv_transaction_rw t = { .chip_addr=(uint8_t)(dev7&0x7F), .reg_addr=reg, .rw_data = val };
    if (ioctl(fd, IICDRV_IOC_WRITE1, &t) < 0) return -1;
}

int main(void) {
    int fd = open(DEV_NODE, O_RDWR);
    if (fd < 0) { perror("open /dev/axi_iicdrv"); return 1; }

    uint8_t v, a, b, c;

    /* MPU6050 @0x68, WHO_AM_I=0x75 (expect ~0x68) */
    if (read1(fd, 0x68, 0x75, &v) == 0)
        printf("MPU6050 WHO_AM_I: 0x%02X (exp ~0x68)\n", v);
    else
        fprintf(stderr, "MPU6050 read fail: %s\n", strerror(errno));

    /* HMC5883L @0x1E, ID A/B/C = 0x48, 0x34, 0x33 ('H','4','3') */
    if (read1(fd, 0x1E, 0x0A, &a) == 0 &&
        read1(fd, 0x1E, 0x0B, &b) == 0 &&
        read1(fd, 0x1E, 0x0C, &c) == 0)
        printf("HMC5883L ID: 0x%02X 0x%02X 0x%02X  (exp 48 34 33)\n", a, b, c);
    else
        fprintf(stderr, "HMC5883L ID read fail: %s\n", strerror(errno));

    close(fd);
    return 0;
}
