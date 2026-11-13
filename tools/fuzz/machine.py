"""A 16-bit protected-mode machine in Unicorn for running single routines of U8.EXE.

Layout (linear addresses; paging is off, so linear = physical):
- Descriptor i of the GDT (selector i*8, RPL 0, TI 0) describes a segment at linear
  i*STRIDE (128K apart). Only the pages up to a segment's limit are mapped, and the second
  64K of every stride never is, so an access that runs past a limit, or a word access at
  offset FFFFh of a 64K segment, faults instead of reaching the next segment.
- Linear 0 to STRIDE is never mapped: a data access through a null selector (base 0 in
  QEMU's descriptor cache, which does not raise #GP for it) lands there and faults.
- The GDT itself sits in the last stride (index FFh, never a selector in use).
- Code segments are mapped read and execute only: a write through a CS override or through
  a code selector loaded into a data register faults (QEMU does not check descriptor types
  on access).
- NE segment n gets selector n*8 (the harness's choice; Phar Lap's own selector values
  differ, which matters only to code that compares selector values). Only the segments a
  target declares are present; every other descriptor is not present, so loading an
  unexpected selector faults (#NP).
- STUB (selector 0xF8*8): a fixed loader. Python lays the arguments and the return address
  on the routine's stack and fills the parameter block (PARAM, selector 0xF9*8); the stub
  loads SS:SP, ES, FS, GS, FLAGS, the general registers and DS from it and enters the routine
  with a far return. A far routine returns straight to the stub; a near one through a
  trampoline at NEAR_RETURN in its own code segment. Emulation stops at the return point.

Memory faults (unmapped or protected accesses) are reported as emulated #GP with the cause.
After any fault the machine must be replaced (renew): Unicorn left in the middle of an
exception reports the next one wrongly (a second #DE came back as #DF, after which the
interrupt hook was no longer called at all).

Why a stub: Unicorn's uc_reg_write for DS, ES, SS, FS and GS in UC_MODE_16 sets the base to
selector*16 (real-mode style) even with CR0.PE set, so the descriptor tables would be ignored.
Segment registers loaded by instructions (mov sreg, lds, les, pop sreg, far call/ret) do go
through the GDT. CS written with uc_reg_write is loaded from the GDT, and uc_emu_start in
UC_MODE_16 sets EIP = begin - CS*16, so `begin` is given as CS*16 + offset; the stop address
is linear. selftest() proves all of this at start-up.
"""
import struct
import threading
import time
from unicorn import (Uc, UcError, UC_ARCH_X86, UC_MODE_16, UC_HOOK_INTR, UC_HOOK_CODE, UC_HOOK_MEM_INVALID,
                     UC_PROT_ALL, UC_PROT_READ, UC_PROT_EXEC, UC_MEM_WRITE_PROT, UC_MEM_FETCH_PROT,
                     UC_MEM_READ_UNMAPPED, UC_MEM_WRITE_UNMAPPED, UC_MEM_FETCH_UNMAPPED)
from unicorn import x86_const as X
from unicorn import UC_HOOK_INSN

GDT_ENTRIES = 256
SLOT = 0x10000                   # a segment's addressable size
STRIDE = 0x20000                 # linear distance between segments (the upper half is a guard)
PAGE = 0x1000
GDT_INDEX = 0xFF
GDT_BASE = GDT_INDEX * STRIDE
STUB_INDEX = 0xF8
STUB_SEL = STUB_INDEX * 8
PARAM_SEL = (STUB_INDEX + 1) * 8
# The parameter block: SS, SP, ES, FS, GS, DS, FLAGS, AX, BX, CX, DX, SI, DI, BP, IP, CS (words).
(P_SS, P_SP, P_ES, P_FS, P_GS, P_DS, P_FLAGS, P_AX, P_BX, P_CX, P_DX, P_SI, P_DI, P_BP, P_IP,
 P_CS) = range(0, 32, 2)
FIRST_EXTRA_INDEX = 0xC0         # selectors the harness allocates for buffers, stacks of its own
AFTER = ('cs', 'ip', 'ax', 'dx', 'si', 'di', 'bp', 'sp', 'ds', 'ss', 'flags')
RENEW_CALLS = 100_000            # see Machine.renew
NEAR_RETURN = 0xFFF0             # trampoline offset in a near routine's code segment
FLAGS_INIT = 0x0002              # IF clear, DF clear (the C calling convention's DF = 0)

