#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>

#define DEV_I2C "/dev/axi_iicdrv"
#define DEV7    0x1E

#define IICDRV_IOC_MAGIC 'i'
struct iicdrv_transaction_rw { uint8_t chip_addr, reg_addr, rw_data; };
#define IICDRV_IOC_READ1  _IOWR(IICDRV_IOC_MAGIC, 0x01, struct iicdrv_transaction_rw)
#define IICDRV_IOC_WRITE1 _IOW (IICDRV_IOC_MAGIC, 0x02, struct iicdrv_transaction_rw)

static int i2c_rd(int fd, uint8_t reg){
    struct iicdrv_transaction_rw t={.chip_addr=DEV7,.reg_addr=reg};
    if (ioctl(fd,IICDRV_IOC_READ1,&t)<0) return -1;
    return t.rw_data;
}
static void i2c_wr(int fd, uint8_t reg, uint8_t val){
    struct iicdrv_transaction_rw t={.chip_addr=DEV7,.reg_addr=reg,.rw_data=val};
    (void)ioctl(fd,IICDRV_IOC_WRITE1,&t);
}
static int rd16_be(int fd, uint8_t reg_hi, int16_t *out){
    int hi=i2c_rd(fd,reg_hi), lo=i2c_rd(fd,reg_hi+1);
    if (hi<0||lo<0) return -1;
    *out=(int16_t)((hi<<8)|lo);
    return 0;
}
static int wait_drdy(int fd, int timeout_ms){
    const int step_us=1000;
    int loops = (timeout_ms*1000)/step_us;
    while(loops--){
        int st=i2c_rd(fd,0x09);
        if (st<0) return -1;
        if (st & 0x01) return 0; // RDY
        usleep(step_us);
    }
    return -1; // timeout
}

int main(void){
    int fd=open(DEV_I2C,O_RDWR);
    if(fd<0){ perror("open i2c"); return 1; }

    int A=i2c_rd(fd,0x0A), B=i2c_rd(fd,0x0B), C=i2c_rd(fd,0x0C);
    printf("[hmc5883l] id = 0x%02X 0x%02X 0x%02X (exp 48 34 33)\n",A,B,C);

    // Config: 8avg,15Hz; gain=1.3G (0x20); continuous (0x00)
    i2c_wr(fd,0x00,0x70);
    i2c_wr(fd,0x01,0x20);
    i2c_wr(fd,0x02,0x00);

    // odrzuć pierwszy pomiar po konfiguracji
    (void)wait_drdy(fd, 20);
    int16_t dummy;
    rd16_be(fd,0x03,&dummy); rd16_be(fd,0x05,&dummy); rd16_be(fd,0x07,&dummy);

    // właściwy odczyt z walidacją
    if (wait_drdy(fd, 50) < 0) { fprintf(stderr,"[hmc5883l] DRDY timeout\n"); goto out; }

    int16_t x=0,z=0,y=0;
    if (rd16_be(fd,0x03,&x) || rd16_be(fd,0x05,&z) || rd16_be(fd,0x07,&y)) {
        fprintf(stderr,"[hmc5883l] read error\n"); goto out;
    }

    // overflow check (-4096)
    if (x==-4096 || y==-4096 || z==-4096) {
        fprintf(stderr,"[hmc5883l] overflow — powtórz odczyt, zbyt silne pole lub chwilowy stan po zmianie gain/mode\n");
        goto out;
    }

    const double uT_per_LSB = 100.0/1090.0;
    double XuT=x*uT_per_LSB, YuT=y*uT_per_LSB, ZuT=z*uT_per_LSB;
    double Bmag = sqrt(XuT*XuT + YuT*YuT + ZuT*ZuT);

    printf("[hmc5883l] raw [LSB]  X=%6d Y=%6d Z=%6d\n", x, y, z);
    printf("[hmc5883l] B   [uT]   X=%7.2f Y=%7.2f Z=%7.2f | |B|=%.2f µT\n",
           XuT, YuT, ZuT, Bmag);

    double heading_deg = atan2((double)y,(double)x)*180.0/3.141592653589793;
    if (heading_deg<0) heading_deg+=360.0;
    printf("[hmc5883l] heading ≈ %.1f° (bez deklinacji/kalibracji)\n", heading_deg);

out:
    close(fd);
    return 0;
}
