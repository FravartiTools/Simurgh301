# Building Simurgh301

Tested on Ubuntu 24.04 (x86-64). The program runs on 32-bit ARM (the Cortex-A17 of the MPC).

    sudo apt install build-essential gcc-arm-linux-gnueabihf g++-arm-linux-gnueabihf cmake ninja-build \
        autoconf automake libtool git curl zip python3-pip fonts-freefont-ttf
    pip install --break-system-packages swig==4.1.1 pillow

    ./build_libs.sh        # libraries, in min/ (downloaded the first time)
    arm-linux-gnueabihf-g++ -O2 -static -include stdint.h boot/boot.cpp src/s/libs/lodepng/lodepng.cpp -o boot/boot && arm-linux-gnueabihf-strip boot/boot
    ./build_live.sh core emu
    stems/build.sh         # simurgh-stems. Copy scnet.stem there too, from the stems folder of the download
    ./pack.sh              # creates OUT/Simurgh301, the folder to copy into Launchers

- `src/s` is the ER-301 (Stolmine fork, commit in `upstream-commit.txt`) with the Simurgh301 additions; `changes.patch` shows what changed in
  the original files. Main additions: `emu/` (screen, pads, audio and MIDI of the MPC), `od/groove` (sequencer), `od/sampler`, `od/mixer`,
  `od/midi`, `od/scale`. Only the folders needed by the real ER-301 module are left out.
- `emu/Model.h` holds everything that differs from one MPC model to another.
- `build_pkg.sh` rebuilds an ER-301 unit package for the MPC.
- `stems` is the separate program that splits a sample into its parts. `convert.py` makes `scnet.stem` from the original weights of SCNet.
- `tests.sh` runs the automatic tests of sequencer, sampler, MIDI and mixer on the PC.
- `share/alsa` is the alsa-lib configuration, taken from Ubuntu.
- The comments in the Simurgh301 additions are in Italian.
