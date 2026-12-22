// server_sensors.c — MPU6050 (I2C) + BME280 (SPI) + VL53L0X (I2C) + TCP JSON (port 5000)
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <signal.h>
#include <arpa/inet.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <netinet/in.h>

// ===== Urządzenia / adresy =====
#define DEV_SPI      "/dev/axi_spidrv"
#define DEV_I2C      "/dev/axi_iicdrv"
#define MPU_ID_DEV7  0x68
#define VL53_DEV7    0x29
#define TCP_PORT     5000

// ===== I2C driver ioctl =====
#define IICDRV_IOC_MAGIC 'i'
struct iicdrv_transaction_rw { uint8_t chip_addr, reg_addr, rw_data; };
#define IICDRV_IOC_READ1  _IOWR(IICDRV_IOC_MAGIC, 0x01, struct iicdrv_transaction_rw)
#define IICDRV_IOC_WRITE1 _IOW (IICDRV_IOC_MAGIC, 0x02, struct iicdrv_transaction_rw)

// ===== SPI driver ioctl =====
#define SPIDRV_IOC_MAGIC 'i'
struct spidrv_transaction_rw { uint8_t reg_addr; uint8_t rw_data; };
#define SPIDRV_IOC_RW_TRANSFER _IOWR(SPIDRV_IOC_MAGIC, 0x01, struct spidrv_transaction_rw)

// ===== Globalne FD i log =====
static int fd_i2c    = -1;
static int fd_spi    = -1;
static int server_fd = -1;

static double t0 = 0.0;
static void logmsg(const char *msg){
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    double now = ts.tv_sec + ts.tv_nsec/1e9;
    if (!t0) t0 = now;
    printf("[%.3f] %s\n", now - t0, msg);
}

// ===== Clean-up =====
static void cleanup(int sig){
    (void)sig;
    if (server_fd >= 0) close(server_fd);
    if (fd_i2c    >= 0) close(fd_i2c);
    if (fd_spi    >= 0) close(fd_spi);
    logmsg("server exit");
    exit(0);
}

// ===== I2C helpers =====
static int i2c_rd(int fd, uint8_t dev7, uint8_t reg){
    struct iicdrv_transaction_rw t = { .chip_addr=dev7, .reg_addr=reg, .rw_data=0 };
    if (ioctl(fd, IICDRV_IOC_READ1, &t) < 0) return -1;
    return t.rw_data;
}
static int i2c_wr(int fd, uint8_t dev7, uint8_t reg, uint8_t val){
    struct iicdrv_transaction_rw t = { .chip_addr=dev7, .reg_addr=reg, .rw_data=val };
    return ioctl(fd, IICDRV_IOC_WRITE1, &t);
}

// ===== SPI helpers =====
static int spi_rw(int fd, uint8_t reg, uint8_t *val, int is_read){
    struct spidrv_transaction_rw tr = {
        .reg_addr = (uint8_t)(is_read ? (reg|0x80) : (reg&0x7F)),
        .rw_data  = is_read ? 0x00 : *val
    };
    if (ioctl(fd, SPIDRV_IOC_RW_TRANSFER, &tr) < 0) return -1;
    if (is_read) *val = tr.rw_data;
    return 0;
}
static int read_block(int fd, uint8_t reg, uint8_t *buf, int len){
    for(int i=0;i<len;i++) if (spi_rw(fd, reg+i, &buf[i], 1) < 0) return -1;
    return 0;
}

// ===== MPU6050 (tylko accel) =====
static void mpu6050_read_accel(int fd, double *ax_g, double *ay_g, double *az_g){
    uint8_t hi, lo; int16_t ax, ay, az;
    hi = i2c_rd(fd, MPU_ID_DEV7, 0x3B); lo = i2c_rd(fd, MPU_ID_DEV7, 0x3C); ax = (int16_t)((hi<<8)|lo);
    hi = i2c_rd(fd, MPU_ID_DEV7, 0x3D); lo = i2c_rd(fd, MPU_ID_DEV7, 0x3E); ay = (int16_t)((hi<<8)|lo);
    hi = i2c_rd(fd, MPU_ID_DEV7, 0x3F); lo = i2c_rd(fd, MPU_ID_DEV7, 0x40); az = (int16_t)((hi<<8)|lo);
    const double a_s = 1.0/8192.0; // ±4g
    *ax_g = ax*a_s; *ay_g = ay*a_s; *az_g = az*a_s;
}

