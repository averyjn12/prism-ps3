# prism_bd (OPL for Prism, OPL-G2). Built inside an OPL tree as modules/prism_bd (lr/opl/build_opl_prism.sh).
IOP_BIN  = prism_bd.irx
IOP_OBJS = prism_bd.o imports.o
IOP_CFLAGS += $(PRISM_BD_CFLAGS)

IOP_INCS += -I../../include/

include $(PS2SDK)/Defs.make
include ../Rules.bin.make
include $(PS2SDK)/samples/Makefile.iopglobal
