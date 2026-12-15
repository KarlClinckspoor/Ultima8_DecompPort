"""The inputs tools/asmtest.py gives each assembly routine: CASES maps a routine's name to a function
of a random.Random that makes one Case. Sizes and corners stay what a caller can pass: the originals
do not check them all, and count through 65536 where DOS would have faulted."""
import struct
from asmtest import Case, HostOnly, L, Linear, Obj, P, S, Vport, W

SCREEN = 320 * 200


def edge(rng, low, high, *at):
    """A number from low to high, often an end of the range or beside one of AT."""
    if rng.random() < 0.4:
        v = rng.choice([low, high, *at]) + rng.choice([-1, 0, 0, 1])
        return min(max(v, low), high)
    return rng.randint(low, high)


def rect(rng, w=320, h=200):
    """A rectangle inside w by h, the whole of it one time in three."""
    if rng.random() < 0.33:
        return (0, 0, w - 1, h - 1)
    x = sorted(edge(rng, 0, w - 1) for _ in 'ab')
    y = sorted(edge(rng, 0, h - 1) for _ in 'ab')
    return (x[0], y[0], x[1], y[1])


def viewport(rng, clip=None, block='screen'):
    """A Vport over 320 by 200 pixels, its row table at 0 in 'obj', and that table's bytes. A buffer
    the heap gave starts at 0; the table may also start further on."""
    first = rng.choice([0, 0, 0, 4, 1000])
    table = struct.pack('<200H', *(first + 320 * y for y in range(200)))
    return Vport(block, 0, clip or rect(rng)), table


def pixels(rng):
    return rng.randbytes(0x10000)


def frame(rng, at):
    """A shape frame's bytes from its compression word on: (bytes, width, height, hot x, hot y). Rows
    are skip and run pairs up to the width, some rows shared, as SkipMaker writes them."""
    packed = rng.random() < 0.6
    width = edge(rng, 1, rng.choice([8, 40, 200]))
    height = edge(rng, 1, rng.choice([4, 30, 80]))
    x, y = edge(rng, -20, width + 20, 0, width), edge(rng, -20, height + 20, 0, height)
    data, starts = bytearray(), []
    for _ in range(height):
        if starts and rng.random() < 0.1:
            starts.append(rng.choice(starts))
            continue
        starts.append(len(data))
        left = width
        while left:
            skip = 0 if rng.random() < 0.3 else min(left, edge(rng, 0, rng.choice([5, 60, 255])))
            data.append(skip)
            left -= skip
            if not left:
                break
            run = min(left, rng.randint(1, rng.choice([4, 30, 127])))
            fill = packed and rng.random() < 0.4
            data.append(run * 2 + fill if packed else run)
            data += rng.randbytes(1 if fill else run)
            left -= run
    rows = struct.pack(f'<{height}H', *(2 * height - 2 * i + s for i, s in enumerate(starts)))
    return bytes(at) + struct.pack('<5h', packed, width, height, x, y) + rows + data, width, height, x, y


def drawer(tables, flip=False, raw_whole=True):
    """A shape drawer: the frame lands on, across or just off the clip edges. RAW_WHOLE False leaves
    out an uncompressed frame that nothing cuts at the sides, where SDFDXF.ASM loses its stack (see
    port/asm/sdfdxf.cpp)."""
    def make(rng):
        vp, table = viewport(rng)
        at = rng.choice([0, 0, 6, 33])
        data, w, h, hx, hy = frame(rng, at)
        x1, y1, x2, y2 = vp.rect
        left = edge(rng, x1 - w - 2, x2 + 2, x1 - w, x1, x2, x2 - w + 1)
        top = edge(rng, y1 - h - 2, y2 + 2, y1 - h, y1, y2, y2 - h + 1)
        if not raw_whole and not data[at] and left >= x1 and left + w - 1 <= x2:
            return make(rng)
        x, y = left + (w - 1 - hx if flip else hx), top + hy
        args = [vp, W(x), W(y), P('frame', at)]
        blocks = {'screen': pixels(rng), 'obj': table, 'frame': data}
        if tables:
            colours = bytearray(rng.randbytes(0x10000))
            if tables == 2:             # the first 256 say which blend, 255 for none
                colours[:256] = bytes(rng.choice([255, rng.randrange(255)]) for _ in range(256))
            blocks['table'] = bytes(colours)
            args.append(P('table'))
        return Case(args, blocks, 'w')
    return make


def collision(rng):
    data, w, h, hx, hy = frame(rng, 0)
    ox, oy = rng.randint(-100, 400), rng.randint(-100, 300)
    x, y = ox - hx + edge(rng, -3, w + 3, 0, w), oy - hy + edge(rng, -3, h + 3, 0, h)
    return Case([P('frame'), Pair(ox, oy), Pair(x, y)], {'frame': data}, 'b')


def Pair(x, y):
    """A Point by value: two words, which the host passes in one register."""
    v = (x & 0xFFFF) | (y & 0xFFFF) << 16
    return L(v - (1 << 32) if v >> 31 else v)


def box(rng):
    """Two corners in order, each on, across or off the clip edge."""
    vp, table = viewport(rng)
    x1, y1, x2, y2 = vp.rect
    x = sorted(edge(rng, -40, 360, x1, x2) for _ in 'ab')
    y = sorted(edge(rng, -40, 240, y1, y2) for _ in 'ab')
    return Case([vp, W(x[0]), W(y[0]), W(x[1]), W(y[1]), W(rng.randrange(256))], {'screen': pixels(rng), 'obj': table})


