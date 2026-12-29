"""bent_spec.py - Jitterz's BENT page: what goes on the midnight-enamel board (drawn by tools/bent_board.py, the family's shared
board; this file only says what is on this plugin's board).

The board is the stutter's workings with the lid off: the echo chip in the middle, the ring of its memory round it, a crystal
that clocks it, and the capacitors that feed it. The bends:
  SKIP    a scratch on the memory's address       -> the loop jumps like a scratched disc
  STICK   the needle catches                      -> a few milliseconds buzz on and on
  ROT     cells that die                          -> holes in the loop
  STARVE  the clock's supply pulled down          -> pitch and length lurch
  SAG     a tired battery                         -> grit and fewer steps
  CROSS   address lines changed over              -> the slices play in the wrong order
  WHINE   the clock bleeds into the output        -> a squeal that follows the loop
  BEND    the toggle that switches all of it in (down = the stock pedal)
Midnight solder mask, a cicada in the copper (it says one thing over and over), REV GC-163.

Q-Links in COLUMNS (the house direction): the shared bent_board.py draws two rows of four panels, so this file registers a
two-column layout at run time (as other plugins of the family do); bent_board.py stays byte-identical.
"""
from PIL import Image, ImageDraw

import bent_board as bb

bb.MASKS["midnight enamel"] = dict(sub=(12, 16, 42), pour=(28, 40, 92), hi=(52, 70, 138), hi2=(92, 110, 176), hatch=(34, 46, 100),
                                   panel=(8, 11, 30), line=(232, 236, 248), dim=(176, 186, 222), edge=(6, 8, 22), bevel=(96, 112, 172))

# ---- the cicada ----------------------------------------------------------------------------------------------------
_mascot = bb.mascot_mask


def _mascot_mask(kind, x, y, s=1.0):
    """A cicada from above: two long veined wings, a broad head with far-set eyes, and its own call drawn either side."""
    if kind != "cicada":
        return _mascot(kind, x, y, s)
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    at = lambda px, py: (bb.P(x + px * s), bb.P(y + py * s))  # noqa: E731
    cur = lambda a, b, c, e: [tuple(q) for q in bb.bezier(a, b, c, e, 30)]  # noqa: E731
    poly = lambda pts, f=255: d.polygon([at(*p) for p in pts], fill=f)  # noqa: E731
    line = lambda pts, w=2.4, f=255: d.line([at(*p) for p in pts], fill=f, width=bb.PW(w * s), joint="curve")  # noqa: E731
    oval = lambda cx, cy, rx, ry, f=255: d.ellipse([at(cx - rx, cy - ry), at(cx + rx, cy + ry)], fill=f)  # noqa: E731
    for sx in (-1, 1):
        c = lambda px, py: (70 + sx * px, py)  # noqa: E731
        wing = cur(c(14, 46), c(52, 58), c(66, 120), c(40, 164)) + cur(c(40, 164), c(24, 150), c(8, 110), c(8, 60))
        line(wing + wing[:1], 3.4)
        line(cur(c(14, 52), c(34, 74), c(40, 118), c(38, 156)), 2)
        line(cur(c(13, 56), c(20, 90), c(24, 116), c(25, 140)), 2)
        for v in ((c(36, 100), c(55, 104)), (c(40, 126), c(54, 128)), (c(33, 82), c(47, 74))):
            line(list(v), 1.8)
        oval(70 + sx * 24, 28, 8, 8)                                             # eyes
        line([(70 + sx * 12, 18), (70 + sx * 28, 6), (70 + sx * 36, -4)], 2)    # antennae
        line([c(20, 44), c(38, 34), c(48, 40)], 2.6)                             # legs
        for k in range(3):                                                       # the call, in pieces
            d.arc([at(70 + sx * 62 - 18 - 9 * k, 24 - 18 - 9 * k), at(70 + sx * 62 + 18 + 9 * k, 24 + 18 + 9 * k)],
                  (-40 if sx > 0 else 140), (40 if sx > 0 else 220), fill=255, width=bb.PW(2.4 * s))
    poly(cur((48, 24), (52, 8), (88, 8), (92, 24)) + cur((92, 24), (84, 36), (56, 36), (48, 24)))           # head
    oval(70, 46, 21, 14)                                                                                  # thorax
    body = cur((52, 58), (50, 94), (60, 126), (70, 138)) + cur((70, 138), (80, 126), (90, 94), (88, 58))
    poly(body)
    for k in range(5):
        yy = 70 + k * 13
        line(cur((52 + k * 2, yy), (62, yy + 6), (78, yy + 6), (88 - k * 2, yy)), 2.2, 0)
    return m, [], []


bb.mascot_mask = _mascot_mask

# ---- the two-column layout -----------------------------------------------------------------------------------------
COL_X = (40, 962)
ROW_Y = (44, 186, 328, 470)


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


