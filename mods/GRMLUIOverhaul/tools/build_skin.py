#!/usr/bin/env python3
"""
GRML UI Overhaul — Procedural Skin Generator
Reads theme_tokens.json + skin_manifest.json, inspects source game assets,
generates GRML-themed replacements into VFS output directory.
"""

import json
import os
import sys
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

from dds_writer import write_dds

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


def draw_gradient_rect(draw: ImageDraw.ImageDraw, xy: Tuple[float, float, float, float],
                        color_top: Tuple[int, int, int, int], color_bottom: Tuple[int, int, int, int],
                        radius: float = 0):
    """Draw a vertical gradient rounded rectangle."""
    x1, y1, x2, y2 = xy
    w, h = x2 - x1, y2 - y1
    # Create gradient as a small image and stretch
    grad = Image.new("RGBA", (1, h))
    gdraw = ImageDraw.Draw(grad)
    for y in range(h):
        t = y / max(1, h - 1)
        r = int(color_top[0] + (color_bottom[0] - color_top[0]) * t)
        g = int(color_top[1] + (color_bottom[1] - color_top[1]) * t)
        b = int(color_top[2] + (color_bottom[2] - color_top[2]) * t)
        a = int(color_top[3] + (color_bottom[3] - color_top[3]) * t)
        gdraw.point((0, y), fill=(r, g, b, a))
    grad = grad.resize((w, h), Image.Resampling.LANCZOS)
    if radius > 0:
        # Create mask for rounded corners
        mask = Image.new("L", (w, h), 0)
        md = ImageDraw.Draw(mask)
        md.rounded_rectangle((0, 0, w, h), radius=radius, fill=255)
        grad.putalpha(mask)
    # Paste onto target - we'll draw directly instead for simplicity
    return grad


def draw_inner_shadow(draw: ImageDraw.ImageDraw, xy: Tuple[float, float, float, float],
                       radius: float, shadow_color: Tuple[int, int, int, int], 
                       offset: Tuple[int, int] = (0, 2), blur: int = 4):
    """Draw subtle inner shadow at top of panel for depth."""
    x1, y1, x2, y2 = xy
    w, h = x2 - x1, y2 - y1
    # Draw a subtle gradient at top edge inside the panel
    for i in range(blur):
        alpha = int(shadow_color[3] * (1 - i / blur) * 0.3)
        if alpha <= 0:
            continue
        y = y1 + offset[1] + i
        if y >= y2 - radius:
            break
        color = shadow_color[:3] + (alpha,)
        draw.line((x1 + radius, y, x2 - radius, y), fill=color, width=1)


def draw_subtle_texture(draw: ImageDraw.ImageDraw, xy: Tuple[float, float, float, float],
                         radius: float, base_color: Tuple[int, int, int, int],
                         noise_strength: float = 0.02):
    """Add subtle noise texture for material feel."""
    import random
    x1, y1, x2, y2 = xy
    w, h = int(x2 - x1), int(y2 - y1)
    # Very subtle - just a few random pixels
    for _ in range(int(w * h * noise_strength * 0.1)):
        px = random.randint(x1 + radius, x2 - radius - 1)
        py = random.randint(y1 + radius, y2 - radius - 1)
        variation = random.randint(-8, 8)
        r = max(0, min(255, base_color[0] + variation))
        g = max(0, min(255, base_color[1] + variation))
        b = max(0, min(255, base_color[2] + variation))
        draw.point((px, py), fill=(r, g, b, base_color[3]))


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


def draw_button_state(theme: Theme, w: int, h: int, grid: Tuple[int, int],
                      radius: int, state: str = "default") -> Image.Image:
    """Generate a single 9-slice button texture (the game tints it per state).

    The texture is sampled as a 9-slice grid, so the frame is drawn once over
    the whole image: drawing each slice separately would leave visible seams
    along the slice boundaries.
    """
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)

    bs = theme.button_states[state]
    bg = theme.parse_color_spec(bs["bg"])
    border = theme.parse_color_spec(bs["border"])

    rounded_rect(draw, (0, 0, w - 1, h - 1), radius, fill=bg, outline=border, width=1)
    return img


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
# Editor UI Panel/Window Generators (in-game UI backgrounds, bars, scrollbars)
# ──────────────────────────────────────────────────────────────────────────────

