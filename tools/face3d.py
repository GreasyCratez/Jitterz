"""Jitterz's pages as stomp3d scenes: a tall navy-enamel pedal printed in white, its control deck in the same enamel, and the
MORE deck, on the butcher-block desk. make_skin.py --scene exports a page, tools/stomp3d/bake.py bakes it into tools/chassis*/.
The face keeps the places of the pedal it is a study of; art, icons and lettering are our own drawing.
MIT, (c) 2026 GreasyCratez.
"""
import math
import os
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import gc_mark  # noqa: E402
import skin  # noqa: E402

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
BOLD = os.path.join(HERE, "fonts", "TitilliumWeb-Bold.ttf")
K = stomp3d.K

NAVY = (17, 24, 66)                  # the enamel
WHITE = (238, 240, 248)
DIM = (168, 176, 214)
SOFT = (96, 108, 168)                # rules
GLASS_DARK = (6, 8, 24)
RIM = (108, 116, 164)
CLEAR = (214, 224, 236)              # the plastic of the knobs
IVORY = (228, 219, 190)

# ---- the pedal -----------------------------------------------------------------------------------------------------------
PEDAL = (24, 14, 478, 600)
CX = 263
KNOB_Y, FACE_KNOB = 84, 72
KNOBS = (("Dry Out", 84), ("Feedback", 204), ("Mod Depth", 323), ("Rate / Sens", 442))
TOG_Y = 202
TOGGLES = (("Effect", 93, "LAYER", "MUTE"), ("Loop Size", 178, "LOOP", "SIZE"), ("Auto", 263, "GATE", "DUCK"), ("Mod Mode", 348, "MOD", "MODE"), ("Source", 433, "LFO", "ENV"))
ICON_Y = (233, 256, 279)
DIAL = (CX, 395)
DIAL_R, DIAL_KNOB = 99, 104
LED = (CX, 508)
FOOT = {"Latch": (86, 540), "Hold": (440, 540)}
FOOT_D = 62
WORD = (CX, 545, 224, 48)            # centre, width, height
MARK_Y, MARK_W = 588, 92

# ---- the deck ------------------------------------------------------------------------------------------------------------
DECK = (526, 14, 738, 600)
COLS = (631, 807, 982, 1156)
RULES = (719, 894.5, 1069)
ROWS = (215, 321, 427, 533)
HEAD_Y = 153
DECK_KNOB = 50
KX, VX = -50, 28
WIN_W, WIN_H = 96, 29
TAPE = (556, 36, 430, 90)            # the picture
TOPKEYS = {"Hold": (1064, 92), "Latch": (1178, 92)}

# ---- the MORE deck --------------------------------------------------------------------------------------------------------
BOX = (40, 14, 1200, 600)
BCOLS = (190, 390)
BROWS = (114, 246, 378, 510)
BIG_KNOB = 54
VIEW = (522, 50, 690, 388)


def styles():
    clear = dict(shape="clear", skirt=CLEAR, cap_color=IVORY, flutes=20, clear=.62, glass_rough=.07)
    return {"clear": dict(clear, height=.74), "dclear": dict(clear, height=.36, flutes=18),
            "dial": dict(shape="clearskirt", skirt=(224, 232, 244), height=.30, body=.55, clear=.90, glass_rough=.035)}


# ---- little pictures, drawn in the print --------------------------------------------------------------------------------
def loop_icon(d, x, y, r, plus=False, col=WHITE):
    """Two arrows chasing each other round a flat oval."""
    w, h = r * 1.55, r * .86
    d.line([(x - w * .55, y - h), (x + w * .55, y - h), (x + w, y - h * .35), (x + w, y)], fill=col, width=1.9)
    d.line([(x + w * .55, y + h), (x - w * .55, y + h), (x - w, y + h * .35), (x - w, y)], fill=col, width=1.9)
    d.polygon([(x - w - 3.4, y + 1), (x - w + 3.4, y + 1), (x - w, y - 4)], fill=col)
    d.polygon([(x + w - 3.4, y - 1), (x + w + 3.4, y - 1), (x + w, y + 4)], fill=col)
    if plus:
        d.line([(x - 3, y), (x + 3, y)], fill=col, width=1.8)
        d.line([(x, y - 3), (x, y + 3)], fill=col, width=1.8)


