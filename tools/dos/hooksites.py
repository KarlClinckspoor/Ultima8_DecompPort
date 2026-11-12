#!/usr/bin/env python3
"""List every replay hook site in source/ (ultima8-portable/docs/EQUIVALENCE.md, section 3).

    python tools/dos/hooksites.py           one line per site: hook, file, function, line, kind
    python tools/dos/hooksites.py --check   also compare the hook names used with the names
                                            source/U8/RPHOOK.H defines; exit 1 on a mismatch

A site is one of:
  token    a hook macro (RP_...) in code both builds compile;
  block    an `#ifdef REPLAY` / `#else` / `#endif` block (TASM: `IFDEF REPLAY`), named by the
           hook macro its REPLAY branch uses (TASM: the name in the comment on the IFDEF line);
  library  a call of a library function RPHOOK.H redefines under REPLAY (kbhit, getch, ...).

Stdlib only.
"""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'source'
HEADER = SOURCE / 'U8' / 'RPHOOK.H'

# Library hooks of the contract (3.2) that have no call anywhere in source/: RPHOOK.H defines
# them as the contract says, and --check accepts that they are never used.
NO_SITE = {
	'delay': 'no delay() call in source/ (P5 has no DOS site)',
	'randomize': 'no randomize() call in source/',
}


def strip(text):
	"""Comments and string/char literals blanked out, line structure kept."""
	out = []
	i, n = 0, len(text)
	while i < n:
		c = text[i]
		if text.startswith('//', i):
			j = text.find('\n', i)
			j = n if j < 0 else j
			out.append(' ' * (j - i))
			i = j
		elif text.startswith('/*', i):
			j = text.find('*/', i + 2)
			j = n if j < 0 else j + 2
			out.append(re.sub(r'[^\n]', ' ', text[i:j]))
			i = j
		elif c in '"\'':
			j = i + 1
			while j < n and text[j] != c and text[j] != '\n':
				j += 2 if text[j] == '\\' else 1
			j = min(j + 1, n)
			out.append(c + ' ' * (j - i - 2) + c if j - i >= 2 else text[i:j])
			i = j
		else:
			out.append(c)
			i += 1
	return ''.join(out)


def header_names():
	"""(hook macro names, library names) that RPHOOK.H defines."""
	text = strip(HEADER.read_text(errors='replace'))
	macros, library = set(), set()
	for m in re.finditer(r'^\s*#\s*define\s+(\w+)', text, re.M):
		name = m.group(1)
		if name == 'RPHOOK_H':
			continue
		(macros if name.startswith('RP_') else library).add(name)
	return macros, library


FUNC_HEAD = re.compile(r'^(?:[\w\*&<>,]+[\s\*&]+)*?((?:\w+::)*~?\w+)\s*\(')


def c_sites(path, text, library):
	"""Sites in one C/C++ file, as (hook, line, function, kind) tuples, and problems found."""
	rel = path.relative_to(SOURCE).as_posix()
	clean = strip(text).split('\n')
	raw = text.split('\n')
	sites, problems = [], []
	func, pending = '-', None
	depth = 0
	stack = []			# for #if nesting: (is_replay_block, start line, branch)
	includes_hook = None
	last_system_include = 0
	for no, line in enumerate(clean, 1):
		s = line.strip()
		# Preprocessor: track the REPLAY blocks.
		if s.startswith('#'):
			d = re.match(r'#\s*(\w+)\s*(.*)', s)
			key, rest = (d.group(1), d.group(2).strip()) if d else ('', '')
			if key == 'include':
				rest = raw[no - 1].strip().split('include', 1)[1]
				if '<' in rest:
					last_system_include = no
				elif 'RPHOOK.H' in rest.upper():
					includes_hook = no
			if key in ('if', 'ifdef', 'ifndef'):
				replay = key == 'ifdef' and rest == 'REPLAY'
				stack.append([replay, no, 'replay' if replay else 'other', set()])
				if replay:
					sites.append(['?', no, func, 'block'])
			elif key == 'else' and stack:
				if stack[-1][0]:
					stack[-1][2] = 'retail'
			elif key == 'endif' and stack:
				top = stack.pop()
				if top[0]:
					block = [x for x in sites if x[1] == top[1] and x[3] == 'block'][0]
					names = sorted(top[3])
					if not names:
						problems.append(f'{rel}:{top[1]}: #ifdef REPLAY block uses no RP_ hook')
						block[0] = '?'
					else:
						block[0] = names[0]
						for extra in names[1:]:
							sites.append([extra, top[1], block[2], 'block', f'{top[1]}-{no}'])
					block.append(f'{top[1]}-{no}')
			continue
		in_replay = any(b[0] and b[2] == 'replay' for b in stack)
		# Functions: a header at column 0 whose body opens with `{` at column 0.
		if depth == 0:
			m = FUNC_HEAD.match(line)
			if m and not s.endswith(';'):
				pending = m.group(1)
			if line.startswith('{'):
				func = pending or '-'
		depth += line.count('{') - line.count('}')
		if depth <= 0:
			depth = 0
			if line.startswith('}'):
				func, pending = '-', None
		for m in re.finditer(r'\bRP_\w+', line):
			name = m.group(0)
			if in_replay:
				for b in stack:
					if b[0] and b[2] == 'replay':
						b[3].add(name)
				continue
			sites.append([name, no, func, 'token'])
		for m in re.finditer(r'(?<![\w.>:])(' + '|'.join(sorted(library)) + r')\s*\(', line):
			sites.append([m.group(1), no, func, 'library'])
			if not includes_hook:
				problems.append(f'{rel}:{no}: {m.group(1)}() but RPHOOK.H is not included before it')
	if includes_hook and last_system_include > includes_hook:
		problems.append(f'{rel}:{includes_hook}: RPHOOK.H is included before a Borland header (line {last_system_include})')
	return [(x[0], rel, x[2], x[1], x[3], x[4] if len(x) > 4 else '') for x in sites], problems


