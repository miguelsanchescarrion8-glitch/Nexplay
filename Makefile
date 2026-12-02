.SUFFIXES:

TARGET := NexPlay
TITLE := NexPlay v0.02
APPID := NEXP00001
APP_VER := 00.02
CONTENTID := UP0001-$(APPID)_00-0000000000000000

ICON0 := $(CURDIR)/ICON0.PNG
OFILES := source/main.o

include $(PSL1GHT)/ppu_rules

# Otimizacao para Cell/PPU e headers do PSL1GHT.
CFLAGS := -O2 -Wall -Wextra -std=gnu99 -mcpu=cell $(MACHDEP) \
          -I$(PS3DEV)/ppu/include $(LIBPSL1GHT_INC)
LDFLAGS := $(MACHDEP)

# Bibliotecas usadas pelo framebuffer RSX, video, sysutil e controle.
LIBS := -lgcm_sys -lrsx -lsysutil -lio -lrt -llv2
LD := ppu-gcc

.PHONY: all clean

all: $(TARGET).elf

clean:
	rm -f source/*.o
	rm -rf build
	rm -f $(TARGET).elf $(TARGET).self $(TARGET).pkg $(TARGET).gnpdrm.pkg