def line(rng):
    vp, table = viewport(rng)
    x1, y1, x2, y2 = vp.rect
    ends = [W(edge(rng, -200, 500, x1, x2)), W(edge(rng, -200, 400, y1, y2)), W(edge(rng, -200, 500, x1, x2)),
            W(edge(rng, -200, 400, y1, y2))]
    if rng.random() < 0.2:
        ends[2 + rng.randrange(2)] = ends[0]
    return Case([vp, *ends, W(rng.randrange(256))], {'screen': pixels(rng), 'obj': table})


def pixel(rng):
    vp, table = viewport(rng)
    x1, y1, x2, y2 = vp.rect
    return Case([vp, W(edge(rng, -5, 330, x1, x2)), W(edge(rng, -5, 210, y1, y2)), W(rng.randrange(256))],
                {'screen': pixels(rng), 'obj': table}, 'w')


def clear(rng):
    vp, table = viewport(rng)
    return Case([vp, W(rng.randrange(256))], {'screen': pixels(rng), 'obj': table})


def copy(rng):
    """Both row tables are entered at the source's top row, so they may be one table."""
    src, table = viewport(rng)
    x1, y1, x2, y2 = rect(rng)
    return Case([Vport('other', 0, (x1, y1, x2, y2)), src], {'screen': pixels(rng), 'other': pixels(rng), 'obj': table})


def slam(rng):
    same = rng.random() < 0.1
    return Case([S('screen'), P('screen' if same else 'image', 0 if same else rng.choice([0, 4]))],
                {'screen': pixels(rng), 'image': pixels(rng)})


def block(rng):
    """SaveRect and RestoreRect: a buffer of the whole rectangle, up to a screen's size."""
    vp, table = viewport(rng)
    x1, y1, x2, y2 = vp.rect
    w, h = rng.randint(1, 320), rng.randint(1, 200)
    x, y = edge(rng, -w, 320, x1, x2, x1 - w, x2 - w), edge(rng, -h, 200, y1, y2, y1 - h, y2 - h)
    r = struct.pack('<4h', x, y, x + w - 1, y + h - 1)
    return Case([vp, P('buffer'), P('obj', 1000)],
                {'screen': pixels(rng), 'obj': table + bytes(1000 - len(table)) + r, 'buffer': pixels(rng)})


def scroll(*axes):
    """The picture moves less than its size. Rows are a viewport's width apart, so the rectangle
    starts at 0, 0 and the row table is the width's."""
    def make(rng):
        w, h = edge(rng, 8, 320, 320), edge(rng, 8, 200, 200)
        first = rng.choice([0, 0, 4])
        table = struct.pack(f'<{h}H', *(first + w * y for y in range(h)))
        shift = [W(edge(rng, 1, {'x': w, 'y': h}[a] - 1)) for a in axes]
        return Case([Vport('screen', 0, (0, 0, w - 1, h - 1)), *shift], {'screen': pixels(rng), 'obj': table})
    return make


NODE = struct.Struct('<HHiBiiiii')      # CACHE.H's CacheNode: type, handle, size, sizeDiff, sum, next, prev, less, more


def cache(*kinds, result=None):
    """A CacheNodePtr method over a cache of up to 12 nodes whose links are any of them, a node's own
    offset among them. KINDS is the arguments after this: 'node', 'size', 'shift', 'byte' or 'word'.
    For 'shift' there is room in front of the node."""
    def make(rng):
        at, offsets = rng.randrange(40), []
        for _ in range(rng.randint(1, 12)):
            offsets.append(at)
            at += NODE.size + rng.choice([0, rng.randrange(60), rng.randrange(2000)])
        data = bytearray(rng.randbytes(at + 200))
        for o in offsets:
            NODE.pack_into(data, o, rng.randrange(65536), rng.randrange(65536), rng.randrange(0, 1 << 20), rng.randrange(256),
                           rng.randrange(1 << 30), *(rng.choice(offsets) for _ in range(4)))
        this = rng.choice(offsets)
        args = [P('this', 8)]
        for kind in kinds:
            args.append({'node': lambda: L(rng.choice(offsets)), 'size': lambda: L(rng.randrange(1 << 24)),
                         'shift': lambda: L(rng.randint(0, min(this, 100))), 'byte': lambda: W(rng.randrange(256)),
                         'word': lambda: W(rng.randrange(65536))}[kind]())
        variables = {f'CacheNodePtr::{n}': struct.pack('<I', rng.choice(offsets)) for n in ('blockRoot', 'freeRoot', 'cache', 'largestFreeNode')}
        variables['CacheNodePtr::freeBytes'] = struct.pack('<i', rng.randrange(1 << 24))
        variables['CacheNodePtr::memBase'] = P('cache')
        variables['CacheNodePtr::base'] = Linear('cache')
        return Case(args, {'cache': bytes(data), 'this': bytes(8) + struct.pack('<I', this)}, result, variables)
    return make


def dummies(rng):
    """setDummyNodes is static: the roots are apart, and the first node two headers in."""
    case = cache()(rng)
    start = rng.randrange(100)
    for n, o in (('cache', start), ('blockRoot', start), ('freeRoot', start + NODE.size)):
        case.dgroup[f'CacheNodePtr::{n}'] = struct.pack('<I', o)
    case.args = []
    return case


def seeded(*limits, result='w'):
    """A random number function after the seed is set and, so that the low bit is not always 1, RandInt
    is called a few times."""
    def make(rng):
        before = [('SetRandomSeed', [L(rng.choice([0, 0x0BAD0BAD, 0xFFFFFFFF, rng.randrange(1 << 32)]))])]
        before += [('RandInt', [])] * rng.randrange(4)
        return Case([W(rng.choice([0, 1, 0xFFFF, rng.randrange(65536), rng.randrange(100)])) for _ in limits], {}, result,
                    before=before)
    return make


