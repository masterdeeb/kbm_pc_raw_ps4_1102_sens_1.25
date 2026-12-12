# OpenOrbis PS4 Toolchain + GoldHEN SDK Makefile (PS4 FW 11.02)
TOOLCHAIN := $(OO_PS4_TOOLCHAIN)
GOLDHEN_SDK := $(GOLDHEN_SDK_PATH)

PROJ_NAME := kbm_pc_raw
TARGET    := $(PROJ_NAME).prx
SRCS      := src/main.cpp
OBJS      := $(SRCS:.cpp=.o)

CC        := clang++
LD        := ld.lld

CFLAGS    := -cc1 -triple x86_64-pc-freebsd11-elf -fPIC -O2 -Wall \
             -DFW_1102 -isystem "$(TOOLCHAIN)/include" \
             -isystem "$(TOOLCHAIN)/include/c++/v1" \
             -isystem "$(GOLDHEN_SDK)/include"

LDFLAGS   := -m elf_x86_64 -pie --script "$(TOOLCHAIN)/link.x" \
             -L"$(TOOLCHAIN)/lib" -L"$(GOLDHEN_SDK)/lib" \
             -lSceLibcInternal -lkernel -lScePad -lSceMouse -lSceKeyboard -lSceSysmodule -lGoldHEN_Hook

all: $(TARGET)

%.o: %.cpp
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET): $(OBJS)
	$(LD) $(LDFLAGS) $(OBJS) -o $(PROJ_NAME).elf
	$(TOOLCHAIN)/bin/linux/create-fself -in=$(PROJ_NAME).elf -out=$(TARGET) --lib=$(TARGET)

clean:
	rm -f $(OBJS) $(PROJ_NAME).elf $(TARGET)
