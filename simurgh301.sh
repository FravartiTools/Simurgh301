#!/bin/sh
# Simurgh301 (Fravarti Tools): the ER-301, Stolmine fork, on the MPC Live, Live II, X and One, from the Launchers page of MPC OS 3.11.
# Stops the MPC app, runs Simurgh301 from RAM and in the end, whatever happens, restarts the MPC app.

D="${AZ0X_SCRIPT_SRCDIR:-$(cd "$(dirname "$0")" && pwd)}"
R=/tmp/er301
LOCK=/tmp/er301.lock
VERSION="1.0 beta 8"
MODEL="$(tr -d '\0' </sys/firmware/devicetree/base/inmusic,product-code 2>/dev/null)"

if ! mkdir "$LOCK" 2>/dev/null; then
    P="$(cat "$LOCK/pid" 2>/dev/null)"
    [ -n "$P" ] && [ -d "/proc/$P" ] && exit 0
fi
echo $$ >"$LOCK/pid"

# The log lives in RAM and is copied to the drive now and then and at the end: no file stays open there.
rm -rf "$R"; mkdir -p "$R"
[ -f "$D/simurgh301.log" ] && mv -f "$D/simurgh301.log" "$D/simurgh301-previous.log"     # starting again by mistake does not lose the last one
exec >"$R/log" 2>&1
echo "Simurgh301 $VERSION launcher, $(date), model $MODEL, kernel $(uname -r) $(uname -m)"

# The log may be sent to us or posted in public: no names of drives, and no names of computers and phones connected by network.
# They become "drive 1", "drive 2"... The internal Akai drives have the same name on every machine and stay.
hide_names() {
    for f in /media/*; do
        n="${f##*/}"
        case "$n" in az0*-internal* | acvs* | '*') continue ;; esac
        grep -qxF -- "$n" "$R/drives" 2>/dev/null || printf '%s\n' "$n" >>"$R/drives"
    done
    [ -f "$R/drives" ] || : >"$R/drives"
    # The longest names first: one can be the beginning of another. In /proc/mounts a space is \040
    I=0
    while IFS= read -r n; do
        I=$((I + 1)); e="$(printf '%s' "$n" | sed 's/[][\\.*^$|(){}+?]/\\&/g')"
        printf '%s s|/media/%s|/media/drive %s|g\n' "${#n}" "$e" "$I" "${#n}" "$(printf '%s' "$e" | sed 's/ /\\\\040/g')" "$I"
    done <"$R/drives" | sort -rn | cut -d' ' -f2- >"$R/names.sed"
    echo 's/(midi: )"[^"]*"( net:)/\1"NETWORK"\2/' >>"$R/names.sed"
}
save_log() { hide_names; sed -E -f "$R/names.sed" "$R/log" >"$D/simurgh301.log" 2>/dev/null || cp "$R/log" "$D/simurgh301.log"; }

leave() { cd /; save_log; sync; rm -rf "$LOCK" "$R"; exit "$1"; }

# Live, Live II, X, X SE, One, One+ and Key 37. The Force (ADA2) is in the code, but waits for a full test
case "$MODEL" in
ACV8) CARD=hw:CARD=Audio,DEV=0 ;;
ACVB | ACV5 | ACV5S | ACVA | ACVA2 | ACVR) CARD=auto ;;
*)
    echo "this model is not supported yet: the MPC app stays open"
    leave 0
    ;;
esac

# VPC is already running: two programs would fight over screen and audio.
V="$(cat /tmp/vpc-launcher.lock/pid 2>/dev/null)"
if [ -n "$V" ] && [ -d "/proc/$V" ]; then echo "VPC is running: not starting"; leave 0; fi

for f in boot pack.bin; do [ -f "$D/$f" ] || { echo "$f is missing: copy the whole folder again"; leave 1; }; done
[ ! -d "$D/home/rear" ] && [ -d "$D/home/rear.old" ] && mv "$D/home/rear.old" "$D/home/rear"
# Up to version 53 this was MPC301, in the folder ER301: its projects, sounds and settings move here, once. On the same drive it is only a rename.
OLD="$D/../ER301"
if [ ! -d "$D/home/front" ] && [ -d "$OLD/home/front" ]; then
    rmdir "$D/home/rear" "$D/home" 2>/dev/null
    if [ ! -e "$D/home" ] && mv "$OLD/home" "$D/home"; then
        for f in rotation.txt touch.txt; do [ -f "$OLD/$f" ] && [ ! -f "$D/$f" ] && cp "$OLD/$f" "$D/$f"; done
        echo "Your projects, sounds and settings are now in Simurgh301/home. This folder is no longer needed: you can delete it." >"$OLD/MOVED TO Simurgh301.txt"
        sync
        echo "home moved here from the ER301 folder"
    else
        echo "the home of the ER301 folder could NOT be moved: starting with an empty one"
    fi
