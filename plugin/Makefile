# ReturnToLauncher plugin. Build: make  ->  build/return-to-launcher.suprx
TARGET = return-to-launcher
BUILD  = build
PREFIX = arm-vita-eabi
CC     = $(PREFIX)-gcc
VERSION := $(shell cat ../VERSION)
CFLAGS = -Wl,-q -Wall -Wextra -O2 -nostartfiles -nostdlib -DRTL_VERSION='"$(VERSION)"'
LIBS   = -lSceAppMgr_stub -lSceCtrl_stub -lSceTouch_stub -lSceIofilemgr_stub -lSceLibKernel_stub \
         -lSceKernelThreadMgr_stub -lSceProcessmgr_stub -lgcc

all: $(BUILD)/$(TARGET).suprx

$(BUILD):
	mkdir -p $@

$(BUILD)/$(TARGET).suprx: $(BUILD)/$(TARGET).velf
	vita-make-fself -c $< $@

$(BUILD)/$(TARGET).velf: $(BUILD)/$(TARGET).elf exports.yml
	vita-elf-create -e exports.yml $< $@

$(BUILD)/$(TARGET).elf: main.c default_config.h ../VERSION | $(BUILD)
	$(CC) $(CFLAGS) $< $(LIBS) -o $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean
