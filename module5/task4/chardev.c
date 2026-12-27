#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/cdev.h>
#include <linux/kobject.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/uaccess.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/atomic.h>
#include <linux/string.h>

#define DEVICE_NAME "chardev"
#define BUF_SIZE 80
#define DEV_MINOR 0
#define DEVICE_COUNT 1
#define INIT_MSG "Hello from kernel!\n"

enum { 
    CDEV_NOT_USED = 0, 
    CDEV_EXCLUSIVE_OPEN = 1, 
};

static dev_t dev_number;
static struct cdev chardev;
static struct class *cls;
static char msg[BUF_SIZE] = INIT_MSG;
static size_t msg_len = sizeof(INIT_MSG) - 1;
static DEFINE_MUTEX(msg_lock);
static atomic_t already_open = ATOMIC_INIT(CDEV_NOT_USED);

static int device_open(struct inode *inode, struct file *file)
{
	(void)inode;
	(void)file;

	if (atomic_cmpxchg(&already_open, CDEV_NOT_USED, CDEV_EXCLUSIVE_OPEN) != CDEV_NOT_USED)
		return -EBUSY;
	pr_info("device opened\n");
	return 0;
}

static int device_release(struct inode *inode, struct file *file)
{
	(void)inode;
	(void)file;

	atomic_set(&already_open, CDEV_NOT_USED);
	pr_info("device closed\n");
	return 0;
}

static ssize_t device_read(struct file *filp, char __user *buffer, size_t length, loff_t *offset)
{
	ssize_t ret;
	(void)filp;
	mutex_lock(&msg_lock);
	ret = simple_read_from_buffer(buffer, length, offset, msg, msg_len);
	mutex_unlock(&msg_lock);
	return ret;
}

static ssize_t device_write(struct file *filp, const char __user *buffer, size_t length, loff_t *offset)
{
	char temp[BUF_SIZE];
	(void)filp;

	if (length > BUF_SIZE)
	{
		pr_warn("write rejected: %zu bytes, limit is %d\n", length, BUF_SIZE);
		return -E2BIG;
	}

	if (copy_from_user(temp, buffer, length))
	{
		pr_err("copy_from_user failed\n");
		return -EFAULT;
	}

	mutex_lock(&msg_lock);
	memcpy(msg, temp, length);
	msg_len = length;
	*offset = 0;
	mutex_unlock(&msg_lock);
	pr_info("received %zu bytes\n", length);
	return (ssize_t)length;
}

static const struct file_operations chardev_fops = {
	.owner = THIS_MODULE,
	.open = device_open,
	.release = device_release,
	.read = device_read,
	.write = device_write,
};

static int __init chardev_init(void)
{
	struct device *dev;
	int ret;
	pr_info("module initialization started\n");
	ret = alloc_chrdev_region(&dev_number, DEV_MINOR, DEVICE_COUNT, DEVICE_NAME);

	if (ret)
	{
		pr_err("alloc_chrdev_region failed: %d\n", ret);
		return ret;
	}

	pr_info("allocated major: %d, minor: %d\n", MAJOR(dev_number), MINOR(dev_number));
	cdev_init(&chardev, &chardev_fops);
	chardev.owner = THIS_MODULE;
	ret = cdev_add(&chardev,dev_number, DEVICE_COUNT);

	if (ret)
	{
		pr_err("cdev_add failed: %d\n", ret);
		kobject_put(&chardev.kobj);
		unregister_chrdev_region(dev_number, DEVICE_COUNT);
		return ret;
	}

	cls = class_create(DEVICE_NAME);
	if (IS_ERR(cls))
	{
		ret = PTR_ERR(cls);
		pr_err("class_create failed: %d\n", ret);
		cdev_del(&chardev);
		unregister_chrdev_region(dev_number, DEVICE_COUNT);
		return ret;
	}

	dev = device_create(cls, NULL, dev_number, NULL, DEVICE_NAME);
	if (IS_ERR(dev))
	{
		ret = PTR_ERR(cls);
		pr_err("device_create failed: %d\n", ret);
		class_destroy(cls);
		cdev_del(&chardev);
		unregister_chrdev_region(dev_number, DEVICE_COUNT);
		return ret;
	}

	pr_info("device created: /dev/%s\n", DEVICE_NAME);
	pr_info("module loaded succesfully\n");
	return 0;
}

static void __exit chardev_exit(void)
{
	pr_info("module unloading started\n");
	device_destroy(cls, dev_number); 
	class_destroy(cls);
	cdev_del(&chardev);
	unregister_chrdev_region(dev_number, DEVICE_COUNT);
	pr_info("module unloaded successfully\n");
} 


module_init(chardev_init); 
module_exit(chardev_exit); 
MODULE_LICENSE("GPL");
MODULE_AUTHOR("Luzhanskiy Aleksandr alexluzhanskiy@gmail.com");
MODULE_DESCRIPTION("Data exchange with userspace via a character device");
