#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/kdev_t.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/slab.h>
#include <linux/uaccess.h>

#define MEM_SIZE 1024

static dev_t dev;
static struct class *dev_class;
static struct cdev fir_cdev;

static u8 *kernel_buffer;
static size_t data_len; /* ile sensownych danych mamy w buforze */

static int  my_init(void);
static void my_exit(void);
static int  fir_open(struct inode *inode, struct file *file);
static int  fir_release(struct inode *inode, struct file *file);
static ssize_t fir_read(struct file *filp, char __user *buf, size_t len, loff_t *off);
static ssize_t fir_write(struct file *filp, const char __user *buf, size_t len, loff_t *off);

static const struct file_operations fops = {
    .owner   = THIS_MODULE,
    .read    = fir_read,
    .write   = fir_write,
    .open    = fir_open,
    .release = fir_release,
};

static int fir_open(struct inode *inode, struct file *file)
{
    pr_info("fir: open\n");
    return 0;
}

static int fir_release(struct inode *inode, struct file *file)
{
    pr_info("fir: release\n");
    return 0;
}

static ssize_t fir_read(struct file *filp, char __user *buf, size_t len, loff_t *off)
{
    size_t avail, to_copy;

    /* jeśli offset >= data_len → EOF */
    if (*off >= data_len)
        return 0;

    /* dostępne dane od bieżącego off */
    avail = data_len - *off;
    to_copy = (len < avail) ? len : avail;

    if (to_copy == 0)
        return 0;

    if (copy_to_user(buf, kernel_buffer + *off, to_copy))
        return -EFAULT;

    *off += to_copy;
    return to_copy;
}

static ssize_t fir_write(struct file *filp, const char __user *buf, size_t len, loff_t *off)
{
    size_t space, to_copy;

    if (*off >= MEM_SIZE)
        return -ENOSPC;

    /* ile miejsca zostało od bieżącego off */
    space = MEM_SIZE - *off;
    to_copy = (len < space) ? len : space;

    if (to_copy == 0)
        return -ENOSPC;

    if (copy_from_user(kernel_buffer + *off, buf, to_copy))
        return -EFAULT;
    
    *off += to_copy;

    /* aktualizuj logiczną długość danych */
    if (*off > data_len)
        data_len = *off;
    
    return to_copy;
}

static int my_init(void)
{
    int ret;

    ret = alloc_chrdev_region(&dev, 0, 1, "fir_simple_drv");
    if (ret) {
        pr_err("alloc_chrdev_region failed: %d\n", ret);
        return ret;
    }
    pr_info("Major=%d Minor=%d\n", MAJOR(dev), MINOR(dev));

    kernel_buffer = kzalloc(MEM_SIZE, GFP_KERNEL);
    if (!kernel_buffer) {
        ret = -ENOMEM;
        goto err_unreg;
    }
    data_len = 0;

    cdev_init(&fir_cdev, &fops);
    ret = cdev_add(&fir_cdev, dev, 1);
    if (ret) {
        pr_err("cdev_add failed: %d\n", ret);
        goto err_free;
    }

    dev_class = class_create(THIS_MODULE, "fir_class");
    if (IS_ERR(dev_class)) {
        ret = PTR_ERR(dev_class);
        pr_err("class_create failed: %d\n", ret);
        goto err_cdev;
    }

    if (IS_ERR(device_create(dev_class, NULL, dev, NULL, "fir_simple"))) {
        ret = -EINVAL;
        pr_err("device_create failed\n");
        goto err_class;
    }

    pr_info("fir: module loaded\n");
    return 0;

err_class:
    class_destroy(dev_class);
err_cdev:
    cdev_del(&fir_cdev);
err_free:
    kfree(kernel_buffer);
err_unreg:
    unregister_chrdev_region(dev, 1);
    return ret;
}

static void my_exit(void)
{
    device_destroy(dev_class, dev);
    class_destroy(dev_class);
    cdev_del(&fir_cdev);
    kfree(kernel_buffer);
    unregister_chrdev_region(dev, 1);
    pr_info("fir: module unloaded\n");
}

module_init(my_init);
module_exit(my_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("KBR");
MODULE_DESCRIPTION("A simple test driver (fixed read/write/offset)");
MODULE_VERSION("1.01");
