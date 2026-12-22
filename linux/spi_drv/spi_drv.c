// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/uaccess.h>
#include <linux/io.h>
#include <linux/mutex.h>
#include <linux/jiffies.h>
#include <linux/delay.h>
#include <linux/types.h>
#include <linux/ioctl.h>
#include <linux/kernel.h>
#include <linux/kdev_t.h>

#define DRIVER_NAME "spidrv"
static uint32_t base = 0x80040000;
module_param(base, uint, 0444);
MODULE_PARM_DESC(base, "AXI_QUAD_SPI base");

static uint32_t map_size = 0x1000;
module_param(map_size, uint, 0444);
MODULE_PARM_DESC(map_size, "AXI_QUAD_SPI size");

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

#define SPIDRV_IOC_MAGIC 'i'
struct spidrv_transaction_rw {
    uint8_t reg_addr;
    uint8_t rw_data;  
};
#define SPIDRV_IOC_RW_TRANSFER _IOWR(SPIDRV_IOC_MAGIC, 0x01, struct spidrv_transaction_rw)

/* MMIO + lock */
static void __iomem *spi;
static DEFINE_MUTEX(spi_lock);

/* fwd decls */
static int  spidrv_open(struct inode *inode, struct file *filp);
static int  spidrv_release(struct inode *inode, struct file *filp);
static long spidrv_ioctl(struct file *filp, unsigned int cmd, unsigned long arg);

/* tiny MMIO helpers */
static inline uint32_t  rd(uint32_t off) { return readl(spi + off); }
static inline void      wr(uint32_t off, uint32_t v) { writel(v, spi + off); wmb(); }

static void spi_hw_init(void)
{
    while(~rd(SPISR) & SR_TX_EMPTY) cpu_relax();
    // Soft reset
    wr( SRR, 0x0A);
    // Setup: master, mode0, enable manual SS
    wr(SPICR, CR_TXRST | CR_RXRST);
    wr(SPICR, CR_MASTER | CR_SPE | CR_MSS_EN);
    while(~rd(SPISR) & SR_TX_EMPTY) cpu_relax();
    pr_info(DRIVER_NAME "AXI_QUAD_SPI initialized and ready.\n");
}

static uint8_t spi_transfer(uint8_t addr, uint8_t data)
{
    while(~rd(SPISR) & SR_TX_EMPTY) cpu_relax();
    wr(SPISSR, ~0u & ~(1<<0));mb(); // mb for CS down sure before next actions
    wr(DTR, addr);
    while(rd(SPISR) & SR_RX_EMPTY) cpu_relax();
    rd(DRR);

    while(~rd(SPISR) & SR_TX_EMPTY) cpu_relax();
    wr(DTR, data);
    while(rd(SPISR) & SR_RX_EMPTY) cpu_relax();
    uint8_t result = rd(DRR);
    wr(SPISSR, ~0u);

    return result;
}

static int spidrv_open(struct inode *inode, struct file *filp)   { return 0; }
static int spidrv_release(struct inode *inode, struct file *filp){ return 0; }

static long spidrv_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
    struct spidrv_transaction_rw tr;
    switch (cmd) {
    case SPIDRV_IOC_RW_TRANSFER:
        if(copy_from_user(&tr,(void __user *)arg,sizeof(tr))) return -EFAULT;
        mutex_lock(&spi_lock);
        uint8_t read = spi_transfer(tr.reg_addr, tr.rw_data);
        tr.rw_data = read;
        mutex_unlock(&spi_lock);
        if(copy_to_user((void __user*)arg,&tr,sizeof(tr))) return -EFAULT;
        return 0;
    }
    pr_info(DRIVER_NAME ": unknown ioctl 0x%x\n", cmd);
    return -ENOTTY;
}

static const struct file_operations spidrv_fops = {
    .owner          = THIS_MODULE,
    .open           = spidrv_open,
    .release        = spidrv_release,
    .unlocked_ioctl = spidrv_ioctl,
    .llseek         = no_llseek,
};

static struct miscdevice spidrv_miscdev = {
    .minor = MISC_DYNAMIC_MINOR,
    .name  = "axi_spidrv",
    .fops  = &spidrv_fops,
    .mode  = 0666, /* na start */
};

static int __init spidrv_init(void)
{
    int ret;
    spi = ioremap(base, map_size);
    if (!spi) return -ENOMEM;

    spi_hw_init();

    ret = misc_register(&spidrv_miscdev); 
    if (ret) {
        iounmap(spi);
        return ret;
    }

    pr_info(DRIVER_NAME ": mapped @ 0x%08x, size 0x%x\n", base, map_size);
    return 0;
}

static void __exit spidrv_exit(void)
{
    misc_deregister(&spidrv_miscdev);
    iounmap(spi);
}

module_init(spidrv_init);
module_exit(spidrv_exit);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("KBR SWIS");
MODULE_DESCRIPTION("Char driver for AXI_SPI (blocking ioctl)");