def burst(d, x, y, r0, r1, n=8, col=WHITE, w=1.8):
    for k in range(n):
        a = math.tau * k / n
        d.line([(x + r0 * math.sin(a), y - r0 * math.cos(a)), (x + r1 * math.sin(a), y - r1 * math.cos(a))], fill=col, width=w)


def quaver(d, x, y, s=1.0, col=WHITE, flags=1):
    d.ellipse([x - 5.4 * s, y + 2.6 * s, x + .8 * s, y + 7.2 * s], fill=col)
    d.line([(x + .2 * s, y + 4.6 * s), (x + .2 * s, y - 7.4 * s)], fill=col, width=1.6 * s)
    for k in range(flags):
        d.line([(x + .2 * s, y - (7.4 - 4 * k) * s), (x + 4.8 * s, y - (3.8 - 4 * k) * s), (x + 4.2 * s, y - (.8 - 4 * k) * s)], fill=col, width=1.6 * s)


def cog(d, x, y, r, col=WHITE):
    d.ellipse([x - r * .72, y - r * .72, x + r * .72, y + r * .72], outline=col, width=2.2)
    burst(d, x, y, r * .7, r * 1.12, 8, col, 2.6)


def wave(d, x, y, w=20, h=6, col=WHITE):
    pts = [(x - w / 2 + w * i / 30, y - h * math.sin(i / 30 * math.tau * 1.5) * math.exp(-i / 24)) for i in range(31)]
    d.line(pts, fill=col, width=1.8)


def mute_icon(d, x, y):
    d.polygon([(x - 9, y - 3), (x - 5, y - 3), (x, y - 7.5), (x, y + 7.5), (x - 5, y + 3), (x - 9, y + 3)], fill=WHITE)
    for s in (1, -1):
        d.line([(x + 3, y - 4 * s), (x + 9, y + 4 * s)], fill=WHITE, width=1.8)


def arrow(d, x, y, up):
    s = -1 if up else 1
    d.line([(x, y - 7 * s), (x, y + 4 * s)], fill=WHITE, width=2)
    d.polygon([(x - 4.4, y + 2 * s), (x + 4.4, y + 2 * s), (x, y + 8 * s)], fill=WHITE)


def icons(d, name, x, y):
    a, b, c = y
    if name == "Effect":
        loop_icon(d, x, a, 7, plus=True)
        loop_icon(d, x, b, 7)
        mute_icon(d, x, c)
    elif name == "Loop Size":
        for yy, r in ((a, 4.6), (b, 6.6), (c, 9)):
            loop_icon(d, x, yy, r)
    elif name == "Auto":
        wave(d, x, a, 20, 7)
        burst(d, x, b, 4.6, 9, 8)
        d.ellipse([x - 2, b - 2, x + 2, b + 2], fill=WHITE)
        for k in range(3):                               # ducked: the bars make way
            d.line([(x - 8 + 8 * k, c - (6 if k != 1 else 1.5)), (x - 8 + 8 * k, c + (6 if k != 1 else 1.5))], fill=WHITE, width=2.6)
    elif name == "Mod Mode":
        arrow(d, x, a, True)
        quaver(d, x, b)
        arrow(d, x, c, False)
    else:
        cog(d, x, a, 7)
        cog(d, x - 6, b - 2, 4.6)
        wave(d, x + 3, b + 3, 14, 4)
        wave(d, x, c, 22, 7.5)


def stack(pr, x, y0, word, size=17.0, gap=15.0):
    """A word read downwards, letter under letter."""
    for i, ch in enumerate(word):
        pr.text((x, y0 + i * gap), ch, SEMI, size, WHITE, track=0, bold=.3)