def palette(count):
    def make(rng):
        args = [W(rng.randrange(256))] + ([W(rng.choice([1, 256, rng.randint(1, 300)]))] if count else [])
        return Case([*args, P('colours', 16)], {'colours': rng.randbytes(1000)}, pascal=True)
    return make


NODE_FIELDS = [('markNext', 2, 2), ('next', 4, 2), ('prev', 6, 2), ('above', 8, 2), ('below', 10, 2), ('area.left', 12, 2), ('area.top', 14, 2), ('area.right', 16, 2), ('area.bottom', 18, 2), ('flags', 20, 1)]       # DisplayListNode's, after its vptr
ITEM_NODE_FIELDS = [('referent', 21), ('screenX', 23), ('screenY', 25), ('x', 27), ('y', 29), ('z', 31), ('xd', 33), ('yd', 35), ('zd', 37)]

# The members of the game's objects and variables the stand-ins and cases use, as DOS lays them out:
# (offset, size) in an object, (variable, offset) in DGROUP.
DOS_FIELDS = {
    'AreaItemFinder.referent': (0, 2), 'AreaItemFinder.vptr': (2, 2),
    'AreaItemFinder.left': (0x26, 2), 'AreaItemFinder.top': (0x28, 2), 'AreaItemFinder.right': (0x2A, 2),
    'AreaItemFinder.bottom': (0x2C, 2), 'AreaItemFinder.curX': (0x2E, 2), 'AreaItemFinder.curY': (0x30, 2),
    'GlobalTypes.typeFlags': ('GlobalTypes', 4),
    **{f'{c}.{f}': (at, size) for c in ('DL_ItemNode', 'DL_ShadowSquareNode') for f, at, size in [('vptr', 0, 2), *NODE_FIELDS]},
    **{f'DL_ItemNode.{f}': (at, 2) for f, at in ITEM_NODE_FIELDS},
}

# A class with a vtable: one of its virtual functions, and that function's offset in the table.
DOS_VTABLES = {'AreaItemFinder': ('AreaItemFinder::inArea()', 4), 'DL_ItemNode': ('DL_ItemNode::draw()', 4),
               'DL_ShadowSquareNode': ('DL_ShadowSquareNode::draw()', 4)}


def mix(*v):
    """A number from numbers, the same on both sides."""
    h = 0x9E3779B9
    for x in v:
        h = (h ^ x) * 0x01000193 & 0xFFFFFFFF
    return h ^ h >> 15


def next_list(side, finder):
    """The finder's next region: curX counts them and curY is how many there are."""
    n = side.get(finder, 'AreaItemFinder.curX') + 1
    side.set(finder, 'AreaItemFinder.curX', n)
    side.set(finder, 'AreaItemFinder.referent', 0 if n >= side.get(finder, 'AreaItemFinder.curY') else 1 + mix(n) % 499)
    return 0


# Routines of other modules, as their callers see them: the kinds of their arguments ('ptr', 'w', 'b',
# or 'word@' for the word a pointer points at) and what they do, given the side (asmtest's Dos or Host)
# and the arguments.
# The mixer's variables that DAC.ASM and SBDAC.ASM do not make public: name: (module, offset in its part of
# DGROUP, host symbol, offset in it). The host's DacData (port/asm/dac.h) is DAC's _DATA in its order; its
# SbCard keeps only some of SBDAC's, at offsets of its own (dac.h checks them). A
# channel is compared without its selector and its VolumeTable row, which each side writes its own way (the
# mixing shows a wrong row).
CHANNEL = 36
MODULE_VARS = {
    'VolumeTable': ('DAC', 0, 'dac', 0),
    **{f'chan{k}.{part}': ('DAC', 4096 + CHANNEL * k + at, 'dac', 4096 + CHANNEL * k + at)
       for k in range(4) for part, at in (('head', 0), ('body', 6))},
    'DAC.run': ('DAC', 4248, 'dac', 4248),          # blockStart, runLength, runEnd, mixIndex and its pad
    'silentBlocks': ('DAC', 4256, 'dac', 4256),
    'fillHalf': ('SBDAC', 0, 'sb', 0),
    'dmaStarted': ('SBDAC', 1, 'sb', 1),
    'bufOffset': ('SBDAC', 0x408, 'sb', 7),
    'bufSelector': ('SBDAC', 0x40A, 'sb', 9),
}


def volume_table():
    """DAC.ASM's BuildVolumeTables: row r holds the high byte of 16 * r * s, s each sample byte as signed."""
    return bytes((r * 16 * (i - 256 if i > 127 else i) & 0xFFFF) >> 8 for r in range(16) for i in range(256))


def sound_rate(rng):
    return rng.choice([11025, 22050, 8000, 5512, 44100, 0, 1, 65535, rng.randrange(65536), rng.randrange(30000)])


def sound_volume(rng):
    return rng.choice([0, 15, 16, 255, 256, 300, rng.randrange(256), rng.randrange(256)])


def sound_channel(rng):
    """A channel, now and then one past the four (the routines check)."""
    return rng.choice([0, 1, 2, 3, 3, rng.choice([-1, 4, 0x8000])])


