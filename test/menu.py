"""Draws the menu pages and fails when anything overlaps, leaves its page or doesn't fit its text."""
import json, sys, os
from PIL import Image, ImageDraw, ImageFont
Z = 12
out = sys.argv[1] if len(sys.argv) > 1 else "menu"
here = os.path.dirname(os.path.abspath(__file__))
icons = "rainbow disappear ghost bomb faster superfast slower flashbang bit sub follow raid notecolor".split()
font = next(f for f in ("/usr/share/fonts/truetype/liberation/LiberationSansNarrow-Regular.ttf", "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed.ttf") if os.path.exists(f))
F = lambda size: ImageFont.truetype(font, max(6, int(size * Z * 0.85)))
rows = [json.loads(l) for l in sys.stdin]
pages = {r["id"]: r for r in rows if r["kind"] == "page"}
groups = {}
for r in rows:
    if r["kind"] == "group": groups.setdefault(r["parent"], []).append(r["id"])
offsets = {r["id"]: r.get("y", 0) for r in rows if r["kind"] == "group"}
for r in rows:
    if "y" in r and r.get("page") in offsets: r["y"] += offsets[r["page"]]
items = {}
for r in rows:
    if r["kind"] not in ("page", "group", "view"): items.setdefault(r["page"], []).append(r)
bad = 0
def lines(d, text, size, w, wrap):
    if not wrap: return [text]
    all, now = [], ""
    for word in text.split():
        if now and d.textlength(now + " " + word, F(size)) > w * Z: all.append(now); now = word
        else: now = (now + " " + word).strip()
    return all + [now]
def write(d, text, x, y, w, h, size, color, side=0, wrap=False):
    global bad
    s = size
    while True:
        ls = lines(d, text, s, w, wrap)
        if max(d.textlength(l, F(s)) for l in ls) <= w * Z and len(ls) * s * 1.15 <= h + 0.6: break
        s -= 0.1
        if s < size * 0.6: print("DOES NOT FIT:", text); bad += 1; break
    for i, l in enumerate(ls):
        t = d.textlength(l, F(s)); px = x * Z + [0, (w * Z - t) / 2, w * Z - t][side]
        d.text((px, (y + h / 2 + (i - (len(ls) - 1) / 2) * s * 1.15) * Z), l, font=F(s), fill=color, anchor="lm")
def icon(im, r, x, y, s):
    p = Image.open(f"{here}/../assets/{icons[r['icon']]}{'-on' if r['on'] else ''}.png").convert("RGBA").resize((int(s * Z),) * 2)
    im.paste(p, (int(x * Z), int(y * Z)), p)
made = []
for id, page in pages.items():
    for g in groups.get(id, [None]):
        list_ = items.get(id, []) + (items.get(g, []) if g else [])
        list_ = [r for r in list_ if r["text"] or r["kind"] != "text"]
        im = Image.new("RGB", (int(page["w"] * Z) + 24, int(page["h"] * Z) + 24), (22, 26, 40)); im2 = Image.new("RGB", (int(page["w"] * Z), int(page["h"] * Z)), (30, 35, 52)); d = ImageDraw.Draw(im2)
        box = lambda x, y, w, h, c, r=1.2: d.rounded_rectangle((x * Z, y * Z, (x + w) * Z, (y + h) * Z), r * Z, fill=c)
        for i, r in enumerate(list_):
            x, y, w, h, k, t = r["x"], r["y"], r["w"], r["h"], r["kind"], r["text"]
            if x < 0 or y < 0 or x + w > page["w"] + .01 or y + h > page["h"] + .01: print("OUTSIDE:", r); bad += 1
            for o in list_[i + 1:]:
                if x + w > o["x"] + .01 and o["x"] + o["w"] > x + .01 and y + h > o["y"] + .01 and o["y"] + o["h"] > y + .01: print("OVERLAP:", k, t, "/", o["kind"], o["text"]); bad += 1
            if k == "text": write(d, t, x, y, w, h, r["size"], "#%06x" % r["color"], r["side"], r["wrap"])
            elif k == "button": box(x, y, w, h, (58, 66, 92)); write(d, t, x + 2, y, w - 4, h, 4, "white", 1)
            elif k == "key": box(x, y, w, h, (58, 66, 92)); write(d, t, x + .5, y, w - 1, h, 4.5, "white", 1)
            elif k == "tile": box(x, y, w, h, (58, 66, 92)); icon(im2, r, x + 1, y + 1, w - 2)
            elif k == "image": icon(im2, r, x, y, w)
            elif k == "toggle": write(d, t, x, y, w - 22, h, 4, "white"); box(x + w - 14, y + 1, 14, 5, (40, 130, 220) if r["on"] else (70, 74, 90), 2.5); q = x + w - (5 if r["on"] else 14); d.ellipse((q * Z, (y + 1) * Z, (q + 5) * Z, (y + 6) * Z), fill="white")
            elif k == "stepper": write(d, t, x, y, w - 42, h, 4, "white"); box(x + w - 40, y + .5, 40, 6, (45, 51, 72)); write(d, "<", x + w - 39, y, 5, h, 4, "white", 1); write(d, ">", x + w - 6, y, 5, h, 4, "white", 1); write(d, str(r["value"]), x + w - 32, y, 24, h, 4, "white", 1)
            elif k == "field": box(x, y, w, h, (16, 19, 30)); write(d, t, x + 2, y, w - 4, h, 4, "white")
            elif k == "tabs":
                n = t.split("|")
                for j, a in enumerate(n): c = w / len(n); j or box(x, y, c, h, (40, 130, 220)); write(d, a, x + j * c + 1, y, c - 2, h, 4, "white", 1)
        im.paste(im2, (12, 12)); made.append(im)
W = 3 * max(i.width for i in made); X = Y = H = 0; sheet = Image.new("RGB", (W, sum(i.height for i in made)), (12, 14, 22))
for i in made:
    if X + i.width > W: X = 0; Y += H; H = 0
    sheet.paste(i, (X, Y)); X += i.width; H = max(H, i.height)
sheet.crop((0, 0, W, Y + H)).save(out + ".png")
print(len(made), "pages,", bad, "problems"); sys.exit(bad > 0)
