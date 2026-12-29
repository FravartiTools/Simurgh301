#!/bin/bash
# Automatic tests on the PC:  bash tests.sh "auto groove song midi bounce mixer link sampler kit recorder crew bezier fogg autosample"
cd "$(dirname "$0")"; ulimit -s 65536; gcc -O1 -Isrc/s -c src/s/libs/miniz/miniz.c -o /tmp/miniz.o
for t in ${1:-groove mixer sampler kit recorder midi auto}; do g++ -std=c++14 -g -O1 -Wall -Wno-misleading-indentation -fsanitize=${2:-address,undefined} -Isrc/s -Isrc/s/libs/miniz seqcore/tests/${t}_test.cpp src/s/od/{midi,sampler,groove,mixer,scale,synth}/*.cpp /tmp/miniz.o -lpthread -o /tmp/T_$t > /tmp/T_$t.txt 2>&1 & [ $(jobs -r | wc -l) -ge 2 ] && wait -n; done; wait
for t in ${1:-groove mixer sampler kit recorder midi auto}; do grep -E "error|od/groove/Groove.*warning|Engine.*warning" /tmp/T_$t.txt | head; echo "== $t"; timeout 250 /tmp/T_$t 2>&1 | grep -E "FAILED|failed|ERROR|runtime|#[0-6] |WARNING" | head -${3:-14}; done