def sound_play(rng, k, ambient=None):
    """A call of DGTL_play or DGTL_play_ambient (AMBIENT, or either), a sample anywhere in its segment, which may
    play across its end (the offsets wrap)."""
    start, length = rng.randrange(65536), rng.choice([0, 1, 127, 128, 129, rng.randrange(4000), rng.randrange(65536)])
    if ambient is False or ambient is None and rng.random() < 0.5:
        return 'DGTL_play', [W(k), P('sample', start), W(length), W(sound_rate(rng)), W(sound_volume(rng))]
    loop_start = rng.choice([0, rng.randrange(length + 1)])
    loop_len = rng.choice([0, 1, length - loop_start, rng.randrange(length - loop_start + 1)])
    return 'DGTL_play_ambient', [W(k), P('sample', start), W(length), W(loop_start), W(loop_len),
                                 W(sound_rate(rng)), W(sound_volume(rng))]


def sound_call(rng):
    """One of the game's calls to the mixer, or a mix."""
    k = sound_channel(rng)
    return rng.choice([
        lambda: sound_play(rng, k), lambda: ('DGTL_stop', [W(k)]), lambda: ('DGTL_release', [W(k)]),
        lambda: ('DGTL_channel_volume', [W(k), W(sound_volume(rng))]),
        lambda: ('DGTL_channel_rate', [W(k), W(sound_rate(rng))]),
        lambda: ('DRV_UpdateHardware', []), lambda: ('DRV_UpdateHardware', [])])()


def sound_samples(rng):
    """A segment of 8-bit samples: noise, and runs of the loudest and of small values, so that the channels'
    sums come to the clip table's edges (-129, -128, 127, 128) often."""
    out = bytearray()
    while len(out) < 65536:
        if rng.random() < 0.5:
            out += bytes(rng.randrange(256) for _ in range(rng.randrange(1, 300)))
        else:
            out += bytes([rng.choice([0x7F, 0x80, 0x81, 0x7E, 0x40, 0xC0, 0x22, 0xDE, 0x01, 0xFF, 0x00])]) * rng.randrange(1, 600)
    return bytes(out[:65536])


def mixer(arguments):
    """The mixer after a run of the game's calls, then the routine with ARGUMENTS(rng): first every channel is
    played once, so that both sides have all of each record, then stops, releases, new volumes and rates and
    mixes at random."""
    def make(rng):
        before = [sound_play(rng, k) for k in range(4)]
        before += [('DGTL_stop', [W(k)]) for k in range(4) if rng.random() < 0.3]
        before += [sound_call(rng) for _ in range(rng.randrange(12))]
        variables = {
            'VolumeTable': volume_table(),
            **{f'chan{k}.{part}': bytes(n) for k in range(4) for part, n in (('head', 4), ('body', 28))},
            'DAC.run': bytes(rng.randrange(256) for _ in range(6)) + bytes(2),
            'silentBlocks': struct.pack('<h', rng.choice([20, 0, -1, rng.randrange(-1, 21)])),
            'DACBuffer': bytes(rng.randrange(256) for _ in range(512)),
            'DAC_IsPaused': struct.pack('<H', rng.choice([0, 1])),
            'fillHalf': bytes([rng.choice([0, 128])]),
            'dmaStarted': bytes(2),
            'bufOffset': struct.pack('<H', rng.randrange(0xFF00)),
            'bufSelector': S('card'),
        }
        blocks = {'sample': sound_samples(rng), 'card': bytes(65536)}
        return Case(arguments(rng), blocks, None, variables, before=before)
    return make


def clip_edges(rng):
    """DRV_UpdateHardware with the four channels on runs of one byte each, their rows and bytes picked so that
    the sum is one of the clip table's edges: the card's bytes there are where a clip off by one shows."""
    table = volume_table()
    target = rng.choice([127, 128, -128, -129, 126, -127])
    while True:
        picks = [(rng.randrange(16), rng.randrange(256)) for _ in range(3)]
        signed = lambda r, s: table[r * 256 + s] - 256 * (table[r * 256 + s] > 127)
        need = target - sum(signed(r, s) for r, s in picks)
        last = [(r, s) for r in range(16) for s in range(256) if signed(r, s) == need]
        if last:
            picks.append(rng.choice(last))
            break
    case = mixer(lambda rng: [])(rng)
    sample = bytearray(case.blocks['sample'])
    case.before = []
    for k, (r, s) in enumerate(picks):
        sample[k * 8192:(k + 1) * 8192] = bytes([s]) * 8192
        case.before.append(('DGTL_play', [W(k), P('sample', k * 8192), W(4000), W(11025), W(r * 16 + rng.randrange(16))]))
    case.blocks['sample'] = bytes(sample)
    case.dgroup['DAC_IsPaused'] = bytes(2)
    return case


def mix_or_edges(rng):
    return clip_edges(rng) if rng.random() < 0.3 else mixer(lambda rng: [])(rng)


CALLS = {
    'CollisionBuffer::surfaceFlags': (['word@'], lambda side, w: mix(w, 1) & 0x3F),
    'CollisionBuffer::volumeFlags': (['word@'], lambda side, w: mix(w, 2) & 0x7F),
    'MotionTracker::collision': (['ptr', 'w', 'w', 'w', 'w', 'b'], lambda side, *a: 0),
    'AreaItemFinder::gotoNextList': (['ptr'], next_list),
    'ItemFinder::meetsSearchCriteria': (['ptr'], lambda side, f: mix(side.get(f, 'AreaItemFinder.referent')) % 3 == 0),
    'DisplayList::draw': (['w'], lambda side, n: 0),
    'DisplayList::sort': (['w', 'w'], lambda side, a, b: mix(a, b) % 7 != 0),
    'DL_ItemNode::draw': (['ptr'], lambda side, n: 0),
    'DL_ShadowSquareNode::draw': (['ptr'], lambda side, n: 0),
    'trace': (['w', 'str'], lambda side, level, text: 0),
    'digital_call_back': (['w'], lambda side, k: 0),
}

