# Build Tools for Linux
CC := arm-linux-gnueabihf-gcc -fdiagnostics-color -fmax-errors=5
CPP := arm-linux-gnueabihf-g++ -fdiagnostics-color -fmax-errors=5
OBJCOPY := objcopy
OBJDUMP := objdump
ADDR2LINE := addr2line
LD := arm-linux-gnueabihf-gcc -fdiagnostics-color
AR := arm-linux-gnueabihf-gcc-ar
SIZE := size
STRIP := strip
READELF := readelf
NM := nm
SWIG := $(HOME)/.local/swig-4.2.1/bin/swig
PYTHON := python3
ZIP := zip