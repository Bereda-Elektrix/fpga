#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <signal.h>


#define GPIO_BASE   0x80020000UL
#define MAP_SIZE    0x10000

#define GPIO_CH1_DATA  0x0    // kanał 1 data
#define GPIO_CH1_TRI   0x4    // kanał 1 tri-state
#define GPIO_CH2_DATA  0x8    // kanał 2 data
#define GPIO_CH2_TRI   0xC    // kanał 2 tri-state
static volatile int running = 1;
static inline uint32_t  rd(volatile uint8_t *b, uint32_t off)
{
    return *(volatile uint32_t*)(b+off); 
}

static inline void wr(volatile uint8_t *b, uint32_t off, uint32_t v)
{ 
    *(volatile uint32_t*)(b+off)=v;
}

void sigterm_handler(int sig)
{
    running = 0;
}

int main()
{
    signal(SIGTERM, sigterm_handler);
    pid_t pid = fork();
    if (pid < 0){
        perror("fork");
        return 1;
    } 

    if (pid > 0) {
        printf("GPIO daemon running, PID=%d\n", pid);
        return 0;
    }
    umask(0);
    setsid();


    int fd = open("/dev/mem", O_RDWR | O_SYNC);
    if(fd<0){
        perror("open");
        exit(1);
    }

    volatile uint8_t *gpio= mmap(NULL, MAP_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, GPIO_BASE);
    if(gpio == MAP_FAILED)
    {
        perror("mmap");
        close(fd);
        exit(1);
    }

    wr(gpio,GPIO_CH1_TRI,0x0000000F);
    wr(gpio,GPIO_CH2_TRI,0x00000000);
    while(running)
    {
        uint32_t buttons = rd(gpio,GPIO_CH1_DATA);
        wr(gpio,GPIO_CH2_DATA,buttons);
        usleep(20000);
    }

    wr(gpio, GPIO_CH2_DATA, 0xF); // zgaś LEDy


    munmap((void*)gpio, MAP_SIZE);
    close(fd);

    return 0;
}
