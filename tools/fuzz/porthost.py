"""The port side: builds tools/fuzz/host (CMake) and loads it with ctypes.

The host is a shared library rather than a program on a pipe: the fuzzer hands the port
routine the very buffers it compares (ctypes arrays, no serialisation), reads and writes the
port's globals in place through fz_global, and a call costs about a microsecond, which matters
at hundreds of thousands of cases. The cost is that a crash in port code ends the fuzzer
itself; the last case is printed before every call with -v, which finds it.
"""
import ctypes
import os
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
HOST_SRC = HERE / 'host'
LIBNAME = 'u8fuzzhost.dll' if os.name == 'nt' else 'u8fuzzhost.so'
PROTOCOL = 1

CTYPES = {'i8': ctypes.c_int8, 'u8': ctypes.c_uint8, 'i16': ctypes.c_int16, 'u16': ctypes.c_uint16,
          'i32': ctypes.c_int32, 'u32': ctypes.c_uint32, 'void': None}


def default_build_dir():
	"""U8FUZZ_BUILD, else build-w9/<checkout name> beside the checkout (outside the tree)."""
	if os.environ.get('U8FUZZ_BUILD'):
		return Path(os.environ['U8FUZZ_BUILD'])
	return REPO.parent / 'build-w9' / REPO.name


def toolchain_env():
	env = dict(os.environ)
	extra = os.environ.get('U8FUZZ_TOOLCHAIN')
	if not extra and os.name == 'nt' and Path('C:/msys64/ucrt64/bin').is_dir():
		extra = 'C:/msys64/ucrt64/bin'
	if extra:
		env['PATH'] = str(Path(extra)) + os.pathsep + env.get('PATH', '')
	return env, extra


def build(build_dir, quiet=True):
	build_dir = Path(build_dir)
	env, extra = toolchain_env()
	run = lambda cmd: subprocess.run(cmd, env=env, capture_output=quiet, text=True)
	if not (build_dir / 'build.ninja').exists() and not (build_dir / 'CMakeCache.txt').exists():
		cmd = ['cmake', '-S', str(HOST_SRC), '-B', str(build_dir), '-DCMAKE_BUILD_TYPE=Release']
		if shutil.which('ninja', path=env['PATH']):
			cmd += ['-G', 'Ninja']
		if os.name == 'nt' and extra:
			cmd += ['-DCMAKE_C_COMPILER=gcc', '-DCMAKE_CXX_COMPILER=g++']
		r = run(cmd)
		if r.returncode:
			sys.exit(f'u8fuzz: configuring the host failed:\n{r.stdout}{r.stderr}')
	r = run(['cmake', '--build', str(build_dir)])
	if r.returncode:
		sys.exit(f'u8fuzz: building the host failed:\n{r.stdout}{r.stderr}')
	lib = build_dir / LIBNAME
	if not lib.exists():
		sys.exit(f'u8fuzz: {lib} was not built')
	return lib


class PortHost:
	def __init__(self, lib):
		_, extra = toolchain_env()
		if os.name == 'nt' and extra and hasattr(os, 'add_dll_directory'):
			os.add_dll_directory(extra)
		self.lib = ctypes.CDLL(str(lib))
		self.lib.fz_protocol.restype = ctypes.c_int
		if self.lib.fz_protocol() != PROTOCOL:
			sys.exit(f'u8fuzz: {lib} speaks protocol {self.lib.fz_protocol()}, expected {PROTOCOL}')
		self.lib.fz_global.restype = ctypes.c_void_p
		self.lib.fz_global.argtypes = [ctypes.c_char_p, ctypes.POINTER(ctypes.c_size_t)]

	def function(self, name, argtypes, ret):
		try:
			f = getattr(self.lib, name)
		except AttributeError:
			raise KeyError(f'the host library has no {name} (add it to a glue_*.cpp)') from None
		f.argtypes = argtypes
		f.restype = CTYPES[ret]
		return f

	def global_(self, name):
		size = ctypes.c_size_t()
		addr = self.lib.fz_global(name.encode(), ctypes.byref(size))
		if not addr:
			raise KeyError(f'the host library registers no global {name!r} (FZ_GLOBAL in a glue file)')
		return addr, size.value

	@staticmethod
	def read(addr, n):
		return ctypes.string_at(addr, n)

	@staticmethod
	def write(addr, data):
		ctypes.memmove(addr, bytes(data), len(data))
