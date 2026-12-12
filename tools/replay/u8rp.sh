#!/bin/bash
# Runs Ultima 8's replay build in DOSBox-X (tests/replay/README.md).
#   u8rp.sh record SCRIPT OUT    types and clicks SCRIPT (a file of keyfeed.py's entries), headless
#   u8rp.sh replay REC OUT       replays REC, headless
#   u8rp.sh play OUT             a window, to play by hand; Shift-F9 ends the recording. The arrow keys
#                                walk (Shift runs, Ctrl steps): keyfeed.py's ARROWS.COM
# OUT, a new folder, gets a copy of the game in OUT/G, with RECORD.OUT and STATE.OUT there after.
# Environment: U8_GAMEDATA (the English game's folder), BIN (the folder build.py --replay wrote;
# default build/replay), CYC (cycles), LIMIT (seconds, headless; 600), and two of replay.c's own:
# CK=n (hex: a checkpoint every n clock ticks, a power of 2; 400), FULL=lo,hi (hex clock range: its
# periodic checkpoints are full dumps, with the screen: screens.py draws them).
set -e
H=$(cd "$(dirname "$0")" && pwd); R=$H/../..; BIN=${BIN:-$R/build/replay}
mode=$1; arg=$2; D=$3; [ "$mode" != play ] || D=$2
case $mode in play|record|replay) ;; *) sed -n '2,/^set/{/^set/!p}' "$0"; exit 2;; esac
[ -n "$D" ] && [ ! -e "$D" ] || { echo "OUT must be a new folder: '$D'"; exit 2; }
[ -d "$U8_GAMEDATA/STATIC" ] || { echo "U8_GAMEDATA is not the game's folder: '$U8_GAMEDATA'"; exit 2; }
[ "$mode" = play ] || [ -f "$arg" ] || { echo "no file '$arg'"; exit 2; }
mkdir -p "$D"; D=$(cd "$D" && pwd)
cp -r "$U8_GAMEDATA" "$D/G"; chmod -R u+w "$D/G"
cp "$BIN/U8RP.EXE" "$D/G/"; cp "$BIN/UNKCOFF.DAT" "$D/G/USECODE/"
feed=
[ "$mode" != replay ] || cp "$arg" "$D/G/REPLAY.IN"
[ "$mode" != record ] || { python3 "$H/keyfeed.py" "$D/G/KF.COM" --mode bios --keys "$(sed 's/#.*//' "$arg")"; feed=KF.COM; }
[ "$mode" != play ] || { python3 "$H/keyfeed.py" "$D/G/ARROWS.COM" --mode arrows; feed=ARROWS.COM; }
conf=$(cat "$R/tests/replay/dosbox-x.conf")
[ -z "$CYC" ] || conf=${conf/cycles=fixed 60000/cycles=fixed $CYC}
[ "$mode" != play ] || { conf=${conf/turbo=true/turbo=false}; conf=${conf/autolock=false/autolock=true}; }
cat > "$D/d.conf" <<C
$conf
[autoexec]
mount c "$D/G"
c:
${CK:+set UWRPCK=$CK}
${FULL:+set UWRPFULL=$FULL}
$feed
U8RP.EXE > OUT.TXT
exit
C
cd "$D"
if [ "$mode" = play ]; then dosbox-x -conf d.conf > log.txt 2>&1 || true
else SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL "${LIMIT:-600}" dosbox-x -conf d.conf -nomenu > log.txt 2>&1 || echo "DOSBox-X ended with $?"; fi
[ -f G/STATE.OUT ] || { echo "no dump:"; cat G/OUT.TXT; exit 1; }
ls -l G/*.OUT
