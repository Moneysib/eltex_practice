obj-m += nl_module.o

KDIR ?= /lib/modules/$(shell uname -r)/build

all:
	make -C $(KDIR) M=$(CURDIR) modules
	gcc -Wall -Wextra -o user user.c

clean:
	make -C $(KDIR) M=$(CURDIR) clean
	rm -f user
