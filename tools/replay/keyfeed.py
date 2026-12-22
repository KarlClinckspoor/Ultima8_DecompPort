#!/usr/bin/env python3
"""KEYFEED.COM: a small DOS TSR that types a fixed key script into a program, counted in the
program's own keyboard polls instead of in time.

Why. Keys typed in real time (DOSBox-X's AUTOTYPE, js-dos) reach the program after a number of
frames that changes from run to run with the host's speed. Ultima VI's programs call rand() once
a frame in places, so the run then differs:

- U.EXE's character creation shuffles the gypsy's questions with rand(), seeded by
  srand(time(0)), and its animations call rand() every frame (chargen.c's DrawPattern, from the
  first answer on), so the second round's order depends on how many frames passed before each
  key. Mode `dos` (int 21h) makes it fixed, and gives the program a fixed date and time too.
- GAME.EXE reads keys through the BIOS (KBD.ASM's KBD_GetKey: int 16h function 1, then 0).
  Mode `bios` (int 16h) types a session into it. Every recording of a script is then the same
  run, whatever the host's speed, and it can type what AUTOTYPE cannot: Ctrl+S, the game's save.

How. A key is offered once the program has asked "is there a key?" GAP times since the last key
was read, and taken by the next read:

- mode dos: int 21h function 0Bh (Turbo C's kbhit: `mov ah,0Bh; int 21h; cbw`) says "no key"
  until it has been called GAP times, then "a key"; functions 07h and 08h (getch:
  `mov ax,0700h; int 21h`) give the key's low byte at once; functions 2Ah and 2Ch (getdate,
  gettime, so time()) give a fixed date and time;
- mode bios: int 16h functions 01h and 11h set ZF (no key) until called GAP times, then clear it
  with AX the key; functions 00h and 10h give AX and take it; int 21h functions 2Ah and 2Ch
  give the fixed date and time (GAME's OSI_timeSeed, RAND.ASM, makes the random seed of the
  time of day: fixed, a recording of a script is the same file every time);
- every other call, and every read once the script is used up, goes on to the previous handler.

- mode bios, the mouse (added for Ultima 8's replay build, whose dispatcher reads int 33h function 3
  once a poll, before the key): int 33h AX=3 gives the script's pointer and buttons. A mouse entry
  is taken at the GAP-th such read since the last entry, and holds until the next one. Keys and
  mouse are one script: an entry waits for those before it.

So every run makes the same calls in the same order and reads the same keys at the same poll.
The program itself is not changed. KEYFEED.COM is assembled here, byte by byte, from the listing
in code() (no assembler needed): `--list` prints it.

    python3 tools/keyfeed.py OUT.COM --mode dos|bios --keys "esc/5 c/40 ..."   (parse_keys)
"""
import argparse, struct, sys

ORG = 0x100

# scan codes (US layout) of the keys a script may name, by their character
_ROWS = [(0x02, '1234567890-='), (0x10, 'qwertyuiop[]'), (0x1e, "asdfghjkl;'`"), (0x2b, '\\zxcvbnm,./')]
_SHIFTED = {'!': '1', '@': '2', '#': '3', '$': '4', '%': '5', '^': '6', '&': '7', '*': '8', '(': '9',
            ')': '0', '_': '-', '+': '=', '{': '[', '}': ']', ':': ';', '"': "'", '~': '`', '|': '\\',
            '<': ',', '>': '.', '?': '/'}
SCAN = {}
for base, chars in _ROWS:
    for i, c in enumerate(chars):
        SCAN[c] = base + i
SCAN[' '] = 0x39

# named keys: the BIOS's AX for each (scan code << 8 | ASCII); the arrows, the function keys and
# the like have no ASCII (0), and int 21h's getch gives them as two bytes, 0 then the scan code
NAMED = {'stop': 0x5c00, 'esc': 0x011b, 'enter': 0x1c0d, 'space': 0x3920, 'backspace': 0x0e08, 'tab': 0x0f09,
         'left': 0x4b00, 'right': 0x4d00, 'up': 0x4800, 'down': 0x5000,
         'home': 0x4700, 'end': 0x4f00, 'pageup': 0x4900, 'pagedown': 0x5100, 'insert': 0x5200, 'delete': 0x5300}
