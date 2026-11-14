#!/usr/bin/env python3
"""List every replay hook site in source/ (ultima8-portable/docs/EQUIVALENCE.md, section 3).

    python tools/dos/hooksites.py           one line per site: hook, file, function, line, kind
    python tools/dos/hooksites.py --check   also compare the hook names used with the names
                                            source/U8/RPHOOK.H defines; exit 1 on a mismatch

A site is one of:
  token    a hook macro (RP_...) in code both builds compile; RPHOOK.H must define it in both
           its REPLAY and its retail branch;
  block    an `#ifdef REPLAY` (or `#if defined(REPLAY)`, `#ifndef REPLAY`, `#if !defined(REPLAY)`)
           block with an `#else`, named by the hook macro its REPLAY branch uses (TASM: `IFDEF
           REPLAY` / `IFNDEF REPLAY`, named by the `; RP_...` comment on that line);
  library  a call of a library function RPHOOK.H redefines under REPLAY (kbhit, getch, ...);
  include  (TASM) an `INCLUDE RP....INC ; RP_...` line standing where a blank line was: the
           file is one IFDEF REPLAY block, so it assembles nothing for retail; under REPLAY it
           renames routines of the module so that a replay-only module's take their names.

Files marked `replay: only`, and headers that only they include, define the hooks: no sites.

Stdlib only.
"""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'source'
HEADER = SOURCE / 'U8' / 'RPHOOK.H'

# The preprocessor lines that open a REPLAY block: (pattern, whether the first branch is REPLAY's).
REPLAY_OPEN = (
	(re.compile(r'^ifdef\s+REPLAY$'), True),
	(re.compile(r'^if\s+defined\s*\(?\s*REPLAY\s*\)?$'), True),
	(re.compile(r'^ifndef\s+REPLAY$'), False),
	(re.compile(r'^if\s+!\s*defined\s*\(?\s*REPLAY\s*\)?$'), False),
)


def replay_open(key, rest):
	# None if the directive opens no REPLAY block, else whether its first branch is REPLAY's.
	return next((first for pat, first in REPLAY_OPEN if pat.match(f'{key} {rest}')), None)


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
	"""RPHOOK.H's definitions: {name: the branches ('replay', 'retail') that define it}."""
	text = strip(HEADER.read_text(errors='replace'))
	names, stack = {}, []
	for line in text.split('\n'):
		d = re.match(r'\s*#\s*(\w+)\s*(.*?)\s*$', line)
		if not d:
			continue
		key, rest = d.group(1), d.group(2)
		if key in ('if', 'ifdef', 'ifndef'):
			first = replay_open(key, rest)
			stack.append(None if first is None else ('replay' if first else 'retail'))
		elif key == 'else' and stack and stack[-1]:
			stack[-1] = 'retail' if stack[-1] == 'replay' else 'replay'
		elif key == 'endif' and stack:
			stack.pop()
		elif key == 'define':
			name = re.match(r'\w+', rest).group(0)
			if name == 'RPHOOK_H':
				continue
			branch = next((b for b in reversed(stack) if b), None)
			names.setdefault(name, set()).update((branch,) if branch else ('replay', 'retail'))
	return names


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
				first = replay_open(key, rest)
				replay = first is not None
				# [is a REPLAY block, start line, current branch, hooks in its REPLAY branch, had #else]
				stack.append([replay, no, ('replay' if first else 'retail') if replay else 'other', set(), False])
				if replay:
					sites.append(['?', no, func, 'block'])
			elif key == 'elif' and stack and stack[-1][0]:
				problems.append(f'{rel}:{no}: #elif in a REPLAY block')
			elif key == 'else' and stack:
				if stack[-1][0]:
					stack[-1][2] = 'retail' if stack[-1][2] == 'replay' else 'replay'
					stack[-1][4] = True
			elif key == 'endif' and stack:
				top = stack.pop()
				if top[0]:
					if not top[4]:
						problems.append(f'{rel}:{top[1]}: REPLAY block without #else (the retail lines)')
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
		m = re.match(r'^\s*IFN?DEF\s+REPLAY\b\s*(?:;\s*(RP_\w+))?', line, re.I)
		if m:
			if not m.group(1):
				problems.append(f'{rel}:{no}: IF(N)DEF REPLAY with no ; RP_ name')
			sites.append([m.group(1) or '?', rel, proc, no, 'block', ''])
			start = len(sites) - 1
		if re.match(r'^\s*ENDIF\b', line, re.I) and start is not None:
			sites[start][5] = f'{sites[start][3]}-{no}'
			start = None
		if re.match(r'^\w+\s+ENDP\b', line, re.I):
			proc = '-'
		m = re.match(r'^\s*INCLUDE\s+(\S+)\s*(?:;\s*(RP_\w+))?', line, re.I)
		if m and m.group(1).upper().startswith('RP'):
			if not m.group(2):
				problems.append(f'{rel}:{no}: INCLUDE {m.group(1)} with no ; RP_ name')
			inc = path.parent / m.group(1)
			if not inc.is_file():
				problems.append(f'{rel}:{no}: {m.group(1)} is missing')
			else:
				body = inc.read_text(errors='replace')
				# Everything in it under one IFDEF REPLAY: nothing for the retail build.
				code = [x for x in body.split('\n') if x.strip() and not x.strip().startswith(';')]
				if not code or not re.match(r'^\s*IFDEF\s+REPLAY\b', code[0], re.I) or \
						not re.match(r'^\s*ENDIF\b', code[-1], re.I):
					problems.append(f'{rel}:{no}: {m.group(1)} is not one IFDEF REPLAY ... ENDIF block')
			sites.append([m.group(2) or '?', rel, proc, no, 'include', m.group(1).upper()])
	return [tuple(x) for x in sites], problems