# Access bytes have the accessed bit set, so loading a selector never writes the GDT.
ACC_CODE = 0x9B                  # present, DPL 0, code, readable, accessed
ACC_DATA = 0x93                  # present, DPL 0, data, writable, accessed
ACC_NOT_PRESENT = 0x13           # data, not present

REGS = {
	'ax': X.UC_X86_REG_AX, 'bx': X.UC_X86_REG_BX, 'cx': X.UC_X86_REG_CX, 'dx': X.UC_X86_REG_DX,
	'si': X.UC_X86_REG_SI, 'di': X.UC_X86_REG_DI, 'bp': X.UC_X86_REG_BP, 'sp': X.UC_X86_REG_SP,
	'cs': X.UC_X86_REG_CS, 'ds': X.UC_X86_REG_DS, 'es': X.UC_X86_REG_ES, 'ss': X.UC_X86_REG_SS,
	'fs': X.UC_X86_REG_FS, 'gs': X.UC_X86_REG_GS, 'ip': X.UC_X86_REG_IP, 'flags': X.UC_X86_REG_FLAGS,
	'eax': X.UC_X86_REG_EAX, 'ebx': X.UC_X86_REG_EBX, 'ecx': X.UC_X86_REG_ECX, 'edx': X.UC_X86_REG_EDX,
	'esi': X.UC_X86_REG_ESI, 'edi': X.UC_X86_REG_EDI, 'ebp': X.UC_X86_REG_EBP,
}
EXC_NAMES = {0: '#DE divide error', 1: '#DB', 3: '#BP', 4: '#OF', 5: '#BR bound', 6: '#UD invalid opcode',
             8: '#DF double fault', 10: '#TS', 11: '#NP segment not present', 12: '#SS stack fault',
             13: '#GP general protection'}
MEM_KINDS = {UC_MEM_READ_UNMAPPED: 'read', UC_MEM_WRITE_UNMAPPED: 'write', UC_MEM_FETCH_UNMAPPED: 'fetch',
             UC_MEM_WRITE_PROT: 'write', UC_MEM_FETCH_PROT: 'fetch'}


def descriptor(base, limit, access):
	"""A byte-granular 16-bit descriptor (286 layout; the base's top byte is the 386 one)."""
	return struct.pack('<HHBBBB', limit & 0xFFFF, base & 0xFFFF, (base >> 16) & 0xFF, access, 0,
	                   (base >> 24) & 0xFF)


class Fault(Exception):
	def __init__(self, what, cs=None, ip=None):
		super().__init__(what)
		self.what, self.cs, self.ip = what, cs, ip


