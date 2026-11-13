"""The draw family's helpers (targets under `# ---- draw family` in targets.toml): buffer
generators, case shapers, known-difference checks. Merged into the harness's registries by
harness._load_family_modules.

Shape frames (SKIPDRAW.INC, the port's game/u8/skipdraw.h). A frame as the drawers get it:

    sfFlags  dw   bit 0: compressed
    sfWidth  dw
    sfHeight dw
    sfXOff   dw   hot spot, from the frame's left
    sfYOff   dw   hot spot, from the frame's top
    sfRows   dw   per row, the offset of the row's data from the row's own entry

and each row is skip, run, pixels..., skip, run, pixels..., ending as soon as the skips and runs
add up to the width (after a skip or after a run). A skip is a byte of transparent pixels; in
an uncompressed frame the run byte is the count of pixel bytes that follow; in a compressed
one it is count * 2 + fill, and with fill set one pixel byte follows, repeated count times.

What the game's shapes hold (read from STATIC/U8SHAPES.FLX, U8GUMPS.FLX and U8FONTS.FLX of
the English release, 24 808 frames, by a scan written for this family; no game data is read at
run time or committed): widths 1 to 307, heights 1 to 176, sfXOff -35 to 171, sfYOff 0 to
174; flags 0 or 1; no run of length 0; no row that overshoots its width; skips of 0 both at
the start of a row and between runs (300 779 of them: a fill run followed by a copy run);
compressed runs up to 127 (the most the byte holds); rows ending on a skip and rows ending on
a run. The generator below makes frames of that format with random sizes and content, and
leans on the edges: empty rows (one skip of the whole width), rows ending exactly on a run,
runs of the largest length, skips of 0, widths around 255 / 256 and the game's largest.
"""
import re
import struct

FRAME_HEADER = 10


# ---- shape frames ----------------------------------------------------------------------------

def _row(rng, width, compressed, style):
	"""One row's bytes: skips and runs that add up to `width` exactly."""
	out = bytearray()
	maxrun = 127 if compressed else 255
	if style == 'empty' and width <= 255:
		return bytes([width])
	pos = 0
	while True:
		left = width - pos
		# The skip: 0 often (runs side by side), all that is left sometimes (the row ends on a
		# skip), else short or long.
		r = rng.random()
		if left <= 255 and (r < 0.12 or (style == 'sparse' and r < 0.5)):
			skip = left
		elif r < 0.40:
			skip = 0
		elif style == 'sparse' or r < 0.55:
			skip = rng.randint(0, min(255, left - 1))
		else:
			skip = rng.randint(0, min(8, left - 1))
		out.append(skip)
		pos += skip
		if pos == width:
			return bytes(out)
		left = width - pos
		# The run: 1 up to what is left, at most the byte's largest; the largest often enough.
		r = rng.random()
		if r < 0.08:
			run = min(maxrun, left)
		elif r < 0.25 and left <= maxrun:
			run = left                                   # the row ends exactly on this run
		elif style == 'sparse':
			run = rng.randint(1, min(3, maxrun, left))
		else:
			run = rng.randint(1, min(maxrun, left, rng.choice((4, 16, 64, 255))))
		if compressed:
			if rng.random() < 0.4:
				out += bytes([run * 2 + 1, rng.getrandbits(8)])
			else:
				out.append(run * 2)
				out += rng.randbytes(run)
		else:
			out.append(run)
			out += rng.randbytes(run)
		pos += run
		if pos == width:
			return bytes(out)


def make_frame(rng, width, height, xoff, yoff, compressed, room):
	"""A valid frame of at most `room` bytes (fewer pixels when a dense one does not fit)."""
	for attempt in range(4):
		rows = []
		for _ in range(height):
			r = rng.random()
			style = 'empty' if r < 0.1 else 'sparse' if (r < 0.3 or attempt >= 2) else 'dense'
			rows.append(_row(rng, width, compressed, style))
		size = FRAME_HEADER + 2 * height + sum(len(r) for r in rows)
		if size <= room:
			break
	else:
		raise ValueError(f'frame {width}x{height} does not fit in {room} bytes')
	head = struct.pack('<Hhhhh', 1 if compressed else 0, width, height, xoff, yoff)
	table = bytearray()
	data = bytearray()
	at = FRAME_HEADER + 2 * height
	for k, r in enumerate(rows):
		entry = FRAME_HEADER + 2 * k
		table += struct.pack('<H', at + len(data) - entry)
		data += r
	return head + bytes(table) + bytes(data)


