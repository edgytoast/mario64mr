"""
The disc stage's generated sources (patch_sm64ex.py writes them into the sm64ex checkout):
- mosaic_c(png): the boxes laid out on the disc, one a pixel of a picture (unity_stage.inc.h includes it);
- pictures(): the disc's own pictures, for base.zip (install_mario64mr.py packs them). (The disc's mesh is made as
  the game runs, for it changes shape: unity_stage.inc.h.)

The art: your own goes in stage/local/ (ignored by git, so never pushed: like the ROM, it's yours to supply), and
where a file isn't there, the placeholder of the same name in stage/ (committed, ours) is used instead:
- mosaic.png: every pixel more than half opaque is a box of its colour, the picture's top row furthest from the
  stage's pipe;
- disc.png: the disc's top, the picture spanning it (its top row furthest from the pipe, as the mosaic's);
- pizza.png: the disc's top when it's a pizza, the same way;
- box_side.png: embossed on the boxes' sides and tops, monochrome, as on a coin (its opaque part raised). It has no
  placeholder: without it, the game's own Mario head is used, from your ROM (box_side).
Python's own libraries only (no Pillow): 8-bit RGB or RGBA PNGs, or palette ones (1, 2, 4 or 8 bits, with
transparency).
"""
import math
import struct
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
PLACEHOLDERS = HERE / "stage"
LOCAL_ART = PLACEHOLDERS / "local"


def art(name):
    """Your own art of that name if it's in stage/local/, else our placeholder"""
    local = LOCAL_ART / name
    return local if local.exists() else PLACEHOLDERS / name



# The disc's pictures (yours in stage/local/, else stage/'s placeholders: make_placeholders), packed into base.zip
# by install_mario64mr.py as the textures the game draws the disc with (unity_stage.inc.h names them the same). Any
# size, square: the picture spans the disc, its top row furthest from the stage's pipe.
PICTURES = {
    "disc.png": "levels/castle_grounds/stage_disc.rgba32",
    "pizza.png": "levels/castle_grounds/stage_pizza.rgba32",
}


def pictures(work=None):
    """[(the picture's file, its name in base.zip)]: the disc's, and with the extracted sm64ex checkout (work), the
    boxes' embossed side, made into it (box_side)"""
    files = [(art(name), "gfx/" + texture + ".png") for name, texture in PICTURES.items()]
    if work is not None:
        side = box_side(work, Path(work) / "build" / "stage_gen")
        if side is None:
            raise FileNotFoundError("no picture for the boxes' sides: stage/local/box_side.png, or the ROM's " + ROM_HEAD)
        files.append((side, "gfx/" + BOX_SIDE + ".png"))
    return files


def _mix(a, b, t):
    t = min(1.0, max(0.0, t))
    return tuple(round(x + (y - x) * t) for x, y in zip(a, b))


def _placeholder_disc(size):
    rows = []
    for py in range(size):
        row = []
        for px in range(size):
            x, z = (px + 0.5) / size * 2 - 1, (py + 0.5) / size * 2 - 1
            r = math.hypot(x, z)
            check = (int((x + 1) * 8) + int((z + 1) * 8)) % 2
            c = (0xF2, 0xE6, 0xC4) if check else (0xE4, 0xD4, 0xAC)
            c = _mix(c, (0xC8, 0xB0, 0x80), (r - 0.75) / 0.25)
            if abs(r - 0.93) < 0.012 or r < 0.04:
                c = (0x9C, 0x7A, 0x52)
            row.append(c + (255,))
        rows.append(row)
    return rows


class _Noise:
    """Smooth value noise, and fractal sums of it (fbm), on a lattice of random values that wraps every PERIOD"""
    PERIOD = 256

    def __init__(self, rng):
        self.v = [rng.random() for _ in range(self.PERIOD * self.PERIOD)]

    def at(self, x, y):
        p = self.PERIOD
        xi, yi = math.floor(x), math.floor(y)
        fx, fy = x - xi, y - yi
        fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
        x0, y0 = xi % p, yi % p
        x1, y1 = (x0 + 1) % p, (y0 + 1) % p
        v = self.v
        a, b = v[y0 * p + x0], v[y0 * p + x1]
        c, d = v[y1 * p + x0], v[y1 * p + x1]
        return a + (b - a) * fx + (c + (d - c) * fx - a - (b - a) * fx) * fy

    def fbm(self, x, y, octaves):
        total, amp, norm = 0.0, 1.0, 0.0
        for o in range(octaves):
            total += self.at(x + o * 37.1, y + o * 91.7) * amp
            norm += amp
            x, y, amp = x * 2.03, y * 2.03, amp * 0.5
        return total / norm


