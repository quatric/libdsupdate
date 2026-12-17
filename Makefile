# libdsupdate for the Nintendo DS / DSi, built with BlocksDS (https://blocksds.skylyrac.net).
# Needs Mbed TLS for BlocksDS:  wf-pacman -Sy blocksds-mbedtls
#     make                 -> lib/libdsupdate.a
#     make test            -> the host tests (plain gcc)
BLOCKSDS    ?= /opt/wonderful/thirdparty/blocksds/core
BLOCKSDSEXT ?= /opt/wonderful/thirdparty/blocksds/external
WONDERFUL_TOOLCHAIN ?= /opt/wonderful

PREFIX := $(WONDERFUL_TOOLCHAIN)/toolchain/gcc-arm-none-eabi/bin/arm-none-eabi-
CC     := $(PREFIX)gcc
AR     := $(PREFIX)ar

INCLUDES := -Iinclude -Isource \
            -I$(BLOCKSDS)/libs/dswifi/include -I$(BLOCKSDS)/libs/libnds/include \
            -I$(BLOCKSDSEXT)/mbedtls/include
# The same flags BlocksDS's own ARM9 makefile uses
CFLAGS := -Wall -Wextra $(INCLUDES) -D__NDS__ -D__BLOCKSDS__ -DARM9 -mthumb -mcpu=arm946e-s+nofp -O2 \
          -ffunction-sections -fdata-sections -specs=$(BLOCKSDS)/sys/crts/ds_arm9.specs

SRCS := $(wildcard source/*.c)
OBJS := $(patsubst source/%.c,build/%.o,$(SRCS))
LIB  := lib/libdsupdate.a

all: $(LIB)

$(LIB): $(OBJS)
	@mkdir -p lib
	$(AR) rcs $@ $^

build/%.o: source/%.c $(wildcard source/*.h) include/dsupdate.h
	@mkdir -p build
	$(CC) $(CFLAGS) -c -o $@ $<

test:
	$(MAKE) -f tests/Makefile.host

clean:
	rm -rf build lib

.PHONY: all test clean
