# GRML UI Theme Specification

**Source:** Glorious Republic Mod Loader (GRML) — `src/launcher/ui/app.css` (launcher) + `src/runtime/overlay_hub.cpp` (in-game F9 overlay ImGui theme)

---

## Color Palette (sRGB hex + normalized float)

| Token | Hex | Float (RGBA) | Usage |
|-------|-----|--------------|-------|
| `bg_primary` | `#131518` | (0.075, 0.082, 0.094, 0.98) | Window background, main canvas |
| `panel_base` | `#191c21` | (0.098, 0.110, 0.129, 1.00) | Sidebar, child panels, card backgrounds |
| `panel_alt` | `#21252c` | (0.129, 0.145, 0.173, 1.00) | Elevated panels, button base, table headers |
| `panel_elevated` | `#262b33` | (0.149, 0.169, 0.200, 1.00) | Hover states, frame backgrounds |
| `border_subtle` | `#2a2e35` | (0.165, 0.180, 0.208, 1.00) | Default borders, separators, table borders |
| `border_strong` | `#3a404a` | (0.227, 0.251, 0.290, 1.00) | Focus rings, active tab underline, scrollbar grab hover |
| `text_primary` | `#ece7dc` | (0.925, 0.906, 0.863, 1.00) | Body text, labels |
| `text_muted` | `#9aa0aa` | (0.604, 0.627, 0.667, 1.00) | Disabled text, placeholders, secondary info |
| `accent_gold` | `#d4a853` | (0.831, 0.659, 0.325, 1.00) | **Primary brand** — button active, slider grab, tab overline, checkmark |
| `accent_gold_bright` | `#e8c476` | (0.910, 0.769, 0.463, 1.00) | Hover gold, active checkmark, bright accents |
| `semantic_green` | `#69b864` | (0.412, 0.722, 0.392, 1.00) | Success, enabled status, active hooks |
| `semantic_warn` | `#e5a93c` | (0.898, 0.663, 0.235, 1.00) | Warnings, conflicts, partial states |
| `semantic_danger` | `#e2584d` | (0.886, 0.345, 0.302, 1.00) | Errors, faulted UI, destructive actions |
| `semantic_crimson` | `#b3392b` | (0.702, 0.224, 0.169, 1.00) | Pill badges, critical alerts |

---

## Surface Hierarchy

| Layer | Background | Border | Typical Use |
|-------|------------|--------|-------------|
| **L0 — Canvas** | `bg_primary` | — | Full-screen window, main menu |
| **L1 — Panel** | `panel_base` | `border_subtle` | Sidebar, inspector pane, log viewer |
| **L2 — Elevated Card** | `panel_alt` | `border_subtle` | Settings cards, mod rows, telemetry table |
| **L3 — Interactive** | `panel_elevated` | `border_strong` (hover) | Buttons hover, frame hover, tab hover |
| **L4 — Input Field** | `#0f1114` (`FrameBg`) | `border_strong` (focus: `accent_gold`) | Text inputs, sliders, combo boxes |
| **L5 — Modal/Toast** | `panel_base` @ 0.98α | `accent_gold` (2px) | Popups, confirmations, tooltips |

---

## Borders & Dividers

| Element | Thickness | Color | Radius |
|---------|-----------|-------|--------|
| Window / Child | 1px | `border_subtle` | 6px |
| Frame (input, button) | 1px | `border_strong` (idle) → `accent_gold` (focus) | 4px |
| Table header / row | 1px | `border_subtle` / `TableBorderLight` | — |
| Scrollbar track | — | `#101215` | 4px |
| Scrollbar grab | — | `#2e333b` (idle) → `#434a56` (hover) → `accent_gold` (active) | 4px |
| Tab selected overline | 2px | `accent_gold` | — |
| Separator | 1px | `border_subtle` | — |

---

## Button States (ImGui `ImGuiCol_Button*` + custom pill toggle)

| State | Background | Text | Border |
|-------|------------|------|--------|
| **Default** | `panel_alt` (`#21252c`) | `text_primary` | `border_strong` |
| **Hover** | `panel_elevated` (`#262b33`) | `accent_gold_bright` | `accent_gold` |
| **Active / Pressed** | `accent_gold` @ 0.45α | `#161410` (dark) | `accent_gold` |
| **Disabled** | `panel_alt` @ 0.4α | `text_muted` @ 0.4α | `border_subtle` |
| **Primary (gold)** | Gradient `#deb45f`→`#c4953d` | `#161410` | `accent_gold_bright` |
| **Primary Hover** | Gradient `#ecc575`→`#d4a853` | `#11100d` | `accent_gold_bright` |
| **Danger** | `#331919` | `#f7b8b3` | `#7a302b` |

**Pill Toggle Switch** (custom drawn):
- Track off: `#22242a` border `#3a404a` → knob `#8e96a3`
- Track on: `accent_gold` @ 0.25α border `accent_gold` → knob `accent_gold_bright`
- Anim: 150ms ease transform + color

---

## Typography