for _i in range(10):
    NAMED['f%d' % (_i + 1)] = (0x3b + _i) << 8


def key_ax(tok):
    """the BIOS's AX for one key: a NAMED name, one character, ctrl+X / alt+X for a letter X, or
    altnum+NNN, the character NNN typed with Alt and the keypad's digits (scan code 0: GAME's
    debug commands, altnum+214 its "go to coordinate")"""
    t = tok.lower()
    if t in NAMED:
        return NAMED[t]
    if t.startswith('altnum+') and t[7:].isdigit() and 0 < int(t[7:]) < 256:
        return int(t[7:])
    if t.startswith('ctrl+') and len(t) == 6 and t[5].isalpha():
        return SCAN[t[5]] << 8 | (ord(t[5]) - 0x60)
    if t.startswith('alt+') and len(t) == 5 and t[4] in SCAN:
        return SCAN[t[4]] << 8
    if len(tok) == 1:
        c = tok
        base = c.lower() if c.isalpha() else _SHIFTED.get(c, c)
        if base in SCAN:
            return SCAN[base] << 8 | ord(c)
    sys.exit('keyfeed: unknown key %r' % tok)


# Ultima 8 walks while the right button is held: the pointer's direction from the middle of the
# screen gives the way and its distance the gait (U8POINT.C: calcErection, getFrame). Where to put
# it, from the middle, for each gait and way; `point` gives the place on the screen.
MIDDLE = (160, 114)                     # U8DISPAT.C's
WAYS = {'n': (0, -1), 'ne': (1, -1), 'e': (1, 0), 'se': (1, 1), 's': (0, 1), 'sw': (-1, 1), 'w': (-1, 0), 'nw': (-1, -1)}
GAITS = {'walk': (60, 48), 'run': (155, 112), 'step': (14, 12)}


def point(gait, way):
    dx, dy = WAYS[way]
    gx, gy = GAITS[gait]
    if gait == 'run' and dx and dy:
        gx = 98          # 45 degrees: the way is diagonal between slopes 3/8 and 12/8
    return MIDDLE[0] + dx * gx, min(MIDDLE[1] + dy * gy, 198)


def expand(text):
    """Ultima 8's cheats, as words of a script, written out in the entries below:
    cheats/GAP                 switches cheating on: Ctrl, Alt and Shift held, both buttons 16 times in
                               the top left corner (ANIM.C's handleTracker), with the game's menu open, so
                               that the Avatar stays where he is. Not while somebody talks: Esc skips a line
    teleport:X,Y,Z,MAP/GAP     the cheat menu's Teleport, To Location (WORLD.C's CheatWindow). Its
                               loop polls far faster than the game's, hence the long gaps
    walk:WAY,POLLS/GAP         the right button held POLLS polls with the pointer that WAY (n, ne, e,
                               se, s, sw, w, nw on the screen); run: and step: the same, other gaits
    (hackmover is the key H once cheats are on: then drag anything, the Avatar too, with m:)"""
    out = []
    for tok in text.split():
        word, _, gap = tok.partition('/')
        if word == 'cheats':
            clicks = ['m:0,0,1,14/10'] + ['m:0,0,3,14/4', 'm:0,0,1,14/4'] * 16 + ['m:0,0,0,14/10', 'm:160,100/20']
            out += ['esc/' + (gap or '300'), 'm:0,0,0,14/600'] + clicks + ['esc/600', 'm:160,100/600']
        elif word.startswith('teleport:'):
            place = [int(v) for v in word[9:].split(',')]
            if len(place) != 4:
                sys.exit('keyfeed: teleport needs X,Y,Z,MAP: %r' % tok)
            out += ['f9/' + (gap or '100'), 'm:60,2/4000', 'm:60,2,1/4000', 'm:64,2,1/8000']
            for y in (12, 20, 28):
                out += ['m:60,%d,1/800' % y, 'm:66,%d,1/800' % y]
            out.append('m:66,28/4000')
            for v in place:
                out += ['t:%d' % v, 'enter']
        elif word.split(':')[0] in GAITS:
            gait, _, rest = word.partition(':')
            way, _, polls = rest.partition(',')
            if way not in WAYS or not polls.isdigit():
                sys.exit('keyfeed: bad entry %r' % tok)
            at = 'm:%d,%d' % point(gait, way)
            out += [at + '/' + (gap or '30'), at + ',2/20', at + '/' + polls]
        else:
            out.append(tok)
    return ' '.join(out)


