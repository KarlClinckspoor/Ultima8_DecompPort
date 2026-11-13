"""Call stubs: routines that call out of themselves, run without their callees.

A target lists `stubs = [{symbol, port, args, returns, effects, rows}]` (targets.toml):

- symbol: the callee in U8.MAP (a public name, or a virtual function the routine reaches
  through a vtable in DGROUP: the vtable's far pointer already names that function's segment
  and offset, so it is stubbed the same way).
- port: the name the port side's stub uses (`fz_stub_call("AreaItemFinder::gotoNextList",
  ...)` in a glue file); also the name reports give the call.
- args: [{name, type}] in C order, as the caller pushes them: u16, i16, u8 (a word, the low
  byte compared), u32, i32, ptr (a far pointer, compared by what it points at: which buffer or
  global and where in it; see convs.py for buffers whose layout differs), deref:N (a far
  pointer whose first N bytes are compared, for pointers into the caller's stack frame),
  name:<conv> (a 16-bit name of a structure element: a DOS offset, a port slot number).
- returns: {type = u8|i16|u16|i32|u32|void, range = [lo, hi], edges = [...]}: what each call
  returns, drawn per case and per call (a table of `rows` entries; calls past the table
  return 0 and have no effect). u8 returns get a random AH on the DOS side, as the C callee
  leaves it; 16-bit returns a random DX.
- effects: [{arg, offset, size = 1|2, range, edges}]: per call, a value written through the
  far pointer argument `arg` (its index in args) at `offset`, the way a callee changes the
  object it is given (gotoNextList sets the finder's referent). Only through pointers to
  buffers whose layout both sides share.
- rows: entries in the per-call table (default 8).

DOS side. Each callee's NE segment gets a selector of its own (the routine's relocations
already name that segment and offset; no byte of the routine changes): a code segment of the
harness with, at each stubbed offset, a jump to a body that is fixed for the run (generated
once from the stub list, never rewritten per case). A body saves what it uses, appends an
entry to the call log in the stub data segment (a selector of its own): its number, the
caller's argument words from the stack, and the bytes behind deref pointers; counts the call;
writes the effects and loads AX and DX from this call's row of its table, or zeros past the
table; and returns far (the callees are C functions: the caller pops). Per case only the
data segment changes (tables in, counters zeroed).

Port side. The glue defines the callee itself (glue_stubs.cpp: fz_stub_call), so the module
that really defines it is not linked: it logs its arguments into the same kind of log and
returns from the same table, applying the same effects.

Compared, after each call of the routine: the number of stub calls ('stub calls') and each
logged call ('stub call N': the callee's name and its arguments by meaning), besides the
usual results.
"""
import ctypes
import struct
from dataclasses import dataclass, field

from . import convs

LOG_CAP = 48                    # calls logged per case (more are counted)
ENTRY = 0x80                    # log entry: word id, argument words from +2, deref bytes from +40h
DEREF_AT, DEREF_MAX = 0x40, 32  # two deref arguments of up to 32 bytes per call
LOG_AT = 0x100
TABLE_AT = LOG_AT + LOG_CAP * ENTRY
DATA_SIZE = 0x4000
ARG_WORDS = {'u16': 1, 'i16': 1, 'u8': 1, 'u32': 2, 'i32': 2, 'ptr': 2}
RET_BITS = {'void': 0, 'u8': 8, 'i8': 8, 'u16': 16, 'i16': 16, 'u32': 32, 'i32': 32}
KIND_VALUE, KIND_PTR, KIND_DEREF = 0, 1, 2


def arg_words(typ):
	if typ.startswith('deref:'):
		return 2
	if typ.startswith('name:'):
		return 1
	return ARG_WORDS[typ]


@dataclass
class ValueSpec:
	type: str = 'u16'
	lo: int = None
	hi: int = None
	edges: list = field(default_factory=list)
	choose: str = ''              # a case value (a list a generator made) to draw from instead

	@classmethod
	def load(cls, d):
		d = dict(d or {})
		if 'range' in d:
			d['lo'], d['hi'] = d.pop('range')
		return cls(**d)

	def draw(self, rng, v=None):
		if self.choose:
			return rng.choice(v[self.choose])
		bits = RET_BITS.get(self.type, 16) or 16
		signed = self.type.startswith('i')
		lo = self.lo if self.lo is not None else (-(1 << (bits - 1)) if signed else 0)
		hi = self.hi if self.hi is not None else ((1 << (bits - 1)) - 1 if signed else (1 << bits) - 1)
		edges = [e for e in self.edges] + [lo, hi]
		v = rng.choice(edges) if rng.random() < 0.25 else rng.randint(lo, hi)
		return v & ((1 << bits) - 1)


