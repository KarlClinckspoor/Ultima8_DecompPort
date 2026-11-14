"""The mouse and misc family's helpers (tools/fuzz/TARGETS.md): input shapers, buffer
generators, the known-fault checks and statistics of the MS* scroll targets, ViewFile::parse,
DCMP8 and the DAC mixer. Loaded by harness._load_family_modules; the names below are merged
into the harness's registries.
"""
import re
import struct
from collections import Counter

# ---- MS*: the viewport scrolls (MoveScreenUp ... MoveScreenDownRight) -------------------------
#
# Each routine scrolls the block of width * height bytes that starts at ytable[0] in the
# Vport's pixel segment, rows taken to be `width` apart. The game calls them only through
# MoveScreen (game/u8/mvscn/mvscrn.cpp) from Camera, on the 320 x 200 global viewport, with
# 1 <= |dx| <= 319 and 1 <= |dy| <= 199 (camera.cpp). The domain used here is wider: any
# block that lies inside its 64K segment (top + width * height <= 10000h, width and height at
# least 1) and shifts from 0 to the full width or height (for the diagonal routines dy below
# the height: dy = height makes the row count 0, which counts down through 65536 rows).
# Outside it (shifts beyond the size or negative, an empty or wrapping block) the counts wrap
# and the copies run round the whole segment; one case in five is drawn there.

MS_DIAGONAL = {'MoveScreenUpLeft', 'MoveScreenUpRight', 'MoveScreenDownLeft', 'MoveScreenDownRight'}
MS_W_EDGES = [1, 2, 3, 4, 5, 7, 8, 16, 255, 256, 257, 318, 319, 320]
MS_H_EDGES = [1, 2, 3, 4, 5, 100, 198, 199, 200]


def _ms_shift(rng, dim, out):
	if not out:
		edges = [s for s in (0, 1, 2, dim - 1, dim) if 0 <= s <= dim]
		return rng.choice(edges) if rng.random() < 0.5 else rng.randint(0, dim)
	return rng.choice([dim + 1, dim + 2, 2 * dim, dim * 2 + 1, -1, -2, -dim, 32767, -32768,
	                   rng.randint(dim + 1, max(dim + 1, 32767)), rng.randint(-32768, -1)])


MS_WORK = 1 << 20


def ms_work(v, w, h, xs, ys):
	"""Bytes the routine moves, with its 16-bit counts (a row count of 0 runs 65536 rows)."""
	rows = lambda n: (n & 0xFFFF) or 0x10000
	if 'xshift' in v and 'yshift' in v:
		return rows(h - ys) * ((w - xs) & 0xFFFF)
	if 'xshift' in v:
		return rows(h) * ((w - xs) & 0xFFFF)
	return (w * (h - ys)) & 0xFFFF


def ms_shape(rng, v, t, edge):
	"""Inputs of an MS* case: x1, x2, y1, y2 (the clip rectangle), top (ytable[0]), and the
	shifts present among the target's inputs (xshift, yshift). v['ms_out'] says whether the
	case was drawn outside the domain above."""
	out = rng.random() < 0.2
	if rng.random() < 0.4:
		w = rng.choice(MS_W_EDGES)
	else:
		w = rng.randint(1, 320) if rng.random() < 0.85 else rng.randint(321, 2048)
	hmax = 0x10000 // w
	if rng.random() < 0.4:
		hs = [h for h in MS_H_EDGES if h <= hmax] + [hmax]
		h = rng.choice(hs)
	else:
		h = rng.randint(1, min(hmax, 400))
	room = 0x10000 - w * h
	r = rng.random()
	top = 0 if r < 0.3 else room if r < 0.5 else rng.randint(0, room)
	xs = _ms_shift(rng, w, False)
	ys = _ms_shift(rng, h, False)
	diagonal = 'xshift' in v and 'yshift' in v
	if diagonal and ys == h:
		ys = h - 1
	for _ in range(20) if out else ():
		w2, h2, xs2, ys2, top2 = w, h, xs, ys, top
		what = rng.choice(['xshift', 'yshift', 'both', 'empty', 'wrap', 'fullrows'])
		if what in ('xshift', 'both'):
			xs2 = _ms_shift(rng, w, True)
		if what in ('yshift', 'both'):
			ys2 = _ms_shift(rng, h, True)
		if what == 'empty':
			# width or height 0 or negative (x2 < x1): counts wrap, row loops run 65536 times
			if rng.random() < 0.5:
				w2 = rng.choice([0, -1, -2, rng.randint(-400, 0)])
			else:
				h2 = rng.choice([0, -1, rng.randint(-200, 0)])
		if what == 'wrap':
			top2 = rng.randint(room + 1, 0xFFFF) if room < 0xFFFF else 0xFFFF
		if what == 'fullrows':
			ys2 = h                    # the diagonal routines: a row count of 0
		# Some combinations copy gigabytes (32767 rows of 65000 bytes), seconds to minutes in the
		# emulator; such cases are drawn again (MS_WORK bytes moved at most).
		if ms_work(v, w2, h2, xs2, ys2) <= MS_WORK:
			w, h, xs, ys, top = w2, h2, xs2, ys2, top2
			break
	x1 = rng.randint(-40, 360)
	y1 = rng.randint(-4, 203)
	v['x1'], v['x2'] = x1 & 0xFFFF, (x1 + w - 1) & 0xFFFF
	v['y1'], v['y2'] = y1 & 0xFFFF, (y1 + h - 1) & 0xFFFF
	v['top'] = top & 0xFFFF
	v['w'], v['h'] = w & 0xFFFF, h & 0xFFFF
	if 'xshift' in v:
		v['xshift'] = xs & 0xFFFF
	if 'yshift' in v:
		v['yshift'] = ys & 0xFFFF
	v['ms_out'] = out


