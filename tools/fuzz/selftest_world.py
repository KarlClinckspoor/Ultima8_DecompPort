"""The world family's self-test checks (run by selftest.py): call stubs, big segments, and a
patched instruction per module that must make its target fail.

Each u8fuzz check: (what, u8fuzz arguments, expected exit status, texts the output must
contain, texts it must not), run through selftest.check with 300 cases, seed 5.
"""
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent

WORLD_CHECKS = [
	('world: unpatched, routines that call out included (stubs)',
	 ['--only', 'Collision,AreaInArea,AreaFindNext,MotionCheck,DLDraw,DLSort,DLRemoveHead,CN_getSize,CN_shiftUpAsm'],
	 0, ['0 failing'], ['DIFFERS']),
	# Call stubs: a different argument, a skipped call, a call made twice; each must fail with
	# the call named.
	('stubs: findNext calls meetsSearchCriteria with another pointer (`push [bp+6]` made `push [bp+2]`)',
	 ['--only', 'AreaFindNext', '--patch', '0019:008F=02'], 1,
	 ['DIFFERS: AreaFindNext', ': DOS ItemFinder::meetsSearchCriteria(this=', '(unknown)), port ItemFinder::meetsSearchCriteria(this=finder+0h)'],
	 []),
	('stubs: findNext skips the call of gotoNextList (the far call made nops)',
	 ['--only', 'AreaFindNext', '--patch', '0019:006C=9090909090'], 1,
	 ['DIFFERS: AreaFindNext', 'stub calls: DOS', 'port AreaItemFinder::gotoNextList(this=finder+0h)'], []),
	('stubs: findNext calls gotoNextList twice (`add sp, 4; mov es, si` made a second far call)',
	 ['--only', 'AreaFindNext', '--patch', '0019:0071=9A4B09C000'], 1,
	 ['DIFFERS: AreaFindNext', 'DOS AreaItemFinder::gotoNextList(this=finder+0h), port'], []),
	('stubs: DisplayList::draw skips the call of draw(n) (the far call made nops)',
	 ['--only', 'DLDraw', '--patch', '0056:0177=9090909090'], 1,
	 ['DIFFERS: DLDraw', 'port DisplayList::draw(n)(n=node '], []),
	('stubs: draw calls trace with level 51 (`push 32h` made `push 33h`)',
	 ['--only', 'DLDraw', '--patch', '0056:022F=33'], 1, ['DIFFERS: DLDraw', 'DOS trace(level=0033h'], []),
	('stubs: draw passes trace another string (deref: the bytes behind the pointer differ)',
	 ['--only', 'DLDraw', '--patch', '0056:022C=09'], 1, ['DIFFERS: DLDraw', 'DOS trace(level=0032h, msg=6c'], []),
	# One patched instruction per module.
	('COLLIDE: `jg` after the skip made `jge` (a run starting at the column misses)',
	 ['--only', 'Collision', '--patch', '0041:014F=7D'], 1, ['DIFFERS: Collision'], []),
	('MOTCHECK: `or blocked, 1` made `or blocked, 2`',
	 ['--only', 'MotionCheck', '--patch', '000F:0376=02'], 1, ['DIFFERS: MotionCheck', 'buf:tracker'], []),
	('DLASM: remove_head sets the tail to the removed node (`mov es:[bx+2], ax` made `..., si`)',
	 ['--only', 'DLRemoveHead', '--patch', '0056:0020=77'], 1, ['DIFFERS: DLRemoveHead', 'buf:dl_queue'], []),
	('CACHENOD: getSize reads the field 4 bytes on (`[ebx+4]` made `[ebx+8]`)',
	 ['--only', 'CN_getSize', '--patch', '0022:03B8=08'], 1, ['DIFFERS: CN_getSize'], []),
	('CACHENOD: getSize takes a 16-bit offset (`mov ebx, es:[si]` made `mov bx, es:[si]`): nodes past 64K differ',
	 ['--only', 'CN_getSize', '--patch', '0022:03AA=268B1C90'], 1, ['DIFFERS: CN_getSize'], []),
]