def replay_only_files():
	"""The files marked `replay: only`, and the headers only they include (REPLAY.H)."""
	files = [p for p in sorted(SOURCE.rglob('*')) if p.is_file() and p.suffix.upper() in ('.C', '.CPP', '.H', '.ASM')]
	only, includers = set(), {}
	for path in files:
		text = path.read_text(errors='replace')
		marked = bool(re.search(r'^\s*(?://|;)\s*replay:\s*only\b', text, re.M))
		if marked:
			only.add(path)
		for inc in re.findall(r'^\s*#\s*include\s*"([^"]+)"', text, re.M):
			includers.setdefault(re.split(r'[\\/]', inc)[-1].upper(), set()).add(marked)
	return only | {p for p in files if p.suffix.upper() == '.H' and includers.get(p.name.upper()) == {True}}


def scan():
	names = header_names()
	library = {n for n in names if not n.startswith('RP_')}
	sites, problems = [], []
	only = replay_only_files()
	for path in sorted(SOURCE.rglob('*')):
		if not path.is_file() or path == HEADER:
			continue
		ext = path.suffix.upper()
		if ext not in ('.C', '.CPP', '.H', '.ASM'):
			continue
		text = path.read_text(errors='replace').replace('\r\n', '\n')
		# The replay-only modules (and headers only they include) define the hooks; no sites.
		if path in only:
			continue
		if ext == '.ASM':
			s, p = asm_sites(path, text)
		else:
			s, p = c_sites(path, text, library)
		sites += s
		problems += p
	return sites, problems, names


def main():
	ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
	ap.add_argument('--check', action='store_true',
	                help='compare the hook names used with those RPHOOK.H defines; exit 1 on a mismatch')
	args = ap.parse_args()
	sites, problems, names = scan()
	for hook, rel, func, line, kind, span in sorted(sites, key=lambda x: (x[0], x[1], x[3])):
		print(f'{hook:22} {rel:24} {func:40} {line:5} {kind}{" " + span if span else ""}')
	print(f'{len(sites)} sites')
	if not args.check:
		return 0
	used = {x[0] for x in sites}
	defined = set(names)
	bad = 0
	for name in sorted(defined - used):
		print(f'defined but never used: {name}')
		bad = 1
	for name in sorted({x[0] for x in sites if x[4] == 'token'} & defined):
		missing = {'replay', 'retail'} - names[name]
		if missing:
			print(f'token hook {name} is not defined in the {" or ".join(sorted(missing))} branch of RPHOOK.H')
			bad = 1
	for name in sorted(defined):
		if names[name] == {'retail'}:
			print(f'{name} is defined for retail only')
			bad = 1
		elif not name.startswith('RP_') and names[name] != {'replay'}:
			print(f'library hook {name} must be defined under REPLAY only')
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
