# Build the library first (make in the folder above), then make here.
BLOCKSDS	?= /opt/wonderful/thirdparty/blocksds/core
BLOCKSDSEXT	?= /opt/wonderful/thirdparty/blocksds/external

NAME		:= DSUpdateExample
GAME_TITLE	:= libdsupdate example

ARM7ELF		:= $(BLOCKSDS)/sys/arm7/main_core/arm7_dswifi.elf

LIBS		:= -ldsupdate -ldswifi9 -lnds9 -lmbedtls -lmbedx509 -lmbedcrypto
LIBDIRS		:= ../ \
		   $(BLOCKSDS)/libs/dswifi \
		   $(BLOCKSDS)/libs/libnds \
		   $(BLOCKSDSEXT)/mbedtls

include $(BLOCKSDS)/sys/default_makefiles/rom_arm9/Makefile
