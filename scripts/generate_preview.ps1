# ============================================================================
# generate_preview.ps1 — Generate standardized 700x700 WRSR previewimage.png
# ============================================================================
# Reads mods/<Mod>/steamcmd/preview.json and renders a 700x700 1:1 propaganda
# poster in the exact Glorious Republic Mod Loader (GRML) visual style:
#   - Matte charcoal + blueprint grid + subtle paper grain
#   - Constructivist diagonal crimson & gold geometric beams
#   - GRML 16-tooth gold gear centerpiece with sharp flat-vector mod emblem
#   - Bold upright condensed cream typography & crimson-accented GRML chips
#
# Usage: .\scripts\generate_preview.ps1 -Mod CODispatchControl
# ============================================================================
param(
    [Parameter(Mandatory = $true)]
    [string]$Mod
)

$ErrorActionPreference = "Stop"
$Root     = Split-Path $PSScriptRoot -Parent
$ModDir   = Join-Path $Root "mods\$Mod"
$SpecPath = Join-Path $ModDir "steamcmd\preview.json"
$OutPath  = Join-Path $ModDir "steamcmd\previewimage.png"

if (-not (Test-Path $SpecPath)) {
    throw "Preview spec not found: $SpecPath"
}

$spec = Get-Content $SpecPath -Raw -Encoding UTF8 | ConvertFrom-Json

Add-Type -AssemblyName System.Drawing

function New-Rect {
    param([float]$X, [float]$Y, [float]$W, [float]$H)
    return (New-Object System.Drawing.RectangleF $X, $Y, $W, $H)
}

function New-PointF {
    param([float]$X, [float]$Y)
    return (New-Object System.Drawing.PointF $X, $Y)
}

function Draw-GrmlGear {
    param(
        [System.Drawing.Graphics]$G,
        [float]$Cx,
        [float]$Cy,
        [float]$OuterR,
        [float]$InnerR,
        [int]$Teeth,
        [System.Drawing.Brush]$GearBrush,
        [System.Drawing.Brush]$HoleBrush
    )
    $pts = New-Object System.Collections.Generic.List[System.Drawing.PointF]
    $step = (2.0 * [Math]::PI) / $Teeth
    $rootR = $OuterR - 17.0
    for ($i = 0; $i -lt $Teeth; $i++) {
        $a0 = $i * $step - ($step * 0.22)
        $a1 = $i * $step - ($step * 0.14)
        $a2 = $i * $step + ($step * 0.14)
        $a3 = $i * $step + ($step * 0.22)
        $a4 = ($i + 0.5) * $step
        $pts.Add((New-PointF ($Cx + $rootR * [Math]::Cos($a0)) ($Cy + $rootR * [Math]::Sin($a0))))
        $pts.Add((New-PointF ($Cx + $OuterR * [Math]::Cos($a1)) ($Cy + $OuterR * [Math]::Sin($a1))))
        $pts.Add((New-PointF ($Cx + $OuterR * [Math]::Cos($a2)) ($Cy + $OuterR * [Math]::Sin($a2))))
        $pts.Add((New-PointF ($Cx + $rootR * [Math]::Cos($a3)) ($Cy + $rootR * [Math]::Sin($a3))))
        $pts.Add((New-PointF ($Cx + $rootR * [Math]::Cos($a4)) ($Cy + $rootR * [Math]::Sin($a4))))
    }
    $G.FillPolygon($GearBrush, $pts.ToArray())
    $G.FillEllipse($HoleBrush, ($Cx - $InnerR), ($Cy - $InnerR), ($InnerR * 2), ($InnerR * 2))
}

$W = 700
$H = 700
$bmp = New-Object System.Drawing.Bitmap $W, $H, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
$g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::ClearTypeGridFit

