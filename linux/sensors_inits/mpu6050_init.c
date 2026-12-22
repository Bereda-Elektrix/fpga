// gcc -O2 -Wall -o mpu6050_init mpu6050_init.c
#include <stdio.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <signal.h>
#include <stdlib.h>
#include <errno.h>

#define DEV_I2C "/dev/axi_iicdrv"
#define DEV7 0x68

/* UAPI zgodne z driverem */
#define IICDRV_IOC_MAGIC 'i'
struct iicdrv_transaction_rw { uint8_t chip_addr, reg_addr, rw_data; };
#define IICDRV_IOC_READ1  _IOWR(IICDRV_IOC_MAGIC, 0x01, struct iicdrv_transaction_rw)
#define IICDRV_IOC_WRITE1 _IOW (IICDRV_IOC_MAGIC, 0x02, struct iicdrv_transaction_rw)


static int i2c_rd(int fd, uint8_t reg){
    struct iicdrv_transaction_rw t = { .chip_addr = DEV7, .reg_addr = reg };
    if (ioctl(fd, IICDRV_IOC_READ1, &t) < 0) return -1;
    return t.rw_data;
    
}
static void i2c_wr(int fd, uint8_t reg, uint8_t val){
    struct iicdrv_transaction_rw t = { .chip_addr = DEV7, .reg_addr = reg, .rw_data = val };
    ioctl(fd, IICDRV_IOC_WRITE1, &t);
}

int main(void)
{


    int fd = open(DEV_I2C, O_RDWR);
    if (fd < 0) { perror("open i2c"); return 1; }


    uint8_t who = 0;
    who = i2c_rd(fd, 0x75);
    printf("[mpu6050] who_am_i=0x%02X (exp 0x68)\n", who);

    printf("[mpu6050] Initialization\n");
    i2c_wr(fd, 0x6B, 0x01); usleep(100000);  // wake
    i2c_wr(fd, 0x1A, 0x03);                 // DLPF=3
    i2c_wr(fd, 0x1B, 0x08);                 // gyro ±500 dps
    i2c_wr(fd, 0x1C, 0x08);                 // accel ±4 g
    i2c_wr(fd, 0x19, 0x07);                 // fs = 125 Hz
    printf("[mpu6050] Check:who_am_i=0x%02X (exp 0x68)\n", who);
    printf("[mpu6050] Initialized\n");

    // ---- jednorazowy odczyt: ax,ay,az,temp,gx,gy,gz ----
    uint8_t hi, lo;
    int16_t ax, ay, az, gx, gy, gz, tmp;

    hi = i2c_rd(fd, 0x3B);
    lo = i2c_rd(fd, 0x3C);

    ax = (int16_t)((hi << 8) | lo);

    hi = i2c_rd(fd, 0x3D);
    lo = i2c_rd(fd, 0x3E);

    ay = (int16_t)((hi << 8) | lo);

    hi = i2c_rd(fd, 0x3F);
    lo = i2c_rd(fd, 0x40);

    az = (int16_t)((hi << 8) | lo);

    hi = i2c_rd(fd, 0x41);
    lo = i2c_rd(fd, 0x42);

    tmp = (int16_t)((hi << 8) | lo);

    hi = i2c_rd(fd, 0x43);
    lo = i2c_rd(fd, 0x44);

    gx = (int16_t)((hi << 8) | lo);

    hi = i2c_rd(fd, 0x45);
    lo = i2c_rd(fd, 0x46);

    gy = (int16_t)((hi << 8) | lo);

    hi = i2c_rd(fd, 0x47);
    lo = i2c_rd(fd, 0x48);

    gz = (int16_t)((hi << 8) | lo);


    // skale: accel ±4g => 8192 LSB/g; gyro ±500 dps => 65.5 LSB/(°/s)
    double a_s = 1.0/8192.0, g_s = 1.0/65.5;
    double temp_c = ((double)tmp)/340.0 + 36.53;

    printf("[mpu6050] accel[g] = (%.3f, %.3f, %.3f)\n", ax*a_s, ay*a_s, az*a_s);
    printf("[mpu6050] gyro[dps]= (%.2f, %.2f, %.2f)\n", gx*g_s, gy*g_s, gz*g_s);
    printf("[mpu6050] temp[C]  = %.2f\n", temp_c);
    
    close(fd);
    return 0;
}