@dataclass
class StubSpec:
	symbol: str
	port: str
	args: list = field(default_factory=list)
	returns: ValueSpec = field(default_factory=lambda: ValueSpec('void'))
	effects: list = field(default_factory=list)       # [(arg index, offset, size, ValueSpec)]
	rows: int = 8

	@classmethod
	def load(cls, d):
		d = dict(d)
		r = d.get('returns', 'void')
		d['returns'] = ValueSpec('void') if r == 'void' else ValueSpec.load(r)
		effs = []
		for e in d.get('effects', []):
			e = dict(e)
			arg, off, size = e.pop('arg'), e.pop('offset', 0), e.pop('size', 2)
			effs.append((arg, off, size, ValueSpec.load({'type': 'u16' if size == 2 else 'u8', **e})))
		d['effects'] = effs
		s = cls(**d)
		if not 0 < s.rows <= 64 or s.cols > 6 or len(s.args) > 8:
			raise ValueError(f'stub {s.port}: at most 64 rows, 4 effects, 8 arguments (glue_stubs.cpp)')
		for a, _, size, _ in s.effects:
			if s.args[a]['type'] != 'ptr' or size not in (1, 2):
				raise ValueError(f'stub {s.port}: effect through argument {a} needs a ptr argument and size 1 or 2')
		if sum(1 for a in s.args if a['type'].startswith('deref:')) > 2:
			raise ValueError(f'stub {s.port}: at most two deref arguments')
		for a in s.args:
			if a['type'].startswith('deref:') and not 0 < int(a['type'][6:]) <= DEREF_MAX:
				raise ValueError(f'stub {s.port}: deref of 1 to {DEREF_MAX} bytes')
		if 1 + sum(arg_words(a['type']) for a in s.args) > DEREF_AT // 2:
			raise ValueError(f'stub {s.port}: too many argument words')
		return s

	@property
	def cols(self):
		return 2 + len(self.effects)


def generate(specs, rng, v):
	"""Per stub, its table: rows of (ax, dx, [effect values])."""
	out = []
	for s in specs:
		rows = []
		for _ in range(s.rows):
			val = s.returns.draw(rng, v) if s.returns.type != 'void' else rng.getrandbits(16)
			bits = RET_BITS[s.returns.type]
			if bits == 32:
				ax, dx = val & 0xFFFF, val >> 16
			elif bits == 8:
				ax, dx = (rng.getrandbits(8) << 8) | (val & 0xFF), rng.getrandbits(16)
			else:
				ax, dx = val & 0xFFFF, rng.getrandbits(16)
			rows.append((ax, dx, [e[3].draw(rng, v) for e in s.effects]))
		out.append(rows)
	return out


def describe(specs, tables):
	parts = []
	for s, rows in zip(specs, tables):
		if s.returns.type == 'void' and not s.effects:
			continue
		vals = []
		for ax, dx, effs in rows:
			bits = RET_BITS[s.returns.type]
			r = '' if not bits else f'{(dx << 16 | ax) if bits == 32 else ax & ((1 << bits) - 1):X}h'
			vals.append('/'.join([r] * bool(r) + [f'{e:X}h' for e in effs]))
		parts.append(f'{s.port}: ' + ' '.join(vals))
	return '; '.join(parts)


def _signed(v, bits):
	v &= (1 << bits) - 1
	return v - (1 << bits) if v >> (bits - 1) else v


def format_value(typ, v):
	if typ == 'u8':
		return f'{v & 0xFF:02X}h'
	if typ == 'i16':
		return str(_signed(v, 16))
	if typ == 'i32':
		return str(_signed(v, 32))
	if typ == 'u32':
		return f'{v & 0xFFFFFFFF:08X}h'
	return f'{v & 0xFFFF:04X}h'


# ---- the DOS side ----------------------------------------------------------------------------

