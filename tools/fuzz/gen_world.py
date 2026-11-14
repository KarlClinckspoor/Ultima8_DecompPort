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

GENERATORS = {}                 # merged into the harness by its family-module loader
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


def return_stats(t, v, dos):
	"""How often each return value came back (DOS side, first call)."""
	from collections import Counter
	return Counter({f'returned {dos[0]["ret"]}': 1}) if dos and 'ret' in dos[0] else Counter()


STATS = {'collide': collide_stats, 'stubs': stub_stats, 'returns': return_stats}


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
	"""A buffer another generator of the case built: the case value named like the buffer."""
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


# ---- DLASM: display-list nodes and edges ------------------------------------------------------
# DOS (DLIST.INC): nodes and edges in segments of their own, named by their offsets there. The
# port (dlist.h): blocks of slots, named by slot number, nodes with an 8-byte vtable pointer
# first. One description below (field, DOS offset, size, what it holds); the port's offsets
# come from the compiled port (glue_dlasm.cpp: fz_dl_offset, by field name), so the two
# cannot drift. Names are converted (DOS node i at offset i * DL_NODE_STRIDE, edge j at
# j * DL_EDGE_STRIDE; port slot i, j; 0 is none on both), vtable words to the port objects'
# vtable pointers (DL_ItemNode's and DL_ShadowSquareNode's DGROUP vtables; the glue's node
# classes whose draw() is the stub). Comparison is of DOS-layout bytes: the port's state is
# converted back.

DL_NODE_STRIDE = 40                    # DLITEMNODE is 39 bytes
DL_EDGE_STRIDE = 12
DL_VT = {0x5931: 1, 0x59DB: 2}         # U8.MAP: DL_ItemNode::, DL_ShadowSquareNode:: (vtables in DGROUP)
DL_VT_DOS = {k: v for v, k in DL_VT.items()}
DL_NODE_FIELDS = [                     # name, DOS offset, size, holds
	('vptr', 0, 2, 'vptr'), ('markNext', 2, 2, 'node'), ('next', 4, 2, 'node'), ('prev', 6, 2, 'node'),
	('above', 8, 2, 'edge'), ('below', 10, 2, 'edge'), ('left', 12, 2, ''), ('top', 14, 2, ''),
	('right', 16, 2, ''), ('bottom', 18, 2, ''), ('flags', 20, 1, ''), ('referent', 21, 2, ''),
	('screenX', 23, 2, ''), ('screenY', 25, 2, ''), ('x', 27, 2, ''), ('y', 29, 2, ''), ('z', 31, 2, ''),
	('xd', 33, 2, ''), ('yd', 35, 2, ''), ('zd', 37, 2, ''),
]
DL_EDGE_FIELDS = [('upper', 'node'), ('lower', 'node'), ('nextAbove', 'edge'), ('prevAbove', 'edge'),
                  ('nextBelow', 'edge'), ('prevBelow', 'edge')]
DLN_WAITING, DLN_MARKED, DLN_DRAWING, DLN_SHADOW = 0x01, 0x08, 0x20, 0x40


class _DlLayout:
	"""The port's node layout, asked of the host once."""
	_cache = {}

	@classmethod
	def get(cls, host):
		if id(host) not in cls._cache:
			import ctypes
			lib = host.lib
			lib.fz_dl_offset.argtypes = [ctypes.c_char_p]
			lib.fz_dl_offset.restype = ctypes.c_int
			lib.fz_dl_slot.restype = ctypes.c_int
			lib.fz_dl_vptr.argtypes = [ctypes.c_int]
			lib.fz_dl_vptr.restype = ctypes.c_uint64
			offs = {}
			for name, _, _, holds in DL_NODE_FIELDS:
				if holds == 'vptr':
					continue
				o = lib.fz_dl_offset(name.encode())
				if o < 0:
					raise ValueError(f'glue_dlasm.cpp has no node field {name}')
				offs[name] = o
			vptrs = {k: lib.fz_dl_vptr(k) for k in (1, 2)}
			cls._cache[id(host)] = (lib.fz_dl_slot(), offs, vptrs)
		return cls._cache[id(host)]


