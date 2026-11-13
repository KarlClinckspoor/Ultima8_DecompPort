"""The world family's structures (COLLIDE, AREAFIND, MOTCHECK, DLASM, CACHENOD): generators of
the buffers and globals the routines walk, laid out in the DOS layout from one description,
and the conversions (convs.py) to the port's layout where it differs.

Generators (targets.toml: fill = "gen:<name>") are called per case as f(rng, values, buffer)
and may also set case values (`values[...]`) that other buffers, globals (init = "<key>") and
arguments use: one generator builds a case's whole structure, the others hand out its parts,
so the parts are consistent with each other. `values['describe']` is printed in reports.
"""
import random
import struct

from .generators import GENERATORS
from . import convs

SEG = 0x10000


def _signed16(v):
	v &= 0xFFFF
	return v - 0x10000 if v & 0x8000 else v


def gen(name):
	def deco(f):
		if name in GENERATORS:
			raise ValueError(f'generator {name} defined twice')
		GENERATORS[name] = f
		return f
	return deco


# ---- COLLIDE: a shape frame in a 64K segment ---------------------------------------------------
# SHAPEFRAME (COLLIDE.ASM; the port's SKIPFRAME, skipdraw.h): flags (bit 0 compressed), width,
# height, xoff, yoff, then one word per row: the offset of the row's data from that word. A
# row is skip, run, pixels..., until a skip reaches the width; in a compressed frame run is
# count * 2 + fill, and a fill run has one pixel byte.

# The bytes of the segment around the frame: fixed for the run, never zero, so that a walk that
# leaves the frame (rows read through an overflowed row number, a malformed row) always
# progresses (a zero skip and a zero run would make no progress) and ends within a bounded
# distance on both sides (see glue_collide.cpp: the port reads a mirror of the segment).
_BACKGROUND = random.Random('collide background').randbytes(SEG).replace(b'\x00', b'\x01')


def _nonzero(rng, n):
	return rng.randbytes(n).replace(b'\x00', b'\x01')


def _frame_row(rng, width, compressed, malformed):
	out = bytearray()
	x = 0
	limit = 0
	while True:
		limit += 1
		room = max(0, width - x)
		r = rng.random()
		if r < 0.3:
			skip = 0
		elif r < 0.45 or limit > 40:
			skip = room                                   # reaches the end exactly
		else:
			skip = rng.randint(0, max(0, min(room, 255)))
		skip = min(skip, 255)
		out.append(skip)
		x += skip
		if x >= width:
			return bytes(out)
		room = width - x
		maxrun = min(room, 127 if compressed else 255)
		if malformed and rng.random() < 0.3:
			maxrun = 127 if compressed else 255           # a run past the frame's width
		count = rng.randint(1, max(1, maxrun))
		if compressed:
			fill = rng.random() < 0.5
			out.append(count * 2 + fill)
			out += _nonzero(rng, 1 if fill else count)
		else:
			out.append(count)
			out += _nonzero(rng, count)
		x += count