def skip_frame(rng, values, buffer):
	"""A frame from the inputs fw, fh, fxoff, fyoff, fcomp (sizes 1 and up; see make_frame),
	then zeros up to the buffer's size."""
	w, h = _s16(values['fw']), _s16(values['fh'])
	frame = make_frame(rng, w, h, _s16(values['fxoff']), _s16(values['fyoff']), values['fcomp'] & 1, buffer.size)
	return frame + bytes(buffer.size - len(frame))


def mix_table(rng, values, buffer):
	"""SDDXF's / SDFDXF's mix table: mix[s] for each shape pixel s (0FFh, draw s itself, about
	one entry in three), then the 255 blend rows mix[m * 256 + p]."""
	head = bytes(0xFF if rng.random() < 0.33 else rng.getrandbits(8) for _ in range(256))
	return head + rng.randbytes(buffer.size - 256)


def _s16(v):
	v &= 0xFFFF
	return v - 0x10000 if v & 0x8000 else v


def _u16(v):
	return v & 0xFFFF


# ---- shapers: relations among the inputs ------------------------------------------------------

def _clip_in_pitch(rng, v):
	"""The clip rectangle's columns inside the rows' pitch, as every Vport the game builds has
	them (x1 <= x2 < pitch); rows were drawn inside the 200-row table already."""
	pitch = v['pitch']
	x1 = rng.randint(0, pitch - 1)
	x2 = rng.randint(x1, pitch - 1)
	v['x1'], v['x2'] = x1, x2
	if _s16(v['y2']) < _s16(v['y1']):                # the edge phase ignores `ge`
		v['y1'], v['y2'] = v['y2'], v['y1']


def vport_clip(rng, v, t, edge):
	"""A proper clip rectangle inside the pitch (see _clip_in_pitch)."""
	_clip_in_pitch(rng, v)


def clear_clip(rng, v, t, edge):
	"""ClearViewport: a proper clip inside the pitch; one case in twenty x2 < x1 (a 16-bit
	width of 65 5xx), one in twenty y2 = y1 - 1 (no rows). Rows are never fewer than that
	(see the target's note)."""
	_clip_in_pitch(rng, v)
	r = rng.random()
	if r < 0.05:
		v['x2'] = _u16(v['x1'] - rng.randint(1, 3))
	elif r < 0.10:
		v['y2'] = _u16(v['y1'] - 1)


def copy_clips(rng, v, t, edge):
	"""CopyViewport: two proper clips, each inside its pitch (dpitch, spitch); a few with
	x2 < x1 on one side (16-bit widths), or one side's y2 = y1 - 1 (no rows: nothing copied).
	Both row tables are entered at the source's top row for as many rows as the smaller clip
	has, so they stay inside the 200-row tables."""
	for p in ('d', 's'):
		pitch = v[p + 'pitch']
		x1 = rng.randint(0, pitch - 1)
		v[p + 'x1'], v[p + 'x2'] = x1, rng.randint(x1, pitch - 1)
		if _s16(v[p + 'y2']) < _s16(v[p + 'y1']):
			v[p + 'y1'], v[p + 'y2'] = v[p + 'y2'], v[p + 'y1']
	r = rng.random()
	side = rng.choice('ds')
	if r < 0.05:
		v[side + 'x2'] = _u16(v[side + 'x1'] - rng.randint(1, 3))
	elif r < 0.08:
		v[side + 'y2'] = _u16(v[side + 'y1'] - 1)