ITEMS = 500


def items(rng, near=None):
    """ItemData's arrays for ITEMS items, in one block, and the variables that point at them. NEAR, an x
    and y, puts the items around it. next links only to higher numbers, so a list ends."""
    data = bytearray(0x6000)
    for i in range(ITEMS):
        x, y = (rng.randint(c - 300, c + 300) & 0xFFFF for c in near) if near else (rng.randrange(65536), rng.randrange(65536))
        struct.pack_into('<HH', data, 4 * i, x, y)
        data[0x1000 + i] = rng.randrange(256)
        struct.pack_into('<H', data, 0x2000 + 2 * i, rng.randrange(2048))
        struct.pack_into('<H', data, 0x3000 + 2 * i, rng.randrange(65536))
        struct.pack_into('<H', data, 0x4000 + 2 * i, 0 if rng.random() < 0.1 or i == ITEMS - 1 else rng.randint(i + 1, ITEMS - 1))
    xs = bytearray(0x1000)
    ys = bytearray(0x1000)
    for i in range(ITEMS):
        xs[2 * i:2 * i + 2], ys[2 * i:2 * i + 2] = data[4 * i:4 * i + 2], data[4 * i + 2:4 * i + 4]
    data[0:0x1000], data[0x5000:0x6000] = xs, ys
    variables = {'ItemData::xArray': P('items', 0), 'ItemData::yArray': P('items', 0x5000), 'ItemData::zArray': P('items', 0x1000),
                 'ItemData::typeArray': P('items', 0x2000), 'ItemData::statusArray': P('items', 0x3000),
                 'ItemData::nextArray': P('items', 0x4000)}
    return bytes(data), variables


def area(rng):
    left, top = rng.randrange(65536), rng.randrange(65536)
    return dict(left=left, top=top, right=edge(rng, 0, 65535, left, left + 300), bottom=edge(rng, 0, 65535, top, top + 300))


def on_edges(rng, data, box):
    """Puts some items on the area's edges, or one beside them."""
    for i in rng.sample(range(ITEMS), 60):
        x = rng.choice([box['left'], box['right'], rng.randrange(65536)]) + rng.choice([-1, 0, 0, 1]) & 0xFFFF
        y = rng.choice([box['top'], box['bottom'], rng.randrange(65536)]) + rng.choice([-1, 0, 0, 1]) & 0xFFFF
        struct.pack_into('<H', data, 2 * i, x)
        struct.pack_into('<H', data, 0x5000 + 2 * i, y)
    return bytes(data)


def in_area(rng):
    box = area(rng)
    data, variables = items(rng, (box['left'], box['top']))
    data = on_edges(rng, bytearray(data), box)
    return Case([Obj('AreaItemFinder', 'finder', 64, referent=rng.randrange(ITEMS), **box)], {'items': data, 'finder': bytes(256)},
                'b', variables)


def find_next(rng):
    box = area(rng)
    data, variables = items(rng, (box['left'], box['top']))
    finder = Obj('AreaItemFinder', 'finder', 64, referent=rng.choice([0, rng.randrange(ITEMS)]), curX=0, curY=rng.randrange(6), **box)
    return Case([finder], {'items': data, 'finder': bytes(256)}, None, variables)


def motion(rng):
    """A move near an item, its type flags random. A third of the moves end inside the item's box and a
    third on its top, so that the faces and the surface are reached; the rest pass anywhere near."""
    data, variables = items(rng)
    types = bytearray(rng.randbytes(2048 * 8))
    item = rng.randrange(ITEMS)
    x, = struct.unpack_from('<H', data, 2 * item)
    y, = struct.unpack_from('<H', data, 0x5000 + 2 * item)
    z = data[0x1000 + item]
    kind, = struct.unpack_from('<H', data, 0x2000 + 2 * item)
    flags = types[8 * kind:8 * kind + 4]
    xf, yf, zf = (flags[2] >> 4) * 32, (flags[3] & 15) * 32, (flags[3] >> 4) * 8
    if struct.unpack_from('<H', data, 0x3000 + 2 * item)[0] & 0x20:
        xf, yf = yf, xf
    inside = lambda c, size: (c - rng.randint(0, max(size - 1, 0))) & 0xFFFF
    move = [rng.choice([0, rng.randint(-64, 64)]) for _ in 'xyz']
    how = rng.randrange(3)
    support = rng.choice([0, 1])
    if how == 0:
        to = (inside(x, xf), inside(y, yf), (z + rng.randint(0, max(zf - 1, 0))) & 0xFF)
    elif how == 1:
        gap = rng.choice([0, 0, 1, 2, rng.randrange(20)])
        to = (inside(x, xf), inside(y, yf), (z + zf + gap) & 0xFF)
        support = 1
    else:
        near = lambda c, d: (c + rng.randint(-d, d)) & 0xFFFF
        to = (near(x, 150), near(y, 150), near(z, 40) & 0xFF)
    frm = ((to[0] - move[0]) & 0xFFFF, (to[1] - move[1]) & 0xFFFF, (to[2] - move[2]) & 0xFF)
    mflags = struct.pack('<3h', *move) + struct.pack('<HHB', *frm) + struct.pack('<HHB', *to) + bytes(
        [support] + [rng.choice([0, 1]) for _ in range(4)])
    tracker = bytearray(rng.randbytes(64))
    struct.pack_into('<2H3h', tracker, 0, rng.randrange(65536), rng.randrange(65536), rng.randint(1, 256), rng.randint(1, 256),
                     rng.randint(1, 100))
    floor = rng.choice([0, rng.randint(0, 40), rng.randint(-5, 300)])
    if how == 1 and rng.random() < 0.5:
        floor = gap + rng.choice([-1, 0, 0, 1])
    struct.pack_into('<h', tracker, 0x1C, floor)
    variables['GlobalTypes.typeFlags'] = P('types')
    return Case([P('tracker', 16), W(item), P('flags', 16)],
                {'items': data, 'types': bytes(types), 'tracker': bytes(16) + bytes(tracker), 'flags': bytes(16) + mflags},
                None, variables)


