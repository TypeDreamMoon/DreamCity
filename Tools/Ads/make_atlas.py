"""Pack advertisements' pictures into one atlas and write the adverts table that names them (City.md, Adverts).

    python make_atlas.py --spec atlas.json --fonts <UE>/Engine/Content/Slate/Fonts

The atlas is a square of --size texels (spec "size"), a grid of "grid" = (columns, rows) cells. Each ad of the spec is one
brand's picture in one or more versions, each version in a cell of its own -- or a span of cells, "span" (2:1 billboards span
four 512 x 1024 cells, 2048 x 1024) -- placed where its "at" says. A version is drawn in its face's own proportions first
(the picture centre-cropped to them, and a flat band of its brand's colour where the ad says "band"), then resized into its
cell's inner rectangle, "pad" texels in from each edge, the padding filled by stretching the picture's own edge outwards so a
lower mip bleeds no neighbour in. Nothing is written on the atlas: the city writes each ad's brand word over its "Words".

An ad's versions share where their words go and the ink they are written in, so a face may turn from one to the next while
its words stand: the ink is dark on a light ground and light on a dark one or on the band, judged over every version; the
tool says when the versions disagree.

What it writes beside "out":
    <name>.png           the atlas, sRGB, no words: import it with -run=DreamCityAdAtlas
    <name>_preview.png   the atlas with each ad's word set in its brand's face (the engine's Roboto / Droid fonts)
    <name>_true.png      every version in its true proportions, worded
    <name>.json          the manifest: the grid, each ad and where its versions are, and where each came from
    <name>.dcg           the adverts table, ready to import beside the brands table it names
"""
import argparse
import json
import os
import sys

from PIL import Image, ImageDraw, ImageFont, ImageStat

FACES = {"poster": (2, 3), "billboard": (2, 1), "banner": (1, 3), "screen": (16, 9), "square": (1, 1)}

FONT_FILES = {
    "Sans": "Roboto-Regular.ttf",
    "Bold": "Roboto-Bold.ttf",
    "Condensed": "Roboto-BoldCondensed.ttf",
    "Light": "Roboto-Light.ttf",
    "Black": "Roboto-Black.ttf",
    "Italic": "Roboto-Italic.ttf",
    "Mono": "DroidSansMono.ttf",
    "CJK": "DroidSansFallback.ttf",
}

# Where the words go on a face, as fractions of it: x, y, w, h.
TEXT_ZONES = {
    "top": (0.08, 0.05, 0.84, 0.20),
    "bottom": (0.08, 0.76, 0.84, 0.18),
    "left": (0.05, 0.22, 0.42, 0.56),
    "right": (0.53, 0.22, 0.42, 0.56),
    "centre": (0.08, 0.40, 0.84, 0.20),
}
BAND_FRACTION = 0.20
LIGHT_INK = (243, 239, 231)


def hex_rgb(value):
    value = value.lstrip("#")
    return tuple(int(value[i:i + 2], 16) for i in (0, 2, 4))


def crop_to(img, aspect):
    """The largest middle part of img in proportions aspect = (w, h)."""
    w, h = img.size
    want = aspect[0] / aspect[1]
    if w / h > want:
        nw = round(h * want)
        x = (w - nw) // 2
        return img.crop((x, 0, x + nw, h))
    nh = round(w / want)
    y = (h - nh) // 2
    return img.crop((0, y, w, y + nh))


def face_of(ad, path):
    face = crop_to(Image.open(path).convert("RGB"), FACES[ad["format"]])
    band = ad.get("band", "none")
    if band != "none":
        draw = ImageDraw.Draw(face)
        fw, fh = face.size
        colour = hex_rgb(ad["colour"])
        if band == "bottom":
            draw.rectangle((0, round(fh * (1 - BAND_FRACTION)), fw, fh), fill=colour)
        elif band == "top":
            draw.rectangle((0, 0, fw, round(fh * BAND_FRACTION)), fill=colour)
    return face


def words_of(ad):
    band = ad.get("band", "none")
    if band in ("bottom", "top"):
        y = 1 - BAND_FRACTION if band == "bottom" else 0.0
        return (0.08, y + BAND_FRACTION * 0.18, 0.84, BAND_FRACTION * 0.64)
    return TEXT_ZONES[ad.get("zone", "top")]


def zone_light(face, zone):
    fw, fh = face.size
    box = (round(zone[0] * fw), round(zone[1] * fh), round((zone[0] + zone[2]) * fw), round((zone[1] + zone[3]) * fh))
    return ImageStat.Stat(face.crop(box).convert("L")).mean[0]


def ink_of(ad, faces, zone):
    """Light on the band or a dark ground, else the brand's colour darkened; and whether the versions agree."""
    if ad.get("band", "none") != "none":
        return LIGHT_INK, True
    lights = [zone_light(f, zone) > 140 for f in faces]
    if all(lights):
        r, g, b = hex_rgb(ad["colour"])
        return (round(r * 0.55), round(g * 0.55), round(b * 0.55)), True
    return LIGHT_INK, not any(lights)