def row_table_d(rng, values, buffer):
	"""Row offsets y * dpitch (CopyViewport's destination)."""
	return struct.pack(f'<{buffer.size // 2}H', *((y * values['dpitch']) & 0xFFFF for y in range(buffer.size // 2)))


def row_table_s(rng, values, buffer):
	"""Row offsets y * spitch (CopyViewport's source)."""
	return struct.pack(f'<{buffer.size // 2}H', *((y * values['spitch']) & 0xFFFF for y in range(buffer.size // 2)))


def box_args(rng, v, t, edge):
	"""DrawBox / DrawRectangle: a proper clip inside the pitch, and the box's corners. Inverted
	corners (x2 < x1, y2 < y1) are kept, one direction at a time: the assembly fills them with
	16-bit counts (65 532 bytes a row, or 65 536 rows); both at once would be 2^31 stores, which
	neither side can run in a case's time."""
	_clip_in_pitch(rng, v)
	bx1, bx2, by1, by2 = (_s16(v[n]) for n in ('bx1', 'bx2', 'by1', 'by2'))
	if not edge:
		r = rng.random()
		cx1, cx2, cy1, cy2 = v['x1'], v['x2'], v['y1'], v['y2']
		if r < 0.7:
			# Corners near the clip edges, each side in, on or past its edge.
			near = lambda a, b: rng.choice((a - rng.randint(1, 40), a, a + rng.randint(0, 3), b - rng.randint(0, 3), b,
			                                b + rng.randint(1, 40), rng.randint(a, b)))
			bx1, bx2 = sorted((near(cx1, cx2), near(cx1, cx2)))
			by1, by2 = sorted((near(cy1, cy2), near(cy1, cy2)))
			if r < 0.05:
				bx1, bx2 = bx2, bx1 - rng.randint(1, 3)       # inverted across: x
			elif r < 0.08:
				by1, by2 = by2, by1 - rng.randint(1, 3)       # inverted across: y
	if bx2 < bx1 and by2 < by1:
		by1, by2 = by2, by1
	for n, val in zip(('bx1', 'bx2', 'by1', 'by2'), (bx1, bx2, by1, by2)):
		v[n] = _u16(val)


def line_args(rng, v, t, edge):
	"""DrawLine: a proper clip inside the pitch; ends mostly near the viewport (both in, one
	in, both out across it, on its edges); the edge phase and a few random cases keep the
	extremes (whose clipping arithmetic overflows 16 bits)."""
	_clip_in_pitch(rng, v)
	if edge or rng.random() < 0.1:
		return
	cx1, cx2, cy1, cy2 = v['x1'], v['x2'], v['y1'], v['y2']
	pick = lambda a, b, m: rng.choice((rng.randint(a, b), rng.randint(a - m, b + m), a, b, a - 1, b + 1,
	                                   rng.randint(-400, 700)))
	for n, (a, b, m) in (('lx1', (cx1, cx2, 60)), ('lx2', (cx1, cx2, 60)), ('ly1', (cy1, cy2, 40)),
	                     ('ly2', (cy1, cy2, 40))):
		v[n] = _u16(pick(a, b, m))
	r = rng.random()
	if r < 0.08:
		v['lx2'] = v['lx1']                                   # vertical
	elif r < 0.16:
		v['ly2'] = v['ly1']                                   # horizontal
	elif r < 0.22:
		d = rng.randint(-80, 80)
		v['lx2'], v['ly2'] = _u16(_s16(v['lx1']) + d), _u16(_s16(v['ly1']) + rng.choice((d, -d)))   # diagonal


def rect_args(rng, v, t, edge):
	"""SaveRect / RestoreRect: a proper clip inside the pitch; the rect near it, in, across
	or past each edge, sizes 1 and up mostly; a few inverted (x2 < x1: 16-bit counts)."""
	_clip_in_pitch(rng, v)
	if edge:
		if _s16(v['ry2']) < _s16(v['ry1']) - 1:
			v['ry2'] = v['ry1']           # 65 536 rows (see the target's note); x stays as drawn
		return
	cx1, cx2, cy1, cy2 = v['x1'], v['x2'], v['y1'], v['y2']
	near = lambda a, b: rng.choice((a - rng.randint(1, 40), a, a + rng.randint(0, 3), b - rng.randint(0, 3), b,
	                                b + rng.randint(1, 40), rng.randint(a, b)))
	rx1, rx2 = sorted((near(cx1, cx2), near(cx1, cx2)))
	ry1, ry2 = sorted((near(cy1, cy2), near(cy1, cy2)))
	r = rng.random()
	if r < 0.05:
		rx1, rx2 = rx2, rx1 - rng.randint(1, 3)
	elif r < 0.08:
		ry2 = ry1 - 1                                         # zero rows: 65 536 rows of wide pixels
	for n, val in zip(('rx1', 'ry1', 'rx2', 'ry2'), (rx1, ry1, rx2, ry2)):
		v[n] = _u16(val)


def _frame_place(rng, v, flipped):
	_clip_in_pitch(rng, v)
	w, xoff, yoff, h = _s16(v['fw']), _s16(v['fxoff']), _s16(v['fyoff']), _s16(v['fh'])
	cx1, cx2, cy1, cy2 = v['x1'], v['x2'], v['y1'], v['y2']
	r = rng.random()
	if r < 0.75:
		# The frame's left column and top row near a clip edge, so that each side is cut, or
		# the frame just fits, or just misses.
		left = rng.choice((cx1 - rng.randint(0, w), cx2 - rng.randint(0, w), cx1, cx2 - w + 1, cx2 + 1, cx1 - w,
		                   rng.randint(cx1 - w, cx2)))
		top = rng.choice((cy1 - rng.randint(0, h), cy2 - rng.randint(0, h), cy1, cy2 - h + 1, cy2 + 1, cy1 - h,
		                  rng.randint(cy1 - h, cy2)))
		# x, y is where the hot spot lands: sfXOff in from the left (from the right, flipped).
		v['x'] = _u16(left + ((w - 1 - xoff) if flipped else xoff))
		v['y'] = _u16(top + yoff)


def frame_place(rng, v, t, edge):
	"""SkipDraw and the drawers placed like it: a proper clip inside the pitch, and the frame
	placed across its edges three cases in four (else x, y as drawn)."""
	if not edge:
		_frame_place(rng, v, False)
	else:
		_clip_in_pitch(rng, v)


def flip_frame_place(rng, v, t, edge):
	"""As frame_place for the mirrored drawers (the hot spot sfXOff in from the right)."""
	if not edge:
		_frame_place(rng, v, True)
	else:
		_clip_in_pitch(rng, v)


# ---- known differences ---------------------------------------------------------------------------

WORD_WRAP = re.compile(r'call \d+: fault: #GP \(emulated\): ([124])-byte (read|write) past offset FFFFh of '
                       r'selector ([0-9A-F]{4})h \(a wrap the 286 faults on\) at [0-9A-F]{4}:[0-9A-F]{4}$')


def word_wrap_fault(t, v, dos, port, problems, ctx):
	"""DOS stopped with the processor's segment-limit fault: a word (or dword) string move or
	store whose second byte would be at offset 10000h of a 64K pixel or buffer segment (the 286
	and 386 raise #GP; the harness gets it from the guard after each slot). The port addresses
	the same memory with 16-bit offsets that wrap (segmem.h) and goes on. Accepted only when
	that fault is the case's one problem and it is in a buffer the target declares; the port
	side then has no DOS result to be compared with. (Unicorn splits the access at the page
	boundary and reports the part that faulted, often as a 1-byte access at offset 10000h; no
	single-byte instruction can reach that offset, its offsets being 16-bit, so any access
	there is the spill of a word or dword.)"""
	if len(problems) != 1:
		return False
	m = WORD_WRAP.match(problems[0])
	return bool(m) and int(m[3], 16) in ctx['bufsel'].values()


word_wrap_fault.problems = True


def transform_screen_si(t, v, dos, port):
	"""TransformScreen: the assembly never sets si (`mov si, si`), so it reads the screen from
	the caller's si, wrapping at 64K, in place; the port reads from 0 (cpyvd.cpp says so).
	Accepted only where DOS matches that model with the entry si and the port the same model
	with si = 0, and they differ."""
	si0 = v['regs']['si']
	pre = v['buf:screen']
	table = v['buf:table']

	def model(si):
		# Pixel k (0 to 63 999) becomes table[screen[(si + k) & 0FFFFh]], in order, in place: up
		# to the wrap the byte read is still the original; after it, (si + k) - 10000h < k is a
		# pixel already done, d = 10000h - si behind.
		n = 320 * 200
		s = bytearray(pre)
		d = 0x10000 - si
		n1 = min(n, d)
		s[0:n1] = bytes(pre[si:si + n1]).translate(table)
		k = n1
		while k < n:
			e = min(n, k + d)
			s[k:e] = bytes(s[k - d:e - d]).translate(table)
			k = e
		return bytes(s)

	if len(dos) != 1 or len(port) != 1:
		return False
	return dos[0]['buf:screen'] == model(si0) and port[0]['buf:screen'] == model(0) and si0 != 0


# VDLINE.ASM's four `idiv bx` (segment 2Ah of U8.EXE, read with iced-x86: 0148h right edge,
# 0172h left edge, 01C5h bottom, 01F2h top), in the order the clipping reaches them.
DRAWLINE_IDIV = (0x0148, 0x0172, 0x01C5, 0x01F2)
DE_FAULT = re.compile(r'call 1: fault: exception 0 \(#DE divide error\) at ([0-9A-F]{4}):([0-9A-F]{4})$')


def drawline_clip_dos(vp, x1, y1, x2, y2):
	"""VDLINE.ASM's clipping as its instructions do it, 16-bit, up to the first `idiv` whose
	quotient does not fit 16 bits (the 286 raises #DE): returns that idiv's index (0 to 3), or
	None when the clipping gets through (or gives up) without one."""
	vx1, vy1, vx2, vy2 = vp
	w = _s16
	if x2 < x1:
		x1, x2, y1, y2 = x2, x1, y2, y1
	upward = y2 < y1
	top, bottom = (y2, y1) if upward else (y1, y2)
	if x2 < vx1 or x1 > vx2 or bottom < vy1 or top > vy2:
		return None

	def step(k, a, b, c):
		# imul dx (dx:ax = a * b, signed), idiv bx (truncated toward zero).
		a, b, c = w(a), w(b), w(c)
		if c == 0:
			return k, None
		p = a * b
		q = abs(p) // abs(c) * (1 if (p >= 0) == (c > 0) else -1)
		return (k, None) if not -0x8000 <= q <= 0x7FFF else (None, q)

	if x2 > vx2:
		k, q = step(0, vx2 - x1, y2 - y1, x2 - x1)
		if k is not None:
			return k
		y2, x2 = w(q + y1), vx2
	if x1 < vx1:
		k, q = step(1, vx1 - x1, y2 - y1, x2 - x1)
		if k is not None:
			return k
		y1, x1 = w(q + y1), vx1
	if upward:
		x1, x2, y1, y2 = x2, x1, y2, y1
	if y2 < vy1 or y1 > vy2:
		return None
	if y2 > vy2:
		k, q = step(2, vy2 - y1, x2 - x1, y2 - y1)
		if k is not None:
			return k
		x2, y2 = w(q + x1), vy2
	if y1 < vy1:
		k, q = step(3, vy1 - y1, x2 - x1, y2 - y1)
		if k is not None:
			return k
	return None


def drawline_divide_overflow(t, v, dos, port, problems, ctx):
	"""DrawLine: the similar-triangles clipping divides 16-bit differences that wrap when the
	ends are more than 32 767 apart; the quotient then need not fit 16 bits and `idiv` raises
	#DE on DOS, while the port (vdline.cpp ClipStep) keeps the quotient's low word and draws on.
	Accepted only when the case's one problem is #DE at the very idiv that a model of the
	assembly's clipping (drawline_clip_dos) finds overflowing."""
	if len(problems) != 1 or dos:
		return False
	m = DE_FAULT.match(problems[0])
	if not m:
		return False
	vp = tuple(_s16(v[n]) for n in ('x1', 'y1', 'x2', 'y2'))
	k = drawline_clip_dos(vp, *(_s16(v[n]) for n in ('lx1', 'ly1', 'lx2', 'ly2')))
	return k is not None and int(m[2], 16) == DRAWLINE_IDIV[k]


drawline_divide_overflow.problems = True


def sdfdxf_place(rng, v, t, edge):
	"""FlipSkipDoubleTransformDraw: as flip_frame_place, with uncompressed frames one case in
	ten only. An uncompressed frame drawn whole (not cut at either side) almost always reaches
	SDFDXF.ASM's broken stack (FINDINGS-draw.md D4), after which the DOS routine runs on until
	the watchdog stops it; the game never draws one (the port's sdfdxf.cpp: no uncompressed
	frame of a translucent shape is flipped in FIXED.DAT). One in ten keeps the path covered."""
	flip_frame_place(rng, v, t, edge)
	if v['fcomp'] == 0 and rng.random() < 0.9:
		v['fcomp'] = 1


def sdfdxf_fatal_rows(v):
	"""Whether the port's sdfdxf.cpp stops with Fatal on this case (a whole raw row whose first
	run leaves ax nonzero: SDFDXF.ASM's stack breaks there), worked out independently from the
	frame, the screen and the mix table as the assembly's raw whole-row loop goes."""
	fr = v['buf:frame']
	comp, w, h, xoff, yoff = struct.unpack_from('<Hhhhh', fr, 0)
	vx1, vy1, vx2, vy2 = (_s16(v[n]) for n in ('x1', 'y1', 'x2', 'y2'))
	x, y = _s16(v['x']), _s16(v['y'])
	flip = w - 1 - xoff
	left, top = _s16(x - flip), _s16(y - yoff)
	if left > vx2 or _s16(left + w - 1) < vx1 or top > vy2 or _s16(top + h - 1) < vy1:
		return False                                      # missed: returns 1
	if comp & 1 or left < vx1 or _s16(left + w - 1) > vx2:
		return False                                      # not the raw whole-row path
	skip_rows = vy1 - top if top < vy1 else 0
	rows = (h - skip_rows) & 0xFFFF
	if _s16(top + h - 1) > vy2:
		rows = (rows - (_s16(top + h - 1) - vy2)) & 0xFFFF
	ytab = v['buf:ytable']
	mix = v['buf:mix']
	mem = bytearray(v['buf:pixels'])
	pitch = (struct.unpack_from('<H', ytab, 2)[0] - struct.unpack_from('<H', ytab, 0)[0]) & 0xFFFF
	ri = (top + skip_rows) & 0xFFFF
	di = (struct.unpack_from('<H', ytab, 2 * ri)[0] - flip + x + w - 1) & 0xFFFF
	row = skip_rows
	while True:
		entry = FRAME_HEADER + 2 * row
		si = entry + struct.unpack_from('<H', fr, entry)[0]
		ax = w - fr[si]
		if ax & 0xFFFF:
			d = (di - fr[si]) & 0xFFFF
			n = fr[si + 1]
			si += 2
			dx = 0
			for _ in range(n or 0x10000):
				s = fr[si]
				si += 1
				m = mix[s]
				out = s
				dx = m
				if m != 0xFF:
					out = mix[((m << 8) + mem[d]) & 0xFFFF]
					dx = out
				mem[d] = out
				d = (d - 1) & 0xFFFF
			if (ax - dx) & 0xFFFF:
				return True
		di = (di + pitch) & 0xFFFF
		row += 1
		rows = (rows - 1) & 0xFFFF
		if rows == 0:
			return False


def sdfdxf_stack(t, v, dos, port, problems, ctx):
	"""FlipSkipDoubleTransformDraw on an uncompressed frame drawn whole: SDFDXF.ASM pushes each
	run's length and pops one per row, and takes the last pixel drawn (not the run length) from
	the pixels left, so a row whose first run does not end it leaves the stack unbalanced; the
	routine then draws from and to wherever the popped words point and returns (if at all)
	through a corrupt frame. The port stops there with Fatal (sdfdxf.cpp). Accepted only when
	an independent model of that row loop (sdfdxf_fatal_rows) says a row breaks the stack, the
	port did call Fatal (draw_fatal = 1, the glue returns -1), and the DOS side differs in any
	way (what it does after the stack breaks follows no model)."""
	if not sdfdxf_fatal_rows(v):
		return False
	host = ctx['host']
	addr, size = host.global_('draw_fatal')
	if int.from_bytes(host.read(addr, size), 'little') != 1 or not port or port[0].get('ret') != 0xFFFF:
		return False
	return bool(problems) or dos != port


sdfdxf_stack.problems = True


def scale_args(rng, v, t, edge):
	"""scale: a proper clip inside the pitch; the target rectangle near it (in, across or past
	each edge), mostly smaller than the frame (a shrink), sometimes larger (drawn at the
	frame's size); one case in twenty-five an empty one (x2 = x1 - 1 or y2 = y1 - 1: the
	assembly's `div` by 0). Frame widths stay at most 322: SCALE.ASM's lineBuffer holds 324
	bytes and its fill writes srcW / 2 + 1 words (scale.cpp; the game's widest frame is 307)."""
	_clip_in_pitch(rng, v)
	if _s16(v['fw']) > 322:
		v['fw'] = 322
	if edge:
		return
	cx1, cx2, cy1, cy2 = v['x1'], v['x2'], v['y1'], v['y2']
	w, h = _s16(v['fw']), _s16(v['fh'])
	dw = max(1, rng.choice((w // rng.randint(1, 6), rng.randint(1, w), w, w + rng.randint(1, 20))))
	dh = max(1, rng.choice((h // rng.randint(1, 6), rng.randint(1, h), h, h + rng.randint(1, 20))))
	sx1 = rng.choice((cx1 - rng.randint(0, dw), cx2 - rng.randint(0, dw), rng.randint(cx1, cx2), cx1, cx2 - dw + 1))
	sy1 = rng.choice((cy1 - rng.randint(0, dh), cy2 - rng.randint(0, dh), rng.randint(cy1, cy2), cy1, cy2 - dh + 1))
	sx2, sy2 = sx1 + dw - 1, sy1 + dh - 1
	r = rng.random()
	if r < 0.02:
		sx2 = sx1 - 1
	elif r < 0.04:
		sy2 = sy1 - 1
	for n, val in zip(('sx1', 'sy1', 'sx2', 'sy2'), (sx1, sy1, sx2, sy2)):
		v[n] = _u16(val)


SCALE_DIV = (0x00DB, 0x0103)    # SCALE.ASM's two `div` (segment 27h), read with iced-x86


def scale_divide(t, v, dos, port, problems, ctx):
	"""scale with an empty target rectangle (x2 = x1 - 1 or y2 = y1 - 1) that the viewport
	test lets through: SCALE.ASM's `div dstW` / `div dstH` raises #DE (DOS ends the game), the
	port calls Fatal before drawing (scale.cpp). Accepted only when the case's one problem is
	#DE at the div for the empty side, the port did call Fatal (draw_fatal = 1), and it left
	the pixels and lineBuffer as they were."""
	if len(problems) != 1 or dos or len(port) != 1:
		return False
	m = DE_FAULT.match(problems[0])
	if not m:
		return False
	dw = (_s16(v['sx2']) - _s16(v['sx1']) + 1) & 0xFFFF
	dh = (_s16(v['sy2']) - _s16(v['sy1']) + 1) & 0xFFFF
	want = SCALE_DIV[0] if dw == 0 else SCALE_DIV[1] if dh == 0 else None
	if want is None or int(m[2], 16) != want:
		return False
	host = ctx['host']
	addr, size = host.global_('draw_fatal')
	if int.from_bytes(host.read(addr, size), 'little') != 1:
		return False
	return port[0]['buf:pixels'] == v['buf:pixels'] and port[0]['global:lineBuffer'] == bytes(324)


scale_divide.problems = True


GENERATORS = {'skip_frame': skip_frame, 'mix_table': mix_table, 'row_table_d': row_table_d, 'row_table_s': row_table_s}
SHAPERS = {'vport_clip': vport_clip, 'clear_clip': clear_clip, 'copy_clips': copy_clips, 'box_args': box_args, 'line_args': line_args, 'rect_args': rect_args,
           'frame_place': frame_place, 'flip_frame_place': flip_frame_place, 'sdfdxf_place': sdfdxf_place,
           'scale_args': scale_args}
KNOWN_CHECKS = {'word_wrap_fault': word_wrap_fault, 'drawline_divide_overflow': drawline_divide_overflow, 'transform_screen_si': transform_screen_si,
                'sdfdxf_stack': sdfdxf_stack, 'scale_divide': scale_divide}
