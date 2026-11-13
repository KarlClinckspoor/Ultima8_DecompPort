"""Comparison by meaning: buffers and globals whose layout differs between the DOS program and
the port (targets.toml: `conv = "<name>"` on a buffer or a global; stub arguments of type
`name:<conv>` and pointers into such buffers).

The DOS side always works on the DOS layout. A conversion turns the case's DOS bytes into
the port's layout before the port routine runs, and the port's bytes back into the DOS
layout afterwards, so that what is compared is DOS bytes against DOS bytes. A conversion
that cannot represent something (a name that is no element) raises, so nothing is silently
made equal.

A conversion is an object with:
- port_size(dos_size, host): bytes of the port's buffer or global;
- to_port(dos_bytes, ctx) / to_dos(port_bytes, ctx): the two layouts (ctx: Context);
- dos_ptr(off, ctx) / port_ptr(off, ctx): what an offset into the buffer means (for stub
  pointer arguments), as text that is the same on both sides for the same meaning;
- dos_name(value, ctx) / port_name(value, ctx): the same for a 16-bit name of an element.

Families register theirs in CONVS (the world family's are in gen_world.py).
"""


class Context:
	def __init__(self, host, v):
		self.host, self.v = host, v


CONVS = {}


def register(name, conv):
	if name in CONVS:
		raise ValueError(f'conversion {name} registered twice')
	CONVS[name] = conv
	return conv


from . import gen_world  # noqa: E402,F401  (registers the world family's conversions)