def stub_encoding_check():
	"""The hand-encoded stub body disassembles to the instructions stubs.stub_body says."""
	sys.path.insert(0, str(HERE.parent))
	from fuzz import stubs
	from iced_x86 import Decoder, Formatter, FormatterSyntax
	spec = stubs.StubSpec.load({'symbol': 'x', 'port': 'x', 'args': [{'name': 'p', 'type': 'ptr'}, {'name': 'n', 'type': 'u16'},
	                                                                  {'name': 'd', 'type': 'deref:4'}],
	                            'returns': {'type': 'i16'}, 'effects': [{'arg': 0, 'offset': 6, 'size': 2}], 'rows': 8})
	body = stubs.stub_body(spec, 3, 0x7C8, 0x2000)
	fm = Formatter(FormatterSyntax.MASM)
	text = [fm.format(i) for i in Decoder(16, body)]
	want = ['push bp', 'mov bp,sp', 'push ds', 'mov ax,7C8h', 'mov ds,ax', 'mov es,ax', 'cld', 'mov bx,ds:[0]',
	        'cmp bx,30h', 'mov di,bx', 'shl di,7', 'add di,100h', 'mov word ptr [di],3', 'mov ax,[bp+6]',
	        'mov [di+2],ax', 'mov ax,[bp+0Ch]', 'mov [di+8],ax', 'mov ax,[bp+0Eh]', 'mov [di+0Ah],ax', 'lds si,[bp+0Ch]', 'add di,40h', 'mov cx,4',
	        'rep movsb', 'inc word ptr ds:[0]', 'mov si,ds:[8]', 'inc word ptr ds:[8]', 'cmp si,8', 'imul si,6',
	        'add si,2000h', 'les di,[bp+6]', 'mov ax,[si+4]', 'mov es:[di+6],ax', 'mov ax,[si]', 'mov dx,[si+2]',
	        'xor ax,ax', 'xor dx,dx', 'pop bp', 'retf']
	missing, at = [], 0
	for w in want:
		try:
			at = text.index(w, at) + 1
		except ValueError:
			missing.append(w)
	good = not missing and text[-1] == 'retf'
	print(f'{"ok  " if good else "FAIL"} stubs: the stub body encodes the intended instructions'
	      + (f' (missing or out of order: {missing})' if missing else ''))
	if not good:
		print('\n'.join('     ' + t for t in text))
	return good


def big_segment_check():
	"""A segment over 64K (machine.define_big): 32-bit offsets past 64K read what is there,
	and an access past the limit faults."""
	sys.path.insert(0, str(HERE.parent))
	from fuzz.machine import Machine, Fault, STRIDE
	ok = True
	for off, fault in ((0x1FFFC, None), (0x2FFFE, None), (0x30000, 'past the limit')):
		m = Machine()
		big = m.alloc_selector(4)
		m.define_big(big, 0x30000)
		c, s = m.alloc_selector(), m.alloc_selector()
		m.define(s, 0x100)
		if off + 2 <= 0x30000:
			m.write(big, off, struct.pack('<H', 0xBEEF))
		# mov ebx, off; mov ax, [ebx] (with DS = the big segment); retf
		code = b'\x66\xBB' + struct.pack('<I', off) + b'\x67\x8B\x03' + b'\xCB'
		m.define(c, 0x40, code=True, data=code)
		try:
			m.call(c, 0, ss=s, sp=0x100, ds=big, es=0)
			got = m.reg('ax')
			good = fault is None and got == 0xBEEF
			what = f'read {got:04X}h'
		except Fault as f:
			good = fault is not None and fault in f.what
			what = f.what
		print(f'{"ok  " if good else "FAIL"} big segment: 32-bit offset {off:X}h: {what}')
		ok &= good
	return ok


def run(check, verbose):
	ok = stub_encoding_check()
	ok &= big_segment_check()
	for what, args, want, texts, absent in WORLD_CHECKS:
		ok &= check(what, args, want, texts, absent, verbose)
	return ok
