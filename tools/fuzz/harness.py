"""The differential fuzzer: targets, inputs, the two sides, comparison and reports.

A target (tools/fuzz/targets.toml) names a routine of U8.EXE and the port function that
corresponds to it. For each case the same inputs go to both:
- DOS side: the routine's own bytes, from the reference U8.EXE, run in Unicorn in 16-bit
  protected mode (machine.py) with the segments it uses loaded and relocated (ne.py);
- port side: the port's code for the routine, compiled into the host library (porthost.py).
The results compared are the return value, the globals and buffers the target declares as
outputs; on the DOS side alone the harness also checks the calling convention (registers the
caller expects preserved, the stack pointer) and that nothing outside the declared outputs
was written.
"""
import ctypes
import random
import struct
import time
from dataclasses import dataclass, field

from .machine import Machine, Fault, STUB_SEL, RENEW_CALLS, NEAR_RETURN, SLOT, STRIDE, PAGE
from .generators import GENERATORS
from .porthost import CTYPES
from . import stubs as stubmod
from . import convs

WIDTH = {'u8': 8, 'i8': 8, 'u16': 16, 'i16': 16, 'u32': 32, 'i32': 32}
SIGNED = {'i8', 'i16', 'i32'}
STACK_TOP_FRAME = 0x100          # bytes above the initial SP: the caller's frame, must not change
EDGES = {
	8: [0, 1, 2, 0x7E, 0x7F, 0x80, 0x81, 0xFE, 0xFF],
	16: [0, 1, 2, 0x7FFE, 0x7FFF, 0x8000, 0x8001, 0xFFFE, 0xFFFF, 0xFF, 0x100],
	32: [0, 1, 2, 0x7FFF, 0x8000, 0xFFFF, 0x10000, 0x1FFFF, 0x7FFFFFFF, 0x80000000, 0x80000001,
	     0xFFFF0000, 0xFFFFFFFE, 0xFFFFFFFF, 0x0000FFFE, 0xFFFF8000],
}
# What the C calling convention (Borland C++ 3.1, large model) makes of the registers.
C_PRESERVED = ('si', 'di', 'bp', 'ds', 'ss')
C_SCRATCH_NOTE = ('ax, bx, cx, dx, es and the flags other than DF are the callee\'s to change under the '
                  'Borland C convention; only the declared return registers are results')


def signed(v, bits):
	v &= (1 << bits) - 1
	return v - (1 << bits) if v >> (bits - 1) else v


def fmt(v, typ):
	if isinstance(v, (bytes, bytearray)):
		return f'{len(v)} bytes'
	bits = WIDTH.get(typ, 16)
	s = f'{v & ((1 << bits) - 1):0{bits // 4}X}h'
	if typ in SIGNED and signed(v, bits) < 0:
		s += f' ({signed(v, bits)})'
	return s


# ---- the targets file ------------------------------------------------------------------------

@dataclass
class Input:
	name: str
	type: str
	lo: int = None
	hi: int = None
	edges: list = field(default_factory=list)
	# Random-phase shaping, so that the interesting region is not left to chance: `ge` names an
	# earlier input this one is at least (3 cases in 4), `between` two earlier inputs this one
	# lies between (3 cases in 4). Edge cases ignore both.
	ge: str = ''
	between: list = field(default_factory=list)

	def as_typed(self, v):
		bits = WIDTH[self.type]
		return signed(v, bits) if self.type in SIGNED else v

	def __post_init__(self):
		bits = WIDTH[self.type]
		smin, smax = (-(1 << (bits - 1)), (1 << (bits - 1)) - 1) if self.type in SIGNED else (0, (1 << bits) - 1)
		if self.lo is None:
			self.lo, self.hi = smin, smax
		extra = [v & ((1 << bits) - 1) for v in self.edges]
		as_typed = lambda v: signed(v, bits) if self.type in SIGNED else v
		cand = [as_typed(v) for v in EDGES[bits]] + [self.lo, self.lo + 1, self.hi - 1, self.hi, 0]
		edges = []
		for v in cand:
			if self.lo <= v <= self.hi and (v & ((1 << bits) - 1)) not in edges:
				edges.append(v & ((1 << bits) - 1))
		for v in extra:
			if v not in edges:
				edges.append(v)
		self.edge_values = edges

	def random(self, rng):
		bits = WIDTH[self.type]
		if rng.random() < 0.125:
			return rng.choice(self.edge_values)
		return rng.randint(self.lo, self.hi) & ((1 << bits) - 1)


@dataclass
class Buffer:
	name: str
	size: int
	fill: str = 'zero'            # zero | pattern (fixed for the run) | random (per case) | struct
	                              # | gen:<name> (generators.GENERATORS[name](rng, values, buffer))
	elem: str = 'u8'              # element type for random fills
	lo: int = None
	hi: int = None
	layout: list = field(default_factory=list)   # struct: [[type, name], ...]
	offset: int = 0               # offset of the buffer in its segment on the DOS side
	limit: int = 0                # segment size on the DOS side (default offset + size)
	compare: bool = False         # an output: compared after the call
	scratch: bool = False         # the routine may write it, and what it writes is not compared
	conv: str = ''                # convs.CONVS entry: the port's layout differs (compared by meaning)


@dataclass
class Global:
	name: str
	at: str
	size: int
	port: str
	init: str = 'image'           # an input name, or 'image' (U8.EXE's initial bytes, both sides),
	                              # or 'farptr:<buffer>' (a far pointer to a buffer; DOS side only,
	                              # port = "": the glue is handed the buffer itself)
	compare: bool = True
	conv: str = ''                # convs.CONVS entry: the port's value has another layout


