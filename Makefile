
.SUFFIXES:

TARGET := NexPlay
TITLE := NexPlay v0.01
APPID := NEXP00001
CONTENTID := UP0001-$(APPID)_00-0000000000000000

BUILD := build
SOURCES := source
INCLUDES := source

include $(PSL1GHT)/ppu_rules

.PHONY: all pkg clean

all: $(TARGET).elf

pkg: $(TARGET).pkg

clean:
	rm -rf $(BUILD) $(TARGET).elf $(TARGET).self $(TARGET).pkg
