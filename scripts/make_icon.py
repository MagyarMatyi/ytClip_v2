#!/usr/bin/env python3
"""Generates res/ytclip.ico and res/icon.png (requires: pip install pillow)."""
import os
from PIL import Image, ImageDraw, ImageFilter

S = 1024  # supersampled canvas
OUT = os.path.join(os.path.dirname(__file__), "..", "res")


def vgradient(size, top, bottom):
    img = Image.new("RGBA", (size, size))
    px = img.load()
    for y in range(size):
        t = y / (size - 1)
        c = tuple(round(top[i] + (bottom[i] - top[i]) * t) for i in range(3)) + (255,)
        for x in range(size):
            px[x, y] = c
    return img


def shadow(layer, dy=14, blur=18, alpha=90):
    a = layer.split()[3].point(lambda v: v * alpha // 255)
    sh = Image.new("RGBA", layer.size, (60, 0, 10, 0))
    sh.putalpha(a)
    sh = sh.filter(ImageFilter.GaussianBlur(blur))
    out = Image.new("RGBA", layer.size, (0, 0, 0, 0))
    out.paste(sh, (0, dy), sh)
    return out


def main():
    # background: rounded square with a vertical gradient
    bg = vgradient(S, (255, 95, 109), (195, 20, 50))
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle((32, 32, S - 32, S - 32), radius=230, fill=255)
    icon = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    icon.paste(bg, (0, 0), mask)

    # soft top highlight
    hl = Image.new("RGBA", (S, S), (255, 255, 255, 0))
    ImageDraw.Draw(hl).ellipse((-200, -520, S + 200, 420), fill=(255, 255, 255, 38))
    hl.putalpha(Image.composite(hl.split()[3], Image.new("L", (S, S), 0), mask))
    icon = Image.alpha_composite(icon, hl)

    # play triangle with rounded corners
    tri = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(tri)
    pts = [(420, 262), (420, 598), (708, 430)]
    cx = sum(p[0] for p in pts) / 3
    cy = sum(p[1] for p in pts) / 3
    k = 0.86  # shrink, then add a rounded stroke
    inner = [(cx + (x - cx) * k, cy + (y - cy) * k) for x, y in pts]
    d.polygon(inner, fill="white")
    d.line(inner + [inner[0], inner[1]], fill="white", width=48, joint="curve")
    for x, y in inner:
        d.ellipse((x - 24, y - 24, x + 24, y + 24), fill="white")
    icon = Image.alpha_composite(icon, shadow(tri))
    icon = Image.alpha_composite(icon, tri)

    # timeline with a highlighted clip range and two handles
    tl = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(tl)
    y, h = 790, 40
    d.rounded_rectangle((200, y - h // 2, 824, y + h // 2), radius=h // 2, fill=(255, 255, 255, 105))
    x1, x2 = 330, 694
    d.rounded_rectangle((x1, y - h // 2, x2, y + h // 2), radius=h // 2, fill="white")
    for x in (x1, x2):
        d.ellipse((x - 50, y - 50, x + 50, y + 50), fill="white")
        d.ellipse((x - 20, y - 20, x + 20, y + 20), fill=(214, 40, 70, 255))
    icon = Image.alpha_composite(icon, shadow(tl, dy=10, blur=12, alpha=80))
    icon = Image.alpha_composite(icon, tl)

    os.makedirs(OUT, exist_ok=True)
    icon.resize((512, 512), Image.LANCZOS).save(os.path.join(OUT, "icon.png"))
    sizes = [16, 24, 32, 48, 64, 128, 256]
    frames = [icon.resize((s, s), Image.LANCZOS) for s in sizes]
    frames[-1].save(os.path.join(OUT, "ytclip.ico"), format="ICO",
                    sizes=[(s, s) for s in sizes], append_images=frames[:-1])
    print("written:", os.path.join(OUT, "ytclip.ico"))


if __name__ == "__main__":
    main()