_layout = bb.control_layout


def _control_layout(ctl, row, col):
    out = _layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":
            wd.update(y=wd["y"] - 4, h=48)
    return out


bb.control_layout = _control_layout
bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts -----------------------------------------------------------------------------------------------------
CHIP = (640, 286)


def parts(d, lyr):
    _ = lyr
    for r in (170, 138):                                                    # the ring of the memory
        d.ellipse([bb.P(CHIP[0] - r), bb.P(CHIP[1] - r), bb.P(CHIP[0] + r), bb.P(CHIP[1] + r)], outline=(232, 236, 248, 130), width=int(bb.P(1.4)))
    bb.dip(d, 474, 112, 8, 88, 34, ("ADDRESS", "A0 - A7"), socket=False, print_size=13)
    bb.crystal(d, 446, 278, "4 MHz")
    bb.dip(d, 560, 520, 8, 108, 32, ("SUPPLY", "9V ?"), socket=False, print_size=13)
    bb.electrolytic(d, 466, 420, 24, "47u")
    bb.ceramic(d, 462, 522, 13, "2n2")
    bb.trimpot(d, 806, 98, 28, 65)
    bb.silk_text(d, (786, 91), "CLOCK", 13, anchor="ra")
    bb.film_box(d, 852, 384, 50, 26, "100n")
    bb.glass_diode(d, 860, 286, (206, 110, 44), (30, 30, 30))


SPEC = dict(
    mask="midnight enamel",
    title="JITTERZ",
    rev="REV GC-163",
    mascot=("cicada", 578, 210, 0.90),
    seed=163,
    top=[
        dict(kind="knob", param="Skip", name="Skip", pad_dx=LPAD, to=(428, 112),
             path=[lpad(0), (364, lpad(0)[1]), (380, lpad(0)[1] - 16), (380, 128), (396, 112), (428, 112)]),
        dict(kind="knob", param="Stick", name="Stick", pad_dx=LPAD, to=(420, 278),
             path=[lpad(1), (364, lpad(1)[1]), (380, 278), (420, 278)]),
        dict(kind="knob", param="Rot", name="Rot", pad_dx=LPAD, to=(442, 420),
             path=[lpad(2), (366, lpad(2)[1]), (400, 420), (442, 420)]),
        dict(kind="knob", param="Starve", name="Starve", pad_dx=LPAD, to=(449, 522),
             path=[lpad(3), (366, lpad(3)[1]), (382, lpad(3)[1] - 16), (382, 536), (396, 522), (449, 522)]),
    ],
    bottom=[
        dict(kind="knob", param="Sag", name="Sag", pad_dx=RPAD, to=(806, 84),
             path=[rpad(0), (822, rpad(0)[1]), (806, rpad(0)[1] + 16), (806, 84)]),
        dict(kind="knob", param="Cross", name="Cross", pad_dx=RPAD, to=(877, 286),
             path=[rpad(1), (948, rpad(1)[1]), (916, 286), (877, 286)]),
        dict(kind="knob", param="Whine", name="Whine", pad_dx=RPAD, to=(877, 384),
             path=[rpad(2), (932, rpad(2)[1]), (900, 384), (877, 384)]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(518, 112), (560, 112), (596, 140)],
        [(472, 278), (506, 278)],
        [(490, 420), (520, 420), (540, 400)],
        [(475, 522), (500, 522)],
        [(806, 112), (806, 136), (770, 172)],
        [(843, 286), (810, 286)],
        [(827, 384), (794, 384), (770, 360)],
    ],
    vias=[(770, 172), (596, 140)],
    parts=parts,
    tape=[],
    wires=[((854, 408), (620, 520), (400, 420), (450, 136), (232, 236, 248))],
    leads=[],
    glue=[],
    kapton=[],
    sticker=(706, 50, 5),
    notes=[
        (398, 50, "scratched", 19, -3),
        (346, 236, "it catches", 18, -3),
        (372, 476, "dead cells", 18, -2),
        (424, 566, "starving", 19, -3),
        (846, 52, "tired cell", 17, -3),
        (846, 240, "swapped!", 17, -3),
        (838, 428, "clock leaks", 17, -3),
    ],
    arrows=[],
    skulls=[(650, 514, 11)],
    stars=[(560, 52), (930, 560)],
    tag=(744, 512),
    legend=(574, 566),
)

PRODUCT = "Jitterz"
TABS = ["PEDAL", "MORE", "BENT"]
ACTIVE = 2
DEMO = {"Skip": (0.55, "55 %"), "Stick": (0.3, "30 %"), "Rot": (0.2, "20 %"), "Starve": (0.0, "0 %"),
        "Sag": (0.4, "40 %"), "Cross": (0.7, "70 %"), "Whine": (0.15, "15 %"), "Bend": (1, "")}