// ===== BME280 (T/P/H) =====
static void bme280_read(int fd, float *T, float *P, float *H){
    static int init=0;
    static uint16_t dig_T1, dig_P1;
    static int16_t  dig_T2, dig_T3, dig_P2, dig_P3, dig_P4, dig_P5, dig_P6, dig_P7, dig_P8, dig_P9;
    static uint8_t  dig_H1, dig_H3;
    static int16_t  dig_H2, dig_H4, dig_H5;
    static int8_t   dig_H6;

    if (!init){
        uint8_t calib[26], calibH[7];
        read_block(fd, 0x88, calib, 26);
        read_block(fd, 0xE1, calibH, 7);

        dig_T1=(uint16_t)((calib[1]<<8)|calib[0]);
        dig_T2=(int16_t) ((calib[3]<<8)|calib[2]);
        dig_T3=(int16_t) ((calib[5]<<8)|calib[4]);

        dig_P1=(uint16_t)((calib[7]<<8)|calib[6]);
        dig_P2=(int16_t) ((calib[9]<<8)|calib[8]);
        dig_P3=(int16_t) ((calib[11]<<8)|calib[10]);
        dig_P4=(int16_t) ((calib[13]<<8)|calib[12]);
        dig_P5=(int16_t) ((calib[15]<<8)|calib[14]);
        dig_P6=(int16_t) ((calib[17]<<8)|calib[16]);
        dig_P7=(int16_t) ((calib[19]<<8)|calib[18]);
        dig_P8=(int16_t) ((calib[21]<<8)|calib[20]);
        dig_P9=(int16_t) ((calib[23]<<8)|calib[22]);

        dig_H1 = calib[25];
        dig_H2 = (int16_t)((calibH[1]<<8)|calibH[0]);
        dig_H3 = calibH[2];
        dig_H4 = (int16_t)((calibH[3]<<4) | (calibH[4] & 0x0F));
        dig_H5 = (int16_t)((calibH[5]<<4) | (calibH[4] >> 4));
        dig_H6 = (int8_t)calibH[6];

        uint8_t v=0x01; spi_rw(fd,0xF2,&v,0);   // hum oversampling x1
        v=0x27;             spi_rw(fd,0xF4,&v,0);   // temp/press x1, normal mode
        v=0x90;             spi_rw(fd,0xF5,&v,0);   // tstandby ~500 ms, filter=4
        usleep(20000);
        init=1;
    }

    uint8_t d[8];
    read_block(fd, 0xF7, d, 8);
    int32_t adc_P = (int32_t)((d[0]<<12)|(d[1]<<4)|(d[2]>>4));
    int32_t adc_T = (int32_t)((d[3]<<12)|(d[4]<<4)|(d[5]>>4));
    int32_t adc_H = (int32_t)((d[6]<<8)|d[7]);

    // Temperatura
    int32_t var1 = ((((adc_T>>3) - ((int32_t)dig_T1<<1))) * (int32_t)dig_T2) >> 11;
    int32_t var2 = (((((adc_T>>4) - (int32_t)dig_T1) * ((adc_T>>4) - (int32_t)dig_T1)) >> 12) * (int32_t)dig_T3) >> 14;
    int32_t t_fine = var1 + var2;
    *T = (float)(((t_fine * 5) + 128) >> 8) / 100.0f;

    // Ciśnienie
    int64_t var1p = (int64_t)t_fine - 128000;
    int64_t var2p = var1p*var1p*(int64_t)dig_P6;
    var2p += ((var1p*(int64_t)dig_P5)<<17);
    var2p += ((int64_t)dig_P4<<35);
    var1p  = ((var1p*var1p*(int64_t)dig_P3)>>8) + ((var1p*(int64_t)dig_P2)<<12);
    var1p  = (((((int64_t)1)<<47)+var1p)*((int64_t)dig_P1))>>33;

    int64_t p = 0;
    if (var1p){
        p = 1048576 - adc_P;
        p = (((p<<31) - var2p) * 3125) / var1p;
        var1p = (((int64_t)dig_P9) * (p>>13) * (p>>13)) >> 25;
        var2p = (((int64_t)dig_P8) * p) >> 19;
        p = ((p + var1p + var2p) >> 8) + (((int64_t)dig_P7) << 4);
    }
    *P = (float)p / 25600.0f; // hPa

    // Wilgotność (zgodnie z datasheet; poprawne nawiasy)
    int32_t v_x1 = t_fine - 76800;
    v_x1 = (((((adc_H << 14)
               - (((int32_t)dig_H4) << 20)
               - (((int32_t)dig_H5) * v_x1))
              + (int32_t)16384) >> 15)
            * (((((((v_x1 * ((int32_t)dig_H6)) >> 10)
                   * (((v_x1 * ((int32_t)dig_H3)) >> 11) + (int32_t)32768)) >> 10)
                 + (int32_t)2097152) * (int32_t)dig_H2 + 8192) >> 14));
    v_x1 = v_x1 - (((((v_x1 >> 15) * (v_x1 >> 15)) >> 7) * (int32_t)dig_H1) >> 4);
    if (v_x1 < 0) v_x1 = 0;
    if (v_x1 > 419430400) v_x1 = 419430400;
    *H = ((float)(v_x1 >> 12)) / 1024.0f; // %RH
}

