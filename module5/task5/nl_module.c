#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <net/sock.h>
#include <linux/netlink.h>
#include <linux/skbuff.h>
#include <net/net_namespace.h>
#include <linux/netlink.h>

#include "nl_common.h"

static struct sock *nl_sk;

static int nl_send_reply(u32 portid, u32 seq, const char *text)
{
	char reply[MAX_REPLY_LEN];
	struct sk_buff *skb;
	struct nlmsghdr *nlh;
	int len;

	len = scnprintf(reply, sizeof(reply), REPLY_PREFIX "%s", text) + 1;

	skb = nlmsg_new(len, GFP_KERNEL);
	if (!skb)
		return -ENOMEM;

	nlh = nlmsg_put(skb, portid, seq, NL_MSG_TYPE, len, 0);
	if (!nlh)
	{
		nlmsg_free(skb);
		return -EMSGSIZE;
	}

	memcpy(nlmsg_data(nlh), reply, len);
	return nlmsg_unicast(nl_sk, skb, portid);
}

static int nl_handle_msg(struct sk_buff *skb, struct nlmsghdr *nlh, struct netlink_ext_ack *extack)
{
	const char *data = nlmsg_data(nlh);
	int len = nlmsg_len(nlh);
	u32 portid = NETLINK_CB(skb).portid;

	if (nlh->nlmsg_type != NL_MSG_TYPE)
		return -EOPNOTSUPP;

	if (len > MAX_MSG_LEN)
	{
		pr_warn("message rejected: %d bytes, limit is %d\n", len, MAX_MSG_LEN);
		return -EMSGSIZE;
	}

	if (len == 0 || data[len - 1] != '\0')
	{
		pr_warn("message rejected: not a string\n");
		return -EINVAL;
	}

	pr_info("from port %u: %s\n", portid, data);
	return nl_send_reply(portid, nlh->nlmsg_seq, data);
}

static void nl_recv(struct sk_buff *skb)
{
	netlink_rcv_skb(skb, nl_handle_msg);
}

static int __init nl_init(void)
{
	struct netlink_kernel_cfg cfg = {
		.input = nl_recv,
	};

	nl_sk = netlink_kernel_create(&init_net, NETLINK_USER, &cfg);
	if (!nl_sk)
    	{
        	pr_err("cannot create netlink socket %d\n", NETLINK_USER);
        	return -ENOMEM;
    	}
	
	pr_info("loaded, netlink protocol %d\n", NETLINK_USER);
    	return 0;
}

static void __exit nl_exit(void)
{
	netlink_kernel_release(nl_sk);
	pr_info("unloaded\n");
}

module_init(nl_init);
module_exit(nl_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Luzhanskiy Aleksandr alexluzhanskiy@gmail.com");
MODULE_DESCRIPTION("Message exchange with userspace via netlink");