def _name_to_index(v, stride, what):
	if v % stride:
		raise ValueError(f'{what} name {v:04X}h is not a multiple of {stride}')
	return v // stride


class DlNames:
	"""Names of nodes (or edges): for stub arguments, return values, port arguments."""

	def __init__(self, stride, what):
		self.stride, self.what = stride, what

	def dos_name(self, v, ctx):
		if v == 0:
			return 'none'
		return f'{self.what} {v // self.stride}' if v % self.stride == 0 else f'{self.what} name {v:04X}h (no {self.what})'

	def port_name(self, v, ctx):
		return 'none' if v == 0 else f'{self.what} {v}'

	def to_port_name(self, v, ctx):
		return _name_to_index(v, self.stride, self.what)


class DlNodes(DlNames):
	"""A node segment (DOS) / node block (port): DL_NODE_STRIDE-byte DOS slots."""

	def __init__(self):
		super().__init__(DL_NODE_STRIDE, 'node')

	def port_size(self, dos_size, host):
		return dos_size // DL_NODE_STRIDE * _DlLayout.get(host)[0]

	def to_port(self, dos, ctx):
		slot, offs, vptrs = _DlLayout.get(ctx.host)
		n = len(dos) // DL_NODE_STRIDE
		out = bytearray(n * slot)
		for i in range(n):
			d, p = i * DL_NODE_STRIDE, i * slot
			if not any(dos[d:d + DL_NODE_STRIDE]):
				continue                                  # an unused slot stays zero
			for name, off, size, holds in DL_NODE_FIELDS:
				val = int.from_bytes(dos[d + off:d + off + size], 'little')
				if holds == 'vptr':
					if val not in DL_VT:
						raise ValueError(f'node {i}: vtable word {val:04X}h is no node class the glue has')
					out[p:p + 8] = vptrs[DL_VT[val]].to_bytes(8, 'little')
					continue
				if holds == 'node':
					val = _name_to_index(val, DL_NODE_STRIDE, 'node')
				elif holds == 'edge':
					val = _name_to_index(val, DL_EDGE_STRIDE, 'edge')
				out[p + offs[name]:p + offs[name] + size] = val.to_bytes(size, 'little')
		return bytes(out)

	def to_dos(self, port, ctx):
		slot, offs, vptrs = _DlLayout.get(ctx.host)
		back = {v: DL_VT_DOS[k] for k, v in vptrs.items()}
		n = len(port) // slot
		out = bytearray(n * DL_NODE_STRIDE)
		for i in range(n):
			d, p = i * DL_NODE_STRIDE, i * slot
			if not any(port[p:p + slot]):
				continue
			for name, off, size, holds in DL_NODE_FIELDS:
				if holds == 'vptr':
					val = back.get(int.from_bytes(port[p:p + 8], 'little'), 0xEEEE)
				else:
					val = int.from_bytes(port[p + offs[name]:p + offs[name] + size], 'little')
					if holds == 'node':
						val *= DL_NODE_STRIDE
					elif holds == 'edge':
						val *= DL_EDGE_STRIDE
				out[d + off:d + off + size] = (val & ((1 << (8 * size)) - 1)).to_bytes(size, 'little')
		return bytes(out)

	def dos_ptr(self, off, ctx):
		return f'node {off // DL_NODE_STRIDE}' + (f'+{off % DL_NODE_STRIDE}' if off % DL_NODE_STRIDE else '')

	def port_ptr(self, off, ctx):
		slot = _DlLayout.get(ctx.host)[0]
		return f'node {off // slot}' + (f'+{off % slot} (port layout)' if off % slot else '')


