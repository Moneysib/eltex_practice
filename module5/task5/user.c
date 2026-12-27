#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <linux/netlink.h>

#include "nl_common.h"

#define TIMEOUT_SEC 2
#define SEQ_NUM 1

static int exchange(int fd, const char *text)
{
	struct sockaddr_nl kernel = { .nl_family = AF_NETLINK };
	size_t len = strlen(text) + 1;
	char answer[NLMSG_SPACE(MAX_REPLY_LEN) + NLMSG_SPACE(MAX_MSG_LEN)];
	struct nlmsghdr *nlh;
	ssize_t received;
	ssize_t sent;

	if (len > MAX_MSG_LEN)
	{
		fprintf(stderr, "message is too long (maximum: %d bytes)\n", MAX_MSG_LEN);
		return -1;
	}

	nlh = calloc(1, NLMSG_SPACE(len));
	if (!nlh)
	{
		perror("calloc");
		return -1;
	}
	nlh->nlmsg_len = NLMSG_LENGTH(len);
	nlh->nlmsg_type = NL_MSG_TYPE;
	nlh->nlmsg_flags = NLM_F_REQUEST;
	nlh->nlmsg_seq = SEQ_NUM;
	memcpy(NLMSG_DATA(nlh), text, len);

	sent = sendto(fd, nlh, nlh->nlmsg_len, 0, (struct sockaddr*)&kernel, sizeof(kernel));
	free(nlh);
	if (sent < 0)
	{
		perror("sendto");
		return -1;
	}

	received = recv(fd, answer, sizeof(answer), 0);
	if (received < 0)
	{
		perror("recv");
		return -1;
	}

	if (received < (ssize_t)NLMSG_LENGTH(sizeof(int)))
	{
		fprintf(stderr, "broken reply\n");
		return -1;
	}

	nlh = (struct nlmsghdr *)answer;

	if (nlh->nlmsg_seq != SEQ_NUM)
	{
    		fprintf(stderr, "unexpected sequence number\n");
    		return -1;
	}

	if (nlh->nlmsg_type == NLMSG_ERROR)
	{
    		struct nlmsgerr *err;

    		if (nlh->nlmsg_len < NLMSG_LENGTH(sizeof(int)))
		{
        		fprintf(stderr, "broken error reply\n");
        		return -1;
    		}

    		err = NLMSG_DATA(nlh);

    		fprintf(stderr, "kernel error: %s\n", strerror(-err->error));
    		return -1;
	}

	if (nlh->nlmsg_type != NL_MSG_TYPE)
	{
    		fprintf(stderr, "unexpected message type: %u\n", nlh->nlmsg_type);
    		return -1;
	}

	if (nlh->nlmsg_len < NLMSG_HDRLEN || nlh->nlmsg_len > (unsigned int)received)
	{
    		fprintf(stderr, "invalid reply length\n");
    		return -1;
	}

	size_t payload_len = nlh->nlmsg_len - NLMSG_HDRLEN;
    	char *payload = NLMSG_DATA(nlh);

    	if (payload_len == 0 || !memchr(payload, '\0', payload_len))
	{
        	fprintf(stderr, "invalid reply payload\n");
        	return -1;
    	}

    	printf("%s\n", payload);
	return 0;
}

int main(int argc, char *argv[])
{
	struct timeval timeout = { .tv_sec = TIMEOUT_SEC };
	int fd;
	int ret;

	if (argc != 2)
	{
		fprintf(stderr, "usage: %s \"message\"\n", argv[0]);
		return EXIT_FAILURE;
	}

	fd = socket(AF_NETLINK, SOCK_RAW, NETLINK_USER);
	if (fd < 0)
	{
		perror("socket (is the module loaded?)");
		return EXIT_FAILURE;
	}

	if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0)
	{
		perror("setsockopt");
		close(fd);
		return EXIT_FAILURE;
	}

	ret = exchange(fd, argv[1]);
	close(fd);
	return ret ? EXIT_FAILURE : EXIT_SUCCESS;
}
