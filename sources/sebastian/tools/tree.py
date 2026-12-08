"""Sebastian's engraved oak: a procedural tree cut into horizontal scanlines.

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
    rnd = random.Random(seed)
    w, h = W * S, H * S
    img = Image.new('L', (w, h), 0)
    d = ImageDraw.Draw(img)
    gx, gy = CX * S, GROUND * S
    ty = 172 * S                       # top of the trunk, where the limbs fork
    ccx, ccy, rx, ry = CX * S, 108 * S, 104 * S, 64 * S   # the dome

    def in_dome(x, y):
        u, v = (x - ccx) / rx, (y - ccy) / ry
        if v > 0:                      # flatter underside
            v *= 1.55
        return u * u + v * v < 1 and y > (TOP + 3) * S

    def blob(cx, cy, r, jag, n=30, squash=0.82):
        pts, ph = [], rnd.uniform(0, 6.28)
        for i in range(n):
            a = 2 * math.pi * i / n
            rr = r * (1 + rnd.uniform(-jag, jag) + 0.1 * math.sin(a * 4 + ph))
            pts.append((cx + math.cos(a) * rr, cy + math.sin(a) * rr * squash))
        return pts

    # --- limbs: from the fork up into the dome --------------------------------
    limbs = []
    def grow(x, y, ang, length, width, depth):
        x1 = x + math.cos(ang) * length
        y1 = y - math.sin(ang) * length
        limbs.append((x, y, x1, y1, width))
        if depth == 0:
            return
        for k in (-1, 1):
            a = ang + k * rnd.uniform(0.28, 0.55)
            grow(x1, y1, a, length * rnd.uniform(0.62, 0.78), width * 0.62, depth - 1)
    for a in (142, 122, 101, 79, 58, 38):
        grow(gx + (a - 90) * 0.05 * S, ty, math.radians(a + rnd.uniform(-6, 6)),
             rnd.uniform(24, 30) * S, 5.0 * S, 2)

    # --- leaf clumps, painted from the bottom up -----------------------------
    clumps = []
    tries = 0
    while len(clumps) < 115 and tries < 20000:
        tries += 1
        x = ccx + rnd.uniform(-1, 1) * rx
        y = ccy + rnd.uniform(-1, 1) * ry
        if not in_dome(x, y):
            continue
        edge = ((x - ccx) / rx) ** 2 + ((y - ccy) / ry) ** 2
        r = (rnd.uniform(8, 13) + 8 * (1 - min(1, edge))) * S
        clumps.append((x, y, r))
    # scalloped outline: big lobes along the top of the dome
    for k in range(13):
        a = math.pi * (0.06 + 0.88 * k / 12) + rnd.uniform(-0.05, 0.05)
        x = ccx + math.cos(a) * rx * 0.86
        y = ccy - math.sin(a) * ry * 0.80
        clumps.append((x, y, rnd.uniform(15, 21) * S))
    clumps.sort(key=lambda c: c[1], reverse=True)

    for (x, y, r) in clumps:
        d.polygon(blob(x, y + r * 0.24, r * 0.98, 0.08), fill=0)      # shadow under the clump
        d.polygon(blob(x, y, r, 0.14), fill=255)                      # the lit crown
        for _ in range(rnd.randint(1, 4)):                            # engraver's flicks
            a = rnd.uniform(0.2, 0.8) * math.pi
            dd = r * rnd.uniform(0.3, 0.75)
            bx, by = x + math.cos(a) * dd, y + math.sin(a) * dd * 0.55
            bl, bt = r * rnd.uniform(0.18, 0.4), r * rnd.uniform(0.05, 0.09)
            d.ellipse((bx - bl, by - bt, bx + bl, by + bt), fill=0)
    # loose leaves around the outline
    for _ in range(650):
        x = ccx + rnd.uniform(-1.08, 1.08) * rx
        y = ccy + rnd.uniform(-1.12, 1.0) * ry
        u, v = (x - ccx) / rx, (y - ccy) / ry
        e = u * u + (v * (1.55 if v > 0 else 1)) ** 2
        if 0.82 < e < 1.12 and y > (TOP + 1) * S and rnd.random() < 0.55:
            s = rnd.uniform(1.0, 2.4) * S
            d.ellipse((x - s * 1.3, y - s * 0.5, x + s * 1.3, y + s * 0.5), fill=255)

    # the hollow under the crown: dark, with the limbs fanning through it
    hx, hy, hrx, hry = ccx, 158 * S, 70 * S, 28 * S
    cav = blob(hx, hy, 1, 0.0, n=48)
    cav = [(hx + (px - hx) * hrx, hy + (py - hy) * hry / 0.82) for px, py in cav]
    jag = []
    for i, (px, py) in enumerate(cav):
        j = 1 + rnd.uniform(-0.08, 0.12)
        jag.append((hx + (px - hx) * j, hy + (py - hy) * j))
    d.polygon(jag, fill=0)
    for (x0, y0, x1, y1, wd) in limbs:
        if wd >= 1.0 * S:
            d.line((x0, y0, x1, y1), fill=255, width=max(S, int(wd)))
    # hanging clumps over the hollow keep its upper edge leafy
    for _ in range(10):
        x = hx + rnd.uniform(-0.85, 0.85) * hrx
        y = hy - hry * rnd.uniform(0.7, 1.1)
        r = rnd.uniform(6, 10) * S
        d.polygon(blob(x, y + r * 0.2, r, 0.08), fill=0)
        d.polygon(blob(x, y, r * 0.92, 0.14), fill=255)

    # --- trunk with a root flare, and its bark ------------------------------
    pts = []
    for i in range(41):
        t = i / 40
        pts.append((gx - (6.5 + 13 * (1 - t) ** 5 + 3 * t) * S, gy - t * (gy - ty + 6 * S)))
    for i in range(40, -1, -1):
        t = i / 40
        pts.append((gx + (6.5 + 14 * (1 - t) ** 5 + 3 * t) * S, gy - t * (gy - ty + 6 * S)))
    d.polygon(pts, fill=255)
    for k in (-4, 0, 4):
        d.line((gx + k * S, gy - 3 * S, gx + k * 0.8 * S, ty + 2 * S), fill=0, width=int(0.8 * S))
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
