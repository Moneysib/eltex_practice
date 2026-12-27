#ifndef NL_COMMON_H
#define NL_COMMON_H

#define NETLINK_USER 31
#define NL_MSG_TYPE NLMSG_MIN_TYPE
#define MAX_MSG_LEN 256
#define REPLY_PREFIX "Kernel received: "
#define MAX_REPLY_LEN (sizeof(REPLY_PREFIX) + MAX_MSG_LEN)

#endif
