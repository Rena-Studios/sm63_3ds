"""Renders the layers of a room from the original SM63 XFL project to PNG.

usage: xflrender.py <xfl_dir> <out_dir> <room>
   eg: xflrender.py Super-Mario-63/Super_Mario_63_2010 out/1-1 1-1
"""
import struct, zlib
import sys, os, re, glob, json, math
from lxml import etree
import cairo
import flashfilters as FF

NS = '{http://ns.adobe.com/xfl/2008/}'
GRAD_HALF = 819.2  # Flash gradients span 32768 twips

# Library folders holding game objects rather than scenery
ENTITY_PREFIXES = ('Enemies/', 'Char/', 'Course Items-PL/In-course Items/')
ENTITY_NAMES = ('Coded Sign', '8-1 Bobbing PL', '8-1 Bobbing Pole')


def norm(name):
    return '/'.join(s.strip() for s in name.split('/'))


class XFL:
    def __init__(self, root):
        self.root = root
        self.symbols = {}   # name -> xml path
        self.linkage = {}   # linkage id -> name
        self.bitmaps = {}   # name -> png path
        self.dats = {}      # name -> the bitmap's data in bin/ (Media N.dat)
        self.cache = {}
        self.imgcache = {}
        self.missing = set()
        self.warnings = {}
        for f in glob.glob(os.path.join(root, 'LIBRARY', '**', '*.xml'), recursive=True):
            with open(f, 'rb') as fh:
                head = fh.read(2000).decode('utf-8', 'ignore')
            m = re.search(r'<DOMSymbolItem[^>]*?\bname=(?:"([^"]*)"|\'([^\']*)\')', head)
            if not m:
                continue
            name = norm(etree.fromstring(('<a n="%s"/>' % (m.group(1) if m.group(1) is not None else m.group(2).replace('"', '&quot;'))).encode()).get('n'))
            self.symbols[name] = f
            l = re.search(r'linkageIdentifier="([^"]*)"', head)
            if l:
                self.linkage[l.group(1)] = name
        doc = etree.parse(os.path.join(root, 'DOMDocument.xml'))
        for b in doc.iter(NS + 'DOMBitmapItem'):
            n = norm(b.get('name'))
            # exported PNGs follow the href path, where commas are written as &#044
            href = norm(os.path.splitext(b.get('href') or b.get('name'))[0])
            cands = [os.path.join(root, 'LIBRARY', href + '.png'), os.path.join(root, 'LIBRARY', n + '.png')]
            self.bitmaps[n] = next((c for c in cands if os.path.exists(c)), cands[0])
            if b.get('bitmapDataHRef'):
                self.dats[n] = os.path.join(root, 'bin', b.get('bitmapDataHRef'))

    def warn(self, k):
        self.warnings[k] = self.warnings.get(k, 0) + 1

    def symbol(self, name):
        if name not in self.cache:
            self.cache[name] = etree.parse(self.symbols[name]).getroot()
        return self.cache[name]

    def image(self, name):
        if name not in self.imgcache:
            p = self.bitmaps.get(name)
            if p and os.path.exists(p):
                img = cairo.ImageSurface.create_from_png(p)
                # a few exported PNGs came out empty (the castle's roof tile):
                # read the bitmap from Flash's own data instead
                if self.dats.get(name) and not any(img.get_data()[3::4]):
                    # without it the picture would be left out, and nobody told
                    if not os.path.exists(self.dats[name]):
                        raise SystemExit('%s is empty and %s is not there: get the whole bin/ of the original' % (p, self.dats[name]))
                    img = read_dat(self.dats[name]) or img
                self.imgcache[name] = img
            else:
                self.missing.add(name)
                self.imgcache[name] = None
        return self.imgcache[name]