# Exact GRML Palette (matching github-social-preview.png)
$cBg          = [System.Drawing.Color]::FromArgb(255, 22, 23, 24)     # #161718 matte charcoal
$cPanel       = [System.Drawing.Color]::FromArgb(255, 28, 29, 31)     # #1C1D1F card surface
$cGrid        = [System.Drawing.Color]::FromArgb(255, 34, 36, 38)     # #222426 blueprint grid
$cBorder      = [System.Drawing.Color]::FromArgb(255, 54, 57, 61)     # #36393D frame
$cCream       = [System.Drawing.Color]::FromArgb(255, 239, 236, 228)  # #EFECE4 aged cream
$cMuted       = [System.Drawing.Color]::FromArgb(255, 166, 170, 174)  # #A6AAAE muted grey
$cGold        = [System.Drawing.Color]::FromArgb(255, 213, 167, 75)   # #D5A74B GRML gold
$cGoldDim     = [System.Drawing.Color]::FromArgb(70, 213, 167, 75)    # Translucent gold beam
$cCrimson     = [System.Drawing.Color]::FromArgb(255, 168, 38, 34)    # #A82622 GRML crimson
$cCrimsonBeam = [System.Drawing.Color]::FromArgb(145, 148, 32, 28)    # Constructivist beam
$cSkyline     = [System.Drawing.Color]::FromArgb(255, 15, 16, 17)     # #0F1011 skyline silhouette
$cChipBg      = [System.Drawing.Color]::FromArgb(255, 28, 30, 32)     # #1C1E20 badge bg

$bBg          = New-Object System.Drawing.SolidBrush $cBg
$bPanel       = New-Object System.Drawing.SolidBrush $cPanel
$bCream       = New-Object System.Drawing.SolidBrush $cCream
$bMuted       = New-Object System.Drawing.SolidBrush $cMuted
$bGold        = New-Object System.Drawing.SolidBrush $cGold
$bGoldDim     = New-Object System.Drawing.SolidBrush $cGoldDim
$bCrimson     = New-Object System.Drawing.SolidBrush $cCrimson
$bCrimsonBeam = New-Object System.Drawing.SolidBrush $cCrimsonBeam
$bSkyline     = New-Object System.Drawing.SolidBrush $cSkyline
$bChipBg      = New-Object System.Drawing.SolidBrush $cChipBg

$penGrid      = New-Object System.Drawing.Pen $cGrid, 1
$penBorder    = New-Object System.Drawing.Pen $cBorder, 1.5
$penGold1     = New-Object System.Drawing.Pen $cGold, 1.2
$penGold2     = New-Object System.Drawing.Pen $cGold, 2.0
$penCream2    = New-Object System.Drawing.Pen $cCream, 2.0
$penCream4    = New-Object System.Drawing.Pen $cCream, 4.0

# 1. Matte Charcoal Background + Architectural Blueprint Grid
$g.Clear($cBg)
for ($x = 0; $x -le $W; $x += 35) { $g.DrawLine($penGrid, $x, 0, $x, $H) }
for ($y = 0; $y -le $H; $y += 35) { $g.DrawLine($penGrid, 0, $y, $W, $y) }

# 2. Constructivist Diagonal Crimson & Gold Beams (poster composition)
$beam1 = [System.Drawing.PointF[]]@(
    (New-PointF -40 430), (New-PointF 740 160), (New-PointF 740 245), (New-PointF -40 515)
)
$g.FillPolygon($bCrimsonBeam, $beam1)

$beam2 = [System.Drawing.PointF[]]@(
    (New-PointF -40 535), (New-PointF 740 265), (New-PointF 740 295), (New-PointF -40 565)
)
$g.FillPolygon($bGoldDim, $beam2)

# Corner constructivist slashes
$g.FillPolygon($bCrimson, [System.Drawing.PointF[]]@(
    (New-PointF 0 0), (New-PointF 110 0), (New-PointF 0 110)
))
$g.FillPolygon($bGold, [System.Drawing.PointF[]]@(
    (New-PointF 610 0), (New-PointF 700 0), (New-PointF 700 90)
))

