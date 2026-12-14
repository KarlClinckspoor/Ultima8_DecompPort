"""The inputs tools/asmtest.py gives each assembly routine: CASES maps a routine's name to a function
of a random.Random that makes one Case. Sizes and corners stay what a caller can pass: the originals
do not check them all, and count through 65536 where DOS would have faulted."""
import struct
from asmtest import Case, P, S, Vport, W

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
    from asmtest import L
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
    'MoveScreenDownLeft': scroll('x', 'y'), 'MoveScreenDownRight': scroll('x', 'y'),
}
