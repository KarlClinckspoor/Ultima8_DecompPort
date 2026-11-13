"""Buffer generators for inputs with structure (targets.toml: fill = "gen:<name>").

A generator is called once per case as f(rng, values, buffer) and returns exactly
buffer.size bytes. `values` holds the case's scalar inputs (by name) and the buffers generated
before this one ('buf:<name>'), so a generator can build data consistent with them: a shape
frame whose width matches an input, a row table for a given pitch. rng is the case's
random.Random; use nothing else, so a run repeats from its seed.
"""
import struct


def row_table(rng, values, buffer):
	"""Row offsets of a linear screen buffer: row y at y * pitch, pitch from the input `pitch`
	(320 if there is none), as Vport::init_ytable lays them out."""
	pitch = values.get('pitch', 320)
	n = buffer.size // 2
	return struct.pack(f'<{n}H', *((y * pitch) & 0xFFFF for y in range(n)))


GENERATORS = {'row_table': row_table}