# 3. Subtle Paper Grain
$rng = New-Object System.Random 1979
$bGrainL = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(10, 239, 236, 228))
$bGrainD = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(14, 0, 0, 0))
for ($i = 0; $i -lt 3200; $i++) {
    $gb = if (($i % 2) -eq 0) { $bGrainL } else { $bGrainD }
    $g.FillRectangle($gb, $rng.Next(0, $W), $rng.Next(0, $H), 2, 2)
}

# 4. Inner Poster Card Frame (sharp architectural borders + crosshair ticks)
$g.FillRectangle(([System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(215, 22, 23, 24))), 26, 26, $W - 52, $H - 52)
$g.DrawRectangle($penBorder, 26, 26, $W - 52, $H - 52)
$g.DrawRectangle($penGold1, 34, 34, $W - 68, $H - 68)

# 5. Top Propaganda Header (GRML Typography)
$fEyebrow  = New-Object System.Drawing.Font "Bahnschrift", 11.5, ([System.Drawing.FontStyle]::Bold)
if ($fEyebrow.Name -ne "Bahnschrift") { $fEyebrow = New-Object System.Drawing.Font "Segoe UI", 11, ([System.Drawing.FontStyle]::Bold) }
$fSub      = New-Object System.Drawing.Font "Segoe UI", 12, ([System.Drawing.FontStyle]::Regular)
$fChip     = New-Object System.Drawing.Font "Segoe UI", 9.5, ([System.Drawing.FontStyle]::Bold)

$sfCenter = New-Object System.Drawing.StringFormat
$sfCenter.Alignment = [System.Drawing.StringAlignment]::Center
$sfCenter.LineAlignment = [System.Drawing.StringAlignment]::Center

$g.DrawString("WORKERS & RESOURCES: SOVIET REPUBLIC", $fEyebrow, $bGold, (New-Rect 44 48 ($W - 88) 24), $sfCenter)

$titleText = ([string]$spec.title).ToUpper()
$titleSize = if ($titleText.Length -gt 19) { 33 } elseif ($titleText.Length -gt 15) { 37 } else { 42 }
$fTitle = New-Object System.Drawing.Font "Bahnschrift", $titleSize, ([System.Drawing.FontStyle]::Bold)
if ($fTitle.Name -ne "Bahnschrift") { $fTitle = New-Object System.Drawing.Font "Segoe UI", $titleSize, ([System.Drawing.FontStyle]::Bold) }

$g.DrawString($titleText, $fTitle, $bCream, (New-Rect 42 74 ($W - 84) 56), $sfCenter)

# Crimson constructivist underline bar
$g.FillRectangle($bCrimson, 140, 134, $W - 280, 4)

$subText = if ($spec.subtitle) { [string]$spec.subtitle } else { "Native x64 Plugin for Glorious Republic Mod Loader" }
$g.DrawString($subText, $fSub, $bMuted, (New-Rect 50 144 ($W - 100) 28), $sfCenter)

