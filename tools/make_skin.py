#!/usr/bin/env python3
"""Jitterz skin: writes the Plugin Skins folder (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

  PEDAL   the pedal (four clear knobs, five levers, the big dial, two footswitches) and its deck: the held piece on a tape,
          HOLD and LATCH keys, and four Q-Link columns of four.
  MORE    Mix, Tone, Width, Fade | Level, Engage, Latch, Hold.
  BENT    the circuit-bent board (tools/bent_board.py + tools/bent_spec.py), two Q-Link columns.

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir> [--page more]]
MIT, (c) 2026 GreasyCratez.
"""
import argparse
import json
import math
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, button_data, knob_overlay_data, overlay_component)  # noqa: E402
import bent_board  # noqa: E402
import bent_spec  # noqa: E402
import face3d as F  # noqa: E402
import stomp3d     # noqa: E402
import skin        # noqa: E402

FONT_SEMI = F.SEMI
VALUE_COL = (240, 243, 252)
SS = 4
P, CHOICES, BOOLS, DEMO, TEXTS, PARAMS = {}, {}, [], {}, {}, []

# Q-Link columns, top to bottom
COLUMNS = {"": [["Length", "Feedback", "Dry Out", "Loop Size"], ["Mod Depth", "Rate / Sens", "Mod Mode", "Source"],
                ["Effect", "Auto", "Sync", "Quantize"], ["Ratchet", "Slide", "Chip", "Reverse"]],
           "more": [["Mix", "Tone", "Width", "Fade"], ["Level", "Engage", "Latch", "Hold"]]}
PAGES = (("PEDAL", ""), ("MORE", "more"))
TAPE_FRAMES = 96


def H(name):
    return "Parameter %d" % P[name]


def font(size):
    return ImageFont.truetype(FONT_SEMI, size)


def read_params(path):
    with open(path, encoding="utf-8") as f:
        params = json.load(f)["params"]
    for p in params:
        n = p["name"]
        P[n] = p["index"] if "index" in p else len(PARAMS)
        PARAMS.append(n)
        if p.get("choices") and p.get("kind") != "bool":
            CHOICES[n] = list(p["choices"])
        if p.get("kind") == "bool":
            BOOLS.append(n)
        DEMO[n] = float(p["default"])
        TEXTS[n] = p["display"] + (" " + p["label"] if p.get("label") else "")
    for cols in list(COLUMNS.values()) + [bent_spec.qlink_columns(bent_spec.SPEC)]:
        for c in cols:
            for n in c:
                if n not in P:
                    sys.exit("make_skin: no parameter called %r" % n)


# ------------------------------------------------------------------------------------------------------------------ widgets
def pill(size, pill_w, pill_h=34, text=None, track=.3):
    def draw(w, on):
        ink = F.NAVY if on else F.WHITE
        im = Image.new("RGBA", (w["w"] * SS, w["h"] * SS), ((236, 238, 248) if on else ink) + (0,))
        d = ImageDraw.Draw(im)
        cx, cy = im.width / 2, im.height / 2
        if on:
            d.rounded_rectangle([cx - pill_w * SS / 2, cy - pill_h * SS / 2, cx + pill_w * SS / 2, cy + pill_h * SS / 2], radius=7 * SS, fill=(236, 238, 248, 255))
        f = ImageFont.truetype(FONT_SEMI, int(size * SS))
        x = cx - stomp3d.text_width(FONT_SEMI, int(size * SS), text, track * SS) / 2
        for c in text:
            d.text((x, cy + size * SS * .35), c, font=f, fill=ink + (255,), anchor="ls")
            x += f.getlength(c) + track * SS
        return im.resize((w["w"], w["h"]), Image.LANCZOS)
    return draw