@gen('collide_frame')
def collide_frame(rng, v, buffer):
	"""A frame at a per-case offset `fo` of a 64K segment, the point (x, y) mostly placed on,
	at the edges of and just outside the frame's box, and edge cases of the header."""
	r = rng.random()
	compressed = rng.random() < 0.6
	flags = (1 if compressed else 0) | (rng.getrandbits(15) << 1 if rng.random() < 0.2 else 0)
	if r < 0.08:
		# Degenerate and extreme headers: no rows, no width, negative, the largest.
		width = rng.choice([0, 1, -1, -32768, 32767, 2])
		height = rng.choice([0, 1, -1, -32768, 2, 3])
	else:
		width = rng.choice([1, 2, 3, 7, 8, 31, 32, 33, 64]) if rng.random() < 0.3 else rng.randint(1, 160)
		height = rng.choice([1, 2, 3, 16]) if rng.random() < 0.3 else rng.randint(1, 48)
	if rng.random() < 0.1:
		xoff = rng.choice([0, -1, 32767, -32768, 1, width, width - 1])
		yoff = rng.choice([0, -1, 32767, -32768, 1, height, height - 1])
	else:
		xoff = rng.randint(-8, width + 8) if width > 0 else rng.randint(-8, 8)
		yoff = rng.randint(-8, height + 8) if height > 0 else rng.randint(-8, 8)
	malformed = rng.random() < 0.1
	rows = max(0, min(height, 48))
	wrow = width if 0 < width <= 1024 else 16
	data = bytearray()
	offs = []
	table = 10 + 2 * rows
	for i in range(rows):
		if i and rng.random() < 0.1:
			offs.append(offs[-1] - 2)                     # a row sharing the previous row's data
			continue
		pos = table + len(data)
		offs.append(pos - (10 + 2 * i))
		data += _frame_row(rng, wrow, compressed, malformed)
	xoff, yoff = _signed16(xoff), _signed16(yoff)
	frame = struct.pack('<HHHHH', flags, width & 0xFFFF, height & 0xFFFF, xoff & 0xFFFF, yoff & 0xFFFF)
	frame += b''.join(struct.pack('<H', o & 0xFFFF) for o in offs) + data
	# Where the frame sits: at the start, at the end, or anywhere in the segment.
	room = SEG - len(frame)
	fo = rng.choice([0, room, room - 1, 1, 0x8000 if room >= 0x8000 else 0]) if rng.random() < 0.25 else \
	    rng.randint(0, room)
	v['fo'] = fo
	# The point: on the frame's box (and one outside each edge) three cases in four. The
	# frame's column is x - ox + xoff; ox, oy and the coordinates keep their full range.
	if rng.random() < 0.75:
		ox, oy = _signed16(v['ox']), _signed16(v['oy'])
		w = width if width > 0 else 4
		h = height if height > 0 else 4
		col = rng.choice([-1, 0, w - 1, w, w + 1, -2]) if rng.random() < 0.3 else rng.randint(0, max(0, w - 1))
		row = rng.choice([-1, 0, h - 1, h, h + 1]) if rng.random() < 0.3 else rng.randint(0, max(0, h - 1))
		if rng.random() < 0.06:
			# hot spot + (y - oy) past 32767: the 16-bit row is negative but the signed test
			# (jl after the add) passes, and the row table is read at a wrapped offset.
			row = 32768 - yoff + rng.randint(0, 40000) if rng.random() < 0.5 else row
			col = 32768 - xoff + rng.randint(0, 40000) if rng.random() < 0.5 else col
		v['x'] = (ox - xoff + col) & 0xFFFF
		v['y'] = (oy - yoff + row) & 0xFFFF
	# Out of the domain: a column within 510 of 32767 inside the width. The walk adds a skip
	# and a run (up to 255 each) to its 16-bit column before comparing, so there it can wrap
	# negative and walk on, on both sides, until it happens to land on the column (DOS: maybe
	# never, a hang; port: off the end of its memory). Only a frame over 32000 pixels wide has
	# such columns; the game's are at most a screen wide.
	col16 = _signed16(xoff + _signed16(v['x'] - v['ox']))
	if xoff + _signed16(v['x'] - v['ox']) >= 0 and 32767 - 510 <= col16 < width:
		v['x'] = (v['x'] - 1000) & 0xFFFF
	seg = bytearray(_BACKGROUND)
	seg[fo:fo + len(frame)] = frame
	v['describe'] = (f'frame at {fo:04X}h: flags {flags:04X}h, width {width}, height {height}, xoff {xoff}, '
	                 f'yoff {yoff}, {len(frame)} bytes')
	return bytes(seg)


def collide_stats(t, v, dos):
	"""Which way each case went, from the frame header (as the assembly reads it)."""
	from collections import Counter
	c = Counter()
	seg, fo = v['buf:frame'], v['fo']
	width, height, xoff, yoff = struct.unpack_from('<hhhh', seg, fo + 2)     # the frame lies inside
	x = _signed16(v['x'] - v['ox'])
	y = _signed16(v['y'] - v['oy'])
	rs, cs = yoff + y, xoff + x
	if rs < 0 or _signed16(rs) >= height:
		c['outside the rows'] += 1
	elif cs < 0 or _signed16(cs) >= width:
		c['outside the columns'] += 1
	else:
		c['walked a row'] += 1
		c['row overflowed (negative 16-bit row)'] += _signed16(rs) < 0
		c['column overflowed'] += _signed16(cs) < 0
		if dos:
			c['hit'] += dos[0].get('ret') == 1
	c['frame in the last 4K of the segment'] += fo >= SEG - 0x1000
	return c


