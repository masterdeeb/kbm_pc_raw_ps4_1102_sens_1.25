# OpenOrbis PS4 Toolchain + GoldHEN Plugins SDK Makefile (PS4 FW 11.02)
TOOLCHAIN   := $(OO_PS4_TOOLCHAIN)
GOLDHEN_SDK := $(GOLDHEN_SDK_PATH)

PROJ_NAME   := kbm_pc_raw
TARGET      := $(PROJ_NAME).prx
SRCS        := src/main.cpp
OBJS        := $(SRCS:.cpp=.o)

CXX         := clang++
LD          := ld.lld

CXXFLAGS    := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -O2 -Wall \
               -DFW_1102 -isysroot "$(TOOLCHAIN)" -isystem "$(TOOLCHAIN)/include" \
               -isystem "$(TOOLCHAIN)/include/c++/v1" \
               -I"$(GOLDHEN_SDK)/include" -I"$(TOOLCHAIN)/include/GoldHEN" -Isrc

LDFLAGS     := -m elf_x86_64 -pie --script "$(TOOLCHAIN)/link.x" -e _init --eh-frame-hdr \
               -L"$(TOOLCHAIN)/lib" -L"$(GOLDHEN_SDK)" \
               -lSceLibcInternal -lGoldHEN_Hook -lkernel -lSceSysmodule

CRT_OBJ     := $(wildcard $(GOLDHEN_SDK)/build/crtprx.o)

all: $(TARGET)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(TARGET): $(OBJS)
	$(LD) $(CRT_OBJ) $(OBJS) -o $(PROJ_NAME).elf $(LDFLAGS)
	"$(TOOLCHAIN)/bin/linux/create-fself" -in=$(PROJ_NAME).elf -out=$(PROJ_NAME).oelf --lib=$(TARGET) --paid 0x3800000000000011

clean:
	rm -f $(OBJS) $(PROJ_NAME).elf $(PROJ_NAME).oelf $(TARGET)
