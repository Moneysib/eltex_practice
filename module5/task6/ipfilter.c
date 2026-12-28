#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/mutex.h>
#include <linux/rculist.h>
#include <linux/inet.h>
#include <linux/ip.h>
#include <linux/skbuff.h>
#include <linux/netfilter.h>
#include <linux/netfilter_ipv4.h>
#include <net/net_namespace.h>

#define PROC_NAME "ip_blacklist"
#define PROC_PERMS 0644
#define CMD_LEN 64
#define MAX_ENTRIES 128
#define CMD_ADD "add "
#define CMD_DEL "del "

struct blocked_ip {
	struct list_head list;
	struct rcu_head rcu;
	__be32 addr;
};

static LIST_HEAD(blacklist);
static DEFINE_MUTEX(list_lock);
static unsigned int entries;

static struct blocked_ip *find_entry(__be32 addr)
{
	struct blocked_ip *entry;
	list_for_each_entry(entry, &blacklist, list)
		if (entry->addr == addr)
			return entry;

	return NULL;
}

static int add_ip(__be32 addr)
{
	struct blocked_ip *entry;
	int ret = 0;

	mutex_lock(&list_lock);
	if (find_entry(addr))
		ret = -EEXIST;
	else if (entries >= MAX_ENTRIES)
		ret = -ENOSPC;
	else
	{
		entry = kzalloc(sizeof(*entry), GFP_KERNEL);
		if (entry)
		{
			entry->addr = addr;
			list_add_tail_rcu(&entry->list, &blacklist);
			entries++;
			pr_info("added %pI4\n", &addr);
		}
		else
			ret = -ENOMEM;
	}
	mutex_unlock(&list_lock);

	return ret;
}

static int del_ip(__be32 addr)
{
	struct blocked_ip *entry;
	int ret = 0;

	mutex_lock(&list_lock);
	entry = find_entry(addr);
	if (entry)
	{
		list_del_rcu(&entry->list);
		kfree_rcu(entry, rcu);
		entries--;
		pr_info("deleted %pI4\n", &addr);
	}
	else
		ret = -ENOENT;
	mutex_unlock(&list_lock);

	return ret;
}

static void clear_list(void)
{
	struct blocked_ip *entry, *tmp;

	mutex_lock(&list_lock);
	list_for_each_entry_safe(entry, tmp, &blacklist, list)
	{
		list_del_rcu(&entry->list);
		kfree_rcu(entry, rcu);
	}
	entries = 0;
	mutex_unlock(&list_lock);
}

static unsigned int filter_out(void *priv, struct sk_buff *skb, const struct nf_hook_state *state)
{
	const struct iphdr *iph;
	struct iphdr iph_buf;
	struct blocked_ip *entry;

	(void)priv;
	(void)state;

	iph = skb_header_pointer(skb, skb_network_offset(skb), sizeof(iph_buf), &iph_buf);
	if (!iph)
		return NF_ACCEPT;

	list_for_each_entry_rcu(entry, &blacklist, list)
	{
		if (entry->addr == iph->daddr)
		{
			pr_info_ratelimited("dropped packet to %pI4\n", &iph->daddr);
			return NF_DROP;
		}
	}

	return NF_ACCEPT;
}

static const struct nf_hook_ops filter_ops = {
	.hook = filter_out,
	.pf = NFPROTO_IPV4,
	.hooknum = NF_INET_LOCAL_OUT,
	.priority = NF_IP_PRI_FIRST,
};

static int list_show(struct seq_file *m, void *v)
{
	struct blocked_ip *entry;
	(void)v;

	mutex_lock(&list_lock);
	list_for_each_entry(entry, &blacklist, list)
		seq_printf(m, "%pI4\n", &entry->addr);
	mutex_unlock(&list_lock);

	return 0;
}

static int list_open(struct inode *inode, struct file *file)
{
	(void)inode;
	return single_open(file, list_show, NULL);
}

static ssize_t list_write(struct file *file, const char __user *buf, size_t count, loff_t *offp)
{
	char cmd[CMD_LEN];
	const char *end;
	char *line;
	__be32 addr;
	bool add;
	int ret;
	(void)file;
	(void)offp;

	if (count >= CMD_LEN)
		return -E2BIG;
	if (copy_from_user(cmd, buf, count))
		return -EFAULT;
	if (memchr(cmd, '\0', count))
		return -EINVAL;
	cmd[count] = '\0';
	line = strim(cmd);

	if (!strcmp(line, "clear"))
	{
		clear_list();
		return count;
	}

	if (str_has_prefix(line, CMD_ADD))
		add = true;
	else if (str_has_prefix(line, CMD_DEL))
		add = false;
	else
		return -EINVAL;

	line += add ? strlen(CMD_ADD) : strlen(CMD_DEL);

	if (!in4_pton(line, -1, (u8 *)&addr, -1, &end) || *end != '\0')
		return -EINVAL;

	ret = add ? add_ip(addr) : del_ip(addr);
	return ret ? ret : count;
}

static const struct proc_ops list_proc_ops = {
	.proc_open = list_open,
	.proc_read = seq_read,
	.proc_write = list_write,
	.proc_lseek = seq_lseek,
	.proc_release = single_release,
};

static int __init ipfilter_init(void)
{
	int ret;
	ret = nf_register_net_hook(&init_net, &filter_ops);
	if (ret)
	{
		pr_err("cannot register netfilter hook: %d\n", ret);
		return ret;
	}

	if (!proc_create(PROC_NAME, PROC_PERMS, NULL, &list_proc_ops))
	{
		pr_err("cannot create /proc/%s\n", PROC_NAME);
		nf_unregister_net_hook(&init_net, &filter_ops);
		return -ENOMEM;
	}

	pr_info("Loaded, control file: /proc/%s\n", PROC_NAME);
	return 0;
}

static void __exit ipfilter_exit(void)
{
	remove_proc_entry(PROC_NAME, NULL);
	nf_unregister_net_hook(&init_net, &filter_ops);
	clear_list();
	pr_info("unloaded\n");
}

module_init(ipfilter_init);
module_exit(ipfilter_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Luzhanskiy Aleksandr alexluzhanskiy@gmail.com");
MODULE_DESCRIPTION("Block output IPv4 packets by addres list");
