#include <linux/module.h>
#include <linux/fs.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/io.h>
#include <linux/of_address.h>

#define CH1_DATA   0x00
#define CH1_TRI    0x04
#define CH2_DATA   0x08
#define CH2_TRI    0x0C

#define GPIO_BASEADDR 0x80020000UL
#define MAP_SIZE 0x10000




struct gpio_demo
{
    void __iomem *base;
};

static int gpio_demo_probe(struct platform_device *pdev)
{
  dev_info(&pdev->dev, "gpio_demo: PROBE\n");
  return 0;  
};
static int gpio_demo_remove(struct platform_device *pdev)
{
    dev_info(&pdev->dev, "gpio_demo: REMOVE\n");
    return 0;
};

static const struct of_device_id gpio_demo_of_match[] = {
    {.compatible = "xlnx,axi-gpio-2.0" },
    {}
};
MODULE_DEVICE_TABLE(of,gpio_demo_of_match);

static struct platform_driver gpio_demo_driver =
{
    .probe = gpio_demo_probe,
    .remove = gpio_demo_remove,
    .driver ={
        .name = "gpio_demo_driver",
        .of_match_table = gpio_demo_of_match,
    },
};
module_platform_driver(gpio_demo_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Kamil Adam Borkowsky");
MODULE_DESCRIPTION("GPIO DEMO STEP 1");