def parse_keys(text, gap=30, mode='dos'):
    """'KEY[/GAP] ...' to [(gap, value)]. KEY is a name of NAMED (esc, enter, space, left, f1,
    ...), one character as typed (a, A, 1, ...), ctrl+X or alt+X for a letter, or t:TEXT (each
    character of TEXT, GAP polls apart). In mode bios also the mouse, X 0..319 and Y 0..199 as on
    the screen: m:X,Y[,B[,S]] (pointer there, buttons B: 0 none, 1 left, 2 right, 3 both, and the
    BIOS's shift flags S: 4 Ctrl, 8 Alt, 2 Shift, held until the next mouse entry) and click:X,Y[,B] / dbl:X,Y[,B] (move, press and release, 8 polls each). GAP is the number of polls that say "no key" before this
    key is offered (default: the script's gap). value is the BIOS's AX in mode bios; in mode dos
    the byte getch gives, and a key without ASCII is two entries, 0 then its scan code."""
    toks = []
    for tok in text.split():
        g = gap
        if '/' in tok[1:]:
            tok, g = tok.rsplit('/', 1)
            g = int(g)
        if tok.startswith(('m:', 'click:', 'dbl:')):
            if mode != 'bios':
                sys.exit('keyfeed: the mouse needs mode bios')
            op, args = tok.split(':')
            v = [int(q) for q in args.split(',')]
            if len(v) not in (2, 3) + ((4,) if op == 'm' else ()) or not (0 <= v[0] < 320 and 0 <= v[1] < 200):
                sys.exit('keyfeed: bad mouse entry %r' % tok)
            b = v[2] | (v[3] if len(v) == 4 else 0) << 8 if len(v) > 2 else 1 if op != 'm' else 0
            states = {'m': [b], 'click': [0, b, 0], 'dbl': [0, b, 0, b, 0]}[op]
            toks += [(g if i == 0 else 8, (v[0] * 2, v[1], st)) for i, st in enumerate(states)]
        elif tok.startswith('t:'):
            toks += [(g, key_ax(ch)) for ch in tok[2:]]
        else:
            toks.append((g, key_ax(tok)))
    out = []
    for g, ax in toks:
        if not (1 if mode == 'bios' else 0) <= g < (0x7fff if mode == 'bios' else 0xffff):
            # (in mode bios a gap of 0 would let KBD_GetKey's "keep the last key" loop read two
            # keys in one call and drop the first)
            sys.exit('keyfeed: gap %d out of range' % g)
        if mode == 'bios':
            out.append((g, ax))
        elif ax & 0xff:
            out.append((g, ax & 0xff))
        else:
            out += [(g, 0), (0, ax >> 8)]
    return out


