// gcc -O2 -Wall -o gpio_irq_counter gpio_irq_counter.c

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <signal.h>

#define GPIO_BASE       0x80020000UL
#define MAP_SIZE        0x10000

// kanały GPIO
#define GPIO_CH1_DATA   0x0
#define GPIO_CH1_TRI    0x4
#define GPIO_CH2_DATA   0x8
#define GPIO_CH2_TRI    0xC

// rejestry interrupt
#define GPIO_GIER       0x11C
#define GPIO_IPISR      0x120
#define GPIO_IPIER      0x124

static volatile int running = 1;
static uint32_t counter = 0;

static inline uint32_t rd(volatile uint8_t *b, uint32_t off)
{
    return *(volatile uint32_t*)(b + off);
}

static inline void wr(volatile uint8_t *b, uint32_t off, uint32_t v)
{
    *(volatile uint32_t*)(b + off) = v;
}

void sig_handler(int sig)
{
    running = 0;
}

int main()
{
    signal(SIGTERM, sig_handler);
    signal(SIGINT,  sig_handler);

    int uiofd = open("/dev/uio0", O_RDWR);
    if (uiofd < 0) { perror("open uio"); return 1; }

    int memfd = open("/dev/mem", O_RDWR | O_SYNC);
    if (memfd < 0) { perror("open mem"); return 1; }

    volatile uint8_t *gpio = mmap(NULL, MAP_SIZE,
                                  PROT_READ | PROT_WRITE,
                                  MAP_SHARED, memfd, GPIO_BASE);
    if (gpio == MAP_FAILED) { perror("mmap"); return 1; }

    // CH1 jako wejścia (4 bity), CH2 jako wyjścia (4 bity)
    wr(gpio, GPIO_CH1_TRI, 0xF);
    wr(gpio, GPIO_CH2_TRI, 0x0);

    // włącz przerwania
    wr(gpio, GPIO_IPISR, 0xFFFFFFFF);     // wyczyść pending
    wr(gpio, GPIO_IPIER, 0x1);            // enable channel 1
    wr(gpio, GPIO_GIER, 0x80000000);      // global enable

    printf("Czekam na przerwania z GPIO (Ctrl+C aby wyjść)...\n");

    while (running) {
        uint32_t irqcount;

        // blokuj aż do IRQ
        ssize_t n = read(uiofd, &irqcount, sizeof(irqcount));
        if (n != sizeof(irqcount)) { perror("read irq"); break; }

        // ACK przerwania w AXI GPIO
        wr(gpio, GPIO_IPISR, 0xFFFFFFFF);

        // zwiększ licznik
        counter++;
        printf("IRQ! counter=%u\n", counter);

        // wyświetl licznik na LEDach (4 bity)
        wr(gpio, GPIO_CH2_DATA, counter & 0xF);

        // re-enable w UIO
        write(uiofd, &irqcount, sizeof(irqcount));
    }

    // wyczyść LEDy
    wr(gpio, GPIO_CH2_DATA, 0x0);

    munmap((void*)gpio, MAP_SIZE);
    close(memfd);
    close(uiofd);
    return 0;
}
