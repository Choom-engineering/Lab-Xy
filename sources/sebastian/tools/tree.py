"""Sebastian's engraved tree: a procedural tree cut into horizontal scanlines.

    python tools/tree.py [--png preview.png] [--json lines.json]

Draws the tree as a mask at 4x, shades each leaf clump like an engraving
(lit crown, dark underside), then samples one row per scanline and keeps the
runs of ink. Each scanline becomes one artwork node in panel.svg.fragment.
Deterministic: the same seed always gives the same tree.
"""
import argparse, json, math, random
from PIL import Image, ImageDraw, ImageFilter

S = 4                      # supersampling
W, H = 480, 220
TOP, GROUND = 42, 212      # tree area on screen (below the two-page header)
PITCH = 2                  # one scanline every 2 px
CX = 240


def build_mask(seed=0x5EB):
    """A broad, dense crown of lobes, wider than tall, its sides hanging low over a short
    flared trunk; lit clumps with dark undersides and leaf flecks, limbs fanning in the
    shade at its heart."""
    rnd = random.Random(seed)
    w, h = W * S, H * S
    img = Image.new('L', (w, h), 0)
    d = ImageDraw.Draw(img)
    gx, gy = CX * S, GROUND * S
    ty = 182 * S                       # where the trunk meets the crown

    def blob(cx, cy, r, jag, n=30, squash=0.82):
        pts, ph = [], rnd.uniform(0, 6.28)
        for i in range(n):
            a = 2 * math.pi * i / n
            rr = r * (1 + rnd.uniform(-jag, jag) + 0.1 * math.sin(a * 4 + ph))
            pts.append((cx + math.cos(a) * rr, cy + math.sin(a) * rr * squash))
        return pts

    # the crown's masses (x from the axis, y, radius), a little lopsided
    masses = [(0, 76, 36), (-38, 82, 34), (40, 78, 35), (-74, 100, 32), (78, 96, 33),
              (0, 112, 50), (-44, 120, 42), (46, 118, 42), (-108, 128, 27), (110, 132, 25),
              (-80, 146, 28), (82, 150, 27), (-36, 156, 30), (34, 160, 29), (0, 150, 34),
              (-126, 146, 16), (124, 152, 15)]
    masses = [((CX + x * 0.86 + rnd.uniform(-3, 3)) * S, (y + rnd.uniform(-3, 3)) * S, r * S) for x, y, r in masses]

    def inside(x, y, grow=1.0):
        return any((x - mx) ** 2 + ((y - my) / 0.86) ** 2 < (mr * grow) ** 2 for mx, my, mr in masses)

    # leaf clumps fill the masses, painted from the back (top) to the front (bottom)
    clumps, tries = [], 0
    while len(clumps) < 420 and tries < 60000:
        tries += 1
        x = rnd.uniform(110, 370) * S
        y = rnd.uniform(TOP + 2, 186) * S
        if inside(x, y, 1.02):
            clumps.append((x, y, rnd.uniform(5.5, 10) * S))
    clumps.sort(key=lambda c: c[1])
    for (x, y, r) in clumps:
        d.polygon(blob(x, y + r * 0.3, r * 1.02, 0.1), fill=0)        # shade under the clump
        d.polygon(blob(x, y, r, 0.18), fill=255)                      # its lit face
    for (x, y, r) in clumps:
        if rnd.random() < 0.35:                                       # a pocket of shade
            px, py = x + rnd.uniform(-0.6, 0.6) * r, y + r * rnd.uniform(0.5, 0.9)
            pw, ph = r * rnd.uniform(0.35, 0.6), r * rnd.uniform(0.12, 0.22)
            d.polygon([(px - pw, py), (px - pw * 0.3, py - ph), (px + pw * 0.5, py - ph * 0.6),
                       (px + pw, py + ph * 0.2), (px, py + ph)], fill=0)
        for _ in range(rnd.randint(1, 3)):                            # leaf flecks
            a = rnd.uniform(0.15, 0.85) * math.pi
            dd = r * rnd.uniform(0.25, 0.8)
            bx, by = x + math.cos(a) * dd, y + math.sin(a) * dd * 0.6
            bl, bt = r * rnd.uniform(0.15, 0.32), r * rnd.uniform(0.05, 0.1)
            tilt = rnd.uniform(-0.6, 0.6)
            c, s_ = math.cos(tilt), math.sin(tilt)
            d.polygon([(bx - c * bl, by - s_ * bl), (bx - s_ * bt, by + c * bt),
                       (bx + c * bl, by + s_ * bl), (bx + s_ * bt, by - c * bt)], fill=0)

    # loose leaves fraying the outline, and a ragged hem hanging under the crown
    for _ in range(2600):
        x = rnd.uniform(105, 375) * S
        y = rnd.uniform(TOP, 192) * S
        if inside(x, y, 1.12) and not inside(x, y, 0.97) and rnd.random() < 0.5:
            sz = rnd.uniform(0.9, 2.2) * S
            d.ellipse((x - sz * 1.3, y - sz * 0.55, x + sz * 1.3, y + sz * 0.55), fill=255)

    # the shade at the heart, the limbs fanning up through it
    hx, hy = gx, 168 * S
    shade = [(hx + math.cos(a) * 46 * S * (1 + rnd.uniform(-0.15, 0.15)),
              hy - abs(math.sin(a)) * 20 * S * (1 + rnd.uniform(-0.2, 0.2)) + 6 * S)
             for a in [math.pi * i / 24 for i in range(25)]]
    d.polygon(shade, fill=0)
    for k in range(9):
        ang = math.radians(28 + k * 124 / 8 + rnd.uniform(-5, 5))
        ln = rnd.uniform(26, 44) * S
        x1, y1 = gx + math.cos(ang) * ln, ty - math.sin(ang) * ln * 0.7
        wd = rnd.uniform(1.6, 2.8) * S
        d.polygon([(gx - wd, ty), (gx + wd, ty), (x1 + wd * 0.3, y1), (x1 - wd * 0.3, y1)], fill=255)
    for _ in range(26):                                              # clumps hanging over the shade
        x = hx + rnd.uniform(-46, 46) * S
        y = hy - rnd.uniform(12, 24) * S
        r = rnd.uniform(5, 8) * S
        d.polygon(blob(x, y + r * 0.25, r, 0.08), fill=0)
        d.polygon(blob(x, y, r * 0.92, 0.16), fill=255)

    # a short trunk with a root flare, and its bark
    pts = []
    for i in range(41):
        t = i / 40
        pts.append((gx - (6 + 11 * (1 - t) ** 4 + 1.5 * t) * S, gy - t * (gy - ty + 4 * S)))
    for i in range(40, -1, -1):
        t = i / 40
        pts.append((gx + (6 + 12 * (1 - t) ** 4 + 1.5 * t) * S, gy - t * (gy - ty + 4 * S)))
    d.polygon(pts, fill=255)
    for k in (-3, 1, 4):
        d.line((gx + k * S, gy - 2 * S, gx + k * 0.8 * S, ty + 2 * S), fill=0, width=int(0.7 * S))
    return img.filter(ImageFilter.GaussianBlur(S * 0.25))