class DlEdges(DlNames):
	"""The edge segment / block: the same 12-byte layout on both sides; names converted."""

	def __init__(self):
		super().__init__(DL_EDGE_STRIDE, 'edge')

	def port_size(self, dos_size, host):
		return dos_size

	def _conv(self, data, to_port):
		out = bytearray(data)
		for j in range(1, len(data) // 12):
			for k, (_, holds) in enumerate(DL_EDGE_FIELDS):
				o = 12 * j + 2 * k
				val = int.from_bytes(data[o:o + 2], 'little')
				stride = DL_NODE_STRIDE if holds == 'node' else DL_EDGE_STRIDE
				val = _name_to_index(val, stride, holds) if to_port else (val * stride) & 0xFFFF
				out[o:o + 2] = val.to_bytes(2, 'little')
		return bytes(out)

	def to_port(self, dos, ctx):
		return self._conv(dos, True)

	def to_dos(self, port, ctx):
		return self._conv(port, False)

	def dos_ptr(self, off, ctx):
		return f'edge {off // 12}+{off % 12}'

	port_ptr = dos_ptr


class DlNameArray:
	"""A run of 16-bit node names (a queue's head and tail; the shadow square grid)."""

	def port_size(self, dos_size, host):
		return dos_size

	def to_port(self, dos, ctx):
		return b''.join(_name_to_index(int.from_bytes(dos[i:i + 2], 'little'), DL_NODE_STRIDE, 'node').to_bytes(2, 'little')
		                for i in range(0, len(dos), 2))

	def to_dos(self, port, ctx):
		return b''.join(((int.from_bytes(port[i:i + 2], 'little') * DL_NODE_STRIDE) & 0xFFFF).to_bytes(2, 'little')
		                for i in range(0, len(port), 2))

	def dos_ptr(self, off, ctx):
		return f'+{off}'

	port_ptr = dos_ptr


class DlItemNode(DlNodes):
	"""One item node on its own (DL_ItemNode::compare's `this`): one DOS slot, one port slot."""

	def port_size(self, dos_size, host):
		return _DlLayout.get(host)[0]

	def to_port(self, dos, ctx):
		return super().to_port(bytes(DL_NODE_STRIDE) + dos, ctx)[_DlLayout.get(ctx.host)[0]:]

	def to_dos(self, port, ctx):
		return super().to_dos(bytes(len(port)) + port, ctx)[DL_NODE_STRIDE:]


convs.register('dl_nodes', DlNodes())
convs.register('dl_edges', DlEdges())
convs.register('dl_node', DlNames(DL_NODE_STRIDE, 'node'))
convs.register('dl_names', DlNameArray())
convs.register('dl_itemnode', DlItemNode())


def _dl_node_bytes(f):
	b = bytearray(DL_NODE_STRIDE)
	for name, off, size, _ in DL_NODE_FIELDS:
		b[off:off + size] = (f.get(name, 0) & ((1 << (8 * size)) - 1)).to_bytes(size, 'little')
	return b


def _rand_rect(rng, cx, cy):
	l = cx + rng.randint(-120, 400)
	t = cy + rng.randint(-120, 280)
	if rng.random() < 0.05:
		l, t = rng.choice([-32768, 32767, 0]), rng.choice([-32768, 32767, 0])
	return l, t, l + rng.choice([0, 1, rng.randint(0, 160)]), t + rng.choice([0, 1, rng.randint(0, 160)])


DL_NODES_SIZE = DL_NODE_STRIDE * 64
DL_EDGES_SIZE = DL_EDGE_STRIDE * 80


def dl_build(rng, v, mode):
	"""Shadow squares (nodes 1..30, the 6 x 5 grid), item nodes after them, edges between
	them (each node's above and below lists, consistent and finite), the two queues
	(consistent next/prev chains of distinct nodes), flags, and the camera and clip values."""
	nsq = 30
	nitems = rng.randint(1, 14)
	n = 1 + nsq + nitems
	cam_h, cam_v = (rng.randint(-200, 2000), rng.randint(-200, 2000)) if rng.random() < 0.9 else \
	    (rng.choice([-32768, 32767]), rng.choice([-32768, 32767]))
	lc, tc = cam_h - rng.randint(0, 64), cam_v - rng.randint(0, 64)
	nodes = [None] + [dict() for _ in range(n - 1)]
	for i in range(1, n):
		f = nodes[i]
		if i <= nsq:
			r, c = divmod(i - 1, 6)
			l, t = lc + 64 * c, tc + 64 * r
			f.update(vptr=0x59DB, left=l, top=t, right=l + 63, bottom=t + 63, flags=DLN_SHADOW)
		else:
			l, t, rr, b = _rand_rect(rng, cam_h, cam_v)
			fl = rng.choice([0, 0, DLN_WAITING, DLN_MARKED, DLN_DRAWING, 0x80, rng.getrandbits(8) & ~DLN_SHADOW])
			if mode == 'sort' and rng.random() < 0.8:
				fl &= ~DLN_MARKED
			f.update(vptr=0x5931, left=l, top=t, right=rr, bottom=b, flags=fl, referent=rng.randrange(1, MAX_ITEMS),
			         **{k: rng.randint(-50, 2000) for k in ('screenX', 'screenY', 'x', 'y', 'z')},
			         **{k: rng.choice([0, 1, 8, 32, 64, 120]) for k in ('xd', 'yd', 'zd')})
		f['markNext'] = rng.choice([0, rng.randrange(1, n)]) * DL_NODE_STRIDE
	# Edges: items over squares and over other items (upper over lower).
	edges = [None]
	items = list(range(nsq + 1, n))
	for u in items:
		for low in rng.sample(range(1, n), min(n - 1, rng.randint(0, 4))):
			if low != u:
				edges.append((u, low))
	edges = edges[:DL_EDGES_SIZE // DL_EDGE_STRIDE]
	above = {i: [] for i in range(1, n)}
	below = {i: [] for i in range(1, n)}
	for j, (u, low) in enumerate(edges[1:], 1):
		below[u].append(j)
		above[low].append(j)
	e = bytearray(DL_EDGES_SIZE)
	for j, (u, low) in enumerate(edges[1:], 1):
		la, lb = above[low], below[u]
		ia, ib = la.index(j), lb.index(j)
		vals = [u * DL_NODE_STRIDE, low * DL_NODE_STRIDE,
		        (la[ia + 1] if ia + 1 < len(la) else 0) * 12, (la[ia - 1] if ia else 0) * 12,
		        (lb[ib + 1] if ib + 1 < len(lb) else 0) * 12, (lb[ib - 1] if ib else 0) * 12]
		struct.pack_into('<6H', e, 12 * j, *vals)
	for i in range(1, n):
		nodes[i]['above'] = (above[i][0] if above[i] else 0) * 12
		nodes[i]['below'] = (below[i][0] if below[i] else 0) * 12
	# Queues: distinct nodes, linked both ways; other nodes' links point anywhere.
	pool = items[:] + (rng.sample(range(1, nsq + 1), 2) if rng.random() < 0.15 else [])   # squares too, now and then
	rng.shuffle(pool)
	k = rng.randint(0, len(pool))
	wait, draw = pool[:k], (pool[k:k + rng.randint(0, 3)] if rng.random() < 0.3 else [])
	for i in range(1, n):
		nodes[i]['next'] = rng.choice([0, rng.randrange(1, n)]) * DL_NODE_STRIDE
		nodes[i]['prev'] = rng.choice([0, rng.randrange(1, n)]) * DL_NODE_STRIDE
	for q, fl in ((wait, DLN_WAITING), (draw, DLN_DRAWING)):
		for a, i in enumerate(q):
			nodes[i]['next'] = (q[a + 1] if a + 1 < len(q) else 0) * DL_NODE_STRIDE
			nodes[i]['prev'] = (q[a - 1] if a else 0) * DL_NODE_STRIDE
			if rng.random() < 0.8:
				nodes[i]['flags'] |= fl
	qbytes = lambda q: struct.pack('<HH', (q[0] if q else 0) * DL_NODE_STRIDE, (q[-1] if q else 0) * DL_NODE_STRIDE)
	nb = bytearray(DL_NODE_STRIDE) + b''.join(_dl_node_bytes(nodes[i]) for i in range(1, n))
	v['dl_nodes'] = bytes(nb.ljust(DL_NODES_SIZE, b'\0'))
	v['dl_edges'] = bytes(e)
	v['dl_wait'], v['dl_draw'] = qbytes(wait), qbytes(draw)
	v['dl_squares'] = b''.join(struct.pack('<H', i * DL_NODE_STRIDE) for i in range(1, nsq + 1))
	v['dl_lc'], v['dl_tc'], v['dl_h'], v['dl_v'] = lc & 0xFFFF, tc & 0xFFFF, cam_h & 0xFFFF, cam_v & 0xFFFF
	v['dl_cl'] = rng.choice([0, -8, rng.randint(-20, 20)]) & 0xFFFF
	v['dl_ct'] = rng.choice([0, rng.randint(-20, 20)]) & 0xFFFF
	v['dl_cr'] = rng.choice([319, 320, rng.randint(250, 340)]) & 0xFFFF
	v['dl_cb'] = rng.choice([199, 200, rng.randint(150, 220)]) & 0xFFFF
	v['dl_animating'] = rng.choice([0, 0, 1, 0x80])
	v['dl_nodename'] = rng.choice(items) * DL_NODE_STRIDE
	q = rng.choice([wait, draw, []])
	v['dl_queue'] = qbytes(q)
	v['dl_addnode'] = rng.choice([0] + [i * DL_NODE_STRIDE for i in items if i not in q])
	v['describe'] = (f'{nitems} items (nodes {nsq + 1}..{n - 1}), {len(edges) - 1} edges, waiting {wait}, drawing {draw}, '
	                 f'queue {q}, camera ({cam_h}, {cam_v}), animating {v["dl_animating"]}, '
	                 f'node {v["dl_nodename"] // DL_NODE_STRIDE}, add {v["dl_addnode"] // DL_NODE_STRIDE}')
	return v['dl_nodes']


for _mode in ('queue', 'draw', 'sort'):
	gen(f'dl_world_{_mode}')(lambda rng, v, buffer, _m=_mode: dl_build(rng, v, _m))


def _dl_items_arrays():
	return {k: bytearray(n) for k, n in (('dl_x', 2 * MAX_ITEMS), ('dl_y', 2 * MAX_ITEMS), ('dl_z', MAX_ITEMS),
	                                     ('dl_type', 2 * MAX_ITEMS), ('dl_status', 2 * MAX_ITEMS),
	                                     ('dl_typeflags', 8 * NUM_TYPES))}


def _dl_put_item(rng, arr, item, X, Y, z, typ=None, tf=None):
	"""Item `item` at display-list x, y (world / 4), z, with a type and its typeflag record."""
	typ = rng.randrange(NUM_TYPES) if typ is None else typ
	struct.pack_into('<H', arr['dl_x'], 2 * item, ((X << 2) | rng.randrange(4)) & 0xFFFF)
	struct.pack_into('<H', arr['dl_y'], 2 * item, ((Y << 2) | rng.randrange(4)) & 0xFFFF)
	arr['dl_z'][item] = z & 0xFF
	struct.pack_into('<H', arr['dl_type'], 2 * item, typ)
	struct.pack_into('<H', arr['dl_status'], 2 * item, rng.getrandbits(16))
	if tf is None:
		tf = bytearray(rng.randbytes(8))
		if rng.random() < 0.3:
			tf[3] &= 0x0F                                 # flat
		if rng.random() < 0.3:
			tf[4] &= 0xF0                                 # no animation
	arr['dl_typeflags'][8 * typ:8 * typ + 8] = tf
	return typ


@gen('dl_newitems')
def dl_newitems(rng, v, buffer):
	"""newitem's bits (one per item; 0480h bytes), the flagged items' positions around the
	camera (on screen, at each screen edge, off it), types animated or not, and
	animatingitem's bits before the call."""
	arr = _dl_items_arrays()
	newitem = bytearray(0x480)
	cam_h, cam_v = rng.randint(-100, 3000), rng.randint(-100, 3000)
	if rng.random() < 0.1:
		cam_h, cam_v = rng.choice([-32768, 32767, 0]), rng.choice([-32768, 32767, 0])
	items = rng.sample(range(MAX_ITEMS), rng.randint(0, 40))
	if rng.random() < 0.2:
		items += [0, 31, 32, MAX_ITEMS - 1]
	for i in set(items):
		newitem[i >> 3] |= 1 << (i & 7)
		z = rng.randrange(256)
		sx = cam_h + rng.choice([rng.randint(-300, 600), -1, 0, 320, 319, -128, 448])
		sy = cam_v + rng.choice([rng.randint(-300, 500), -1, 0, 200, 199, -128, 328])
		X = sy + z + sx // 2
		Y = X - sx
		if rng.random() < 0.05:
			X, Y = rng.getrandbits(14), rng.getrandbits(14)
		_dl_put_item(rng, arr, i, max(0, min(0x3FFF, X)), max(0, min(0x3FFF, Y)), z)
	for k, b in arr.items():
		v[k] = bytes(b)
	v['dl_h'], v['dl_v'] = cam_h & 0xFFFF, cam_v & 0xFFFF
	v['dl_animitems'] = rng.randbytes(0x480) if rng.random() < 0.3 else bytes(0x480)
	v['describe'] = f'{len(set(items))} new items, camera ({cam_h}, {cam_v})'
	return bytes(newitem)


@gen('dl_compare')
def dl_compare(rng, v, buffer):
	"""DL_ItemNode::compare: this node (its own 40-byte buffer, DOS layout) and the other node
	(in the node segment), whose item's position, sizes and type come from the item arrays;
	this node's box placed against the other's on each side, touching, overlapping by one,
	one apart, or anywhere, so that each ordering rule decides some cases."""
	nodes = dl_build(rng, v, 'queue')
	arr = _dl_items_arrays()
	items = [i for i in range(31, len(nodes) // DL_NODE_STRIDE) if any(nodes[i * DL_NODE_STRIDE:(i + 1) * DL_NODE_STRIDE])]
	other = rng.choice(items)
	o_ref = struct.unpack_from('<H', nodes, other * DL_NODE_STRIDE + 21)[0]
	X, Y, Z = rng.randint(0, 0x3FFF), rng.randint(0, 0x3FFF), rng.randrange(256)
	if rng.random() < 0.05:
		X, Y = rng.choice([0, 0x3FFF]), rng.choice([0, 0x3FFF])
	_dl_put_item(rng, arr, o_ref, X, Y, Z)
	s_ref = rng.choice([o_ref, rng.randrange(1, MAX_ITEMS)])
	if s_ref != o_ref:
		_dl_put_item(rng, arr, s_ref, rng.getrandbits(14), rng.getrandbits(14), rng.randrange(256))
	near = lambda c, size: c + rng.choice([-size - 1, -size, -size + 1, -1, 0, 1, size - 1, size, size + 1,
	                                       rng.randint(-size - 64, size + 64)])
	x, y, z = near(X, 64), near(Y, 64), near(Z, 64) if rng.random() < 0.9 else rng.randint(-0x8000, 0x7FFF)
	sizes = [rng.choice([0, 1, 8, 16, 32, 64, 120]) for _ in range(3)]
	this = {'vptr': 0x5931, 'referent': s_ref, 'x': x, 'y': y, 'z': z, 'xd': sizes[0], 'yd': sizes[1], 'zd': sizes[2],
	        'screenX': x - y + rng.choice([0, 0, -1, 1, rng.randint(-40, 40)]), 'screenY': (x + y) // 2 - z}
	for k in arr:
		v[k] = bytes(arr[k])
	v['dl_self'] = bytes(_dl_node_bytes(this))
	v['dl_other'] = other * DL_NODE_STRIDE
	v['describe'] += f'; other node {other} (item {o_ref} at {X}, {Y}, {Z}); this item {s_ref} at {x}, {y}, {z} size {sizes}'
	return nodes