# 6. Centerpiece: Framed Artwork (content/theme mods) OR GRML 16-Tooth Gold Gear + Icon (tweak mods)
$artworkFile = if ($spec.artwork) { Join-Path (Split-Path $SpecPath -Parent) ([string]$spec.artwork) } else { "" }
$hasArtwork = [bool]($artworkFile -and (Test-Path $artworkFile))
if ($hasArtwork) {
    $artImg = [System.Drawing.Image]::FromFile($artworkFile)
    $boxX = 56; $boxY = 186; $boxW = $W - 112; $boxH = 398
    $g.FillRectangle($bPanel, $boxX, $boxY, $boxW, $boxH)
    $destX = [float]$boxX; $destY = [float]$boxY
    $destW = [float]$boxW; $destH = [float]$boxH
    $srcW  = [float]$artImg.Width; $srcH = [float]$artImg.Height
    $destAspect = $destW / $destH
    $srcAspect  = $srcW / $srcH
    if ($srcAspect -lt $destAspect) {
        $cropW = $srcW
        $cropH = $srcW / $destAspect
        $cropX = 0.0
        $cropY = ($srcH - $cropH) / 2.0
    } else {
        $cropH = $srcH
        $cropW = $srcH * $destAspect
        $cropX = ($srcW - $cropW) / 2.0
        $cropY = 0.0
    }
    $destRect = New-Object System.Drawing.RectangleF $destX, $destY, $destW, $destH
    $srcRect  = New-Object System.Drawing.RectangleF $cropX, $cropY, $cropW, $cropH
    $g.DrawImage($artImg, $destRect, $srcRect, [System.Drawing.GraphicsUnit]::Pixel)
    $artImg.Dispose()
    # Crisp GRML gold & crimson frame
    $g.DrawRectangle($penGold2, $boxX, $boxY, $boxW, $boxH)
    $g.FillRectangle($bCrimson, $boxX, $boxY, 6, $boxH)
    $g.FillRectangle($bCrimson, $boxX + $boxW - 6, $boxY, 6, $boxH)
} else {
$cx = 350.0
$cy = 376.0
# Subtle blueprint crosshair behind gear
$g.DrawLine($penGrid, 90, $cy, 610, $cy)
$g.DrawLine($penGrid, $cx, 195, $cx, 555)
$g.DrawRectangle($penGrid, $cx - 170, $cy - 170, 340, 340)

Draw-GrmlGear -G $g -Cx $cx -Cy $cy -OuterR 156 -InnerR 116 -Teeth 16 -GearBrush $bGold -HoleBrush $bBg

# Inner ring
$g.DrawEllipse($penBorder, $cx - 114, $cy - 114, 228, 228)

$iconType = if ($spec.icon) { [string]$spec.icon } else { $Mod }

switch -Wildcard ($iconType) {
    "*AdaptiveSimSpeed*" {
        # Constructivist dial arc + crimson overdrive sector + triple chevrons
        $penCream10 = New-Object System.Drawing.Pen $cCream, 10.0
        $penCrim10  = New-Object System.Drawing.Pen $cCrimson, 10.0
        $g.DrawArc($penCream10, $cx - 72, $cy - 68, 144, 144, 155, 165)
        $g.DrawArc($penCrim10, $cx - 72, $cy - 68, 144, 144, 322, 62)
        # Needle
        $needle = [System.Drawing.PointF[]]@(
            (New-PointF ($cx - 6) ($cy + 14)),
            (New-PointF ($cx + 56) ($cy - 40)),
            (New-PointF ($cx + 8) ($cy + 20))
        )
        $g.FillPolygon($bGold, $needle)
        $g.FillEllipse($bCrimson, $cx - 14, $cy + 2, 28, 28)
        # Fast-forward chevrons >>>
        foreach ($dx in @(-46, -12, 22)) {
            $g.FillPolygon($bCream, [System.Drawing.PointF[]]@(
                (New-PointF ($cx + $dx) ($cy + 46)),
                (New-PointF ($cx + $dx + 16) ($cy + 62)),
                (New-PointF ($cx + $dx) ($cy + 78)),
                (New-PointF ($cx + $dx + 11) ($cy + 78)),
                (New-PointF ($cx + $dx + 27) ($cy + 62)),
                (New-PointF ($cx + $dx + 11) ($cy + 46))
            ))
        }
    }
    "*CODispatchControl*" {
        # Constructivist tower crane + suspended crimson concrete block
        $g.FillRectangle($bCream, $cx - 58, $cy - 54, 14, 128)
        $g.FillRectangle($bCream, $cx - 82, $cy - 54, 164, 12)
        $g.FillPolygon($bGold, [System.Drawing.PointF[]]@(
            (New-PointF ($cx - 51) ($cy - 78)),
            (New-PointF ($cx - 45) ($cy - 78)),
            (New-PointF ($cx + 66) ($cy - 54)),
            (New-PointF ($cx + 52) ($cy - 54))
        ))
        $g.DrawLine($penCream2, $cx + 42, $cy - 42, $cx + 42, $cy + 8)
        $g.FillRectangle($bCrimson, $cx + 18, $cy + 8, 48, 36)
        $g.DrawRectangle($penGold1, $cx + 18, $cy + 8, 48, 36)
        # Perspective track/foundation base
        $g.FillPolygon($bGold, [System.Drawing.PointF[]]@(
            (New-PointF ($cx - 72) ($cy + 72)),
            (New-PointF ($cx + 72) ($cy + 72)),
            (New-PointF ($cx + 82) ($cy + 82)),
            (New-PointF ($cx - 82) ($cy + 82))
        ))
    }
    "*CustomsSpeedControl*" {
        # Customs border gate + twin directional freight arrows
        $g.FillRectangle($bCream, $cx - 74, $cy - 8, 16, 80)
        $g.FillRectangle($bCream, $cx + 58, $cy - 8, 16, 80)
        $g.FillPolygon($bCrimson, [System.Drawing.PointF[]]@(
            (New-PointF ($cx - 72) ($cy + 4)),
            (New-PointF ($cx + 68) ($cy - 56)),
            (New-PointF ($cx + 74) ($cy - 42)),
            (New-PointF ($cx - 66) ($cy + 18))
        ))
        # Twin freight arrows
        $g.FillPolygon($bGold, [System.Drawing.PointF[]]@(
            (New-PointF ($cx - 42) ($cy + 14)), (New-PointF ($cx + 16) ($cy + 14)),
            (New-PointF ($cx + 16) ($cy + 5)), (New-PointF ($cx + 46) ($cy + 22)),
            (New-PointF ($cx + 16) ($cy + 39)), (New-PointF ($cx + 16) ($cy + 30)),
            (New-PointF ($cx - 42) ($cy + 30))
        ))
        $g.FillPolygon($bCream, [System.Drawing.PointF[]]@(
            (New-PointF ($cx + 42) ($cy + 46)), (New-PointF ($cx - 16) ($cy + 46)),
            (New-PointF ($cx - 16) ($cy + 37)), (New-PointF ($cx - 46) ($cy + 54)),
            (New-PointF ($cx - 16) ($cy + 71)), (New-PointF ($cx - 16) ($cy + 62)),
            (New-PointF ($cx + 42) ($cy + 62))
        ))
    }
    "*FamilyRemittances*" {
        # Westpaket parcel + crimson seal + gold currency mark
        $g.FillRectangle($bCream, $cx - 72, $cy - 46, 144, 92)
        $penBg4 = New-Object System.Drawing.Pen $cBg, 4.0
        $g.DrawLine($penBg4, $cx - 72, $cy - 46, $cx, $cy + 6)
        $g.DrawLine($penBg4, $cx + 72, $cy - 46, $cx, $cy + 6)
        $g.FillEllipse($bCrimson, $cx - 26, $cy - 18, 52, 52)
        $g.DrawEllipse($penGold2, $cx - 26, $cy - 18, 52, 52)
        $fUsd = New-Object System.Drawing.Font "Bahnschrift", 26, ([System.Drawing.FontStyle]::Bold)
        $g.DrawString("$", $fUsd, $bCream, (New-Rect ($cx - 26) ($cy - 18) 52 52), $sfCenter)
    }
    "*GRMLUIOverhaul*" {
        # Constructivist UI panel + gold/crimson sliders
        $g.FillRectangle($bPanel, $cx - 74, $cy - 54, 148, 108)
        $g.DrawRectangle($penCream4, $cx - 74, $cy - 54, 148, 108)
        $g.FillRectangle($bCrimson, $cx - 72, $cy - 52, 144, 24)
        $g.FillRectangle($bMuted, $cx - 56, $cy - 10, 112, 8)
        $g.FillRectangle($bGold, $cx + 10, $cy - 17, 16, 22)
        $g.FillRectangle($bMuted, $cx - 56, $cy + 22, 112, 8)
        $g.FillRectangle($bGold, $cx - 26, $cy + 15, 16, 22)
    }
    "*MediaRedirector*" {
        # Layered VFS asset cards (gold -> cream -> crimson)
        $g.FillRectangle($bGold, $cx - 64, $cy - 58, 86, 66)
        $g.FillRectangle($bCream, $cx - 38, $cy - 32, 86, 66)
        $g.FillRectangle($bCrimson, $cx - 12, $cy - 6, 86, 66)
        $g.DrawRectangle($penGold1, $cx - 12, $cy - 6, 86, 66)
        # Redirect arrow
        $g.FillPolygon($bCream, [System.Drawing.PointF[]]@(
            (New-PointF ($cx - 58) ($cy + 34)), (New-PointF ($cx - 32) ($cy + 34)),
            (New-PointF ($cx - 32) ($cy + 24)), (New-PointF ($cx - 8) ($cy + 42)),
            (New-PointF ($cx - 32) ($cy + 60)), (New-PointF ($cx - 32) ($cy + 50)),
            (New-PointF ($cx - 58) ($cy + 50))
        ))
    }
    "*SmartBayAccess*" {
        # Industrial depot roof + 3 parallel bay lanes
        $g.FillPolygon($bCrimson, [System.Drawing.PointF[]]@(
            (New-PointF ($cx - 80) ($cy - 22)),
            (New-PointF $cx ($cy - 72)),
            (New-PointF ($cx + 80) ($cy - 22))
        ))
        foreach ($bx in @(-56, -12, 32)) {
            $g.FillRectangle($bCream, $cx + $bx, $cy - 14, 24, 54)
            $g.FillPolygon($bGold, [System.Drawing.PointF[]]@(
                (New-PointF ($cx + $bx + 12) ($cy + 48)),
                (New-PointF ($cx + $bx + 24) ($cy + 68)),
                (New-PointF ($cx + $bx) ($cy + 68))
            ))
        }
    }
    "*SmartDOBatching*" {
        # Freight wagon / cargo block + minimum fill threshold gauge
        $g.FillRectangle($bCream, $cx - 56, $cy - 64, 112, 76)
        $penBg4 = New-Object System.Drawing.Pen $cBg, 4.0
        $g.DrawLine($penBg4, $cx - 56, $cy - 64, $cx + 56, $cy + 12)
        $g.DrawLine($penBg4, $cx + 56, $cy - 64, $cx - 56, $cy + 12)
        $g.FillRectangle($bPanel, $cx - 68, $cy + 28, 136, 26)
        $g.DrawRectangle($penCream2, $cx - 68, $cy + 28, 136, 26)
        $g.FillRectangle($bCrimson, $cx - 65, $cy + 31, 82, 20)
        $g.FillRectangle($bGold, $cx + 15, $cy + 24, 8, 34)
    }
    "*TechServiceControl*" {
        # Municipal factory + wrench/service cross
        $g.FillPolygon($bCream, [System.Drawing.PointF[]]@(
            (New-PointF ($cx - 66) ($cy + 46)), (New-PointF ($cx - 66) ($cy - 22)),
            (New-PointF ($cx - 22) ($cy - 44)), (New-PointF ($cx - 22) ($cy - 22)),
            (New-PointF ($cx + 22) ($cy - 44)), (New-PointF ($cx + 22) ($cy - 22)),
            (New-PointF ($cx + 66) ($cy - 22)), (New-PointF ($cx + 66) ($cy + 46))
        ))
        $g.FillRectangle($bCrimson, $cx - 14, $cy - 4, 28, 34)
        $g.FillRectangle($bGold, $cx - 46, $cy - 72, 16, 46)
    }
    "*TradePriceLimits*" {
        # Constructivist balance scale + crimson trade weights
        $g.FillRectangle($bCream, $cx - 6, $cy - 64, 12, 118)
        $g.FillRectangle($bCream, $cx - 48, $cy + 50, 96, 12)
        $g.FillRectangle($bGold, $cx - 72, $cy - 42, 144, 12)
        $g.DrawLine($penCream2, $cx - 66, $cy - 30, $cx - 82, $cy + 14)
        $g.DrawLine($penCream2, $cx - 66, $cy - 30, $cx - 50, $cy + 14)
        $g.FillRectangle($bCrimson, $cx - 86, $cy + 14, 40, 14)
        $g.DrawLine($penCream2, $cx + 66, $cy - 30, $cx + 50, $cy + 14)
        $g.DrawLine($penCream2, $cx + 66, $cy - 30, $cx + 82, $cy + 14)
        $g.FillRectangle($bCrimson, $cx + 46, $cy + 14, 40, 14)
    }
}
}