def generate_window_bg(theme: Theme, w: int, h: int, params: Dict) -> Image.Image:
    """Professional window background with subtle gradient, inner shadow, and refined borders."""
    bg_top = theme.parse_color_spec(params.get("bg_top", "panel_base"))
    bg_bottom = theme.parse_color_spec(params.get("bg_bottom", "panel_alt"))
    border = theme.parse_color_spec(params.get("border", "border_strong"))
    border_inner = theme.parse_color_spec(params.get("border_inner", "border_subtle"))
    radius = params.get("radius", 8)
    gold_accent = params.get("gold_accent_top", True)

    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)

    # Main background with subtle vertical gradient
    for y in range(h):
        t = y / max(1, h - 1)
        # Very subtle gradient
        r = int(bg_top[0] + (bg_bottom[0] - bg_top[0]) * t * 0.3)
        g = int(bg_top[1] + (bg_bottom[1] - bg_top[1]) * t * 0.3)
        b = int(bg_top[2] + (bg_bottom[2] - bg_top[2]) * t * 0.3)
        a = int(bg_top[3] + (bg_bottom[3] - bg_top[3]) * t)
        draw.line((0, y, w, y), fill=(r, g, b, a))

    # Inner highlight at top (1px)
    draw.line((radius, 1, w - radius, 1), fill=theme.parse_color_spec("border_subtle@0.3"), width=1)

    # Outer border
    rounded_rect(draw, (0, 0, w - 1, h - 1), radius, fill=None, outline=border, width=1)

    # Inner border (subtle, inset by 1px)
    rounded_rect(draw, (1, 1, w - 2, h - 2), radius - 1, fill=None, outline=border_inner, width=1)

    if gold_accent:
        gold = theme.parse_color_spec("accent_gold")
        gold_dim = theme.parse_color_spec("accent_gold@0.7")
        # Refined gold accent - thin line at top, not overwhelming
        draw.line((radius + 1, 2, w - radius - 1, 2), fill=gold, width=1)
        # Tiny corner accents
        accent_len = min(16, w // 8)
        draw.line((radius + 1, 3, radius + 1 + accent_len, 3), fill=gold_dim, width=1)
        draw.line((w - radius - 1 - accent_len, 3, w - radius - 1, 3), fill=gold_dim, width=1)

    # Subtle texture/noise for material feel
    draw_subtle_texture(draw, (radius, radius, w - radius, h - radius), radius - 1, bg_top, 0.008)

    return img


def generate_window_highlight(theme: Theme, w: int, h: int, params: Dict) -> Image.Image:
    """Selection highlight overlay - subtle gold glow."""
    color = theme.parse_color_spec(params.get("color", "accent_gold@0.08"))
    border = theme.parse_color_spec(params.get("border", "accent_gold@0.5"))
    radius = params.get("radius", 8)

    img = Image.new("RGBA", (w, h), color)
    draw = ImageDraw.Draw(img)
    rounded_rect(draw, (0, 0, w - 1, h - 1), radius, fill=None, outline=border, width=1)

    # Inner glow
    inner = theme.parse_color_spec("accent_gold@0.04")
    rounded_rect(draw, (1, 1, w - 2, h - 2), radius - 1, fill=None, outline=inner, width=1)

    return img


def generate_window_button(theme: Theme, w: int, h: int, params: Dict) -> Image.Image:
    """Professional window control buttons with proper states."""
    icon = params.get("icon", "close")
    bg = theme.parse_color_spec(params.get("bg", "transparent"))
    hover_bg = theme.parse_color_spec(params.get("hover_bg", "accent_gold@0.15"))
    active_bg = theme.parse_color_spec(params.get("active_bg", "accent_gold@0.3"))
    icon_color = theme.parse_color_spec(params.get("icon_color", "text_primary"))
    hover_color = theme.parse_color_spec(params.get("hover_color", "accent_gold_bright"))

    # We generate normal state; the game handles hover/active via texture states
    img = Image.new("RGBA", (w, h), bg)
    draw = ImageDraw.Draw(img)

    # Button background with subtle rounding
    btn_radius = min(w, h) // 2 - 2
    cx, cy = w // 2, h // 2
    size = min(w, h) // 2 - 4

    # Draw icon with professional weight
    stroke = 2 if icon != "close" else 2

    if icon == "close":
        # Clean X
        draw.line((cx - size, cy - size, cx + size, cy + size), fill=icon_color, width=stroke)
        draw.line((cx + size, cy - size, cx - size, cy + size), fill=icon_color, width=stroke)
    elif icon == "maximize":
        # Square outline
        draw.rectangle((cx - size, cy - size, cx + size, cy + size), outline=icon_color, width=stroke)
    elif icon == "minimize":
        # Horizontal line
        draw.line((cx - size, cy, cx + size, cy), fill=icon_color, width=stroke)
    elif icon in ("pin", "pinned"):
        # Pin icon - clean and recognizable
        pin_h = size + 2
        draw.line((cx, cy - pin_h // 2, cx, cy + pin_h // 2), fill=icon_color, width=stroke)
        draw.ellipse((cx - 3, cy - pin_h // 2 - 3, cx + 3, cy - pin_h // 2 + 3), outline=icon_color, width=stroke)
        if icon == "pinned":
            draw.ellipse((cx - 3, cy - pin_h // 2 - 3, cx + 3, cy - pin_h // 2 + 3), fill=icon_color)

    return img


def generate_bottom_bar(theme: Theme, w: int, h: int, params: Dict) -> Image.Image:
    """Professional bottom toolbar with subtle gradient and refined divider."""
    bg_top = theme.parse_color_spec(params.get("bg_top", "panel_base"))
    bg_bottom = theme.parse_color_spec(params.get("bg_bottom", "panel_alt"))
    border_top = theme.parse_color_spec(params.get("border_top", "border_strong"))
    gold_divider = params.get("gold_divider", True)

    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)

    # Subtle vertical gradient
    for y in range(h):
        t = y / max(1, h - 1)
        r = int(bg_top[0] + (bg_bottom[0] - bg_top[0]) * t * 0.4)
        g = int(bg_top[1] + (bg_bottom[1] - bg_top[1]) * t * 0.4)
        b = int(bg_top[2] + (bg_bottom[2] - bg_top[2]) * t * 0.4)
        a = int(bg_top[3] + (bg_bottom[3] - bg_top[3]) * t)
        draw.line((0, y, w, y), fill=(r, g, b, a))

    # Top border
    draw.line((0, 0, w, 0), fill=border_top, width=1)

    # Inner highlight
    draw.line((0, 1, w, 1), fill=theme.parse_color_spec("border_subtle@0.3"), width=1)

    if gold_divider:
        gold = theme.parse_color_spec("accent_gold")
        gold_strong = theme.parse_color_spec("accent_gold@0.8")
        gold_subtle = theme.parse_color_spec("accent_gold@0.3")
        # Refined double gold line
        draw.line((0, 2, w, 2), fill=gold_strong, width=1)
        draw.line((0, 3, w, 3), fill=gold_subtle, width=1)

    return img


def generate_bottom_bar_segment(theme: Theme, w: int, h: int, params: Dict) -> Image.Image:
    """Individual button segment in bottom bar."""
    bg = theme.parse_color_spec(params.get("bg", "panel_alt"))
    border = theme.parse_color_spec(params.get("border", "border_subtle"))
    gold_accent = params.get("gold_accent", True)

    img = Image.new("RGBA", (w, h), bg)
    draw = ImageDraw.Draw(img)

    # Subtle border
    draw.rectangle((0, 0, w - 1, h - 1), outline=border, width=1)

    # Inner highlight top
    draw.line((1, 1, w - 2, 1), fill=theme.parse_color_spec("border_subtle@0.4"), width=1)

    if gold_accent:
        gold = theme.parse_color_spec("accent_gold")
        gold_mid = theme.parse_color_spec("accent_gold@0.6")
        draw.line((1, 2, w - 2, 2), fill=gold_mid, width=1)

    return img


def generate_separator(theme: Theme, w: int, h: int, params: Dict) -> Image.Image:
    """Professional separator line with gold accent."""
    color = theme.parse_color_spec(params.get("color", "border_subtle"))
    gold_accent = params.get("gold_accent", True)
    orientation = params.get("orientation", "vertical")

    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)

    if orientation == "vertical":
        cx = w // 2
        draw.line((cx, 0, cx, h), fill=color, width=1)
        if gold_accent:
            gold = theme.parse_color_spec("accent_gold")
            gold_mid = theme.parse_color_spec("accent_gold@0.7")
            # Gold accent in middle third
            y1, y2 = h // 3, 2 * h // 3
            draw.line((cx, y1, cx, y2), fill=gold_mid, width=1)
    else:
        cy = h // 2
        draw.line((0, cy, w, cy), fill=color, width=1)
        if gold_accent:
            gold = theme.parse_color_spec("accent_gold")
            gold_mid = theme.parse_color_spec("accent_gold@0.7")
            x1, x2 = w // 3, 2 * w // 3
            draw.line((x1, cy, x2, cy), fill=gold_mid, width=1)

    return img


def generate_side_panel(theme: Theme, w: int, h: int, params: Dict) -> Image.Image:
    """Side panel with subtle gradient and refined right border."""
    bg = theme.parse_color_spec(params.get("bg", "panel_base"))
    border_right = theme.parse_color_spec(params.get("border_right", "border_strong"))
    gold_accent_top = params.get("gold_accent_top", True)

    img = Image.new("RGBA", (w, h), bg)
    draw = ImageDraw.Draw(img)

    # Very subtle horizontal gradient (darker at right edge)
    for x in range(w):
        t = x / max(1, w - 1)
        alpha = int(15 * t)  # Very subtle
        if alpha > 0:
            draw.line((x, 0, x, h), fill=(0, 0, 0, alpha))

    # Right border
    draw.line((w - 1, 0, w - 1, h), fill=border_right, width=1)

    # Inner highlight
    draw.line((w - 2, 0, w - 2, h), fill=theme.parse_color_spec("border_subtle@0.3"), width=1)

    if gold_accent_top:
        gold = theme.parse_color_spec("accent_gold")
        gold_strong = theme.parse_color_spec("accent_gold@0.8")
        gold_subtle = theme.parse_color_spec("accent_gold@0.3")
        draw.line((0, 0, w - 2, 0), fill=gold_strong, width=1)
        draw.line((0, 1, w - 2, 1), fill=gold_subtle, width=1)

    return img


def generate_side_panel_end(theme: Theme, w: int, h: int, params: Dict) -> Image.Image:
    """Bottom end cap for side panel."""
    return generate_side_panel(theme, w, h, params)


def generate_top_panel(theme: Theme, w: int, h: int, params: Dict) -> Image.Image:
    """Top panel with subtle gradient and refined bottom border."""
    bg = theme.parse_color_spec(params.get("bg", "panel_base"))
    border_bottom = theme.parse_color_spec(params.get("border_bottom", "border_strong"))
    gold_divider = params.get("gold_divider", True)

    img = Image.new("RGBA", (w, h), bg)
    draw = ImageDraw.Draw(img)

    # Subtle gradient (darker at bottom)
    for y in range(h):
        t = y / max(1, h - 1)
        alpha = int(20 * t)
        if alpha > 0:
            draw.line((0, y, w, y), fill=(0, 0, 0, alpha))

    # Bottom border
    draw.line((0, h - 1, w, h - 1), fill=border_bottom, width=1)

    # Inner highlight
    draw.line((0, h - 2, w, h - 2), fill=theme.parse_color_spec("border_subtle@0.3"), width=1)

    if gold_divider:
        gold = theme.parse_color_spec("accent_gold")
        gold_strong = theme.parse_color_spec("accent_gold@0.8")
        gold_subtle = theme.parse_color_spec("accent_gold@0.3")
        draw.line((0, h - 3, w, h - 3), fill=gold_strong, width=1)
        draw.line((0, h - 4, w, h - 4), fill=gold_subtle, width=1)

    return img


def generate_scrollbar_track(theme: Theme, w: int, h: int, params: Dict) -> Image.Image:
    """Professional scrollbar track with subtle depth."""
    bg = theme.parse_color_spec(params.get("bg", "frame_bg"))
    border = theme.parse_color_spec(params.get("border", "border_subtle"))
    radius = params.get("radius", 4)

    img = Image.new("RGBA", (w, h), bg)
    draw = ImageDraw.Draw(img)

    # Track background with subtle inner shadow at edges
    rounded_rect(draw, (0, 0, w - 1, h - 1), radius, fill=None, outline=border, width=1)

    # Inner highlight
    inner = theme.parse_color_spec("border_subtle@0.2")
    rounded_rect(draw, (1, 1, w - 2, h - 2), radius - 1, fill=None, outline=inner, width=1)

    return img


def generate_scrollbar_grab(theme: Theme, w: int, h: int, params: Dict) -> Image.Image:
    """Professional scrollbar thumb with gradient and refined borders."""
    bg_top = theme.parse_color_spec(params.get("bg_top", "accent_gold"))
    bg_bottom = theme.parse_color_spec(params.get("bg_bottom", "accent_gold@0.8"))
    border = theme.parse_color_spec(params.get("border", "border_strong"))
    radius = params.get("radius", 4)

    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)

    # Vertical gradient on thumb
    for y in range(h):
        t = y / max(1, h - 1)
        r = int(bg_top[0] + (bg_bottom[0] - bg_top[0]) * t)
        g = int(bg_top[1] + (bg_bottom[1] - bg_top[1]) * t)
        b = int(bg_top[2] + (bg_bottom[2] - bg_top[2]) * t)
        a = int(bg_top[3] + (bg_bottom[3] - bg_top[3]) * t)
        draw.line((1, y, w - 2, y), fill=(r, g, b, a))

    # Borders
    rounded_rect(draw, (0, 0, w - 1, h - 1), radius, fill=None, outline=border, width=1)

    # Inner highlight left
    inner = theme.parse_color_spec("accent_gold_bright@0.4")
    draw.line((1, 1, 1, h - 2), fill=inner, width=1)

    return img


def generate_scrollbar_button(theme: Theme, w: int, h: int, params: Dict) -> Image.Image:
    """Scrollbar up/down buttons with clean icons."""
    direction = params.get("direction", "up")
    bg = theme.parse_color_spec(params.get("bg", "panel_base"))
    border = theme.parse_color_spec(params.get("border", "border_subtle"))
    icon_color = theme.parse_color_spec(params.get("icon_color", "text_primary"))
    hover_bg = theme.parse_color_spec(params.get("hover_bg", "accent_gold@0.15"))

    img = Image.new("RGBA", (w, h), bg)
    draw = ImageDraw.Draw(img)

    # Button background
    draw.rectangle((0, 0, w - 1, h - 1), outline=border, width=1)

    # Inner highlight
    draw.line((1, 1, w - 2, 1), fill=theme.parse_color_spec("border_subtle@0.3"), width=1)

    cx, cy = w // 2, h // 2
    size = min(w, h) // 3

    if direction == "up":
        # Up chevron
        draw.polygon([(cx, cy - size), (cx - size, cy + size // 2), (cx + size, cy + size // 2)], fill=icon_color)
    elif direction == "down":
        # Down chevron
        draw.polygon([(cx, cy + size), (cx - size, cy - size // 2), (cx + size, cy - size // 2)], fill=icon_color)

    return img


def generate_leftmenu_tabs(theme: Theme, w: int, h: int, params: Dict) -> Image.Image:
    """Professional left menu tabs - clean, hierarchical, with clear active state."""
    bg = theme.parse_color_spec(params.get("bg", "panel_base"))
    border_right = theme.parse_color_spec(params.get("border_right", "border_strong"))
    active_bg = theme.parse_color_spec(params.get("active_bg", "accent_gold@0.12"))
    active_border = theme.parse_color_spec(params.get("active_border", "accent_gold@0.4"))
    inactive_color = theme.parse_color_spec(params.get("inactive_color", "text_muted"))
    active_color = theme.parse_color_spec(params.get("active_color", "text_primary"))
    tab_height = params.get("tab_height", 42)

    img = Image.new("RGBA", (w, h), bg)
    draw = ImageDraw.Draw(img)

    # Right border - clean single line
    draw.line((w - 1, 0, w - 1, h), fill=border_right, width=1)

    # Tab separators - very subtle
    sep_color = theme.parse_color_spec("border_subtle@0.4")
    num_tabs = h // tab_height
    for i in range(1, num_tabs):
        y = i * tab_height
        if y < h:
            draw.line((12, y, w - 12, y), fill=sep_color, width=1)

    # Active tab (first one) - refined highlight
    gold = theme.parse_color_spec("accent_gold")
    gold_strong = theme.parse_color_spec("accent_gold@0.85")
    # Background
    draw.rectangle((1, 1, w - 3, tab_height - 1), fill=active_bg)
    # Left accent bar (3px)
    draw.rectangle((1, 2, 3, tab_height - 2), fill=gold_strong)
    # Right border of active tab
    draw.line((w - 3, 1, w - 3, tab_height - 1), fill=active_border, width=1)

    # Tab labels/icons - professional typography
    try:
        font = ImageFont.truetype("segoeuib.ttf", 11)
        icon_font = ImageFont.truetype("segoeui.ttf", 14)
    except:
        font = ImageFont.load_default()
        icon_font = font

    # Tab icons (Unicode symbols for category indication)
    tab_icons = ["≡", "▦", "⌂", "⚙", "📋", "⚡"]  # General, Building, City, Tools, Lists, Power
    tab_labels = ["GENERAL", "BUILD", "CITY", "TOOLS", "LISTS", "POWER"]

    for i in range(min(num_tabs, len(tab_labels))):
        y = i * tab_height + tab_height // 2
        is_active = (i == 0)
        color = active_color if is_active else inactive_color
        icon = tab_icons[i] if i < len(tab_icons) else "▸"
        label = tab_labels[i] if i < len(tab_labels) else f"TAB {i+1}"

        # Icon
        draw.text((16, y - 8), icon, font=icon_font, fill=color)
        # Label
        draw.text((40, y - 6), label, font=font, fill=color)

    return img


def generate_leftmenu_top_bar(theme: Theme, w: int, h: int, params: Dict) -> Image.Image:
    """Top accent bar of left menu - refined gold with subtle depth."""
    bg = theme.parse_color_spec(params.get("bg", "accent_gold"))
    img = Image.new("RGBA", (w, h), bg)
    draw = ImageDraw.Draw(img)

    # Subtle gradient for depth
    for y in range(h):
        t = y / max(1, h - 1)
        # Slightly darker at bottom
        r = int(bg[0] * (1 - 0.15 * t))
        g = int(bg[1] * (1 - 0.15 * t))
        b = int(bg[2] * (1 - 0.15 * t))
        draw.line((0, y, w, y), fill=(r, g, b, bg[3]))

    # Bottom border
    draw.line((0, h - 1, w, h - 1), fill=theme.parse_color_spec("border_strong@0.5"), width=1)

    return img


def generate_leftmenu_button(theme: Theme, w: int, h: int, params: Dict) -> Image.Image:
    """Left menu navigation buttons (back, engine/tools)."""
    icon_type = params.get("icon", "left")
    bg = theme.parse_color_spec(params.get("bg", "panel_base"))
    border = theme.parse_color_spec(params.get("border", "border_subtle"))
    icon_color = theme.parse_color_spec(params.get("icon_color", "text_primary"))
    hover_bg = theme.parse_color_spec(params.get("hover_bg", "accent_gold@0.15"))

    img = Image.new("RGBA", (w, h), bg)
    draw = ImageDraw.Draw(img)

    # Button with subtle rounding
    radius = min(w, h) // 4
    rounded_rect(draw, (0, 0, w - 1, h - 1), radius, fill=None, outline=border, width=1)

    # Inner highlight
    inner = theme.parse_color_spec("border_subtle@0.3")
    rounded_rect(draw, (1, 1, w - 2, h - 2), radius - 1, fill=None, outline=inner, width=1)

    cx, cy = w // 2, h // 2
    size = min(w, h) // 3

    if icon_type == "left":
        # Clean left arrow
        draw.polygon([
            (cx + size // 3, cy - size),
            (cx - size // 3, cy),
            (cx + size // 3, cy + size)
        ], fill=icon_color)
    elif icon_type == "engine":
        # Gear/cog - clean and recognizable
        # Outer circle
        draw.ellipse((cx - size, cy - size, cx + size, cy + size), outline=icon_color, width=2)
        # Inner circle
        draw.ellipse((cx - size // 2, cy - size // 2, cx + size // 2, cy + size // 2), outline=icon_color, width=1)
        # Teeth (8)
        for i in range(8):
            angle = i * 45 * 3.14159 / 180
            r1 = size - 2
            r2 = size + 3
            x1 = cx + int(r1 * (1 if angle == 0 else -1 if abs(angle - 3.14) < 0.1 else 0))
            y1 = cy + int(r1 * (1 if angle == 1.57 else -1 if angle == 4.71 else 0))
            x2 = cx + int(r2 * (1 if angle == 0 else -1 if abs(angle - 3.14) < 0.1 else 0))
            y2 = cy + int(r2 * (1 if angle == 1.57 else -1 if angle == 4.71 else 0))
            if i % 2 == 0:  # Only cardinal directions for cleaner look
                draw.line((x1, y1, x2, y2), fill=icon_color, width=2)
    else:
        # Generic - small square
        draw.rectangle((cx - size // 2, cy - size // 2, cx + size // 2, cy + size // 2), outline=icon_color, width=2)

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
        gold_alpha = theme.parse_color_spec("accent_gold@0.12")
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
# DDS Writer (pure Python, no texconv dependency)
# ──────────────────────────────────────────────────────────────────────────────

def save_dds(img: Image.Image, dds_path: Path, compression: str, mipmaps: bool) -> bool:
    """Encode ``img`` as a DXT1/DXT5 DDS file. Returns True on success."""
    try:
        write_dds(img, dds_path, compression=compression, mipmaps=mipmaps)
    except Exception as exc:  # pragma: no cover - defensive
        print(f"  [ERR] DDS encode failed for {dds_path.name}: {exc}")
        return False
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

def get_source_dimensions(source_root: Path, item: Dict) -> Optional[Tuple[int, int]]:
    """Read the pixel dimensions of the asset this item replaces.

    Returns ``None`` when the source file is missing or unreadable; callers
    skip generation in that case so the pack never ships a replacement whose
    size does not match the game's asset.
    """
    source_file = item.get("source")
    if not source_file:
        return None
    src_path = source_root / source_file
    if not src_path.exists():
        return None
    if src_path.suffix.lower() not in (".png", ".dds", ".tga", ".jpg", ".jpeg", ".bmp"):
        return None
    try:
        with Image.open(src_path) as img:
            return img.size
    except Exception:
        # Fallback: try to read PNG dimensions from raw IHDR chunk
        if src_path.suffix.lower() == ".png":
            try:
                with open(src_path, "rb") as f:
                    header = f.read(24)
                    if header[:8] == b"\x89PNG\r\n\x1a\n":
                        # IHDR chunk starts at byte 8, width/height at bytes 16-23
                        import struct
                        width, height = struct.unpack(">II", header[16:24])
                        return (width, height)
            except Exception:
                pass
        return None


# ──────────────────────────────────────────────────────────────────────────────
# Main Generation Pipeline
# ──────────────────────────────────────────────────────────────────────────────

def generate_asset(theme: Theme, item: Dict, source_root: Path) -> Dict[str, Any]:
    generator = item.get("generator")
    params = item.get("params", {})
    results = {}

    # Skip dimension reading for generators that don't need it
    skip_dims = generator in ("ini_template", "copy", "font_atlas", "gamepad_button_set", "joystick_axis_set")

    # Get dimensions from the source asset; skip the item when it is missing.
    dims = None
    if not skip_dims:
        dims = get_source_dimensions(source_root, item)
        if dims is None:
            print(f"  [SKIP] source asset missing: {item.get('source', item['name'])}")
            return {}

    if generator == "nine_slice_button":
        w, h = dims
        grid = tuple(params.get("slice_grid", [3, 3]))
        radius = params.get("radius", 4)
        states = params.get("states", ["default"])
        img = draw_button_state(theme, w, h, grid, radius, states[0] if states else "default")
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
        state = states[0] if states else "normal"
        img = draw_slider_grab(theme, size, state, radius)
        results[item["name"]] = img

    elif generator == "text_input":
        w, h = dims
        radius = params.get("radius", 4)
        states = params.get("states", ["normal"])
        state = states[0] if states else "normal"
        img = draw_text_input(theme, w, h, state, radius)
        results[item["name"]] = img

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

    elif generator == "window_bg":
        w, h = dims
        img = generate_window_bg(theme, w, h, params)
        results[item["name"]] = img

    elif generator == "window_highlight":
        w, h = dims
        img = generate_window_highlight(theme, w, h, params)
        results[item["name"]] = img

    elif generator == "window_button":
        size = dims[0]
        img = generate_window_button(theme, size, size, params)
        results[item["name"]] = img

    elif generator == "bottom_bar":
        w, h = dims
        img = generate_bottom_bar(theme, w, h, params)
        results[item["name"]] = img

    elif generator == "bottom_bar_segment":
        w, h = dims
        img = generate_bottom_bar_segment(theme, w, h, params)
        results[item["name"]] = img

    elif generator == "separator":
        w, h = dims
        img = generate_separator(theme, w, h, params)
        results[item["name"]] = img

    elif generator == "side_panel":
        w, h = dims
        img = generate_side_panel(theme, w, h, params)
        results[item["name"]] = img

    elif generator == "side_panel_end":
        w, h = dims
        img = generate_side_panel_end(theme, w, h, params)
        results[item["name"]] = img

    elif generator == "top_panel":
        w, h = dims
        img = generate_top_panel(theme, w, h, params)
        results[item["name"]] = img

    elif generator == "leftmenu_tabs":
        w, h = dims
        img = generate_leftmenu_tabs(theme, w, h, params)
        results[item["name"]] = img

    elif generator == "leftmenu_top_bar":
        w, h = dims
        img = generate_leftmenu_top_bar(theme, w, h, params)
        results[item["name"]] = img

    elif generator == "leftmenu_button":
        w, h = dims
        img = generate_leftmenu_button(theme, w, h, params)
        results[item["name"]] = img

    elif generator == "scrollbar_track":
        w, h = dims
        img = generate_scrollbar_track(theme, w, h, params)
        results[item["name"]] = img

    elif generator == "scrollbar_grab":
        w, h = dims
        img = generate_scrollbar_grab(theme, w, h, params)
        results[item["name"]] = img

    elif generator == "scrollbar_button":
        size = dims[0]
        img = generate_scrollbar_button(theme, size, size, params)
        results[item["name"]] = img

    elif generator == "menu_background":
        w, h = dims
        style = params.get("style", "soviet_industrial")
        img = generate_menu_background(theme, w, h, style)
        results[item["name"]] = img

    elif generator == "menu_bar":
        w, h = dims
        img = generate_menu_bar(theme, w, h)
        results[item["name"]] = img

    elif generator == "logo":
        w, h = dims
        text = params.get("text", "GRML")
        subtitle = params.get("subtitle", "")
        font = params.get("font", "Segoe UI Bold")
        size = params.get("size", 48)
        badge = params.get("badge", "")
        img = generate_logo(theme, w, h, text, subtitle, font, size, badge)
        results[item["name"]] = img

    elif generator == "panel_card":
        w, h = dims
        title = params.get("title", "")
        img = generate_panel_card(theme, w, h, title)
        results[item["name"]] = img

    elif generator == "loading_spinner":
        size = dims[0]
        style = params.get("style", "star")
        color = params.get("color", "accent_gold")
        frames = params.get("frames", 8)
        badge = params.get("badge", "")
        imgs = generate_loading_spinner(theme, size, style, color, frames, badge)
        for i, img in enumerate(imgs):
            results[f"{item['name']}_frame{i}"] = img
        results[item["name"]] = imgs[0]

    elif generator == "photo_frame":
        w, h = dims
        img = generate_photo_frame(theme, w, h)
        results[item["name"]] = img

    elif generator == "strip":
        w, h = dims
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
    parser.add_argument("--clean", action="store_true", default=True, help="Clean output directory first (default)")
    parser.add_argument("--no-clean", dest="clean", action="store_false", help="Keep existing output files")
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
                        # Match source color mode (RGB vs RGBA) for PNG compatibility
                        target_mode = "RGBA"
                        src_path = source_root / category["source_dir"] / item.get("source", name)
                        if src_path.exists() and src_path.suffix.lower() == ".png":
                            try:
                                with Image.open(src_path) as src_img:
                                    if src_img.mode in ("RGB", "RGBA", "L", "LA"):
                                        target_mode = src_img.mode
                            except Exception:
                                pass
                        
                        print(f"    [DBG] {name}: src_mode={target_mode}, gen_mode={img.mode}, src_ext={src_ext}")
                        
                        if img.mode != target_mode:
                            if target_mode == "RGB" and img.mode == "RGBA":
                                # Composite onto dark background to preserve appearance
                                bg = Image.new("RGB", img.size, (19, 21, 24))  # bg_primary
                                bg.paste(img, mask=img.split()[-1] if img.mode == "RGBA" else None)
                                img = bg
                            elif target_mode == "RGBA" and img.mode == "RGB":
                                img = img.convert("RGBA")
                            else:
                                img = img.convert(target_mode)
                            print(f"    [DBG] Converted to {img.mode}")
                        
                        if src_ext == ".dds":
                            dds_path = out_dir / f"{out_name}.dds"
                            compression = item.get("compression", "BC3")
                            mipmaps = item.get("mipmaps", False)
                            if save_dds(img, dds_path, compression, mipmaps):
                                all_generated[f"{cat_name}/{out_name}.dds"] = img
                            else:
                                png_path = out_dir / f"{out_name}.png"
                                img.save(png_path, "PNG")
                                all_generated[f"{cat_name}/{out_name}.png"] = img
                        else:
                            png_path = out_dir / f"{out_name}.png"
                            print(f"    [DBG] Saving {out_name}.png with mode {img.mode}, img id={id(img)}")
                            img.save(png_path, "PNG")
                            # Verify saved file
                            with Image.open(png_path) as check:
                                print(f"    [DBG] Verified saved file mode: {check.mode}")
                            all_generated[f"{cat_name}/{out_name}.png"] = img
                    else:
                        print(f"    [WARN] Skipped non-image result: {out_name}")

            except Exception as e:
                print(f"    [ERR] FAILED: {e}")
                import traceback
                traceback.print_exc()

    for category in manifest["assets"]:
        if category.get("enabled", True) is False:
            continue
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
        if category.get("enabled", True) is False:
            continue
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