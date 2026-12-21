#!/usr/bin/env python3
"""Generate the 1920x1080 M2 ShotTriggers-style functional gadget bezel artwork & layout INI
for ProjectGauntlet (Thunder Force V — RVR-01 Gauntlet)."""
import math
import pathlib
from PIL import Image, ImageDraw, ImageFont

W, H = 1920, 1080
S = 2  # 2x supersampling for crisp anti-aliased bevels and typography
SW, SH = W * S, H * S

WIN_X0, WIN_Y0, WIN_X1, WIN_Y1 = 240, 0, 1679, 1079

# Exact M2 gadget panel rects in 1920x1080 coordinates: (x0, y0, x1, y1, title, accent_rgb, tag)
LEFT_PANELS = [
    ("panel.stage",      12,  70, 226, 188, "MISSION",     ( 56, 214, 255), "STG"),
    ("panel.weapons",    12, 200, 226, 514, "ARMAMENT",    ( 56, 214, 255), "WEP"),
    ("panel.speed",      12, 526, 226, 636, "THRUST",      ( 72, 228, 255), "SPD"),
    ("panel.craw",       12, 648, 226, 780, "CRAW UNIT",   ( 64, 232, 180), "CRW"),
    ("panel.stock",      12, 792, 226, 976, "SHIP STOCK",  ( 56, 214, 255), "SHP"),
]

RIGHT_PANELS = [
    ("panel.score",      1694,  70, 1908, 266, "SCORE / RATE", (255, 196,  64), "SCR"),
    ("panel.overweapon", 1694, 278, 1908, 444, "OVER WEAPON",  (255, 152,  52), "OVW"),
    ("panel.threat",     1694, 456, 1908, 620, "THREAT / BOSS",(255,  76,  72), "ALT"),
    ("panel.input",      1694, 632, 1908, 874, "INPUT MONITOR",( 96, 196, 255), "PAD"),
    ("panel.system",     1694, 886, 1908,1064, "SYSTEM",       (128, 176, 214), "SYS"),
]


def load_font(paths, size):
    for p in paths:
        if pathlib.Path(p).exists():
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()


FONT_COND = [
    "/usr/share/fonts/gsfonts/NimbusSansNarrow-Bold.otf",
    "/usr/share/fonts/liberation/LiberationSans-Bold.ttf",
]
FONT_MONO = [
    "/usr/share/fonts/Adwaita/AdwaitaMono-Bold.ttf",
    "/usr/share/fonts/liberation/LiberationMono-Bold.ttf",
]


def chamfer_poly(x0, y0, x1, y1, c):
    return [
        (x0 + c, y0), (x1 - c, y0),
        (x1, y0 + c), (x1, y1 - c),
        (x1 - c, y1), (x0 + c, y1),
        (x0, y1 - c), (x0, y0 + c),
    ]


