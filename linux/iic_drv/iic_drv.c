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

#define DRIVER_NAME "iicdrv"

/* MMIO params (możesz nadpisać przez parametry modułu) */
static u32 base = 0x80030000;
module_param(base, uint, 0444);
MODULE_PARM_DESC(base, "AXI_IIC base");

static u32 map_size = 0x1000;
module_param(map_size, uint, 0444);
MODULE_PARM_DESC(map_size, "AXI_IIC map size");

/* Offsets */
#define SOFTR   0x040
#define CR      0x100
#define SR      0x104
#define TX_FIFO 0x108
#define RX_FIFO 0x10C

/* CR bits */
#define CR_EN       (1<<0)
#define CR_TXRST    (1<<1)

/* SR bits */
#define SR_TX_EMPTY (1<<7)
#define SR_RX_EMPTY (1<<6)
#define SR_BB       (1<<2)

/* TX FIFO control bits */
#define TXF_START   (1<<8)
#define TXF_STOP    (1<<9)

/* IOCTL UAPI (ultra-min) */
#define IICDRV_IOC_MAGIC 'i'
struct iicdrv_transaction_rw {
    u8 chip_addr;   /* 7-bit */
    u8 reg_addr;
    u8 rw_data;     /* out dla READ1, in dla WRITE1 */
};
#define IICDRV_IOC_READBYTE  _IOWR(IICDRV_IOC_MAGIC, 0x01, struct iicdrv_transaction_rw)
#define IICDRV_IOC_WRITEBYTE _IOW (IICDRV_IOC_MAGIC, 0x02, struct iicdrv_transaction_rw)

/* MMIO + lock */
static void __iomem *iic;
static DEFINE_MUTEX(iic_lock);

/* fwd decls */
static int  iicdrv_open(struct inode *inode, struct file *filp);
static int  iicdrv_release(struct inode *inode, struct file *filp);
static long iicdrv_ioctl(struct file *filp, unsigned int cmd, unsigned long arg);

/* tiny MMIO helpers */
static inline u32 rd(u32 off) { return readl(iic + off); }
static inline void wr(u32 off, u32 v) { writel(v, iic + off); }

/* HW init kontrolera */
static void iic_hw_init(void)
{
    wr(SOFTR, 0xA);                 /* soft reset */
    wr(CR, CR_EN | CR_TXRST);       /* reset TX FIFO */
    wr(CR, CR_EN);                  /* enable */
    // while (rd(SR) & SR_BB)          /* czekaj na wolną magistralę */
    //     cpu_relax();
    usleep_range(1000,2000);
    pr_info(DRIVER_NAME ": AXI_IIC initialized and ready.\n");
}

/* — write 1B do rejestru — blokujące */
static int iic_write_reg(u8 dev7, u8 reg, u8 val)
{

    /* START + SLA(W), reg, val|STOP */
    wr(TX_FIFO, TXF_START | ((dev7 << 1) | 0));
    wr(TX_FIFO, reg);
    wr(TX_FIFO, TXF_STOP  | val);

    /* poczekaj na STOP (BB=0) */
    // while (rd(SR) & (SR_BB)) cpu_relax();
    usleep_range(1500,2000);
    return 0;
}

/* — read 1B z rejestru — blokujące; zwraca bajt */
static u8 iic_read_reg(u8 dev7, u8 reg)
{
    /* write faza: REG */
    wr(TX_FIFO, TXF_START | ((dev7 << 1) | 0)); /* SLA+W */
    wr(TX_FIFO, reg);

    /* repeated START + read faza */
    wr(TX_FIFO, TXF_START | ((dev7 << 1) | 1)); /* SLA+R */
    wr(TX_FIFO, TXF_STOP  | 1);                 /* oczekuj 1 bajtu + STOP */

    /* czekaj na bajt w RX */
    // while (rd(SR) & (SR_RX_EMPTY))cpu_relax();
    usleep_range(1500,2000);
    // while (rd(SR) & (SR_BB)) cpu_relax();
    return rd(RX_FIFO) & 0xFF;
}

/* fops – tylko ioctl */
static int iicdrv_open(struct inode *inode, struct file *filp)   { return 0; }
static int iicdrv_release(struct inode *inode, struct file *filp){ return 0; }

static long iicdrv_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
    struct iicdrv_transaction_rw tr;

    switch (cmd) {
    case IICDRV_IOC_READBYTE:
        if (copy_from_user(&tr, (void __user *)arg, sizeof(tr)))
            return -EFAULT;
        mutex_lock(&iic_lock);
        tr.rw_data = iic_read_reg(tr.chip_addr & 0x7F, tr.reg_addr);
        mutex_unlock(&iic_lock);
        if (copy_to_user((void __user *)arg, &tr, sizeof(tr)))
            return -EFAULT;
        return 0;

    case IICDRV_IOC_WRITEBYTE:
        if (copy_from_user(&tr, (void __user *)arg, sizeof(tr)))
            return -EFAULT;
        mutex_lock(&iic_lock);
        iic_write_reg(tr.chip_addr & 0x7F, tr.reg_addr, tr.rw_data);
        mutex_unlock(&iic_lock);
        return 0;
    }

    pr_info(DRIVER_NAME ": unknown ioctl 0x%x\n", cmd);
    return -ENOTTY;
}

static const struct file_operations iicdrv_fops = {
    .owner          = THIS_MODULE,
    .open           = iicdrv_open,
    .release        = iicdrv_release,
    .unlocked_ioctl = iicdrv_ioctl,
    .llseek         = no_llseek,
};

static struct miscdevice iicdrv_miscdev = {
    .minor = MISC_DYNAMIC_MINOR,
    .name  = "axi_iicdrv",
    .fops  = &iicdrv_fops,
    .mode  = 0666, /* na start */
};

/* module init/exit */
static int __init iicdrv_init(void)
{
    int ret;

    iic = ioremap(base, map_size);
    if (!iic)
        return -ENOMEM;

    iic_hw_init();

    ret = misc_register(&iicdrv_miscdev);
    if (ret) {
        iounmap(iic);
        return ret;
    }

    pr_info(DRIVER_NAME ": mapped @ 0x%08x, size 0x%x\n", base, map_size);
    return 0;
}

static void __exit iicdrv_exit(void)
{
    misc_deregister(&iicdrv_miscdev);
    iounmap(iic);
}

module_init(iicdrv_init);
module_exit(iicdrv_exit);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("ABR SWIS");
MODULE_DESCRIPTION("Char driver for AXI_IIC (blocking ioctl)");