class Asm:
	"""Just the instructions the stub bodies use, encoded by hand (checked by disassembly in
	selftest.py: stubs_disassembly)."""

	def __init__(self, origin):
		self.b = bytearray()
		self.origin = origin
		self.fix = []                                     # (position of rel16, label)
		self.labels = {}

	def __iadd__(self, data):
		self.b += bytes(data)
		return self

	def w(self, v):
		return struct.pack('<H', v & 0xFFFF)

	def label(self, name):
		self.labels[name] = len(self.b)

	def jmp(self, name):                                 # jmp near label
		self.b += b'\xE9\0\0'
		self.fix.append((len(self.b) - 2, name))

	def jb_over_jmp(self, name):                         # jb +3; jmp near label (jae label)
		self.b += b'\x72\x03'
		self.jmp(name)

	def done(self):
		for pos, name in self.fix:
			struct.pack_into('<H', self.b, pos, (self.labels[name] - (pos + 2)) & 0xFFFF)
		return bytes(self.b)


def stub_body(s, index, data_sel, table_at):
	a = Asm(0)
	w = a.w
	a += b'\x55\x8B\xEC'                                  # push bp; mov bp, sp
	a += b'\x1E\x06\x56\x57\x53\x51'                      # push ds, es, si, di, bx, cx
	a += b'\xB8' + w(data_sel) + b'\x8E\xD8\x8E\xC0'      # mov ax, DATA; mov ds, ax; mov es, ax
	a += b'\xFC'                                          # cld
	# The log entry: number, argument words, deref bytes.
	a += b'\x8B\x1E' + w(0)                               # mov bx, [0] (calls so far)
	a += b'\x81\xFB' + w(LOG_CAP)                         # cmp bx, LOG_CAP
	a.jb_over_jmp('logged')
	a += b'\x8B\xFB\xC1\xE7\x07'                          # mov di, bx; shl di, 7 (ENTRY = 80h)
	a += b'\x81\xC7' + w(LOG_AT)                          # add di, LOG_AT
	a += b'\xC7\x05' + w(index)                           # mov word [di], index
	nwords = sum(arg_words(x['type']) for x in s.args)
	for j in range(nwords):                               # caller's words at [bp+6+2j]
		a += bytes([0x8B, 0x46, 6 + 2 * j])               # mov ax, [bp+6+2j]
		a += bytes([0x89, 0x45, 2 + 2 * j])               # mov [di+2+2j], ax
	j = k = 0
	for x in s.args:
		if x['type'].startswith('deref:'):
			n = int(x['type'][6:])
			a += b'\x57\x1E'                              # push di; push ds
			a += bytes([0xC5, 0x76, 6 + 2 * j])           # lds si, [bp+6+2j]
			a += b'\x81\xC7' + w(DEREF_AT + DEREF_MAX * k)  # add di, deref area
			a += b'\xB9' + w(n) + b'\xF3\xA4'             # mov cx, n; rep movsb
			a += b'\x1F\x5F'                              # pop ds; pop di
			k += 1
		j += arg_words(x['type'])
	a.label('logged')
	a += b'\xFF\x06' + w(0)                               # inc word [0]
	a += b'\x8B\x36' + w(2 + 2 * index)                   # mov si, [count]
	a += b'\xFF\x06' + w(2 + 2 * index)                   # inc word [count]
	a += b'\x81\xFE' + w(s.rows)                          # cmp si, rows
	a.jb_over_jmp('zero')
	a += b'\x69\xF6' + w(2 * s.cols)                      # imul si, si, row bytes
	a += b'\x81\xC6' + w(table_at)                        # add si, table
	words = [0]
	for x in s.args:
		words.append(words[-1] + arg_words(x['type']))
	for e, (arg, off, size, _) in enumerate(s.effects):
		a += bytes([0xC4, 0x7E, 6 + 2 * words[arg]])      # les di, [bp+6+2*word(arg)]
		a += bytes([0x8B, 0x44, 4 + 2 * e])               # mov ax, [si+4+2e]
		a += (b'\x26\x89\x85' if size == 2 else b'\x26\x88\x85') + w(off)   # mov es:[di+off], ax/al
	a += b'\x8B\x04\x8B\x54\x02'                          # mov ax, [si]; mov dx, [si+2]
	a.jmp('out')
	a.label('zero')
	a += b'\x31\xC0\x31\xD2'                              # xor ax, ax; xor dx, dx
	a.label('out')
	a += b'\x59\x5B\x5F\x5E\x07\x1F\x5D'                  # pop cx, bx, di, si, es, ds, bp
	a += b'\xCB'                                          # retf
	return a.done()