fi
mkdir -p "$D/home/front" "$D/home/rear"
# If the last start crashed while it was opening the project, before playing anything, it would crash again for ever:
# the project is put aside in home/front/Projects, whole, and this time we start with an empty one.
L="$D/simurgh301.log"
if grep -aq "finished, code 1[2-4][0-9]," "$L" 2>/dev/null; then
    cp "$L" "$D/simurgh301-crash.log"
    if ! grep -aq "live: audio, average" "$L"; then
        W="$D/home/front"
        N="$W/Projects/After a crash"; I=2
        while [ -e "$N" ]; do N="$W/Projects/After a crash $I"; I=$((I + 1)); done
        mkdir -p "$N"
        for f in sequencer mixer sampler midi audio bezier fogg cv scales; do [ -f "$W/$f.txt" ] && mv "$W/$f.txt" "$N/$f.txt"; done
        [ -f "$W/Projects/current.txt" ] && mv "$W/Projects/current.txt" "$N/was-open.txt"
        : >"$W/put-aside.txt"
        sync
        echo "the last start crashed while opening the project: it is now in $N, starting empty"
    fi
fi
# Projects from version 5: keep a copy, later versions rewrite them in the new format.
S="$D/home/front/sequencer"
if [ -f "$S.txt" ] && [ ! -f "$S-v5.txt" ] && grep -q "^GROOVE 1" "$S.txt"; then cp "$S.txt" "$S-v5.txt"; fi
cp "$D/boot" "$R/boot" && chmod 755 "$R/boot" || { echo "copy to RAM failed"; leave 1; }
[ -f "$D/rotation.txt" ] && export ER301_LIVE_ROTATION="$(tr -dc 0-9 <"$D/rotation.txt")"
[ -f "$D/touch.txt" ] && export ER301_TOUCH_ROTATION="$(tr -dc 0-9 <"$D/touch.txt")"

# Settings and installed packages live in RAM and go back to the drive.
# If the packages changed, a new copy is written and then swapped in: uninstalled packages really go away
# and a power cut half way does not leave a damaged folder. Otherwise only the changed files are copied.
H="$D/home"
save_rear() {
    : >"$R/stamp.new"
    rm -rf "$H/rear.new" "$H/rear.old"
    cp -R "$R/rear" "$H/rear.new" || { echo "settings NOT saved: is the drive full?"; rm -rf "$H/rear.new"; return 1; }
    sync
    mv "$H/rear" "$H/rear.old" && mv "$H/rear.new" "$H/rear" && rm -rf "$H/rear.old" && sync && mv "$R/stamp.new" "$R/stamp"
}
packages_changed() { [ "$(cat "$R"/rear/v*/meta/packages.db 2>/dev/null)" != "$(cat "$H"/rear/v*/meta/packages.db 2>/dev/null)" ]; }

# Copies the files newer than $R/stamp and removes those gone from the changed folders. $1 = relative folder
CHANGED=0
save_changed() {
    if [ "$R/rear$1" -nt "$R/stamp" ]; then
        for f in "$H/rear$1"/*; do
            [ -e "$f" ] && [ ! -e "$R/rear$1/${f##*/}" ] && rm -rf "$f" && CHANGED=$((CHANGED + 1))
        done
    fi
    for f in "$R/rear$1"/*; do
        n="$1/${f##*/}"
        if [ -d "$f" ]; then
            [ -d "$H/rear$n" ] || mkdir "$H/rear$n" || return 1
            save_changed "$n" || return 1
        elif [ -f "$f" ] && { [ "$f" -nt "$R/stamp" ] || [ ! -e "$H/rear$n" ]; }; then
            cp "$f" "$H/rear.tmp" && mv "$H/rear.tmp" "$H/rear$n" || return 1
            CHANGED=$((CHANGED + 1))
        fi
    done
    return 0
}
save_settings() {
    if packages_changed || [ -f "$R/newcore" ] || [ ! -d "$H/rear" ] || [ ! -f "$R/stamp" ]; then
        save_rear && echo "packages and settings saved"
    elif save_changed ""; then
        [ $CHANGED = 0 ] || sync
        echo "settings saved, $CHANGED files changed"
    else
        echo "settings NOT saved: is the drive full?"
    fi
}

APP= WATCH=
restore() {
    trap - EXIT INT TERM
    [ -n "$APP" ] && kill -9 "$APP" 2>/dev/null
    [ -f "$R/ok" ] && save_settings
    echo "restarting the MPC app, $(date)"
    # The MPC app first, then the cleaning up: no reason to keep it waiting
    systemctl --no-block start acvs.service
    cd /
    save_log
    exec >/dev/null 2>&1
    sync
    rm -rf "$LOCK" "$R"
}

echo "stopping the MPC app"
sync
trap restore EXIT
trap 'exit 1' INT TERM
systemctl stop acvs.service
echo "MPC app: $(systemctl is-active acvs.service)"
command -v az0x-splashctl >/dev/null 2>&1 && az0x-splashctl drop-display