def key(wg, p, cx, cy, text, w=128, label=None, **more):
    img = "key_%s" % str(more.get("id", p)).lower().replace(" ", "_")
    wg.append(dict(kind="button", param=p, cx=cx, cy=cy, w=w, h=48, sizes=[21], text=text, lit=(236, 92, 76), ink=F.WHITE, ink_on=(20, 10, 14),
                   off=img + "_off.png", on=img + "_on.png", pad=10, pad_y=10, pure=1.0, glow=.6, label=label, label_at=(cx, cy - 41), **more))


def widgets_of(page):
    wg = []
    if page == "":
        for p, x in F.KNOBS:
            wg.append(dict(kind="knob", id="face " + p, param=p, cx=x, cy=F.KNOB_Y, wy=None, size=F.FACE_KNOB, style="clear"))
        wg.append(dict(kind="knob", id="face Length", param="Length", cx=F.DIAL[0], cy=F.DIAL[1], wy=None, size=F.DIAL_KNOB, style="dial"))
        red = [(255, 44, 30), (255, 44, 30)]
        wg.append(dict(kind="led", param="Latch", id="lamp Latch", cx=F.LED[0], cy=F.LED[1], r=8.5, colors=red[:1], off=(100, 20, 22), strip="led_latch.png", frames=2, glow_box=46))
        for p in ("Latch", "Hold"):
            wg.append(dict(kind="stomp", id="stomp " + p, param=p, cx=F.FOOT[p][0], cy=F.FOOT[p][1], size=F.FOOT_D))

        def knob(p, x, y):
            wg.append(dict(kind="knob", param=p, cx=x + F.KX, cy=y, wx=x + F.VX, wy=y + 15, size=F.DECK_KNOB, style="dclear", ww=F.WIN_W, wh=F.WIN_H,
                           label={"Rate / Sens": "RATE/SENS"}.get(p, p.upper()), label_at=(x + F.VX - (2 if p == "Rate / Sens" else 0), y - 19)))

        def words(p, c, r, names, size, widths, gap, rows=1):
            x, y, n, per = F.COLS[c], F.ROWS[r], len(names), len(names) // rows
            left = x - sum(widths) / 2
            for i, t in enumerate(names):
                k, w = i % per, widths[i % per]
                top = y + 13 - 25 if rows == 1 else y - 36 + 48 * (i // per)
                wg.append(dict(kind="legend", param=p, idx=i, n=n, x=left + sum(widths[:k]), y=top, w=int(w), h=50 if rows == 1 else 48, text=t, size=size, track=.3,
                               draw_img=pill(size, int(w) - gap, text=t), img="%s_%d" % (p.lower().replace(" ", "_"), i)))
            wg[-1].update(label=p.upper(), label_at=(x, y - 28 if rows == 1 else y - 47))

        for c, col in enumerate(COLUMNS[""]):
            for r, p in enumerate(col):
                if p == "Loop Size":
                    words(p, c, r, ("SHORT", "MED", "LONG"), 19, (59, 48, 53), 4)
                elif p == "Mod Mode":
                    words(p, c, r, ("UP", "SMOOTH", "DOWN"), 17, (48, 70, 53), 3)
                elif p == "Source":
                    words(p, c, r, ("LFO", "BOTH", "ENV"), 19, (52, 58, 50), 5)
                elif p == "Effect":
                    words(p, c, r, ("LAYER", "LOOP", "MUTE"), 17, (53, 64, 48), 3)
                elif p == "Auto":
                    words(p, c, r, ("GATE", "OFF", "DUCK"), 19, (56, 50, 56), 5)
                elif p == "Sync":
                    words(p, c, r, ("FREE", "MPC"), 20, (68, 68), 8)
                elif p == "Quantize":
                    words(p, c, r, ("OFF", "1/16", "1/8", "1/4"), 19, (66, 66), 8, rows=2)
                elif p == "Reverse":
                    key(wg, p, F.COLS[c], F.ROWS[r] + 13, "REVERSE", label="REVERSE")
                else:
                    knob(p, F.COLS[c], F.ROWS[r])
        for p, (x, y) in F.TOPKEYS.items():
            key(wg, p, x, y, p.upper(), w=108, id="top " + p, label="MOMENTARY" if p == "Hold" else "LATCHING")
    else:
        for c, col in enumerate(COLUMNS["more"]):
            for r, p in enumerate(col):
                x, y = F.BCOLS[c], F.BROWS[r]
                if p in ("Engage", "Latch", "Hold"):
                    key(wg, p, x, y + 20, {"Engage": "ENGAGED", "Latch": "LATCH", "Hold": "HOLD"}[p], w=136, id="more " + p, label={"Engage": "PEDAL", "Latch": "LATCHING", "Hold": "MOMENTARY"}[p])
                else:
                    wg.append(dict(kind="knob", id="more " + p, param=p, cx=x, cy=y, wx=x, wy=y + 43, size=F.BIG_KNOB, style="dclear", ww=112, wh=27,
                                   label=p.upper(), label_at=(x, y - 43)))
    return wg


# ------------------------------------------------------------------------------------------------------------------ live pictures
def dial_strip(ch, frames=81):
    """The clear pointer of the big dial: a moulded beak with a dark line, turning on the round knob."""
    k = ch.a["knobs"]["face Length"]
    v = {n: (k[n][0] - k["c"][0], k[n][1] - k["c"][1]) for n in ("ex", "ey", "ez")}
    R = 1.0                                              # ex, ey are one knob radius long; z = 0 is the top
    top = k["path"][-1][1]
    half = int(F.DIAL_KNOB * .92)
    size = 2 * half
    cx, cy = (int(round(c)) for c in k["c"])
    ox, oy = k["c"][0] - cx, k["c"][1] - cy
    strip = Image.new("RGBA", (size, size * frames), (0, 0, 0, 0))
    shape = [(0.0, 1.62), (.10, 1.53), (.20, .72), (.40, .08), (.37, -.26), (.23, -.45), (0.0, -.50), (-.23, -.45), (-.37, -.26), (-.40, .08), (-.20, .72), (-.10, 1.53)]
    for fi in range(frames):
        a = math.radians(-150 + 300 * fi / (frames - 1))
        sn, cs = math.sin(a), math.cos(a)

        def at(side, along, z):
            r_x, r_y = (along * sn + side * cs) * R, (along * cs - side * sn) * R
            return tuple((half + (ox, oy)[i] + v["ex"][i] * r_x + v["ey"][i] * r_y + v["ez"][i] * z) * SS for i in (0, 1))

        def layer():
            im = Image.new("RGBA", (size * SS,) * 2, (220, 230, 248, 0))
            return im, ImageDraw.Draw(im)

        out, d = layer()
        d.polygon([(x + 3 * SS, y + 5 * SS) for x, y in (at(s, l, top * .55) for s, l in shape)], fill=(0, 2, 16, 105))
        out = out.filter(ImageFilter.GaussianBlur(2 * SS))
        for z, fill, line in ((top - .045, (150, 166, 204, 120), (40, 50, 96, 230)), (top + .06, (226, 234, 252, 112), (255, 255, 255, 255))):
            im, d = layer()
            pts = [at(s, l, z) for s, l in shape]
            d.polygon(pts, fill=fill)
            d.line(pts + pts[:2], fill=line, width=int(2.0 * SS), joint="curve")
            out.alpha_composite(im)
        im, d = layer()
        d.line([at(-.23, .0, top + .05), at(-.14, .72, top + .05), at(-.055, 1.42, top + .05)], fill=(255, 255, 255, 190), width=int(2.6 * SS))
        d.line([at(.25, -.15, top + .05), at(.20, .16, top + .05)], fill=(255, 255, 255, 150), width=int(2.2 * SS))
        d.line([at(0, .34, top + .065), at(0, 1.45, top + .065)], fill=(12, 18, 52, 255), width=int(3.6 * SS))
        x, y = at(0, 0, top + .055)
        q = 7.5 * SS
        d.ellipse([x - q, y - q * .97, x + q, y + q * .97], fill=(150, 160, 190, 235), outline=(255, 255, 255, 230), width=int(1.4 * SS))
        d.line([(x - q * .55, y + q * .35), (x + q * .55, y - q * .35)], fill=(30, 36, 70, 255), width=int(2 * SS))
        out.alpha_composite(im)
        strip.paste(out.resize((size, size), Image.LANCZOS), (0, fi * size))
    return strip, [cx - half, cy - half, size, size]


def tape_strip(ch):
    """The deck's picture, following Length: the tape so far (dim), then the kept piece (white) going round and round."""
    x, y, w, h = F.TAPE
    box = ch.rect(x + 8, y + 8, w - 16, h - 16)
    bw, bh = box[2:]
    strip = Image.new("RGBA", (bw, bh * TAPE_FRAMES), (0, 0, 0, 0))

    def amp(u):
        return (.16 + .84 * abs(math.sin(u * .071) * math.sin(u * .019 + 1.1))) * (1.0 if (u % 57) > 6 else .28)

    for f in range(TAPE_FRAMES):
        v = f / (TAPE_FRAMES - 1)
        im = Image.new("RGBA", (bw * SS, bh * SS), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        piece = 18 + 128 * v ** 1.15
        now = bw * .34
        c, a = bh * SS / 2, bh * .40 * SS
        for i in range(0, int(now / 4)):
            u = 400 + i * 4 - now
            kept = i * 4 >= now - piece
            d.line([(i * 4 * SS, c - a * amp(u)), (i * 4 * SS, c + a * amp(u))], fill=(226, 232, 255, 255) if kept else (92, 106, 168, 255), width=int(2.2 * SS))
        px = now + 4
        rep = 0
        while px < bw:
            fade = max(.30, 1 - rep * .11)
            for i in range(int(piece / 4)):
                u = 400 - piece + i * 4
                xx = px + i * 4
                if xx < bw - 2:
                    d.line([(xx * SS, c - a * amp(u)), (xx * SS, c + a * amp(u))], fill=(226, 232, 255, int(255 * fade)), width=int(2.2 * SS))
            d.line([((px + piece + 1) * SS, c - a * 1.05), ((px + piece + 1) * SS, c + a * 1.05)], fill=(236, 92, 76, int(200 * fade)), width=int(1.6 * SS))
            px += piece + 5
            rep += 1
        d.line([(now * SS + 3 * SS, 0), (now * SS + 3 * SS, bh * SS)], fill=(236, 92, 76, 255), width=int(2.6 * SS))
        strip.paste(im.resize((bw, bh), Image.LANCZOS), (0, f * bh))
    return strip, box


def icon_marks(ch, x):
    """A warm ring round the icon of the chosen lever position: one film strip of three."""
    y0, y2 = F.ICON_Y[0] - 14, F.ICON_Y[2] + 14
    box = ch.rect(x - 16, y0, 32, y2 - y0)
    bw, bh = box[2:]
    strip = Image.new("RGBA", (bw, bh * 3), (255, 190, 90, 0))
    for k in range(3):
        im = Image.new("RGBA", (bw * SS, bh * SS), (255, 190, 90, 0))
        d = ImageDraw.Draw(im)
        cy = (ch.at(x, F.ICON_Y[k])[1] - box[1]) * SS
        d.rounded_rectangle([SS * 2, cy - 12 * SS, bw * SS - SS * 2, cy + 12 * SS], radius=7 * SS, fill=(255, 176, 66, 70), outline=(255, 190, 96, 255), width=int(1.8 * SS))
        strip.paste(im.resize((bw, bh), Image.LANCZOS), (0, k * bh))
    return strip, box


# ------------------------------------------------------------------------------------------------------------------ pages
R = "%d %d %d %d"
BGC = "ff3a281c"


def film_image(image, frames):
    return obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", image), ("numFrames", frames), ("handleName", "Data"))


class Page:
    def __init__(self, page, save):
        self.page = page
        self.ch = stomp3d.Chassis(os.path.join(HERE, "chassis_" + page if page else "chassis"))
        self.wg = skin.place(self.ch, widgets_of(page))
        for w in self.wg:
            if w["kind"] == "knob":
                w["strip"] = "ptr_%s_%s_%d.png" % (page or "pedal", w["style"], w["size"])
        self.dial = [w for w in self.wg if w.get("style") == "dial"]
        self.films, self.nexts = [], []                      # (name, image, frames, box, param)
        ivory = dict(color=(24, 28, 66), edge=(255, 255, 255, 40), r0=.0, r1=.60)
        skin.save_parts(self.ch, [w for w in self.wg if w.get("style") != "dial"], save,
                        {"clear": dict(ivory, width=4.6), "dclear": dict(ivory, width=4.0)}, FONT_SEMI)
        if page == "":
            for w in self.dial:
                strip, box = dial_strip(self.ch)
                save(w["strip"], strip)
                w.update(cell=box, knob=[0, 0, box[2], box[3]], value=None, frames=strip.height // strip.width)
            strip, box = tape_strip(self.ch)
            save("tape.png", strip)
            self.films.append(("tape", "tape.png", TAPE_FRAMES, box, "Length"))
            for name, x, _, _ in F.TOGGLES:
                st, n, box = self.ch.patch("tog", name)
                key_ = "tog_%s.png" % name.lower().replace(" ", "_")
                save(key_, st)
                self.films.append((name + " lever", key_, n, box, name))
                strip, b2 = icon_marks(self.ch, x)
                save("mark_%s.png" % name.lower().replace(" ", "_"), strip)
                self.films.append((name + " mark", "mark_%s.png" % name.lower().replace(" ", "_"), 3, b2, name))
                # one tap steps the lever: a touch area per position, stacked; only the present one is there and picks the next
                zone = self.ch.rect(x - 34, F.TOG_Y - 26, 68, F.ICON_Y[2] + 12 - (F.TOG_Y - 26))
                for i in range(3):
                    self.nexts.append((name, i, zone))
        touch = [w for w in self.wg if not str(w.get("id", "")).startswith(("face", "stomp", "lamp", "top"))]
        self.rects = [skin.qrect(touch, c, pad=16 if page == "more" else 2, ch=self.ch) for c in COLUMNS[page]]

    def ordered(self):
        return sorted(self.wg, key=lambda w: {"led": 0, "knob": 1, "legend": 2, "button": 3, "stomp": 4}[w["kind"]])

    def hold_lamp(self):
        return [w for w in self.wg if w.get("id") == "lamp Latch"]

    def children(self):
        out = [entry(n, "Image", film_image(img, fr), R % tuple(box), "No", "Hide", "Always", remap=[("Data", H(p))]) for n, img, fr, box, p in self.films]
        for w in self.ordered():
            remap = [("Data", H(w["param"]))]
            if w["param"] == "Hold" and w["kind"] in ("stomp", "button"):          # on while the finger is there
                out.extend(hold_strip(w, H("Hold")))
                continue
            if w["kind"] == "legend":
                out.append(entry("%s %d" % (w["param"], w["idx"]), "Button", button_data(w["img"] + "_on.png", w["img"] + "_off.png", w["idx"], w["n"]),
                                 R % (w["x"], w["y"], w["w"], w["h"]), "No", "Hide", "Always", remap=remap))
            else:
                out.append(skin.entry_for(w, H, remap))
        # the lamp is lit by Latch, and by Hold while Latch is off
        for w in self.hold_lamp():
            img = obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", "led_hold.png"))
            out.append(entry("hold lamp", "Image", img, R % tuple(w["box"]), "No", "Show", "Always", invalidating=["NonZero/" + H("Hold")]))
        for name, i, zone in self.nexts:
            out.append(entry("%s next %d" % (name, i), "Button", button_data("clear.png", "clear.png", (i + 1) % 3, 3), R % tuple(zone),
                             "No", "Hide", "Always", remap=[("Data", H(name))], invalidating=["IndexedEnabling/%d/3/%s" % (i, H(name))]))
        return out

    def preview(self, bg, assets, demo, texts, qrect=()):
        norm = lambda p: demo[p]  # noqa: E731
        im = bg.convert("RGBA")
        for _, img, fr, box, p in self.films:
            im.alpha_composite(stomp3d.frame(assets[img], int(round(norm(p) * (fr - 1))), fr), (int(box[0]), int(box[1])))
        for w in self.ordered():
            if w["kind"] == "legend":
                on = int(round(norm(w["param"]) * (w["n"] - 1))) == w["idx"]
                im.alpha_composite(assets[w["img"] + ("_on.png" if on else "_off.png")], (w["x"], w["y"]))
            else:
                skin.preview(im, w, assets, norm, texts.get(w["param"], ""), font(21), VALUE_COL)
        if norm("Hold") >= .5:
            for w in self.hold_lamp():
                im.alpha_composite(assets["led_hold.png"], tuple(w["box"][:2]))
        for q in qrect:
            x, y, w_, h = map(int, q.split())
            ImageDraw.Draw(im).rounded_rectangle([x, y, x + w_, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
        return im


def hold_strip(w, handle):
    """A press-and-hold key. A Button with ResetOnGestureEnd does nothing on a real MPC (0.1.0 "Instant", 0.1.1 "Hold": both
    reported from a Live III). A slider with it springs back there (Bladez's ribbon, played by the owner), so the key is a clear
    slider over its pictures. Where the finger lands is the value: the plugin takes anything above 0 as down. The slider starts
    EDGE px left of the key, so its zero end is never under the finger."""
    EDGE = 4 if skin.ident(w).startswith("more") else 16                         # MORE: inside its Q-Link frame
    x, y, bw, bh = w["box"]
    pics = []
    if w["kind"] != "stomp":
        img = lambda n: obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", n))  # noqa: E731
        pics = [entry(skin.ident(w) + " up", "Image", img(w["off"]), R % (x, y, bw, bh), "No", "Show", "Always"),
                entry(skin.ident(w) + " down", "Image", img(w["on"]), R % (x, y, bw, bh), "No", "Show", "Always", invalidating=["NonZero/" + handle])]
    data = obj(("version", 4), ("sliderType", "TrackAndThumb"), ("direction", "Horizontal"), ("thumbImage", "clear.png"), ("thumbTrackVisible", False),
               ("revealedImage", ""), ("revealType", "Normal"), ("handleName", "Data"))
    return pics + [entry(skin.ident(w), "Slider", data, R % (x - EDGE, y, bw + EDGE, bh), "No", "Show", "Always", remap=[("Data", "ResetOnGestureEnd/" + handle)])]


def no_repeats(definitions, names):
    for what, got in (("component definition", definitions), ("control", names)):
        twice = sorted({n for n in got if got.count(n) > 1})
        if twice:
            sys.exit("make_skin: %s name used twice: %s" % (what, ", ".join(twice)))


def build_tui(pages, cell_defs):
    defs = list(cell_defs.items())
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), BGC)))
    tabs, names = [], []
    for i, (tab, name) in enumerate(PAGES):
        kids = pages[name].children()
        names += [dict(dict(c)["componentData"])["name"] for c in kids]
        tabs.append(obj(("version", 1), ("tabName", tab), ("fnKeyIndex", i), ("fnKeySubIndex", 0),
                        ("componentDefinition", component_definition([], kids, BGC, bg_image="bg_%s.png" % tab.lower())), ("qlinkBoundsData", pages[name].rects)))
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    names += [dict(dict(c)["componentData"])["name"] for c in bchildren]
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", len(PAGES)), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, "ff0d1024", bg_image="bg_bent.png")), ("qlinkBoundsData", brects)))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    no_repeats([k for k, _ in defs], names)
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))
    return obj(("pageData", page))


