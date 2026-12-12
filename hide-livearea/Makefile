# Optional kernel plugin: hides LiveArea while ReturnToLauncher returns to a
# launcher. Build: make -> build/return-to-launcher-hide-livearea.skprx and
# build/stubs/libRtlHideLiveArea_stub_weak.a (linked by ../plugin).
TARGET = return-to-launcher-hide-livearea
BUILD  = build
PREFIX = arm-vita-eabi
CC     = $(PREFIX)-gcc
CFLAGS = -Wl,-q -Wall -Wextra -O2 -nostartfiles -nostdlib
# Kernel code runs inside other programs' calls (the launch hook runs in the
# launcher's): it must not touch the VFP/NEON registers, which hold that
# program's values (1.8-dev2 zeroed a timer with NEON and restarted the Vita
# at every game launch).
CFLAGS += -mgeneral-regs-only
LIBS   = -lSceIofilemgrForDriver_stub -ltaihenForKernel_stub -ltaihenModuleUtils_stub -lSceThreadmgrForDriver_stub -lSceSysclibForDriver_stub \
         -lSceCtrlForDriver_stub -lSceProcEventForDriver_stub -lSceSysmemForDriver_stub -lSceRegMgrForDriver_stub -lgcc
STUBS  = $(BUILD)/stubs/libRtlHideLiveArea_stub_weak.a

all: $(BUILD)/$(TARGET).skprx $(STUBS)

$(BUILD):
	mkdir -p $@

$(BUILD)/$(TARGET).skprx: $(BUILD)/$(TARGET).velf
	vita-make-fself -c $< $@

$(BUILD)/$(TARGET).velf: $(BUILD)/$(TARGET).elf exports.yml
	vita-elf-create -e exports.yml $< $@

$(BUILD)/$(TARGET).elf: main.c menu.c menu_layers.h menu/menu_layers_en.h hide_livearea.h | $(BUILD)
	$(CC) $(CFLAGS) $< $(LIBS) -o $@

$(STUBS): $(BUILD)/$(TARGET).elf exports.yml
	vita-elf-export k $< exports.yml $(BUILD)/exports_out.yml
	rm -rf $(BUILD)/stubs
	vita-libs-gen $(BUILD)/exports_out.yml $(BUILD)/stubs
	$(MAKE) -C $(BUILD)/stubs

clean:
	rm -rf $(BUILD)

.PHONY: all clean
