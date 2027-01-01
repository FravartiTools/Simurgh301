#!/bin/bash
# Puts together the Simurgh301 folder to copy into Launchers
set -e; cd "$(dirname "$0")"; P=stage; rm -rf $P OUT; mkdir -p $P/{app,packages} OUT/Simurgh301/source
cp src/s/release/linux-x86_64/emu/emu.elf $P/app/er301; arm-linux-gnueabihf-strip --strip-debug $P/app/er301
cp -r src/s/xroot $P/app/; mkdir -p $P/app/libs/SDL_FontCache/test/fonts; cp src/s/libs/SDL_FontCache/test/fonts/FreeSans.ttf $P/app/libs/SDL_FontCache/test/fonts/
cp -r min/lib share $P/;  cp $(ls -t src/s/release/linux-x86_64/mods/core-*.pkg | head -1) $P/packages/
cksum < $(ls $P/packages/core-*.pkg) | tr -dc 0-9 > $P/packages/build.txt
python3 - <<'P'
import os,struct
from PIL import Image,ImageDraw,ImageFont
F='/usr/share/fonts/truetype/freefont/FreeSans'
im=Image.new('L',(620,200),0); d=ImageDraw.Draw(im); d.text((310,75),'Simurgh301',font=ImageFont.truetype(F+'Bold.ttf',96),fill=255,anchor='mm'); d.text((310,170),'Fravarti Tools - loading',font=ImageFont.truetype(F+'.ttf',28),fill=170,anchor='mm')
files=[os.path.join(r,f) for r,_,fs in os.walk('stage') for f in fs]; files.sort()
with open('OUT/Simurgh301/pack.bin','wb') as o:
    o.write(b'ER3P'+struct.pack('<3I',sum(map(os.path.getsize,files)),*im.size)+im.tobytes())
    for f in files:
        n=f[6:].encode(); x=n in(b'app/er301',b'lib/ld-linux-armhf.so.3'); o.write(struct.pack('<3I',len(n),0o755 if x else 0o644,os.path.getsize(f))+n+open(f,'rb').read())
    o.write(struct.pack('<3I',0,0,0))
b=Image.new('RGBA',(70,70),(0,0,0,0)); d=ImageDraw.Draw(b); d.rounded_rectangle((3,14,67,56),8,outline=(240,176,32,255),width=3); d.text((35,35),'301',font=ImageFont.truetype(F+'Bold.ttf',28),fill=(240,176,32,255),anchor='mm'); b.save('OUT/Simurgh301/button.png')
P
cp boot/boot launcher.json simurgh301.sh BETA-TESTERS.txt README.txt LICENSE.md OUT/Simurgh301/; cp -r licenses art OUT/Simurgh301/
mkdir -p OUT/Simurgh301/stems; cp stems/simurgh-stems stems/scnet.stem OUT/Simurgh301/stems/; cp stems/SCNet-LICENSE.txt OUT/Simurgh301/stems/LICENSE.txt; cp stems/SCNet-LICENSE.txt OUT/Simurgh301/licenses/SCNet.txt
# Complete source: the very files the program is built from, minus what only the real module needs
S=Simurgh301-source; X=$(mktemp -d); mkdir -p $X/$S/src/s $X/$S/boot $X/$S/seqcore
tar c -C src/s --exclude=./.git --exclude=./.claude --exclude=./release --exclude=./core --exclude=./arch/am335x --exclude=./arch/darwin --exclude=./libs/ne10 --exclude=./{pbl,sbl,app,docker,docs,planning,tutorial,tools,tests,testing-assets} --exclude=./mods/{multiout,teletype,txo} . | tar x -C $X/$S/src/s
tar c -C seqcore --exclude=scale_test.cpp tests | tar x -C $X/$S/seqcore; cp boot/boot.cpp boot/guard.h $X/$S/boot/; cp -r share licenses art $X/$S/
mkdir -p $X/$S/stems; cp stems/{main.cpp,Scnet.cpp,Scnet.h,convert.py,build.sh,SCNet-LICENSE.txt} $X/$S/stems/
cp build_live.sh build_libs.sh build_pkg.sh pack.sh tests.sh er301-version.txt launcher.json simurgh301.sh BETA-TESTERS.txt README.txt LICENSE.md BUILDING.md $X/$S/
if [ -d src/s/.git ]; then git -C src/s rev-parse HEAD > $X/$S/upstream-commit.txt; (cd src/s; git diff --diff-filter=M) > $X/$S/changes.patch; else cp upstream-commit.txt changes.patch $X/$S/; fi
mkdir -p OUT/Simurgh301/source; tar czf OUT/Simurgh301/source/$S.tar.gz --owner=0 --group=0 -C $X $S; rm -rf $X
