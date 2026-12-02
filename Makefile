
.SUFFIXES:

TARGET := NexPlay
TITLE := NexPlay v0.01
APPID := NEXP00001
APP_VER := 00.01
CONTENTID := UP0001-$(APPID)_00-0000000000000000

ICON0 := $(CURDIR)/ICON0.PNG

OFILES := source/main.o

CFLAGS := -I$(PS3DEV)/ppu/include -std=gnu99

include $(PSL1GHT)/ppu_rules

LD := ppu-gcc

.PHONY: all clean

all: $(TARGET).elf

clean:
	rm -f source/*.o
	rm -rf build
	rm -f $(TARGET).elf $(TARGET).self $(TARGET).pkg $(TARGET).gnpdrm.pkg
