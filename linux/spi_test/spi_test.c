#include <stdio.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>

#define QSPI_BASE   0x80040000UL
#define MAP_SIZE    0x1000

// Offsets (PG153)
#define SRR     0x40
#define SPICR   0x60
#define SPISR   0x64
#define DTR     0x68
#define DRR     0x6C
#define SPISSR  0x70

// SPICR bits
#define CR_MTI      (1<<8)
#define CR_MSS_EN   (1<<7)
#define CR_RXRST    (1<<6)
#define CR_TXRST    (1<<5)
#define CR_CPHA     (1<<4)
#define CR_CPOL     (1<<3)
#define CR_MASTER   (1<<2)
#define CR_SPE      (1<<1)

// SPISR bits
#define SR_RX_EMPTY (1<<0)
#define SR_TX_EMPTY (1<<2)

static inline uint32_t rd(volatile uint8_t *b, uint32_t off) {
    return *(volatile uint32_t*)(b+off);
}
static inline void wr(volatile uint8_t *b, uint32_t off, uint32_t v) {
    *(volatile uint32_t*)(b+off) = v;
}

uint8_t bme280_transfer(volatile uint8_t *instance_ptr,uint8_t addr, uint8_t data)
{
    while(~rd(instance_ptr, SPISR) & SR_TX_EMPTY);
    wr(instance_ptr, SPISSR, ~0u & ~(1<<0));
    wr(instance_ptr, DTR, addr);
    while(rd(instance_ptr, SPISR) & SR_RX_EMPTY);
    rd(instance_ptr, DRR);

    while(~rd(instance_ptr, SPISR) & SR_TX_EMPTY);
    wr(instance_ptr, DTR, data);
    while(rd(instance_ptr, SPISR) & SR_RX_EMPTY);
    uint8_t result = rd(instance_ptr, DRR);
    wr(instance_ptr, SPISSR, ~0u);
    
    return result;
}

int main() {
    int fd = open("/dev/mem", O_RDWR | O_SYNC);
    if(fd < 0) { perror("open"); return 1; }

    volatile uint8_t *bme280_ptr = mmap(NULL, MAP_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, QSPI_BASE);
    if(bme280_ptr == MAP_FAILED) { perror("mmap"); return 1; }

    // Soft reset
    wr(bme280_ptr, SRR, 0x0A);

    // Setup: master, mode0, enable manual SS
    wr(bme280_ptr, SPICR, CR_TXRST | CR_RXRST);
    wr(bme280_ptr, SPICR, CR_MASTER | CR_SPE | CR_MSS_EN);

    uint8_t chip_id = bme280_transfer((void*)bme280_ptr,0xD0,0x00); // ID READ;

    printf("bme280 CHIP_ID = 0x%02X (expect 0x60)\n", chip_id);

    munmap((void*)bme280_ptr, MAP_SIZE);
    close(fd);
    return 0;
}
