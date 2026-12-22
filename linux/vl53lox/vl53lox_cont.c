// vl53l0x_cont.c — ciągłe pomiary VL53L0X przez /dev/axi_iicdrv
#include <stdio.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <string.h>
#include <errno.h>
#include <signal.h>

#define DEV_NODE  "/dev/axi_iicdrv"
#define VL53_ADDR 0x29

#define REG_SYSRANGE_START         0x00
#define REG_SYSTEM_INTERRUPT_CONFIG 0x0A
#define REG_SYSTEM_INTERRUPT_CLR    0x0B
#define REG_RESULT_INTERRUPT_STAT   0x13
#define REG_RESULT_RANGE_STATUS     0x14   // distance MSB/LSB pod 0x1E/0x1F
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
    struct iicdrv_transaction_rw t = { .chip_addr=(dev7 & 0x7F), .reg_addr=reg };
    if (ioctl(fd, IICDRV_IOC_READ1, &t) < 0) return -1;
    *out = t.rw_data;
    return 0;
}
static int write1(int fd, uint8_t dev7, uint8_t reg, uint8_t val){
    struct iicdrv_transaction_rw t = { .chip_addr=(dev7 & 0x7F), .reg_addr=reg, .rw_data=val };
    return ioctl(fd, IICDRV_IOC_WRITE1, &t);
}

static volatile int stop = 0;
static void sigint_handler(int s){ (void)s; stop=1; }

// proste init
static int vl53_init(int fd){
    if (write1(fd, VL53_ADDR, REG_SYSTEM_INTERRUPT_CONFIG, 0x04) < 0) return -1;
    if (write1(fd, VL53_ADDR, REG_SYSTEM_INTERRUPT_CLR, 0x07) < 0) return -1;
    return 0;
}

int main(void){
    signal(SIGINT, sigint_handler);

    int fd = open(DEV_NODE, O_RDWR);
    if (fd<0){ perror("open " DEV_NODE); return 1; }

    uint8_t model=0;
    if (read1(fd, VL53_ADDR, REG_IDENT_MODEL_ID, &model)==0)
        printf("MODEL_ID=0x%02X (exp 0xEE)\n", model);

    if (vl53_init(fd) < 0){
        fprintf(stderr, "vl53_init failed: %s\n", strerror(errno));
        close(fd); return 1;
    }

    // start continuous mode
    if (write1(fd, VL53_ADDR, REG_SYSRANGE_START, 0x02) < 0){
        perror("start continuous"); close(fd); return 1;
    }

    printf("Ciągłe pomiary (Ctrl+C aby przerwać):\n");
    while(!stop){
        uint8_t isr=0;
        if (read1(fd, VL53_ADDR, REG_RESULT_INTERRUPT_STAT, &isr)==0 && (isr & 0x07)){
            uint8_t msb=0, lsb=0;
            read1(fd, VL53_ADDR, REG_RESULT_RANGE_STATUS + 0x0A, &msb); // 0x1E
            read1(fd, VL53_ADDR, REG_RESULT_RANGE_STATUS + 0x0B, &lsb); // 0x1F
            uint16_t dist = (msb<<8) | lsb;
            printf("%.1f cm\n", dist / 10.0f);

            fflush(stdout);
            write1(fd, VL53_ADDR, REG_SYSTEM_INTERRUPT_CLR, 0x07); // clear INT
        }
        usleep(50000); // ~20Hz
    }

    // stop continuous
    write1(fd, VL53_ADDR, REG_SYSRANGE_START, 0x00);
    close(fd);
    return 0;
}