@dataclass
class Target:
	name: str
	module: str
	entry: str
	port: str
	call: str = 'far'
	convention: str = 'c'
	args: list = field(default_factory=list)     # [{name, type}] ; type farptr:<buffer>
	ret: str = 'void'
	inputs: list = field(default_factory=list)
	globals: list = field(default_factory=list)
	buffers: list = field(default_factory=list)
	port_args: list = None
	segments: list = field(default_factory=list)  # extra NE segments to load
	repeat: int = 1
	es: str = 'null'
	exclude: dict = field(default_factory=dict)  # register or check -> justification
	faults: str = ''                             # justification if DOS-side faults are accepted
	known: str = ''                              # a known, reported difference (see README)
	known_check: str = ''                        # KNOWN_CHECKS entry: is a difference the known one?
	known_if: str = ''                           # 'probe=value': `known` applies only then
	port_init: dict = field(default_factory=dict)  # global -> transform of its port-side value
	port_init_if: str = ''                       # 'probe=value': `port_init` applies only then
	stats: str = ''                              # STATS entry: counts printed after the target
	stubs: list = field(default_factory=list)    # call stubs (stubs.py): [{symbol, port, args, returns, ...}]
	shape: str = ''                              # SHAPERS entry: adjusts a case's scalar inputs
	seconds: float = 5.0                         # the DOS-side watchdog: a call running longer is stopped
	note: str = ''


def load_targets(doc):
	targets = []
	for t in doc.get('target', []):
		t = dict(t)
		args = t.get('args', [])
		inputs = []
		for i in t.pop('inputs', []):
			i = dict(i)
			if 'range' in i:
				i['lo'], i['hi'] = i.pop('range')
			inputs.append(Input(**i))
		names = {i.name for i in inputs}
		for a in args:
			if not a['type'].startswith(('farptr:', 'sel:')) and a['name'] not in names:
				inputs.append(Input(a['name'], a['type'], *(a.get('range') or (None, None)), a.get('edges', []),
				                    a.get('ge', ''), a.get('between', [])))
				names.add(a['name'])
		t['inputs'] = inputs
		t['globals'] = [Global(**g) for g in t.get('globals', [])]
		bufs = []
		for b in t.get('buffers', []):
			b = dict(b)
			if 'range' in b:
				b['lo'], b['hi'] = b.pop('range')
			bufs.append(Buffer(**b))
		t['buffers'] = bufs
		t['stubs'] = [stubmod.StubSpec.load(s) for s in t.get('stubs', [])]
		if t.get('port_args') is None:
			t['port_args'] = [('buf:' + a['type'].split(':', 1)[1]) if a['type'].startswith(('farptr:', 'sel:'))
			                  else 'arg:' + a['name'] for a in args]
		targets.append(Target(**t))
	return targets


# ---- inputs ----------------------------------------------------------------------------------

class Generator:
	"""Edge values first, then seeded random. With E the number of combinations of every
	input's edge values: if E is at most half the budget all are run, else half the budget
	goes to random combinations of edge values; the rest is random (with each value an edge
	value one time in eight)."""

	def __init__(self, target, seed, budget):
		self.t = target
		self.rng = random.Random(f'{seed}:{target.name}')
		self.budget = budget
		self.combos = 1
		for i in target.inputs:
			self.combos *= len(i.edge_values)
		self.n_edge = self.combos if self.combos <= budget // 2 else budget // 2
		self.pattern = {b.name: self.rng.randbytes(b.size) for b in target.buffers if b.fill == 'pattern'}

	def case(self, k):
		rng = self.rng
		v = {}
		if k < self.n_edge and self.combos <= self.budget // 2:
			n = k
			for i in self.t.inputs:
				v[i.name] = i.edge_values[n % len(i.edge_values)]
				n //= len(i.edge_values)
		elif k < self.n_edge:
			for i in self.t.inputs:
				v[i.name] = rng.choice(i.edge_values)
		else:
			typed = {i.name: i for i in self.t.inputs}
			for i in self.t.inputs:
				v[i.name] = i.random(rng)
				lo = hi = None
				if i.ge and rng.random() < 0.75:
					lo, hi = max(i.lo, typed[i.ge].as_typed(v[i.ge])), i.hi
				elif i.between and rng.random() < 0.75:
					a, b = (typed[n].as_typed(v[n]) for n in i.between)
					lo, hi = max(i.lo, min(a, b)), min(i.hi, max(a, b))
				if lo is not None and lo <= hi:
					v[i.name] = rng.randint(lo, hi) & ((1 << WIDTH[i.type]) - 1)
		if self.t.shape:
			# Relations among inputs that `ge` / `between` cannot state (a family module's SHAPERS);
			# it sees the phase so that it can leave the edge combinations alone or not.
			SHAPERS[self.t.shape](rng, v, self.t, k < self.n_edge)
		for b in self.t.buffers:
			if b.fill == 'zero':
				v['buf:' + b.name] = bytes(b.size)
			elif b.fill == 'pattern':
				v['buf:' + b.name] = self.pattern[b.name]
			elif b.fill.startswith('gen:'):
				v['buf:' + b.name] = bytes(GENERATORS[b.fill[4:]](rng, v, b))
			elif b.fill == 'random':
				if b.elem == 'u8' and b.lo is None:
					v['buf:' + b.name] = rng.randbytes(b.size)
				else:
					el = Input('elem', b.elem, b.lo, b.hi)
					n = b.size * 8 // WIDTH[b.elem]
					fmt_ = {8: 'B', 16: 'H', 32: 'I'}[WIDTH[b.elem]]
					v['buf:' + b.name] = struct.pack(f'<{n}{fmt_}', *(el.random(rng) for _ in range(n)))
		# The general registers' values on entry: the routine must not depend on them.
		v['regs'] = {r: rng.getrandbits(16) for r in ('ax', 'bx', 'cx', 'dx', 'si', 'di', 'bp')}
		if self.t.stubs:
			v['stubs'] = stubmod.generate(self.t.stubs, rng, v)
		return v


