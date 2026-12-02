
.SUFFIXES:

TARGET := NexPlay
APPID := NEXP00001
TITLE := NexPlay
APP_VER := 00.01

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