// ===== VL53L0X (init + one-shot) =====
#define REG_SYSRANGE_START          0x00
#define REG_SYSTEM_INTERRUPT_CONFIG 0x0A
#define REG_SYSTEM_INTERRUPT_CLR    0x0B
#define REG_RESULT_INTERRUPT_STAT   0x13
#define REG_RESULT_RANGE_STATUS     0x14 // distance @ 0x1E/0x1F
#define REG_IDENT_MODEL_ID          0xC0

static int vl53_init_min(int fd){
    if (i2c_wr(fd, VL53_DEV7, REG_SYSTEM_INTERRUPT_CONFIG, 0x04) < 0) return -1; // range only
    if (i2c_wr(fd, VL53_DEV7, REG_SYSTEM_INTERRUPT_CLR,    0x07) < 0) return -1; // clear pending
    return 0;
}
static int vl53_wait_ready(int fd, int timeout_ms){
    for(int t=0;t<timeout_ms;++t){
        int s = i2c_rd(fd, VL53_DEV7, REG_RESULT_INTERRUPT_STAT);
        if (s < 0) return -1;
        if (s & 0x07) return 0;
        usleep(1000);
    }
    errno = ETIMEDOUT; return -1;
}
static int vl53_oneshot_mm(int fd, uint16_t *out_mm, int timeout_ms){
    if (i2c_wr(fd, VL53_DEV7, REG_SYSTEM_INTERRUPT_CLR, 0x07) < 0) return -1;
    if (i2c_wr(fd, VL53_DEV7, REG_SYSRANGE_START,       0x01) < 0) return -1;
    if (vl53_wait_ready(fd, timeout_ms) < 0) return -1;
    int msb = i2c_rd(fd, VL53_DEV7, REG_RESULT_RANGE_STATUS+0x0A);
    int lsb = i2c_rd(fd, VL53_DEV7, REG_RESULT_RANGE_STATUS+0x0B);
    if (msb < 0 || lsb < 0) return -1;
    *out_mm = (uint16_t)((msb<<8)|lsb);
    if (i2c_wr(fd, VL53_DEV7, REG_SYSTEM_INTERRUPT_CLR, 0x07) < 0) return -1;
    return 0;
}

