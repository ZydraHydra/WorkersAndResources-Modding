#!/usr/bin/env python3
"""
GRML UI Overhaul — Procedural Skin Generator
Reads theme_tokens.json + skin_manifest.json, inspects source game assets,
generates GRML-themed replacements into VFS output directory.
"""

import json
import os
import sys
import subprocess
import shutil
from pathlib import Path
from typing import Dict, Any, List, Tuple, Optional
from dataclasses import dataclass
from enum import Enum

try:
    from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops, ImageOps
    import numpy as np
except ImportError as e:
    print(f"Missing dependency: {e}")
    print("Install: pip install pillow numpy")
    sys.exit(1)

# ──────────────────────────────────────────────────────────────────────────────
# Config & Paths
# ──────────────────────────────────────────────────────────────────────────────

SCRIPT_DIR = Path(__file__).parent
REPO_ROOT = SCRIPT_DIR.parent.parent.parent  # WorkersAndResources-Modding/
THEME_TOKENS = REPO_ROOT / "mods" / "GRMLUIOverhaul" / "docs" / "theme_tokens.json"
SKIN_MANIFEST = REPO_ROOT / "mods" / "GRMLUIOverhaul" / "docs" / "skin_manifest.json"
TEMPLATE_DIR = REPO_ROOT / "mods" / "GRMLUIOverhaul" / "docs" / "skin"
OUTPUT_ROOT = REPO_ROOT / "mods" / "GRMLUIOverhaul" / "media_overrides" / "GRMLUIOverhaul" / "media_soviet"
DIST_DIR = REPO_ROOT / "mods" / "GRMLUIOverhaul" / "dist"
PREVIEW_SHEET = DIST_DIR / "preview_sheet.png"

TEXCONV = shutil.which("texconv") or (REPO_ROOT / "tools" / "texconv.exe")

# ──────────────────────────────────────────────────────────────────────────────
# Theme Token Access
# ──────────────────────────────────────────────────────────────────────────────

class Theme:
    def __init__(self, tokens: Dict):
        self.palette = {k: v["hex"] for k, v in tokens["palette"].items()}
        self.palette_rgba = {k: tuple(v["rgba"]) for k, v in tokens["palette"].items()}
        self.typography = tokens["typography"]
        self.spacing = tokens["spacing"]
        self.rounding = tokens["rounding"]
        self.borders = tokens["borders"]
        self.button_states = tokens["button_states"]
        self.toggle = tokens["toggle_switch"]
        self.motifs = tokens["motifs"]
        self.transparency = tokens["transparency"]

    def color(self, key: str, alpha: Optional[float] = None) -> Tuple[int, int, int, int]:
        """Get RGBA tuple 0-255 for a palette key, optionally overriding alpha."""
        if key not in self.palette_rgba:
            raise KeyError(f"Palette key not found: {key}")
        r, g, b, a = self.palette_rgba[key]
        if alpha is not None:
            a = alpha
        return (int(r * 255), int(g * 255), int(b * 255), int(a * 255))

    def color_hex(self, key: str) -> str:
        return self.palette[key]

    def parse_color_spec(self, spec: str) -> Tuple[int, int, int, int]:
        """Parse color spec like 'accent_gold@0.45' or 'panel_alt'."""
        if "@" in spec:
            key, alpha_str = spec.split("@")
            return self.color(key.strip(), float(alpha_str))
        return self.color(spec.strip())

    def gradient(self, start_key: str, end_key: str, steps: int, vertical: bool = True) -> List[Tuple[int, int, int, int]]:
        sr, sg, sb, sa = self.palette_rgba[start_key]
        er, eg, eb, ea = self.palette_rgba[end_key]
        grad = []
        for i in range(steps):
            t = i / max(1, steps - 1)
            r = sr + (er - sr) * t
            g = sg + (eg - sg) * t
            b = sb + (eb - sb) * t
            a = sa + (ea - sa) * t
            grad.append((int(r * 255), int(g * 255), int(b * 255), int(a * 255)))
        return grad


# ──────────────────────────────────────────────────────────────────────────────
# Drawing Primitives
# ──────────────────────────────────────────────────────────────────────────────

def rounded_rect(draw: ImageDraw.ImageDraw, xy: Tuple[float, float, float, float],
                 radius: float, fill=None, outline=None, width: int = 1):
    x1, y1, x2, y2 = xy
    draw.rounded_rectangle(xy, radius=radius, fill=fill, outline=outline, width=width)


def nine_slice_grid(w: int, h: int, grid: Tuple[int, int]) -> List[Tuple[int, int, int, int]]:
    """Return 9-slice regions for a grid (cols, rows)."""
    cols, rows = grid
    cw, ch = w // cols, h // rows
    regions = []
    for ry in range(rows):
        for rx in range(cols):
            x1 = rx * cw
            y1 = ry * ch
            x2 = x1 + cw if rx < cols - 1 else w
            y2 = y1 + ch if ry < rows - 1 else h
            regions.append((x1, y1, x2, y2))
    return regions