def draw_wing_chassis(img, draw, x0, x1, is_right):
    # Base vertical subtle matte slate gradient with fine horizontal brushed grain
    for y in range(SH):
        t = y / SH
        base_r = int(11 + 5 * math.sin(t * math.pi))
        base_g = int(15 + 7 * math.sin(t * math.pi))
        base_b = int(22 + 10 * math.sin(t * math.pi))
        # Subtle micro-brushed scan texture every 4 supersampled px (2px at 1080p)
        if (y // 2) % 2 == 0:
            base_r += 1; base_g += 1; base_b += 2
        draw.line([(x0, y), (x1, y)], fill=(base_r, base_g, base_b))

    # Subtle vertical tactical grid lines inside the chassis (very low contrast so zero distraction)
    for gx in range(x0 + 16 * S, x1, 24 * S):
        draw.line([(gx, 0), (gx, SH)], fill=(18, 25, 36), width=1)
    for gy in range(24 * S, SH, 32 * S):
        draw.line([(x0, gy), (x1, gy)], fill=(17, 23, 33), width=1)

    # Diagonal subtle Technosoft RVR-01 stealth stripe accent in outer upper corner
    if not is_right:
        pts = [(x0, 0), (x0 + 90 * S, 0), (x0, 90 * S)]
        draw.polygon(pts, fill=(16, 24, 36))
    else:
        pts = [(x1, 0), (x1 - 90 * S, 0), (x1, 90 * S)]
        draw.polygon(pts, fill=(16, 24, 36))

    # Precision metallic CRT bezel shroud edge facing the 4:3 game viewport
    if not is_right:
        edge = x1  # 240*S
        for dx, col in [
            (10, (14, 20, 29)), (9, (22, 31, 44)), (8, (32, 46, 64)),
            (7, (44, 62, 86)),  (6, (30, 44, 62)), (5, (20, 29, 42)),
            (4, (12, 17, 25)),  (3, (8, 12, 18)),  (2, (5, 7, 11)), (1, (3, 4, 6)),
        ]:
            draw.line([(edge - dx * S, 0), (edge - dx * S, SH)], fill=col, width=S)
        # Subtle cyan calibration hairline along CRT inner rail
        draw.line([(edge - 7 * S, 24 * S), (edge - 7 * S, SH - 24 * S)], fill=(46, 155, 205), width=S)
        # Micro registration ticks (M2 monitor calibration marks)
        for ty in (24, 270, 540, 810, 1056):
            draw.rectangle([edge - 11 * S, ty * S - S, edge - 5 * S, ty * S + S], fill=(90, 215, 255))
    else:
        edge = x0  # 1680*S
        for dx, col in [
            (10, (14, 20, 29)), (9, (22, 31, 44)), (8, (32, 46, 64)),
            (7, (44, 62, 86)),  (6, (30, 44, 62)), (5, (20, 29, 42)),
            (4, (12, 17, 25)),  (3, (8, 12, 18)),  (2, (5, 7, 11)), (1, (3, 4, 6)),
        ]:
            draw.line([(edge + dx * S, 0), (edge + dx * S, SH)], fill=col, width=S)
        draw.line([(edge + 7 * S, 24 * S), (edge + 7 * S, SH - 24 * S)], fill=(46, 155, 205), width=S)
        for ty in (24, 270, 540, 810, 1056):
            draw.rectangle([edge + 5 * S, ty * S - S, edge + 11 * S, ty * S + S], fill=(90, 215, 255))

    # Outer chassis vertical hairline rim
    rim_x = (x0 + 2 * S) if not is_right else (x1 - 3 * S)
    draw.line([(rim_x, 12 * S), (rim_x, SH - 12 * S)], fill=(28, 40, 56), width=S)


def draw_header_plate(draw, x0, y0, x1, y1, title, subtitle, accent):
    sx0, sy0, sx1, sy1 = x0 * S, y0 * S, x1 * S, y1 * S
    poly = chamfer_poly(sx0, sy0, sx1, sy1, 5 * S)
    draw.polygon(poly, fill=(14, 20, 30), outline=(42, 60, 84))
    # Left accent bar
    draw.rectangle([sx0 + 3 * S, sy0 + 6 * S, sx0 + 7 * S, sy1 - 6 * S], fill=accent)
    f_big = load_font(FONT_COND, 19 * S)
    f_sub = load_font(FONT_MONO, 10 * S)
    draw.text((sx0 + 14 * S, sy0 + 5 * S), title, font=f_big, fill=(228, 240, 252))
    draw.text((sx0 + 14 * S, sy0 + 28 * S), subtitle, font=f_sub, fill=(118, 152, 186))


def draw_gadget_bay(draw, x0, y0, x1, y1, title, accent, tag):
    sx0, sy0, sx1, sy1 = x0 * S, y0 * S, x1 * S, y1 * S
    c = 6 * S
    # Outer metallic bezel recess
    draw.polygon(chamfer_poly(sx0 - S, sy0 - S, sx1 + S, sy1 + S, c + S), fill=(5, 7, 11))
    # Main dark gadget housing
    draw.polygon(chamfer_poly(sx0, sy0, sx1, sy1, c), fill=(9, 13, 20), outline=(36, 52, 74))
    # Header bar (height 24px at 1080p)
    hh = 24 * S
    draw.polygon(
        [(sx0 + c, sy0 + S), (sx1 - c, sy0 + S), (sx1 - S, sy0 + c), (sx1 - S, sy0 + hh), (sx0 + S, sy0 + hh), (sx0 + S, sy0 + c)],
        fill=(18, 26, 38)
    )
    # Crisp 2px accent top rule inside header
    draw.rectangle([sx0 + c + 2 * S, sy0 + S, sx1 - c - 2 * S, sy0 + 3 * S], fill=accent)
    # Header bottom divider
    draw.line([(sx0 + S, sy0 + hh), (sx1 - S, sy0 + hh)], fill=(38, 56, 78), width=S)

    # Header title + right-side M2 module code pill
    f_hdr = load_font(FONT_COND, 14 * S)
    f_tag = load_font(FONT_MONO, 10 * S)
    draw.rectangle([sx0 + 8 * S, sy0 + 8 * S, sx0 + 12 * S, sy0 + 18 * S], fill=accent)
    draw.text((sx0 + 17 * S, sy0 + 5 * S), title, font=f_hdr, fill=(216, 232, 248))

    # Tag pill on top right
    tw = draw.textlength(tag, font=f_tag)
    px0 = int(sx1 - tw - 14 * S)
    draw.rectangle([px0, sy0 + 6 * S, sx1 - 7 * S, sy0 + 19 * S], fill=(12, 18, 28), outline=(48, 68, 92))
    draw.text((px0 + 4 * S, sy0 + 7 * S), tag, font=f_tag, fill=accent)

    # Subtle recessed interior CRT-screen dot/line grid inside the gadget body
    body_y0 = sy0 + hh + 2 * S
    for gy in range(body_y0 + 10 * S, sy1 - 4 * S, 12 * S):
        draw.line([(sx0 + 6 * S, gy), (sx1 - 6 * S, gy)], fill=(13, 19, 28), width=1)

    # Tiny corner chamfer highlights
    draw.line([(sx0 + c, sy1 - S), (sx0 + c + 14 * S, sy1 - S)], fill=(52, 76, 104), width=S)
    draw.line([(sx1 - c - 14 * S, sy1 - S), (sx1 - c, sy1 - S)], fill=(52, 76, 104), width=S)


def main():
    repo = pathlib.Path(__file__).resolve().parents[2]
    out_dir = repo / "recomp" / "assets" / "bezel"
    out_dir.mkdir(parents=True, exist_ok=True)

    img = Image.new("RGB", (SW, SH), (0, 0, 0))
    draw = ImageDraw.Draw(img)

    # Left and right wings
    draw_wing_chassis(img, draw, 0, WIN_X0 * S, is_right=False)
    draw_wing_chassis(img, draw, (WIN_X1 + 1) * S, SW, is_right=True)

    # Pure black 4:3 game aperture
    draw.rectangle([WIN_X0 * S, WIN_Y0 * S, (WIN_X1 + 1) * S - 1, (WIN_Y1 + 1) * S - 1], fill=(0, 0, 0))

    # Top plates
    draw_header_plate(draw, 12, 14, 226, 58, "RVR-01 GAUNTLET", "THUNDER FORCE V", (56, 214, 255))
    draw_header_plate(draw, 1694, 14, 1908, 58, "TACTICAL HUD", "SHOTTRIGGERS TELEMETRY", (255, 196, 64))

    # Left and right M2 gadget bays
    for _, x0, y0, x1, y1, title, acc, tag in LEFT_PANELS:
        draw_gadget_bay(draw, x0, y0, x1, y1, title, acc, tag)
    for _, x0, y0, x1, y1, title, acc, tag in RIGHT_PANELS:
        draw_gadget_bay(draw, x0, y0, x1, y1, title, acc, tag)

    # Left bottom clean specification stamp (y=990..1064)
    sx0, sy0, sx1, sy1 = 12 * S, 990 * S, 226 * S, 1064 * S
    draw.polygon(chamfer_poly(sx0, sy0, sx1, sy1, 5 * S), fill=(11, 16, 24), outline=(30, 44, 62))
    f_st1 = load_font(FONT_COND, 13 * S)
    f_st2 = load_font(FONT_MONO, 10 * S)
    draw.text((sx0 + 12 * S, sy0 + 10 * S), "PROJECT GAUNTLET", font=f_st1, fill=(170, 200, 228))
    draw.text((sx0 + 12 * S, sy0 + 30 * S), "SEGA SATURN // T-1811G", font=f_st2, fill=(92, 126, 158))
    draw.text((sx0 + 12 * S, sy0 + 48 * S), "VDP1+VDP2 60HZ GADGET", font=f_st2, fill=(68, 102, 132))
    # Subtle micro status bar decoration
    for i in range(6):
        bx = sx1 - (14 + i * 8) * S
        draw.rectangle([bx, sy0 + 12 * S, bx + 4 * S, sy0 + 22 * S],
                       fill=(46, 180, 225) if i < 4 else (28, 44, 62))

    # Downsample 2x -> 1920x1080 with Lanczos for razor-sharp edges
    final = img.resize((W, H), Image.Resampling.LANCZOS)
    jpg_path = out_dir / "gauntlet_16x9.jpg"
    final.save(jpg_path, "JPEG", quality=94, subsampling=0)
    print(f"Wrote {jpg_path} ({jpg_path.stat().st_size} bytes)")

    # Write matching INI with exact panel inner body rects (below 24px header bar)
    ini_lines = [
        "# M2 ShotTriggers-style functional gadget bezel layout for gauntlet_16x9.jpg (1920x1080).",
        "# All coordinates are pixels of the image itself; the host scales them with the image.",
        "image=gauntlet_16x9.jpg",
        "",
        "# Pure 4:3 screen opening (x0,y0,x1,y1, inclusive): 1440x1080 centred in 1920x1080.",
        f"window={WIN_X0},{WIN_Y0},{WIN_X1},{WIN_Y1}",
        "",
        "# Modular M2 gadget content areas (x0,y0,x1,y1 below the 24px panel header bar).",
    ]
    for key, x0, y0, x1, y1, title, _, _ in LEFT_PANELS + RIGHT_PANELS:
        ini_lines.append(f"{key}={x0 + 6},{y0 + 28},{x1 - 6},{y1 - 6}")
    ini_path = out_dir / "gauntlet_16x9.ini"
    ini_path.write_text("\n".join(ini_lines) + "\n")
    print(f"Wrote {ini_path}")


if __name__ == "__main__":
    main()
