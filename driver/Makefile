obj-m += kernelpulse.o
kernelpulse-y := kernelpulse_main.o kernelpulse_service.o kernelpulse_events.o

KDIR ?= /lib/modules/$(shell uname -r)/build
PWD := $(shell pwd)

ccflags-y += -I$(PWD)/include

default:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
