#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <linux/slab.h>
#include <linux/init.h>
#include <linux/mutex.h>
#include <linux/fs.h>

#define PROC_NAME "proc"
#define BUFFER_SIZE 128
#define PROC_PERMS 0644

static size_t len;
static char *msg;
static DEFINE_MUTEX(msg_lock);

static ssize_t read_proc(struct file *filp, char __user *buf, size_t count, loff_t *offp)
{
	(void)filp;
	ssize_t ret;
	mutex_lock(&msg_lock);
	ret = simple_read_from_buffer(buf, count, offp, msg, len);
	mutex_unlock(&msg_lock);
	return ret;
}
 
static ssize_t write_proc(struct file *filp, const char __user *buf, size_t count, loff_t *offp)
{
	(void)filp;
	(void)offp;
	char temp[BUFFER_SIZE];
	ssize_t ret = count;
	if (count > BUFFER_SIZE)
	{
		pr_warn("write rejected: %zu bytes, limit is %d\n", count, BUFFER_SIZE);
		return -E2BIG;
	}

	if (copy_from_user(temp, buf, count))
	{
		pr_err("copy_from_user failed\n");
		return -EFAULT;
	}

	mutex_lock(&msg_lock);
	memcpy(msg, temp, count);
	len = count;

	mutex_unlock(&msg_lock);

	return ret;
}

static const struct proc_ops proc_fops = {
    proc_read: read_proc,
    proc_write: write_proc,
};

static int __init proc_init(void)
{
	msg = kzalloc(BUFFER_SIZE, GFP_KERNEL);
	if (!msg)
		return -ENOMEM;
	if (!proc_create(PROC_NAME, PROC_PERMS, NULL, &proc_fops))
	{
		pr_err("cannot create /proc/%s\n", PROC_NAME);
		kfree(msg);
		msg = NULL;
		return -ENOMEM;
	}

	pr_info("loaded, /proc/%s created\n", PROC_NAME);
	return 0;
}

static void __exit proc_exit(void)
{
	remove_proc_entry(PROC_NAME, NULL);
	kfree(msg);
	msg = NULL;
	pr_info("unloaded\n");
}
 
MODULE_LICENSE("LeluzshLicense");
MODULE_AUTHOR("Luzhanskiy Aleksandr alexluzhanskiy@gmail.com");
MODULE_DESCRIPTION("Kernel module for data exchange through procfs");
module_init(proc_init);
module_exit(proc_exit);