PIZZA_SIZE = 512
PIZZA_CRUST = 0.86  # where the crust starts: the lip the game raises at the rim (unity_stage.inc.h, STAGE_PIZZA)


def _placeholder_pizza(size, seed=128):
    """A pepperoni pizza seen from above, more or less as a photo of one: a blistered crust, browner and charred in
    spots where it bakes most (the lip's top), sauce at the cheese's ragged edge, melted cheese browned in patches and
    pooled with the pepperoni's orange oil, cupped pepperoni with crisp dark edges and their shadows, flecks of herbs,
    and the slicer's eight cuts"""
    import random
    rng = random.Random(seed)
    noise = _Noise(rng)
    px_size = 2.0 / size  # a pixel, in the picture's -1..1

    def mix(a, b, t):
        t = min(1.0, max(0.0, t))
        return [x + (y - x) * t for x, y in zip(a, b)]

    def smooth(e0, e1, v):
        t = min(1.0, max(0.0, (v - e0) / (e1 - e0)))
        return t * t * (3 - 2 * t)

    # The base: crust, sauce, cheese
    buf = []
    for py in range(size):
        row = []
        z = (py + 0.5) / size * 2 - 1
        for px in range(size):
            x = (px + 0.5) / size * 2 - 1
            r = math.hypot(x, z)
            ang = math.atan2(x, z)
            # ragged edges: the crust's inner edge and the cheese's, wandering with the angle
            ca, sa = math.cos(ang) * 3.0, math.sin(ang) * 3.0
            crust_edge = PIZZA_CRUST - 0.012 + 0.03 * (noise.fbm(ca + 11, sa + 11, 3) - 0.5)
            cheese_edge = crust_edge - 0.035 + 0.07 * (noise.fbm(ca * 2 + 40, sa * 2 + 40, 3) - 0.5)
            n_fine = noise.fbm(x * 40, z * 40, 3)
            if r >= crust_edge:
                # dough to deep gold to brown, most baked at the lip's top (~0.93), paler at the very edge
                t = (r - crust_edge) / (1.0 - crust_edge)
                bake = math.exp(-((t - 0.62) / 0.33) ** 2)
                blotch = noise.fbm(x * 9 + 3, z * 9 + 3, 4)
                c = mix((232, 180, 104), (192, 112, 44), bake * 0.95 + (blotch - 0.5) * 0.9)
                c = mix(c, (140, 74, 30), smooth(0.52, 0.78, blotch) * bake)
                # blisters, charred at their tops
                bl = noise.fbm(x * 26 + 70, z * 26 + 70, 2)
                c = mix(c, (238, 202, 140), smooth(0.66, 0.74, bl) * (1 - bake) * 0.7)
                char = smooth(0.74, 0.8, noise.fbm(x * 16 + 5, z * 16 + 5, 3)) * bake
                c = mix(c, (58, 34, 22), char * 0.9)
                # flour dusting and the crumb's grain
                c = mix(c, (246, 232, 206), smooth(0.72, 0.86, noise.fbm(x * 55, z * 55, 2)) * 0.2)
                c = [v * (0.92 + 0.16 * n_fine) for v in c]
                # the inside of the lip's rise a little shaded, its outer fall more
                c = [v * (1 - 0.12 * smooth(0.0, 0.25, t) * (1 - smooth(0.25, 0.5, t)) - 0.22 * smooth(0.82, 1.0, t))
                     for v in c]
            else:
                sauce = mix((150, 30, 18), (186, 52, 28), noise.fbm(x * 18 + 9, z * 18 + 9, 3))
                sauce = [v * (0.85 + 0.25 * n_fine) for v in sauce]
                # the cheese: creamy, varied, browned in patches, thin where sauce shows through
                melt = noise.fbm(x * 6 + 20, z * 6 + 20, 5)
                cheese = mix((250, 226, 150), (240, 198, 104), melt * 1.4 - 0.2)
                brown = smooth(0.62, 0.76, noise.fbm(x * 14 + 50, z * 14 + 50, 4))
                cheese = mix(cheese, (204, 128, 50), brown * 0.75)
                cheese = mix(cheese, (150, 82, 34), smooth(0.74, 0.8, noise.fbm(x * 22 + 81, z * 22 + 81, 3)) * 0.6)
                # shine: little bright highlights on the melt
                cheese = mix(cheese, (255, 246, 214), smooth(0.72, 0.82, noise.fbm(x * 34 + 7, z * 34 + 7, 2)) * 0.55)
                cheese = [v * (0.93 + 0.12 * n_fine) for v in cheese]
                gap = smooth(0.16, 0.26, noise.fbm(x * 11 + 33, z * 11 + 33, 4))  # sauce through thin cheese
                cover = smooth(cheese_edge + 0.012, cheese_edge - 0.012, r) * gap
                c = mix(sauce, cheese, cover)
                # the sauce darker in the gully against the crust
                c = [v * (1 - 0.3 * smooth(crust_edge - 0.03, crust_edge, r)) for v in c]
            row.append(c)
        buf.append(row)

    def paint(cx, cz, reach, fn):
        """fn(x, z, colour) -> colour, over the pixels within reach of (cx, cz)"""
        x0, x1 = int((cx - reach + 1) / px_size), int((cx + reach + 1) / px_size) + 1
        z0, z1 = int((cz - reach + 1) / px_size), int((cz + reach + 1) / px_size) + 1
        for py in range(max(0, z0), min(size, z1)):
            z = (py + 0.5) / size * 2 - 1
            for px in range(max(0, x0), min(size, x1)):
                x = (px + 0.5) / size * 2 - 1
                buf[py][px] = fn(x, z, buf[py][px])

    # Pepperoni: scattered (never quite evenly), a few overlapping, all within the cheese
    slices = []
    tries = 0
    while len(slices) < 26 and tries < 5000:
        tries += 1
        rad = rng.uniform(0.068, 0.088)
        d, a = math.sqrt(rng.random()) * (0.74 - rad), rng.uniform(0, 2 * math.pi)
        cx, cz = d * math.sin(a), d * math.cos(a)
        if all(math.hypot(cx - sx, cz - sz) > (rad + sr) * rng.uniform(0.72, 1.02) for sx, sz, sr, _ in slices):
            slices.append((cx, cz, rad, rng.random()))
    for cx, cz, rad, k in slices:
        squash = 1 + 0.06 * (k - 0.5)
        wob = rng.uniform(0, 10)

        def pepperoni(x, z, c, cx=cx, cz=cz, rad=rad, squash=squash, wob=wob):
            dx, dz = x - cx, (z - cz) * squash
            d = math.hypot(dx, dz)
            edge = rad * (1 + 0.04 * (noise.at(math.atan2(dx, dz) * 2 + wob, wob) - 0.5))
            # its shadow and orange oil on the cheese around it, offset away from the light (up and left)
            sd = math.hypot(x - cx - 0.008, z - cz - 0.010)
            c = [v * (1 - 0.28 * smooth(edge + 0.022, edge, sd)) for v in c]
            c = mix(c, (236, 140, 40), 0.35 * smooth(edge + 0.045, edge, d))
            inside = smooth(edge + px_size, edge - px_size, d)
            if inside <= 0:
                return c
            t = d / edge
            meat = mix((176, 44, 30), (150, 30, 22), noise.fbm(x * 30 + wob, z * 30, 3))
            # cupped: a darker, crisped rim, a shiny pool of fat in the middle
            meat = mix(meat, (96, 22, 14), smooth(0.7, 0.98, t))
            meat = mix(meat, (60, 18, 12), smooth(0.9, 1.0, t) * 0.8)
            meat = mix(meat, (214, 96, 70), smooth(0.68, 0.8, noise.fbm(x * 70 + wob, z * 70, 2)) * 0.5)  # fat
            shine = smooth(0.45, 0.0, math.hypot(dx + rad * 0.25, dz + rad * 0.3) / rad)
            meat = mix(meat, (238, 150, 120), shine * 0.35)
            return mix(c, meat, inside)

        paint(cx, cz, rad + 0.05, pepperoni)

    # Herbs: small dark green flecks, and oregano's finer specks
    for _ in range(170):
        d, a = math.sqrt(rng.random()) * 0.8, rng.uniform(0, 2 * math.pi)
        cx, cz, rad = d * math.sin(a), d * math.cos(a), rng.uniform(0.004, 0.011)
        green = rng.choice([(46, 78, 26), (62, 92, 34), (38, 60, 24)])
        ex, ez = rng.uniform(0.6, 1.6), rng.uniform(0.6, 1.6)

        def fleck(x, z, c, cx=cx, cz=cz, rad=rad, green=green, ex=ex, ez=ez):
            d = math.hypot((x - cx) * ex, (z - cz) * ez)
            return mix(c, green, smooth(rad + px_size, rad - px_size, d) * 0.9)

        paint(cx, cz, rad * 2, fleck)

    # The slicer's eight cuts: thin dark lines with the cheese pulled back a little either side
    out = []
    for py in range(size):
        z = (py + 0.5) / size * 2 - 1
        row = []
        for px in range(size):
            x = (px + 0.5) / size * 2 - 1
            c = buf[py][px]
            r = math.hypot(x, z)
            if 0.03 < r < PIZZA_CRUST + 0.03:
                a = (math.atan2(x, z) + 0.13) % (math.pi / 4)
                off = min(a, math.pi / 4 - a) * r
                wiggle = 0.0015 * (noise.at(r * 30, 3.3) - 0.5)
                fade = smooth(PIZZA_CRUST + 0.03, PIZZA_CRUST - 0.02, r)  # dying out up the crust
                c = [v * (1 - fade * (0.22 * smooth(0.003, 0.0008, abs(off + wiggle))
                                      + 0.07 * smooth(0.008, 0.003, abs(off + wiggle)))) for v in c]
            row.append(tuple(max(0, min(255, round(v))) for v in c) + (255,))
        out.append(row)
    return out