def stub_stats(t, v, dos):
	"""Calls of each stub (DOS side), and cases by number of calls."""
	from collections import Counter
	c = Counter()
	if not dos:
		return c
	r = dos[-1]
	n = r.get('stub calls', 0)
	c[f'cases with {n if n < 5 else "5+"} stub calls'] += 1
	for k, text in r.items():
		if k.startswith('stub call ') and isinstance(text, str):
			c[text.split('(')[0]] += 1
	return c


STATS = {'collide': collide_stats, 'stubs': stub_stats}


# ---- item arrays (ItemData) and AREAFIND's finder ---------------------------------------------
# ItemData's arrays are far pointers in DGROUP on the DOS side (globals with init =
# "farptr:<buffer>") and host pointers the glue sets on the port side; both index the same
# MAX_ITEMS entries. Item numbers stay below MAX_ITEMS (9216), as the game's do: the DOS code
# doubles them in 16 bits (`add si, si`), which would wrap at 8000h, an index the port's
# arrays do not have.

MAX_ITEMS = 9216
VT_AREA_ITEM_FINDER = 0x08A2            # itemfind.h: the DGROUP offsets of the vtables (U8.MAP)
VT_SURFACE_ITEM_FINDER = 0x0B3C
VT_RECURSIVE_AREA_ITEM_FINDER = 0x88A6
AREA_FINDER = struct.Struct('<HHH32sHHHHHH')   # referent, vptr, first, criteria, left, top, right, bottom, curX, curY


def _u16_near(rng, edges, lo=0, hi=0xFFFF):
	return rng.choice(edges) & 0xFFFF if rng.random() < 0.3 else rng.randint(lo, hi)


def _area_rect(rng, v):
	"""left, top, right, bottom (unsigned, edges included) and a point on, at or just past
	their edges. Rectangles may be empty or inside out."""
	ex = [0, 1, 0x7FFF, 0x8000, 0xFFFE, 0xFFFF]
	left, top = _u16_near(rng, ex), _u16_near(rng, ex)
	if rng.random() < 0.8:
		right = min(0xFFFF, left + rng.choice([0, 1, rng.randint(0, 1024)]))
		bottom = min(0xFFFF, top + rng.choice([0, 1, rng.randint(0, 1024)]))
	else:
		right, bottom = _u16_near(rng, ex), _u16_near(rng, ex)
	pick = lambda a, b: rng.choice([a - 1, a, a + 1, b - 1, b, b + 1, rng.randint(min(a, b), max(a, b))]) & 0xFFFF
	x, y = pick(left, right), pick(top, bottom)
	if rng.random() < 0.1:
		x, y = rng.getrandbits(16), rng.getrandbits(16)
	return left, top, right, bottom, x, y