def draw_button_states(theme: Theme, w: int, h: int, grid: Tuple[int, int],
                       radius: int) -> Image.Image:
    """Generate button atlas with 4 states × 9-slice."""
    states = ["default", "hover", "active", "disabled"]
    cols, rows = grid
    atlas = Image.new("RGBA", (w * len(states), h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(atlas)

    for si, state in enumerate(states):
        bs = theme.button_states[state]
        bg = theme.parse_color_spec(bs["bg"])
        border = theme.parse_color_spec(bs["border"])

        for ry in range(rows):
            for rx in range(cols):
                x1 = si * w + rx * (w // cols)
                y1 = ry * (h // rows)
                x2 = si * w + (rx + 1) * (w // cols) if rx < cols - 1 else si * w + w
                y2 = (ry + 1) * (h // rows) if ry < rows - 1 else h

                is_corner = (rx in (0, cols - 1)) and (ry in (0, rows - 1))
                is_edge = (rx in (0, cols - 1)) ^ (ry in (0, rows - 1))

                rounded_rect(draw, (x1, y1, x2, y2), radius if is_corner else 0,
                             fill=bg, outline=border if is_edge or is_corner else None, width=1)

    return atlas


def draw_checkbox(theme: Theme, size: int, state: str) -> Image.Image:
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    pad = 2
    r = 4
    if state == "on":
        box_bg = theme.parse_color_spec("accent_gold@0.25")
        box_border = theme.parse_color_spec("accent_gold")
        check_color = theme.parse_color_spec("accent_gold_bright")
    else:
        box_bg = theme.parse_color_spec("frame_bg")
        box_border = theme.parse_color_spec("border_strong")
        check_color = None

    rounded_rect(draw, (pad, pad, size - pad, size - pad), r, fill=box_bg, outline=box_border, width=2)

    if state == "on":
        cx, cy = size // 2, size // 2
        pts = [(cx - 6, cy), (cx - 1, cy + 5), (cx + 7, cy - 7)]
        draw.line(pts, fill=check_color, width=3, joint="curve")

    return img


def draw_radio_button(theme: Theme, size: int, state: str) -> Image.Image:
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    pad = 3
    r = size // 2 - pad
    cx, cy = size // 2, size // 2

    if state == "on":
        ring_bg = theme.parse_color_spec("accent_gold@0.25")
        ring_border = theme.parse_color_spec("accent_gold")
        dot_color = theme.parse_color_spec("accent_gold_bright")
    else:
        ring_bg = theme.parse_color_spec("frame_bg")
        ring_border = theme.parse_color_spec("border_strong")
        dot_color = None

    draw.ellipse((cx - r, cy - r, cx + r, cy + r), fill=ring_bg, outline=ring_border, width=2)

    if state == "on":
        dr = r - 4
        draw.ellipse((cx - dr, cy - dr, cx + dr, cy + dr), fill=dot_color)

    return img


def draw_slider_track(theme: Theme, w: int, h: int, radius: int) -> Image.Image:
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    track_bg = theme.parse_color_spec("frame_bg")
    track_border = theme.parse_color_spec("border_strong")
    rounded_rect(draw, (0, 0, w, h), radius, fill=track_bg, outline=track_border, width=1)
    return img


def draw_slider_grab(theme: Theme, size: int, state: str, radius: int) -> Image.Image:
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    pad = 2
    colors = {"normal": "accent_gold", "hover": "accent_gold_bright", "active": "accent_gold_bright"}
    color = theme.parse_color_spec(colors.get(state, "accent_gold"))
    rounded_rect(draw, (pad, pad, size - pad, size - pad), radius, fill=color, outline=None)
    return img


def draw_text_input(theme: Theme, w: int, h: int, state: str, radius: int) -> Image.Image:
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    states = {
        "normal": ("frame_bg", "border_strong"),
        "hover": ("frame_bg", "border_strong"),
        "focus": ("frame_bg", "accent_gold"),
        "disabled": ("panel_alt@0.4", "border_subtle"),
    }
    bg_key, border_key = states.get(state, ("frame_bg", "border_strong"))
    bg = theme.parse_color_spec(bg_key)
    border = theme.parse_color_spec(border_key)
    rounded_rect(draw, (0, 0, w, h), radius, fill=bg, outline=border, width=1)
    return img


def draw_combo_dropdown(theme: Theme, w: int, h: int, radius: int) -> Image.Image:
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    bg = theme.parse_color_spec("panel_base")
    border = theme.parse_color_spec("border_subtle")
    rounded_rect(draw, (0, 0, w, h), radius, fill=bg, outline=border, width=1)

    item_h = 24
    for i in range(h // item_h):
        y = i * item_h
        if i % 2 == 0:
            hover = theme.parse_color_spec("accent_gold@0.2")
            draw.rectangle((2, y + 2, w - 2, y + item_h - 2), fill=hover)
    return img


def draw_combo_control(theme: Theme, size: int, radius: int) -> Image.Image:
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    bg = theme.parse_color_spec("frame_bg")
    border = theme.parse_color_spec("border_strong")
    arrow = theme.parse_color_spec("text_primary")
    rounded_rect(draw, (0, 0, size, size), radius, fill=bg, outline=border, width=1)
    cx, cy = size // 2, size // 2
    pts = [(cx - 5, cy - 2), (cx + 5, cy - 2), (cx, cy + 4)]
    draw.polygon(pts, fill=arrow)
    return img


def draw_combo_arrow(theme: Theme, size: int) -> Image.Image:
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    arrow = theme.parse_color_spec("text_primary")
    cx, cy = size // 2, size // 2
    pts = [(cx - 6, cy - 2), (cx + 6, cy - 2), (cx, cy + 6)]
    draw.polygon(pts, fill=arrow)
    return img


def draw_combo_slider(theme: Theme, size: int) -> Image.Image:
    return draw_slider_track(theme, size, size, 4)


def draw_combo_selector(theme: Theme, size: int, radius: int) -> Image.Image:
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    bg = theme.parse_color_spec("accent_gold@0.2")
    border = theme.parse_color_spec("accent_gold")
    rounded_rect(draw, (1, 1, size - 1, size - 1), radius, fill=bg, outline=border, width=1)
    return img


def draw_solid_color(theme: Theme, size: Tuple[int, int], color_key: str) -> Image.Image:
    img = Image.new("RGBA", size, theme.parse_color_spec(color_key))
    return img


# ──────────────────────────────────────────────────────────────────────────────
# Menu / Large Asset Generators
# ──────────────────────────────────────────────────────────────────────────────

def generate_menu_background(theme: Theme, w: int, h: int, style: str) -> Image.Image:
    img = Image.new("RGBA", (w, h), theme.parse_color_spec("bg_primary"))
    draw = ImageDraw.Draw(img)
    if style == "soviet_industrial":
        for x in range(0, w, 64):
            draw.line((x, 0, x, h), fill=theme.parse_color_spec("border_subtle"), width=1)
        for y in range(0, h, 64):
            draw.line((0, y, w, y), fill=theme.parse_color_spec("border_subtle"), width=1)
        gold = theme.parse_color_spec("accent_gold")
        corner = 40
        draw.rectangle((0, 0, corner, 2), fill=gold)
        draw.rectangle((0, 0, 2, corner), fill=gold)
        draw.rectangle((w - corner, 0, w, 2), fill=gold)
        draw.rectangle((w - 2, 0, w, corner), fill=gold)
        draw.rectangle((0, h - 2, corner, h), fill=gold)
        draw.rectangle((0, h - corner, 2, h), fill=gold)
        draw.rectangle((w - corner, h - 2, w, h), fill=gold)
        draw.rectangle((w - 2, h - corner, w, h), fill=gold)
    elif style == "soviet_industrial_variant":
        gold = theme.parse_color_spec("accent_gold")
        gold_alpha = gold[:3] + (30,)
        for i in range(-h, w, 40):
            draw.line((i, 0, i + h, h), fill=gold_alpha, width=1)
    return img


def generate_menu_bar(theme: Theme, w: int, h: int) -> Image.Image:
    img = Image.new("RGBA", (w, h), theme.parse_color_spec("panel_base"))
    draw = ImageDraw.Draw(img)
    border = theme.parse_color_spec("border_subtle")
    draw.line((0, 0, w, 0), fill=border, width=1)
    gold = theme.parse_color_spec("accent_gold")
    draw.line((0, 2, w, 2), fill=gold, width=1)
    return img


def generate_logo(theme: Theme, w: int, h: int, text: str, subtitle: str = "",
                  font_name: str = "Segoe UI Bold", size: int = 48,
                  badge: str = "") -> Image.Image:
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    try:
        font = ImageFont.truetype("segoeuib.ttf", size)
        sub_font = ImageFont.truetype("segoeui.ttf", size // 2)
    except:
        font = ImageFont.load_default()
        sub_font = font

    color = theme.parse_color_spec("accent_gold_bright")
    bbox = draw.textbbox((0, 0), text, font=font)
    tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
    tx = (w - tw) // 2
    ty = (h - th) // 2 - (sub_font.size if subtitle else 0)
    draw.text((tx, ty), text, font=font, fill=color)

    if subtitle:
        sbbox = draw.textbbox((0, 0), subtitle, font=sub_font)
        stw, sth = sbbox[2] - sbbox[0], sbbox[3] - sbbox[1]
        stx = (w - stw) // 2
        sty = ty + th + 8
        draw.text((stx, sty), subtitle, font=sub_font, fill=theme.parse_color_spec("text_muted"))

    if badge:
        bfont = ImageFont.truetype("segoeuib.ttf", 16) if font_name != "Square" else font
        bbbox = draw.textbbox((0, 0), badge, font=bfont)
        btw, bth = bbbox[2] - bbbox[0], bbbox[3] - bbbox[1]
        pad = 8
        bx, by = w - btw - pad * 2, pad
        draw.rounded_rectangle((bx, by, bx + btw + pad * 2, by + bth + pad * 2), radius=6,
                               fill=theme.parse_color_spec("semantic_crimson"))
        draw.text((bx + pad, by + pad), badge, font=bfont, fill=theme.parse_color_spec("pill_crimson_text"))

    return img


def generate_panel_card(theme: Theme, w: int, h: int, title: str = "") -> Image.Image:
    img = Image.new("RGBA", (w, h), theme.parse_color_spec("panel_base"))
    draw = ImageDraw.Draw(img)
    border = theme.parse_color_spec("border_subtle")
    rounded_rect(draw, (0, 0, w, h), 6, fill=None, outline=border, width=1)
    if title:
        try:
            font = ImageFont.truetype("segoeuib.ttf", 18)
        except:
            font = ImageFont.load_default()
        draw.text((16, 12), title, font=font, fill=theme.parse_color_spec("accent_gold_bright"))
    return img


def generate_loading_spinner(theme: Theme, size: int, style: str, color_key: str,
                              frames: int = 8, badge: str = "") -> List[Image.Image]:
    color = theme.parse_color_spec(color_key)
    imgs = []
    for i in range(frames):
        img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
        draw = ImageDraw.Draw(img)
        cx, cy = size // 2, size // 2
        r = size // 2 - 4
        if style == "star":
            angle = i * (360 / frames)
            pts = []
            for j in range(10):
                a = angle + j * 36
                rad = r if j % 2 == 0 else r * 0.4
                pts.append((cx + rad * np.cos(np.radians(a)), cy + rad * np.sin(np.radians(a))))
            draw.polygon(pts, fill=color)
        elif style == "wheel":
            for j in range(frames):
                a1 = j * (360 / frames) + i * (360 / frames)
                a2 = a1 + (360 / frames) * 0.7
                alpha = 255 if j == i else 60
                c = color[:3] + (alpha,)
                draw.pieslice((cx - r, cy - r, cx + r, cy + r), a1, a2, fill=c)
        if badge:
            try:
                bfont = ImageFont.truetype("segoeuib.ttf", 14)
            except:
                bfont = ImageFont.load_default()
            bbbox = draw.textbbox((0, 0), badge, font=bfont)
            btw, bth = bbbox[2] - bbbox[0], bbbox[3] - bbbox[1]
            draw.text((cx - btw // 2, cy + r + 8), badge, font=bfont, fill=theme.parse_color_spec("semantic_crimson"))
        imgs.append(img)
    return imgs


def generate_photo_frame(theme: Theme, w: int, h: int) -> Image.Image:
    img = Image.new("RGBA", (w, h), theme.parse_color_spec("panel_base"))
    draw = ImageDraw.Draw(img)
    border = theme.parse_color_spec("border_subtle")
    rounded_rect(draw, (0, 0, w, h), 6, fill=None, outline=border, width=2)
    shadow = (0, 0, 0, 80)
    draw.rectangle((4, 4, w - 4, h - 4), outline=shadow, width=1)
    gold = theme.parse_color_spec("accent_gold")
    c = 20
    draw.line((4, 4, 4 + c, 4), fill=gold, width=2)
    draw.line((4, 4, 4, 4 + c), fill=gold, width=2)
    draw.line((w - 4 - c, 4, w - 4, 4), fill=gold, width=2)
    draw.line((w - 4, 4, w - 4, 4 + c), fill=gold, width=2)
    draw.line((4, h - 4, 4 + c, h - 4), fill=gold, width=2)
    draw.line((4, h - 4 - c, 4, h - 4), fill=gold, width=2)
    draw.line((w - 4 - c, h - 4, w - 4, h - 4), fill=gold, width=2)
    draw.line((w - 4, h - 4 - c, w - 4, h - 4), fill=gold, width=2)
    return img


def generate_strip(theme: Theme, w: int, h: int, wide: bool = False) -> Image.Image:
    img = Image.new("RGBA", (w, h), theme.parse_color_spec("panel_base"))
    draw = ImageDraw.Draw(img)
    border = theme.parse_color_spec("border_subtle")
    draw.line((0, 0, w, 0), fill=border, width=1)
    draw.line((0, h - 1, w, h - 1), fill=border, width=1)
    gold = theme.parse_color_spec("accent_gold")
    divs = 8 if wide else 5
    for i in range(1, divs):
        x = i * w // divs
        draw.line((x, 4, x, h - 4), fill=gold, width=1)
    return img


def generate_key_hint(theme: Theme, w: int, h: int, template: str, label: str = "",
                      highlight: bool = False) -> Image.Image:
    img = Image.new("RGBA", (w, h), theme.parse_color_spec("panel_alt"))
    draw = ImageDraw.Draw(img)
    border = theme.parse_color_spec("border_strong")
    rounded_rect(draw, (0, 0, w, h), 4, fill=None, outline=border, width=1)
    try:
        font = ImageFont.truetype("segoeui.ttf", 16)
        label_font = ImageFont.truetype("segoeuib.ttf", 12)
    except:
        font = label_font = ImageFont.load_default()

    if template in ("arrow_up", "arrow_down", "arrow_left", "arrow_right"):
        cx, cy = w // 2, h // 2
        arr_color = theme.parse_color_spec("accent_gold_bright")
        if template == "arrow_up":
            pts = [(cx, cy - 10), (cx - 8, cy + 5), (cx + 8, cy + 5)]
        elif template == "arrow_down":
            pts = [(cx, cy + 10), (cx - 8, cy - 5), (cx + 8, cy - 5)]
        elif template == "arrow_left":
            pts = [(cx - 10, cy), (cx + 5, cy - 8), (cx + 5, cy + 8)]
        else:
            pts = [(cx + 10, cy), (cx - 5, cy - 8), (cx - 5, cy + 8)]
        draw.polygon(pts, fill=arr_color)
    else:
        text = label or "KEY"
        bbox = draw.textbbox((0, 0), text, font=font)
        tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
        tx = (w - tw) // 2
        ty = (h - th) // 2
        color = theme.parse_color_spec("accent_gold_bright") if highlight else theme.parse_color_spec("text_primary")
        draw.text((tx, ty), text, font=font, fill=color)

        if template in ("key_small", "key_big"):
            sub = "NUM" if "NUM" in template.upper() else ""
            if sub:
                sbbox = draw.textbbox((0, 0), sub, font=label_font)
                stw, sth = sbbox[2] - sbbox[0], sbbox[3] - sbbox[1]
                draw.text((tx + (tw - stw) // 2, ty - sth - 2), sub, font=label_font,
                          fill=theme.parse_color_spec("text_muted"))

    return img


def generate_mouse_hint(theme: Theme, w: int, h: int, template: str) -> Image.Image:
    img = Image.new("RGBA", (w, h), theme.parse_color_spec("panel_alt"))
    draw = ImageDraw.Draw(img)
    border = theme.parse_color_spec("border_strong")
    rounded_rect(draw, (0, 0, w, h), 4, fill=None, outline=border, width=1)
    cx, cy = w // 2, h // 2
    r = min(w, h) // 2 - 6

    colors = {
        "mouse_generic": "accent_gold",
        "mouse_lmb": "accent_gold",
        "mouse_rmb": "semantic_danger",
        "mouse_mmb": "accent_gold",
        "mouse_scroll": "accent_gold_bright",
    }
    color = theme.parse_color_spec(colors.get(template, "accent_gold"))

    if template == "mouse_scroll":
        draw.ellipse((cx - r, cy - r, cx + r, cx + r), outline=color, width=3)
        draw.line((cx, cy - r + 4, cx, cy - 2), fill=color, width=2)
        draw.line((cx, cy + 2, cx, cy + r - 4), fill=color, width=2)
    else:
        draw.ellipse((cx - r, cy - r, cx + r, cx + r), fill=color)
        if template == "mouse_lmb":
            draw.text((cx - 8, cy - 6), "L", font=ImageFont.load_default(), fill=(20, 20, 20, 255))
        elif template == "mouse_rmb":
            draw.text((cx - 8, cy - 6), "R", font=ImageFont.load_default(), fill=(20, 20, 20, 255))

    return img


def generate_mouse_gesture(theme: Theme, w: int, h: int, direction: str) -> Image.Image:
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    cx, cy = w // 2, h // 2
    color = theme.parse_color_spec("accent_gold_bright")

    if direction == "middle":
        r = 30
        draw.ellipse((cx - r, cy - r, cx + r, cx + r), outline=color, width=3)
        draw.ellipse((cx - r//2, cy - r//2, cx + r//2, cx + r//2), fill=color)
    else:
        length = 50
        if direction == "left":
            pts = [(cx + length, cy), (cx - length, cy - 15), (cx - length, cy + 15)]
        elif direction == "right":
            pts = [(cx - length, cy), (cx + length, cy - 15), (cx + length, cy + 15)]
        elif direction == "up":
            pts = [(cx, cy + length), (cx - 15, cy - length), (cx + 15, cy - length)]
        else:
            pts = [(cx, cy - length), (cx - 15, cy + length), (cx + 15, cy + length)]
        draw.polygon(pts, fill=color)

    return img


def generate_gamepad_set(theme: Theme, params: Dict) -> Dict[str, Image.Image]:
    result = {}
    bg = theme.parse_color_spec("panel_alt")
    border = theme.parse_color_spec("border_strong")
    radius = 4
    size = 64

    face_colors = {
        "A": theme.parse_color_spec(params["face_buttons"]["A"]),
        "B": theme.parse_color_spec(params["face_buttons"]["B"]),
        "X": theme.parse_color_spec(params["face_buttons"]["X"]),
        "Y": theme.parse_color_spec(params["face_buttons"]["Y"]),
    }
    dpad = theme.parse_color_spec(params["dpad"])
    shoulder = theme.parse_color_spec(params["shoulders"])
    trigger = theme.parse_color_spec(params["triggers"])
    stick = theme.parse_color_spec(params["sticks"])
    start_back = theme.parse_color_spec(params["start_back"])

    def make_btn(label: str, color) -> Image.Image:
        img = Image.new("RGBA", (size, size), bg)
        draw = ImageDraw.Draw(img)
        rounded_rect(draw, (0, 0, size, size), radius, fill=None, outline=border, width=1)
        cx, cy = size // 2, size // 2
        r = size // 3
        draw.ellipse((cx - r, cy - r, cx + r, cx + r), fill=color)
        try:
            font = ImageFont.truetype("segoeuib.ttf", 20)
        except:
            font = ImageFont.load_default()
        bbox = draw.textbbox((0, 0), label, font=font)
        tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
        draw.text((cx - tw // 2, cy - th // 2), label, font=font, fill=(20, 20, 20, 255))
        return img

    for lbl, clr in face_colors.items():
        result[f"xinput_{lbl.lower()}"] = make_btn(lbl, clr)

    for name, dirs in [("up", (0, -1)), ("down", (0, 1)), ("left", (-1, 0)), ("right", (1, 0))]:
        img = Image.new("RGBA", (size, size), bg)
        draw = ImageDraw.Draw(img)
        rounded_rect(draw, (0, 0, size, size), radius, fill=None, outline=border, width=1)
        cx, cy = size // 2, size // 2
        pts = [(cx + dirs[0] * 20, cy + dirs[1] * 20),
               (cx - dirs[1] * 12, cy - dirs[0] * 12),
               (cx + dirs[1] * 12, cy + dirs[0] * 12)]
        draw.polygon(pts, fill=dpad)
        result[f"xinput_dpad_{name}"] = img

    img = Image.new("RGBA", (size, size), bg)
    draw = ImageDraw.Draw(img)
    rounded_rect(draw, (0, 0, size, size), radius, fill=None, outline=border, width=1)
    result["xinput_dpad"] = img

    for side in ["lb", "rb"]:
        img = Image.new("RGBA", (size, size), bg)
        draw = ImageDraw.Draw(img)
        rounded_rect(draw, (0, 0, size, size), radius, fill=None, outline=border, width=1)
        cx, cy = size // 2, size // 2
        draw.ellipse((cx - 15, cy - 15, cx + 15, cy + 15), outline=shoulder, width=2)
        try:
            font = ImageFont.truetype("segoeuib.ttf", 14)
        except:
            font = ImageFont.load_default()
        draw.text((cx - 5, cy - 7), side.upper(), font=font, fill=shoulder)
        result[f"xinput_{side}"] = img

    for side in ["lt", "rt"]:
        img = Image.new("RGBA", (size, size), bg)
        draw = ImageDraw.Draw(img)
        rounded_rect(draw, (0, 0, size, size), radius, fill=None, outline=border, width=1)
        cx, cy = size // 2, size // 2
        draw.ellipse((cx - 18, cy - 18, cx + 18, cy + 18), fill=trigger)
        try:
            font = ImageFont.truetype("segoeuib.ttf", 14)
        except:
            font = ImageFont.load_default()
        draw.text((cx - 5, cy - 7), side.upper(), font=font, fill=(20, 20, 20, 255))
        result[f"xinput_{side}"] = img

    for side in ["ls", "rs"]:
        img = Image.new("RGBA", (92, 92), bg)
        draw = ImageDraw.Draw(img)
        cx, cy = 46, 46
        draw.ellipse((cx - 35, cy - 35, cx + 35, cx + 35), outline=stick, width=2)
        draw.ellipse((cx - 15, cy - 15, cx + 15, cy + 15), fill=stick)
        result[f"xinput_{side}"] = img

    for name, label in [("start", "☰"), ("back", "⮌")]:
        img = Image.new("RGBA", (size, size), bg)
        draw = ImageDraw.Draw(img)
        rounded_rect(draw, (0, 0, size, size), radius, fill=None, outline=border, width=1)
        cx, cy = size // 2, size // 2
        try:
            font = ImageFont.truetype("segoeuib.ttf", 24)
        except:
            font = ImageFont.load_default()
        draw.text((cx - 6, cy - 12), label, font=font, fill=start_back)
        result[f"xinput_{name}"] = img

    return result


def generate_joystick_set(theme: Theme, params: Dict) -> Dict[str, Image.Image]:
    result = {}
    bg = theme.parse_color_spec("panel_alt")
    border = theme.parse_color_spec("border_strong")
    pov = theme.parse_color_spec(params["pov"])
    buttons = theme.parse_color_spec(params["buttons"])
    sliders = theme.parse_color_spec(params["sliders"])
    rotz = theme.parse_color_spec(params["rotz"])

    for i in range(4):
        for name, dirs in [("up", (0, -1)), ("down", (0, 1)), ("left", (-1, 0)), ("right", (1, 0))]:
            img = Image.new("RGBA", (64, 64), bg)
            draw = ImageDraw.Draw(img)
            rounded_rect(draw, (0, 0, 64, 64), 4, fill=None, outline=border, width=1)
            cx, cy = 32, 32
            pts = [(cx + dirs[0] * 20, cy + dirs[1] * 20),
                   (cx - dirs[1] * 12, cy - dirs[0] * 12),
                   (cx + dirs[1] * 12, cy + dirs[0] * 12)]
            draw.polygon(pts, fill=pov)
            result[f"joystick_pov{i+1}_{name}"] = img

        img = Image.new("RGBA", (64, 64), bg)
        draw = ImageDraw.Draw(img)
        rounded_rect(draw, (0, 0, 64, 64), 4, fill=None, outline=border, width=1)
        result[f"joystick_pov{i+1}_middle"] = img

    for i in range(1, 3):
        img = Image.new("RGBA", (92 if i == 2 else 128, 92 if i == 2 else 128), bg)
        draw = ImageDraw.Draw(img)
        cx, cy = img.width // 2, img.height // 2
        draw.ellipse((cx - 35, cy - 35, cx + 35, cx + 35), outline=buttons, width=2)
        draw.ellipse((cx - 15, cy - 15, cx + 15, cy + 15), fill=buttons)
        result[f"joystick_main_{i}"] = img

    img = Image.new("RGBA", (64, 64), bg)
    draw = ImageDraw.Draw(img)
    rounded_rect(draw, (0, 0, 64, 64), 4, fill=None, outline=border, width=1)
    result["joystick_button"] = img

    for i in range(1, 6):
        img = Image.new("RGBA", (128, 128), bg)
        draw = ImageDraw.Draw(img)
        cx, cy = 64, 64
        draw.rectangle((cx - 10, 20, cx + 10, 108), fill=sliders)
        draw.ellipse((cx - 18, cy - 18, cx + 18, cy + 18), outline=sliders, width=2)
        result[f"joystick_slider_{i}"] = img

    for v in [1, 2]:
        img = Image.new("RGBA", (96, 128), bg)
        draw = ImageDraw.Draw(img)
        cx, cy = 48, 64
        draw.ellipse((cx - 30, cy - 30, cx + 30, cy + 30), outline=rotz, width=2)
        draw.arc((cx - 25, cy - 25, cx + 25, cy + 25), 45, 315, fill=rotz, width=3)
        result[f"joystick_rotate_z_{v}"] = img

    return result


# ──────────────────────────────────────────────────────────────────────────────
# Font Atlas Generator (BMFont)
# ──────────────────────────────────────────────────────────────────────────────

def generate_font_atlas(theme: Theme, params: Dict) -> Tuple[str, Image.Image]:
    face = params["face"]
    size = params["size"]
    bold = params.get("bold", False)
    italic = params.get("italic", False)
    outline = params.get("outline", False)
    color_key = params.get("color", "text_primary")
    outline_color_key = params.get("outline_color", "bg_primary")
    y_adj = params.get("y_adj", 0.0)
    charset = params.get("chars", "standard_latin")

    color = theme.parse_color_spec(color_key)
    outline_color = theme.parse_color_spec(outline_color_key)

    try:
        if bold:
            font_path = "segoeuib.ttf" if "Segoe" in face else "consolab.ttf"
        else:
            font_path = "segoeui.ttf" if "Segoe" in face else "consola.ttf"
        font = ImageFont.truetype(font_path, size)
    except:
        font = ImageFont.load_default()

    if charset == "standard_latin":
        chars = [chr(i) for i in range(32, 127)] + [chr(i) for i in range(160, 256)]
    elif charset == "cyrillic_latin":
        chars = [chr(i) for i in range(32, 127)] + [chr(i) for i in range(0x400, 0x460)]
    else:
        chars = list(charset)

    glyphs = []
    max_h = 0
    for ch in chars:
        bbox = font.getbbox(ch)
        w, h = bbox[2] - bbox[0], bbox[3] - bbox[1]
        if w > 0 and h > 0:
            glyphs.append((ch, w, h))
            max_h = max(max_h, h)

    padding = 2
    atlas_w = 1024
    rows = []
    cur_row = []
    cur_x = 0
    row_h = 0

    for ch, gw, gh in glyphs:
        if cur_x + gw + padding > atlas_w:
            rows.append((cur_row, row_h))
            cur_row = []
            cur_x = 0
            row_h = 0
        cur_row.append((ch, gw, gh, cur_x, 0))
        cur_x += gw + padding
        row_h = max(row_h, gh)
    if cur_row:
        rows.append((cur_row, row_h))

    atlas_h = sum(rh + padding for _, rh in rows) + padding
    atlas = Image.new("RGBA", (atlas_w, atlas_h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(atlas)

    fnt_lines = [
        f'info face="{face}" size={size} bold={1 if bold else 0} italic={1 if italic else 0} charset="" unicode=1 stretchH=100 smooth=1 aa=1 padding=0,0,0,0 spacing=1,1 outline={1 if outline else 0}',
        f'common lineHeight={int(max_h * 1.2)} base={int(max_h * 0.8)} scaleW={atlas_w} scaleH={atlas_h} pages=1 packed=0 alphaChnl=1 redChnl=0 greenChnl=0 blueChnl=0',
        f'page id=0 file="{face}.png"',
        f'chars count={len(glyphs)}'
    ]

    y_offset = padding
    char_id = 0
    for row, row_h in rows:
        x_offset = padding
        for ch, gw, gh, _, _ in row:
            if outline:
                for dx in [-1, 0, 1]:
                    for dy in [-1, 0, 1]:
                        if dx != 0 or dy != 0:
                            draw.text((x_offset + dx, y_offset + dy + int(y_adj * size)), ch, font=font, fill=outline_color)
            draw.text((x_offset, y_offset + int(y_adj * size)), ch, font=font, fill=color)

            fnt_lines.append(
                f'char id={ord(ch)} x={x_offset} y={y_offset} width={gw} height={gh} '
                f'xoffset=0 yoffset={int(y_adj * size)} xadvance={gw + 1} page=0 chnl=15'
            )
            x_offset += gw + padding
            char_id += 1
        y_offset += row_h + padding

    fnt_lines.append("kernings count=0")
    fnt_content = "\n".join(fnt_lines)

    return fnt_content, atlas


# ──────────────────────────────────────────────────────────────────────────────
# INI Template Processing
# ──────────────────────────────────────────────────────────────────────────────

def process_ini_template(template_path: Path, substitutions: Dict[str, str]) -> str:
    if not template_path.exists():
        return ""
    content = template_path.read_text(encoding="utf-8")
    for key, val in substitutions.items():
        content = content.replace(f"{{{{{key}}}}}", val)
        content = content.replace(f"${key}", val)
    return content


# ──────────────────────────────────────────────────────────────────────────────
# DDS Writer (via texconv)
# ──────────────────────────────────────────────────────────────────────────────

def save_dds(png_path: Path, dds_path: Path, compression: str, mipmaps: bool) -> bool:
    if not TEXCONV or not TEXCONV.exists():
        # PNG already saved at png_path; just skip DDS conversion
        print(f"  [WARN] texconv not found — keeping PNG: {png_path.name}")
        return False

    args = [
        str(TEXCONV),
        "-f", compression,
        "-o", str(dds_path.parent),
        "-y",
    ]
    if mipmaps:
        args.append("-m")
    else:
        args.append("-m 1")
    args.append(str(png_path))

    result = subprocess.run(args, capture_output=True, text=True)
    if result.returncode != 0:
        print(f"  [ERR] texconv failed: {result.stderr}")
        shutil.copy2(png_path, dds_path.with_suffix('.png'))
        return False
    else:
        print(f"  [OK] DDS: {dds_path.name} ({compression})")
        return True


# ──────────────────────────────────────────────────────────────────────────────
# Preview Contact Sheet
# ──────────────────────────────────────────────────────────────────────────────

def build_preview_sheet(theme: Theme, generated_assets: Dict[str, Image.Image]) -> Image.Image:
    thumb_w, thumb_h = 200, 150
    cols = 6
    items = list(generated_assets.items())
    rows = (len(items) + cols - 1) // cols
    sheet_w = cols * (thumb_w + 20) + 20
    sheet_h = rows * (thumb_h + 40) + 60

    sheet = Image.new("RGBA", (sheet_w, sheet_h), theme.parse_color_spec("bg_primary"))
    draw = ImageDraw.Draw(sheet)

    try:
        title_font = ImageFont.truetype("segoeuib.ttf", 28)
        label_font = ImageFont.truetype("segoeui.ttf", 11)
    except:
        title_font = label_font = ImageFont.load_default()

    draw.text((20, 10), "GRMLUIOverhaul — Generated Asset Preview", font=title_font,
              fill=theme.parse_color_spec("accent_gold_bright"))

    for idx, (name, img) in enumerate(items):
        col = idx % cols
        row = idx // cols
        x = 20 + col * (thumb_w + 20)
        y = 50 + row * (thumb_h + 40)

        draw.rounded_rectangle((x, y, x + thumb_w, y + thumb_h), radius=4,
                               fill=theme.parse_color_spec("panel_base"),
                               outline=theme.parse_color_spec("border_subtle"), width=1)

        thumb = img.copy()
        thumb.thumbnail((thumb_w - 20, thumb_h - 30), Image.LANCZOS)
        tx = x + (thumb_w - thumb.width) // 2
        ty = y + (thumb_h - thumb.height - 20) // 2
        sheet.paste(thumb, (tx, ty), thumb if thumb.mode == "RGBA" else None)

        draw.text((x + 5, y + thumb_h - 18), name[:30], font=label_font,
                  fill=theme.parse_color_spec("text_muted"))

    return sheet


# ──────────────────────────────────────────────────────────────────────────────
# Helper: read dimensions from source file
# ──────────────────────────────────────────────────────────────────────────────

def get_source_dimensions(source_root: Path, item: Dict) -> Tuple[int, int]:
    """Read dimensions from source file, or return from item if available."""
    if "dimensions" in item:
        return tuple(item["dimensions"])
    source_file = item.get("source")
    if not source_file:
        return (64, 64)  # default fallback
    src_path = source_root / source_file
    if src_path.exists():
        # Only try to open image files
        suffix = src_path.suffix.lower()
        if suffix in ['.png', '.dds', '.tga', '.jpg', '.jpeg', '.bmp']:
            try:
                with Image.open(src_path) as img:
                    return img.size
            except Exception:
                pass
    return (64, 64)  # default fallback


# ──────────────────────────────────────────────────────────────────────────────
# Main Generation Pipeline
# ──────────────────────────────────────────────────────────────────────────────

def generate_asset(theme: Theme, item: Dict, source_root: Path) -> Dict[str, Any]:
    generator = item.get("generator")
    params = item.get("params", {})
    results = {}

    # Skip dimension reading for generators that don't need it
    skip_dims = generator in ("ini_template", "copy", "font_atlas", "gamepad_button_set", "joystick_axis_set")
    
    # Get dimensions from source file or item
    dims = (64, 64)  # default
    if not skip_dims:
        dims = get_source_dimensions(source_root, item)

    if generator == "nine_slice_button":
        w, h = dims
        grid = tuple(params.get("slice_grid", [3, 3]))
        radius = params.get("radius", 4)
        img = draw_button_states(theme, w, h, grid, radius)
        results[item["name"]] = img

    elif generator == "checkbox":
        size = dims[0]
        state = params.get("state", "off")
        img = draw_checkbox(theme, size, state)
        results[item["name"]] = img

    elif generator == "radio_button":
        size = dims[0]
        state = params.get("state", "off")
        img = draw_radio_button(theme, size, state)
        results[item["name"]] = img

    elif generator == "slider_track":
        w, h = dims
        radius = params.get("radius", 4)
        img = draw_slider_track(theme, w, h, radius)
        results[item["name"]] = img

    elif generator == "slider_grab":
        size = dims[0]
        states = params.get("states", ["normal"])
        radius = params.get("radius", 4)
        for state in states:
            img = draw_slider_grab(theme, size, state, radius)
            results[f"{item['name']}_{state}"] = img

    elif generator == "text_input":
        w, h = dims
        radius = params.get("radius", 4)
        states = params.get("states", ["normal"])
        for state in states:
            img = draw_text_input(theme, w, h, state, radius)
            results[f"{item['name']}_{state}"] = img

    elif generator == "combo_dropdown":
        w, h = dims
        radius = params.get("radius", 6)
        img = draw_combo_dropdown(theme, w, h, radius)
        results[item["name"]] = img

    elif generator == "combo_control":
        size = dims[0]
        radius = params.get("radius", 4)
        img = draw_combo_control(theme, size, radius)
        results[item["name"]] = img

    elif generator == "combo_arrow":
        size = dims[0]
        img = draw_combo_arrow(theme, size)
        results[item["name"]] = img

    elif generator == "combo_slider_track":
        size = dims[0]
        img = draw_combo_slider(theme, size)
        results[item["name"]] = img

    elif generator == "combo_selector":
        size = dims[0]
        radius = params.get("radius", 4)
        img = draw_combo_selector(theme, size, radius)
        results[item["name"]] = img

    elif generator == "solid_color":
        size = tuple(dims)
        color_key = params.get("color", "text_primary")
        img = draw_solid_color(theme, size, color_key)
        results[item["name"]] = img

    elif generator == "menu_background":
        w, h = 1920, 1080
        style = params.get("style", "soviet_industrial")
        img = generate_menu_background(theme, w, h, style)
        results[item["name"]] = img

    elif generator == "menu_bar":
        w, h = 1920, 200
        img = generate_menu_bar(theme, w, h)
        results[item["name"]] = img

    elif generator == "logo":
        w, h = 800, 400
        text = params.get("text", "GRML")
        subtitle = params.get("subtitle", "")
        font = params.get("font", "Segoe UI Bold")
        size = params.get("size", 48)
        badge = params.get("badge", "")
        img = generate_logo(theme, w, h, text, subtitle, font, size, badge)
        results[item["name"]] = img

    elif generator == "panel_card":
        w, h = 400, 300
        title = params.get("title", "")
        img = generate_panel_card(theme, w, h, title)
        results[item["name"]] = img

    elif generator == "loading_spinner":
        size = params.get("size", 128)
        style = params.get("style", "star")
        color = params.get("color", "accent_gold")
        frames = params.get("frames", 8)
        badge = params.get("badge", "")
        imgs = generate_loading_spinner(theme, size, style, color, frames, badge)
        for i, img in enumerate(imgs):
            results[f"{item['name']}_frame{i}"] = img
        results[item["name"]] = imgs[0]

    elif generator == "photo_frame":
        w, h = 600, 450
        img = generate_photo_frame(theme, w, h)
        results[item["name"]] = img

    elif generator == "strip":
        w, h = 2560 if params.get("wide") else 1920, 100
        img = generate_strip(theme, w, h, wide=params.get("wide", False))
        results[item["name"]] = img

    elif generator == "key_hint":
        w, h = dims
        template = params.get("template", "key_small")
        label = params.get("label", "")
        highlight = params.get("highlight", False)
        img = generate_key_hint(theme, w, h, template, label, highlight)
        results[item["name"]] = img

    elif generator == "mouse_hint":
        w, h = dims
        template = params.get("template", "mouse_generic")
        img = generate_mouse_hint(theme, w, h, template)
        results[item["name"]] = img

    elif generator == "mouse_gesture":
        w, h = dims
        direction = params.get("direction", "left")
        img = generate_mouse_gesture(theme, w, h, direction)
        results[item["name"]] = img

    elif generator == "gamepad_button_set":
        btns = generate_gamepad_set(theme, params)
        results.update(btns)

    elif generator == "joystick_axis_set":
        btns = generate_joystick_set(theme, params)
        results.update(btns)

    elif generator == "font_atlas":
        fnt_content, atlas = generate_font_atlas(theme, params)
        results[f"{item['name']}_atlas"] = atlas
        results[f"{item['name']}_fnt"] = fnt_content

    elif generator == "ini_template":
        pass

    elif generator == "copy":
        pass

    else:
        print(f"  [WARN] Unknown generator: {generator}")

    return results


def main():
    import argparse

    parser = argparse.ArgumentParser(description="GRML UI Overhaul Skin Generator")
    parser.add_argument("--preset", default="grml_dark", choices=["grml_dark", "grml_high_contrast"],
                        help="Theme preset to generate")
    parser.add_argument("--manifest", type=Path, default=SKIN_MANIFEST,
                        help="Path to skin_manifest.json")
    parser.add_argument("--tokens", type=Path, default=THEME_TOKENS,
                        help="Path to theme_tokens.json")
    parser.add_argument("--output", type=Path, default=OUTPUT_ROOT,
                        help="Output directory (VFS root)")
    parser.add_argument("--preview", action="store_true", help="Generate preview contact sheet")
    parser.add_argument("--clean", action="store_true", help="Clean output directory first")
    args = parser.parse_args()

    with open(args.tokens, "r", encoding="utf-8") as f:
        tokens = json.load(f)

    if args.preset == "grml_high_contrast":
        for k in tokens["palette"]:
            v = tokens["palette"][k]["rgba"]
            if "text" in k or "gold" in k:
                tokens["palette"][k]["rgba"] = [min(1.0, c * 1.15) for c in v[:3]] + [v[3]]
            elif "bg" in k or "panel" in k:
                tokens["palette"][k]["rgba"] = [c * 0.85 for c in v[:3]] + [v[3]]

    theme = Theme(tokens)

    with open(args.manifest, "r", encoding="utf-8") as f:
        manifest = json.load(f)

    source_root = Path(manifest["source_root"])
    output_root = args.output

    if args.clean and output_root.exists():
        shutil.rmtree(output_root)
    output_root.mkdir(parents=True, exist_ok=True)
    DIST_DIR.mkdir(parents=True, exist_ok=True)

    print(f"[ART] Generating {args.preset} skin...")
    print(f"   Source: {source_root}")
    print(f"   Output: {output_root}")

    all_generated = {}

    for category in manifest["assets"]:
        if category.get("enabled", True) is False:
            print(f"\n[SKIP] {category['category']} (disabled)")
            continue
        cat_name = category["category"]
        src_dir = source_root / category["source_dir"]
        out_dir = output_root / category["output_dir"]
        out_dir.mkdir(parents=True, exist_ok=True)

        print(f"\n[DIR] {cat_name} -> {out_dir.relative_to(output_root)}")

        for item in category["items"]:
            name = item["name"]
            print(f"  [TOOL] {name} ({item.get('generator', 'copy')})")

            try:
                generated = generate_asset(theme, item, src_dir)

                for out_name, img in generated.items():
                    if out_name.endswith("_fnt"):
                        fnt_path = out_dir / f"{item['name']}.fnt"
                        fnt_path.write_text(img, encoding="utf-8")
                        print(f"    [OK] FNT: {fnt_path.name}")
                        all_generated[f"{cat_name}/{item['name']}.fnt"] = None
                    elif isinstance(img, Image.Image):
                        src_ext = Path(item.get("source", name)).suffix.lower()
                        if src_ext == ".dds":
                            png_path = out_dir / f"{out_name}.png"
                            img.save(png_path, "PNG")
                            dds_path = out_dir / f"{out_name}.dds"
                            compression = item.get("compression", "BC3")
                            mipmaps = item.get("mipmaps", True)
                            dds_ok = save_dds(png_path, dds_path, compression, mipmaps)
                            if dds_ok:
                                png_path.unlink(missing_ok=True)
                            all_generated[f"{cat_name}/{out_name}.dds" if dds_ok else f"{cat_name}/{out_name}.png"] = img
                        else:
                            png_path = out_dir / f"{out_name}.png"
                            img.save(png_path, "PNG")
                            all_generated[f"{cat_name}/{out_name}.png"] = img
                    else:
                        print(f"    [WARN] Skipped non-image result: {out_name}")

            except Exception as e:
                print(f"    [ERR] FAILED: {e}")
                import traceback
                traceback.print_exc()

    for category in manifest["assets"]:
        for item in category["items"]:
            if item.get("generator") == "ini_template":
                template_name = item["params"].get("template", "")
                substitutions = item["params"].get("substitutions", {})
                resolved = {}
                for k, v in substitutions.items():
                    v_str = str(v)
                    if v_str.startswith("0x") or v_str.startswith("#"):
                        resolved[k] = v_str
                    elif v_str in theme.palette:
                        resolved[k] = theme.palette[v_str]
                    else:
                        resolved[k] = v_str

                tpl_path = TEMPLATE_DIR / template_name
                content = process_ini_template(tpl_path, resolved)
                if content:
                    out_name = item["name"]
                    if out_name.endswith("_ini"):
                        out_name = out_name[:-4]
                    out_path = output_root / category["output_dir"] / Path(item.get("source", out_name)).name
                    out_path.write_text(content, encoding="utf-8")
                    print(f"  [OK] INI: {out_path.relative_to(output_root)}")

    for category in manifest["assets"]:
        for item in category["items"]:
            if item.get("generator") == "copy":
                src = source_root / category["source_dir"] / item["source"]
                dst = output_root / category["output_dir"] / item["source"]
                if src.exists():
                    shutil.copy2(src, dst)
                    print(f"  [OK] Copied: {dst.relative_to(output_root)}")

    if args.preview:
        print("\n[PREVIEW] Building preview contact sheet...")
        sheet = build_preview_sheet(theme, {k: v for k, v in all_generated.items() if isinstance(v, Image.Image)})
        sheet.save(PREVIEW_SHEET, "PNG")
        print(f"  [OK] Preview: {PREVIEW_SHEET}")

    print(f"\n[OK] Generation complete! Output: {output_root}")
    print(f"   Enable 'GRML UI Overhaul' in GRML Launcher -> VFS Overrides tab")


if __name__ == "__main__":
    main()