def make_placeholders(size=256):
    """stage/'s placeholder pictures (committed: run this to remake them)"""
    write_png(PLACEHOLDERS / "disc.png", _placeholder_disc(size))
    write_png(PLACEHOLDERS / "pizza.png", _placeholder_pizza(PIZZA_SIZE))


def read_png(path):
    """(width, height, rows of (r, g, b, a))"""
    data = Path(path).read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path}: not a PNG")
    pos, idat, palette, alpha = 8, b"", None, None
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        chunk = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if kind == b"IHDR":
            width, height, depth, colour, _, _, interlace = struct.unpack(">IIBBBBB", chunk)
        elif kind == b"PLTE":
            palette = [tuple(chunk[i:i + 3]) for i in range(0, len(chunk), 3)]
        elif kind == b"tRNS":
            alpha = chunk
        elif kind == b"IDAT":
            idat += chunk
    if interlace:
        raise ValueError(f"{path}: interlaced PNGs aren't read; save it without interlacing")
    if colour == 3:
        if depth not in (1, 2, 4, 8):
            raise ValueError(f"{path}: palette depth {depth}")
        channels, bits = 1, depth
    elif colour in (2, 6) and depth == 8:
        channels, bits = (3 if colour == 2 else 4), 8
    else:
        raise ValueError(f"{path}: save it as 8-bit RGB, RGBA or a palette PNG")
    stride = (width * channels * bits + 7) // 8
    step = max(1, channels * bits // 8)
    raw = zlib.decompress(idat)
    rows, previous = [], bytearray(stride)
    for y in range(height):
        kind = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            left = line[i - step] if i >= step else 0
            up = previous[i]
            corner = previous[i - step] if i >= step else 0
            if kind == 1:
                line[i] = (line[i] + left) & 0xFF
            elif kind == 2:
                line[i] = (line[i] + up) & 0xFF
            elif kind == 3:
                line[i] = (line[i] + (left + up) // 2) & 0xFF
            elif kind == 4:
                p = left + up - corner
                pa, pb, pc = abs(p - left), abs(p - up), abs(p - corner)
                line[i] = (line[i] + (left if pa <= pb and pa <= pc else up if pb <= pc else corner)) & 0xFF
        previous = line
        pixels = []
        for x in range(width):
            if colour == 3:
                bit = x * bits
                i = (line[bit // 8] >> (8 - bits - bit % 8)) & ((1 << bits) - 1)
                r, g, b = palette[i]
                a = alpha[i] if alpha and i < len(alpha) else 255
            else:
                r, g, b = line[x * channels:x * channels + 3]
                a = line[x * channels + 3] if channels == 4 else 255
            pixels.append((r, g, b, a))
        rows.append(pixels)
    return width, height, rows


def write_png(path, rows):
    """An 8-bit RGBA PNG of rows of (r, g, b, a) (for the placeholder picture)"""
    height, width = len(rows), len(rows[0])
    raw = b"".join(b"\0" + bytes(c for p in row for c in p) for row in rows)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)
    Path(path).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
                           + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def mosaic_c(path=None):
    path = path or art("mosaic.png")
    width, height, rows = read_png(path)
    boxes = [(x, y, p) for y, row in enumerate(rows) for x, p in enumerate(row) if p[3] >= 128]
    if not boxes:
        raise ValueError(f"{path}: no opaque pixels, so no boxes")
    out = ["/* Generated by stage_gen.py from %s: %dx%d, %d boxes */\n" % (Path(path).relative_to(HERE), width, height, len(boxes)),
           "#define STAGE_MOSAIC_WIDTH %d\n#define STAGE_MOSAIC_HEIGHT %d\n#define STAGE_MOSAIC_BOXES %d\n"
           % (width, height, len(boxes)),
           "static const struct { u8 column, row, r, g, b; } stage_mosaic[STAGE_MOSAIC_BOXES] = {\n"]
    for x, y, (r, g, b, _) in boxes:
        out.append("    { %d, %d, 0x%02x, 0x%02x, 0x%02x },\n" % (x, y, r, g, b))
    out.append("};\n")
    return "".join(out)


# ---- The boxes' sides and tops: a picture embossed on them, monochrome, as on the side of a coin ----
# The picture: yours, box_side.png in stage/local/ (any size, its opaque part raised), else the game's own Mario head
# (the HUD's, from the ROM: extracted with the rest of its textures, so never committed). Made at build time into a
# grey relief the game multiplies the box's colour by (unity_stage.inc.h, geo_stage_box).
BOX_SIDE = "levels/castle_grounds/stage_box_side.rgba32"
BOX_SIDE_SIZE = 128
ROM_HEAD = "textures/segment2/segment2.05A00.rgba16.png"  # (texture_hud_char_mario_head)


def box_side_source(work=None):
    """The picture to emboss: yours, else the ROM's Mario head (in the extracted sm64ex checkout, work)"""
    local = LOCAL_ART / "box_side.png"
    if local.exists():
        return local
    if work is not None and (Path(work) / ROM_HEAD).exists():
        return Path(work) / ROM_HEAD
    return None


def _sample(rows, w, h, x, y):
    """Bilinear, of a grid of floats, (x, y) in its pixels' centres' frame, clamped at its edges"""
    x = min(max(x, 0.0), w - 1.0)
    y = min(max(y, 0.0), h - 1.0)
    x0, y0 = int(x), int(y)
    x1, y1 = min(x0 + 1, w - 1), min(y0 + 1, h - 1)
    fx, fy = x - x0, y - y0
    top = rows[y0][x0] * (1 - fx) + rows[y0][x1] * fx
    bottom = rows[y1][x0] * (1 - fx) + rows[y1][x1] * fx
    return top * (1 - fy) + bottom * fy


def _blur(grid, n):
    size = len(grid)
    for _ in range(n):
        grid = [[sum(grid[min(max(y + dy, 0), size - 1)][min(max(x + dx, 0), size - 1)]
                     for dy in (-1, 0, 1) for dx in (-1, 0, 1)) / 9 for x in range(size)] for y in range(size)]
    return grid


def emboss(src, size=BOX_SIDE_SIZE, detail=0.8, light=3.5):
    """Rows of grey (r, g, b, a): src's picture raised in the middle of a flat field, inside a raised rim, lit from the
    top left. Its opaque part stands up, the lighter parts of it higher"""
    w, h, rows = read_png(src)
    heights = [[(p[3] / 255) * (1 - detail + detail * (0.3 * p[0] + 0.59 * p[1] + 0.11 * p[2]) / 255) for p in row]
               for row in rows]
    figure = 0.72  # (of the side, the picture's width)
    scale = max(w, h) / (size * figure)
    grid = []
    for y in range(size):
        line = []
        for x in range(size):
            u = (x - size / 2) * scale + w / 2 - 0.5
            v = (y - size / 2) * scale + h / 2 - 0.5
            line.append(_sample(heights, w, h, u, v) if -0.5 <= u <= w - 0.5 and -0.5 <= v <= h - 0.5 else 0.0)
        grid.append(line)
    grid = _blur(grid, 2)
    rim = size * 0.07
    for y in range(size):
        for x in range(size):
            edge = min(x, y, size - 1 - x, size - 1 - y)
            if edge < rim:
                grid[y][x] = max(grid[y][x], 0.8 * min(1.0, (edge + 1) / 2))  # (a raised rim, bevelled outside)
    out = []
    for y in range(size):
        line = []
        for x in range(size):
            a = grid[max(y - 1, 0)][max(x - 1, 0)]
            b = grid[min(y + 1, size - 1)][min(x + 1, size - 1)]
            shade = 0.78 + light * (a - b) + 0.1 * grid[y][x]
            g = round(255 * min(1.0, max(0.4, shade)))
            line.append((g, g, g, 255))
        out.append(line)
    return out


def box_side(work, out_dir):
    """The embossed side, written into out_dir: its file (None if there's no picture to emboss)"""
    src = box_side_source(work)
    if src is None:
        return None
    path = Path(out_dir) / "stage_box_side.png"
    path.parent.mkdir(parents=True, exist_ok=True)
    write_png(path, emboss(src))
    return path