def skipping_grain(pr, box, seed):
    """Our op-art: long unbroken zigzag lines that step their way diagonally down the panel, stopping short of the dial."""
    x0, y0, x1, y1 = box
    w, h = int((x1 - x0) * K), int((y1 - y0) * K)
    period, width = 13.0, 2.9                            # between neighbouring lines (across), line width
    lean, down, back, drop = 15.0, 13.0, 3.0, 11.0       # one zig (down and along) and one zag (down, a little back)
    im = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(im)
    sx = 1 if seed else -1                               # the two panels mirror each other
    steps = int((y1 - y0) / (down + drop)) + 3
    for i in range(-14, int((x1 - x0) / period) + 16):
        x, y = i * period, -(down + drop)
        pts = [(x, y)]
        for _ in range(steps):
            x, y = x + sx * lean, y + down
            pts.append((x, y))
            x, y = x - sx * back, y + drop
            pts.append((x, y))
        d.line([(px * K, py * K) for px, py in pts], fill=255, width=int(width * K), joint="curve")
    r = DIAL_R + 8                                       # the ring of the dial is left clear
    cx, cy = (DIAL[0] - x0) * K, (DIAL[1] - y0) * K
    d.ellipse([cx - r * K, cy - r * K, cx + r * K, cy + r * K], fill=0)
    art = Image.new("RGBA", (w, h), WHITE + (0,))
    art.putalpha(im)
    pr.paste(art, x0, y0)


def tempo_chart(pr):
    """The chart round the big dial, true for it: where the pointer stands, how long the piece is in Free, in ms. Outer
    ring Loop Size MEDIUM, inner ring SHORT; the four plain notes sit where MEDIUM gives them with Sync on MPC."""
    d = pr.d
    x, y = DIAL
    n = 28                                               # spots over the pointer's travel; 0, 9, 18, 27 are whole notes
    f = SEMI
    ang = lambda k: -150 + 300 * k / (n - 1)             # noqa: E731
    ms = lambda v, top: str(int(27 * (top / 27.0) ** v + .5))  # noqa: E731

    def at(a, r):
        return x + r * math.sin(math.radians(a)), y - r * math.cos(math.radians(a))

    def radial(a, r, text, size):
        rot = 90 - a if a >= 0 else -90 - a
        pr.text(at(a, r), text, f, size, WHITE, track=.2, angle=rot % 360, check=False, bold=.15)

    for k in range(n - 1):                                # short spokes between the spots
        a = ang(k + .5)
        d.line([at(a, 59), at(a, DIAL_R - 1)], fill=SOFT + (255,), width=1.1)
    flags = {0: 4, 9: 3, 18: 2, 27: 1}
    for k in range(n):
        v = k / (n - 1)
        radial(ang(k), 89, ms(v, 300.0), 11.8)
        if k in flags:
            px, py = at(ang(k), 67.5)
            quaver(d, px, py, .82, WHITE + (255,), flags=flags[k])
        else:
            radial(ang(k), 68.5, ms(v, 90.0), 10.8)
    pr.text((x, y + 82), "ms", f, 17, WHITE, track=.5, bold=.2)
    for r in (56, DIAL_R + 1.5):
        d.arc([x - r, y - r, x + r, y + r], -156 - 90, 156 - 90, fill=WHITE + (255,), width=1.6)


def wordmark(width, height, text="JITTERZ"):
    """Heavy italic letters, each cut across and knocked sideways: the word itself jitters. RGBA at K x."""
    f = ImageFont.truetype(BOLD, int(64 * K))
    letters = []
    for i, ch in enumerate(text):
        bb = f.getbbox(ch)
        im = Image.new("L", (bb[2] - bb[0] + 8 * K, 64 * K), 0)
        ImageDraw.Draw(im).text((4 * K - bb[0], 56 * K), ch, font=f, fill=255, anchor="ls", stroke_width=int(1.1 * K))
        top, bot = im.getbbox()[1], im.getbbox()[3]
        cut = [(0, .34, 0), (.34, .62, (3.6, -3.2, 3.0, -3.8, 3.4, -3.0, 3.8)[i % 7]), (.62, .72, (-1.5, 2.0)[i % 2]), (.72, 1.0, 0)]
        out = Image.new("L", (im.width + 12 * K, im.height), 0)
        for a, b, off in cut:
            y0, y1 = int(top + (bot - top) * a), int(top + (bot - top) * b)
            out.paste(im.crop((0, y0, im.width, y1 - int(1.1 * K) if b < 1 else y1)), (int(6 * K + off * K), y0))
        letters.append(out.crop((0, top - K, out.width, bot + K)))
    gap = -int(10.5 * K)
    w = sum(g.width for g in letters) + gap * (len(letters) - 1)
    h = max(g.height for g in letters)
    mask = Image.new("L", (w, h), 0)
    x = 0
    for g in letters:
        layer = Image.new("L", mask.size, 0)
        layer.paste(g, (x, 0))
        mask = ImageChops.lighter(mask, layer)
        x += g.width + gap
    sh = .22
    mask = mask.transform((w + int(h * sh), h), Image.AFFINE, (1, sh, -h * sh, 0, 1, 0), Image.BICUBIC)
    mask = mask.crop(mask.getbbox()).resize((int(width * K), int(height * K)), Image.LANCZOS)
    art = Image.new("RGBA", mask.size, WHITE + (0,))
    art.putalpha(mask)
    return art