DOS_NODE, HOST_NODE, EDGE = 39, 45, 12      # sizeof(DL_ItemNode) in DOS and on the host; DisplayListEdge's


class Graph:
    """Display list nodes and the edges between them, in their pools: node k at offset 39k, edge k at
    12k (offset 0 is no node, as when the pool starts at 0)."""
    def __init__(self, rng, count, squares=0):
        self.rng, self.nodes, self.edges = rng, [], bytearray(EDGE)
        self.fields = {}
        for k in range(1, count + 1):
            square = k <= squares
            n = DOS_NODE * k
            self.nodes.append(n)
            self.fields[n] = dict(markNext=0, next=0, prev=0, above=0, below=0, flags=(0x40 if square else 0) | rng.choice(
                [0, 0, 1, 0x20, 0x21, 8, rng.randrange(256) & ~0x40]))
            self.fields[n].update(zip(('area.left', 'area.top', 'area.right', 'area.bottom'), self.area()))
            if not square:
                self.fields[n].update(referent=rng.randrange(ITEMS), **{f: rng.randrange(-300, 300) & 0xFFFF for f in
                                                                         ('screenX', 'screenY', 'x', 'y', 'z')},
                                      **{f: rng.randrange(0, 130) for f in ('xd', 'yd', 'zd')})
        self.squares = squares

    def area(self):
        x, y = self.rng.randrange(-100, 420), self.rng.randrange(-100, 300)
        return [v & 0xFFFF for v in (x, y, x + self.rng.randrange(0, 150), y + self.rng.randrange(0, 150))]

    def connect(self, upper, lower):
        """An edge from upper down to lower, first in upper's below list and lower's above list."""
        e = len(self.edges) // EDGE
        self.edges += struct.pack('<6H', upper, lower, self.fields[lower]['above'], 0, self.fields[upper]['below'], 0)
        for n, at, prev in ((lower, 'above', 6), (upper, 'below', 10)):
            old = self.fields[n][at]
            if old:
                struct.pack_into('<H', self.edges, old + prev, e * EDGE)
            self.fields[n][at] = e * EDGE

    def queue(self, members):
        """Links members with next and prev; their head and tail."""
        for i, n in enumerate(members):
            self.fields[n]['prev'] = members[i - 1] if i else 0
            self.fields[n]['next'] = members[i + 1] if i + 1 < len(members) else 0
        return struct.pack('<HH', members[0], members[-1]) if members else bytes(4)

    def case(self, args, variables, result=None, more=None):
        objects = [Obj('DL_ShadowSquareNode' if i < self.squares else 'DL_ItemNode', 'nodes', n, **{
            f: v for f, v in self.fields[n].items() if i < self.squares and f in dict((f, 0) for f, _, _ in NODE_FIELDS) or i >= self.squares})
            for i, n in enumerate(self.nodes)]
        variables.update({'DisplayListNodeSeg': S('nodes'), 'DisplayListEdgeSeg': S('edges'),
                          'DisplayListNode::buffer': HostOnly(P('nodes')), 'DisplayListNode::base': HostOnly(bytes(2)),
                          'DisplayListNode::slot': HostOnly(struct.pack('<H', HOST_NODE))})
        blocks = {'nodes': bytes((len(self.nodes) + 2) * HOST_NODE), 'edges': bytes(self.edges), **(more or {})}
        return Case(args, blocks, result, variables, slots={'nodes': (0, DOS_NODE, HOST_NODE)}, objects=objects)


def edges(rng, g, count):
    for _ in range(count if len(g.nodes) > 1 else 0):
        a, b = rng.sample(g.nodes, 2)
        g.connect(a, b)


def queue_case(adding):
    def make(rng):
        g = Graph(rng, rng.randint(1, 12))
        members = rng.sample(g.nodes, rng.randint(0, len(g.nodes) - 1 if adding else len(g.nodes)))
        head = g.queue(members)
        args = [P('queue', 8)] + ([W(rng.choice([0] + [n for n in g.nodes if n not in members]))] if adding else [])
        return g.case(args, {}, None if adding else 'w', {'queue': bytes(8) + head})
    return make


def screen(rng, variables):
    variables.update({'Camera::_h': struct.pack('<h', rng.randrange(-200, 200)), 'Camera::_v': struct.pack('<h', rng.randrange(-200, 200)),
                      'BaseCamera::needSlam': bytes([rng.randrange(2)])})
    for n, v in zip(('clip_l', 'clip_t', 'clip_r', 'clip_b'), (rng.randrange(-20, 100), rng.randrange(-20, 80), rng.randrange(150, 330),
                                                                rng.randrange(100, 210))):
        variables[f'DisplayList::{n}'] = struct.pack('<h', v)


