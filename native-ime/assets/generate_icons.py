#!/usr/bin/env python3
"""生成 Windows 11 Fluent 风格的离线拼音多分辨率 .ico 图标集。"""
import os
import subprocess
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

OUT_DIR = Path(__file__).resolve().parent / "icons"
SIZES = [(16, 16), (24, 24), (32, 32), (48, 48), (256, 256)]


def find_cjk_font() -> str:
    for p in [
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc",
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
    ]:
        if os.path.exists(p):
            return p
    out = subprocess.check_output(["fc-match", "-f", "%{file}", ":lang=zh"], text=True).strip()
    return out


def render_tile(text: str, top_rgb, bot_rgb, font_path: str, scale: float = 0.56) -> Image.Image:
    size = 256
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    grad = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    gd = ImageDraw.Draw(grad)
    pad = 16
    for y in range(pad, size - pad):
        t = (y - pad) / max(1, (size - 2 * pad - 1))
        c = tuple(int(top_rgb[i] + (bot_rgb[i] - top_rgb[i]) * t) for i in range(3))
        gd.line([(pad, y), (size - pad, y)], fill=(c[0], c[1], c[2], 255))
    mask = Image.new("L", (size, size), 0)
    ImageDraw.Draw(mask).rounded_rectangle([pad, pad, size - pad, size - pad], radius=48, fill=255)
    img.paste(grad, (0, 0), mask)
    draw = ImageDraw.Draw(img)
    draw.rounded_rectangle([pad, pad, size - pad, size - pad], radius=48, outline=(255, 255, 255, 52), width=4)
    font = ImageFont.truetype(font_path, int(size * scale))
    bbox = draw.textbbox((0, 0), text, font=font)
    tx = (size - (bbox[2] - bbox[0])) / 2 - bbox[0]
    ty = (size - (bbox[3] - bbox[1])) / 2 - bbox[1] - 4
    draw.text((tx, ty), text, font=font, fill=(255, 255, 255, 255))
    return img


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    font_path = find_cjk_font()
    icons = {
        "app.ico": render_tile("拼", (14, 122, 214), (0, 88, 172), font_path, 0.56),
        "zh.ico": render_tile("中", (14, 122, 214), (0, 88, 172), font_path, 0.56),
        "en.ico": render_tile("英", (78, 88, 102), (50, 58, 70), font_path, 0.54),
    }
    for name, img in icons.items():
        dst = OUT_DIR / name
        img.save(dst, format="ICO", sizes=SIZES)
        print(f"Generated {dst} ({dst.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