def name(pr, cx, cy, w, h):
    pr.paste(wordmark(w, h), cx - w / 2, cy - h / 2)
    pr.note("JITTERZ", (cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2), None, WHITE, wide=True)


def scale(pr, x, y, r):
    d = pr.d
    for k in range(11):
        a = math.radians(-145 + 29 * k)
        q = 2.6 if k in (0, 5, 10) else 1.7
        px, py = x + r * math.sin(a), y - r * math.cos(a) * .94
        d.ellipse([px - q, py - q, px + q, py + q], fill=WHITE + (255,))


def _pedal(sc):
    pr, d = sc.print, sc.print.d
    for t, x in KNOBS:
        scale(pr, x, KNOB_Y, 47)
        label = {"Mod Depth": "MOD DEPTH", "Rate / Sens": "RATE / SENS."}.get(t, t.upper())
        pr.text((x, 149), label, SEMI, 18, WHITE, track=.5, bold=.3)
    loop = lambda x: (d.ellipse([x - 11, 124, x, 134], outline=WHITE + (255,), width=2), d.ellipse([x, 124, x + 11, 134], outline=WHITE + (255,), width=2))  # noqa: E731
    wave(d, KNOBS[0][1], 129, 22, 7)
    loop(KNOBS[1][1])
    quaver(d, KNOBS[2][1], 128)
    cog(d, KNOBS[3][1] - 11, 129, 5.4)
    wave(d, KNOBS[3][1] + 11, 129, 18, 5.5)
    for t, x in (("OUT", 144), ("IN", 388)):
        pr.text((x - 8 if t == "OUT" else x + 7, 34), t, SEMI, 17, WHITE, track=.5, bold=.3)
    arrow(d, 156, 33, True)
    arrow(d, 374, 33, False)
    pr.text((CX + 1, 29), "9V DC", SEMI, 17, WHITE, track=.5, bold=.3)
    for n, x, left, right in TOGGLES:
        stack(pr, x - 24, 230, left)
        stack(pr, x + 24, 230, right)
        icons(d, n, x, ICON_Y)
    skipping_grain(pr, (38, 303, 200, 490), 0)
    skipping_grain(pr, (326, 303, 488, 490), 1)
    tempo_chart(pr)
    burst(d, LED[0], LED[1], 13, 19, 10, WHITE + (255,), 2)
    for t, x, mid in (("LATCHING", FOOT["Latch"][0], -34), ("MOMENTARY", FOOT["Hold"][0], 34)):
        seen = len(pr.texts)                               # letters on a curve: their upright boxes would read as overlaps
        pr.arc_text(x, FOOT["Latch"][1], 45, mid, t, SEMI, 17.4, WHITE, track=1.7)
        del pr.texts[seen:]
    name(pr, *WORD)
    y = MARK_Y
    for a, b in ((140, CX - MARK_W / 2 - 8), (CX + MARK_W / 2 + 8, 386)):
        d.line([(a, y), (b, y)], fill=WHITE + (255,), width=2)
    pr.mark(gc_mark, CX, y, MARK_W, WHITE)


def _deck(sc, widgets):
    pr, d = sc.print, sc.print.d
    for x, t in zip(COLS, ("LOOP", "MOVE", "PLAY", "OURS")):
        pr.text((x, HEAD_Y), t, BOLD, 20, DIM, track=2.8)
    for x in RULES:
        d.line([(x, HEAD_Y - 8), (x, 592)], fill=SOFT + (255,), width=1.2)
    for c in widgets:
        if c.get("label"):
            pr.text(c["label_at"], c["label"], BOLD, 18.5, WHITE, track=.6)
    x, y, w, h = TAPE
    sc.screen(x + w / 2, y + h / 2, w, h, (118, 122, 140), bezel=5, height=.05, metal=.85, rough=.3, radius=9)
    d.rounded_rectangle([x, y, x + w, y + h], radius=9, fill=GLASS_DARK + (255,))


