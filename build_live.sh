#!/bin/bash
# Builds Stolmine plus the MPC layer for 32-bit ARM:  ./build_live.sh emu core
set -e; B=$(cd "$(dirname "$0")" && pwd); cd $B/src/s
SW=$(python3 -c "import swig,os;print(os.path.join(os.path.dirname(swig.__file__),'data','bin','swig'))"); export SWIG_LIB=$(dirname $(dirname $SW))/share/swig/4.1.1
L=$B/min/out/lib
F="-D_GLIBCXX_USE_CXX11_ABI=0 -O3 -ftree-vectorize -ffast-math -Wno-unused -include stdint.h -DSDL_DISABLE_IMMINTRIN_H -DSDL_DISABLE_XMMINTRIN_H -DSDL_DISABLE_EMMINTRIN_H -DSDL_DISABLE_PMMINTRIN_H -DSDL_DISABLE_MMINTRIN_H -I$B/min/out/include -I$B/min/out/include/SDL2"
for t in "$@"; do A=(); [ $t = emu ] && A=(LFLAGS="-L$L -Wl,-rpath-link,$L -Wl,--allow-shlib-undefined -Wl,--export-dynamic -Wl,--gc-sections -lSDL2 -lSDL2_ttf -lfftw3f -lasound -lpthread -lm -ldl -lstdc++")
make -j3 $t SWIG=$SW PROFILE=release FIRMWARE_VERSION="$(cat $B/er301-version.txt)" CFLAGS.release="$F" "${A[@]}"; done