class DosStubs:
	def __init__(self, dos, specs, loaded_segs):
		self.dos, self.specs = dos, specs
		if len(specs) > 16:
			raise ValueError(f'{dos.t.name}: at most 16 stubs (glue_stubs.cpp)')
		m = dos.m
		self.data_sel = m.alloc_selector()
		m.define(self.data_sel, DATA_SIZE)
		self.table_at = []
		at = TABLE_AT
		for s in specs:
			self.table_at.append(at)
			at += s.rows * s.cols * 2
		if at > DATA_SIZE:
			raise ValueError(f'{dos.t.name}: stub tables do not fit')
		by_seg = {}
		self.where = []
		for i, s in enumerate(specs):
			seg, off = dos.map.resolve(s.symbol)
			if seg in loaded_segs:
				raise ValueError(f'{dos.t.name}: stub {s.symbol} is in segment {seg:#x}, which the target loads')
			by_seg.setdefault(seg, []).append((off, i))
			self.where.append((seg, off))
		self.code = {}
		for seg, entries in by_seg.items():
			entries.sort()
			for (o1, _), (o2, _) in zip(entries, entries[1:]):
				if o2 - o1 < 3:
					raise ValueError(f'{dos.t.name}: stubbed entries {seg:04X}:{o1:04X} and {o2:04X} are too close')
			at = (entries[-1][0] + 3 + 15) & ~15
			code = bytearray(at)
			for off, i in entries:
				body = stub_body(specs[i], i, self.data_sel, self.table_at[i])
				code[off:off + 3] = b'\xE9' + struct.pack('<H', (at - (off + 3)) & 0xFFFF)
				code += body
				at = len(code)
			if len(code) > 0x10000:
				raise ValueError(f'{dos.t.name}: stub segment {seg:#x} over 64K')
			self.code[seg] = bytes(code)
			m.define(seg * 8, len(code), code=True, data=code)
		self.v = None

	def case(self, v):
		self.v = v
		data = bytearray(DATA_SIZE)
		for i, (s, rows) in enumerate(zip(self.specs, v['stubs'])):
			at = self.table_at[i]
			for ax, dx, effs in rows:
				struct.pack_into(f'<{s.cols}H', data, at, ax, dx, *effs)
				at += 2 * s.cols
		self.dos.sync(self.data_sel, 0, bytes(data))

	def collect(self):
		d = self.dos.reread(self.data_sel, 0, DATA_SIZE)
		count = struct.unpack_from('<H', d, 0)[0]
		r = {'stub calls': count}
		ctx = convs.Context(None, self.v)
		for k in range(min(count, LOG_CAP)):
			e = d[LOG_AT + k * ENTRY:LOG_AT + (k + 1) * ENTRY]
			i = struct.unpack_from('<H', e, 0)[0]
			if i >= len(self.specs):
				r[f'stub call {k + 1}'] = f'(log entry with stub number {i})'
				continue
			s = self.specs[i]
			words = struct.unpack_from(f'<{DEREF_AT // 2 - 1}H', e, 2)
			j = nd = 0
			args = []
			for x in s.args:
				typ = x['type']
				if typ == 'ptr':
					args.append(self.pointer(words[j], words[j + 1], ctx))
				elif typ.startswith('deref:'):
					n = int(typ[6:])
					args.append(e[DEREF_AT + DEREF_MAX * nd:DEREF_AT + DEREF_MAX * nd + n].hex(' '))
					nd += 1
				elif typ.startswith('name:'):
					args.append(convs.CONVS[typ[5:]].dos_name(words[j], ctx))
				elif arg_words(typ) == 2:
					args.append(format_value(typ, words[j] | words[j + 1] << 16))
				else:
					args.append(format_value(typ, words[j]))
				j += arg_words(typ)
			r[f'stub call {k + 1}'] = call_text(s, args)
		return r

	def pointer(self, off, sel, ctx):
		dos = self.dos
		for b in dos.t.buffers:
			if dos.bufsel[b.name] == sel:
				rel = off - b.offset
				if b.conv:
					return convs.CONVS[b.conv].dos_ptr(rel, ctx)
				return f'{b.name}+{rel:X}h'
		if sel == dos.ds:
			for g, gsel, goff in dos.globals:
				if gsel == sel and goff <= off < goff + g.size:
					return f'{g.name}+{off - goff:X}h'
			return f'DGROUP:{off:04X}'
		return f'{sel:04X}:{off:04X} (unknown)'


def call_text(s, args):
	return f'{s.port}(' + ', '.join(f'{x["name"]}={v}' for x, v in zip(s.args, args)) + ')'


