#!/bin/bash
# Builds simurgh-stems for the MPC (32-bit ARM). With "here": for this computer, for the tests
set -e; cd "$(dirname "$0")"
F="-std=gnu++14 -O3 -ffast-math -Wall"
if [ "$1" = here ]; then g++ $F -march=native main.cpp Scnet.cpp -lpthread -o simurgh-stems.here
else arm-linux-gnueabihf-g++ $F -mcpu=cortex-a17 -mfpu=neon-vfpv4 -mfloat-abi=hard -static -s main.cpp Scnet.cpp -Wl,--whole-archive -lpthread -Wl,--no-whole-archive -o simurgh-stems; fi