def draw_all(rng):
    """DisplayList::draw(): a waiting queue of up to 30 nodes, with edges between them, and loops."""
    g = Graph(rng, rng.randint(1, 30), squares=rng.randrange(4))
    edges(rng, g, rng.randrange(40))
    waiting = rng.sample(g.nodes, rng.randint(0, len(g.nodes)))
    for n in g.nodes:
        g.fields[n]['flags'] = g.fields[n]['flags'] & ~0x21 | (1 if n in waiting else 0)
    variables = {'DisplayList::_waiting_queue': g.queue(waiting), 'DisplayList::_drawing_queue': bytes(4),
                 'DisplayList::animating': bytes([rng.choice([0, 0, 1])])}
    screen(rng, variables)
    return g.case([], variables)


def sort_one(rng):
    """DisplayList::sort(n): the 30 shadow squares, nodes above them, one node to sort."""
    g = Graph(rng, 30 + rng.randint(1, 25), squares=30)
    for i, n in enumerate(g.nodes[:30]):
        g.fields[n]['flags'] = 0x40
    for n in g.nodes[30:]:
        for s in rng.sample(g.nodes[:30], rng.randrange(4)):
            g.connect(n, s)
        g.fields[n]['flags'] &= ~8
    grid = b''.join(struct.pack('<H', n) for n in g.nodes[:30])
    variables = {'ShadowSquare': grid, 'ShadowSquareLC': struct.pack('<h', rng.randrange(-64, 64)),
                 'ShadowSquareTC': struct.pack('<h', rng.randrange(-64, 64))}
    return g.case([W(rng.choice(g.nodes[30:]))], variables, 'b')


def type_variables(rng, data, variables):
    variables['GlobalTypes.typeFlags'] = P('types')
    return rng.randbytes(2048 * 8)


def compare(rng):
    """DL_ItemNode::compare: this node near the other's item, so that the boxes overlap often."""
    data, variables = items(rng)
    types = type_variables(rng, data, variables)
    g = Graph(rng, 2)
    me, other = g.nodes
    item = g.fields[other]['referent']
    x, = struct.unpack_from('<H', data, 2 * item)
    y, = struct.unpack_from('<H', data, 0x5000 + 2 * item)
    z = data[0x1000 + item]
    f = g.fields[me]
    f.update(x=(x >> 2) + rng.randint(-40, 40) & 0xFFFF, y=(y >> 2) + rng.randint(-40, 40) & 0xFFFF, z=z + rng.randint(-30, 30) & 0xFFFF)
    f['screenX'] = f['x'] - f['y'] & 0xFFFF
    if rng.random() < 0.5:          # on the other item, its footprint the same: down to the last tests
        kind, = struct.unpack_from('<H', data, 0x2000 + 2 * item)
        tf = types[8 * kind:8 * kind + 8]
        xs, ys, zs = (tf[2] >> 4) * 8, (tf[3] & 15) * 8, (tf[3] >> 4) * 8
        if zs == 0 and not tf[0] & 1:
            zs = 1
        if struct.unpack_from('<H', data, 0x3000 + 2 * item)[0] & 0x20:
            xs, ys = ys, xs
        f.update(x=x >> 2, y=y >> 2, z=z, xd=xs + rng.choice([0, 0, -1, 1]), yd=ys, zd=zs)
        f['screenX'] = f['x'] - f['y'] & 0xFFFF
    return g.case([P('nodes', me), W(other)], variables, 'w', {'items': data, 'types': types})


def new_items(rng):
    data, variables = items(rng, (rng.randrange(65536), rng.randrange(65536)))
    types = type_variables(rng, data, variables)
    bits = bytearray(0x480)
    for i in rng.sample(range(ITEMS), rng.randrange(60)):
        bits[i >> 3] |= 1 << (i & 7)
    variables.update({'DisplayList::newitem': P('bits'), 'DisplayList::animatingitem': P('bits', 0x480)})
    variables['Camera::_h'] = struct.pack('<h', rng.randrange(-32768, 32767))
    variables['Camera::_v'] = struct.pack('<h', rng.randrange(-32768, 32767))
    if rng.random() < 0.7:          # the camera near the items
        i = rng.randrange(ITEMS)
        x, = struct.unpack_from('<H', data, 2 * i)
        y, = struct.unpack_from('<H', data, 0x5000 + 2 * i)
        sx, sy = (x >> 2) - (y >> 2), ((y >> 2) >> 1) + ((x >> 2) >> 1) - data[0x1000 + i]
        variables['Camera::_h'] = struct.pack('<h', (sx - rng.randrange(320) + 32768) % 65536 - 32768)
        variables['Camera::_v'] = struct.pack('<h', (sy - rng.randrange(200) + 32768) % 65536 - 32768)
    return Case([], {'items': data, 'types': types, 'bits': bytes(bits) + rng.randbytes(0x480)}, None, variables)


def view(rng):
    """ViewFile::parse: lines of text ending CR LF, or LF only, the last one sometimes without."""
    text = bytearray()
    while len(text) < rng.choice([10, 2000, 60000]):
        text += bytes(rng.randrange(32, 127) for _ in range(rng.choice([1, 2, 5, 80, 300]))) + rng.choice([b'\r\n', b'\r\n', b'\n', b'x\n'])
    if rng.random() < 0.3:
        text += b'tail'
    length = rng.choice([len(text), len(text), rng.randint(3, len(text))])
    # the scan starts at the selector's offset 0 whatever text's offset is (always 0 from the heap)
    return Case([P('this'), P('offsets', 16), P('text', rng.choice([0, 0, 6])), L(length), L(rng.choice([0, 0x123456, rng.randrange(1 << 32)]))],
                {'this': bytes(16), 'offsets': bytes(9000), 'text': bytes(text)}, 'w')


def irq(rng):
    """An IRQ number, most often a real one."""
    return Case([W(rng.choice([0, 0, 1, 7, 8, 12, 15, rng.randrange(256)]))], {})