def build_qlinks():
    def qmap(cols):
        m = {13 + c - 4 * r: P[p] for c, params in enumerate(cols) for r, p in enumerate(params)}
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))
    maps = [COLUMNS[n] for _, n in PAGES] + [bent_spec.qlink_columns(bent_spec.SPEC)]
    entries = [obj(("Tab", i + 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(c))) for i, c in enumerate(maps)]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))), ("Program Mode Q-Links", qmap(COLUMNS[""])))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene")
    ap.add_argument("--page", default="")
    a = ap.parse_args()
    read_params(a.params)
    if a.scene:
        wg = [{k: v for k, v in w.items() if k != "draw_img"} for w in widgets_of(a.page)]
        (F.build_more(wg) if a.page else F.build(wg)).export(a.scene)
        return
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        if name not in assets:
            assets[name] = im
            im.save(os.path.join(a.out, name), optimize=True)

    pages = {name: Page(name, save) for _, name in PAGES}
    for w in pages[""].hold_lamp():                                  # the lit lamp alone, shown while Hold is down
        save("led_hold.png", stomp3d.frame(assets["led_latch.png"], 1, 2))
    bgs = {}
    for tab, name in PAGES:
        bgs[name] = pages[name].ch.background()
        bgs[name].convert("RGB").save(os.path.join(a.out, "bg_%s.png" % tab.lower()), optimize=True)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)
    defs = {}
    for _, name in PAGES:
        defs.update(skin.defs(pages[name].wg, VALUE_COL, height=25.0))
    for name, data in (("TUI.json", build_tui(pages, defs)), ("Q-Links.json", build_qlinks())):
        with open(os.path.join(a.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(data) + "\n")

    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        busy = dict(DEMO, **{"Length": .55, "Effect": 0, "Loop Size": 1, "Auto": .5, "Mod Mode": 0, "Source": 1, "Feedback": .8, "Dry Out": .7, "Mod Depth": .66, "Rate / Sens": .82,
                             "Latch": 0, "Hold": 1, "Chip": .8, "Sync": 0, "Quantize": 2 / 3, "Reverse": 1, "Ratchet": .5, "Slide": .2, "Mix": .8, "Tone": .3, "Width": .6, "Fade": .25, "Level": .7, "Bend": 1})
        btxt = dict(TEXTS, **{"Length": "137 ms", "Feedback": "Runaway 5", "Dry Out": "70 %", "Mod Depth": "6.2 st", "Rate / Sens": "Sens 82", "Chip": "Broken 80",
                              "Ratchet": "Every 2", "Slide": "Fall 60", "Mix": "80 %", "Tone": "Dark 40", "Width": "60 %", "Fade": "25 %", "Level": "+1.2 dB"})
        for shot, name, q, dm, tx in (("PEDAL (clean)", "", (), DEMO, TEXTS), ("PEDAL", "", pages[""].rects, DEMO, TEXTS), ("PEDAL (held)", "", (), busy, btxt),
                                      ("MORE", "more", pages["more"].rects, DEMO, TEXTS), ("MORE (held)", "more", (), busy, btxt)):
            pages[name].preview(bgs[name], assets, dm, tx, q).convert("RGB").save(os.path.join(a.preview, "Jitterz - %s.png" % shot))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(os.path.join(a.preview, "Jitterz - BENT.png"))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    raw = sum(im.width * im.height * 4 for im in assets.values()) + (len(PAGES) + 1) * 1280 * 628 * 4
    print("make_skin: %d files, %.1f KB, %.1f MB unpacked" % (len(os.listdir(a.out)), total / 1024, raw / 1048576))


if __name__ == "__main__":
    main()
