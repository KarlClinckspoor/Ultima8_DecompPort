"""The inputs tools/asmtest.py gives each assembly routine: CASES maps a routine's name to a function
of a random.Random that makes one Case. Sizes and corners stay what a caller can pass: the originals
do not check them all, and count through 65536 where DOS would have faulted."""
import struct
from asmtest import Case, L, Linear, Obj, P, S, Vport, W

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


# The members of the game's objects and variables the stand-ins and cases use, as DOS lays them out:
# (offset, size) in an object, (variable, offset) in DGROUP.
DOS_FIELDS = {
    'AreaItemFinder.referent': (0, 2), 'AreaItemFinder.vptr': (2, 2),
    'AreaItemFinder.left': (0x26, 2), 'AreaItemFinder.top': (0x28, 2), 'AreaItemFinder.right': (0x2A, 2),
    'AreaItemFinder.bottom': (0x2C, 2), 'AreaItemFinder.curX': (0x2E, 2), 'AreaItemFinder.curY': (0x30, 2),
    'GlobalTypes.typeFlags': ('GlobalTypes', 4),
}

# A class with a vtable: one of its virtual functions, and that function's offset in the table.
DOS_VTABLES = {'AreaItemFinder': ('AreaItemFinder::inArea', 4)}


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
CALLS = {
    'CollisionBuffer::surfaceFlags': (['word@'], lambda side, w: mix(w, 1) & 0x3F),
    'CollisionBuffer::volumeFlags': (['word@'], lambda side, w: mix(w, 2) & 0x7F),
    'MotionTracker::collision': (['ptr', 'w', 'w', 'w', 'w', 'b'], lambda side, *a: 0),
    'AreaItemFinder::gotoNextList': (['ptr'], next_list),
    'ItemFinder::meetsSearchCriteria': (['ptr'], lambda side, f: mix(side.get(f, 'AreaItemFinder.referent')) % 3 == 0),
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
    'RandInt': seeded(), 'Ultima5Random': seeded('a', 'b'), 'PseudoRandom': seeded('n'), 'GetRandomSeed': seeded(result='l'),
    'GETCOLORBANKRGB': palette(True), 'SETCOLORBANKRGB': palette(True), 'SETCOLORRGB': palette(False),
    'MoveScreenDownLeft': scroll('x', 'y'), 'MoveScreenDownRight': scroll('x', 'y'),
}