def _s16(x):
	x &= 0xFFFF
	return x - 0x10000 if x & 0x8000 else x


def ms_in_domain(t, v):
	"""Whether the case lies in the domain described above (from the inputs, not from how
	they were drawn)."""
	w = _s16(v['x2'] - v['x1'] + 1)
	h = _s16(v['y2'] - v['y1'] + 1)
	if w < 1 or h < 1 or v['top'] + w * h > 0x10000:
		return False
	if 'xshift' in v and not 0 <= _s16(v['xshift']) <= w:
		return False
	if 'yshift' in v:
		ys = _s16(v['yshift'])
		if not 0 <= ys <= h or (t.name in MS_DIAGONAL and ys == h):
			return False
	return True


def ms_ytable(rng, values, buffer):
	"""The row table: entry 0 is the block's top (the only one the routines read), the rest
	random."""
	n = buffer.size // 2
	return struct.pack(f'<{n}H', values['top'], *(rng.getrandbits(16) for _ in range(n - 1)))


_MS_FAULT = re.compile(r'call 1: fault: #GP \(emulated\): [12]-byte (?:read|write) past offset FFFFh of selector '
                       r'([0-9A-F]{4})h \(a wrap the 286 faults on\) at ([0-9A-F]{4}):([0-9A-F]{4})')


def _instruction(dos, ip):
	from iced_x86 import Decoder, Formatter, FormatterSyntax
	data = dos.loaded[dos.cs][ip:ip + 16]
	return Formatter(FormatterSyntax.MASM).format(Decoder(16, data, ip=ip).decode())


def ms_wrap_straddle(t, v, dos_results, port_results, problems, where, dos):
	"""Accepts exactly one DOS-side difference: on inputs outside the domain, the copy wraps
	round the 64K pixel segment and a `rep movsw` reaches a word at offset FFFFh, which the
	286/386 faults on (#GP, a segment limit violation) and the port's SegMovs wraps to offset 0
	(game/u8/segmem.h). Everything must match: the only problem is that fault, on the pixel
	buffer's selector, at a `rep movsw` of the routine, and the inputs are outside the domain.
	(The port's result cannot be compared with a DOS run that stopped half way; the cases
	outside the domain that do not fault are compared in full like any other.)"""
	if len(problems) != 1 or ms_in_domain(t, v):
		return False
	m = _MS_FAULT.fullmatch(problems[0])
	if not m or int(m[1], 16) != dos.bufsel['pixels'] or int(m[2], 16) != dos.code_sel:
		return False
	return _instruction(dos, int(m[3], 16)) == 'rep movsw'


def ms_stats(t, v, dos):
	c = Counter()
	inside = ms_in_domain(t, v)
	c['in domain'] += inside
	c['outside'] += not inside
	c['outside, DOS faulted (word at FFFFh)'] += (not inside) and not dos
	if inside:
		w = _s16(v['x2'] - v['x1'] + 1)
		h = _s16(v['y2'] - v['y1'] + 1)
		for key, dim in (('xshift', w), ('yshift', h)):
			if key in v:
				s = _s16(v[key])
				c[f'{key} 0'] += s == 0
				c[f'{key} = size'] += s == dim
		c['odd width'] += w & 1
		c['block ends at FFFFh'] += v['top'] + w * h == 0x10000
	return c


GENERATORS = {'ms_ytable': ms_ytable}
SHAPERS = {'ms_shape': ms_shape}
FAULT_CHECKS = {'ms_wrap_straddle': ms_wrap_straddle}
STATS = {'ms_stats': ms_stats}


# ---- VIEWFILE: ViewFile::parse ------------------------------------------------------------------
#
# The debugger's source viewer (game/u8/debugump.cpp ViewFile::loadFile) reads a usecode source
# file whole and splits it with parse: up to 2000 lines, each ended by LF, the byte two before
# each LF (the CR of CR LF) made NUL. Cases: text of CR LF lines, of LF-only lines, random bytes,
# dense LFs reaching the 2000-line limit (1999, 2000, 2001 lines and more), lengths that end
# mid-line, the whole buffer, and the short or LF-first texts where parse writes before the text
# (FINDINGS-misc.md V1; one case in twenty).

VF_SIZE = 0x8000


def vf_shape(rng, v, t, edge):
	kinds = ['crlf'] * 5 + ['lf'] * 2 + ['mixed'] * 2 + ['random', 'dense', 'limit', 'short']
	kind = 'under' if rng.random() < 0.05 else rng.choice(kinds)
	v['vf_kind'] = kind
	v['size'] = VF_SIZE
	v['base'] = rng.choice([0, 1, 0xFFFFFFFF, 0xFFFFFFFE, 0x7FFFFFFF, 0x10000]) if rng.random() < 0.2 \
		else rng.getrandbits(32)


def _vf_lines(rng, kind):
	out = bytearray()
	if kind == 'limit':
		n = rng.choice([1998, 1999, 2000, 2001, 2002, 2500])
		for _ in range(n):
			out += bytes(rng.randint(32, 126) for _ in range(rng.randint(0, 3))) + rng.choice([b'\r\n', b'\n'])
		return out
	while len(out) < VF_SIZE:
		if kind == 'random':
			return bytearray(rng.randbytes(VF_SIZE))
		if kind == 'dense':
			out += rng.choice([b'\n', b'\r\n', b'x\n', b'\n\n', b'\r\r\n'])
			continue
		line = bytes(rng.randint(32, 126) for _ in range(rng.choice([0, 1, 2, rng.randint(0, 80)])))
		end = b'\r\n' if kind == 'crlf' else b'\n' if kind == 'lf' else rng.choice([b'\r\n', b'\n', b'\r', b'\n\r', b''])
		out += line + end
		if rng.random() < 0.002:
			break
	return out