class Machine:
	def __init__(self):
		self.uc = Uc(UC_ARCH_X86, UC_MODE_16)
		self.uc.mem_map(GDT_BASE, PAGE * 2, UC_PROT_ALL)
		self.gdt = bytearray(8 * GDT_ENTRIES)
		for i in range(1, GDT_ENTRIES):
			self.gdt[8 * i:8 * i + 8] = descriptor(i * STRIDE, 0, ACC_NOT_PRESENT)
		self.mapped = {}                                 # GDT index -> bytes mapped
		self.code_sels = set()
		self.limits = {}
		self.next_extra = FIRST_EXTRA_INDEX
		self.fault = None
		self.trace = None
		self.uc.hook_add(UC_HOOK_INTR, self._on_intr)
		self.uc.hook_add(UC_HOOK_MEM_INVALID, self._on_mem_invalid)
		# I/O ports: `io` is the device model of the call (an object with inp(port, size) and
		# out(port, size, value)), or None: then any in or out stops the routine with a fault
		# naming the port (I/O is not modelled unless a target declares a device).
		self.io = None
		self.uc.hook_add(UC_HOOK_INSN, self._on_in, None, 1, 0, X.UC_X86_INS_IN)
		self.uc.hook_add(UC_HOOK_INSN, self._on_out, None, 1, 0, X.UC_X86_INS_OUT)
		self.trampolines = set()
		self.watchdog, self.deadline, self.timed_out = None, None, False
		self.defines = []                                 # replayed by renew()
		self.retired = False
		self.faulted = False
		self.after = {}
		self.calls = 0
		self.define(STUB_SEL, 0x1000, code=True)
		self.uc.mem_write(GDT_BASE, bytes(self.gdt))
		self.uc.reg_write(X.UC_X86_REG_GDTR, (0, GDT_BASE, len(self.gdt) - 1, 0))
		self.uc.reg_write(X.UC_X86_REG_CR0, self.uc.reg_read(X.UC_X86_REG_CR0) | 1)
		self.uc.reg_write(X.UC_X86_REG_CS, STUB_SEL)
		self._write_stub()

	# ---- descriptors and memory -------------------------------------------------------------

	@staticmethod
	def base(sel):
		return (sel >> 3) * STRIDE

	def define(self, sel, size, code=False, data=b''):
		"""Make selector `sel` present: a segment of `size` bytes (limit size - 1, at most 64K)
		with `data` at its start."""
		if sel not in (STUB_SEL, PARAM_SEL):
			self.defines.append((sel, size, code, bytes(data)))
		idx = sel >> 3
		if not 0 < idx < GDT_ENTRIES or idx == GDT_INDEX:
			raise ValueError(f'selector {sel:#x} out of range')
		if size > SLOT:
			raise ValueError(f'selector {sel:#x}: {size:#x} bytes is over 64K')
		base = idx * STRIDE
		# Only the pages up to the limit are mapped: Unicorn (QEMU) does not check segment limits
		# on data accesses, so an access past the limit would otherwise go unnoticed. Past the
		# mapped pages it faults (unmapped); within the last page, slack_written() checks.
		pages = min(SLOT, (max(size, 1) + PAGE - 1) // PAGE * PAGE)
		have = self.mapped.get(idx, 0)
		if pages > have:
			self.uc.mem_map(base + have, pages - have, UC_PROT_ALL)
			self.mapped[idx] = pages
		self.gdt[8 * idx:8 * idx + 8] = descriptor(base, max(size, 1) - 1, ACC_CODE if code else ACC_DATA)
		self.limits[sel] = size
		self.uc.mem_write(GDT_BASE + 8 * idx, bytes(self.gdt[8 * idx:8 * idx + 8]))
		if code:
			self.code_sels.add(sel)
		self.uc.mem_protect(base, self.mapped[idx], UC_PROT_ALL)
		if data:
			self.uc.mem_write(base, bytes(data))
		if code:
			self.uc.mem_protect(base, self.mapped[idx], UC_PROT_READ | UC_PROT_EXEC)
			self.uc.ctl_remove_cache(base, base + SLOT)
		return sel

	def renew(self):
		"""A fresh machine with the same segments (their initial data, not their current
		contents). Needed after any fault (see the module comment), and every RENEW_CALLS
		calls: Unicorn 2.1.4 slows down with every uc_emu_start and crashes with an access
		violation after some 450 000 of them, with or without an instruction count, `until` or
		exits."""
		m = Machine()
		for sel, size, code, data in self.defines:
			m.define(sel, size, code=code, data=data)
		m.next_extra = self.next_extra
		self.retired = True                               # ends its watchdog, so it can be freed
		return m

	def alloc_selector(self):
		sel = self.next_extra * 8
		self.next_extra += 1
		if self.next_extra >= STUB_INDEX:
			raise ValueError('out of extra selectors')
		return sel

	def read(self, sel, off, n):
		return bytes(self.uc.mem_read(self.base(sel) + off, n))

	def write(self, sel, off, data):
		"""Writes memory. A code segment is unprotected for the write, and Unicorn's
		translations of it are dropped (it does not notice host writes to code it has
		translated, and would run the old bytes)."""
		at = self.base(sel) + off
		if sel in self.code_sels:
			base, n = self.base(sel), self.mapped[sel >> 3]
			self.uc.mem_protect(base, n, UC_PROT_ALL)
			self.uc.mem_write(at, bytes(data))
			self.uc.mem_protect(base, n, UC_PROT_READ | UC_PROT_EXEC)
			self.uc.ctl_remove_cache(at, at + len(data))
		else:
			self.uc.mem_write(at, bytes(data))

	def slack_written(self, sel):
		"""Whether anything was written between the segment's limit and the end of its last
		mapped page (the harness leaves those bytes zero)."""
		size = self.limits[sel]
		end = self.mapped[sel >> 3]
		return size < end and any(self.read(sel, size, end - size))

	def clear_slack(self, sel):
		size = self.limits[sel]
		self.write(sel, size, bytes(self.mapped[sel >> 3] - size))

	def reg(self, name):
		"""A register after the last call (read in one batch: one uc_reg_read per register cost
		more than the emulation), or now for registers outside the batch."""
		if name in self.after:
			return self.after[name]
		return self.uc.reg_read(REGS[name])

	# ---- running ------------------------------------------------------------------------------

	def _on_intr(self, uc, intno, user):
		cs, ip = uc.reg_read(X.UC_X86_REG_CS), uc.reg_read(X.UC_X86_REG_IP)
		self.fault = self.fault or Fault(f'exception {intno} ({EXC_NAMES.get(intno, "interrupt")})', cs, ip)
		uc.emu_stop()

	def _on_mem_invalid(self, uc, access, address, size, value, user):
		idx, off = divmod(address, STRIDE)
		kind = MEM_KINDS.get(access, f'access {access}')
		if idx == 0:
			why = 'through a null selector'
		elif access == UC_MEM_WRITE_PROT:
			why = f'to code segment {idx * 8:04X}h (a CS override or a code selector in a data register)'
		elif off >= SLOT:
			why = f'past offset FFFFh of selector {idx * 8:04X}h (a wrap the 286 faults on)'
		elif idx * 8 in self.limits:
			why = f'past the limit of selector {idx * 8:04X}h ({self.limits[idx * 8]:#x} bytes) at offset {off:04X}h'
		else:
			why = f'in a slot with no segment (index {idx:02X}h)'
		cs, ip = uc.reg_read(X.UC_X86_REG_CS), uc.reg_read(X.UC_X86_REG_IP)
		self.fault = self.fault or Fault(f'#GP (emulated): {size}-byte {kind} {why}', cs, ip)
		return False

	def _io_fault(self, uc, what):
		cs, ip = uc.reg_read(X.UC_X86_REG_CS), uc.reg_read(X.UC_X86_REG_IP)
		self.fault = self.fault or Fault(what, cs, ip)
		uc.emu_stop()

	def _on_in(self, uc, port, size, user):
		if self.io is None:
			self._io_fault(uc, f'in from port {port:04X}h: I/O not modelled')
			return 0
		try:
			return self.io.inp(port, size) & ((1 << (8 * size)) - 1)
		except KeyError:
			self._io_fault(uc, f'in from port {port:04X}h: not a port of the device model')
			return 0

	def _on_out(self, uc, port, size, value, user):
		if self.io is None:
			self._io_fault(uc, f'out {value:X}h to port {port:04X}h: I/O not modelled')
			return
		try:
			self.io.out(port, size, value)
		except KeyError:
			self._io_fault(uc, f'out {value:X}h to port {port:04X}h: not a port of the device model')

	def _on_code(self, uc, address, size, user):
		self.trace.append((uc.reg_read(X.UC_X86_REG_CS), uc.reg_read(X.UC_X86_REG_IP)))

	def _write_stub(self):
		"""The stub never changes (rewriting code costs Unicorn a retranslation per case): it
		takes everything from the parameter block (PARAM selector) and the stack Python has
		laid out (arguments and the return address to RETURN)."""
		w = lambda *b: bytes(b)
		code = bytearray()
		code += w(0xB8) + struct.pack('<H', PARAM_SEL) + w(0x8E, 0xD8)      # mov ax, PARAM; mov ds, ax
		code += w(0x8E, 0x16, P_SS, 0)                                      # mov ss, [ss]
		code += w(0x8B, 0x26, P_SP, 0)                                      # mov sp, [sp]
		code += w(0x8E, 0x06, P_ES, 0)                                      # mov es, [es]
		code += w(0x8E, 0x26, P_FS, 0)                                      # mov fs, [fs]
		code += w(0x8E, 0x2E, P_GS, 0)                                      # mov gs, [gs]
		code += w(0xFF, 0x36, P_FLAGS, 0, 0x9D)                             # push [flags]; popf
		code += w(0xFF, 0x36, P_CS, 0, 0xFF, 0x36, P_IP, 0)                 # push [cs]; push [ip]
		code += w(0xFF, 0x36, P_DS, 0)                                      # push [ds]
		for modrm, off in ((0x1E, P_BX), (0x0E, P_CX), (0x16, P_DX), (0x36, P_SI), (0x3E, P_DI),
		                   (0x2E, P_BP), (0x06, P_AX)):
			code += w(0x8B, modrm, off, 0)                                  # mov reg, [reg]
		code += w(0x1F, 0xCB)                                               # pop ds; retf (to cs:ip)
		self.stub_return = len(code)
		code += w(0xF4)                                                     # the routine returns here
		self.define(PARAM_SEL, 0x40)
		self.write(STUB_SEL, 0, code)

	def _watch(self):
		"""A routine that never returns is stopped by this thread after `seconds`. (Unicorn's own
		limits cost too much per call: an instruction count slows every call severalfold; a
		timeout starts a thread per call.)"""
		while not self.retired:
			time.sleep(0.25)
			deadline = self.deadline
			if deadline and time.monotonic() > deadline:
				self.timed_out = True
				self.uc.emu_stop()

	def call(self, cs, ip, *, far=True, ss, sp, ds, es, args=b'', regs=None, flags=FLAGS_INIT,
	         fs=0, gs=0, seconds=5.0, trace=False):
		"""Calls cs:ip with SS:SP, DS, ES set, `args` (bytes, already in stack order: the first
		argument at the lowest address) pushed, and the general registers in `regs` set.
		Returns when the routine returns to the stub; raises Fault on an exception or when it
		does not return within `seconds`. After a Fault the machine is spent: renew() it."""
		if self.faulted:
			raise RuntimeError('Machine.call after a fault: renew() the machine first')
		self.calls += 1
		if self.watchdog is None:
			self.watchdog = threading.Thread(target=self._watch, daemon=True)
			self.watchdog.start()
		if len(args) % 2:
			args += b'\0'
		if far:
			frame = struct.pack('<HH', self.stub_return, STUB_SEL) + args
		else:
			if cs not in self.trampolines:
				self.write(cs, NEAR_RETURN, b'\xEA' + struct.pack('<HH', self.stub_return, STUB_SEL))
				self.trampolines.add(cs)
			frame = struct.pack('<H', NEAR_RETURN) + args
		sp_call = (sp - len(frame)) & 0xFFFF
		self.write(ss, sp_call, frame)
		regs = regs or {}
		self.write(PARAM_SEL, 0, struct.pack('<16H', ss, sp_call, es, fs, gs, ds, flags,
		                                      *(regs.get(r, 0) & 0xFFFF for r in ('ax', 'bx', 'cx', 'dx', 'si', 'di', 'bp')),
		                                      ip, cs))
		self.fault = None
		self.after = {}
		hook = None
		if trace:
			self.trace = []
			hook = self.uc.hook_add(UC_HOOK_CODE, self._on_code)
			self.uc.ctl_flush_tb()      # code translated before the hook was added would not call it
		try:
			if self.uc.reg_read(X.UC_X86_REG_CS) != STUB_SEL:
				self.uc.reg_write(X.UC_X86_REG_CS, STUB_SEL)
			self.timed_out = False
			self.deadline = time.monotonic() + seconds
			self.uc.emu_start(STUB_SEL * 16, self.base(STUB_SEL) + self.stub_return)
		except UcError as e:
			self.fault = self.fault or Fault(f'unicorn: {e}', self.uc.reg_read(X.UC_X86_REG_CS),
			                                 self.uc.reg_read(X.UC_X86_REG_IP))
		finally:
			self.deadline = None
			self.after = dict(zip(AFTER, self.uc.reg_read_batch([REGS[r] for r in AFTER])))
			if hook is not None:
				self.uc.hook_del(hook)
				self.uc.ctl_flush_tb()
		if self.fault is None and (self.reg('cs') != STUB_SEL or self.reg('ip') != self.stub_return):
			why = f'did not return within {seconds} s' if self.timed_out else 'stopped before returning'
			self.fault = Fault(why, self.reg('cs'), self.reg('ip'))
		if self.fault:
			self.faulted = True
			raise self.fault


# ---- self-test ---------------------------------------------------------------------------------

def _probe(code, *, expect=None, fault=None, ds_code=False, seconds=5.0):
	"""Runs `code` (ending in retf) on a fresh machine with DS, ES, SS on three data segments
	marked 1111h, 2222h, 3333h at offset 0, and a 64K data segment as FS. Returns the machine
	or checks the fault text."""
	m = Machine()
	a, b, c, big, cseg = (m.alloc_selector() for _ in range(5))
	for sel, mark in ((a, 0x1111), (b, 0x2222), (c, 0x3333)):
		m.define(sel, 0x100, data=struct.pack('<H', mark))
	m.define(big, SLOT)
	m.define(cseg, 0x40, code=True, data=bytes(code))
	try:
		m.call(cseg, 0, ss=c, sp=0x100, ds=cseg if ds_code else a, es=b, fs=big, seconds=seconds)
	except Fault as f:
		if fault is None or fault not in f.what:
			raise RuntimeError(f'protected-mode self-test: {bytes(code).hex()} gave {f.what!r}, expected '
			                   f'{fault or "no fault"!r}')
		return m, f
	if fault is not None:
		raise RuntimeError(f'protected-mode self-test: {bytes(code).hex()} ran without the fault {fault!r}')
	if expect:
		got = tuple(m.reg(r) for r in expect)
		if got != tuple(expect.values()):
			raise RuntimeError(f'protected-mode self-test: {bytes(code).hex()} read {got}, expected '
			                   f'{tuple(expect.values())}')
	return m, None


def selftest():
	"""Proves, at every start, what the harness relies on (see the module comment)."""
	# Descriptors are in effect for DS, ES, SS and CS: mov ax,[0]; mov bx,es:[0]; mov cx,ss:[0];
	# mov dx,cs; retf. (A real-mode style base, selector*16, would read unmapped memory.)
	m, _ = _probe([0xA1, 0, 0, 0x26, 0x8B, 0x1E, 0, 0, 0x36, 0x8B, 0x0E, 0, 0, 0x8C, 0xCA, 0xCB],
	              expect={'ax': 0x1111, 'bx': 0x2222, 'cx': 0x3333})
	# A not-present selector: mov ax,8; mov ds,ax.
	_probe([0xB8, 0x08, 0x00, 0x8E, 0xD8, 0xCB], fault='exception 11')
	# The null selector: mov ax,0; mov es,ax; then mov ax,es:[4] / mov es:[4],ax.
	_probe([0xB8, 0, 0, 0x8E, 0xC0, 0x26, 0xA1, 4, 0, 0xCB], fault='read through a null selector')
	_probe([0xB8, 0, 0, 0x8E, 0xC0, 0x26, 0xA3, 4, 0, 0xCB], fault='write through a null selector')
	# Writes to code: mov cs:[20h],ax; and with the code selector in DS, mov [20h],ax.
	_probe([0x2E, 0xA3, 0x20, 0, 0xCB], fault='write to code segment')
	_probe([0xA3, 0x20, 0, 0xCB], fault='write to code segment', ds_code=True)
	# A word at offset FFFFh of a 64K segment: mov ax,fs:[0FFFFh].
	_probe([0x64, 0xA1, 0xFF, 0xFF, 0xCB], fault='past offset FFFFh')
	# Past a limit, beyond the last mapped page: mov ax,[1000h] on a 100h-byte segment.
	_probe([0xA1, 0x00, 0x10, 0xCB], fault='past the limit')
	# Two divide errors in a row (xor bx,bx; div bx), each on its machine (renew after a fault).
	m, f = _probe([0x33, 0xDB, 0xF7, 0xF3, 0xCB], fault='exception 0 ')
	m2 = m.renew()
	cs = next(s for s in m2.code_sels if s != STUB_SEL)
	sel = sorted(s for s in m2.limits if s not in (STUB_SEL, PARAM_SEL))
	try:
		m2.call(cs, 0, ss=sel[2], sp=0x100, ds=sel[0], es=sel[1])
	except Fault as f2:
		if 'exception 0 ' not in f2.what:
			raise RuntimeError(f'protected-mode self-test: second divide error after renew gave {f2.what!r}')
	else:
		raise RuntimeError('protected-mode self-test: second divide error not raised')
	# I/O: without a device an out faults (mov dx,3C8h; out dx,al); with one, in reads it
	# (mov dx,3C9h; in al,dx).
	_probe([0xBA, 0xC8, 0x03, 0xEE, 0xCB], fault='I/O not modelled')

	class _Dev:
		def inp(self, port, size):
			return 0x5A if port == 0x3C9 else 0

		def out(self, port, size, value):
			pass
	m = Machine()
	a, cseg = m.alloc_selector(), m.alloc_selector()
	m.define(a, 0x100)
	m.define(cseg, 0x40, code=True, data=bytes([0xBA, 0xC9, 0x03, 0xEC, 0xCB]))
	m.io = _Dev()
	m.call(cseg, 0, ss=a, sp=0x100, ds=a, es=a)
	if m.reg('ax') & 0xFF != 0x5A:
		raise RuntimeError(f'protected-mode self-test: in al,dx read {m.reg("ax") & 0xFF:02X}h, expected 5Ah')
	# A routine that never returns is stopped: jmp $.
	_probe([0xEB, 0xFE], fault='did not return', seconds=0.3)
	return True