@gen('area_world')
def area_world(rng, v, buffer):
	"""The finder (AreaItemFinder, 50 bytes), and in v the item arrays it is searched against:
	for inArea one item at the finder's referent; for findNext region lists through
	nextArray (chains of distinct items ending in 0, so every walk ends), the item positions
	inside, on and outside the rectangle, and `area_lists` (what gotoNextList may put in the
	referent: 0, list heads, any listed item)."""
	left, top, right, bottom, x, y = _area_rect(rng, v)
	xa = bytearray(2 * MAX_ITEMS)
	ya = bytearray(2 * MAX_ITEMS)
	nxt = bytearray(2 * MAX_ITEMS)
	items = rng.sample(range(1, MAX_ITEMS), 40)
	if rng.random() < 0.1:
		items[:4] = [MAX_ITEMS - 1, 1, MAX_ITEMS - 2, 2]
	# Region lists: chains of 0 to 8 items.
	lists, heads, k = [], [0], 0
	while k < len(items):
		n = rng.randint(0, 8)
		chain = items[k:k + n]
		k += max(n, 1)
		for a, b in zip(chain, chain[1:]):
			struct.pack_into('<H', nxt, 2 * a, b)
		if chain:
			heads.append(chain[0])
			lists.append(chain)
	listed = [i for c in lists for i in c]
	for i in listed:
		px, py = (x, y) if rng.random() < 0.3 else _area_rect(rng, v)[4:] if rng.random() < 0.3 else \
		    (rng.choice([left, right, (left + right) // 2, left - 1, right + 1]) & 0xFFFF,
		     rng.choice([top, bottom, (top + bottom) // 2, top - 1, bottom + 1]) & 0xFFFF)
		struct.pack_into('<H', xa, 2 * i, px)
		struct.pack_into('<H', ya, 2 * i, py)
	ref = rng.choice(listed + [0] * (1 + len(listed) // 8)) if listed else 0
	if v.get('area_mode') == 'inArea':
		ref = rng.choice([1, MAX_ITEMS - 1, 0, rng.randrange(MAX_ITEMS)]) if rng.random() < 0.2 else rng.randrange(MAX_ITEMS)
		struct.pack_into('<H', xa, 2 * ref, x)
		struct.pack_into('<H', ya, 2 * ref, y)
	vptr = rng.choice([VT_AREA_ITEM_FINDER] * 2 + [VT_SURFACE_ITEM_FINDER, VT_RECURSIVE_AREA_ITEM_FINDER])
	crit = rng.randbytes(32)
	cur = (rng.getrandbits(16), rng.getrandbits(16))
	v['area_x'], v['area_y'], v['area_next'] = bytes(xa), bytes(ya), bytes(nxt)
	v['area_lists'] = heads + listed
	v['describe'] = (f'finder referent {ref}, vtable {vptr:04X}h, rect ({left}, {top})-({right}, {bottom}); '
	                 f'item at ({x}, {y}); lists ' + ' '.join('>'.join(map(str, c)) for c in lists))
	return AREA_FINDER.pack(ref, vptr, rng.getrandbits(16), crit, left, top, right, bottom, *cur)


@gen('area_world_inarea')
def area_world_inarea(rng, v, buffer):
	v['area_mode'] = 'inArea'
	return area_world(rng, v, buffer)


@gen('from_case')
def from_case(rng, v, buffer):
	"""A buffer another generator built: the case value named like the buffer
	(`world_<buffer name>`, or for the item arrays `area_x`, ...). The buffer's name says which:
	`<key>` in values."""
	key = buffer.name
	data = v[key]
	if len(data) != buffer.size:
		raise ValueError(f'buffer {buffer.name}: {len(data)} bytes built, {buffer.size} declared')
	return data


# ---- CACHENOD: node headers in a cache block over 64K -----------------------------------------
# CacheNode (CACHENOD.ASM's CN_*; the port's cache.h, the same packed 29 bytes): type (word),
# handle, size (long), sizeDiff (byte), sum, next, prev (block thread), less, more (MRU or
# free thread), all links 32-bit offsets into the block. The block is CACHE_BLOCK bytes: the
# DOS side reaches it through one big descriptor (machine.define_big), so offsets past 64K and
# headers that straddle a 64K boundary are exercised as the game's multi-megabyte block has
# them. The routines have no branch on the block's size (the only branch is shiftUpAsm's
# handle test), so a larger block runs no other code.

CACHE_BLOCK = 0x30000
HDR = 29
CN = struct.Struct('<HHiBiiiii')


def _cache_offsets(rng, n, top, out=None):
	cand = [0, top, 0xFFFF - 3, 0x10000 - HDR + 1, 0x10000, 0xFFF0, 0x1FFF0, 0x20000 - 13, 0x2FF00]
	# Headers do not overlap (a link field must hold a node's offset, never another header's
	# size or sum: the routines would follow it out of the block); a node may be listed twice.
	out = list(out or [])
	while len(out) < n:
		o = rng.choice(cand) if rng.random() < 0.3 else rng.randint(0, top)
		o = min(max(o, 0), top)
		if all(o == p or abs(o - p) >= HDR for p in out):
			out.append(o)
	return out


def cache_world_build(rng, v, mode):
	block = bytearray(CACHE_BLOCK)
	top = CACHE_BLOCK - HDR
	first = []
	if mode in ('shift', 'shiftfree'):
		# The node moves `distance` bytes down (or up, a negative distance) and its header (and
		# for shiftUpAsm its size field's bytes) is copied: all inside the block.
		dist = rng.choice([1, 2, HDR, 0x10000, -1, -2, 0]) if rng.random() < 0.3 else rng.randint(-0x8000, 0x18000)
		this = rng.randint(max(0, dist), min(top, top + dist))
		first = [this]
		to = this - dist
		if mode == 'shift':
			room = CACHE_BLOCK - max(this, to)
			size = rng.choice([HDR, HDR + 1, room, room - 1, 0, 1, 2]) if rng.random() < 0.3 else rng.randint(0, room)
			size = min(size, room)
		v['carg'] = dist & 0xFFFFFFFF
	nodes = _cache_offsets(rng, 10, top, first)
	if rng.random() < 0.15:
		nodes[1] = nodes[0]                               # a node that is its own neighbour
	this = nodes[0]
	# Some data bytes between the headers, so copies move something (headers go over them).
	for _ in range(8):
		o = rng.randint(0, CACHE_BLOCK - 64)
		block[o:o + 64] = rng.randbytes(64)
	for o in nodes:
		hdl = rng.choice([0, 1, 63, 0xFFFD, 0xFFFE, 0xFFFF]) if rng.random() < 0.5 else rng.randint(0, 63)
		links = [rng.choice(nodes) for _ in range(4)]
		struct.pack_into('<HHiBiiiii', block, o, rng.getrandbits(16), hdl, rng.getrandbits(31) - (1 << 30),
		                 rng.getrandbits(8), rng.getrandbits(32) - (1 << 31), *links)
	if mode == 'shift':
		struct.pack_into('<i', block, this + 4, size)
	if mode == 'node':
		v['carg'] = rng.choice(nodes)
	cache = rng.randint(0, top - 0x3A) if rng.random() < 0.7 else rng.choice([0, top - 0x3A, 0xFFC6])
	v['cache_node'] = struct.pack('<I', this)
	v['cache_cache'] = struct.pack('<I', cache)
	v['cache_blockRoot'] = struct.pack('<I', rng.choice(nodes))
	v['cache_freeRoot'] = struct.pack('<I', rng.choice(nodes))
	v['cache_largestFreeNode'] = struct.pack('<I', rng.choice(nodes))
	v['cache_freeBytes'] = struct.pack('<i', rng.getrandbits(32) - (1 << 31))
	v['describe'] = (f'node {this:X}h, nodes ' + ' '.join(f'{o:X}h' for o in nodes) + f', arg {v.get("carg", 0):X}h, '
	                 f'cache {cache:X}h')
	return bytes(block)


for _mode in ('node', 'value', 'shift', 'shiftfree'):
	gen(f'cache_world_{_mode}')(lambda rng, v, buffer, _m=_mode: cache_world_build(rng, v, _m))


# ---- MOTCHECK: a mover's move against one item -------------------------------------------------
# The tracker (DOS layout, 32h bytes; glue_motcheck.cpp converts), the move's flags
# (MotionTrackerInternalFlags, 15h bytes, the same on both sides), and the item: its entries in
# ItemData's arrays and its typeflag record (8 bytes at GlobalTypes.typeFlags[type]). Most
# cases put the move through, next to or just short of the item's box, so that every face
# test and both collision paths are reached; some take coordinates and moves to the 16-bit
# extremes (where the products and the sign-extended differences matter).

NUM_TYPES = 2048
MT = struct.Struct('<HHhhh6shhhhhhhHHBHHH4sHBBB')     # DOS MotionTracker, 32h bytes
MF = struct.Struct('<hhhHHBHHBBBBBB')                 # MotionTrackerInternalFlags, 15h bytes


def _s(rng, lo, hi, edges=()):
	return rng.choice(list(edges)) if edges and rng.random() < 0.15 else rng.randint(lo, hi)


@gen('motion_world')
def motion_world(rng, v, buffer):
	extreme = rng.random() < 0.1
	item = rng.choice([0, 1, MAX_ITEMS - 1]) if rng.random() < 0.05 else rng.randrange(MAX_ITEMS)
	typ = rng.randrange(NUM_TYPES)
	tf = bytearray(rng.randbytes(8))
	if rng.random() < 0.3:
		tf[2] = (tf[2] & 0x0F) | rng.choice([0, 0x10, 0xF0])          # x size 0, 1, 15
		tf[3] = rng.choice([0, 0x01, 0x0F, 0x10, 0xF0, 0xFF, 0x11])     # y size / z size
	if rng.random() < 0.3:
		tf[0] &= ~0x41                                              # not fixed, not damaging
	status = rng.getrandbits(16)
	xs, ys, zs = (tf[2] >> 4) * 32, (tf[3] & 15) * 32, (tf[3] >> 4) * 8
	if status & 0x20:
		xs, ys = ys, xs
	if extreme:
		ix, iy = rng.choice([0, 1, 0x7FFF, 0x8000, 0xFFFF, rng.getrandbits(16)]), rng.choice([0, 0x8000, 0xFFFF, rng.getrandbits(16)])
	else:
		ix, iy = rng.randint(0x100, 0xFF00), rng.randint(0x100, 0xFF00)
	iz = rng.randrange(256)
	# The mover: size, and where it starts relative to the item's box (x - xs + 1 .. x).
	xd, yd, zd = (_s(rng, 1, 256, (0, 1, 32, 512, 0x7FFF, -1)) for _ in range(3))
	if extreme:
		move = [rng.choice([0, 1, -1, 0x7FFF, -0x8000, rng.randint(-0x8000, 0x7FFF)]) for _ in range(3)]
		frm = [rng.getrandbits(16), rng.getrandbits(16), rng.randrange(256)]
	else:
		# Start beside one face, move towards (or along, or away from) the box.
		frm = [ix - xs // 2 + rng.randint(-300, 300), iy - ys // 2 + rng.randint(-300, 300), iz + rng.randint(-60, 60)]
		tgt = [ix - rng.randint(0, max(xs, 1)), iy - rng.randint(0, max(ys, 1)), iz + rng.randint(0, max(zs, 1))]
		move = [(t - f) + rng.randint(-8, 8) if rng.random() < 0.7 else rng.randint(-200, 200) for t, f in zip(tgt, frm)]
		for k in range(3):
			if rng.random() < 0.2:
				move[k] = 0
		frm = [frm[0] & 0xFFFF, frm[1] & 0xFFFF, max(0, min(255, frm[2]))]
	move = [max(-0x8000, min(0x7FFF, m)) for m in move]
	to = [(frm[0] + move[0]) & 0xFFFF, (frm[1] + move[1]) & 0xFFFF, (frm[2] + move[2]) & 0xFF]
	if rng.random() < 0.3:
		to[2] = (iz + zs + rng.choice([0, 0, 1, -1, rng.randint(0, 20)])) & 0xFF   # standing on the item
	floor_gap = rng.choice([0, 1, 255, 0x7FFF, -1, rng.randint(0, 64)])
	tracker = MT.pack(rng.getrandbits(16), rng.getrandbits(16), xd, yd, zd, rng.randbytes(6),
	                  *(rng.getrandbits(15) for _ in range(6)), floor_gap,
	                  rng.getrandbits(16), rng.getrandbits(16), rng.getrandbits(8), rng.getrandbits(16),
	                  rng.getrandbits(16), rng.getrandbits(16), rng.randbytes(4), rng.getrandbits(16),
	                  rng.getrandbits(8), rng.getrandbits(8), rng.getrandbits(8))
	flags = MF.pack(move[0], move[1], move[2], frm[0], frm[1], frm[2], to[0], to[1], to[2],
	                rng.choice([0, 1, 1, 0x80]), rng.getrandbits(8), rng.getrandbits(8),
	                rng.choice([0, 0, 1, 0x40]), rng.getrandbits(8))
	put = lambda size, i, val, fmt='<H': bytes(struct.pack_into(fmt, b := bytearray(size), i, val) or b)
	v['item'] = item
	v['mot_flags'] = flags
	v['mot_x'] = put(2 * MAX_ITEMS, 2 * item, ix)
	v['mot_y'] = put(2 * MAX_ITEMS, 2 * item, iy)
	v['mot_z'] = put(MAX_ITEMS, item, iz, '<B')
	v['mot_type'] = put(2 * MAX_ITEMS, 2 * item, typ)
	v['mot_status'] = put(2 * MAX_ITEMS, 2 * item, status)
	tfs = bytearray(8 * NUM_TYPES)
	tfs[8 * typ:8 * typ + 8] = tf
	v['mot_typeflags'] = bytes(tfs)
	v['describe'] = (f'item {item} at ({ix}, {iy}, {iz}) size ({xs}, {ys}, {zs}) type {typ} flags {tf.hex(" ")} '
	                 f'status {status:04X}h; mover {xd}x{yd}x{zd} from {frm} move {move} to {to}, floorGap {floor_gap}')
	return tracker
