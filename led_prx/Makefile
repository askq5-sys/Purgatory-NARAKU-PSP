TARGET = naraku_led
OBJS = main.o syscon_stub.o exports.o
BUILD_PRX = 1
PRX_EXPORTS = exports.exp
USE_KERNEL_LIBS = 1
USE_KERNEL_LIBC = 1
CFLAGS = -Os -G0 -Wall
LIBS =
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build_prx.mak
