
.SUFFIXES:

ifeq ($(strip $(PSL1GHT)),)
$(error "PSL1GHT environment is not configured")
endif

TITLE := NexPlay v0.01
APPID := NEXP00001
CONTENTID := UP0001-$(APPID)_00-0000000000000000

include $(PSL1GHT)/ppu_rules

TARGET := NexPlay
BUILD := build
SOURCES := source
INCLUDES := source
DATA :=