# 7. Subtle Silhouetted Soviet Industrial & Railway Skyline along the bottom (gear-icon mods only)
if (-not $hasArtwork) {
$skylinePts = [System.Drawing.PointF[]]@(
    (New-PointF 35 665),
    (New-PointF 35 588),
    (New-PointF 82 588), (New-PointF 82 558), (New-PointF 108 544), (New-PointF 108 558),
    (New-PointF 134 544), (New-PointF 134 558), (New-PointF 160 558), (New-PointF 160 582),
    (New-PointF 176 582), (New-PointF 180 518), (New-PointF 192 518), (New-PointF 196 582),
    (New-PointF 228 582), (New-PointF 228 544), (New-PointF 256 544), (New-PointF 256 582),
    (New-PointF 444 582), (New-PointF 444 552), (New-PointF 492 552), (New-PointF 492 582),
    (New-PointF 510 582), (New-PointF 514 522), (New-PointF 526 522), (New-PointF 530 582),
    (New-PointF 554 582), (New-PointF 554 550), (New-PointF 612 550), (New-PointF 612 578),
    (New-PointF 665 578), (New-PointF 665 665)
)
$g.FillPolygon($bSkyline, $skylinePts)
}

# 8. Bottom User-Centric Feature Chips (rectangular + crimson left accent bar)
$chips = if ($spec.tags -and $spec.tags.Count -gt 0) {
    @($spec.tags | ForEach-Object { ([string]$_).ToUpper() })
} else {
    @("SAVE-SAFE", "IN-GAME SETTINGS", "WRSR MOD")
}
$chipGap = 14
$chipWidths = @()
foreach ($cText in $chips) {
    $sz = $g.MeasureString($cText, $fChip)
    $chipWidths += [int][Math]::Ceiling($sz.Width + 28)
}
$totalW = ($chipWidths | Measure-Object -Sum).Sum + ($chipGap * ($chips.Count - 1))
$cxPos = [int](($W - $totalW) / 2)
$cyPos = 606

for ($i = 0; $i -lt $chips.Count; $i++) {
    $cw = $chipWidths[$i]
    $g.FillRectangle($bChipBg, $cxPos, $cyPos, $cw, 30)
    $g.DrawRectangle($penBorder, $cxPos, $cyPos, $cw, 30)
    $g.FillRectangle($bCrimson, $cxPos, $cyPos, 3, 30)
    $g.DrawString($chips[$i], $fChip, $bCream, (New-Rect ($cxPos + 3) $cyPos ($cw - 3) 30), $sfCenter)
    $cxPos += $cw + $chipGap
}

$bmp.Save($OutPath, [System.Drawing.Imaging.ImageFormat]::Png)
$g.Dispose()
$bmp.Dispose()

Write-Host "✓ Generated 700x700 previewimage.png -> $OutPath" -ForegroundColor Green