// ===== MAIN =====
int main(){
    signal(SIGINT, cleanup);

    // Open devs
    fd_i2c = open(DEV_I2C, O_RDWR);
    if (fd_i2c < 0){ perror("open i2c"); return 1; }
    fd_spi = open(DEV_SPI, O_RDWR);
    if (fd_spi < 0){ perror("open spi"); return 1; }

    // MPU init
    int who = i2c_rd(fd_i2c, MPU_ID_DEV7, 0x75);
    char msg[128];
    snprintf(msg,sizeof(msg), "[mpu6050] who_am_i=0x%02X (exp 0x68/0x69)", (who<0?0xFF:who)); logmsg(msg);
    i2c_wr(fd_i2c, MPU_ID_DEV7, 0x6B, 0x01); usleep(100000); // wake
    i2c_wr(fd_i2c, MPU_ID_DEV7, 0x1A, 0x03); // DLPF
    i2c_wr(fd_i2c, MPU_ID_DEV7, 0x1B, 0x08); // gyro ±500
    i2c_wr(fd_i2c, MPU_ID_DEV7, 0x1C, 0x08); // accel ±4g
    i2c_wr(fd_i2c, MPU_ID_DEV7, 0x19, 0x07); // SMPLRT_DIV
    logmsg("[mpu6050] initialized");

    // BME reset + chip id
    uint8_t v=0xB6; spi_rw(fd_spi,0xE0,&v,0); usleep(3000);
    spi_rw(fd_spi,0xD0,&v,1);
    snprintf(msg,sizeof(msg), "[bme280] chip_id=0x%02X (exp 0x60)", v); logmsg(msg);

    // VL53
    int mid = i2c_rd(fd_i2c, VL53_DEV7, REG_IDENT_MODEL_ID);
    snprintf(msg,sizeof(msg), "[vl53l0x] model_id=0x%02X (exp 0xEE)", (mid<0?0xFF:mid)); logmsg(msg);
    if (vl53_init_min(fd_i2c) < 0) perror("vl53 init");

    // TCP server
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0){ perror("socket"); cleanup(0); }
    int yes=1; setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    struct sockaddr_in addr; memset(&addr,0,sizeof(addr));
    addr.sin_family = AF_INET; addr.sin_port = htons(TCP_PORT); addr.sin_addr.s_addr = INADDR_ANY;
    if (bind(server_fd, (struct sockaddr*)&addr, sizeof(addr)) < 0){ perror("bind"); cleanup(0); }
    if (listen(server_fd, 5) < 0){ perror("listen"); cleanup(0); }
    logmsg("[server] listening on port 5000...");

    for(;;){
        int cfd = accept(server_fd, NULL, NULL);
        if (cfd < 0) continue;

        for(;;){
            char buf[1024];
            int n = read(cfd, buf, sizeof(buf)-1);
            if (n <= 0) break;
            buf[n]=0;

            if (!strncmp(buf,"GET",3)){
                logmsg("GET");

                // MPU
                double ax,ay,az; mpu6050_read_accel(fd_i2c, &ax,&ay,&az);

                // BME
                float t,p,h; bme280_read(fd_spi, &t,&p,&h);

                // VL53 – surowy pomiar (bez progów/median)
                uint16_t dmm = 0; int have = (vl53_oneshot_mm(fd_i2c, &dmm, 1000) == 0);

                char dist_mm_str[16], dist_cm_str[16];
                if (have){
                    snprintf(dist_mm_str, sizeof(dist_mm_str), "%u", dmm);
                    snprintf(dist_cm_str, sizeof(dist_cm_str), "%.1f", dmm/10.0f);
                }else{
                    strcpy(dist_mm_str, "null");
                    strcpy(dist_cm_str, "null");
                }

                // JSON
                char out[256];
                snprintf(out,sizeof(out),
                    "{\"ax_g\":%.3f,\"ay_g\":%.3f,\"az_g\":%.3f,"
                    "\"temp_c\":%.2f,\"press_hpa\":%.2f,\"hum\":%.2f,"
                    "\"dist_mm\":%s,\"dist_cm\":%s}\n",
                    ax,ay,az, t,p,h, dist_mm_str, dist_cm_str);

                (void)write(cfd, out, strlen(out));
            }
        }
        close(cfd);
    }
    return 0;
}