def viewfile_text(rng, v, buffer):
	"""The text buffer (VF_SIZE bytes, the segment from offset 0) and v['len']."""
	kind = v['vf_kind']
	if kind == 'under':
		data = bytearray(rng.randbytes(VF_SIZE))
		pick = rng.choice(['lf', 'lf', 'one', 'zero'])
		if pick == 'lf':
			data[0] = 0x0A
			v['len'] = rng.choice([1, 2, rng.randint(1, VF_SIZE)])
		else:
			v['len'] = 1 if pick == 'one' else 0
		return bytes(data)
	if kind == 'short':
		data = bytearray(rng.randbytes(VF_SIZE))
		if data[0] == 0x0A:
			data[0] = 0x0D
		v['len'] = rng.choice([2, 3, 4])
		return bytes(data)
	text = _vf_lines(rng, kind)
	if text[:1] == b'\n':
		text[0:0] = b'.'           # an LF first is the case above
	text = bytes(text[:VF_SIZE])
	r = rng.random()
	if r < 0.6:
		n = len(text)                                    # the file as written
	elif r < 0.8:
		n = rng.randint(2, len(text)) if len(text) >= 2 else 2   # ends mid-line
	else:
		n = VF_SIZE                                      # the whole buffer
	v['len'] = max(n, 2)
	return text + rng.randbytes(VF_SIZE - len(text))


def vf_underrun_expected(v):
	"""Where the first line ends when that makes parse write outside the text, else None: at
	edi = 1 (an LF first, or a one-byte text) or 0 (empty); parse NULs text[edi - 2]."""
	n = v['len']
	if n == 0:
		return 0
	if n == 1 or v['buf:text'][0] == 0x0A:
		return 1
	return None


_VF_FAULT = re.compile(r'call 1: fault: #GP \(emulated\): 1-byte write past offset FFFFh of selector '
                       r'([0-9A-F]{4})h \(a wrap the 286 faults on\) at ([0-9A-F]{4}):([0-9A-F]{4})')


def vf_underrun(t, v, dos_results, port_results, problems, where, dos):
	"""Accepts exactly one difference (FINDINGS-misc.md V1): for an empty text, a one-byte text
	or one whose first byte is LF, the first line ends at edi = 0 or 1 and parse NULs
	text[edi - 2]. DOS computes FFFFFFFEh or FFFFFFFFh in EDI, past the 64K limit: #GP (in the
	emulator the 32-bit address lands just below the text selector's base, in the previous
	slot's guard). The port's index is a uint32_t and wraps the same way, so it writes 4 GB past
	the text (glue_viewfile.cpp gives that page to it). Required: that fault alone, at the
	routine's `mov byte ptr es:[edi],0`, on inputs that predict it, and on the port side
	exactly the byte at text + FFFFFFFEh + edi written, with 0, and nothing else outside the
	text."""
	edi = vf_underrun_expected(v)
	if edi is None or len(problems) != 1 or len(port_results) != 1:
		return False
	m = _VF_FAULT.fullmatch(problems[0])
	if not m or int(m[1], 16) != dos.bufsel['text'] - 8 or int(m[2], 16) != dos.code_sel:
		return False
	if _instruction(dos, int(m[3], 16)) != 'mov byte ptr es:[edi],0':
		return False
	p = port_results[0]
	guard = int.from_bytes(p['port:guard'], 'little')
	wrap = int.from_bytes(p['port:wrap'], 'little')
	return guard == 1 << (32 + edi) and (wrap >> (8 * edi)) & 0xFF == 0


def vf_stats(t, v, dos):
	c = Counter()
	c[v['vf_kind']] += 1
	if dos:
		c['lines = 2000 (the limit)'] += dos[0]['ret'] == 2000
	return c


GENERATORS['viewfile_text'] = viewfile_text
SHAPERS['vf_shape'] = vf_shape
FAULT_CHECKS['vf_underrun'] = vf_underrun
STATS['vf_stats'] = vf_stats


# ---- DCMP8: one Sonarc block ----------------------------------------------------------------------
#
# The block (lib/DCMP8.ASM, game/sound/dcmp8.cpp): +0 word bytes in the block, +2 word samples,
# +4 word balancing the checksum (the block's first `bytes / 2` words XOR to 0ACEDh), +6 byte
# mode 8..21 (a row of width_table), +7 byte filter order, then `order` coefficient words, then
# the samples' variable-length codes, read LSB first: a run of one bits (its length from the
# trailing ones of the next 8 bits, 0..8; the table is called trailing_zeros) and a value whose width and sign treatment the row
# gives for that run. Every bit string decodes, so a valid block is any code bits, cut where the
# decoder stops reading (dcmp8_read below models how far that is), with the header and the
# checksum word set. The game's blocks come from SOUND.FLX and the E*.FLX speech files (32-byte
# sample header, then blocks; large speech samples have a 256-byte chunk table first), at most
# 1400h - order samples (the decompression buffer, dsfxman.cpp).

DCMP8_DEST = 0x1400
DCMP8_SRC = 0x3000


def _dcmp8_width_table():
	"""width_table from lib/DCMP8.ASM itself (the source of the code under test)."""
	from pathlib import Path
	text = (Path(__file__).resolve().parents[2] / 'lib' / 'DCMP8.ASM').read_text()
	part = text[text.index('width_table'):text.index('unpack_samples\tPROC')]
	vals = []
	for line in part.splitlines():
		line = line.strip()
		if line.startswith('db'):
			for x in line[2:].split(','):
				x = x.strip()
				vals.append(int(x[:-1], 16) if x.endswith('h') else int(x))
	return bytes(vals)


WIDTH_TABLE = _dcmp8_width_table()


