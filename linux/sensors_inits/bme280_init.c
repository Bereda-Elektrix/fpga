// gcc -O2 -Wall -o bme280_min bme280_min.c
#include <stdio.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>

#define DEV_SPI "/dev/axi_spidrv"
#define SPIDRV_IOC_MAGIC 'i'
struct spidrv_transaction_rw { uint8_t reg_addr; uint8_t rw_data; };
#define SPIDRV_IOC_RW_TRANSFER _IOWR(SPIDRV_IOC_MAGIC, 0x01, struct spidrv_transaction_rw)

static int spi_rw(int fd, uint8_t reg, uint8_t *val, int is_read){
    struct spidrv_transaction_rw tr = {
        .reg_addr = (uint8_t)(is_read ? (reg|0x80):(reg&0x7F)),
        .rw_data  = is_read ? 0x00 : *val
    };
    if (ioctl(fd, SPIDRV_IOC_RW_TRANSFER,&tr)<0) return -1;
    if(is_read) *val = tr.rw_data;
    return 0;
}
static int read_block(int fd,uint8_t reg,uint8_t*buf,int len){
    for(int i=0;i<len;i++) if(spi_rw(fd,reg+i,&buf[i],1)<0) return -1;
    return 0;
}

int main(void){
    int fd=open(DEV_SPI,O_RDWR);
    if(fd<0){perror("spi");return 1;}

    // reset + chip ID
    uint8_t v=0xB6; spi_rw(fd,0xE0,&v,0); usleep(3000);
    spi_rw(fd,0xD0,&v,1);
    printf("chip_id=0x%02X (exp 0x60)\n",v);

    // --- read calibration ---
    uint8_t calib[26], calibH[7];
    read_block(fd,0x88,calib,26);
    read_block(fd,0xE1,calibH,7);

    // Temperature calib
    uint16_t dig_T1 = (uint16_t)(calib[1]<<8 | calib[0]);
    int16_t  dig_T2 = (int16_t)(calib[3]<<8 | calib[2]);
    int16_t  dig_T3 = (int16_t)(calib[5]<<8 | calib[4]);

    // Pressure calib
    uint16_t dig_P1 = (uint16_t)(calib[7]<<8 | calib[6]);
    int16_t  dig_P2 = (int16_t)(calib[9]<<8 | calib[8]);
    int16_t  dig_P3 = (int16_t)(calib[11]<<8 | calib[10]);
    int16_t  dig_P4 = (int16_t)(calib[13]<<8 | calib[12]);
    int16_t  dig_P5 = (int16_t)(calib[15]<<8 | calib[14]);
    int16_t  dig_P6 = (int16_t)(calib[17]<<8 | calib[16]);
    int16_t  dig_P7 = (int16_t)(calib[19]<<8 | calib[18]);
    int16_t  dig_P8 = (int16_t)(calib[21]<<8 | calib[20]);
    int16_t  dig_P9 = (int16_t)(calib[23]<<8 | calib[22]);

    // Humidity calib
    uint8_t  dig_H1 = calib[25];
    int16_t  dig_H2 = (int16_t)(calibH[1]<<8 | calibH[0]);
    uint8_t  dig_H3 = calibH[2];
    int16_t  dig_H4 = (int16_t)((calibH[3]<<4) | (calibH[4]&0x0F));
    int16_t  dig_H5 = (int16_t)((calibH[5]<<4) | (calibH[4]>>4));
    int8_t   dig_H6 = (int8_t)calibH[6];

    // --- configure ---
    v=0x01; spi_rw(fd,0xF2,&v,0); // humidity oversampling x1
    v=0x27; spi_rw(fd,0xF4,&v,0); // temp+press oversampling x1, normal mode
    v=0x90; spi_rw(fd,0xF5,&v,0); // 500ms standby, filter=4
    usleep(20000);

    // --- read raw measurement ---
    uint8_t data[8];
    read_block(fd,0xF7,data,8);
    int32_t adc_P = (data[0]<<12)|(data[1]<<4)|(data[2]>>4);
    int32_t adc_T = (data[3]<<12)|(data[4]<<4)|(data[5]>>4);
    int32_t adc_H = (data[6]<<8)|data[7];
    printf("raw T=%d P=%d H=%d\n",adc_T,adc_P,adc_H);

    // --- compensation (Bosch datasheet formulas) ---
    int32_t var1, var2, t_fine;
    var1 = ((((adc_T>>3) - ((int32_t)dig_T1<<1))) * (int32_t)dig_T2) >> 11;
    var2 = (((((adc_T>>4) - (int32_t)dig_T1) * ((adc_T>>4) - (int32_t)dig_T1)) >> 12) * (int32_t)dig_T3) >> 14;
    t_fine = var1 + var2;
    float T = (t_fine*5 + 128) >> 8;

    int64_t var1p, var2p, p;
    var1p = ((int64_t)t_fine) - 128000;
    var2p = var1p*var1p*(int64_t)dig_P6;
    var2p = var2p + ((var1p*(int64_t)dig_P5)<<17);
    var2p = var2p + (((int64_t)dig_P4)<<35);
    var1p = ((var1p*var1p*(int64_t)dig_P3)>>8) + ((var1p*(int64_t)dig_P2)<<12);
    var1p = (((((int64_t)1)<<47)+var1p))*((int64_t)dig_P1)>>33;
    if (var1p==0) p=0;
    else {
        p = 1048576 - adc_P;
        p = (((p<<31)-var2p)*3125)/var1p;
        var1p = (((int64_t)dig_P9)* (p>>13)* (p>>13)) >> 25;
        var2p = (((int64_t)dig_P8)* p) >> 19;
        p = ((p + var1p + var2p) >> 8) + (((int64_t)dig_P7)<<4);
    }
    float P = (float)p/256.0f;

    int32_t v_x1_u32r;
    v_x1_u32r = (t_fine - ((int32_t)76800));
    v_x1_u32r = (((((adc_H<<14) - (((int32_t)dig_H4)<<20) - (((int32_t)dig_H5)*v_x1_u32r)) + ((int32_t)16384))>>15) *
                 (((((((v_x1_u32r*((int32_t)dig_H6))>>10) * (((v_x1_u32r*((int32_t)dig_H3))>>11) + ((int32_t)32768)))>>10) + ((int32_t)2097152)) *
                    ((int32_t)dig_H2)+8192)>>14));
    v_x1_u32r = (v_x1_u32r - (((((v_x1_u32r>>15) * (v_x1_u32r>>15))>>7) * ((int32_t)dig_H1))>>4));
    if (v_x1_u32r<0) v_x1_u32r=0;
    if (v_x1_u32r>419430400) v_x1_u32r=419430400;
    float H = ((float)(v_x1_u32r>>12))/1024.0f;

    // --- print results ---
    printf("T = %.2f °C, P = %.2f hPa, H = %.2f %%\n", T/100.0f, P/100.0f, H);

    close(fd);
    return 0;
}
