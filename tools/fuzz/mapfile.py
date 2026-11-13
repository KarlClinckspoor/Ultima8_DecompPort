"""out/U8.MAP, the linker map of the built U8.EXE: module placement and public symbols.

Addresses are NE segment number : offset. Three sections are read:
- "Detailed map of segments": one line per module contribution (segment, offset, length,
  class, segment name, group, module), which places a module's code and its data;
- "Publics by Name": symbol addresses (C names with a leading underscore, C++ names
  demangled as Borland printed them).
"""
import re
from dataclasses import dataclass

DETAIL = re.compile(r'^ ([0-9A-F]{4}):([0-9A-F]{4}) ([0-9A-F]{4}) C=(\S+)\s+S=(\S+)\s+G=(\S+)\s+M=(.+?)\s+ACBP=')
PUBLIC = re.compile(r'^ ([0-9A-F]{4}):([0-9A-F]{4})\s+(idle\s+)?(\S.*?)\s*$')


@dataclass
class Piece:
	seg: int
	off: int
	length: int
	cls: str
	name: str
	group: str
	module: str


class MapFile:
	def __init__(self, path):
		self.pieces = []
		self.publics = {}
		section = None
		for line in open(path, encoding='latin-1'):
			s = line.rstrip('\n')
			if s.startswith('Detailed map of segments'):
				section = 'detail'
				continue
			if 'Publics by Name' in s:
				section = 'name'
				continue
			if 'Publics by Value' in s:
				section = None
				continue
			if section == 'detail':
				m = DETAIL.match(s)
				if m:
					self.pieces.append(Piece(int(m[1], 16), int(m[2], 16), int(m[3], 16), m[4], m[5],
					                         m[6], m[7]))
			elif section == 'name':
				m = PUBLIC.match(s)
				if m:
					self.publics.setdefault(m[4], (int(m[1], 16), int(m[2], 16)))

	def symbol(self, name):
		if name not in self.publics:
			raise KeyError(f'U8.MAP has no public {name!r}')
		return self.publics[name]

	def piece(self, module, segname):
		"""The contribution of `module` to segment `segname` (e.g. RANDINT, _DATA or RANDINT_TEXT)."""
		for p in self.pieces:
			if p.module.upper() == module.upper() and p.name.upper() == segname.upper():
				return p
		raise KeyError(f'U8.MAP has no {segname} piece of module {module}')

	def code_piece(self, seg, off):
		"""The code contribution containing seg:off."""
		for p in self.pieces:
			if p.seg == seg and p.cls == 'CODE' and p.off <= off < p.off + p.length:
				return p
		return None

	def resolve(self, spec):
		"""An address from a target file: 'SSSS:OOOO', a public symbol, or
		'MODULE.SEGNAME+offset' (a module's own piece of a segment, for statics that are not
		public: RANDINT._DATA+0 is RANDINT.ASM's seed)."""
		m = re.fullmatch(r'([0-9A-Fa-f]{1,4}):([0-9A-Fa-f]{1,4})', spec)
		if m:
			return int(m[1], 16), int(m[2], 16)
		m = re.fullmatch(r'(\w+)\.(\w+)(?:\+(0x[0-9A-Fa-f]+|\d+))?', spec)
		if m and spec not in self.publics:
			p = self.piece(m[1], m[2])
			return p.seg, p.off + (int(m[3], 0) if m[3] else 0)
		return self.symbol(spec)

	def name_at(self, seg, off):
		best = None
		for name, (s, o) in self.publics.items():
			if s == seg and o <= off and (best is None or o > best[1]):
				best = (name, o)
		return best