| Role | Font | Size | Weight | Color | Line Height |
|------|------|------|--------|-------|-------------|
| **UI Title / Brand** | Segoe UI Bold | 14px (launcher) / 15.5pt (overlay) | 700 | `accent_gold_bright` | 1.2 |
| **Body / Label** | Segoe UI | 13px / 15.5pt | 400 | `text_primary` | 1.45 |
| **Muted / Secondary** | Segoe UI | 11–12px | 400 | `text_muted` | 1.4 |
| **Monospace / Code** | Cascadia Code / Consolas | 10.5–13.5pt | 400 | `text_primary` | 1.5 |
| **Monospace Bold** | Cascadia Code / Consolas | 10.5–13.5pt | 700 | `accent_gold_bright` | 1.5 |
| **Badge / Pill** | Segoe UI Bold | 9.5–11px | 700 | `accent_gold_bright` / `semantic_green` | 1.0 |
| **Tab Label** | Consolas | 9.5pt | 400 | `text_muted` (inactive) / `text_primary` (active) | 1.0 |

**Font Loading (overlay):** `Segoe UI` (Regular + Bold) + `Consolas` from Windows Fonts dir, oversample 2×.

---

## Spacing & Sizing (ImGui Style)

| Property | Value |
|----------|-------|
| `WindowPadding` | (14, 12) |
| `FramePadding` | (9, 5) |
| `ItemSpacing` | (8, 7) |
| `WindowRounding` | 6px |
| `ChildRounding` | 6px |
| `FrameRounding` | 4px |
| `PopupRounding` | 4px |
| `TabRounding` | 4px |
| `ScrollbarRounding` | 4px |
| `GrabRounding` | 4px |
| `WindowBorderSize` | 1px |
| `ChildBorderSize` | 1px |
| `FrameBorderSize` | 1px |
| `ScrollbarSize` | 9px |

---

## Icon / Frame Motifs (Soviet/Industrial)

| Motif | Description | Where Used |
|-------|-------------|------------|
| **Gold left bar** | 3px vertical bar on active nav item | Sidebar tabs, mod list selection |
| **Gold overline** | 2px top border on selected tab | Main tab bar, inspector tabs |
| **Crimson pill** | Rounded badge `#5f201c` bg + `#f26157` text | "FAULT", "ALPHA", "CONFLICT" |
| **Gold pill** | Rounded badge `#282018` bg + `accent_gold_bright` text | Version badges, hotkey badges, active override count |
| **Green pill** | `#1a3d1a` bg + `#9de093` text | "READY", "ACTIVE", "VERIFIED" |
| **Industrial panel card** | `panel_base` bg + `border_subtle` 1px + 6px radius + gold title | Settings sections, telemetry, log cards |
| **Top bar gradient** | `#1b1e24` → `#15171b` + bottom `border_subtle` | Main window header |
| **Window controls** | Custom drawn: collapse (dual rect), maximize (nested rect), close (red hover + X) | Top-right of F9 overlay |

---

## Transparency / Backdrop Rules

| Element | Alpha | Notes |
|---------|-------|-------|
| Main window (`WindowBg`) | 0.98 | Slight transparency over game |
| Child panels (`ChildBg`) | 1.00 | Opaque |
| Popup / Tooltip | 0.98 | Matches window |
| Disabled overlay | — | Handled via `BeginDisabled` (tinted by style) |
| Hover/active tints | — | Multiplicative on base color (ImGui default) |

---

## Machine-Readable Tokens

See `theme_tokens.json` (generated alongside this document) for JSON schema consumed by the skin generator.

---

## Deviations from Launcher → In-Game Overlay

| Aspect | Launcher (Web/CSS) | Overlay (ImGui) | Resolution |
|--------|-------------------|-----------------|------------|
| Font rendering | Web (ClearType) | ImGui (FreeType oversample 2×) | Match sizes: 13px CSS ≈ 15.5pt ImGui |
| Scrollbar | CSS custom | ImGui native | Style via `ImGuiCol_Scrollbar*` |
| Toggle switch | CSS `.switch` | Custom ImDrawList pill | Replicate visual exactly |
| Window controls | Native OS | Custom drawn in topbar | Keep custom for consistency |
| Tooltip | CSS `:hover` + `data-tip` | `ImGui::SetTooltip` + `ImGuiHoveredFlags_DelayShort` | Same delay (≈300ms) |

---

## Generation Notes for Skin Pipeline

1. **DDS textures** (`gui/default/*.dds`): Rebuild as BC1 (opaque) or BC3 (alpha) at exact source dimensions. Preserve UV atlas layout if any. **Shipped in 1.0.0.**
2. **PNG textures** (`menu/`, `controlimages/`): Regenerate at source resolution, sRGB color space. **Deferred** — categories are disabled in `skin_manifest.json`.
3. **Font atlases** (`.fnt` + `.dds` pages): Re-render glyphs at same size/face using GRML palette. **Deferred** — the game uses binary BMFont with DDS page atlases; a text `.fnt` crashes the renderer.
4. **INI configs** (`default.ini`, `config_images.ini`, `font_config.ini`): Update texture paths if filenames change; keep structure identical. **Not shipped** — the widgets keep their vanilla filenames, so no INI changes are needed.
5. **Contact sheet**: Generate `dist/preview_sheet.png` with all elements in all states (normal/hover/active/disabled) for visual QA.