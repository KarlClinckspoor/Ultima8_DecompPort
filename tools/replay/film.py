#!/usr/bin/env python3
"""film.py GAMEDIR OUT.mp4 [--midi FILE] [--pid PID]   a replay's FILM.000 ... as a video (u8rp.sh film)

The replay build (source/U8/RPFILM.C) writes the screen, the blocks of sound the game mixes and a mark in
the music, each with its moment on the recorded clock, so the video has the game's own pace however fast
the replay ran, and one recording always gives the same video. With --pid it follows the files while that
process runs and deletes each one it has finished (a long film is many times larger than its video).

--midi is what DOSBox-X's `mididevice=oss` wrote: every byte the game sent to the MPU-401. FluidSynth's
library plays it into the sound track with the soundfont SOUNDFONT (nothing comes out of the speakers).
Needs ffmpeg (FFMPEG, or ffmpeg on PATH); the music also libfluidsynth. Standard library only."""
import argparse, bisect, ctypes, ctypes.util, os, struct, subprocess, sys, time

PIT = 1193182
FPS = 35
CARD = 1000000 / (1000000 // 11025)      # the Sound Blaster's real rate for the game's 11025 Hz (SB.ASM)
RATE = 44100


class Film:
    """the bytes of FILM.000, FILM.001 ... as one stream, waiting for those not written yet"""
    def __init__(self, folder, pid):
        self.folder, self.pid, self.n = folder, pid, 0
        self.f = None

    def path(self):
        return os.path.join(self.folder, 'FILM.%03d' % self.n)

    def alive(self):
        if not self.pid:
            return False
        try:
            with open('/proc/%d/stat' % self.pid) as f:
                return f.read().rsplit(')', 1)[1].split()[0] != 'Z'
        except OSError:
            return False

    def read(self, n):
        """n bytes, or None at the end"""
        out = b''
        while len(out) < n:
            alive = self.alive()        # before the read: what it wrote last is there once it has ended
            if self.f is None and os.path.exists(self.path()):
                self.f = open(self.path(), 'rb')
            got = self.f.read(n - len(out)) if self.f else b''
            out += got
            if not got:
                if not alive:
                    return None
                time.sleep(0.05)
        return out

    def next_file(self):
        self.f.close()
        if self.pid:
            os.remove(self.path())
        self.f, self.n = None, self.n + 1


def sound_track(blocks, seconds, path):
    """the mixer's blocks, unsigned 8-bit mono at CARD Hz. A block follows the one before unless the clock
    says there was a pause between them"""
    out = bytearray()
    for t, b in blocks:
        at = int(t * CARD)
        if at > len(out) + 600:         # 55 ms: more than the pumps' own delays
            out += b'\x80' * (at - len(out))
        out += b
    out += b'\x80' * max(0, int(seconds * CARD) - len(out))
    open(path, 'wb').write(out)


def music_events(path, marks):
    """[(seconds, byte)] of the bytes DOSBox-X wrote as OSS packets (5, byte, device, 0)"""
    raw = open(path, 'rb').read()
    counts, times = [m for m, _ in marks], [t for _, t in marks]
    n, out = 0, []

    def when(n):
        i = bisect.bisect_left(counts, n)
        if i == 0:
            return times[0] if times else 0.0
        if i == len(counts):
            return times[-1]
        a, b = counts[i - 1], counts[i]
        # marks stop while the music is off: n is then the last one before the pause, at counts[i]'s
        # first moment
        return times[i - 1] + (times[i] - times[i - 1]) * (n - a) / (b - a)
    for i in range(0, len(raw) - 3, 4):
        if raw[i] != 5:
            continue
        if raw[i + 1] == 0xF8:
            n += 1
        else:
            out.append((when(n), raw[i + 1]))
    return out


def music_track(events, seconds, font, path):
    """renders the events with FluidSynth's library, 16-bit stereo at RATE"""
    name = ctypes.util.find_library('fluidsynth')
    if not name or not os.path.isfile(font):
        print('film: no %s: the video has no music' % ('soundfont ' + font if name else 'libfluidsynth'))
        return False
    fs = ctypes.CDLL(name)
    V = ctypes.c_void_p
    for f, res, args in (('new_fluid_settings', V, []), ('new_fluid_synth', V, [V]),
                         ('fluid_settings_setnum', None, [V, ctypes.c_char_p, ctypes.c_double]),
                         ('fluid_synth_sfload', ctypes.c_int, [V, ctypes.c_char_p, ctypes.c_int]),
                         ('fluid_synth_noteon', None, [V] + [ctypes.c_int] * 3),
                         ('fluid_synth_noteoff', None, [V] + [ctypes.c_int] * 2),
                         ('fluid_synth_cc', None, [V] + [ctypes.c_int] * 3),
                         ('fluid_synth_program_change', None, [V] + [ctypes.c_int] * 2),
                         ('fluid_synth_channel_pressure', None, [V] + [ctypes.c_int] * 2),
                         ('fluid_synth_pitch_bend', None, [V] + [ctypes.c_int] * 2),
                         ('fluid_synth_sysex', None, [V, ctypes.c_char_p, ctypes.c_int, V, V, V, ctypes.c_int]),
                         ('fluid_synth_write_s16', None, [V, ctypes.c_int, V, ctypes.c_int, ctypes.c_int, V,
                                                          ctypes.c_int, ctypes.c_int])):
        g = getattr(fs, f); g.restype, g.argtypes = res, args
    keep, null = os.dup(2), os.open(os.devnull, os.O_WRONLY)
    os.dup2(null, 2)                    # GLib's complaints about sound servers, none of which is used
    settings = fs.new_fluid_settings()
    os.dup2(keep, 2); os.close(keep); os.close(null)
    fs.fluid_settings_setnum(settings, b'synth.sample-rate', float(RATE))
    fs.fluid_settings_setnum(settings, b'synth.gain', 0.4)
    synth = fs.new_fluid_synth(settings)
    if fs.fluid_synth_sfload(synth, font.encode(), 1) < 0:
        print('film: FluidSynth cannot read %s: the video has no music' % font)
        return False
    done = 0
    status, data, sysex = 0, [], None
    with open(path, 'wb') as f:
        def render(to):
            nonlocal done
            while done < to:
                n = min(to - done, 4096)
                buf = (ctypes.c_int16 * (2 * n))()
                fs.fluid_synth_write_s16(synth, n, buf, 0, 2, buf, 1, 2)
                f.write(bytes(buf)); done += n
        for t, b in events:
            render(min(int(t * RATE), int(seconds * RATE)))
            if b >= 0xF8:
                continue
            if b == 0xF0:
                sysex = bytearray(); continue
            if b == 0xF7:
                if sysex is not None:
                    fs.fluid_synth_sysex(synth, bytes(sysex), len(sysex), None, None, None, 0)
                sysex = None; continue
            if b & 0x80:
                status, data, sysex = b if b < 0xF0 else 0, [], None
                continue
            if sysex is not None:
                sysex.append(b); continue
            data.append(b)
            kind, ch = status & 0xF0, status & 15
            if not status or len(data) < (1 if kind in (0xC0, 0xD0) else 2):
                continue
            if kind == 0x90 and data[1]: fs.fluid_synth_noteon(synth, ch, *data)
            elif kind in (0x80, 0x90): fs.fluid_synth_noteoff(synth, ch, data[0])
            elif kind == 0xB0: fs.fluid_synth_cc(synth, ch, *data)
            elif kind == 0xC0: fs.fluid_synth_program_change(synth, ch, data[0])
            elif kind == 0xD0: fs.fluid_synth_channel_pressure(synth, ch, data[0])
            elif kind == 0xE0: fs.fluid_synth_pitch_bend(synth, ch, data[0] | data[1] << 7)
            data = []
        render(int(seconds * RATE))
    return True


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('folder'); ap.add_argument('out')
    ap.add_argument('--midi'); ap.add_argument('--pid', type=int)
    a = ap.parse_args()
    ffmpeg = os.environ.get('FFMPEG') or 'ffmpeg'
    tmp = [a.out + x for x in ('.video.mp4', '.sound.pcm', '.music.pcm')]
    # twice the size, nearest neighbour, for players
    pipe = subprocess.Popen([ffmpeg, '-y', '-loglevel', 'error', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', '320x200',
                             '-r', str(FPS), '-i', '-', '-vf', 'scale=640:400:flags=neighbor', '-c:v', 'libx264',
                             '-pix_fmt', 'yuv420p', '-crf', '18', tmp[0]], stdin=subprocess.PIPE)
    film = Film(a.folder, a.pid)
    screen = bytearray(64000)
    table = [bytes(256)] * 3
    rgb = bytes(192000)
    frames, blocks, marks = 0, [], []
    high = last = 0

    def seconds(raw):                   # the 32-bit moment, unwrapped
        nonlocal high, last
        if raw < last:
            high += 1 << 32
        last = raw
        return (high + raw) / PIT
    t = 0.0
    while True:
        tag = film.read(1)
        if tag == b'X':
            film.next_file(); continue
        if tag == b'S':
            r = film.read(132)
            if r is None: break
            t = seconds(struct.unpack_from('<I', r)[0])
            blocks.append((t, r[4:])); continue
        if tag != b'F':
            if tag: sys.exit('film: bad record %r' % tag)
            break
        r = film.read(9)
        if r is None: break
        t = seconds(struct.unpack_from('<I', r)[0])
        marks.append((struct.unpack_from('<I', r, 4)[0], t))
        while frames < int(t * FPS):    # the screen as it was until now
            pipe.stdin.write(rgb); frames += 1
        if r[8]:
            p = film.read(768)
            if p is None: break
            p = bytes(min(255, (c & 63) << 2 | (c & 63) >> 4) for c in p)
            table = [p[k::3] for k in range(3)]
        runs = film.read(1)
        if runs is None: break
        for _ in range(runs[0]):
            h = film.read(2)
            rows = h and film.read(h[1] * 320)
            if not rows: break
            screen[h[0] * 320:(h[0] + h[1]) * 320] = rows
        if r[8] or runs[0]:
            px = bytearray(192000)
            for k in range(3):
                px[k::3] = screen.translate(table[k])
            rgb = bytes(px)
    pipe.stdin.write(rgb); frames += 1
    pipe.stdin.close()
    if pipe.wait(): sys.exit('film: ffmpeg failed')
    length = frames / FPS
    sound_track(blocks, length, tmp[1])
    music = False
    if a.midi and os.path.exists(a.midi) and os.path.getsize(a.midi):
        font = os.environ.get('SOUNDFONT') or '/usr/share/sounds/sf2/default-GM.sf2'
        music = music_track(music_events(a.midi, marks), length, font, tmp[2])
    cmd = [ffmpeg, '-y', '-loglevel', 'error', '-i', tmp[0], '-f', 'u8', '-ar', str(round(CARD)), '-ac', '1', '-i', tmp[1]]
    mix = '[1:a]aresample=%d,pan=stereo|c0=c0|c1=c0' % RATE
    if music:
        cmd += ['-f', 's16le', '-ar', str(RATE), '-ac', '2', '-i', tmp[2]]
        mix += '[s];[s][2:a]amix=inputs=2:normalize=0,alimiter=limit=0.95:level=0'
    subprocess.run(cmd + ['-filter_complex', mix + '[a]', '-map', '0:v', '-map', '[a]', '-c:v', 'copy', '-c:a', 'aac',
                          '-b:a', '160k', '-movflags', '+faststart', a.out], check=True)
    for f in tmp:
        if os.path.exists(f): os.remove(f)
    print('film: %s, %d:%02d, %d KB%s' % (a.out, length // 60, length % 60, os.path.getsize(a.out) // 1024,
                                         '' if music else ', no music'))


if __name__ == '__main__':
    main()