# ---- the port side ---------------------------------------------------------------------------

class PortEntry(ctypes.Structure):
	_fields_ = [('stub', ctypes.c_int32), ('nargs', ctypes.c_int32), ('val', ctypes.c_uint64 * 8),
	            ('bytes', (ctypes.c_uint8 * DEREF_MAX) * 8)]


class PortStubs:
	def __init__(self, port, specs, host):
		self.port, self.specs, self.host = port, specs, host
		lib = host.lib
		lib.fz_stub_reset.argtypes = [ctypes.c_int]
		lib.fz_stub_config.argtypes = [ctypes.c_int, ctypes.c_char_p, ctypes.c_int, ctypes.POINTER(ctypes.c_int),
		                               ctypes.POINTER(ctypes.c_int), ctypes.c_int, ctypes.c_int,
		                               ctypes.POINTER(ctypes.c_uint16), ctypes.c_int, ctypes.POINTER(ctypes.c_int)]
		lib.fz_stub_count.restype = ctypes.c_int
		lib.fz_stub_entry.restype = ctypes.POINTER(PortEntry)
		lib.fz_stub_entry.argtypes = [ctypes.c_int]
		lib.fz_stub_log_cap.restype = ctypes.c_int
		if lib.fz_stub_log_cap() != LOG_CAP:
			raise ValueError(f'host stub log holds {lib.fz_stub_log_cap()} calls, the DOS side {LOG_CAP}')
		self.lib = lib
		self.gaddr = []
		for g in port.t.globals:
			if g.port:
				addr, size = host.global_(g.port)
				self.gaddr.append((g, addr, size))

	def case(self, v, bufs):
		self.v, self.bufs = v, bufs
		lib = self.lib
		lib.fz_stub_reset(len(self.specs))
		for i, (s, rows) in enumerate(zip(self.specs, v['stubs'])):
			kinds = [KIND_PTR if x['type'] == 'ptr' else KIND_DEREF if x['type'].startswith('deref:') else KIND_VALUE
			         for x in s.args]
			nbytes = [int(x['type'][6:]) if x['type'].startswith('deref:') else 0 for x in s.args]
			flat = [w for ax, dx, effs in rows for w in (ax, dx, *effs)]
			effs = [x for a, off, size, _ in s.effects for x in (a, off, size)]
			lib.fz_stub_config(i, s.port.encode(), len(s.args), (ctypes.c_int * 8)(*kinds),
			                   (ctypes.c_int * 8)(*nbytes), s.rows, s.cols, (ctypes.c_uint16 * len(flat))(*flat),
			                   len(s.effects), (ctypes.c_int * max(1, len(effs)))(*effs))

	def collect(self):
		count = self.lib.fz_stub_count()
		r = {'stub calls': count}
		ctx = convs.Context(self.host, self.v)
		for k in range(min(count, LOG_CAP)):
			e = self.lib.fz_stub_entry(k).contents
			if not 0 <= e.stub < len(self.specs):
				r[f'stub call {k + 1}'] = f'(log entry with stub number {e.stub})'
				continue
			s = self.specs[e.stub]
			if e.nargs != len(s.args):
				r[f'stub call {k + 1}'] = f'{s.port} called with {e.nargs} arguments, {len(s.args)} declared'
				continue
			args = []
			for j, x in enumerate(s.args):
				typ = x['type']
				if typ == 'ptr':
					args.append(self.pointer(e.val[j], ctx))
				elif typ.startswith('deref:'):
					args.append(bytes(e.bytes[j][:int(typ[6:])]).hex(' '))
				elif typ.startswith('name:'):
					args.append(convs.CONVS[typ[5:]].port_name(e.val[j] & 0xFFFF, ctx))
				else:
					args.append(format_value(typ, e.val[j]))
			r[f'stub call {k + 1}'] = call_text(s, args)
		return r

	def pointer(self, addr, ctx):
		if not addr:
			return 'null'
		for b in self.port.t.buffers:
			buf = self.bufs[b.name]
			base = ctypes.addressof(buf)
			if base <= addr < base + len(buf.raw):
				rel = addr - base
				if b.conv:
					return convs.CONVS[b.conv].port_ptr(rel, ctx)
				return f'{b.name}+{rel:X}h'
		for g, gaddr, size in self.gaddr:
			if gaddr <= addr < gaddr + size:
				return f'{g.name}+{addr - gaddr:X}h'
		return f'host {addr:#x} (unknown)'