def read_dat(path):
    """A lossless bitmap in Flash's bin/Media N.dat: 03 03 (a palette) or
    03 05 (32-bit ARGB), its size, then zlib data in chunks of u16 length"""
    d = open(path, 'rb').read()
    kind, stride, w, h = struct.unpack_from('<HHHH', d, 0)
    i = 2 + 6 + 16 + 1
    pal = None
    if kind == 0x0303:
        n = struct.unpack_from('<H', d, i)[0]
        i += 2
        pal = [tuple(d[i + 4 * k:i + 4 * k + 4]) for k in range(n)]  # A, R, G, B
        i += 4 * n
    elif kind != 0x0503:
        return None
    data = b''
    while i + 2 <= len(d):
        if d[i:i + 2] in (b'\x02\x00',) and d[i + 2:i + 3] == b'\x78':
            break
        i += 1
    while i + 2 <= len(d):
        n = struct.unpack_from('<H', d, i)[0]
        i += 2
        if n == 0:
            break
        data += d[i:i + n]
        i += n
    raw = zlib.decompress(data)
    out = bytearray(w * h * 4)
    for y in range(h):
        for x in range(w):
            if pal is not None:
                a, r, g, b = pal[raw[y * stride + x]]
            else:
                a, r, g, b = raw[y * stride + 4 * x:y * stride + 4 * x + 4]
            # cairo: premultiplied, B G R A in memory
            out[(y * w + x) * 4:(y * w + x) * 4 + 4] = bytes((b * a // 255, g * a // 255, r * a // 255, a))
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, w, h)
    st = surf.get_stride()
    buf = surf.get_data()
    for y in range(h):
        buf[y * st:y * st + w * 4] = bytes(out[y * w * 4:(y + 1) * w * 4])
    surf.mark_dirty()
    return surf


def parse_num(tok):
    if tok.startswith('#'):
        ip, _, fp = tok[1:].partition('.')
        v = int(ip, 16)
        bits = 32 if len(ip) > 6 else 24  # usually signed 24-bit
        if v >= 1 << (bits - 1):
            v -= 1 << bits
        return v + (int(fp, 16) / 256.0 if fp else 0)
    return float(tok)


TOK = re.compile(r'[!|\[/\]]|S\d+|#[0-9A-Fa-f]+(?:\.[0-9A-Fa-f]+)?|-?\d+(?:\.\d+)?(?:e-?\d+)?')


def parse_edges(s):
    """XFL edge string -> list of line/quadratic segments, in pixels."""
    toks = TOK.findall(s)
    segs = []
    i = 0
    cur = None
    while i < len(toks):
        t = toks[i]
        if t == '!':
            cur = (parse_num(toks[i+1]) / 20, parse_num(toks[i+2]) / 20); i += 3
        elif t in ('|', '/'):
            p = (parse_num(toks[i+1]) / 20, parse_num(toks[i+2]) / 20); i += 3
            segs.append(('L', cur, p)); cur = p
        elif t in ('[', ']'):
            c = (parse_num(toks[i+1]) / 20, parse_num(toks[i+2]) / 20)
            p = (parse_num(toks[i+3]) / 20, parse_num(toks[i+4]) / 20); i += 5
            segs.append(('Q', cur, c, p)); cur = p
        else:
            i += 1  # style markers (S1...)
    return segs


def add_segs(ctx, segs):
    last = None
    for s in segs:
        p0 = s[1]
        if last is None or abs(last[0]-p0[0]) > 1e-6 or abs(last[1]-p0[1]) > 1e-6:
            ctx.move_to(*p0)
        if s[0] == 'L':
            ctx.line_to(*s[2]); last = s[2]
        else:
            c, p = s[2], s[3]
            ctx.curve_to(p0[0] + 2/3*(c[0]-p0[0]), p0[1] + 2/3*(c[1]-p0[1]),
                         p[0] + 2/3*(c[0]-p[0]), p[1] + 2/3*(c[1]-p[1]), p[0], p[1])
            last = p


def chain(segs):
    """Joins a fill's edges into closed loops. Flash stores the edges of a
    region in any order and direction (the fill can be on either side), so
    they are linked end to start, turning them around when needed."""
    key = lambda p: (round(p[0], 2), round(p[1], 2))
    rev = lambda s: ('L', s[2], s[1]) if s[0] == 'L' else ('Q', s[3], s[2], s[1])
    end = lambda s: s[-1]
    left = list(segs)
    starts = {}
    for i, s in enumerate(left):
        starts.setdefault(key(s[1]), []).append(i)
        starts.setdefault(key(end(s)), []).append(i)
    used = [False] * len(left)
    loops = []
    for i in range(len(left)):
        if used[i]:
            continue
        used[i] = True
        loop = [left[i]]
        first = key(left[i][1])
        while key(end(loop[-1])) != first:
            k = key(end(loop[-1]))
            nxt = next((j for j in starts.get(k, ()) if not used[j]), None)
            if nxt is None:
                break
            used[nxt] = True
            s = left[nxt]
            loop.append(s if key(s[1]) == k else rev(s))
        loops.append(loop)
    return loops


def matrix_of(el, scale=1.0):
    m = el.find(NS + 'matrix/' + NS + 'Matrix')
    if m is None:
        return cairo.Matrix()
    g = lambda k, d: float(m.get(k, d))
    return cairo.Matrix(g('a', 1)/scale, g('b', 0)/scale, g('c', 0)/scale, g('d', 1)/scale, g('tx', 0), g('ty', 0))


def color_transform(col, xfl):
    """Flash color transform -> (alpha, tint) where tint is (r, g, b, amount) or None."""
    g = lambda k, d=0.0: float(col.get(k, d))
    alpha = g('alphaMultiplier', 1)
    if col.get('tintMultiplier'):
        c = col.get('tintColor', '#000000')
        return alpha, (int(c[1:3], 16)/255, int(c[3:5], 16)/255, int(c[5:7], 16)/255, g('tintMultiplier'))
    if col.get('brightness'):
        b = g('brightness')
        return alpha, ((1, 1, 1, b) if b > 0 else (0, 0, 0, -b))
    mults = [g(k + 'Multiplier', 1) for k in ('red', 'green', 'blue')]
    offs = [g(k + 'Offset') for k in ('red', 'green', 'blue')]
    if any(offs) or len(set(mults)) > 1:
        # per channel: c * mult + offset, done on the pixels (see Renderer.elements)
        return alpha, ('channels', mults, offs)
    if mults[0] < 1:
        return alpha, (0, 0, 0, 1 - mults[0])
    return alpha, None


def channels(pat, mults, offs):
    """A Flash color transform (per channel multiplier and offset) applied to the
    pixels of a group (an image surface): False if the group isn't one"""
    try:
        surf = pat.get_surface()
    except Exception:
        return False
    if not isinstance(surf, cairo.ImageSurface) or surf.get_format() != cairo.FORMAT_ARGB32:
        return False
    import numpy as np
    surf.flush()
    w, h, st = surf.get_width(), surf.get_height(), surf.get_stride()
    a = np.ndarray((h, st // 4, 4), dtype=np.uint8, buffer=surf.get_data())[:, :w]
    al = a[..., 3].astype(np.float32)
    on = al > 0
    for c, (m, o) in zip((2, 1, 0), zip(mults, offs)):  # BGRA, premultiplied
        v = np.where(on, a[..., c] * 255.0 / np.maximum(al, 1), 0)
        v = np.clip(v * m + o, 0, 255)
        a[..., c] = np.where(on, v * al / 255.0, 0).astype(np.uint8)
    surf.mark_dirty()
    return True


RASTER_DENSITY = 2.0  # pixels a unit for the groups of a recording made into pixels


def rasterized(pat):
    """A group popped from a recording surface (export_anim.py's pieces) made into
    pixels, RASTER_DENSITY a unit, so its colours can be changed (adjust_pixels,
    channels); other groups as they are"""
    try:
        surf = pat.get_surface()
    except Exception:
        return pat
    if not isinstance(surf, cairo.RecordingSurface):
        return pat
    ex, ey, ew, eh = surf.ink_extents()
    if ew <= 0 or eh <= 0 or ew > 20000 or eh > 20000:
        return pat
    D = RASTER_DENSITY
    img = cairo.ImageSurface(cairo.FORMAT_ARGB32, int(math.ceil(ew * D)) + 2, int(math.ceil(eh * D)) + 2)
    c = cairo.Context(img)
    c.translate(1, 1); c.scale(D, D); c.translate(-ex, -ey)
    c.set_source_surface(surf, 0, 0); c.paint()
    out = cairo.SurfacePattern(img)
    out.set_matrix(pat.get_matrix().multiply(cairo.Matrix(D, 0, 0, D, 1 - ex * D, 1 - ey * D)))
    out.set_filter(cairo.FILTER_GOOD)
    return out


def adjust_pixels(pat, flt):
    """Flash's AdjustColorFilter (brightness, contrast, saturation, hue) applied to
    the pixels of a group, as adjust_color.py does: False if the group isn't one"""
    try:
        surf = pat.get_surface()
    except Exception:
        return False
    if not isinstance(surf, cairo.ImageSurface) or surf.get_format() != cairo.FORMAT_ARGB32:
        return False
    import numpy as np
    import adjust_color as AC
    g = lambda k: float(flt.get(k, 0))
    m = AC.adjust_matrix(g('brightness'), g('contrast'), g('saturation'), g('hue'))
    surf.flush()
    w, h, st = surf.get_width(), surf.get_height(), surf.get_stride()
    a = np.ndarray((h, st // 4, 4), dtype=np.uint8, buffer=surf.get_data())[:, :w]
    al = a[..., 3].astype(np.float32)
    on = al > 0
    rgb = np.stack([a[..., 2], a[..., 1], a[..., 0]], -1).astype(np.float32) * 255.0 / np.maximum(al, 1)[..., None]
    out = np.clip(rgb @ m[:3, :3].T + m[:3, 4], 0, 255) * (al / 255.0)[..., None]
    for c, k in ((2, 0), (1, 1), (0, 2)):  # BGRA, premultiplied
        a[..., c] = np.where(on, out[..., k], 0).astype(np.uint8)
    surf.mark_dirty()
    return True


def color_rgba(el):
    c = el.get('color', '#000000')
    a = float(el.get('alpha', 1))
    return int(c[1:3], 16)/255, int(c[3:5], 16)/255, int(c[5:7], 16)/255, a


# objects the game knows (doors, paintings...) that are also part of the scenery:
# drawn into the room's pictures as well as listed (the doors are drawn by the game: doors.c)
DRAWN_ENTITIES = ('Princess Peaches Castle Code', 'Star Door', '/Paintings/',
                  '9-01 Painting',
                  # the tutorial's scenery, in clips with code (their colors follow TotalStars, see world.c)
                  'Course Clips/8 - Storyline Stars/8 - Tutorials/',
                  # (C-5's trap door to 8-E2-1 is drawn by castlefx.c: it opens under Mario)
                  # 8-E2-1: the pipe to 8-E2-2 and the mesh under it (C-8's pipe,
                  # there with BowserKey3 only, was exported before this)
                  'Green WarpPipe', 'Metal Mesh 1',
                  # 4-9, 4-11: piles of books, scenery with code (a colour at random)
                  'Mutant/Giant Book ',
                  # 5-1: the dark castles behind (a clip with a stop()); its water arches are lavaland.c's
                  # (export_arch51.py)
                  '5-1 Back GraFX Dark Brick',
                  # 5-5: a mesh (its frame 1 with _quality "HIGH")
                  'Metal Mesh 2')
# the same in one room only: 7-2's pipe to 7-6 (its frame 0 needs Star[41],
# Bowser's first fight, long done by then; the Castle's one is castlefx.c's)
DRAWN_IN_ROOM = {'7-2': ('Castle Grounds Warpipe',),
                 # 9-08: the castles behind (a bobbing platform with code is in it: drawn still)
                 '9-08': ('9-08 Kamek BG',),
                 # 9-04: the clouds of the FrontGFX (a random size each)
                 '9-04': ('Cloud PLatform Clip 1',),
                 # 8-1: Bowser's castle behind (bobbing platforms with code are in it: drawn still)
                 '8-1': ('8-1-1 Castle Tint',),
                 # C-O: the castle seen from behind (its flags have code: gotoAndPlay(random(8) + 1))
                 'C-O': ('Castle Back View (Vectors)',)}
ROOM = None  # the room being rendered (main)
# scenery that moves by itself, left out of the room's pictures: decor.c draws it
# (tools/export_decor.py). The castle's flags ("Castle Flag Animation")
ANIMATED_IN_ROOM = {'Castle': ('Castle Flag Animation',), 'C-O': ('Castle Flag Animation',)}
# clips that go to a random frame: gotoAndStop(random(n) + 1). The port draws one
# picked by where they are (the same every time)
RANDOM_FRAMES = {'Giant Book 1': 6, 'Giant Book 2': 5, 'Giant Book 3': 4, 'Cloud PLatform Clip 1': 3}
# clips that go to another frame by code in the game: "if (_root.Cinema !== true)
# nextFrame()" (frame 0, with a warp pipe, is for the intro movie)
CLIP_FRAMES = {'8-E1-1 Color Front GFX': 1}
# Bowser's castle escape (BC-1 to BC-3): platforms that turn and fall by their
# own onClipEvent(enterFrame), a copy in Platforms (the ground) and one in
# BackGFX or FrontGFX (the picture). Left out of the rooms' tiles and masks:
# tools/export_bcplat.py and source/bcplat.c move them
SCRIPTED_PLATFORMS = ('BC-1 Falling PL 1', 'BC - Falling PL 3', 'BC - Falling PL Small',
                      'BC - Falling PL Small 2', 'BC 1 Touch n drop n rotate',
                      'BC-2FallingPL2', 'BC-2FallingPL2 Ground', 'BC-2FallingPL3',
                      'BC-2 ConveyerRock 1', 'BC-2 ConveyerRock 2', 'BC-2 ConveyorRock 3',
                      'BC-2 ConveyorRock 4', 'BC-2 Falling PL1', 'BC-3 Falling PLatform12',
                      'BC-3 Falling PLatform2', 'BC-3 Falling Platform 3',
                      # 8-10-b: the grey blocks that follow the sinking platforms (lavaland.c)
                      '8-10-bBlock', '8-10-bBlock 2')
# parts of those that only show now and then
NOT_DRAWN = ('Toad Button Z', 'hitTest Box', 'Cinema Toad',
             '8-E1-1 Warppipe Remove')  # sinks into the ground when the room starts (world.c)


# static texts drawn in another language: the text (lines joined with '\n') -> its translation,
# or (translation, size factor)
TRANSLATE = {}
# a translated centred text is centred on the English lines it replaces (the
# middle of their block, or of a field that doesn't grow with its text, and of
# their height); otherwise it starts where they did
TRANSLATE_CENTRE = [False]


def centre_shift(en_lines, lines, adv, field=None):
    """(x shift of each line, y shift) that put the lines on the middle of en_lines
    (of the field, when it is that wide)"""
    width = lambda line: sum(adv(w[0], w[1], w[2], w[4]) for w in line)
    height = lambda ls: sum(max([w[1] for w in l] or [12]) * 1.117 + 2 for l in ls)
    block = field or max(width(l) for l in en_lines)
    return [(block - width(l)) / 2 for l in lines], (height(en_lines) - height(lines)) / 2


class Renderer:
    def __init__(self, xfl, mask_mode=False, skip_entities=True, skip_names=(), nearest=False, play_clips=False):
        self.x = xfl
        self.mask = mask_mode
        self.skip_entities = skip_entities
        self.skip_names = skip_names  # symbols never drawn (eg. wing cap wings on Mario)
        self.nearest = nearest        # pixel art sprites: no smoothing
        self.entities = []
        self.override = {}            # element -> tweened matrix
        self.elapsed = 0              # frames since the current keyframe, for graphic symbols
        self.play_clips = play_clips  # movie clips play from their keyframe too (once, no loop; 'loop': over and over;
                                      # 'flash': over and over, and on through the keyframes that keep the
                                      # same instance in Flash, see tween_start)
        self.clip_elapsed = 0         # frames since the instance was placed, for 'flash'
        self.clip_offset = 0          # 'flash': frames the clips have played before (a clip seen later on)
        self.texts = False            # draw static texts (Liberation Sans for Arial), see text()
        self.hard_bitmaps = False     # bitmap edges not smoothed, like Flash: two side by side leave no seam
        self.flash_filters = False    # draw the instances' filters (glow, bevel...), see flashfilters.py
        self.text_layout = False      # texts: from the field's left, centred lines centred (not done before)

    def fill_source(self, ctx, fs):
        if self.mask:
            ctx.set_source_rgba(1, 1, 1, 1); return
        child = fs[0]
        tag = child.tag.replace(NS, '')
        if tag == 'SolidColor':
            ctx.set_source_rgba(*color_rgba(child))
        elif tag in ('LinearGradient', 'RadialGradient'):
            if tag == 'LinearGradient':
                pat = cairo.LinearGradient(-GRAD_HALF, 0, GRAD_HALF, 0)
            else:
                fp = float(child.get('focalPointRatio', 0)) * GRAD_HALF
                pat = cairo.RadialGradient(fp, 0, 0, 0, 0, GRAD_HALF)
            for e in child.iter(NS + 'GradientEntry'):
                pat.add_color_stop_rgba(float(e.get('ratio', 0)), *color_rgba(e))
            m = matrix_of(child); m.invert(); pat.set_matrix(m)
            pat.set_extend(cairo.EXTEND_PAD)
            ctx.set_source(pat)
        elif tag == 'BitmapFill':
            img = self.x.image(norm(child.get('bitmapPath')))
            if img is None:
                ctx.set_source_rgba(1, 0, 1, 0.5); return
            pat = cairo.SurfacePattern(img)
            m = matrix_of(child, scale=20.0); m.invert(); pat.set_matrix(m)
            pat.set_extend(cairo.EXTEND_PAD if child.get('bitmapIsClipped') == 'true' else cairo.EXTEND_REPEAT)
            ctx.set_source(pat)
        else:
            self.x.warn('fill:' + tag)
            ctx.set_source_rgba(1, 0, 1, 1)

    def shape(self, ctx, sh):
        ctx.save()
        ctx.transform(self.override.get(sh) or matrix_of(sh))
        fills = {f.get('index'): f for f in sh.iter(NS + 'FillStyle')}
        strokes = {s.get('index'): s for s in sh.iter(NS + 'StrokeStyle')}
        by_fill, by_stroke = {}, {}
        for e in sh.iter(NS + 'Edge'):
            ed = e.get('edges')
            if not ed:
                continue
            segs = parse_edges(ed)
            for k in ('fillStyle0', 'fillStyle1'):
                if e.get(k):
                    by_fill.setdefault(e.get(k), []).append(segs)
            if e.get('strokeStyle'):
                by_stroke.setdefault(e.get('strokeStyle'), []).append(segs)
        ctx.set_fill_rule(cairo.FILL_RULE_EVEN_ODD)
        for idx in sorted(by_fill, key=int):
            if idx not in fills:
                continue
            ctx.new_path()
            for loop in chain([sg for segs in by_fill[idx] for sg in segs]):
                add_segs(ctx, loop)
                ctx.close_path()
            self.fill_source(ctx, fills[idx])
            ctx.fill()
        if not self.mask:  # collision only cares about fills
            for idx in sorted(by_stroke, key=int):
                st = strokes.get(idx)
                if st is None:
                    continue
                stroke = st[0]
                ctx.new_path()
                for segs in by_stroke[idx]:
                    add_segs(ctx, segs)
                ctx.set_line_width(max(float(stroke.get('weight', 1)), 0.5))
                ctx.set_line_cap(cairo.LINE_CAP_ROUND); ctx.set_line_join(cairo.LINE_JOIN_ROUND)
                if stroke.tag == NS + 'DashedStroke':  # dashes, then gaps (6 and 6 by default)
                    ctx.set_line_cap(cairo.LINE_CAP_BUTT)
                    ctx.set_dash([float(stroke.get('dash1', 6)), float(stroke.get('dash2', 6))])
                else:
                    ctx.set_dash([])
                f = stroke.find(NS + 'fill')
                if f is not None and len(f):
                    self.fill_source(ctx, f)
                ctx.stroke()
        ctx.restore()

    def is_entity(self, name):
        if name.startswith(ENTITY_PREFIXES) or any(n in name for n in ENTITY_NAMES):
            return True
        # anything with code attached is a game object, not scenery
        return name in self.x.symbols and self.x.symbol(name).find('.//' + NS + 'script') is not None

    def elements(self, ctx, els, path):
        for el in els:
            tag = el.tag.replace(NS, '')
            if tag == 'DOMShape':
                self.shape(ctx, el)
            elif tag == 'DOMGroup':
                # group members are stored in the parent's space, the group matrix is only informative
                mem = el.find(NS + 'members')
                if mem is not None:
                    self.elements(ctx, mem, path)
            elif tag == 'DOMBitmapInstance':
                if self.mask:
                    continue
                img = self.x.image(norm(el.get('libraryItemName')))
                if img is None:
                    continue
                ctx.save(); ctx.transform(self.override.get(el) or matrix_of(el))
                ctx.set_source_surface(img, 0, 0)
                if self.nearest:
                    ctx.get_source().set_filter(cairo.FILTER_NEAREST)
                if self.hard_bitmaps:
                    ctx.get_source().set_extend(cairo.EXTEND_PAD)
                    ctx.set_antialias(cairo.ANTIALIAS_NONE)
                    ctx.rectangle(0, 0, img.get_width(), img.get_height())
                    ctx.fill()
                else:
                    ctx.paint()
                ctx.restore()
            elif tag == 'DOMSymbolInstance':
                name = norm(el.get('libraryItemName'))
                drawn = False
                if any(n in name for n in self.skip_names):
                    continue
                if any(n in name for n in ANIMATED_IN_ROOM.get(ROOM, ())):
                    continue  # animated by the game (decor.c, tools/export_decor.py)
                m = self.override.get(el) or matrix_of(el)
                script = ''.join(el.itertext()) if el.find(NS + 'Actionscript') is not None else ''
                unseen = re.search(r'_visible\s*=\s*false', script) and 'Toad Main Clip' not in name  # a Toad hiding itself later
                hidden = unseen or name == 'Xtra/Blank Movieclip'
                if self.skip_entities and hidden:
                    # invisible trigger (warp etc.), keep its full transform so its area can be rebuilt
                    full = cairo.Matrix.multiply(m, ctx.get_matrix())
                    sx, sy, ox, oy = self.origin
                    self.entities.append({'type': name, 'instance': el.get('name'), 'zone': True,
                                          'x': round(full.x0 / sx + ox, 2), 'y': round(full.y0 / sy + oy, 2),
                                          'm': [round(v / sx, 4) for v in (full.xx, full.yx, full.xy, full.yy)]})
                    if script:
                        self.entities[-1]['script'] = script
                    continue
                if unseen and not self.skip_entities and not self.mask:
                    # onClipEvent(load) { _visible = false; } inside a drawn entity (a painting's
                    # hitTest "box"): never seen in the game
                    continue
                if self.skip_entities and name.split('/')[-1] in SCRIPTED_PLATFORMS and 'enterFrame' in script \
                        and not path[0].endswith('CloseBG'):  # (they turn in the background too: drawn still)
                    continue
                if self.skip_entities and 'M2-3WaterLevel' in script and 'removeMovieClip' in script:
                    # M2-3's arrows that fade out as the water rises: drawn by the game (lavaland.c)
                    continue
                if self.skip_entities and self.is_entity(name):
                    x, y = ctx.user_to_device(m.x0, m.y0)
                    sx, sy, ox, oy = self.origin
                    ent = {'type': name, 'instance': el.get('name'),
                           'x': round(x / sx + ox, 2), 'y': round(y / sy + oy, 2),
                           'm': [round(v, 4) for v in (m.xx, m.yx, m.xy, m.yy)]}
                    code = el.find(NS + 'Actionscript/' + NS + 'script')
                    if code is not None and code.text:
                        ent['script'] = code.text  # onClipEvent(load) settings, like a sign's message
                    col = el.find(NS + 'color/' + NS + 'Color')
                    if col is not None:
                        ent['color'] = dict(col.attrib)  # its colour transform
                    flt = el.find(NS + 'filters')
                    if flt is not None and len(flt):
                        ent['filters'] = [(f.tag.replace(NS, ''), dict(f.attrib)) for f in flt]
                    self.entities.append(ent)
                    if self.mask or not any(d in name for d in DRAWN_ENTITIES + DRAWN_IN_ROOM.get(ROOM, ())):
                        continue
                    drawn = True
                if name not in self.x.symbols:
                    self.x.warn('missing symbol'); continue
                fl = self.filter_list(el)
                if fl:
                    pm = ctx.get_matrix()
                    px = math.sqrt(abs(pm.xx * pm.yy - pm.xy * pm.yx))
                    ctx.push_group()
                ctx.save(); ctx.transform(m)
                alpha, tint = 1.0, None
                col = el.find(NS + 'color/' + NS + 'Color')
                if col is not None and not self.mask:
                    alpha, tint = color_transform(col, self.x)
                frame = 0
                if el.get('symbolType') == 'graphic':
                    frame = int(el.get('firstFrame', 0))
                    if el.get('loop') != 'single frame':
                        frame += self.elapsed
                        n = symbol_length(self.x, name)
                        frame = frame % n if el.get('loop', 'loop') == 'loop' else min(frame, n - 1)
                elif self.play_clips == 'flash':
                    frame = (self.clip_elapsed + self.clip_offset) % symbol_length(self.x, name)
                elif self.play_clips == 'loop':
                    frame = self.elapsed % symbol_length(self.x, name)
                elif self.play_clips:
                    frame = min(self.elapsed, symbol_length(self.x, name) - 1)
                elif self.skip_entities and name.split('/')[-1] in CLIP_FRAMES and not self.mask:  # rooms only
                    frame = CLIP_FRAMES[name.split('/')[-1]]
                elif name.split('/')[-1] in RANDOM_FRAMES and not self.mask:
                    frame = int(abs(m.x0 * 7 + m.y0 * 13)) % RANDOM_FRAMES[name.split('/')[-1]]
                adj = el.find(NS + 'filters/' + NS + 'AdjustColorFilter')
                if fl:
                    adj = None  # done with the other filters, in their order
                if adj is not None and (self.mask or not any(adj.get(k) for k in ('brightness', 'contrast', 'saturation', 'hue'))):
                    adj = None
                if adj is not None:
                    ctx.push_group()
                if alpha < 1 or tint:
                    ctx.push_group()
                if drawn:
                    # its insides are scenery too, not objects
                    keep, self.skip_entities = self.skip_entities, False
                    self.symbol(ctx, name, frame, path + [name])
                    self.skip_entities = keep
                elif not (not self.skip_entities and any(n in name for n in NOT_DRAWN) and path and any(any(d in p for d in DRAWN_ENTITIES) for p in path)):
                    self.symbol(ctx, name, frame, path + [name])
                if alpha < 1 or tint:
                    if tint and tint[0] == 'channels':
                        pat = rasterized(ctx.pop_group())
                        if not channels(pat, tint[1], tint[2]):
                            self.x.warn('color transform approximated')
                        ctx.set_source(pat); ctx.paint_with_alpha(alpha)
                        if adj is not None:
                            self.adjusted(ctx, adj)
                        ctx.restore()
                        if fl:
                            self.filtered(ctx, fl, px)
                        continue
                    if tint:
                        # blend towards the tint color while keeping the drawn alpha
                        ctx.save()
                        ctx.set_operator(cairo.OPERATOR_ATOP)
                        ctx.set_source_rgba(*tint)
                        ctx.paint()
                        ctx.restore()
                    ctx.pop_group_to_source(); ctx.paint_with_alpha(alpha)
                if adj is not None:
                    self.adjusted(ctx, adj)
                ctx.restore()
                if fl:
                    self.filtered(ctx, fl, px)
            elif tag in ('DOMStaticText', 'DOMDynamicText', 'DOMInputText'):
                if self.texts and not self.mask:
                    fl = self.filter_list(el)
                    if fl:
                        pm = ctx.get_matrix()
                        px = math.sqrt(abs(pm.xx * pm.yy - pm.xy * pm.yx))
                        ctx.push_group()
                    self.text(ctx, el, outline=not fl)
                    if fl:
                        self.filtered(ctx, fl, px)
                else:
                    self.x.warn('text ignored')
            else:
                self.x.warn('element:' + tag)

    def filter_list(self, el):
        """The filters of an element drawn with flashfilters.py: [(kind, attributes)]"""
        if not self.flash_filters or self.mask:
            return []
        fe = el.find(NS + 'filters')
        if fe is None:
            return []
        out = []
        for f in fe:
            k = f.tag.replace(NS, '')
            if k in FF.KINDS and f.get('isEnabled') != 'false':
                out.append((k, dict(f.attrib)))
        return out if any(k != 'AdjustColorFilter' for k, a in out) else []

    def filtered(self, ctx, fl, px):
        """The group pushed for an element's filters: made into pixels (device
        pixels, with room for the glows), filtered, then drawn"""
        import numpy as np
        pat = ctx.pop_group()
        surf = pat.get_surface()
        ex, ey, ew, eh = surf.ink_extents()
        if ew <= 0 or eh <= 0 or ew > 20000 or eh > 20000:
            return
        pad = FF.margin(fl, px)
        x0, y0 = math.floor(ex) - pad, math.floor(ey) - pad
        w, h = math.ceil(ex + ew) + pad - x0, math.ceil(ey + eh) + pad - y0
        img = cairo.ImageSurface(cairo.FORMAT_ARGB32, w, h)
        c = cairo.Context(img)
        c.set_source_surface(surf, -x0, -y0)
        c.paint()
        img.flush()
        st = img.get_stride()
        a = np.ndarray((h, st // 4, 4), dtype=np.uint8, buffer=img.get_data())[:, :w]
        f = a[..., [2, 1, 0, 3]].astype(np.float32) / 255
        f = FF.apply(f, fl, px)
        q = (np.clip(f[..., [2, 1, 0, 3]], 0, 1) * 255 + 0.5).astype(np.uint8)
        ys, xs = np.nonzero(q[..., 3])
        if not len(ys):
            return
        cy0, cy1, cx0, cx1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
        w, h = int(cx1 - cx0), int(cy1 - cy0)
        img = cairo.ImageSurface(cairo.FORMAT_ARGB32, w, h)
        st = img.get_stride()
        np.ndarray((h, st // 4, 4), dtype=np.uint8, buffer=img.get_data())[:, :w] = q[cy0:cy1, cx0:cx1]
        img.mark_dirty()
        x0, y0 = x0 + int(cx0), y0 + int(cy0)
        out = cairo.SurfacePattern(img)
        out.set_matrix(pat.get_matrix().multiply(cairo.Matrix(1, 0, 0, 1, -x0, -y0)))
        ctx.save()
        ctx.set_source(out)
        ctx.paint()
        ctx.restore()

    def adjusted(self, ctx, adj):
        """The group pushed for an AdjustColorFilter: its pixels changed, then drawn"""
        pat = rasterized(ctx.pop_group())
        if not adjust_pixels(pat, adj):
            self.x.warn('AdjustColorFilter ignored')
        ctx.set_source(pat)
        ctx.paint()

    def text(self, ctx, el, outline=True):
        """A text field: its runs word-wrapped in the field's width, left aligned,
        with Flash's 2 pixel gutter. A black GlowFilter becomes an outline."""
        ctx.save()
        ctx.transform(self.override.get(el) or matrix_of(el))
        width = float(el.get('width', 1000))
        if el.get('autoExpand') == 'true':  # the field grows with its text: no wrapping
            width = 1e9
        runs = list(el.iter(NS + 'DOMTextRun'))
        translated = False
        whole = ''.join(r.findtext(NS + 'characters') or '' for r in runs).replace('\r', '\n')
        if whole in TRANSLATE and runs and isinstance(TRANSLATE[whole], list):
            # another language, run by run: [(text, bold, size factor)], the first one's look
            import copy
            new = []
            for t, bold, k in TRANSLATE[whole]:
                run = copy.deepcopy(runs[0])
                run.find(NS + 'characters').text = t
                a = run.find(NS + 'textAttrs/' + NS + 'DOMTextAttrs')
                if a is not None:
                    a.set('face', 'Arial-BoldMT' if bold else 'ArialMT')
                    if k != 1:
                        a.set('size', '%g' % (float(a.get('size', 12)) * k))
                new.append(run)
            runs = new
            translated = True
        elif whole in TRANSLATE and runs:
            # another language (retext.py): one run, the first one's look
            import copy
            run = copy.deepcopy(runs[0])
            t = TRANSLATE[whole]
            # (text, k): the text k times as big, for a translation longer than the room
            t, k = t if isinstance(t, tuple) else (t, 1)
            run.find(NS + 'characters').text = t
            a = run.find(NS + 'textAttrs/' + NS + 'DOMTextAttrs')
            if a is not None and k != 1:
                a.set('size', '%g' % (float(a.get('size', 12)) * k))
            runs = [run]
            translated = True
        glow = None
        for f in (el.iter(NS + 'GlowFilter') if outline else ()):
            if f.get('color', '#FF0000') == '#000000' and float(f.get('strength', 1)) > 0:
                glow = float(f.get('blurX', 6))

        def font(size, bold):
            ctx.select_font_face('Liberation Sans', cairo.FONT_SLANT_NORMAL,
                                 cairo.FONT_WEIGHT_BOLD if bold else cairo.FONT_WEIGHT_NORMAL)
            ctx.set_font_size(size)

        def adv(w, size, bold, sp):
            font(size, bold)
            return ctx.text_extents(w).x_advance + sp * len(w)

        def make_lines(runs):
            words = []  # (text, size, bold, rgba, spacing); '\n' breaks the line
            for run in runs:
                a = run.find(NS + 'textAttrs/' + NS + 'DOMTextAttrs')
                chars = run.findtext(NS + 'characters') or ''
                size = float(a.get('size', 12)) if a is not None else 12
                face = a.get('face', '') if a is not None else ''
                c = a.get('fillColor', '#000000') if a is not None else '#000000'
                rgba = (int(c[1:3], 16) / 255, int(c[3:5], 16) / 255, int(c[5:7], 16) / 255, float(a.get('alpha', 1)) if a is not None else 1)
                sp = float(a.get('letterSpacing', 0)) if a is not None else 0
                for k, line in enumerate(chars.replace('\r', '\n').split('\n')):
                    if k:
                        words.append(('\n', size, False, rgba, sp))
                    for w in re.split(r'( )', line):
                        if w:
                            words.append((w, size, 'Bold' in face, rgba, sp))
            lines, cur, x = [], [], 0
            for w in words:
                if w[0] == '\n':
                    lines.append(cur); cur, x = [], 0; continue
                a = adv(w[0], w[1], w[2], w[4])
                if x + a > width - 4 and cur and w[0] != ' ':
                    lines.append(cur); cur, x = [], 0
                    if w[0] == ' ':
                        continue
                cur.append(w); x += a
            lines.append(cur)
            return lines

        lines = make_lines(runs)
        a0 = el.find('.//' + NS + 'DOMTextAttrs')
        if translated and TRANSLATE_CENTRE[0] and not self.text_layout and a0 is not None and a0.get('alignment') == 'center':
            # centred on the English lines, which Flash centred in their field
            en_lines = make_lines(list(el.iter(NS + 'DOMTextRun')))
            dx, dy = centre_shift(en_lines, lines, adv, None if el.get('autoExpand') == 'true' else width - 4)
        else:
            dx = dy = None
        y = 2
        left = float(el.get('left', 0)) if self.text_layout else 0
        a0 = el.find('.//' + NS + 'DOMTextAttrs')
        centred = self.text_layout and a0 is not None and a0.get('alignment') == 'center'
        if dy is not None:
            y += dy
        for n, line in enumerate(lines):
            size = max([w[1] for w in line] or [12])
            y += size * 0.905
            x = 2 + left
            if centred:
                x = left + (float(el.get('width', 0)) - sum(adv(w[0], w[1], w[2], w[4]) for w in line)) / 2
            elif dx is not None:
                x += dx[n]
            for w, sz, bold, rgba, sp in line:
                font(sz, bold)
                for ch in w:
                    ctx.move_to(x, y)
                    ctx.text_path(ch)
                    x += ctx.text_extents(ch).x_advance + sp
                if glow:
                    ctx.set_source_rgba(0, 0, 0, rgba[3])
                    ctx.set_line_width(glow * 2)
                    ctx.set_line_join(cairo.LINE_JOIN_ROUND)
                    ctx.stroke_preserve()
                ctx.set_source_rgba(*rgba)
                ctx.fill()
            y += size * 0.212 + 2
        ctx.restore()

    def symbol(self, ctx, name, frame=0, path=None):
        path = path or [name]
        if len(path) > 30:
            return
        root = self.x.symbol(name)
        layers = root.find(NS + 'timeline/' + NS + 'DOMTimeline/' + NS + 'layers')
        if layers is None:
            return
        ls = list(layers)
        # a mask layer shows its masked layers (parentLayerIndex) only where it has
        # something drawn; it is above them, so they come first here
        masking = None
        for li in reversed(range(len(ls))):
            layer = ls[li]
            lt = layer.get('layerType')
            par = layer.get('parentLayerIndex')
            masked = par is not None and ls[int(par)].get('layerType') == 'mask'
            if masked and masking is None and not self.mask:
                masking = int(par)
                ctx.push_group()
            if lt == 'mask' and masking == li:
                content = ctx.pop_group()
                masking = None
                ctx.push_group()
                n = len(self.entities)
                self.layer(ctx, layer, frame, path)
                del self.entities[n:]  # what the mask holds isn't listed
                shape = ctx.pop_group()
                ctx.save()
                ctx.set_source(content)
                ctx.mask(shape)
                ctx.restore()
                continue
            if lt in ('guide', 'folder', 'mask'):
                continue
            self.layer(ctx, layer, frame, path)
        if masking is not None:  # a mask layer that isn't there: drawn unmasked
            ctx.pop_group_to_source()
            ctx.paint()

    def layer(self, ctx, layer, frame, path):
        frames = layer.find(NS + 'frames')
        if frames is None:
            return
        frames = list(frames)
        for k, fr in enumerate(frames):
            i = int(fr.get('index', 0)); d = int(fr.get('duration', 1))
            if i <= frame < i + d:
                els = fr.find(NS + 'elements')
                if els is not None:
                    saved = (self.override, self.elapsed, self.clip_elapsed)
                    self.override = dict(self.override)
                    self.elapsed = frame - i
                    self.clip_elapsed = frame - tween_start(frames, k)
                    if fr.get('tweenType') == 'motion' and frame > i and k + 1 < len(frames):
                        t = (frame - i) / d
                        # classic easing (as the compiled SWF has it): 100 speeds up (t squared), -100 slows down
                        e = float(fr.get('acceleration', 0)) / 100
                        tween(self.x, self.override, fr, frames[k + 1], t - e * t * (1 - t))
                    self.elements(ctx, els, path)
                    self.override, self.elapsed, self.clip_elapsed = saved
                break


def tween_start(frames, k):
    """Index of the keyframe that placed the instance shown at keyframe k: Flash keeps
    one instance through keyframes that follow each other with the same symbols (the
    swf only moves it: "Bowser Fireball Clip", the Flame Tower of a motion tween)."""
    def symbols(fr):
        els = fr.find(NS + 'elements')
        return [e.get('libraryItemName') for e in els] if els is not None else []
    while k > 0:
        prev, cur = frames[k - 1], frames[k]
        if not (symbols(prev) and symbols(prev) == symbols(cur)
                and int(prev.get('index', 0)) + int(prev.get('duration', 1)) == int(cur.get('index', 0))):
            break
        k -= 1
    return int(frames[k].get('index', 0))


def symbol_length(xfl, name):
    n = 1
    for fr in xfl.symbol(name).iter(NS + 'DOMFrame'):
        n = max(n, int(fr.get('index', 0)) + int(fr.get('duration', 1)))
    return n


def decompose(m):
    sx, sy = math.hypot(m.xx, m.yx), math.hypot(m.xy, m.yy)
    return sx, sy, math.atan2(m.yx, m.xx), math.atan2(-m.xy, m.yy), m.x0, m.y0


def pivot(xfl, el):
    """Point an element turns around in a tween: its transformation point, or a bitmap's center."""
    tp = el.find(NS + 'transformationPoint/' + NS + 'Point')
    if tp is not None:
        return float(tp.get('x', 0)), float(tp.get('y', 0))
    if el.tag == NS + 'DOMBitmapInstance':
        img = xfl.image(norm(el.get('libraryItemName')))
        if img is not None:
            return img.get_width() / 2, img.get_height() / 2
    return 0.0, 0.0


def tween(xfl, override, fr0, fr1, t):
    """Classic motion tween: scale, skew and rotation are interpolated around the
    element's transformation point, and that point moves in a straight line."""
    a = [e for e in fr0.find(NS + 'elements') if e.find(NS + 'matrix') is not None or e.tag != NS + 'DOMShape']
    e1 = fr1.find(NS + 'elements')
    b = [e for e in (e1 if e1 is not None else []) if e.find(NS + 'matrix') is not None or e.tag != NS + 'DOMShape']
    mode, times = fr0.get('motionTweenRotate', 'auto'), int(fr0.get('motionTweenRotateTimes', 0))
    # a tweened group: its members are stored already transformed, tween them one by one
    def members(els):
        out = []
        for e in els:
            if e.tag == NS + 'DOMGroup' and e.find(NS + 'members') is not None:
                out += list(e.find(NS + 'members'))
            else:
                out.append(e)
        return out
    a, b = members(a), members(b)
    for ea, eb in zip(a, b):
        ma, mb = matrix_of(ea), matrix_of(eb)
        px, py = pivot(xfl, ea)
        ax, ay = ma.transform_point(px, py)
        bx, by = mb.transform_point(px, py)
        p, q = decompose(ma), list(decompose(mb))
        if (ma.xx * ma.yy - ma.xy * ma.yx) * (mb.xx * mb.yy - mb.xy * mb.yx) < 0:
            # one end is mirrored: flip it through the y scale rather than the skew,
            # so the angles stay close and the shape squashes flat halfway
            q[1] = -q[1]; q[3] += math.pi
        out = []
        for j, (u, v) in enumerate(zip(p, q)):
            if j in (2, 3):  # skew angles
                dv = (v - u + math.pi) % (2 * math.pi) - math.pi
                if mode == 'clockwise' and dv < 0: dv += 2 * math.pi
                if mode == 'counter-clockwise' and dv > 0: dv -= 2 * math.pi
                if mode == 'clockwise': dv += 2 * math.pi * times
                if mode == 'counter-clockwise': dv -= 2 * math.pi * times
                out.append(u + dv * t)
            else:
                out.append(u + (v - u) * t)
        sx, sy, ky, kx = out[:4]
        if abs(sy) < 1e-3:
            sy = 1e-3  # cairo can't draw with a flat matrix
        m = cairo.Matrix(sx * math.cos(ky), sx * math.sin(ky), -sy * math.sin(kx), sy * math.cos(kx), 0, 0)
        cx, cy = m.transform_point(px, py)
        m.x0 = ax + (bx - ax) * t - cx
        m.y0 = ay + (by - ay) * t - cy
        override[ea] = m


def stop_frame(xfl, name):
    """Frame where the timeline stops (first stop()), which is what the game shows."""
    root = xfl.symbol(name)
    best = None
    for fr in root.iter(NS + 'DOMFrame'):
        sc = fr.find(NS + 'Actionscript')
        if sc is not None and re.search(r'\bstop\s*\(\s*\)', ''.join(sc.itertext())):
            i = int(fr.get('index', 0))
            best = i if best is None else min(best, i)
    return best or 0


def ink_box(rec, span=4096):
    """rec.ink_extents(), also for a recording with a tint in it (OPERATOR_ATOP +
    paint() leaves cairo's extents unbounded, though what's drawn is right):
    then it's painted into images and measured, roughly at 1/4 within +-span,
    then exactly"""
    ex, ey, ew, eh = rec.ink_extents()
    if ex > -100000:
        return ex, ey, ew, eh
    from PIL import Image

    def bbox(x0, y0, w, h, k):
        W, H = max(1, int(w * k)), max(1, int(h * k))
        img = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H)
        c = cairo.Context(img)
        c.scale(k, k)
        c.set_source_surface(rec, -x0, -y0)
        c.paint()
        return Image.frombuffer('RGBA', (W, H), bytes(img.get_data()), 'raw', 'BGRA', img.get_stride(), 1).getbbox()
    b = bbox(-span, -span, 2 * span, 2 * span, 0.25)
    if not b:
        return 0, 0, 0, 0
    x0, y0 = b[0] * 4 - span - 4, b[1] * 4 - span - 4
    w, h = (b[2] - b[0]) * 4 + 8, (b[3] - b[1]) * 4 + 8
    b = bbox(x0, y0, w, h, 1)
    if not b:
        return 0, 0, 0, 0
    return x0 + b[0], y0 + b[1], b[2] - b[0], b[3] - b[1]


def extents(xfl, name, mask=False):
    rec = cairo.RecordingSurface(cairo.CONTENT_COLOR_ALPHA, None)
    ctx = cairo.Context(rec)
    r = Renderer(xfl, mask_mode=mask); r.origin = (1, 1, 0, 0)
    r.symbol(ctx, name, stop_frame(xfl, name))
    return rec.ink_extents()


def render(xfl, name, bounds, out, mask=False, scale=1.0, frame=None):
    x0, y0, w, h = bounds
    W, H = int(math.ceil(w*scale)), int(math.ceil(h*scale))
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H)
    ctx = cairo.Context(surf)
    if mask:
        ctx.set_antialias(cairo.ANTIALIAS_NONE)
    ctx.scale(scale, scale); ctx.translate(-x0, -y0)
    r = Renderer(xfl, mask_mode=mask)
    r.origin = (scale, scale, x0, y0)  # image pixels -> room coordinates
    r.symbol(ctx, name, stop_frame(xfl, name) if frame is None else frame)
    surf.write_to_png(out)
    return r.entities, (W, H)


# layers drawn at another frame than the one they stop on; the game adds what
# the other frame had (world.c: 8-E1-1's wall, until the controls sign is read)
# C-13: the block at the foot of the stairs is taken out (castlefx.c puts it back while
# Mario isn't in the hidden room); C-4H: its passage to 9-03 (castlefx.c walls it
# up before the first Shine); 8-2: the block over its cannon (castle8.c puts it back
# while Mario has fewer than 2 of Bowser's keys)
LAYER_FRAMES = {'CastlePlatforms': 2, '8-E1-1Platforms': 1, 'C-13Platforms': 1, 'C-4HPlatforms': 1, '8-2Platforms': 1}


def main():
    root, outdir, room = sys.argv[1], sys.argv[2], sys.argv[3]
    global ROOM
    ROOM = room
    # optional: the BackGFX frame to draw instead of the one it stops on (a star's
    # variant of the room); the bounds stay those of the usual frame
    # or "Layer=frame,Layer=frame" (eg "BackGFX=3,Platforms=1") for several layers
    spec = sys.argv[4] if len(sys.argv) > 4 else ''
    frames = dict((k, int(v)) for k, v in (p.split('=') for p in spec.split(',') if '=' in p))
    if spec and '=' not in spec:
        frames = {'BackGFX': int(spec)}
    os.makedirs(outdir, exist_ok=True)
    x = XFL(root)
    lower = {k.lower(): v for k, v in x.linkage.items()}  # "9-04Bplatforms", "6-1Bplatforms"
    layers = {k: x.linkage.get(room + k) or lower.get((room + k).lower()) for k in
              ('BackGFX', 'FrontGFX', 'Platforms', 'BPlatforms', 'CamEdge', 'Edge', 'Water', 'Lava', 'Ice', 'Puddle')}
    layers = {k: v for k, v in layers.items() if v}
    print('layers:', {k: v.split('/')[-1] for k, v in layers.items()})
    xs = []
    for k, n in layers.items():
        ex = extents(x, n, mask=k not in ('BackGFX', 'FrontGFX'))
        if ex[2] > 0:
            xs.append(ex)
    bx0 = math.floor(min(e[0] for e in xs)); by0 = math.floor(min(e[1] for e in xs))
    bx1 = math.ceil(max(e[0]+e[2] for e in xs)); by1 = math.ceil(max(e[1]+e[3] for e in xs))
    bounds = (bx0, by0, bx1-bx0, by1-by0)
    meta = {'room': room, 'origin': [-bx0, -by0], 'size': [bounds[2], bounds[3]], 'layers': {}}
    ents = []
    for k, n in layers.items():
        mask = k not in ('BackGFX', 'FrontGFX')
        e, size = render(x, n, bounds, os.path.join(outdir, k + '.png'), mask=mask,
                         frame=frames[k] if k in frames else LAYER_FRAMES.get(room + k))
        for it in e:
            it['layer'] = k
        ents += e
        meta['layers'][k] = k + '.png'
    meta['entities'] = ents  # x, y in ActionScript room coordinates
    with open(os.path.join(outdir, 'room.json'), 'w') as f:
        json.dump(meta, f, indent=1, ensure_ascii=False)
    print('size: %dx%d, origin: %s, objects: %d' % (bounds[2], bounds[3], meta['origin'], len(ents)))
    if x.missing:
        print('missing bitmaps:', sorted(x.missing))
    if x.warnings:
        print('warnings:', x.warnings)


if __name__ == '__main__':
    main()
