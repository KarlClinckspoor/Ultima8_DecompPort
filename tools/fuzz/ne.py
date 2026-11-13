"""The NE image of U8.EXE: segments by number and their relocation records.

U8.EXE is a Phar Lap 286|DOS-Extender program: a DOS stub (the extender) followed by an NE
("new executable") header, the segment table, and each segment's data followed by its
relocation records (build.py's ne_parts reads the same layout). The loader of the extender
gives each segment a selector and applies the relocations; this module does the same for the
segments a fuzz target uses, with selectors the harness chooses.
"""
import struct
from dataclasses import dataclass, field

# Relocation source types (what is patched at each location).
SRC_LOBYTE, SRC_SELECTOR, SRC_FARPTR, SRC_OFFSET = 0, 2, 3, 5
SRC_NAMES = {0: 'lobyte', 2: 'selector', 3: 'far pointer', 5: 'offset', 11: 'ptr48', 13: 'offset32'}
# Relocation target kinds (flags & 3).
TGT_INTERNAL, TGT_IMPORT_ORD, TGT_IMPORT_NAME, TGT_OSFIXUP = 0, 1, 2, 3
ADDITIVE = 4


@dataclass
class Reloc:
	src: int            # source type
	kind: int           # target kind
	additive: bool
	where: list         # offsets in the segment patched by this record (a chain unless additive)
	seg: int = 0        # internal: target segment number
	off: int = 0        # internal: target offset
	module: int = 0     # import: module reference index
	ordinal: int = 0    # import: ordinal or name offset

	def describe(self, names=()):
		if self.kind == TGT_INTERNAL:
			return f'{SRC_NAMES.get(self.src, self.src)} -> segment {self.seg:#06x}:{self.off:04x}'
		mod = names[self.module - 1] if 0 < self.module <= len(names) else f'module {self.module}'
		what = ('ordinal', 'name', 'osfixup')[self.kind - 1]
		return f'{SRC_NAMES.get(self.src, self.src)} -> import {mod} {what} {self.ordinal}'


@dataclass
class Segment:
	number: int
	file_offset: int
	length: int         # bytes in the file
	flags: int
	minalloc: int       # bytes in memory (0 means 64K)
	data: bytes
	relocs: list = field(default_factory=list)

	@property
	def is_data(self):
		return bool(self.flags & 1)

	@property
	def mem_size(self):
		return self.minalloc or 0x10000


class NEImage:
	def __init__(self, path):
		self.path = path
		d = open(path, 'rb').read()
		self.raw = d
		ne = struct.unpack_from('<I', d, 0x3C)[0]
		if d[ne:ne + 2] != b'NE':
			raise ValueError(f'{path}: no NE header')
		self.ne = ne
		count = struct.unpack_from('<H', d, ne + 0x1C)[0]
		self.autodata = struct.unpack_from('<H', d, ne + 0x0E)[0]
		ip, cs = struct.unpack_from('<HH', d, ne + 0x14)
		sp, ss = struct.unpack_from('<HH', d, ne + 0x18)
		self.entry, self.stack = (cs, ip), (ss, sp)
		table = ne + struct.unpack_from('<H', d, ne + 0x22)[0]
		modref = ne + struct.unpack_from('<H', d, ne + 0x28)[0]
		imported = ne + struct.unpack_from('<H', d, ne + 0x2A)[0]
		nmod = struct.unpack_from('<H', d, ne + 0x1E)[0]
		shift = struct.unpack_from('<H', d, ne + 0x32)[0]
		self.modules = []
		for i in range(nmod):
			o = imported + struct.unpack_from('<H', d, modref + 2 * i)[0]
			self.modules.append(d[o + 1:o + 1 + d[o]].decode('latin-1'))
		self.segments = {}
		for i in range(count):
			sector, length, flags, minalloc = struct.unpack_from('<HHHH', d, table + i * 8)
			start = sector << shift
			length = (length or 0x10000) if sector else 0
			seg = Segment(i + 1, start, length, flags, minalloc, d[start:start + length])
			if start and flags & 0x100:
				seg.relocs = self._relocs(seg, d, start + length)
			self.segments[i + 1] = seg

	@staticmethod
	def _relocs(seg, d, at):
		n = struct.unpack_from('<H', d, at)[0]
		out = []
		for k in range(n):
			src, flags, off, a, b = struct.unpack_from('<BBHHH', d, at + 2 + 8 * k)
			r = Reloc(src, flags & 3, bool(flags & ADDITIVE), [])
			if r.kind == TGT_INTERNAL:
				r.seg, r.off = a & 0xFF, b
			else:
				r.module, r.ordinal = a, b
			if r.additive:
				r.where = [off]
			else:
				# The locations form a chain through the segment data, ended by FFFFh.
				seen = set()
				while off != 0xFFFF and off not in seen and off + 2 <= len(seg.data):
					seen.add(off)
					r.where.append(off)
					off = struct.unpack_from('<H', seg.data, off)[0]
			out.append(r)
		return out

	def loaded(self, number, selector_of, allow_import=lambda where: False):
		"""Segment `number`'s bytes with its relocations applied: internal references become
		the selectors selector_of(segment) gives (or None: left as in the file, and listed).
		Imports and OS fixups are left as in the file and listed; allow_import(offset) says
		whether one at that offset is acceptable to the caller.
		Returns (bytes, [(offset, Reloc)] left unpatched)."""
		seg = self.segments[number]
		mem = bytearray(seg.data)
		unpatched = []
		for r in seg.relocs:
			if r.kind != TGT_INTERNAL or r.seg == 0xFF:
				unpatched += [(w, r) for w in r.where]
				continue
			sel = selector_of(r.seg)
			if sel is None:
				unpatched += [(w, r) for w in r.where]
				continue
			for w in r.where:
				if r.src == SRC_SELECTOR:
					val = sel
					if r.additive:
						val = (val + struct.unpack_from('<H', mem, w)[0]) & 0xFFFF
					struct.pack_into('<H', mem, w, val)
				elif r.src == SRC_FARPTR:
					off = r.off
					if r.additive:
						off = (off + struct.unpack_from('<H', mem, w)[0]) & 0xFFFF
					struct.pack_into('<HH', mem, w, off, sel)
				elif r.src == SRC_OFFSET:
					off = r.off
					if r.additive:
						off = (off + struct.unpack_from('<H', mem, w)[0]) & 0xFFFF
					struct.pack_into('<H', mem, w, off)
				elif r.src == SRC_LOBYTE:
					mem[w] = r.off & 0xFF
				else:
					unpatched.append((w, r))
		return bytes(mem), unpatched
