#include <stdio.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>

#define IIC_BASE   0x80030000UL
#define MAP_SIZE   0x1000

// Offsets
#define SOFTR   0x040
#define CR      0x100
#define SR      0x106
#define TX_FIFO 0x108
#define RX_FIFO 0x10C

// CR bits
#define CR_EN       (1<<0)
#define CR_TXRST    (1<<1)

// SR bits
#define SR_RX_EMPTY (1<<6)
#define SR_BB       (1<<2)

// TX_FIFO control bits
#define TXF_START   (1<<8)
#define TXF_STOP    (1<<9)

static inline uint32_t rd(volatile uint8_t *b, uint32_t off){ return *(volatile uint32_t*)(b+off); }
static inline void wr(volatile uint8_t *b, uint32_t off, uint32_t v){ *(volatile uint32_t*)(b+off)=v; }

static void iic_init(volatile uint8_t *iic){
    wr(iic, SOFTR, 0xA);                  // soft reset
    wr(iic, CR, CR_EN | CR_TXRST);        // reset TX FIFO
    wr(iic, CR, CR_EN);                   // enable
    while(rd(iic, SR) & SR_BB);           // czekaj na wolną magistralę
}

uint8_t i2c_read_reg(volatile uint8_t *iic, uint8_t dev7, uint8_t reg){
    // START + SLA(W)
    wr(iic, TX_FIFO, TXF_START | ((dev7<<1) | 0));
    wr(iic, TX_FIFO, reg);
    // Repeated START + SLA(R)
    wr(iic, TX_FIFO, TXF_START | ((dev7<<1) | 1));
    // STOP + liczba bajtów do odbioru
    wr(iic, TX_FIFO, TXF_STOP | 1);
    // Czekaj na bajt w RX_FIFO
    while((rd(iic, SR) & SR_RX_EMPTY));
    uint8_t readbyte = rd(iic, RX_FIFO) & 0xFF;
    while(rd(iic, SR) & SR_BB); 
    return readbyte;
    usleep(1000);
}

void i2c_write_reg(volatile uint8_t *iic, uint8_t dev7, uint8_t reg, uint8_t data)
{
    wr(iic, TX_FIFO, TXF_START | ((dev7<<1) | 0));
    wr(iic, TX_FIFO, reg);
    // Repeated START + SLA(R)
    wr(iic, TX_FIFO, TXF_STOP| data);

    while(rd(iic, SR) & SR_BB); 
    usleep(1000);
}

int main(){
    int fd = open("/dev/mem", O_RDWR|O_SYNC);
    if(fd<0){ perror("open"); return 1; }
    volatile uint8_t *iic = mmap(NULL, MAP_SIZE, PROT_READ|PROT_WRITE, MAP_SHARED, fd, IIC_BASE);
    if(iic==MAP_FAILED){ perror("mmap"); return 1; }
    
    iic_init(iic);

    uint8_t mpu_id = i2c_read_reg(iic, 0x68, 0x75);
    printf("MPU6050 WHO_AM_I = 0x%02X (expect 0x68)\n", mpu_id);


    uint8_t idA = i2c_read_reg(iic, 0x1E, 0x0A);
    uint8_t idB = i2c_read_reg(iic, 0x1E, 0x0B);
    uint8_t idC = i2c_read_reg(iic, 0x1E, 0x0C);
    printf("HMC5883L ID: %c %c %c (hex: %02X %02X %02X)\n",
           idA, idB, idC, idA, idB, idC);
    

    printf("Write/Read Test\n");


    
    // Power management: wake
    i2c_write_reg(iic, 0x68, 0x6B, 0x00);
    printf("REG 0x6B (PWR_MGMT_1): wrote 0x00, read 0x%02X\n",
        i2c_read_reg(iic, 0x68, 0x6B));

    // DLPF config
    i2c_write_reg(iic, 0x68, 0x1A, 0x03);
    printf("REG 0x1A (CONFIG): wrote 0x03, read 0x%02X\n",
        i2c_read_reg(iic, 0x68, 0x1A));

    // Gyro config ±500 dps
    i2c_write_reg(iic, 0x68, 0x1B, 0x08);
    printf("REG 0x1B (GYRO_CONFIG): wrote 0x08, read 0x%02X\n",
        i2c_read_reg(iic, 0x68, 0x1B));

    // Accel config ±4g
    i2c_write_reg(iic, 0x68, 0x1C, 0x08);
    printf("REG 0x1C (ACCEL_CONFIG): wrote 0x08, read 0x%02X\n",
        i2c_read_reg(iic, 0x68, 0x1C));

    // Sample Rate Divider
    i2c_write_reg(iic, 0x68, 0x19, 0x07);
    printf("REG 0x19 (SMPLRT_DIV): wrote 0x07, read 0x%02X\n",
        i2c_read_reg(iic, 0x68, 0x19));


    munmap((void*)iic, MAP_SIZE);
    close(fd);
    return 0;
}