def slabs(*ids):
    shell = dict(color=NAVY, finish="gloss", bevel=.085, finish_opts=dict(rough=.30, coat=.55, spec=.35), ink_glow=.34)
    out = dict(pedal=dict(id="pedal", rect=list(PEDAL), height=.90, radius=24, jacks=[(1, 462)], **shell),
               deck=dict(id="deck", rect=list(DECK), height=.40, radius=18, **shell),
               box=dict(id="box", rect=list(BOX), height=.46, radius=22, **shell))
    return [out[i] for i in ids]


def build(widgets):
    sc = stomp3d.Scene(slabs=slabs("pedal", "deck"), styles=styles(), camera=dict(zoom=.985, sy=-.010))
    _pedal(sc)
    _deck(sc, widgets)
    for n, x, _, _ in TOGGLES:
        sc.toggle(n, x, TOG_Y, pos=(1, 0, -1), s=1.0, plain="flat")
    skin.scene(sc, widgets, SEMI, window=GLASS_DARK, rim=RIM, key=(44, 52, 104))
    return sc


def build_more(widgets):
    sc = stomp3d.Scene(slabs=slabs("box"), styles=styles(), camera=dict(zoom=.985, sy=-.010))
    pr, d = sc.print, sc.print.d
    for c in widgets:
        if c.get("label"):
            pr.text(c["label_at"], c["label"], BOLD, 20, WHITE, track=1.0)
    d.line([(290, 52), (290, 576)], fill=SOFT + (255,), width=1.2)
    d.line([(492, 52), (492, 576)], fill=SOFT + (255,), width=1.2)
    # how it works, drawn: the tape that never stops, the piece that is kept
    x, y, w, h = VIEW
    sc.screen(x + w / 2, y + h / 2, w, h, (118, 122, 140), bezel=7, height=.06, metal=.85, rough=.3, radius=12)
    d.rounded_rectangle([x, y, x + w, y + h], radius=12, fill=GLASS_DARK + (255,))

    def tape(x0, x1, cy, col, amp, start=0):
        for i in range(int((x1 - x0) / 5)):
            u = start + i * 5
            a = amp * (.18 + .82 * abs(math.sin(u * .047) * math.sin(u * .011 + 1.3))) * (1 if (u % 90) > 8 else .3)
            d.line([(x0 + i * 5, cy - a), (x0 + i * 5, cy + a)], fill=col + (255,), width=2.6)

    tape(x + 40, x + 420, y + 100, (110, 124, 190), 30)
    tape(x + 330, x + 420, y + 100, WHITE, 30, 290)
    d.line([(x + 425, y + 60), (x + 425, y + 140)], fill=(236, 84, 70, 255), width=3)
    pr.text((x + 40, y + 42), "RECORDING, ALL THE TIME", SEMI, 20, DIM, track=1.4, anchor="lm")
    pr.text((x + 437, y + 100), "PRESS", SEMI, 20, (255, 128, 112), track=1.4, anchor="lm", bold=.3)
    for k in range(4):
        tape(x + 40 + k * 100, x + 130 + k * 100, y + 248, WHITE, 30 * (1 if k < 3 else .9), 290)
        d.line([(x + 135 + k * 100, y + 220), (x + 135 + k * 100, y + 276)], fill=SOFT + (255,), width=1.4)
    pr.text((x + 40, y + 190), "THE LAST PIECE GOES ROUND", SEMI, 20, DIM, track=1.4, anchor="lm")
    pr.text((x + 40, y + 326), "Release: the tape runs again. Latch turns the switch over.", SEMI, 20, WHITE, track=.3, anchor="lm")
    pr.text((x + 40, y + 356), "Auto presses it for you, on the MPC's beat or from the playing.", SEMI, 20, WHITE, track=.3, anchor="lm")
    name(pr, 690, 522, 270, 58)
    pr.mark(gc_mark, 1076, 522, 170, WHITE)
    skin.scene(sc, widgets, SEMI, window=GLASS_DARK, rim=RIM, key=(44, 52, 104))
    return sc
