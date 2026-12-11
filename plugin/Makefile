# ReturnToLauncher plugin. Build: make  ->  build/return-to-launcher.suprx
TARGET = return-to-launcher
BUILD  = build
PREFIX = arm-vita-eabi
CC     = $(PREFIX)-gcc
VERSION := $(shell cat ../VERSION)
CFLAGS = -Wl,-q -Wall -Wextra -O2 -nostartfiles -nostdlib -DRTL_VERSION='"$(VERSION)"'
ifdef AUDIO_PROBE
CFLAGS += -DRTL_AUDIO_PROBE
PROBE_LIBS = -lSceAudio_stub
endif
ifdef FONT_PROBE
CFLAGS += -DRTL_FONT_PROBE
PROBE_LIBS = -lSceSysmem_stub
endif
HIDE   = ../hide-livearea
LIBS   = -L$(HIDE)/build/stubs -lRtlHideLiveArea_stub_weak -lSceVshBridge_stub -lSceAppMgr_stub -lSceCtrl_stub -lSceTouch_stub -lSceIofilemgr_stub -lSceLibKernel_stub \
         -lSceKernelThreadMgr_stub -lSceProcessmgr_stub -ltaihen_stub -lSceSysmem_stub -lSceRegistryMgr_stub -lSceKernelModulemgr_stub $(PROBE_LIBS) -lgcc

all: $(BUILD)/$(TARGET).suprx

$(HIDE)/build/stubs/libRtlHideLiveArea_stub_weak.a:
	$(MAKE) -C $(HIDE)

$(BUILD):
	mkdir -p $@

$(BUILD)/$(TARGET).suprx: $(BUILD)/$(TARGET).velf
	vita-make-fself -c $< $@

$(BUILD)/$(TARGET).velf: $(BUILD)/$(TARGET).elf exports.yml
	vita-elf-create -e exports.yml $< $@

$(BUILD)/$(TARGET).elf: main.c lockscreen.c menu_art.c menu_draw.c png.c ../hide-livearea/menu_layers.h default_config.h ../VERSION $(HIDE)/hide_livearea.h $(HIDE)/build/stubs/libRtlHideLiveArea_stub_weak.a | $(BUILD)
	$(CC) $(CFLAGS) $< $(LIBS) -o $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean
