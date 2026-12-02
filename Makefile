
.SUFFIXES:

TARGET := NexPlay
TITLE := NexPlay v0.01
APPID := NEXP00001
CONTENTID := UP0001-$(APPID)_00-0000000000000000

OFILES := source/main.o

CFLAGS := -I$(PS3DEV)/ppu/include -std=gnu99
LDFLAGS :=

BUILDDIR := build

include $(PSL1GHT)/ppu_rules

.PHONY: all clean

all: $(TARGET).elf

clean:
	rm -rf $(BUILDDIR) $(TARGET).elf $(TARGET).self $(TARGET).pkg