def needs_cjk(word):
    return any(ord(ch) > 0x2E7F for ch in word)


def set_word(face, zone, word, ink, font_name, fonts):
    fw, fh = face.size
    zx, zy, zw, zh = zone[0] * fw, zone[1] * fh, zone[2] * fw, zone[3] * fh
    draw = ImageDraw.Draw(face)
    file = FONT_FILES["CJK" if needs_cjk(word) else font_name]
    size = max(8, round(zh * 0.9))
    while True:
        font = ImageFont.truetype(os.path.join(fonts, file), size)
        left, top, right, bottom = draw.textbbox((0, 0), word, font=font)
        if (right - left <= zw * 0.92 and bottom - top <= zh * 0.84) or size <= 8:
            break
        size = round(size * 0.92)
    draw.text((zx + (zw - (right - left)) / 2 - left, zy + (zh - (bottom - top)) / 2 - top), word, font=font, fill=ink)


def pad_edges(inner, pad):
    w, h = inner.size
    out = Image.new("RGB", (w + 2 * pad, h + 2 * pad))
    out.paste(inner, (pad, pad))
    if pad > 0:
        out.paste(inner.crop((0, 0, w, 1)).resize((w, pad)), (pad, 0))
        out.paste(inner.crop((0, h - 1, w, h)).resize((w, pad)), (pad, pad + h))
        out.paste(inner.crop((0, 0, 1, h)).resize((pad, h)), (0, pad))
        out.paste(inner.crop((w - 1, 0, w, h)).resize((pad, h)), (pad + w, pad))
        for (sx, sy), (dx, dy) in (((0, 0), (0, 0)), ((w - 1, 0), (pad + w, 0)), ((0, h - 1), (0, pad + h)), ((w - 1, h - 1), (pad + w, pad + h))):
            out.paste(Image.new("RGB", (pad, pad), inner.getpixel((sx, sy))), (dx, dy))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--spec", required=True)
    ap.add_argument("--fonts", required=True, help="the engine's Engine/Content/Slate/Fonts")
    ap.add_argument("--size", type=int, default=0, help="the atlas's side, texels (the spec's \"size\" otherwise)")
    ap.add_argument("--out", default="", help="where to write, less its extension (the spec's \"out\" otherwise)")
    ap.add_argument("--package", default="", help="the texture the table names as its Atlas (the spec's \"package\" otherwise)")
    ap.add_argument("--table", default="", help="the adverts table's name (the spec's \"table\" otherwise)")
    ap.add_argument("--gen", default="", help="the pictures' spec (gen_ads.py's): a version named by its \"id\" takes its brand, word, colour, face, format, zone and band from it")
    ap.add_argument("--images", default="", help="where gen_ads.py wrote the pictures a version names by its \"id\": <images>/<id>.png")
    args = ap.parse_args()
    here = os.path.dirname(os.path.abspath(args.spec))
    with open(args.spec, encoding="utf-8") as f:
        spec = json.load(f)
    # Versions named by the pictures' ids: their files under --images, their ad's fields from the pictures' spec.
    items = {}
    if args.gen:
        with open(args.gen, encoding="utf-8") as f:
            items = {it["id"]: it for it in json.load(f)["items"]}
    for ad in spec["ads"]:
        for version in ad["versions"]:
            if "id" in version:
                # Whole paths: the spec, the pictures and the atlas may each be on a drive of its own.
                version.setdefault("image", os.path.join(os.path.abspath(args.images), version["id"] + ".png"))
                side = os.path.join(os.path.abspath(args.images), version["id"] + ".json")
                if os.path.exists(side):
                    with open(side, encoding="utf-8") as f:
                        version.setdefault("model", json.load(f).get("model"))
                for key in ("brand", "word", "category", "colour", "font", "format", "zone", "band"):
                    if key in items.get(version["id"], {}):
                        ad.setdefault(key, items[version["id"]][key])
    for key in ("out", "package", "table"):
        if getattr(args, key):
            spec[key] = os.path.abspath(args.out) if key == "out" else getattr(args, key)
    if not spec.get("out"):
        sys.exit("say where to write the atlas: --out <folder>/<name>, outside the plugin")
    size = args.size or spec["size"]
    cols, rows = spec["grid"]
    if size % cols or size % rows:
        sys.exit(f"a {size} texel atlas does not split into {cols} by {rows} cells")
    cell_w, cell_h = size // cols, size // rows
    pad = round(spec.get("pad", 16) * size / spec["size"])
    out = os.path.normpath(os.path.join(here, spec["out"]))
    os.makedirs(os.path.dirname(out), exist_ok=True)
    name = os.path.basename(out)

    atlas = Image.new("RGB", (size, size), (40, 40, 42))
    preview = atlas.copy()
    taken = {}
    sheet_faces = []
    ads_out = []
    for ad in spec["ads"]:
        sx, sy = ad.get("span", [1, 1])
        aspect = FACES[ad["format"]]
        faces = [face_of(ad, os.path.normpath(os.path.join(here, v["image"]))) for v in ad["versions"]]
        zone = words_of(ad)
        ink, agree = ink_of(ad, faces, zone)
        if not agree:
            print(f"warning: {ad['brand']}'s versions do not agree on a light or a dark ground for their words; light ink taken")
        cells = []
        for version, face in zip(ad["versions"], faces):
            cx, cy = version["at"]
            if cx % sx or cy % sy or cx + sx > cols or cy + sy > rows:
                sys.exit(f"{ad['brand']}: a {sx}x{sy} picture at ({cx},{cy}) is off the grid or off its multiple")
            for yy in range(cy, cy + sy):
                for xx in range(cx, cx + sx):
                    if (xx, yy) in taken:
                        sys.exit(f"cell ({xx},{yy}) taken by {taken[(xx, yy)]} and {ad['brand']}")
                    taken[(xx, yy)] = ad["brand"]
            rx, ry, rw, rh = cx * cell_w, cy * cell_h, sx * cell_w, sy * cell_h
            atlas.paste(pad_edges(face.resize((rw - 2 * pad, rh - 2 * pad), Image.LANCZOS), pad), (rx, ry))
            worded = face.copy()
            set_word(worded, zone, ad["word"], ink, ad.get("font", "Sans"), args.fonts)
            preview.paste(pad_edges(worded.resize((rw - 2 * pad, rh - 2 * pad), Image.LANCZOS), pad), (rx, ry))
            sheet_faces.append(worded)
            cells.append(cy * cols + cx)
        ads_out.append({
            "brand": ad["brand"], "word": ad["word"], "category": ad.get("category"), "colour": ad["colour"], "font": ad.get("font", "Sans"),
            "format": ad["format"], "shape": list(aspect), "span": [sx, sy], "cells": cells, "words": [round(v, 4) for v in zone],
            "ink": "#%02X%02X%02X" % ink, "band": ad.get("band", "none"),
            "versions": [{"image": v["image"], "model": v.get("model"), "at": v["at"]} for v in ad["versions"]],
        })

    atlas.save(out + ".png", "PNG")
    preview.save(out + "_preview.png", "PNG")
    thumb_h = 480
    thumbs = [f.resize((round(f.size[0] * thumb_h / f.size[1]), thumb_h), Image.LANCZOS) for f in sheet_faces]
    per_row, gap = spec.get("sheet_per_row", 8), 16
    lines = [thumbs[i:i + per_row] for i in range(0, len(thumbs), per_row)]
    sheet = Image.new("RGB", (max(sum(t.size[0] for t in l) + gap * (len(l) + 1) for l in lines), len(lines) * (thumb_h + gap) + gap), (28, 28, 30))
    for row, line in enumerate(lines):
        x = gap
        for t in line:
            sheet.paste(t, (x, gap + row * (thumb_h + gap)))
            x += t.size[0] + gap
    sheet.save(out + "_true.png", "PNG")

    manifest = {"name": name, "size": size, "grid": [cols, rows], "cell": [cell_w, cell_h], "pad": pad, "colour_space": "sRGB",
                "brands": spec["brands"], "package": spec["package"], "provenance": spec.get("provenance", ""), "ads": ads_out}
    with open(out + ".json", "w", encoding="utf-8") as f:
        json.dump(manifest, f, ensure_ascii=False, indent=2)

    table = spec.get("table", name)
    dcg = [f"// {table}: written by Tools/Ads/make_atlas.py from {os.path.basename(args.spec)}. {spec.get('provenance', '')}".rstrip(),
           f"adverts {table}", "{", f"    Brands = {spec['brands']};", f"    Atlas  = \"{spec['package']}\";",
           f"    Grid   = ({cols}, {rows});", f"    Pad    = {pad};"]
    for a in ads_out:
        cells = ", ".join(map(str, a["cells"]))
        span = "" if a["span"] == [1, 1] else f" Span = ({a['span'][0]}, {a['span'][1]});"
        words = ", ".join(f"{v:g}" for v in a["words"])
        dcg.append(f"    ad {a['brand']} {{ Cells = ({cells});{span} Shape = ({a['shape'][0]}, {a['shape'][1]}); Words = ({words}); Ink = \"{a['ink']}\"; }}")
    dcg.append("}")
    with open(out + ".dcg", "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(dcg) + "\n")
    print(f"wrote {out}.png, _preview, _true, .json and .dcg: {len(ads_out)} ads in {len(taken)} of {cols * rows} cells")
    return 0


if __name__ == "__main__":
    sys.exit(main())
