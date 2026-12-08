#!/usr/bin/env python3
"""Draw the turn-by-turn maneuver icons (white on transparent) used by the
guidance banner: app/assets/maneuvers/<NAME>.png, one per maneuver name of
RouteClient::maneuverName(). Original drawings, same licence as the app.

Usage: python3 tools/icons/make_maneuver_icons.py   (needs Pillow)
"""
import math
import os

from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "app", "assets", "maneuvers")
SIZE = 160          # final pixels
SS = 4              # supersampling
S = SIZE * SS / 100.0   # drawing units are 0..100
W = 11              # stroke width (units)
WHITE = (255, 255, 255, 255)
FAINT = (255, 255, 255, 105)


def P(x, y):
    return (x * S, y * S)


def line(d, pts, color=WHITE, width=W):
    d.line([P(*p) for p in pts], fill=color, width=int(width * S), joint="curve")
    for p in (pts[0], pts[-1]):
        r = width * S / 2
        d.ellipse([P(*p)[0] - r, P(*p)[1] - r, P(*p)[0] + r, P(*p)[1] + r], fill=color)


def head(d, tip, angle_deg, color=WHITE, size=22):
    """Arrowhead with its tip at `tip`, pointing at angle (0 = up, + = clockwise)."""
    a = math.radians(angle_deg)
    ux, uy = math.sin(a), -math.cos(a)          # forward
    px, py = -uy, ux                            # right
    tx, ty = tip
    bx, by = tx - ux * size, ty - uy * size
    pts = [(tx, ty), (bx + px * size * 0.62, by + py * size * 0.62),
           (bx - px * size * 0.62, by - py * size * 0.62)]
    d.polygon([P(*p) for p in pts], fill=color)


def arm(start, angle_deg, length):
    a = math.radians(angle_deg)
    return (start[0] + math.sin(a) * length, start[1] - math.cos(a) * length)


def turn(d, angle, faint_straight=False, stem_top=52, length=32, x=50):
    base, bend = (x, 94), (x, stem_top)
    if faint_straight:
        line(d, [bend, (x, 10)], FAINT)
    end = arm(bend, angle, length)
    line(d, [base, bend, end])
    head(d, arm(end, angle, 14), angle)


def fork(d, side):
    """keep left/right: both branches, the one to take is solid."""
    base, bend = (50, 94), (50, 58)
    other = arm(bend, -side * 28, 30)
    line(d, [bend, other], FAINT)
    end = arm(bend, side * 28, 30)
    line(d, [base, bend, end])
    head(d, arm(end, side * 28, 14), side * 28)


def ramp(d, side):
    """ramp / exit: the main road goes on (faint), we leave it to one side."""
    line(d, [(50, 94), (50, 8)], FAINT)
    bend = (50, 62)
    end = arm(bend, side * 40, 26)
    top = (end[0] + side * 4, end[1] - 14)
    line(d, [(50, 94), bend, end, top])
    head(d, (top[0], top[1] - 12), 0)


def merge(d):
    line(d, [(84, 94), (70, 70), (50, 52)], FAINT)
    line(d, [(50, 94), (50, 30)])
    head(d, (50, 12), 0)


def uturn(d):
    # Up the left lane, around, back down: drawn for right-hand traffic.
    line(d, [(36, 94), (36, 40)])
    cx, cy, r = 52, 40, 16
    pts = [(cx + r * math.cos(math.radians(a)), cy - r * math.sin(math.radians(a)))
           for a in range(180, -1, -10)]
    line(d, pts)
    line(d, [(68, 40), (68, 62)])
    head(d, (68, 80), 180)


def roundabout(d):
    # Ring (faint) with the way through it solid: in at the bottom, round
    # anticlockwise, out to the right (right-hand traffic).
    cx, cy, r = 44, 46, 22
    d.ellipse([P(cx - r, cy - r)[0], P(cx - r, cy - r)[1], P(cx + r, cy + r)[0], P(cx + r, cy + r)[1]],
              outline=FAINT, width=int(W * S * 0.8))
    line(d, [(cx, 94), (cx, cy + r)])
    pts = [(cx + r * math.cos(math.radians(a)), cy - r * math.sin(math.radians(a)))
           for a in range(270, 359, 10)] + [(cx + r, cy)]
    line(d, pts)
    line(d, [(cx + r, cy), (cx + r + 14, cy)])
    head(d, (cx + r + 30, cy), 90)


def flag(d, x=50):
    line(d, [(x - 14, 92), (x - 14, 14)], width=8)
    cw, ch = 9, 9
    for row in range(4):
        for col in range(4):
            x0, y0 = x - 14 + col * cw, 14 + row * ch
            color = WHITE if (row + col) % 2 == 0 else FAINT
            d.rectangle([P(x0, y0), P(x0 + cw, y0 + ch)], fill=color)


def destination_side(d, side):
    line(d, [(50, 94), (50, 10)], FAINT)
    flag(d, 50 + side * 30 + (14 if side < 0 else 0) - (0 if side < 0 else 2))


ICONS = {
    "STRAIGHT": lambda d: (line(d, [(50, 94), (50, 30)]), head(d, (50, 12), 0)),
    "TURN_RIGHT": lambda d: turn(d, 90),
    "TURN_LEFT": lambda d: turn(d, -90),
    "SLIGHT_RIGHT": lambda d: turn(d, 45, faint_straight=True, stem_top=56),
    "SLIGHT_LEFT": lambda d: turn(d, -45, faint_straight=True, stem_top=56),
    "SHARP_RIGHT": lambda d: turn(d, 135, stem_top=22, length=40, x=34),
    "SHARP_LEFT": lambda d: turn(d, -135, stem_top=22, length=40, x=66),
    "KEEP_RIGHT": lambda d: fork(d, 1),
    "KEEP_LEFT": lambda d: fork(d, -1),
    "RAMP_RIGHT": lambda d: ramp(d, 1),
    "RAMP_LEFT": lambda d: ramp(d, -1),
    "EXIT_RIGHT": lambda d: ramp(d, 1),
    "EXIT_LEFT": lambda d: ramp(d, -1),
    "MERGE": merge,
    "UTURN": uturn,
    "ROUNDABOUT": roundabout,
    "ROUNDABOUT_EXIT": roundabout,
    "DESTINATION": lambda d: flag(d, 54),
    "DESTINATION_RIGHT": lambda d: destination_side(d, 1),
    "DESTINATION_LEFT": lambda d: destination_side(d, -1),
}


def main():
    os.makedirs(OUT, exist_ok=True)
    for name, draw in sorted(ICONS.items()):
        img = Image.new("RGBA", (SIZE * SS, SIZE * SS), (0, 0, 0, 0))
        draw(ImageDraw.Draw(img))
        img = img.resize((SIZE, SIZE), Image.LANCZOS)
        img.save(os.path.join(OUT, name + ".png"), optimize=True)
        print(name)


if __name__ == "__main__":
    main()
