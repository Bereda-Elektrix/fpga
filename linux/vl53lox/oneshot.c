// vl53_min.c — minimalny init + pomiar VL53L0X przez /dev/axi_iicdrv (I2C)
#include <stdio.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <string.h>
#include <errno.h>

#define DEV_NODE    "/dev/axi_iicdrv"
#define VL53_ADDR   0x29

// Rejestry VL53L0X
#define REG_SYSRANGE_START         0x00
#define REG_SYSTEM_INTERRUPT_CONFIG 0x0A
#define REG_SYSTEM_INTERRUPT_CLR    0x0B
#define REG_RESULT_INTERRUPT_STAT   0x13
#define REG_RESULT_RANGE_STATUS     0x14   
#define REG_IDENT_MODEL_ID          0xC0


#define IICDRV_IOC_MAGIC 'i'
struct iicdrv_transaction_rw {
    uint8_t chip_addr;  
    uint8_t reg_addr;
    uint8_t rw_data;    
};
#define IICDRV_IOC_READ1  _IOWR(IICDRV_IOC_MAGIC, 0x01, struct iicdrv_transaction_rw)
#define IICDRV_IOC_WRITE1 _IOW (IICDRV_IOC_MAGIC, 0x02, struct iicdrv_transaction_rw)

static int read1(int fd, uint8_t dev7, uint8_t reg, uint8_t *out){
    struct iicdrv_transaction_rw t = { .chip_addr=(uint8_t)(dev7&0x7F), .reg_addr=reg, .rw_data=0 };
    if (ioctl(fd, IICDRV_IOC_READ1, &t) < 0) return -1;
    *out = t.rw_data;
    return 0;
}
static int write1(int fd, uint8_t dev7, uint8_t reg, uint8_t val){
    struct iicdrv_transaction_rw t = { .chip_addr=(uint8_t)(dev7&0x7F), .reg_addr=reg, .rw_data=val };
    return ioctl(fd, IICDRV_IOC_WRITE1, &t);
}

static int vl53_init_min(int fd){
    if (write1(fd, VL53_ADDR, REG_SYSTEM_INTERRUPT_CONFIG, 0x04) < 0) return -1;
    if (write1(fd, VL53_ADDR, REG_SYSTEM_INTERRUPT_CLR, 0x07) < 0) return -1;
    return 0;
}


static int wait_ready(int fd, int timeout_ms){
    for (int t=0; t<timeout_ms; ++t){
        uint8_t isr=0;
        if (read1(fd, VL53_ADDR, REG_RESULT_INTERRUPT_STAT, &isr) < 0) return -1;
        if (isr & 0x07) return 0; // gotowe
        usleep(1000);
    }
    errno = ETIMEDOUT;
    return -1;
}

// One-shot: start -> czekaj -> odczyt -> clear INT
static int vl53_oneshot(int fd, uint16_t *out_mm, int timeout_ms){
    if (write1(fd, VL53_ADDR, REG_SYSTEM_INTERRUPT_CLR, 0x07) < 0) return -1; 
    if (write1(fd, VL53_ADDR, REG_SYSRANGE_START, 0x01) < 0) return -1;      // single shot
    if (wait_ready(fd, timeout_ms) < 0) return -1;

    uint8_t msb=0, lsb=0;
    if (read1(fd, VL53_ADDR, REG_RESULT_RANGE_STATUS + 0x0A, &msb) < 0) return -1; 
    if (read1(fd, VL53_ADDR, REG_RESULT_RANGE_STATUS + 0x0B, &lsb) < 0) return -1; 
    *out_mm = (uint16_t)((msb<<8) | lsb);

    
    if (write1(fd, VL53_ADDR, REG_SYSTEM_INTERRUPT_CLR, 0x07) < 0) return -1;
    return 0;
}

// Tryb ciągły jako awaryjny (często „rusza” nawet gdy one-shot nie)
static int vl53_continuous_once(int fd, uint16_t *out_mm, int timeout_ms){
    if (write1(fd, VL53_ADDR, REG_SYSTEM_INTERRUPT_CLR, 0x07) < 0) return -1;
    if (write1(fd, VL53_ADDR, REG_SYSRANGE_START, 0x02) < 0) return -1; 
    usleep(40000); 
    if (wait_ready(fd, timeout_ms) < 0) return -1;

    uint8_t msb=0, lsb=0;
    if (read1(fd, VL53_ADDR, REG_RESULT_RANGE_STATUS + 0x0A, &msb) < 0) return -1;
    if (read1(fd, VL53_ADDR, REG_RESULT_RANGE_STATUS + 0x0B, &lsb) < 0) return -1;
    *out_mm = (uint16_t)((msb<<8) | lsb);

    
    if (write1(fd, VL53_ADDR, REG_SYSTEM_INTERRUPT_CLR, 0x07) < 0) return -1;
    (void)write1(fd, VL53_ADDR, REG_SYSRANGE_START, 0x00);
    return 0;
}

int main(void){
    int fd = open(DEV_NODE, O_RDWR);
    if (fd < 0){ perror("open " DEV_NODE); return 1; }

    uint8_t model=0;
    if (read1(fd, VL53_ADDR, REG_IDENT_MODEL_ID, &model)==0)
        printf("MODEL_ID=0x%02X (exp 0xEE)\n", model);

    if (vl53_init_min(fd) < 0){
        fprintf(stderr, "vl53_init_min failed: %s\n", strerror(errno));
        close(fd); return 1;
    }

    uint16_t dmm=0;
    if (vl53_oneshot(fd, &dmm, 1000) == 0){
        printf("One-shot: %u mm\n", dmm);
    } else {
        fprintf(stderr, "one-shot timeout (%s), próbuję continuous...\n", strerror(errno));
        if (vl53_continuous_once(fd, &dmm, 1000) == 0){
            printf("Continuous (1 sample): %u mm\n", dmm);
        } else {
            fprintf(stderr, "continuous failed: %s\n", strerror(errno));
        }
    }

    close(fd);
    return 0;
}