def asm_sites(path, text):
	rel = path.relative_to(SOURCE).as_posix()
	sites, problems = [], []
	proc = '-'
	start = None
	for no, line in enumerate(text.split('\n'), 1):
		m = re.match(r'^(\w+)\s+PROC\b', line, re.I)
		if m:
			proc = m.group(1)
		if re.match(r'^\w+\s+ENDP\b', line, re.I):
			pass
		m = re.match(r'^\s*IFDEF\s+REPLAY\b\s*(?:;\s*(RP_\w+))?', line, re.I)
		if m:
			if not m.group(1):
				problems.append(f'{rel}:{no}: IFDEF REPLAY with no ; RP_ name')
			sites.append([m.group(1) or '?', rel, proc, no, 'block', ''])
			start = len(sites) - 1
		if re.match(r'^\s*ENDIF\b', line, re.I) and start is not None:
			sites[start][5] = f'{sites[start][3]}-{no}'
			start = None
		if re.match(r'^\w+\s+ENDP\b', line, re.I):
			proc = '-'
	return [tuple(x) for x in sites], problems


def scan():
	macros, library = header_names()
	sites, problems = [], []
	for path in sorted(SOURCE.rglob('*')):
		if not path.is_file() or path == HEADER:
			continue
		ext = path.suffix.upper()
		if ext not in ('.C', '.CPP', '.H', '.ASM'):
			continue
		text = path.read_text(errors='replace').replace('\r\n', '\n')
		# The replay-only modules define the hooks; they are no sites.
		if re.search(r'^\s*(?://|;)\s*replay:\s*only\b', text, re.M):
			continue
		if ext == '.ASM':
			s, p = asm_sites(path, text)
		else:
			s, p = c_sites(path, text, library)
		sites += s
		problems += p
	return sites, problems, macros, library


def main():
	ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
	ap.add_argument('--check', action='store_true',
	                help='compare the hook names used with those RPHOOK.H defines; exit 1 on a mismatch')
	args = ap.parse_args()
	sites, problems, macros, library = scan()
	for hook, rel, func, line, kind, span in sorted(sites, key=lambda x: (x[0], x[1], x[3])):
		print(f'{hook:22} {rel:24} {func:40} {line:5} {kind}{" " + span if span else ""}')
	print(f'{len(sites)} sites')
	if not args.check:
		return 0
	used = {x[0] for x in sites}
	defined = macros | library
	bad = 0
	for name in sorted(defined - used):
		if name in NO_SITE:
			print(f'note: {name} is defined and has no site: {NO_SITE[name]}')
		else:
			print(f'defined but never used: {name}')
			bad = 1
	for name in sorted(used - defined):
		print(f'used but not defined: {name}')
		bad = 1
	for p in problems:
		print(f'problem: {p}')
		bad = 1
	print('CHECK FAIL' if bad else 'CHECK PASS')
	return bad


if __name__ == '__main__':
	sys.exit(main())