def _trailing_ones(b):
	"""What DCMP8's `trailing_zeros` table holds: its comment says trailing zero bits, but the
	entries are the trailing one bits of the index (1 -> 1, 3 -> 2, FFh -> 8, 0 -> 0)."""
	n = 0
	while b & 1:
		b >>= 1
		n += 1
	return n


def dcmp8_read(payload, mode, count):
	"""(bytes unpack_samples loads, bytes holding the bits it uses) for `count` samples of
	`mode`, or None if it loads past the end of `payload`. The two differ by one when the last
	shift refills the window with a byte none of whose bits is used: the decoder reads one byte
	past the code bits (in about half the game's blocks; FINDINGS-misc.md D2)."""
	row = WIDTH_TABLE[27 * (mode - 8):27 * (mode - 7)]
	if len(payload) < 2:
		return None
	dx = payload[0] | payload[1] << 8
	pos, ch, bits = 2, 8, 0

	def shift(n):
		nonlocal dx, pos, ch, bits
		bits += n
		if ch < n:
			dx >>= ch
			n -= ch
			if pos >= len(payload):
				return False
			dx = (dx & 0xFF) | payload[pos] << 8
			pos += 1
			ch = 8
		dx >>= n
		ch -= n
		return True

	for _ in range(count or 0x10000):
		z = _trailing_ones(dx & 0xFF)
		if not shift(row[z]) or not shift(row[9 + z]):
			return None
	return pos, max(2, (bits + 7) // 8)


def dcmp8_make(rng, mode, order, count, coefs=None, payload=None, odd=None):
	"""A block with the given header fields, random coefficients and code bits unless given,
	cut where the decoder stops, and the checksum word set."""
	if coefs is None:
		pick = lambda: rng.choice([0, 1, -1, 0x7FFF, -0x8000]) if rng.random() < 0.1 else rng.randint(-6000, 6000)
		coefs = [pick() for _ in range(order)]
	if payload is None:
		payload = rng.randbytes(2 * count + 4)
	# Cut after the last byte whose bits are used, as the game's blocks are; the decoder may
	# load one byte more (the random bytes after the block, the same on both sides).
	n = dcmp8_read(payload, mode, count)[1]
	body = bytearray(struct.pack('<HHHBB', 0, count, 0, mode, order))
	body += struct.pack(f'<{order}h', *coefs) + payload[:n]
	if odd is None:
		odd = rng.random() < 0.5
	if len(body) % 2 and not odd:
		body += bytes([rng.getrandbits(8)])           # padding the decoder never reads
	struct.pack_into('<H', body, 0, len(body))
	x = 0
	for i in range(len(body) // 2):
		x ^= struct.unpack_from('<H', body, 2 * i)[0]
	struct.pack_into('<H', body, 4, x ^ 0xACED)
	return bytes(body)


_dcmp8_real = None


def dcmp8_real_blocks():
	"""The game's own blocks, read from the game folder (`game_english` in tools/dos/paths.toml)
	at run time; never stored in the repository. [] if the folder is not there."""
	global _dcmp8_real
	if _dcmp8_real is not None:
		return _dcmp8_real
	import tomllib
	from pathlib import Path
	_dcmp8_real = []
	paths = Path(__file__).resolve().parents[1] / 'dos' / 'paths.toml'
	try:
		folder = Path(tomllib.loads(paths.read_text())['game_english']) / 'SOUND'
		files = sorted(folder.glob('*.FLX'))
	except (OSError, KeyError, ValueError):
		return _dcmp8_real
	for f in files:
		if f.name.upper() == 'MUSIC.FLX':
			continue
		data = f.read_bytes()
		n = struct.unpack_from('<I', data, 0x54)[0]
		for i in range(n):
			off, size = struct.unpack_from('<II', data, 0x80 + 8 * i)
			rec = data[off:off + size]
			for start in (32, 32 + 256):
				blocks = _dcmp8_walk(rec, start)
				if blocks:
					_dcmp8_real += blocks
					break
	return _dcmp8_real


def _dcmp8_walk(rec, at):
	out = []
	while at + 8 <= len(rec):
		n = struct.unpack_from('<H', rec, at)[0]
		if n < 8 or at + n > len(rec):
			return []
		blk = rec[at:at + n]
		x = 0
		for i in range(n // 2):
			x ^= struct.unpack_from('<H', blk, 2 * i)[0]
		if x != 0xACED:
			return []
		out.append(blk)
		at += n
	return out if out and at == len(rec) else []


def dcmp8_shape(rng, v, t, edge):
	"""Picks the case's kind: a real block (two cases in five, when the game folder is there),
	or a synthetic one with edge values of mode, order and count."""
	kinds = ['synth'] * 2 + ['real'] * 2 + ['edge']
	v['dc_kind'] = rng.choice(kinds) if dcmp8_real_blocks() else rng.choice(['synth', 'synth', 'edge'])


def dcmp8_src(rng, v, buffer):
	kind = v['dc_kind']
	if kind == 'real':
		blk = rng.choice(dcmp8_real_blocks())
	elif kind == 'edge':
		mode = rng.choice([8, 14, 15, 21, rng.randint(8, 21)])
		order = rng.choice([0, 1, 2, 10, 16, 32, 255])
		count = rng.choice([1, 2, 3, 255, 256, DCMP8_DEST - order - 1, DCMP8_DEST - order])
		fill = rng.choice(['zero', 'ones', 'random', 'alt'])
		payload = {'zero': bytes(2 * count + 4), 'ones': b'\xff' * (2 * count + 4),
		           'alt': bytes([0x55, 0xAA]) * (count + 2), 'random': None}[fill]
		blk = dcmp8_make(rng, mode, order, count, payload=payload)
	else:
		mode = rng.randint(8, 21)
		order = rng.choice([0, rng.randint(1, 16), rng.randint(1, 32)])
		count = rng.randint(1, DCMP8_DEST - order) if rng.random() < 0.3 else rng.randint(1, 1100)
		blk = dcmp8_make(rng, mode, order, count)
	v['dc_mode'], v['dc_order'], v['dc_count'] = blk[6], blk[7], struct.unpack_from('<H', blk, 2)[0]
	v['dc_len'] = len(blk)
	return blk + rng.randbytes(buffer.size - len(blk))


def dcmp8_dest(rng, v, buffer):
	"""The decompression buffer: the filter's history (the first `order` bytes) cleared, as
	SONARC's decompress does, the rest random."""
	order = v['dc_order']
	return bytes(order) + rng.randbytes(buffer.size - order)


def dcmp8_stats(t, v, dos):
	c = Counter()
	c[v['dc_kind']] += 1
	c['order 0'] += v['dc_order'] == 0
	c['fills the buffer'] += v['dc_order'] + v['dc_count'] == DCMP8_DEST
	c['one sample'] += v['dc_count'] == 1
	c['odd length'] += v['dc_len'] & 1
	if dos:
		c['returned -1'] += dos[0]['ret'] == 0xFFFF
	return c


GENERATORS['dcmp8_src'] = dcmp8_src
GENERATORS['dcmp8_dest'] = dcmp8_dest
SHAPERS['dcmp8_shape'] = dcmp8_shape
STATS['dcmp8_stats'] = dcmp8_stats


# ---- DAC / SBDAC: the channel setters, the volume tables, the mixer, the clip -----------------
#
# DAC.ASM's state is four 36-byte Channel records at DAC._DATA+1000h (glue_dac.cpp lays out the
# fields), VolumeTable at DAC._DATA+0 (16 rows of 256), the scratch words of the slow mixing path
# and silentBlocks; SBDAC's fillHalf, clipTable and the DMA buffer's selector. Samples live in
# one 64K segment (the buffer `seg`); a record's chSeg is its selector.

DAC_VT = 0x3E6E                                  # DAC._DATA+0: VolumeTable's DGROUP offset
DAC_CLIP = 0x5118                                # SBDAC._DATA+6: clipTable
MIX_RATE = 11025


def _w(b, at, v):
	struct.pack_into('<H', b, at, v & 0xFFFF)


def dac_volume_table(rng, v, g):
	"""VolumeTable as BuildVolumeTables leaves it: row r, byte b: the high byte of
	(16 r) * (signed b) (the BuildVolumeTables target compares the two builders)."""
	out = bytearray()
	for r in range(16):
		for b in range(256):
			s = b - 256 if b & 0x80 else b
			out.append(((r * 16 * s) & 0xFFFF) >> 8)
	return bytes(out)


def _dac_step(rate):
	rate &= 0xFFFF
	return rate // MIX_RATE, ((rate % MIX_RATE) << 16) // MIX_RATE


def dac_channels(rng, v, g):
	"""Four records for the setters: random fields, chSeg the sample segment's selector three
	times in four, chVolTable a row of VolumeTable three times in four."""
	b = bytearray(rng.randbytes(144))
	for i in range(4):
		r = 36 * i
		b[r] = rng.choice([0, 1, 2, rng.getrandbits(8)])
		if rng.random() < 0.75:
			_w(b, r + 4, v['sel:seg'])
		if rng.random() < 0.75:
			_w(b, r + 34, DAC_VT + 256 * rng.randint(0, 15))
	return bytes(b)


def dac_setter_shape(rng, v, t, edge):
	"""The sample far pointer (offset | selector << 16): the sample segment's selector, any
	offset (the DOS positions wrap at 64K; the port's count from the pointer: the glue adds the
	offset back modulo 64K)."""
	if 'sample' in v:
		off = rng.choice([0, 1, 0x20, 0xFFFF, 0x8000]) if rng.random() < 0.2 else rng.getrandbits(16)
		v['sample'] = (v['sel:seg'] << 16) | off


def _dac_fast_high(pos, frac, step, sfrac):
	t = ((((step << 16) | sfrac) << 7) + 0xFFFF + ((pos << 16) | frac)) & 0xFFFFFFFF
	return t >> 16


def dac_mix_channels(rng, v, g):
	"""Four records for the mixer, none of which reaches the end of a sample it does not loop
	(that path calls digital_call_back, a far call into the sound manager the harness cannot
	make without a call stub): a channel that is released or does not loop has its stop past
	where the whole-block test puts the block's last sample, so it mixes on the fast path;
	looping channels get stops anywhere (fast and slow paths, loops inside the block, restart
	before or after the stop). Volumes are rows 0..15 of VolumeTable (all DGTL_channel_volume
	can give for 0..32767)."""
	b = bytearray(rng.randbytes(144))
	busy = 0
	for i in range(4):
		r = 36 * i
		state = rng.choice([0, 1, 1, 1, 2])
		rate = rng.choice([11025, 22050, 8000, 5512, 44100, 0, 65535, rng.getrandbits(16)])
		step, sfrac = _dac_step(rate)
		pos, frac = rng.getrandbits(16), rng.getrandbits(16)
		if rng.random() < 0.5:
			pos = rng.randint(0, 0xF000)
		loop = rng.getrandbits(16) if rng.random() < 0.5 else 0
		high = _dac_fast_high(pos, frac, step, sfrac)
		if state == 2 or loop == 0:
			# no end in this block: the fast path, stop above `high` (high wraps at 64K like the
			# assembly's 32-bit sum, so `high < stop` is the routine's own test)
			if high >= 0xFFFF:
				state, loop = 1, loop or 1
		if state != 0 and (state == 2 or loop == 0):
			stop = rng.randint(high + 1, 0xFFFF)
		else:
			r2 = rng.random()
			stop = rng.randint(0, 0xFFFF) if r2 < 0.4 else \
				min(0xFFFF, pos + rng.randint(0, 2 * 128 * (step + 1)))
		restart = rng.randint(0, stop) if rng.random() < 0.8 else rng.getrandbits(16)
		b[r] = state
		busy += state
		_w(b, r + 2, loop)
		_w(b, r + 4, v['sel:seg'])
		_w(b, r + 14, restart)
		_w(b, r + 16, stop)
		_w(b, r + 22, pos)
		_w(b, r + 24, frac)
		_w(b, r + 26, step)
		_w(b, r + 28, sfrac)
		_w(b, r + 34, DAC_VT + 256 * rng.randint(0, 15))
	if rng.random() < 0.15:
		for i in range(4):
			b[36 * i] = 0                        # all idle: the silence and pause paths
	elif rng.random() < 0.03:
		# states adding up to 0 as bytes (80h + 80h): DRV_UpdateHardware's test sums them in AL
		for i in range(4):
			b[36 * i] = (0x80, 0x80, 0, 0)[i]
	return bytes(b)


def dac_mix_shape(rng, v, t, edge):
	v['fh'] = rng.choice([0, 0x80])
	v['paused'] = rng.choice([0, 0, 1, rng.getrandbits(16)])
	v['silent'] = rng.choice([20, 1, 0, 0xFFFF, 0x8000, rng.getrandbits(16)])


def dac_sums(rng, v, g):
	"""DACBuffer before a call: random words (the mixer clears the first 128 and adds into
	them; the rest are not its to touch)."""
	return rng.randbytes(g.size)


def dac_output_sums(rng, v, g):
	"""DACBuffer for DAC_Output alone: the first 128 sums within what four channels can add
	(-480..476) or the clip table's range (-512..511), and one case in seven with sums outside
	it (FINDINGS-misc.md S1)."""
	out = []
	wide = rng.random() < 1 / 7
	near = rng.random() < 0.5          # outside the table but inside DGROUP (no fault on DOS)
	for _ in range(256):
		r = rng.random()
		if wide and r < 0.3:
			s = rng.choice([rng.randint(-0x5318, -513), rng.randint(512, 0xB960 - 0x5318 - 1)]) if near \
				else rng.getrandbits(16)
		elif r < 0.1:
			s = rng.choice([-512, -511, -481, -480, 476, 477, 510, 511, 0, -1, 1])
		else:
			s = rng.randint(-512, 511)
		out.append(s & 0xFFFF)
	return struct.pack('<256H', *out)


def dac_vol_model_dos(volume):
	ax = volume if volume <= 255 else 255
	return (DAC_VT + (((ax << 4) & 0xFFFF) & 0xFF00)) & 0xFFFF


def dac_vol_model_port(volume):
	ax = volume if volume <= 255 else 255
	return DAC_VT + 256 * ((((ax << 4) & 0xFFFF) >> 8) & 15)


def dac_negative_volume(t, v, dos, port):
	"""Accepts exactly one difference (FINDINGS-misc.md S2): a negative volume. DGTL_channel_volume
	clamps only from above (a signed compare with 255), so the row (volume << 4) >> 8 of a
	negative volume is 80h..FFh and chVolTable points past VolumeTable (into DGROUP; the mixer
	would scale samples by whatever bytes lie there); the port keeps the row to the table
	(row & 15). Required: a channel 0..3 and volume < 0, the records equal but for that channel's
	chVolTable, which matches each side's model."""
	ch, vol = _s16(v['channel']), _s16(v['volume'])
	if not 0 <= ch <= 3 or vol >= 0 or len(dos) != 1 or len(port) != 1:
		return False
	d, p = dos[0], port[0]
	if set(k for k in d if d[k] != p.get(k)) != {'global:chans'}:
		return False
	dc, pc = bytearray(d['global:chans']), bytearray(p['global:chans'])
	at = 36 * ch + 34
	if struct.unpack_from('<H', dc, at)[0] != dac_vol_model_dos(vol) or \
			struct.unpack_from('<H', pc, at)[0] != dac_vol_model_port(vol):
		return False
	dc[at:at + 2] = pc[at:at + 2]
	return dc == pc


def _dac_dgroup(dos, v):
	"""DGROUP as the case set it up (the image, the declared globals), zero past its limit up
	to the end of the last page (unmapped memory: never read without a fault)."""
	sel = dos.ds
	mem = bytearray(dos.regions[sel])
	for g, gsel, off in dos.globals:
		if gsel == sel and g.init != 'image':
			from .harness import global_init_dos, pack_scalar_n
			mem[off:off + g.size] = global_init_dos(dos, g, v) if ':' in g.init else pack_scalar_n(v[g.init], g.size)
	return mem + bytes((-len(mem)) % 0x1000)


def dac_clip_outside(t, v, dos, port, dos_side=None):
	"""Accepts exactly one difference (FINDINGS-misc.md S1): DAC_Output indexes clipTable with
	the sum + 512 unchecked; a sum outside -512..511 reads other DGROUP bytes on DOS, while the
	port clamps the index to the table (0 below, FFh above). Required: only the DMA buffer
	differs, the half written matches the DOS model (the table or DGROUP's byte at clipTable +
	512 + sum) and the port model (the clamped table) byte for byte, and some sum was outside."""
	if len(dos) != 1 or len(port) != 1:
		return False
	d, p = dos[0], port[0]
	if set(k for k in d if d[k] != p.get(k)) != {'buf:dma'}:
		return False
	mem = _dac_dgroup(dos_side, v)
	sums = struct.unpack_from('<128h', v['gen:sums'])
	fh = v['fh']
	clip = lambda i: 0 if i < 384 else 0xFF if i >= 640 else i - 384
	outside = False
	for i, s in enumerate(sums):
		idx = (DAC_CLIP + 512 + s) & 0xFFFF
		if idx >= len(mem):
			return False
		outside |= not -512 <= s <= 511
		if d['buf:dma'][fh + i] != mem[idx] or p['buf:dma'][fh + i] != clip(min(1023, max(0, s + 512))):
			return False
	return outside and d['buf:dma'][128 - fh:256 - fh] == p['buf:dma'][128 - fh:256 - fh]


_DAC_FAULT = re.compile(r'call 1: fault: #GP \(emulated\): 1-byte read past the limit of selector ([0-9A-F]{4})h '
                        r'\(0x[0-9a-f]+ bytes\) at offset ([0-9A-F]{4})h at ([0-9A-F]{4}):([0-9A-F]{4})')


def dac_clip_fault(t, v, dos_results, port_results, problems, where, dos):
	"""The same difference (S1) where the DOS read leaves DGROUP's mapped pages: #GP. Required:
	that fault alone, a byte read in DGROUP at the offset the first sum whose index lies past
	DGROUP predicts, at `mov al, clipTable[bx+512]`."""
	if len(problems) != 1:
		return False
	m = _DAC_FAULT.fullmatch(problems[0])
	if not m or int(m[1], 16) != dos.ds or int(m[3], 16) != dos.code_sel:
		return False
	limit = len(_dac_dgroup(dos, v))
	sums = struct.unpack_from('<128h', v['gen:sums'])
	first = next(((DAC_CLIP + 512 + s) & 0xFFFF for s in sums if (DAC_CLIP + 512 + s) & 0xFFFF >= limit), None)
	if first is None or int(m[2], 16) != first:
		return False
	return _instruction(dos, int(m[4], 16)).startswith('mov al,[bx+')


def dac_mix_stats(t, v, dos):
	c = Counter()
	b = v['gen:chans']
	states = [b[36 * i] for i in range(4)]
	if (sum(states) & 0xFF) == 0:
		c['idle'] += 1
		return c
	for i in range(4):
		r = 36 * i
		if states[i] in (1, 2):
			pos, frac, step, sfrac, stop, loop = (struct.unpack_from('<H', b, r + o)[0] for o in (22, 24, 26, 28, 16, 2))
			fast = _dac_fast_high(pos, frac, step, sfrac) < stop
			c['channels on the fast path' if fast else 'channels on the slow path (looping)'] += 1
	return c


GENERATORS.update({'dac_volume_table': dac_volume_table, 'dac_channels': dac_channels,
                   'dac_mix_channels': dac_mix_channels, 'dac_sums': dac_sums, 'dac_output_sums': dac_output_sums})
SHAPERS.update({'dac_setter_shape': dac_setter_shape, 'dac_mix_shape': dac_mix_shape})
KNOWN_CHECKS = {'dac_negative_volume': dac_negative_volume, 'dac_clip_outside': dac_clip_outside}
FAULT_CHECKS['dac_clip_fault'] = dac_clip_fault
STATS['dac_mix_stats'] = dac_mix_stats


def dac_set_voice_rebase(t, v, dos, port):
	"""Accepts exactly one difference (FINDINGS-misc.md S4): DGTL_set_voice swaps the sample
	without moving the play position. DOS positions are offsets in the sample's segment, so
	chPos, chRestart and chStop keep pointing at the same bytes of the segment; the port's
	positions count from the sample's address, so after the swap they count from the new
	address: in DOS terms they move by the new sample's offset. Required: a channel 0..3, the
	records equal except chRestart, chStop and chPos of that channel, each the DOS value plus
	the new sample's offset (mod 64K)."""
	ch = _s16(v['channel'])
	if not 0 <= ch <= 3 or len(dos) != 1 or len(port) != 1:
		return False
	d, p = dos[0], port[0]
	if set(k for k in d if d[k] != p.get(k)) != {'global:chans'}:
		return False
	dc, pc = bytearray(d['global:chans']), bytearray(p['global:chans'])
	off = v['sample'] & 0xFFFF
	for field in (14, 16, 22):
		at = 36 * ch + field
		if (struct.unpack_from('<H', dc, at)[0] + off) & 0xFFFF != struct.unpack_from('<H', pc, at)[0]:
			return False
		dc[at:at + 2] = pc[at:at + 2]
	return dc == pc


KNOWN_CHECKS['dac_set_voice_rebase'] = dac_set_voice_rebase


def dac_out_stats(t, v, dos):
	c = Counter()
	sums = struct.unpack_from('<128h', v['gen:sums'])
	out = sum(not -512 <= s <= 511 for s in sums)
	c['cases with sums outside -512..511'] += out > 0
	c['DOS faulted past DGROUP'] += not dos
	return c


STATS['dac_out_stats'] = dac_out_stats


# ---- GETRGB / SETRGB: the VGA DAC ------------------------------------------------------------------
#
# The routines move palette triples through the DAC's ports: 3C7h (read index), 3C8h (write
# index), 3C9h (data; each access steps to the next component, after the third to the next
# entry, wrapping from 255 to 0). VgaDac models that; the palette holds 6-bit values as the
# game's palettes do (0..63: a real DAC keeps 6 bits; masking is the platform's concern, not
# these routines').

class VgaDac:
	size = 768

	def __init__(self, init):
		self.pal = bytearray(init)
		self.ri = self.wi = self.rsub = self.wsub = 0

	def inp(self, port, size):
		if port != 0x3C9 or size != 1:
			raise KeyError(port)
		v = self.pal[3 * self.ri + self.rsub]
		self.rsub += 1
		if self.rsub == 3:
			self.rsub, self.ri = 0, (self.ri + 1) & 0xFF
		return v

	def out(self, port, size, value):
		if size != 1:
			raise KeyError(port)
		value &= 0xFF
		if port == 0x3C7:
			self.ri, self.rsub = value, 0
		elif port == 0x3C8:
			self.wi, self.wsub = value, 0
		elif port == 0x3C9:
			self.pal[3 * self.wi + self.wsub] = value
			self.wsub += 1
			if self.wsub == 3:
				self.wsub, self.wi = 0, (self.wi + 1) & 0xFF
		else:
			raise KeyError(port)

	def state(self):
		return bytes(self.pal)


_MASK63 = bytes(b & 63 for b in range(256))


def vga_palette(rng, v, dev):
	return rng.randbytes(dev.size).translate(_MASK63)


def rgb_triples(rng, v, buffer):
	return rng.randbytes(buffer.size).translate(_MASK63)


def rgb_shape(rng, v, t, edge):
	"""Counts as PaletteData passes them (1..256, the whole palette and runs that wrap past
	entry 255), and up to what fits the 64K buffer (count 0 and negative counts, 65536 entries
	and more, would run the 16-bit offset round the segment: out of the domain)."""
	if 'count' in v:
		r = rng.random()
		v['count'] = rng.choice([1, 2, 3, 255, 256, 257, 512]) if r < 0.3 else \
			rng.randint(1, 256) if r < 0.85 else rng.randint(1, RGB_MAX)


RGB_MAX = (0xFFF0 - 0x10) // 3


def rgb_offset0(t, v, dos, port):
	"""Accepts exactly one difference (FINDINGS-misc.md G1): GETCOLORRGB and GETCOLORBANKRGB
	return at once when the buffer's OFFSET is 0 (`or di, di; je`); the port tests the pointer
	for null. Under Phar Lap every allocation is its own selector at offset 0 (PORTING.md), so a
	buffer from new (PaletteData::colors) is skipped on DOS. Required: the buffer at offset 0,
	DOS left the buffer and the palette as they were, and the port filled the buffer from the
	palette exactly as the model says (entry first + i mod 256, three bytes each)."""
	if len(dos) != 1 or len(port) != 1 or t.buffers[0].offset != 0:
		return False
	d, p = dos[0], port[0]
	if d['buf:rgb'] != v['buf:rgb'] or d['io'] != v['io:init'] or p['io'] != v['io:init']:
		return False
	pal, first = v['io:init'], v['first'] & 0xFF
	n = v.get('count', 1)
	want = bytearray(v['buf:rgb'])
	for i in range(n):
		e = (first + i) & 0xFF
		want[3 * i:3 * i + 3] = pal[3 * e:3 * e + 3]
	return p['buf:rgb'] == bytes(want)


GENERATORS.update({'vga_palette': vga_palette, 'rgb_triples': rgb_triples})
SHAPERS['rgb_shape'] = rgb_shape
KNOWN_CHECKS['rgb_offset0'] = rgb_offset0
IO_DEVICES = {'vga_dac': VgaDac}


# ---- INTERUPT: the 8259 PIC masks --------------------------------------------------------------------

class Pic8259:
	"""The master (20h, mask 21h) and slave (A0h, mask A1h) PICs as INTERUPT.ASM uses them:
	the mask registers read and written whole, end-of-interrupt commands (20h) to the command
	ports, which change no state the game can see (the in-service bits are not modelled: no
	interrupt is ever raised here). State: the two masks."""
	size = 2

	def __init__(self, init):
		self.mask = bytearray(init)
		self.eois = 0

	def inp(self, port, size):
		if size == 1 and port in (0x21, 0xA1):
			return self.mask[port == 0xA1]
		raise KeyError(port)

	def out(self, port, size, value):
		if size != 1:
			raise KeyError(port)
		if port in (0x21, 0xA1):
			self.mask[port == 0xA1] = value & 0xFF
		elif port in (0x20, 0xA0) and value & 0xFF == 0x20:
			self.eois += 1
		else:
			raise KeyError(port)

	def state(self):
		return bytes(self.mask)


def pic_masks(rng, v, dev):
	return rng.randbytes(2) if rng.random() < 0.8 else rng.choice([b'\0\0', b'\xff\xff', b'\xfe\xff'])


def pic_bit_dos(irq, masks, enable):
	"""The assembly's result: `cmp cl, 8; jge` is signed; the byte shift uses the count's low
	five bits, so a count of 8 or more shifts the bit out."""
	m = bytearray(masks)
	cl = irq if irq < 0x80 else irq - 0x100
	which = 0 if cl < 8 else 1
	cl = (cl if which == 0 else cl - 8) & 0xFF
	bit = (1 << (cl & 31)) & 0xFF
	m[which] = m[which] & ~bit & 0xFF if enable else m[which] | bit
	return bytes(m)


def pic_bit_port(irq, masks, enable):
	mask = masks[0] | masks[1] << 8
	bit = 1 << (irq & 15)
	mask = mask & ~bit & 0xFFFF if enable else mask | bit
	return bytes([mask & 0xFF, mask >> 8])


def pic_irq_outside(t, v, dos, port):
	"""Accepts exactly one difference (FINDINGS-misc.md I1): an IRQ outside 0..15. DOS takes the
	byte signed (a negative IRQ goes to the master) and shifts a byte by it (16 and up, or
	below 0, shift the bit out: no change, or another bit for 8 + n); the port uses bit
	irq & 15 of a 16-bit mask. Required: irq outside 0..15 and each side's masks as its model
	gives."""
	irq = v['irq'] & 0xFF
	if irq < 16 or len(dos) != 1 or len(port) != 1:
		return False
	enable = t.name == 'enableInterrupt'
	init = v['io:init']
	return dos[0]['io'] == pic_bit_dos(irq, init, enable) and port[0]['io'] == pic_bit_port(irq, init, enable) \
		and set(k for k in dos[0] if dos[0][k] != port[0].get(k)) == {'io'}


GENERATORS['pic_masks'] = pic_masks
KNOWN_CHECKS['pic_irq_outside'] = pic_irq_outside
IO_DEVICES['pic8259'] = Pic8259