# Splash screen and copy of the program to RAM
"$R/boot" "$D/pack.bin" "$R" "$D/home/splash.png" "$D/art/splash.png" || { echo "startup failed, code $?"; exit 1; }
cp -R "$D/home/rear" "$R/rear"
# STEMS: a separate program, started only when it is needed
[ -f "$D/stems/simurgh-stems" ] && cp "$D/stems/simurgh-stems" "$R/" && chmod 755 "$R/simurgh-stems"
: >"$R/stamp"
# "core" package: installed the first time and whenever its version changes
for p in "$R"/packages/*.pkg; do
    n="${p##*/}.$(cat "$R/packages/build.txt" 2>/dev/null)"
    [ -f "$R/rear/$n.ok" ] || { rm -f "$R"/rear/*.ok "$R/rear/installed"; cp "$p" "$R/rear/" && touch "$R/rear/$n.ok" "$R/newcore"; }
done
cat >"$R/emu.config" <<EOF
XROOT $R/app/xroot
REAR_ROOT $R/rear
REAR_PRESENT true
FRONT_ROOT $R/front
FRONT_PRESENT true
EOF
ln -s "$D/home/front" "$R/front"
cat /proc/asound/cards
for f in /proc/asound/card*/stream*; do echo "== $f"; cat "$f"; done 2>/dev/null
free
echo "drives:"; grep -E " /(media|mnt|sdcard|data)" /proc/mounts
for b in /sys/block/sd*; do [ -e "$b/queue/rotational" ] && echo "drive ${b##*/}: $(cat "$b/device/vendor" "$b/device/model" 2>/dev/null | tr -s ' \n' ' ') $([ "$(cat "$b/queue/rotational")" = 1 ] && echo "hard disk, or it does not say" || echo SSD)"; done
echo "network MIDI: $(systemctl is-active az01-network-midi.service 2>/dev/null)"; awk '/^Client +[0-9]/ { net = /User/ && !/JUCE/; if (net) sub(/"[^"]*"/, "\"...\"") } /^ +Port/ && net { sub(/"[^"]*"/, "\"...\"") } /^Client +[0-9]|^ +Port/' /proc/asound/seq/clients 2>/dev/null
echo "ready, $(date)"

export HOME="$R" ER301_VERSION="$VERSION" ER301_ART="$D/art" ER301_SPLASH="$R"
export ER301_LIVE=1 ER301_LIVE_ALIVE="$R/alive" ER301_LIVE_GROOVE="$D/home/front/sequencer.txt"
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=alsa AUDIODEV=plughw:CARD=Audio,DEV=0
export ER301_STEMS="$D/stems"
export ER301_PCM=$CARD ER301_MODEL=$MODEL
export ALSA_CONFIG_DIR="$R/share/alsa" ALSA_CONFIG_PATH="$R/share/alsa/alsa.conf"
cd "$R/app"
echo 0 >"$R/alive"
# --guard: the internal Akai drives are read only for the app, and the settings of the machine are hidden from it
"$R/boot" --guard "$D" "$R/lib/ld-linux-armhf.so.3" --library-path "$R/lib" "$R/app/er301" -c "$R/emu.config" &
APP=$!

# Watchdog, in parallel: if the program shows no sign of life for 20 seconds it is closed.
watch() {
    OLD=x; STILL=0; TICK=0; LOGGED=0; LASTDB=
    while kill -0 $APP 2>/dev/null; do
        sleep 2
        [ -f "$R/quit" ] && return
        NOW="$(cat "$R/alive" 2>/dev/null)"
        if [ "$NOW" = "$OLD" ]; then STILL=$((STILL + 2)); else STILL=0; OLD="$NOW"; fi
        if [ $STILL -ge 20 ]; then echo "program frozen: closing it"; kill -9 $APP; return; fi
        # Every 30 seconds: log and newly installed packages to the drive, in case the power goes off without exiting
        # Never while music is playing: on some machines every write to the drive is a click in the sound
        TICK=$((TICK + 1))
        case "$NOW" in *playing) continue ;; esac
        if [ $TICK -ge 15 ]; then
            TICK=0
            : >"$R/writing"
            N="$(wc -c <"$R/log")"
            if [ "$N" != "$LOGGED" ]; then LOGGED="$N"; save_log; sync; fi
            # Packages are saved once the list has been still for one round: writing to the drive
            # while another one is being installed freezes the screen for several seconds.
            DB="$(cat "$R"/rear/v*/meta/packages.db 2>/dev/null)"
            if packages_changed && [ "$DB" = "$LASTDB" ]; then save_rear; fi
            LASTDB="$DB"
            rm -f "$R/writing"
        fi
    done
}
watch &
WATCH=$!
wait $APP
CODE=$?
: >"$R/quit"
echo "Simurgh301 finished, code $CODE, $(date)"
# If the watchdog is writing to the drive let it finish, otherwise stop it now
if [ -f "$R/writing" ]; then wait $WATCH; else kill $WATCH 2>/dev/null; fi
[ $CODE = 0 ] && touch "$R/ok"
