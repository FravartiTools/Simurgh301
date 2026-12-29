#!/bin/bash
# Rebuilds an ER-301 unit package for the MPC Live.
#   build_pkg.sh <source folder> [make targets...]
# Finished packages go to ./packages-live
set -e; B=$(cd "$(dirname "$0")" && pwd)
SDK=$B/src/s; OUT=$B/packages-live; DIR=$(realpath "$1"); shift
SW=$(python3 -c "import swig,os;print(os.path.join(os.path.dirname(swig.__file__),'data','bin','swig'))"); export SWIG_LIB=$(dirname $(dirname $SW))/share/swig/4.1.1
mkdir -p $OUT; cd "$DIR"
touch $OUT/.start; rm -rf release
make -j3 "$@" ARCH=linux PROFILE=release SDKPATH=$SDK SWIG=$SW \
  CFLAGS.linux="-D_GLIBCXX_USE_CXX11_ABI=0 -Wno-deprecated-declarations -mcpu=cortex-a17 -mfpu=neon-vfpv4 -mfloat-abi=hard -fPIC -include stdint.h"
find . -name "*.pkg" -path "*release*" -newer $OUT/.start -exec cp {} $OUT/ \;
ls -la $OUT
