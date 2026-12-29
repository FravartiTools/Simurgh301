#!/bin/bash
# Builds in min/ the libraries shipped with the program: only what is needed (no X11, Wayland, PulseAudio...).
# Needs: gcc/g++-arm-linux-gnueabihf, cmake, ninja, autoconf, automake, libtool, git, curl
set -e; B=$(cd "$(dirname "$0")" && pwd); mkdir -p $B/min; cd $B/min; O=$PWD/out; H=arm-linux-gnueabihf
export CFLAGS="-O2 -mcpu=cortex-a17 -mfpu=neon-vfpv4 -mfloat-abi=hard"
get() { [ -d $3 ] || git clone -q --depth 1 -b $2 https://github.com/$1 $3; }
get libsdl-org/SDL release-2.30.0 SDL; get libsdl-org/SDL_ttf release-2.22.0 SDL_ttf
get freetype/freetype VER-2-13-3 freetype; get alsa-project/alsa-lib v1.2.11 alsa-lib
cat > tc.cmake <<T
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR armv7l)
set(CMAKE_C_COMPILER $H-gcc)
set(CMAKE_CXX_COMPILER $H-g++)
set(CMAKE_FIND_ROOT_PATH $O)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
T
C="-DCMAKE_TOOLCHAIN_FILE=$PWD/tc.cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$O -DCMAKE_INSTALL_LIBDIR=lib -G Ninja"
(cd alsa-lib; autoreconf -fi; ./configure --host=$H --prefix=$O --disable-python --disable-topology --disable-ucm --disable-old-symbols --with-configdir=/usr/share/alsa; make -j3; make -C src install; make -C include install)
cmake -S freetype -B b/ft $C -DBUILD_SHARED_LIBS=ON -DFT_DISABLE_ZLIB=ON -DFT_DISABLE_BZIP2=ON -DFT_DISABLE_PNG=ON -DFT_DISABLE_HARFBUZZ=ON -DFT_DISABLE_BROTLI=ON; ninja -C b/ft install
OFF=; for x in X11 WAYLAND KMSDRM RPI VIVANTE OPENGL OPENGLES VULKAN PULSEAUDIO PIPEWIRE JACK OSS SNDIO ESD NAS ARTS LIBSAMPLERATE JOYSTICK HAPTIC HIDAPI SENSOR DBUS IBUS LIBUDEV STATIC TEST; do OFF="$OFF -DSDL_$x=OFF"; done
cmake -S SDL -B b/sdl $C -DSDL_SHARED=ON -DSDL_UNIX_CONSOLE_BUILD=ON -DSDL_ALSA=ON -DSDL_ALSA_SHARED=ON -DSDL_DISKAUDIO=ON $OFF; ninja -C b/sdl install
cmake -S SDL_ttf -B b/ttf $C -DBUILD_SHARED_LIBS=ON -DSDL2TTF_HARFBUZZ=OFF -DSDL2TTF_VENDORED=OFF -DSDL2TTF_SAMPLES=OFF -DCMAKE_PREFIX_PATH=$O; ninja -C b/ttf install
# FFTW: the official package ships the one from Ubuntu (libfftw3-single3 3.3.10-1ubuntu3, armhf); here it is built from source
if [ ! -f $O/lib/libfftw3f.so.3 ]; then
    [ -f fftw.tgz ] || curl -fsSLo fftw.tgz ${FFTW_URL:-https://www.fftw.org/fftw-3.3.10.tar.gz}
    mkdir -p fftw && tar xzf fftw.tgz -C fftw --strip-components=1
    (cd fftw; ./configure --host=$H --prefix=$O --enable-float --enable-neon --enable-shared --disable-static --disable-fortran --disable-doc; make -j3 install)
fi
# Compiler libraries: glibc, libstdc++, libgcc
L=$B/min/lib; rm -rf $L; mkdir -p $L; S=/usr/$H/lib
for f in ld-linux-armhf.so.3 libc.so.6 libm.so.6 libstdc++.so.6 libgcc_s.so.1; do cp -L $S/$f $L/; done
for f in libSDL2-2.0.so.0 libSDL2_ttf-2.0.so.0 libfreetype.so.6 libasound.so.2 libfftw3f.so.3; do cp -L $O/lib/$f $L/; done
$H-strip --strip-unneeded $L/lib{SDL2,SDL2_ttf}-2.0.so.0 $L/lib{freetype.so.6,asound.so.2,fftw3f.so.3}
