override export LLVM_CONFIG := /usr/bin/llvm-config-18
include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk

2k27loader.elf: main.c ; $(CC) -Wall -O2 -o $@ main.c