def scanlines(mask, top=TOP, bottom=GROUND, cap=10, pitch=PITCH):
    lines = []
    for y in range(top, bottom, pitch):
        row = int((y + 0.5) * S)
        segs, start = [], None
        for X in range(W * S):
            on = mask.getpixel((X, row)) > 127
            if on and start is None:
                start = X
            if not on and start is not None:
                segs.append([start / S, X / S]); start = None
        if start is not None:
            segs.append([start / S, W])
        # merge gaps under 0.75 px, drop runs under 1 px
        merged = []
        for a, b in segs:
            if merged and a - merged[-1][1] < 0.75:
                merged[-1][1] = b
            else:
                merged.append([a, b])
        merged = [[round(a, 2), round(b, 2)] for a, b in merged if b - a >= 1.0]
        # a node outline holds at most 64 points: 6 per run, so 10 runs
        while cap and len(merged) > cap:
            gaps = [(merged[i + 1][0] - merged[i][1], i) for i in range(len(merged) - 1)]
            _, i = min(gaps)
            merged[i][1] = merged[i + 1][1]; del merged[i + 1]
        if merged:
            lines.append({'y': y, 'segs': merged})
    return lines


def preview(lines, path, scale=3):
    img = Image.new('RGB', (W * scale, H * scale), (0, 0, 0))
    d = ImageDraw.Draw(img)
    for L in lines:
        for a, b in L['segs']:
            d.rectangle((a * scale, L['y'] * scale, b * scale, (L['y'] + 1.1) * scale), fill=(220, 220, 220))
    d.rectangle((150 * scale, (GROUND + 1) * scale, 330 * scale, (GROUND + 1.6) * scale), fill=(180, 180, 180))
    img.save(path)


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('--png'); ap.add_argument('--json'); ap.add_argument('--seed', type=lambda s: int(s, 0), default=0x5EB)
    a = ap.parse_args()
    lines = scanlines(build_mask(a.seed))
    print(len(lines), 'scanlines,', sum(len(l['segs']) for l in lines), 'runs')
    if a.png: preview(lines, a.png)
    if a.json: open(a.json, 'w').write(json.dumps(lines))
