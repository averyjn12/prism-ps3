# prism_bd, IN-GAME build (OPL for Prism, OPL-G3): ../prism_bd/prism_bd.c with -DPRISM_BD_INGAME (raw drive
# commands; OPL's cdvdman is the disc driver in-game). apply_prism.py copies prism_bd.c in beside this file.
IOP_BIN  = prism_bd_ig.irx
IOP_OBJS = prism_bd.o imports.o
IOP_CFLAGS += -DPRISM_BD_INGAME $(PRISM_BD_CFLAGS)
# 12-04: PRISM_BD_HEARTBEAT=1 (diagnostic builds): a sector read every ~1.5 s while idle, so the PS3 helper keeps logging
ifeq ($(PRISM_BD_HEARTBEAT),1)
IOP_CFLAGS += -DPRISM_BD_HEARTBEAT
endif

IOP_INCS += -I../../include/

include $(PS2SDK)/Defs.make
include ../Rules.bin.make
include $(PS2SDK)/samples/Makefile.iopglobal