def code(keys, date=(1990, 1, 1, 1), clock=(12, 0, 0), mode='dos'):
    """the program: [(offset, bytes, text)] and the whole image. date = (year, month, day, day of
    the week), clock = (hours, minutes, seconds), both for mode dos"""
    year, month, day, dow = date
    hh, mm, ss = clock
    vec = 0x21 if mode == 'dos' else 0x16
    items = []        # (label or None, bytes or f(labels, own offset) -> bytes, text)

    def at(name):
        items.append((name, b'', name + ':'))

    def op(b, text):
        items.append((None, b, text))

    def w(x):
        return struct.pack('<H', x & 0xffff)

    def rel8(frm, to):
        d = to - frm
        assert -128 <= d <= 127, (frm, to)
        return bytes([d & 0xff])

    def jcc(opc, name, text):
        op(lambda L, o: bytes([opc]) + rel8(o + 2, L[name]), text)

    def ref(prefix, name, suffix, text, add=0):
        op(lambda L, o: bytes(prefix) + w(L[name] + add) + bytes(suffix), text)

    def cmp_ah(fn, lab):
        op(lambda L, o: bytes([0x80, 0xfc, fn, 0x74]) + rel8(o + 5, L[lab]), 'cmp ah,%02Xh / je %s' % (fn, lab))

    def entry(text_end):
        """si = idx, bx = the entry's gap; to text_end if the script is used up"""
        op(b'\x56', 'push si')
        op(b'\x53', 'push bx')
        ref([0x2e, 0x8b, 0x36], 'idx', [], 'mov si,cs:[idx]')
        ref([0x2e, 0x8b, 0x9c], 'script', [], "mov bx,cs:[si+script]   ; the entry's gap")
        op(b'\x83\xfb\xff', 'cmp bx,0FFFFh           ; the end of the script')
        jcc(0x74, text_end, 'je ' + text_end)
        if mode == 'bios':
            op(b'\xf6\xc7\x80', 'test bh,80h             ; a mouse entry: no key before it is taken')
            jcc(0x75, 'pwait' if text_end == 'pend' else text_end, 'jnz')

    def take():
        ref([0x2e, 0x83, 0x06], 'idx', [4], 'add word ptr cs:[idx],4  ; taken')
        ref([0x2e, 0xc7, 0x06], 'cnt', [0, 0], 'mov word ptr cs:[cnt],0')

    op(lambda L, o: b'\xe9' + w(L['init'] - (o + 3)), 'jmp init')
    at('old'); op(b'\0\0\0\0', 'dd 0                    ; the previous int %02Xh' % vec)
    at('idx'); op(w(0), 'dw 0                    ; offset of the next entry in script')
    at('cnt'); op(w(0), 'dw 0                    ; polls since the last key was read')
    if mode == 'bios':
        at('old33'); op(b'\0\0\0\0', 'dd 0                    ; the previous int 33h')
        at('mstate'); op(b'\0' * 6, 'dw 0,0,0                ; buttons, x, y')
        at('old21'); op(b'\0\0\0\0', 'dd 0                    ; the previous int 21h')

    at('handler')
    if mode == 'dos':
        for fn, lab in ((0x0b, 'poll'), (0x07, 'read'), (0x08, 'read'), (0x2a, 'gdate'), (0x2c, 'gtime')):
            cmp_ah(fn, lab)
    else:
        for fn, lab in ((0x01, 'poll'), (0x11, 'poll'), (0x00, 'read'), (0x10, 'read'), (0x02, 'shift')):
            cmp_ah(fn, lab)
    at('chain')
    ref([0x2e, 0xff, 0x2e], 'old', [], 'jmp far cs:[old]')

    if mode == 'bios':
        at('shift')
        ref([0x2e, 0xa0], 'mstate', [], 'mov al,cs:[mstate+1]    ; the shift flags', add=1)
        op(b'\xcf', 'iret')

    at('poll')
    if mode == 'dos':
        entry('pno')
        ref([0x2e, 0x39, 0x1e], 'cnt', [], 'cmp cs:[cnt],bx')
        jcc(0x73, 'pyes', 'jae pyes')
        ref([0x2e, 0xff, 0x06], 'cnt', [], 'inc word ptr cs:[cnt]')
        at('pno')
        op(b'\xb0\x00', 'mov al,0                ; no key')
        jcc(0xeb, 'pout', 'jmp short pout')
        at('pyes')
        op(b'\xb0\xff', 'mov al,0FFh             ; a key')
        at('pout')
        op(b'\x5b', 'pop bx')
        op(b'\x5e', 'pop si')
        op(b'\xcf', 'iret')
    else:
        entry('pend')
        ref([0x2e, 0x39, 0x1e], 'cnt', [], 'cmp cs:[cnt],bx')
        jcc(0x73, 'pyes', 'jae pyes')
        ref([0x2e, 0xff, 0x06], 'cnt', [], 'inc word ptr cs:[cnt]')
        at('pwait')
        op(b'\x5b', 'pop bx')
        op(b'\x5e', 'pop si')
        op(b'\x55', 'push bp')
        op(b'\x8b\xec', 'mov bp,sp')
        op(b'\x83\x4e\x06\x40', 'or word ptr [bp+6],40h  ; ZF in the caller\'s flags: no key')
        op(b'\x5d', 'pop bp')
        op(b'\xcf', 'iret')
        at('pyes')
        ref([0x2e, 0x8b, 0x84], 'script', [], 'mov ax,cs:[si+script+2] ; the key', add=2)
        op(b'\x5b', 'pop bx')
        op(b'\x5e', 'pop si')
        op(b'\x55', 'push bp')
        op(b'\x8b\xec', 'mov bp,sp')
        op(b'\x83\x66\x06\xbf', 'and word ptr [bp+6],0FFBFh ; ZF clear: a key')
        op(b'\x5d', 'pop bp')
        op(b'\xcf', 'iret')
        at('pend')
        op(b'\x5b', 'pop bx')
        op(b'\x5e', 'pop si')
        op(lambda L, o: b'\xeb' + rel8(o + 2, L['chain']), 'jmp short chain        ; used up: the BIOS')

    at('read')
    entry('rend')
    if mode == 'dos':
        ref([0x2e, 0x8a, 0x84], 'script', [], 'mov al,cs:[si+script+2] ; the key', add=2)
    else:
        ref([0x2e, 0x8b, 0x84], 'script', [], 'mov ax,cs:[si+script+2] ; the key', add=2)
    take()
    op(b'\x5b', 'pop bx')
    op(b'\x5e', 'pop si')
    op(b'\xcf', 'iret')
    at('rend')
    op(b'\x5b', 'pop bx')
    op(b'\x5e', 'pop si')
    op(lambda L, o: b'\xeb' + rel8(o + 2, L['chain']), 'jmp short chain        ; used up: the previous handler')

    if mode == 'bios':
        at('mouse')
        op(b'\x3d\x03\x00', 'cmp ax,3')
        jcc(0x74, 'mread', 'je mread')
        ref([0x2e, 0xff, 0x2e], 'old33', [], 'jmp far cs:[old33]')
        at('mread')
        op(b'\x56', 'push si')
        ref([0x2e, 0x8b, 0x36], 'idx', [], 'mov si,cs:[idx]')
        ref([0x2e, 0x8b, 0x9c], 'script', [], 'mov bx,cs:[si+script]')
        op(b'\x83\xfb\xff', 'cmp bx,0FFFFh')
        jcc(0x74, 'mgive', 'je mgive')
        op(b'\xf6\xc7\x80', 'test bh,80h')
        jcc(0x74, 'mgive', 'jz mgive')
        op(b'\x80\xe7\x7f', 'and bh,7Fh')
        ref([0x2e, 0x39, 0x1e], 'cnt', [], 'cmp cs:[cnt],bx')
        jcc(0x73, 'mtake', 'jae mtake')
        ref([0x2e, 0xff, 0x06], 'cnt', [], 'inc word ptr cs:[cnt]')
        jcc(0xeb, 'mgive', 'jmp short mgive')
        at('mtake')
        for k in range(3):
            ref([0x2e, 0x8b, 0x9c], 'script', [], 'mov bx,cs:[si+script+%d]' % (2 + 2 * k), add=2 + 2 * k)
            ref([0x2e, 0x89, 0x1e], 'mstate', [], 'mov cs:[mstate+%d],bx' % (2 * k), add=2 * k)
        ref([0x2e, 0x83, 0x06], 'idx', [8], 'add word ptr cs:[idx],8')
        ref([0x2e, 0xc7, 0x06], 'cnt', [0, 0], 'mov word ptr cs:[cnt],0')
        at('mgive')
        ref([0x2e, 0x8b, 0x1e], 'mstate', [], 'mov bx,cs:[mstate]')
        op(b'\x32\xff', 'xor bh,bh               ; the shift flags are there')
        ref([0x2e, 0x8b, 0x0e], 'mstate', [], 'mov cx,cs:[mstate+2]', add=2)
        ref([0x2e, 0x8b, 0x16], 'mstate', [], 'mov dx,cs:[mstate+4]', add=4)
        op(b'\x5e', 'pop si')
        op(b'\xcf', 'iret')

        at('clock')                  # int 21h in mode bios: only the date and the time
        for fn, lab in ((0x2a, 'gdate'), (0x2c, 'gtime')):
            cmp_ah(fn, lab)
        ref([0x2e, 0xff, 0x2e], 'old21', [], 'jmp far cs:[old21]')
    if True:                         # both modes: the fixed date and time
        at('gdate')
        op(b'\xb9' + w(year), 'mov cx,%d' % year)
        op(b'\xba' + w(month << 8 | day), 'mov dx,%04Xh            ; month %d, day %d' % (month << 8 | day, month, day))
        op(b'\xb0' + bytes([dow]), 'mov al,%d                ; day of the week' % dow)
        op(b'\xcf', 'iret')
        at('gtime')
        op(b'\xb9' + w(hh << 8 | mm), 'mov cx,%04Xh            ; %02d:%02d' % (hh << 8 | mm, hh, mm))
        op(b'\xba' + w(ss << 8), 'mov dx,%04Xh            ; %02d.00 s' % (ss << 8, ss))
        op(b'\xcf', 'iret')

    at('script')
    for g, v in keys:
        if isinstance(v, tuple):
            x, y, b = v
            op(w(g | 0x8000) + w(b) + w(x) + w(y), 'dw 8000h+%d, %d, %d, %d   ; mouse: buttons, x, y' % (g, b, x, y))
            continue
        op(w(g) + w(v), 'dw %5d, %04Xh' % (g, v))
    op(w(0xffff) + w(0), 'dw 0FFFFh, 0              ; the end')

    at('init')                       # kept resident with the rest: it is small
    op(b'\xb8' + w(0x3500 | vec), 'mov ax,35%02Xh' % vec)
    op(b'\xcd\x21', 'int 21h')
    ref([0x89, 0x1e], 'old', [], 'mov [old],bx')
    ref([0x8c, 0x06], 'old', [], 'mov [old+2],es', add=2)
    ref([0xba], 'handler', [], 'mov dx,offset handler')
    op(b'\xb8' + w(0x2500 | vec), 'mov ax,25%02Xh' % vec)
    op(b'\xcd\x21', 'int 21h')
    if mode == 'bios':
        op(b'\xb8\x33\x35', 'mov ax,3533h')
        op(b'\xcd\x21', 'int 21h')
        ref([0x89, 0x1e], 'old33', [], 'mov [old33],bx')
        ref([0x8c, 0x06], 'old33', [], 'mov [old33+2],es', add=2)
        ref([0xba], 'mouse', [], 'mov dx,offset mouse')
        op(b'\xb8\x33\x25', 'mov ax,2533h')
        op(b'\xcd\x21', 'int 21h')
        op(b'\xb8\x21\x35', 'mov ax,3521h')
        op(b'\xcd\x21', 'int 21h')
        ref([0x89, 0x1e], 'old21', [], 'mov [old21],bx')
        ref([0x8c, 0x06], 'old21', [], 'mov [old21+2],es', add=2)
        ref([0xba], 'clock', [], 'mov dx,offset clock')
        op(b'\xb8\x21\x25', 'mov ax,2521h')
        op(b'\xcd\x21', 'int 21h')
    op(lambda L, o: b'\xba' + w((L['end'] + 15) // 16), 'mov dx,(end+15)/16      ; paragraphs kept, from the PSP')
    op(b'\xb8\x00\x31', 'mov ax,3100h            ; terminate and stay resident')
    op(b'\xcd\x21', 'int 21h')
    at('end')

    return assemble(items)


def assemble(items):
    """[(label or None, bytes or f(labels, offset), text)] to its listing and image. Two passes:
    every instruction's size is fixed, so the first lays out the labels"""
    names = [n for n, _, _ in items if n]
    L, o = {}, ORG
    for name, b, _ in items:
        if name:
            L[name] = o
        o += len(b({k: ORG for k in names}, ORG)) if callable(b) else len(b)
    listing, img, o = [], b'', ORG
    for name, b, text in items:
        bb = b(L, o) if callable(b) else b
        listing.append((o, bb, text))
        img += bb
        o += len(bb)
    assert all(L[n] == at for (n, _, _), (at, _, _) in zip(items, listing) if n)
    return listing, img


def arrows():
    """ARROWS.COM, for playing by hand: the arrow keys walk. Nothing is added to the game: while
    arrows are held (int 15h function 4Fh, the BIOS's keyboard intercept, which also keeps them from
    the game), int 33h function 3 gives the right button and the pointer where `walk` puts it, two
    arrows for a diagonal; Shift runs, Ctrl steps; the mouse's left button still counts (a jump).
    With none held the mouse is as it was. A recording holds ordinary mouse input"""
    items = []

    def w(x):
        return struct.pack('<H', x & 0xffff)

    def at(name):
        items.append((name, b'', name + ':'))

    def op(hexes, text):
        items.append((None, bytes.fromhex(hexes), text))

    def ref(hexes, name, text, add=0, tail=''):
        items.append((None, lambda L, o: bytes.fromhex(hexes) + w(L[name] + add) + bytes.fromhex(tail), text))

    def jump(opc, name, text):
        def f(L, o):
            d = L[name] - (o + 2)
            return bytes([opc, d & 0xff])
        items.append((None, f, text))

    items.append((None, lambda L, o: b'\xe9' + w(L['init'] - (o + 3)), 'jmp init'))
    at('old15'); op('00000000', 'dd 0')
    at('old33'); op('00000000', 'dd 0')
    at('held'); op('00', 'db 0                    ; 1 up, 2 down, 4 left, 8 right')
    at('table')                      # walk, run, step: for each set of arrows the pointer's x, y
    for gait in ('walk', 'run', 'step'):
        for held in range(16):
            dx = (held >> 3 & 1) - (held >> 2 & 1)
            dy = (held >> 1 & 1) - (held & 1)
            way = [k for k, v in WAYS.items() if v == (dx, dy)]
            x, y = point(gait, way[0]) if way else (0x7fff, 0)
            items.append((None, w(x * 2) + w(y), 'dw %d, %d' % (x * 2 & 0xffff, y)))

    at('int15')
    op('80fc4f', 'cmp ah,4Fh')
    jump(0x75, 'chain15', 'jne chain15')
    op('53', 'push bx')
    op('50', 'push ax')
    op('247f', 'and al,7Fh')
    for bit, scan in ((1, 0x48), (2, 0x50), (4, 0x4b), (8, 0x4d)):
        op('b3%02x' % bit, 'mov bl,%d' % bit)
        op('3c%02x' % scan, 'cmp al,%02Xh' % scan)
        jump(0x74, 'arrow', 'je arrow')
    op('58', 'pop ax')
    op('5b', 'pop bx')
    at('chain15')
    ref('2eff2e', 'old15', 'jmp far cs:[old15]')
    at('arrow')
    op('58', 'pop ax')
    op('a880', 'test al,80h')
    jump(0x75, 'up', 'jnz up')
    ref('2e081e', 'held', 'or cs:[held],bl')
    jump(0xeb, 'taken', 'jmp short taken')
    at('up')
    op('f6d3', 'not bl')
    ref('2e201e', 'held', 'and cs:[held],bl')
    at('taken')
    op('1e', 'push ds')
    op('33db', 'xor bx,bx')
    op('8edb', 'mov ds,bx')
    op('80269604fd', 'and byte ptr [0496h],0FDh ; the BIOS: no E0 prefix pending')
    op('1f', 'pop ds')
    op('5b', 'pop bx')
    op('55', 'push bp')
    op('8bec', 'mov bp,sp')
    op('836606fe', 'and word ptr [bp+6],0FFFEh ; CF clear: the BIOS drops the key')
    op('5d', 'pop bp')
    op('cf', 'iret')

    at('int33')
    op('3d0300', 'cmp ax,3')
    jump(0x75, 'chain33', 'jne chain33')
    op('9c', 'pushf')
    ref('2eff1e', 'old33', 'call far cs:[old33]     ; the mouse as it is')
    op('56', 'push si')
    op('1e', 'push ds')
    ref('2ea0', 'held', 'mov al,cs:[held]')
    op('32e4', 'xor ah,ah')
    op('0bc0', 'or ax,ax')
    jump(0x74, 'mouse', 'jz mouse')
    op('8bf0', 'mov si,ax')
    op('d1e6', 'shl si,1')
    op('d1e6', 'shl si,1')
    op('33c0', 'xor ax,ax')
    op('8ed8', 'mov ds,ax')
    op('a01704', 'mov al,[0417h]          ; the shift flags')
    op('a803', 'test al,3')
    jump(0x74, 'norun', 'jz norun')
    op('83c640', 'add si,64               ; Shift: run')
    jump(0xeb, 'go', 'jmp short go')
    at('norun')
    op('a804', 'test al,4')
    jump(0x74, 'go', 'jz go')
    op('81c68000', 'add si,128              ; Ctrl: step')
    at('go')
    ref('2e8b84', 'table', 'mov ax,cs:[si+table]')
    op('3dfeff', 'cmp ax,0FFFEh           ; opposite arrows')
    jump(0x74, 'mouse', 'je mouse')
    op('8bc8', 'mov cx,ax')
    ref('2e8b94', 'table', 'mov dx,cs:[si+table+2]', add=2)
    op('83cb02', 'or bx,2                 ; the right button')
    at('mouse')
    op('b80300', 'mov ax,3')
    op('1f', 'pop ds')
    op('5e', 'pop si')
    op('cf', 'iret')
    at('chain33')
    ref('2eff2e', 'old33', 'jmp far cs:[old33]')

    at('init')
    for vec in ('15', '33'):
        op('b8%s35' % vec, 'mov ax,35%sh' % vec)
        op('cd21', 'int 21h')
        ref('891e', 'old' + vec, 'mov [old%s],bx' % vec)
        ref('8c06', 'old' + vec, 'mov [old%s+2],es' % vec, add=2)
        ref('ba', 'int' + vec, 'mov dx,offset int%s' % vec)
        op('b8%s25' % vec, 'mov ax,25%sh' % vec)
        op('cd21', 'int 21h')
    items.append((None, lambda L, o: b'\xba' + w((L['end'] + 15) // 16), 'mov dx,(end+15)/16'))
    op('b80031', 'mov ax,3100h            ; terminate and stay resident')
    op('cd21', 'int 21h')
    at('end')
    return assemble(items)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('out', nargs='?')
    ap.add_argument('--keys', default='')
    ap.add_argument('--gap', type=int, default=30)
    ap.add_argument('--mode', choices=('dos', 'bios', 'arrows'), default='dos',
                    help='arrows: ARROWS.COM, no script')
    ap.add_argument('--list', action='store_true')
    a = ap.parse_args()
    listing, img = arrows() if a.mode == 'arrows' else code(parse_keys(expand(a.keys), a.gap, a.mode), mode=a.mode)
    if a.list:
        for o, b, t in listing:
            print('%04X  %-20s %s' % (o, b.hex(' ').upper(), t))
    if a.out:
        open(a.out, 'wb').write(img)
    return 0


if __name__ == '__main__':
    sys.exit(main())
