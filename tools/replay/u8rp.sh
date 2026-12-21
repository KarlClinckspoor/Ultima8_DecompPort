#!/bin/bash
# Runs Ultima 8's replay build in DOSBox-X (tests/replay/README.md).
#   u8rp.sh record SCRIPT OUT    types and clicks SCRIPT (a file of keyfeed.py's entries), headless
#   u8rp.sh replay REC OUT       replays REC, headless
#   u8rp.sh play OUT             a window, to play by hand; Shift-F9 ends the recording. The arrow keys
#                                walk (Shift runs, Ctrl steps): keyfeed.py's ARROWS.COM
#   u8rp.sh watch REC OUT        replays REC in a window, at the game's speed and with its sound
#   u8rp.sh film REC OUT         replays REC, headless and fast, into OUT/film.mp4: the game's own pace, with
#                                its sound and music (film.py; needs ffmpeg)
# OUT, a new folder, gets a copy of the game in OUT/G, with RECORD.OUT and STATE.OUT there after.
# play and watch give the music to FluidSynth with the General MIDI soundfont SOUNDFONT (default
# /usr/share/sounds/sf2/default-GM.sf2); without that file there are only the digital sounds.
# SAVES, a folder a run left (its OUT): the new run starts with that run's saved games and GAMEDAT.
# Environment: U8_GAMEDATA (the English game's folder), BIN (the folder build.py --replay wrote;
# default build/replay), CYC (cycles), LIMIT (seconds, headless; 600), and three of replay.c's own:
# CK=n (hex: a checkpoint every n clock ticks, a power of 2; 400), FULL=lo,hi (hex clock range: its
# periodic checkpoints are full dumps, with the screen: screens.py draws them), and TRACE=lo,hi (hex clock range:
# every hook call in it to TRACE.OUT, with its caller).
set -e
H=$(cd "$(dirname "$0")" && pwd); R=$H/../..; BIN=${BIN:-$R/build/replay}
mode=$1; arg=$2; D=$3; [ "$mode" != play ] || D=$2
case $mode in play|record|replay|watch|film) ;; *) sed -n '2,/^set/{/^set/!p}' "$0"; exit 2;; esac
[ -n "$D" ] && [ ! -e "$D" ] || { echo "OUT must be a new folder: '$D'"; exit 2; }
[ -d "$U8_GAMEDATA/STATIC" ] || { echo "U8_GAMEDATA is not the game's folder: '$U8_GAMEDATA'"; exit 2; }
[ "$mode" = play ] || [ -f "$arg" ] || { echo "no file '$arg'"; exit 2; }
mkdir -p "$D"; D=$(cd "$D" && pwd)
cp -r "$U8_GAMEDATA" "$D/G"; chmod -R u+w "$D/G"
cp "$BIN/U8RP.EXE" "$D/G/"; cp "$BIN/UNKCOFF.DAT" "$D/G/USECODE/"
if [ -n "$SAVES" ]; then
  [ -d "$SAVES/G/SAVEGAME" ] || { echo "SAVES is not a run's folder: '$SAVES'"; exit 2; }
  rm -rf "$D/G/SAVEGAME" "$D/G/GAMEDAT"; cp -r "$SAVES/G/SAVEGAME" "$SAVES/G/GAMEDAT" "$D/G/"
fi
feed=
case $mode in replay|watch|film) cp "$arg" "$D/G/REPLAY.IN";; esac
[ "$mode" != record ] || { python3 "$H/keyfeed.py" "$D/G/KF.COM" --mode bios --keys "$(sed 's/#.*//' "$arg")"; feed=KF.COM; }
[ "$mode" != play ] || { python3 "$H/keyfeed.py" "$D/G/ARROWS.COM" --mode arrows; feed=ARROWS.COM; }
conf=$(cat "$R/tests/replay/dosbox-x.conf")
[ -z "$CYC" ] || conf=${conf/cycles=fixed 60000/cycles=fixed $CYC}
window=; case $mode in play|watch) window=1;; esac
if [ -n "$window" ]; then
  conf=${conf/turbo=true/turbo=false}; conf=${conf/nosound=true/nosound=false}
  [ "$mode" != play ] || conf=${conf/autolock=false/autolock=true}
  SOUNDFONT=${SOUNDFONT:-/usr/share/sounds/sf2/default-GM.sf2}
  [ ! -f "$SOUNDFONT" ] || conf=${conf/mididevice=none/mididevice=fluidsynth
fluid.soundfont=$SOUNDFONT}
fi
if [ "$mode" = film ]; then
  : > "$D/midi.raw"             # DOSBox-X's OSS device opens a file that exists, and writes each MIDI byte
  conf=${conf/mididevice=none/mididevice=oss
midiconfig=$D/midi.raw}
fi
cat > "$D/d.conf" <<C
$conf
[autoexec]
mount c "$D/G"
c:
${CK:+set UWRPCK=$CK}
${FULL:+set UWRPFULL=$FULL}
${TRACE:+set UWRPTRACE=$TRACE}
$([ "$mode" != film ] || echo set U8RPFILM=1)
$feed
U8RP.EXE > OUT.TXT
exit
C
cd "$D"
if [ -n "$window" ]; then dosbox-x -conf d.conf > log.txt 2>&1 || true
elif [ "$mode" = film ]; then
  SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL "${LIMIT:-7200}" dosbox-x -conf d.conf -nomenu > log.txt 2>&1 &
  pid=$!
  python3 "$H/film.py" "$D/G" "$D/film.mp4" --midi "$D/midi.raw" --pid $pid || { kill -KILL $pid 2>/dev/null || true; exit 1; }
  wait $pid || echo "DOSBox-X ended with $?"
  rm -f G/FILM.*
else SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL "${LIMIT:-600}" dosbox-x -conf d.conf -nomenu > log.txt 2>&1 || echo "DOSBox-X ended with $?"; fi
[ -f G/STATE.OUT ] || { echo "no dump:"; cat G/OUT.TXT; exit 1; }
ls -l G/*.OUT