def pack_scalar(typ, value):
	bits = WIDTH[typ]
	return value.to_bytes(bits // 8, 'little') if bits != 8 else bytes([value & 0xFF])


# ---- the DOS side ----------------------------------------------------------------------------

class DosSide:
	def __init__(self, target, ne, mapfile, patches=()):
		self.t, self.ne, self.map = target, ne, mapfile
		self.m = Machine()
		self.cs, self.ip = mapfile.resolve(target.entry)
		self.piece = mapfile.code_piece(self.cs, self.ip)
		self.dgroup, (self.stack_seg, sp) = ne.autodata, ne.stack
		segs = [self.cs, self.dgroup, self.stack_seg] + [int(s, 0) if isinstance(s, str) else s for s in target.segments]
		self.loaded = {}
		self.unpatched = {}
		sel_of = lambda n: n * 8
		for n in segs:
			seg = ne.segments[n]
			data, unpatched = ne.loaded(n, sel_of)
			data = bytearray(data)
			for (ps, po, pb) in patches:
				if ps == n:
					data[po:po + len(pb)] = pb
			self.loaded[n] = bytes(data)
			self.unpatched[n] = unpatched
			size = len(data) if not seg.is_data else max(seg.mem_size, len(data))
			if n == self.cs and target.call == 'near':
				# The return trampoline goes at NEAR_RETURN; refuse rather than overwrite code there.
				if len(data) > NEAR_RETURN:
					raise ValueError(f'{target.name}: code segment {n:#x} has bytes at {NEAR_RETURN:04X}h, where the '
					                 f'near-return trampoline goes')
				size = 0x10000          # room for the near-return trampoline
			self.m.define(sel_of(n), size, code=not seg.is_data, data=data)
		# An import or an OS fixup inside the routine's own module is a call the harness cannot
		# make; say so rather than run into it.
		lo, hi = (self.piece.off, self.piece.off + self.piece.length) if self.piece else (self.ip, self.ip + 1)
		for w, r in self.unpatched[self.cs]:
			if lo <= w < hi:
				raise ValueError(f'{target.name}: unresolved relocation at {self.cs:04X}:{w:04X} in the routine '
				                 f'({r.describe(ne.modules)}); declare the segment or a stub')
		self.code_sel, self.ds, self.ss = self.cs * 8, self.dgroup * 8, self.stack_seg * 8
		self.stack_size = ne.segments[self.stack_seg].mem_size
		self.sp0 = self.stack_size - STACK_TOP_FRAME
		self.stack_image = bytes([0xA5]) * self.stack_size
		self.es = {'null': 0, 'dgroup': self.ds}[target.es]
		# Globals and buffers.
		self.globals = []
		for g in target.globals:
			s, o = mapfile.resolve(g.at)
			if s not in self.loaded:
				raise ValueError(f'{target.name}: global {g.name} at {s:04X}:{o:04X} is in segment {s:#x}, not loaded')
			self.globals.append((g, s * 8, o))
		self.bufsel = {}
		self.shadow = {}
		for b in target.buffers:
			size = b.limit or (b.offset + b.size)
			if size > SLOT:
				# A segment over 64K (32-bit offsets): one descriptor over several slots, whose
				# GDT indices are reserved, and a free one after them as a guard.
				pages = (size + PAGE - 1) // PAGE * PAGE
				sel = self.m.alloc_selector((pages + STRIDE - 1) // STRIDE + 1)
				self.m.define_big(sel, size)
			else:
				sel = self.m.alloc_selector()
				self.m.define(sel, size)
			self.bufsel[b.name] = sel
		# The writable regions whose changes are checked: data segments and the stack.
		# A data segment's memory beyond its file bytes (a BSS tail, minalloc > length) is zero.
		self.regions = {n * 8: self.loaded[n].ljust(ne.segments[n].mem_size, b'\0')
		                for n in segs if ne.segments[n].is_data and n != self.stack_seg}
		self.stubs = stubmod.DosStubs(self, target.stubs, set(segs)) if target.stubs else None

	def arg_bytes(self, v):
		out = []
		for a in self.t.args:
			typ = a['type']
			if typ.startswith('farptr:'):
				b = self._buf(typ[7:])
				out.append(struct.pack('<HH', b.offset, self.bufsel[b.name]))
			elif typ.startswith('sel:'):
				# A selector alone (`unsigned screen` in CPYVD): the routine addresses the buffer
				# from offset 0 of it, so the buffer must sit at offset 0.
				b = self._buf(typ[4:])
				if b.offset:
					raise ValueError(f'{self.t.name}: buffer {b.name} is passed by selector, so its offset must be 0')
				out.append(struct.pack('<H', self.bufsel[b.name]))
			elif WIDTH[typ] == 8:
				out.append(struct.pack('<H', v[a['name']] & 0xFF))
			else:
				out.append(pack_scalar(typ, v[a['name']]))
		if self.t.convention == 'pascal':
			out.reverse()
		return b''.join(out)

	def _buf(self, name):
		for b in self.t.buffers:
			if b.name == name:
				return b
		raise KeyError(f'{self.t.name}: no buffer {name}')

	def struct_bytes(self, b, v):
		out = bytearray()
		for typ, name in b.layout:
			if typ == 'sel':
				out += struct.pack('<H', self.bufsel[name])
			elif typ == 'farptr':
				out += struct.pack('<HH', self._buf(name).offset, self.bufsel[name])
			else:
				out += pack_scalar(typ, v[name])
		if len(out) != b.size:
			raise ValueError(f'{self.t.name}: struct {b.name} lays out {len(out)} bytes, declared {b.size}')
		return bytes(out)

	def setup(self, v):
		"""Memory as the case starts: returns {sel: bytes before the call} for the checked regions."""
		pre = {sel: bytearray(img) for sel, img in self.regions.items()}
		for g, sel, off in self.globals:
			if g.init == 'image':
				data = self.regions[sel][off:off + g.size]
			elif g.init.startswith('sel:'):
				data = struct.pack('<H', self.bufsel[self._buf(g.init[4:]).name])
			elif g.init.startswith('farptr:'):
				b = self._buf(g.init[7:])
				data = struct.pack('<HH', b.offset, self.bufsel[b.name])
			else:
				data = value_bytes(v[g.init], g.size)
			pre[sel][off:off + g.size] = data
		for sel, data in pre.items():
			self.sync(sel, 0, data)
		self.sync(self.ss, 0, self.stack_image)
		for b in self.t.buffers:
			data = v['buf:' + b.name] if b.fill != 'struct' else self.struct_bytes(b, v)
			v['buf:' + b.name] = data
			self.sync(self.bufsel[b.name], b.offset, data)
			pre[('buf', b.name)] = data
		if self.stubs:
			self.stubs.case(v)
		return pre

	def sync(self, sel, off, data):
		"""Makes the machine's memory at sel:off equal `data`, writing only the bytes that differ
		from what it holds (self.shadow), so a case costs what it changes, not 64K per segment."""
		sh = self.shadow.get(sel)
		if sh is None:
			sh = self.shadow[sel] = bytearray(self.m.read(sel, 0, self.m.limits[sel]))
		for a, b in diff_ranges(sh[off:off + len(data)], data, coarse=True):
			self.m.write(sel, off + a, data[a:b])
		sh[off:off + len(data)] = data

	def reread(self, sel, off, n):
		"""Reads machine memory and records it as what the machine holds."""
		data = self.m.read(sel, off, n)
		self.shadow[sel][off:off + n] = data
		return data

	def run(self, v, trace=False):
		"""Returns ([per-call results], [problems], last cs:ip seen or None, trace)."""
		if self.m.calls >= RENEW_CALLS:
			self.m = self.m.renew()
			self.shadow = {}
		pre = self.setup(v)
		args = self.arg_bytes(v)
		results, problems = [], []
		alltrace = []
		where = None
		for k in range(self.t.repeat):
			try:
				# (tracing calls a Python hook per instruction, rep-string iterations included:
				# CN_shiftUpAsm copies up to 192K, which then runs far past 5 s)
				self.m.call(self.code_sel, self.ip, far=self.t.call == 'far', ss=self.ss, sp=self.sp0, ds=self.ds,
				            es=self.es, args=args, regs=v['regs'], trace=trace, seconds=self.t.seconds * (20 if trace else 1))
			except Fault as f:
				problems.append(f'call {k + 1}: fault: {f.what} at {f.cs:04X}:{f.ip:04X}')
				where = (f.cs, f.ip)
				if trace:
					alltrace += self.m.trace
				break
			if trace:
				alltrace += self.m.trace
			results.append(self.collect(v))
			if self.stubs:
				results[-1].update(self.stubs.collect())
			problems +=[f'call {k + 1}: {p}' for p in self.abi(v, len(args))]
		problems += self.stray_writes(pre, len(args))
		if self.m.faulted:
			# Unicorn misreports every exception after the first on the same machine.
			self.m = self.m.renew()
			self.shadow = {}
		return results, problems, where, alltrace

	def collect(self, v):
		r = {}
		ax, dx = self.m.reg('ax'), self.m.reg('dx')
		ret = self.t.ret
		if ret.startswith('name:'):
			r['ret'] = convs.CONVS[ret[5:]].dos_name(ax, convs.Context(None, v))
		elif ret.startswith('farptr:'):
			# A far pointer into a buffer, compared by where it points (the port's glue returns
			# the offset from the buffer's start).
			b = self._buf(ret[7:])
			r['ret'] = f'{b.name}+{(ax - b.offset) & 0xFFFF:X}h' if dx == self.bufsel[b.name] else f'{dx:04X}:{ax:04X}'
		elif ret != 'void':
			bits = WIDTH[ret]
			r['ret'] = (ax & 0xFF) if bits == 8 else ax if bits == 16 else (dx << 16) | ax
		for g, sel, off in self.globals:
			if g.compare:
				r['global:' + g.name] = self.m.read(sel, off, g.size)
		for b in self.t.buffers:
			if b.compare:
				r['buf:' + b.name] = self.m.read(self.bufsel[b.name], b.offset, b.size)
		return r

	def abi(self, v, nargs):
		bad = []
		expect = {'si': v['regs']['si'], 'di': v['regs']['di'], 'bp': v['regs']['bp'], 'ds': self.ds, 'ss': self.ss}
		for reg in C_PRESERVED:
			if reg in self.t.exclude:
				continue
			got = self.m.reg(reg)
			if got != expect[reg]:
				bad.append(f'{reg} not preserved: {expect[reg]:04X}h on entry, {got:04X}h on return')
		sp_expect = self.sp0 - (nargs if self.t.convention == 'c' else 0)
		if 'sp' not in self.t.exclude and self.m.reg('sp') != sp_expect:
			bad.append(f'sp {self.m.reg("sp"):04X}h after return, expected {sp_expect:04X}h')
		if 'df' not in self.t.exclude and self.m.reg('flags') & 0x400:
			bad.append('DF set on return (C code expects it clear)')
		return bad

	def stray_writes(self, pre, nargs):
		"""Bytes changed outside the declared outputs: in DGROUP (and other data segments
		loaded), in the caller's stack frame, in input buffers."""
		bad = []
		declared = {}
		for g, sel, off in self.globals:
			declared.setdefault(sel, []).append((off, off + g.size))
		for sel, before in ((s, d) for s, d in pre.items() if isinstance(s, int)):
			after = bytearray(self.reread(sel, 0, len(before)))
			for lo, hi in declared.get(sel, []):
				after[lo:hi] = before[lo:hi]           # declared outputs are compared, not checked here
			if after != before:
				for a, b in diff_ranges(before, after):
					if any(lo <= a and b <= hi for lo, hi in declared.get(sel, [])):
						continue
					name = self.map.name_at(sel >> 3, a)
					bad.append(f'undeclared write {sel >> 3:04X}:{a:04X}-{b - 1:04X}'
					           + (f' (near {name[0]}+{a - name[1]:X}h)' if name else ''))
		for sel in list(self.regions) + [self.ss] + list(self.bufsel.values()):
			if self.m.slack_written(sel):
				bad.append(f'write past the limit of selector {sel:04X}h ({self.m.limits[sel]:#x} bytes)')
				self.m.clear_slack(sel)
		frame = self.reread(self.ss, 0, self.stack_size)[self.sp0:]
		if frame != self.stack_image[self.sp0:]:
			bad.append('the caller\'s stack frame (above the arguments) was written')
		for b in self.t.buffers:
			if b.compare or b.scratch:
				self.reread(self.bufsel[b.name], b.offset, b.size)
				continue
			if self.reread(self.bufsel[b.name], b.offset, b.size) != pre[('buf', b.name)]:
				bad.append(f'input buffer {b.name} was written')
		# The rest of each buffer's segment (before its offset, after its end up to the limit)
		# is zero and must stay so.
		for b in self.t.buffers:
			sel = self.bufsel[b.name]
			for lo, hi in ((0, b.offset), (b.offset + b.size, self.m.limits[sel])):
				if hi > lo and any(self.reread(sel, lo, hi - lo)):
					bad.append(f'write outside buffer {b.name}: selector {sel:04X}h offsets {lo:04X}-{hi - 1:04X}')
					self.sync(sel, lo, bytes(hi - lo))
		return bad


def pack_scalar_n(value, size):
	return (value & ((1 << (8 * size)) - 1)).to_bytes(size, 'little')


def value_bytes(value, size):
	"""A global's initial bytes from a case value: an integer input, or bytes a generator made."""
	if isinstance(value, (bytes, bytearray)):
		if len(value) != size:
			raise ValueError(f'a global of {size} bytes initialised from {len(value)} bytes')
		return bytes(value)
	return pack_scalar_n(value, size)


def diff_ranges(a, b, coarse=False):
	"""[(start, end)] of the runs of differing bytes; 256-byte blocks that are equal are skipped
	whole (a Python loop over 64K bytes per case would dominate the run). coarse: a differing
	block is returned whole (for rewriting memory, where also writing its equal bytes changes
	nothing and saves the byte loop)."""
	out, n = [], min(len(a), len(b))
	for blk in range(0, n, 256):
		e = min(blk + 256, n)
		if a[blk:e] == b[blk:e]:
			continue
		for a0, b0 in ([(0, e - blk)] if coarse else _diff_ranges(a[blk:e], b[blk:e])):
			if out and out[-1][1] == blk + a0:
				out[-1] = (out[-1][0], blk + b0)
			else:
				out.append((blk + a0, blk + b0))
	return out


def _diff_ranges(a, b):
	out, i, n = [], 0, min(len(a), len(b))
	while i < n:
		if a[i] != b[i]:
			j = i
			while j < n and a[j] != b[j]:
				j += 1
			out.append((i, j))
			i = j
		else:
			i += 1
	return out


# ---- the port side ---------------------------------------------------------------------------

class PortSide:
	def __init__(self, target, host):
		self.t = target
		types = []
		self.plan = []
		inputs = {i.name: i for i in target.inputs}
		args = {a['name']: a for a in target.args}
		for pa in target.port_args:
			kind, name = pa.split(':', 1)
			if kind == 'buf':
				types.append(ctypes.c_void_p)
			elif kind == 'name':
				# name:<conv>:<input>: a DOS name (offset) the port gets as its own (slot number).
				types.append(ctypes.c_uint16)
			else:
				typ = args[name]['type'] if kind == 'arg' else inputs[name].type
				types.append(CTYPES[typ])
			self.plan.append((kind, name))
		cret = 'u32' if target.ret.startswith('farptr:') else 'u16' if target.ret.startswith('name:') else target.ret
		self.f = host.function(target.port, types, cret)
		self.host = host
		self.port_init_active = condition(target.port_init_if, host)
		self.globals = []
		for g in target.globals:
			if not g.port:
				# DOS side only (a far pointer to a buffer: the glue is handed the buffer itself).
				if g.compare:
					raise ValueError(f'{target.name}: global {g.name} has no port counterpart but compare = true')
				continue
			addr, size = host.global_(g.port)
			want = convs.CONVS[g.conv].port_size(g.size, host) if g.conv else g.size
			if size != want:
				raise ValueError(f'{target.name}: port global {g.port} is {size} bytes, expected {want} '
				                 f'(DOS {g.name}: {g.size})')
			self.globals.append((g, addr))
		self.bufconv = {b.name: convs.CONVS[b.conv] for b in target.buffers if b.conv}
		self.stubs = stubmod.PortStubs(self, target.stubs, host) if target.stubs else None

	def run(self, v, image_bytes, dos_results=()):
		ctx = convs.Context(self.host, v)
		for g, addr in self.globals:
			data = value_bytes(v[g.init], g.size) if g.init != 'image' else image_bytes[g.name]
			if g.name in self.t.port_init and self.port_init_active:
				data = TRANSFORMS[self.t.port_init[g.name]](data, g, dos_results)
			if g.conv:
				data = convs.CONVS[g.conv].to_port(data, ctx)
			self.host.write(addr, data)
		bufs = {}
		for b in self.t.buffers:
			data = bytes(v['buf:' + b.name])
			if b.name in self.bufconv:
				data = self.bufconv[b.name].to_port(data, ctx)
				bufs[b.name] = ctypes.create_string_buffer(data, len(data))
			else:
				bufs[b.name] = ctypes.create_string_buffer(data, b.size)
		if self.stubs:
			self.stubs.case(v, bufs)
		results = []
		for _ in range(self.t.repeat):
			call = []
			for kind, name in self.plan:
				if kind == 'name':
					conv, inp = name.split(':', 1)
					call.append(convs.CONVS[conv].to_port_name(v[inp], ctx))
				else:
					call.append(ctypes.addressof(bufs[name]) if kind == 'buf' else v[name])
			r = {}
			ret = self.f(*call)
			if self.t.ret != 'void':
				if self.t.ret.startswith('farptr:'):
					r['ret'] = f'{self.t.ret[7:]}+{ret:X}h'
				elif self.t.ret.startswith('name:'):
					r['ret'] = convs.CONVS[self.t.ret[5:]].port_name(ret & 0xFFFF, ctx)
				else:
					r['ret'] = ret & ((1 << WIDTH[self.t.ret]) - 1)
			for g, addr in self.globals:
				if g.compare:
					if g.conv:
						conv = convs.CONVS[g.conv]
						r['global:' + g.name] = conv.to_dos(self.host.read(addr, conv.port_size(g.size, self.host)), ctx)
					else:
						r['global:' + g.name] = self.host.read(addr, g.size)
			for b in self.t.buffers:
				if b.compare:
					if b.name in self.bufconv:
						r['buf:' + b.name] = self.bufconv[b.name].to_dos(bufs[b.name].raw, ctx)
					else:
						r['buf:' + b.name] = bufs[b.name].raw[:b.size]
			if self.stubs:
				r.update(self.stubs.collect())
			results.append(r)
		return results


# ---- port-side input transforms -------------------------------------------------------------

def randint_preimage(data, g, dos_results):
	"""The port seed from which the port's RandInt step reaches the seed the DOS routine
	reached after its first call: (s' - 1) / 10003h mod 2^32 (10003h is odd, so invertible).
	For targets built on RandInt (Ultima5Random, PseudoRandom): they then see the same random
	word on both sides, so what they compare is their own arithmetic; RandInt's step itself is
	the RandInt target's to compare."""
	if not dos_results or 'global:' + g.name not in dos_results[0]:
		return data
	after = int.from_bytes(dos_results[0]['global:' + g.name], 'little')
	return (((after - 1) * pow(0x10003, -1, 1 << 32)) & 0xFFFFFFFF).to_bytes(4, 'little')


TRANSFORMS = {'randint_preimage': randint_preimage}


# ---- known differences -----------------------------------------------------------------------
# A known difference is accepted only where a check explains it exactly: both sides must agree
# with a written model of what each does. Anything else in the same target still fails.

def randint_step_dos(seed):
	"""RANDINT.ASM's step as its instructions compute it: 3 * seed + (low word << 16) in 32
	bits, then `inc cx` (which sets no carry) and `adc ax, 0`, which adds the carry left by
	`add ax, bx` (the bit above 32 of seed * 10003h) instead of the carry of the +1."""
	lo, hi = seed & 0xFFFF, seed >> 16
	t3 = (seed * 3) & 0xFFFFFFFF
	s = (t3 >> 16) + lo
	return (((s + (s >> 16)) & 0xFFFF) << 16) | ((t3 + 1) & 0xFFFF)


def randint_step_port(seed):
	return (seed * 0x10003 + 1) & 0xFFFFFFFF


def randint_carry(t, v, dos, port):
	seed_d = seed_p = v['seed']
	for d, p in zip(dos, port):
		seed_d, seed_p = randint_step_dos(seed_d), randint_step_port(seed_p)
		if int.from_bytes(d['global:seed'], 'little') != seed_d or d['ret'] != seed_d >> 16:
			return False
		if int.from_bytes(p['global:seed'], 'little') != seed_p or p['ret'] != seed_p >> 16:
			return False
	return len(dos) == len(port) == t.repeat


KNOWN_CHECKS = {'randint_carry': randint_carry}


# ---- probes: what the linked port implements -------------------------------------------------
# A known difference, or an input transform that compensates for one, applies only while the
# port has the difference. A probe asks the host library once which variant it holds, and the
# targets' `known_if` / `port_init_if` ('probe=value') switch on that, so fixing the port needs
# no change to the targets file.

def probe_randint_port(host):
	"""'old' if the port's RandInt computes seed * 10003h + 1, 'fixed' if it computes what
	the assembly does (randint_step_dos), 'other' if neither. Probed on seeds where the two
	differ in each way (a carry out of bit 31, and the +1 carrying out of the low word)."""
	addr, size = host.global_('randint_seed')
	f = host.function('fz_RandInt', [], 'i16')
	saved = host.read(addr, size)
	seeds = [0x00008000 * 0x10003 + 1, 0x00005555, 0xFFFF5555, 0x7FFF7FFF]
	seeds = [x & 0xFFFFFFFF for x in seeds if randint_step_dos(x & 0xFFFFFFFF) != randint_step_port(x & 0xFFFFFFFF)]
	got = []
	for x in seeds:
		host.write(addr, x.to_bytes(4, 'little'))
		f()
		got.append(int.from_bytes(host.read(addr, 4), 'little'))
	host.write(addr, saved)
	if got == [randint_step_port(x) for x in seeds]:
		return 'old'
	if got == [randint_step_dos(x) for x in seeds]:
		return 'fixed'
	return 'other'


PROBES = {'randint_port': probe_randint_port}
_probed = {}


def probe(name, host):
	if name not in _probed:
		_probed[name] = PROBES[name](host)
	return _probed[name]


def condition(spec, host):
	"""'' is always true; 'probe=value' is true when the probe gives that value."""
	if not spec:
		return True
	name, want = spec.split('=', 1)
	return probe(name, host) == want


# ---- statistics --------------------------------------------------------------------------------

def randint_steps(t, v, dos):
	"""Counts the DOS steps of each kind where the assembly and seed * 10003h + 1 part."""
	from collections import Counter
	c = Counter()
	seed = v['seed']
	for _ in dos:
		t3 = (seed * 3) & 0xFFFFFFFF
		carry32 = ((t3 >> 16) + (seed & 0xFFFF)) >> 16
		lost = (t3 & 0xFFFF) == 0xFFFF
		c['steps'] += 1
		c['carry out of bit 31 (DOS adds it)'] += bool(carry32) and not lost
		c['+1 carry out of the low word (DOS loses it)'] += lost and not carry32
		c['both'] += bool(carry32) and lost
		seed = randint_step_dos(seed)
	return c


STATS = {'randint_steps': randint_steps}
SHAPERS = {}


# ---- family modules ----------------------------------------------------------------------------
# Each family's helpers live in their own file, tools/fuzz/gen_<family>.py, which may define the
# dicts GENERATORS, SHAPERS, KNOWN_CHECKS, STATS, TRANSFORMS and PROBES; they are merged into the
# harness's here (a name defined twice is an error), so a family adds targets without editing
# this file.

def _load_family_modules():
	import importlib
	import pkgutil
	from pathlib import Path
	registries = {'GENERATORS': GENERATORS, 'SHAPERS': SHAPERS, 'KNOWN_CHECKS': KNOWN_CHECKS, 'STATS': STATS,
	              'TRANSFORMS': TRANSFORMS, 'PROBES': PROBES}
	for info in sorted(pkgutil.iter_modules([str(Path(__file__).resolve().parent)]), key=lambda i: i.name):
		if not info.name.startswith('gen_'):
			continue
		mod = importlib.import_module(f'{__package__}.{info.name}')
		for attr, reg in registries.items():
			for key, f in getattr(mod, attr, {}).items():
				if key in reg:
					raise ValueError(f'{info.name}.{attr}: {key!r} is already defined')
				reg[key] = f


_load_family_modules()


# ---- comparison and reports ------------------------------------------------------------------

def compare(dos, port):
	diffs = []
	for k, (d, p) in enumerate(zip(dos, port)):
		for key in d:
			if d[key] != p.get(key):
				diffs.append((k, key, d[key], p.get(key)))
		for key in p:
			if key not in d:                     # a stub call the port made and DOS did not
				diffs.append((k, key, None, p[key]))
	return diffs


def show_value(key, v, t):
	if isinstance(v, str):                   # a call stub's log entry, already in words
		return v
	if isinstance(v, (bytes, bytearray)):
		return v.hex(' ') if len(v) <= 16 else f'{len(v)} bytes'
	return fmt(v, t.ret if key == 'ret' else 'u16')


def describe_bytes(d, p):
	"""The first differing bytes of two buffers."""
	rs = diff_ranges(d, p)
	parts = []
	for a, b in rs[:4]:
		b = min(b, a + 8)
		parts.append(f'+{a:04X}: DOS {d[a:b].hex(" ")} / port {p[a:b].hex(" ")}')
	more = f' (+{len(rs) - 4} more ranges)' if len(rs) > 4 else ''
	return '; '.join(parts) + more


def disassemble(dos, trace, where):
	"""The original routine around the last instruction it executed, from the module's piece of
	its code segment; '>' marks that instruction, '*' the others executed in this case."""
	from iced_x86 import Decoder, Formatter, FormatterSyntax
	code_sel = dos.code_sel
	seen = {ip for cs, ip in trace if cs == code_sel}
	last = where[1] if where and where[0] == code_sel else None
	if last is None:
		inside = [ip for cs, ip in trace if cs == code_sel]
		last = inside[-1] if inside else dos.ip
	piece = dos.piece
	start, end = (piece.off, piece.off + piece.length) if piece else (dos.ip, dos.ip + 0x40)
	data = dos.loaded[dos.cs][start:end]
	dec = Decoder(16, data, ip=start)
	fm = Formatter(FormatterSyntax.MASM)
	lines = []
	for ins in dec:
		mark = '>' if ins.ip == last else '*' if ins.ip in seen else ' '
		raw = data[ins.ip - start:ins.ip - start + ins.len].hex()
		lines.append((ins.ip, f'  {mark} {dos.cs:04X}:{ins.ip:04X}  {raw:<14} {fm.format(ins)}'))
	idx = next((i for i, (ip, _) in enumerate(lines) if ip == last), 0)
	window = lines if len(lines) <= 40 else lines[max(0, idx - 15):idx + 10]
	name = dos.map.name_at(dos.cs, last)
	head = f'  disassembly of {piece.module if piece else "?"} ({dos.cs:04X}:{start:04X}-{end - 1:04X}), ' \
	       f'last executed {dos.cs:04X}:{last:04X}' + (f' ({name[0]}+{last - name[1]:X}h)' if name else '')
	return '\n'.join([head] + [l for _, l in window])


def coverage_report(dos, executed):
	"""The routine's instructions (from its entry to its module piece's end, or the next public
	name) never executed in any case: (executed, total, [unexecuted 'SSSS:OOOO instruction'])."""
	from iced_x86 import Decoder, Formatter, FormatterSyntax
	piece = dos.piece
	start, end = dos.ip, (piece.off + piece.length) if piece else dos.ip + 0x40
	for name, (s, o) in dos.map.publics.items():
		if s == dos.cs and dos.ip < o < end:
			end = o
	data = dos.loaded[dos.cs][start:end]
	fm = Formatter(FormatterSyntax.MASM)
	total, missed = 0, []
	for ins in Decoder(16, data, ip=start):
		total += 1
		if ins.ip not in executed:
			missed.append(f'{dos.cs:04X}:{ins.ip:04X} {fm.format(ins)}')
	return total - len(missed), total, missed


def run_target(t, ne, mapfile, host, budget, seed, patches=(), max_reports=3, verbose=False, out=print,
               coverage=False):
	dos = DosSide(t, ne, mapfile, patches)
	port = PortSide(t, host)
	gen = Generator(t, seed, budget)
	image = {g.name: dos.regions[sel][off:off + g.size] for g, sel, off in dos.globals}
	failures = known = 0
	label = 'DIFFERS'
	known_active = bool(t.known) and condition(t.known_if, host)
	from collections import Counter
	stats = Counter()
	t0 = time.perf_counter()
	executed = set()
	for k in range(budget):
		v = gen.case(k)
		if verbose:
			out(f'  case {k}: ' + ', '.join(f'{i.name}={fmt(v[i.name], i.type)}' for i in t.inputs))
		d, problems, where, tr = dos.run(v, trace=coverage)
		if coverage:
			executed.update(ip for cs, ip in tr if cs == dos.code_sel)
		p = port.run(v, image, d)
		diffs = compare(d, p)
		if t.stats:
			stats += STATS[t.stats](t, v, d)
		if not diffs and not problems:
			continue
		if t.faults and not diffs and problems and all(': fault: exception ' in x for x in problems):
			continue
		if known_active and t.known_check:
			kc = KNOWN_CHECKS[t.known_check]
			if getattr(kc, 'problems', False):
				# A check marked `problems = True` may also accept DOS-side problems it models
				# exactly (a fault the port cannot raise); it is given them, the buffers' selectors
				# and the host library.
				ok = kc(t, v, d, p, problems, {'bufsel': dos.bufsel, 'host': host})
			else:
				ok = bool(diffs) and not problems and kc(t, v, d, p)
			if ok:
				known += 1
				continue
		failures += 1
		if failures > max_reports:
			continue
		_, _, where, trace = dos.run(v, trace=True)
		out(f'  {label}: {t.name} case {k} (seed {seed})')
		out('    inputs: ' + ', '.join(f'{i.name}={fmt(v[i.name], i.type)}' for i in t.inputs))
		if v.get('describe'):                # what a structure generator built (gen_world.py)
			out('    structures: ' + v['describe'])
		if v.get('stubs'):
			out('    stub returns: ' + stubmod.describe(t.stubs, v['stubs']))
		regs = v['regs']
		out('    registers on entry: ' + ' '.join(f'{r}={regs[r]:04X}' for r in regs))
		for c, key, dv, pv in diffs:
			call = f'call {c + 1}: ' if t.repeat > 1 else ''
			if isinstance(dv, (bytes, bytearray)) and isinstance(pv, (bytes, bytearray)) and len(dv) > 16:
				out(f'    {call}{key}: {describe_bytes(dv, pv)}')
			else:
				out(f'    {call}{key}: DOS {show_value(key, dv, t) if dv is not None else "-"}, '
				    f'port {show_value(key, pv, t) if pv is not None else "-"}')
		for x in problems:
			out(f'    DOS side: {x}')
		out(disassemble(dos, trace, where))
	info = {'known_active': known_active, 'stats': stats, 'probes': dict(_probed)}
	if coverage:
		info['coverage'] = coverage_report(dos, executed)
	return budget, failures, known, time.perf_counter() - t0, info
