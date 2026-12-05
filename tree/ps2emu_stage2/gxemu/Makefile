CC			:= ppu-gcc
CXX			:= ppu-g++
LD			:= ppu-ld 
OBJCOPY		:= ppu-objcopy
OBJDUMP		:= ppu-objdump
AR 			:= ppu-ar
STRIP		:= ppu-strip
INCLUDE		=  ../common ../../ps2emu/include ../../lv2/include ../../lv1/include ../../debug/include
INCLUDE		+= $(PS3DEV)/ppu/ppu/include
LIBSDIR     =
LIBS        =
BUILD_TYPE  = release
OUTPUT		= ps2gxemu_stage2.bin

CFLAGS = -ffunction-sections -fdata-sections -O2 -m64 -fno-builtin -fno-exceptions \
			   -O2 -Wall -Wno-strict-aliasing $(foreach dir,$(INCLUDE),-I$(dir)) \
			   -DPS2EMU -DPS2GXEMU -DFIRMWARE_CEX -ffreestanding 
CFLAGS += --std=gnu99 -mno-pltseq -fno-strict-aliasing -mno-altivec -mno-vsx -msoft-float

ifeq ($(BUILD_TYPE), debug)
CFLAGS += -DDEBUG
endif

ifeq ($(BUILD_TYPE), release)
endif

LDFLAGS= -T ldscript.ld -nostartfiles -nostdlib -nodefaultlibs -Wl,-static -Wl,-s -L. $(foreach dir,$(LIBSDIR),-L$(dir)) $(LIBS) \
	-Wl,--gc-sections -Wl,-Map=ps2gxemu_stage2.map

OBJS = start.o crt0.o main.o ../../ps2emu/src/libc.o ../../ps2emu/src/libc_c.o ../../ps2emu/src/memory.o ../../ps2emu/src/io.o \
	../../ps2emu/src/vuart.o ../../ps2emu/src/patch.o 

ifeq ($(BUILD_TYPE), debug)
OBJS += ../../lv1/src/hvcall.o ../../lv1/src/device.o ../../debug/src/debug.o ../../debug/src/printf.o 
endif

# --- PlayStation Prism S36 (LR gates). LR_GATE=0 builds stock Cobra. PRISM-WIRING-3 ---
LR_GATE ?= 0
ifneq ($(LR_GATE),0)
CFLAGS += -DPRISM_LR=$(LR_GATE) -I../prism -fno-delete-null-pointer-checks
OBJS += ../prism/lr_main.o ../prism/lr_log.o ../prism/lr_probe.o
ifeq ($(LR_GATE),5)
# gate 5 makes no hypercall at all: no UDP mirror, no lv1 wrappers (and it needs the room)
ifeq ($(LR_OPL),1)
# OPL for Prism (lr/opl/DESIGN.md): the card window instead of the file system and card layer
CFLAGS += -DLR_OPL=1
ifeq ($(LR_OPL_TRACE),1)
# G2 diagnosis build (11-28): every PS2 read past the carrier recorded in /dev_hdd0/tmp/prism_opl_trace.bin
CFLAGS += -DLR_OPL_TRACE=1
endif
OBJS += ../prism/lr_hc.o ../prism/lr_usb.o ../prism/lr_opl.o
# 12-01: the read-only USB census (prism/lr_usbcen.c) in every OPL build
# 12-03: LR_CEN=0 leaves it out (with it the GSM build does not fit the 64 KB window: the GSM / Screen test helper)
ifneq ($(LR_CEN),0)
CFLAGS += -DLR_CEN=1
OBJS += ../prism/lr_usbcen.o
endif
# 12-03 night: LR_HS_ONLY=1 keeps only lr_usbcen.c's prism_hs watcher (the headset diagnostic helper; no census)
ifeq ($(LR_HS_ONLY),1)
CFLAGS += -DLR_HS_ONLY=1
endif
# 12-04: LR_AU_PROBE=1 (with LR_HS_ONLY) adds the game-audio probes R0..R5 (lr_usbcen.c au_probe): a probe build only
ifeq ($(LR_AU_PROBE),1)
CFLAGS += -DLR_AU_PROBE=1
endif
# 12-04: LR_GA=1 (with LR_HS_ONLY) adds the game-audio copier (lr_usbcen.c ga_*: the OHCI walker hooked at entry,
# SPE1 LS staging structs -> prism_hs's PRISMGA1 ring). Approved by a session 12-04 under #if LR_GA in lr_opl.c
ifeq ($(LR_GA),1)
CFLAGS += -DLR_GA=1
endif
# 12-04 night: LR_MV=1 (with LR_GA) adds the headset levels line in the emulator's PS-button menu (lr_usbcen.c mv_*:
# the string getter and the menu tick hooked at entry)
ifeq ($(LR_MV),1)
CFLAGS += -DLR_MV=1
endif
# 12-04 night: LR_PD_PROBE=1 (with LR_HS_ONLY, not LR_GA) appends 11 emulator words to each "pd" ring record (the USB
# pass-through's IOP-pause counter / state word / model flags: re_notes/gxemu_usb_passthrough_stall_2026-12-04.md s7)
ifeq ($(LR_PD_PROBE),1)
CFLAGS += -DLR_PD_PROBE=1
endif
# G10f (11-29): GSM / Screen settings on the E01 (prism/lr_gsm.c) in every gx OPL build; LR_GSM_LOG=1 adds the bench
# record and trigger keys. (A shipped E01 helper with it waits for its console gate.) G12 (11-30): LR_GSM=0 leaves it
# out (the E01 helper that ships before G10f's console run).
ifneq ($(LR_GSM),0)
CFLAGS += -DLR_GSM=1
OBJS += ../prism/lr_gsm.o
ifeq ($(LR_GSM_LOG),1)
CFLAGS += -DLR_GSM_LOG=1
endif
endif
else
OBJS += ../prism/lr_hc.o ../prism/lr_usb.o ../prism/lr_fs.o ../prism/lr_card.o
# 2026-11-29 (0.86 start-block capture, lr_main.c blk_try): the card-game helper had no room for it
# (gxemu: 8 bytes before .toc's ALIGN(256)). Prism's own objects drop their traceback tables, debugger
# metadata after each function that nothing reads at run time (-mtraceback=no). Cobra's objects and the
# LR_OPL builds are unchanged (byte-identical).
$(filter ../prism/%,$(OBJS)): CFLAGS += -mtraceback=no
endif
else
OBJS += ../prism/lr_net.o ../../lv1/src/hvcall.o ../../lv1/src/device.o
endif
ifeq ($(LR_GATE),3)
OBJS += ../prism/lr_ehci.o
endif
endif

all: $(OUTPUT)
	@cp $(OUTPUT) ../../../BIN	
	@rm -f *.o *.elf *.map ../../ps2emu/src/*.o ../../lv1/src/*.o ../../debug/src/*.o

objdump: $(OUTPUT)
	$(OBJDUMP) -D -EB -b binary -m powerpc:common64 $(OUTPUT)

%.bin: %.elf
	$(OBJCOPY) -O binary $< $@
	
ps2gxemu_stage2.elf: $(OBJS) ldscript.ld
	$(CC) $(LDFLAGS) -o $@ $(OBJS)

%.o: %.S
	$(CC) $(CFLAGS) -c -o $@ $<

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	@echo -e "\e[1;32mCleaning gxemu...\e[0m"
	@rm -f *.o *.elf *.bin *.map ../../ps2emu/src/*.o ../../lv1/src/*.o ../../debug/src/*.o
