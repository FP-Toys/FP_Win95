NAME = tiny386
T386 = tiny386_src
LTO ?= 0
# 1 = 486 FPU emulation (needs floating point and libm functions)
USE_FPU ?= 0

APP_SRCS = tiny386_fp menu_return

T386_SRCS = i386 i8042 i8254 i8259 ide ini pc misc pci \
	vga vgafont ne2000 i8257 sb16 pcspk adlib
ifneq ($(USE_FPU), 0)
T386_SRCS += fpu
endif

APP_OBJS1 = $(APP_SRCS:%=$(OBJDIR)/app/%.o)
APP_OBJS2 = $(T386_SRCS:%=$(OBJDIR)/t386/%.o)

include ../buildinc.make

APP_CFLAGS += -I$(SYSDIR) -I$(T386) -std=gnu99
APP_CFLAGS += -Wno-unused-parameter -Wno-sign-compare
# no NEON here, main() enables it for the emulator code
APP_CFLAGS += -mfpu=none

# long press on '#' (menu_return.c) watches all key events
LFLAGS += -Wl,--wrap=sys_event

T386_CFLAGS =-I$(T386) -include fp_board.h -DFPDOOM -std=gnu99 -O2 -w
ifneq ($(USE_FPU), 0)
T386_CFLAGS += -DI386_ENABLE_FPU
endif

$(OBJDIR)/t386/%.o: $(T386)/%.c | objdir
	$(call compile_cc,$(T386_CFLAGS))
