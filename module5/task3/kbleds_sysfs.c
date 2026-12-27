#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/kobject.h>
#include <linux/sysfs.h>
#include <linux/tty.h>
#include <linux/kd.h>
#include <linux/vt_kern.h>
#include <linux/console_struct.h>
#include <linux/workqueue.h>
#include <linux/console.h>
#include <linux/tty_driver.h>

#define KOBJ_NAME "kbleds"
#define BLINK_DELAY (HZ / 5)
#define MASK_MAX (LED_SCR | LED_NUM | LED_CAP)
#define LEDS_OFF 0x00
#define LEDS_RESTORE 0xFF

static struct kobject *kbleds_kobj;
static struct delayed_work blink_work;
static unsigned int led_mask;
static bool led_lit;

static void set_leds(int console, unsigned long value)
{
	struct vc_data *vc;
	struct tty_struct *tty;

	if (console < 0 || console >=MAX_NR_CONSOLES)
		return;

	console_lock();
	vc = vc_cons[console].d;
	tty = vc ? tty_port_tty_get(&vc->port) : NULL;
	console_unlock();

	if (!tty)
		return;

	if (tty->ops && tty->ops->ioctl)
		tty->ops->ioctl(tty, KDSETLED, value);

	tty_kref_put(tty);
}

static void restore_leds(void)
{
	for (int i = 0; i < MAX_NR_CONSOLES; i++)
		set_leds(i, LEDS_RESTORE);
}

static void blink_func(struct work_struct *work)
{
	unsigned int mask = READ_ONCE(led_mask);
	(void)work;

	if (!mask)
	{
		led_lit = false;
		restore_leds();
		return;
	}

	led_lit = !led_lit;
	set_leds(READ_ONCE(fg_console), led_lit ? mask : LEDS_OFF);
	schedule_delayed_work(&blink_work, BLINK_DELAY);
}

static ssize_t mask_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
	(void)kobj;
	(void)attr;
	return sysfs_emit(buf, "%u\n", READ_ONCE(led_mask));
}

static ssize_t mask_store(struct kobject *kobj, struct kobj_attribute *attr, const char *buf, size_t count)
{
	unsigned int value;
	int ret;
	(void)kobj;
	(void)attr;

	ret = kstrtouint(buf, 10, &value);
	if (ret)
		return ret;

	if (value > MASK_MAX)
	{
		pr_warn("value %u is out of range 0..%d\n", value, MASK_MAX);
		return -EINVAL;
	}

	WRITE_ONCE(led_mask, value);
	mod_delayed_work(system_wq, &blink_work, 0);
	return count;
}

static struct kobj_attribute mask_attribute = __ATTR_RW(mask);

static int __init kbleds_init(void)
{
	int ret;
	pr_info("module initialization started\n");
	INIT_DELAYED_WORK(&blink_work, blink_func);
	kbleds_kobj = kobject_create_and_add(KOBJ_NAME, kernel_kobj);
	if (!kbleds_kobj)
		return -ENOMEM;

	ret = sysfs_create_file(kbleds_kobj, &mask_attribute.attr);
	if (ret)
	{
		pr_err("cannot create sysfs file\n");
		kobject_put(kbleds_kobj);
		kbleds_kobj = NULL;
		return ret;
	}

	pr_info("loaded, control file: /sys/kernel/%s/mask\n", KOBJ_NAME);
	return 0;
}

static void __exit kbleds_exit(void)
{
	pr_info("module unloading started\n");
	sysfs_remove_file(kbleds_kobj, &mask_attribute.attr);
	cancel_delayed_work_sync(&blink_work);
	restore_leds();
	kobject_put(kbleds_kobj);
	kbleds_kobj = NULL;
	pr_info("module unloaded\n");
}

module_init(kbleds_init);
module_exit(kbleds_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Luzhanskiy Aleksandr alexluzhanskiy@gmail.com");
MODULE_DESCRIPTION("Blink keyboard LEDs, controlled via sysfs");