def speech(rng):
    """DCMP8: a compressed speech block (port/asm/dcmp8.cpp has its layout) of any coding and filter
    order, with random samples packed and coefficients, its words XORing to ACEDh, or now and then
    not; dst's first bytes, the filter's history, random."""
    coding, order = rng.randrange(8, 22), rng.choice([0, 0, 1, 2, 16, rng.randrange(1, 41)])
    count = rng.choice([1, 2, 7, rng.randrange(1, 300), rng.randrange(1, 6000)])
    big = rng.random() < 0.3
    coefficients = [rng.randrange(65536) if big else rng.randrange(-2048, 2048) & 0xFFFF for _ in range(order)]
    block = bytearray(struct.pack('<HHHBB', 0, count, 0, coding, order) + struct.pack(f'<{order}H', *coefficients)
                      + rng.randbytes(2 * count + 4))
    if len(block) & 1:
        block += rng.randbytes(1)
    struct.pack_into('<H', block, 0, len(block))
    check = 0
    for i in range(0, len(block), 2):
        check ^= struct.unpack_from('<H', block, i)[0]
    struct.pack_into('<H', block, 4, check ^ 0xACED ^ (rng.randrange(1, 65536) if rng.random() < 0.125 else 0))
    return Case([P('src'), P('dst')], {'src': bytes(block) + rng.randbytes(16), 'dst': rng.randbytes(count + order + 16)},
                'w', pascal=True)


# port/asm files the test does not build: they call DOS through Exhume's library, and the emulator has no
# DOS to compare them with. The replay sessions' saved games check them (tests/replay).
UNTESTED = {'fileutil.cpp', 'openfile.cpp', 'rcfile.cpp', 'readfile.cpp', 'rofile.cpp', 'seekfile.cpp', 'writfile.cpp'}


CASES = {
    'SkipDraw': drawer(0), 'FlipSkipDraw': drawer(0, flip=True),
    'SkipTransformDraw': drawer(1), 'FlipSkipTransformDraw': drawer(1, flip=True),
    'SkipDoubleTransformDraw': drawer(2), 'FlipSkipDoubleTransformDraw': drawer(2, flip=True, raw_whole=False),
    'Collision': collision,
    'DrawBox': box, 'DrawRectangle': box, 'DrawLine': line, 'PutPixel': pixel,
    'ClearViewport': clear, 'CopyViewport': copy, 'SlamScreen': slam,
    'SaveRect': block, 'RestoreRect': block,
    'MoveScreenUp': scroll('y'), 'MoveScreenDown': scroll('y'), 'MoveScreenLeft': scroll('x'), 'MoveScreenRight': scroll('x'),
    'MoveScreenUpLeft': scroll('x', 'y'), 'MoveScreenUpRight': scroll('x', 'y'),
    **{f'CacheNodePtr::{n}': cache() for n in ('freeSpaceToBlockMru', 'makeMru', 'addToFreeChain')},
    'CacheNodePtr::unlinkFromMruThread': cache(result='w'),
    **{f'CacheNodePtr::{n}': cache('node') for n in (
        'blockThreadInsertAfter', 'mruThreadReplace', 'setMergeLink', 'reset', 'shiftUpSet', 'setNext', 'setPrev')},
    'CacheNodePtr::setDummyNodes': dummies,
    **{f'CacheNodePtr::{n}': cache(result='l') for n in ('getSize', 'getLess', 'getMore', 'getNext', 'getPrev')},
    **{f'CacheNodePtr::{n}': cache(result='w') for n in ('getHandle', 'getSizeDiff', 'getType')},
    'CacheNodePtr::setSize': cache('size'), 'CacheNodePtr::setType': cache('word'), 'CacheNodePtr::setSizeDiff': cache('byte'),
    'CacheNodePtr::setHandle': cache('word'), 'CacheNodePtr::shiftFreeBlock': cache('shift'),
    'AreaItemFinder::inArea': in_area, 'AreaItemFinder::findNext': find_next, 'MotionTracker::check': motion,
    'DisplayListQueue::remove_head': queue_case(False), 'DisplayListQueue::add_tail': queue_case(True),
    'DisplayList::draw()': draw_all, 'DisplayList::sort(unsigned short)': sort_one, 'DL_ItemNode::compare': compare,
    'DisplayList::checkNewItems': new_items,
    'ViewFile::parse': view,
    'DRV_UpdateHardware': mix_or_edges,
    'DGTL_play': mixer(lambda rng: sound_play(rng, sound_channel(rng), False)[1]),
    'DGTL_play_ambient': mixer(lambda rng: sound_play(rng, sound_channel(rng), True)[1]),
    'DGTL_stop': mixer(lambda rng: [W(sound_channel(rng))]),
    'DGTL_release': mixer(lambda rng: [W(sound_channel(rng))]),
    'DGTL_channel_volume': mixer(lambda rng: [W(sound_channel(rng)), W(sound_volume(rng))]),
    'DGTL_channel_rate': mixer(lambda rng: [W(sound_channel(rng)), W(sound_rate(rng))]),
    'disableInterrupt': irq, 'enableInterrupt': irq, 'sendEoi': irq,
    'RandInt': seeded(), 'Ultima5Random': seeded('a', 'b'), 'PseudoRandom': seeded('n'), 'GetRandomSeed': seeded(result='l'),
    'GETCOLORBANKRGB': palette(True), 'SETCOLORBANKRGB': palette(True), 'SETCOLORRGB': palette(False),
    'MoveScreenDownLeft': scroll('x', 'y'), 'MoveScreenDownRight': scroll('x', 'y'),
    'DCMP8': speech,
}
