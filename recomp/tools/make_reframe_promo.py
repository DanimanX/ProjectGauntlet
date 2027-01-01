#!/usr/bin/env python3
"""Generate README showcase assets and a cinematic 1080p @ 30fps Before/After Re:Frame trailer
from REAL live Thunder Force V Stage 1 ("No Blue") GPU captures (Original 1997 vs 1080p PBR,
2K Ray Tracing, and 4K Path Tracing + 4K PBR Texture Pack) with the original Stage 1 CD-DA OST.
"""
import argparse
import math
import os
import subprocess
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

CYAN = (0, 245, 255)
MAGENTA = (255, 16, 128)
AMBER = (255, 174, 36)
LIME = (50, 255, 110)
DARK_BG = (5, 2, 11)
PANEL_BG = (10, 6, 20)
WHITE = (242, 248, 255)
MUTED = (165, 180, 205)

W, H, FPS = 1920, 1080, 30
DURATION = 24.0


def load_font(size: int):
    for p in [
        "/System/Library/Fonts/Supplemental/Menlo.ttc",
        "/System/Library/Fonts/Menlo.ttc",
        "/System/Library/Fonts/SFNSMono.ttf",
        "/System/Library/Fonts/Helvetica.ttc",
    ]:
        if os.path.exists(p):
            try:
                return ImageFont.truetype(p, size)
            except Exception:
                pass
    return ImageFont.load_default()


F_XL = load_font(78)
F_LG = load_font(44)
F_MD = load_font(28)
F_SM = load_font(22)
F_XS = load_font(18)


def draw_badge(draw: ImageDraw.ImageDraw, x: int, y: int, text: str, color, bg=(8, 6, 18, 228), font=F_SM):
    bbox = draw.textbbox((0, 0), text, font=font)
    tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
    pad_x, pad_y = 16, 9
    rect = [x, y, x + tw + pad_x * 2, y + th + pad_y * 2]
    draw.rectangle(rect, fill=bg, outline=color, width=2)
    draw.rectangle([x, y, x + 5, y + th + pad_y * 2], fill=color)
    draw.text((x + pad_x + 4, y + pad_y - 2), text, font=font, fill=WHITE)
    return rect[2] - rect[0], rect[3] - rect[1]


def fit_frame(im: Image.Image, tw: int, th: int, nearest: bool = False) -> Image.Image:
    return im.resize((tw, th), Image.NEAREST if nearest else Image.LANCZOS)


def crop_16_9(im: Image.Image, tw: int = W, th: int = H, nearest: bool = False) -> Image.Image:
    iw, ih = im.size
    # Keep top HUD + ocean horizon cleanly framed in 16:9 widescreen
    crop_h = min(ih, int(iw * th / tw))
    y0 = max(0, (ih - crop_h) // 3)
    return im.crop((0, y0, iw, y0 + crop_h)).resize((tw, th), Image.NEAREST if nearest else Image.LANCZOS)


def generate_readme_assets(cap: Path, assets_dir: Path):
    assets_dir.mkdir(parents=True, exist_ok=True)

    # 1. assets/reframe_menu_video.png (1280x720)
    menu = Image.open(cap / "menu_video_4k.bmp").convert("RGB").resize((1280, 720), Image.LANCZOS)
    menu.save(assets_dir / "reframe_menu_video.png", optimize=True)
    print("Wrote", assets_dir / "reframe_menu_video.png")

    # 2. assets/reframe_modes_showcase.png (1600x960 REAL Stage 1 4-mode comparison)
    orig = Image.open(cap / "combat_orig/g00120.png").convert("RGB")
    pbr = Image.open(cap / "still_1080p_pbr/g00120.png").convert("RGB")
    rt = Image.open(cap / "still_2k_rt/g00120.png").convert("RGB")
    pt = Image.open(cap / "still_4k_pt/g00120.png").convert("RGB")

    cw, ch = 1600, 960
    canvas = Image.new("RGBA", (cw, ch), DARK_BG + (255,))
    draw = ImageDraw.Draw(canvas)

    draw.rectangle([0, 0, cw, 78], fill=PANEL_BG + (255,))
    draw.rectangle([0, 76, cw, 79], fill=CYAN + (255,))
    draw.text((34, 20), "PROJECT GAUNTLET // RE:FRAME 1080p · 2K · 4K PBR, RT & PT", font=F_MD, fill=CYAN)
    hdr_r = "APPLE METAL + VULKAN SPIR-V  |  ALL MODES 60+ FPS"
    hdr_rw = draw.textlength(hdr_r, font=F_XS)
    draw.text((cw - hdr_rw - 34, 26), hdr_r, font=F_XS, fill=AMBER)

    pw, ph = 756, 405
    panels = [
        (32, 102, orig, True,  "1. ORIGINAL 1997 SATURN (352x224)", MUTED),
        (812, 102, pbr, False, "2. 1080p HD PBR PACK (235 FPS)", LIME),
        (32, 530, rt,   False, "3. 2K QHD + RAY TRACING (152 FPS)", CYAN),
        (812, 530, pt,  False, "4. 4K UHD + PATH TRACING (97 FPS)", MAGENTA),
    ]
    for x, y, im, is_orig, label, col in panels:
        rs = fit_frame(im, pw, ph, nearest=is_orig).convert("RGBA")
        canvas.paste(rs, (x, y))
        draw.rectangle([x - 2, y - 2, x + pw + 2, y + ph + 2], outline=col + (255,), width=2)
        draw_badge(draw, x + 12, y + ph - 50, label, col + (255,), font=F_XS)

    canvas.convert("RGB").save(assets_dir / "reframe_modes_showcase.png", optimize=True)
    print("Wrote", assets_dir / "reframe_modes_showcase.png")

    # 3. assets/reframe_before_after.gif (760x506 REAL Stage 1 live combat Before/After laser wipe)
    c_orig = sorted((cap / "combat_orig").glob("g*.png"))
    c_pt = sorted((cap / "combat_pt").glob("g*.png"))
    n_gif = min(len(c_orig), len(c_pt), 90)
    gw, gh = 760, 506
    gif_frames = []
    for idx in range(n_gif):
        im_o = fit_frame(Image.open(c_orig[idx]).convert("RGB"), gw, gh, nearest=True)
        im_p = fit_frame(Image.open(c_pt[idx]).convert("RGB"), gw, gh, nearest=False)
        t_norm = idx / float(n_gif)
        split_x = int(gw * (0.50 - 0.40 * math.cos(2.0 * math.pi * t_norm)))
        comp = im_p.copy()
        comp.paste(im_o.crop((0, 0, split_x, gh)), (0, 0))
        d = ImageDraw.Draw(comp)
        d.rectangle([split_x - 3, 0, split_x + 3, gh], fill=(0, 140, 190))
        d.rectangle([split_x - 1, 0, split_x + 1, gh], fill=CYAN)

        d.rectangle([10, gh - 38, 250, gh - 10], fill=(10, 6, 20))
        d.rectangle([10, gh - 38, 250, gh - 10], outline=MUTED, width=1)
        d.text((18, gh - 33), "ORIGINAL 1997 (352x224)", font=F_XS, fill=WHITE)

        d.rectangle([gw - 294, gh - 38, gw - 10, gh - 10], fill=(10, 6, 20))
        d.rectangle([gw - 294, gh - 38, gw - 10, gh - 10], outline=CYAN, width=1)
        d.text((gw - 284, gh - 33), "4K PBR + PATH TRACING (97 FPS)", font=F_XS, fill=CYAN)
        gif_frames.append(comp.quantize(colors=256, method=Image.Quantize.MEDIANCUT))

    gif_frames[0].save(
        assets_dir / "reframe_before_after.gif",
        save_all=True,
        append_images=gif_frames[1:],
        duration=55,
        loop=0,
        optimize=True,
    )
    print("Wrote", assets_dir / "reframe_before_after.gif")


def render_trailer_frame(fi: int, data: dict) -> Image.Image:
    t = fi / float(FPS)
    canvas = Image.new("RGBA", (W, H), DARK_BG + (255,))
    draw = ImageDraw.Draw(canvas)

    # ---- ACT 1 (0.0 - 3.5s): Real Stage 1 Ocean Fly-In Title Reveal ----
    if t < 3.5:
        idx = min(len(data["fly_pt"]) - 1, int(t * FPS))
        bg = crop_16_9(data["fly_pt"][idx]).convert("RGBA")
        arr = np.asarray(bg, dtype=np.float32)
        fade = min(1.0, t / 0.5)
        arr[:, :, :3] *= (0.52 * fade)
        canvas.paste(Image.fromarray(arr.astype(np.uint8)), (0, 0))
        draw = ImageDraw.Draw(canvas)

        draw.rectangle([180, 320, W - 180, 324], fill=CYAN + (255,))
        draw.rectangle([180, 700, W - 180, 704], fill=MAGENTA + (255,))

        title = "PROJECT GAUNTLET"
        sub = "THUNDER FORCE V  //  RE:FRAME NEXT-GEN"
        tag = "1080p · 2K · 4K PBR TEXTURES  •  RAY TRACING  •  PATH TRACING"
        perf = "REAL-TIME 60+ FPS ON APPLE METAL & VULKAN  (4K PT: 97 FPS)"
        for txt, y, fnt, col in [
            (title, 370, F_XL, WHITE),
            (sub, 475, F_LG, CYAN),
            (tag, 560, F_MD, AMBER),
            (perf, 622, F_SM, LIME),
        ]:
            tw = draw.textlength(txt, font=fnt)
            draw.text(((W - tw) / 2 + 3, y + 3), txt, font=fnt, fill=(0, 0, 0, 220))
            draw.text(((W - tw) / 2, y), txt, font=fnt, fill=col + (255,))

    # ---- ACT 2 (3.5 - 10.5s): REAL Stage 1 Live Combat Before/After Laser Wipe ----
    elif t < 10.5:
        local = (t - 3.5) / 7.0
        idx = int((t - 3.5) * FPS) % len(data["c_orig"])
        # Side-centered 1440x1080 pure 4:3 with subtle dark side bars OR full-bleed 1920x1080!
        # Use full 1440x1080 centered so ZERO HUD or ocean is cropped!
        vw, vh = 1440, 1080
        vx = (W - vw) // 2
        im_o = fit_frame(data["c_orig"][idx], vw, vh, nearest=True)
        im_p = fit_frame(data["c_pt"][idx], vw, vh, nearest=False)
        split = int(vw * (0.50 - 0.44 * math.cos(2.0 * math.pi * local)))
        comp = im_p.copy()
        comp.paste(im_o.crop((0, 0, split, vh)), (0, 0))
        canvas.paste(comp.convert("RGBA"), (vx, 0))
        draw = ImageDraw.Draw(canvas)

        lx = vx + split
        draw.rectangle([lx - 5, 0, lx + 5, H], fill=(0, 140, 200, 180))
        draw.rectangle([lx - 2, 0, lx + 2, H], fill=CYAN + (255,))
        draw.rectangle([vx - 2, 0, vx + vw + 2, H], outline=CYAN + (140,), width=2)

        draw_badge(draw, vx + 22, 140, "BEFORE // 1997 SATURN (352x224)", MUTED + (255,), font=F_MD)
        r_txt = "AFTER // 4K PBR + PATH TRACING (97 FPS)"
        r_w = int(draw.textlength(r_txt, font=F_MD)) + 42
        draw_badge(draw, vx + vw - r_w - 22, 140, r_txt, CYAN + (255,), font=F_MD)
        draw_badge(draw, vx + 22, H - 72, "STAGE 1 'NO BLUE' LIVE NATIVE RECOMP  •  274 REAL 4K PBR ASSETS  •  VOLUMETRIC CLOUDS + PBR OCEAN", AMBER + (255,), font=F_SM)

    # ---- ACT 3 (10.5 - 16.5s): Sub-Boss Ocean Breach Wipe + 4-Tier Comparison ----
    elif t < 16.5:
        local = t - 10.5
        if local < 3.4:
            idx = int(local * FPS) % len(data["s_orig"])
            vw, vh = 1440, 1080
            vx = (W - vw) // 2
            im_o = fit_frame(data["s_orig"][idx], vw, vh, nearest=True)
            im_p = fit_frame(data["s_pt"][idx], vw, vh, nearest=False)
            split = int(vw * (0.12 + 0.76 * (local / 3.4)))
            comp = im_p.copy()
            comp.paste(im_o.crop((0, 0, split, vh)), (0, 0))
            canvas.paste(comp.convert("RGBA"), (vx, 0))
            draw = ImageDraw.Draw(canvas)
            lx = vx + split
            draw.rectangle([lx - 5, 0, lx + 5, H], fill=(0, 140, 200, 180))
            draw.rectangle([lx - 2, 0, lx + 2, H], fill=CYAN + (255,))
            draw_badge(draw, vx + 22, 140, "1997 SATURN ORIGINAL", MUTED + (255,), font=F_MD)
            r_txt = "RE:FRAME 4K PATH TRACING (95 FPS)"
            r_w = int(draw.textlength(r_txt, font=F_MD)) + 42
            draw_badge(draw, vx + vw - r_w - 22, 140, r_txt, MAGENTA + (255,), font=F_MD)
            draw_badge(draw, vx + 22, H - 72, "STAGE 1 SUB-BOSS BREACH  •  11,841 VDP1 JOBS/FRAME  •  SUBMERGED RUINS + GLOSSY OCEAN", LIME + (255,), font=F_SM)
        else:
            # 4-Mode Comparison Grid (Original / 1080p PBR / 2K RT / 4K PT)
            pw, ph = 910, 490
            coords = [
                (40, 36, data["still_orig"], True,  "1. ORIGINAL 1997 (352x224)", MUTED),
                (970, 36, data["still_1080p"], False, "2. 1080p HD PBR PACK (235 FPS)", LIME),
                (40, 550, data["still_2k"], False,  "3. 2K QHD + RAY TRACING (152 FPS)", CYAN),
                (970, 550, data["still_4k"], False, "4. 4K UHD + PATH TRACING (97 FPS)", MAGENTA),
            ]
            for x, y, im, is_orig, lbl, col in coords:
                canvas.paste(fit_frame(im, pw, ph, nearest=is_orig).convert("RGBA"), (x, y))
                draw.rectangle([x - 2, y - 2, x + pw + 2, y + ph + 2], outline=col + (255,), width=2)
                draw_badge(draw, x + 14, y + ph - 58, lbl, col + (255,), font=F_SM)

    # ---- ACT 4 (16.5 - 20.5s): New In-App 4K VIDEO Menu ----
    elif t < 20.5:
        menu = data["menu"].resize((1728, 972), Image.LANCZOS).convert("RGBA")
        mx, my = (W - 1728) // 2, 24
        canvas.paste(menu, (mx, my))
        draw = ImageDraw.Draw(canvas)
        draw.rectangle([mx - 2, my - 2, mx + 1730, my + 974], outline=CYAN + (255,), width=2)
        draw_badge(draw, 48, H - 74, "SELECTABLE 1080p / 2K / 4K PBR TEXTURES & OUTPUT  •  F8: TOGGLE ORIGINAL/NEXT-GEN  •  F9: CYCLE MODE", CYAN + (255,), font=F_SM)

    # ---- ACT 5 (20.5 - 24.0s): Finale & Benchmark Outro ----
    else:
        local = t - 20.5
        idx = int(t * FPS) % len(data["c_pt"])
        bg = crop_16_9(data["c_pt"][idx]).convert("RGBA")
        arr = np.asarray(bg, dtype=np.float32)
        arr[:, :, :3] *= 0.42
        canvas.paste(Image.fromarray(arr.astype(np.uint8)), (0, 0))
        draw = ImageDraw.Draw(canvas)

        draw.rectangle([180, 310, W - 180, 314], fill=CYAN + (255,))
        draw.rectangle([180, 720, W - 180, 724], fill=MAGENTA + (255,))
        for txt, y, fnt, col in [
            ("THUNDER FORCE V // RE:FRAME NEXT-GEN", 365, F_LG, WHITE),
            ("1080p PT: 182 FPS   •   2K PT: 142 FPS   •   4K PT: 97 FPS", 465, F_MD, LIME),
            ("ORIGINAL STAGE 1 OST: 'LEGENDARY WINGS' (CD-DA TRACK 03)", 545, F_SM, CYAN),
            ("github.com/DanimanX/ProjectGauntlet", 620, F_MD, AMBER),
        ]:
            tw = draw.textlength(txt, font=fnt)
            draw.text(((W - tw) / 2, y), txt, font=fnt, fill=col + (255,))

        if local > 2.2:
            fade = max(0.0, 1.0 - (local - 2.2) / 1.3)
            arr2 = np.asarray(canvas, dtype=np.float32)
            arr2[:, :, :3] *= fade
            canvas = Image.fromarray(arr2.astype(np.uint8))

    return canvas.convert("RGB")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cap-dir", required=True, help="Directory with real Stage 1 captures")
    ap.add_argument("--audio", required=True, help="Original Stage 1 CD-DA WAV/FLAC/MP3 audio")
    ap.add_argument("--audio-offset", type=float, default=2.0, help="Start offset in seconds into OST")
    ap.add_argument("--assets-dir", default="assets")
    ap.add_argument("--preview", action="store_true")
    args = ap.parse_args()

    cap = Path(args.cap_dir)
    assets_dir = Path(args.assets_dir)

    generate_readme_assets(cap, assets_dir)

    def load_seq(sub: str):
        return [Image.open(p).convert("RGB") for p in sorted((cap / sub).glob("g*.png"))]

    data = {
        "fly_pt": load_seq("flyin_pt"),
        "c_orig": load_seq("combat_orig"),
        "c_pt": load_seq("combat_pt"),
        "s_orig": load_seq("subboss_orig"),
        "s_pt": load_seq("subboss_pt"),
        "still_orig": Image.open(cap / "combat_orig/g00120.png").convert("RGB"),
        "still_1080p": Image.open(cap / "still_1080p_pbr/g00120.png").convert("RGB"),
        "still_2k": Image.open(cap / "still_2k_rt/g00120.png").convert("RGB"),
        "still_4k": Image.open(cap / "still_4k_pt/g00120.png").convert("RGB"),
        "menu": Image.open(cap / "menu_video_4k.bmp").convert("RGB"),
    }

    total_frames = int(DURATION * FPS)
    if args.preview:
        prev = cap / "trailer_preview"
        prev.mkdir(parents=True, exist_ok=True)
        for sec in [1.5, 6.2, 12.0, 15.0, 18.0, 21.5]:
            img = render_trailer_frame(int(sec * FPS), data)
            img.save(prev / f"p_{sec:04.1f}s.png")
            print("Saved preview:", prev / f"p_{sec:04.1f}s.png")
        return

    mp4_path = assets_dir / "reframe_trailer.mp4"
    # Fade out the original Stage 1 OST smoothly over the last 1.5s
    af = f"afade=t=in:st=0:d=0.4,afade=t=out:st={DURATION - 1.5:.2f}:d=1.5"
    cmd = [
        "ffmpeg", "-y",
        "-f", "rawvideo", "-vcodec", "rawvideo",
        "-s", f"{W}x{H}", "-pix_fmt", "rgb24", "-r", str(FPS), "-i", "-",
        "-ss", str(args.audio_offset), "-t", str(DURATION), "-i", str(args.audio),
        "-af", af,
        "-c:v", "libx264", "-pix_fmt", "yuv420p", "-preset", "medium", "-crf", "18",
        "-c:a", "aac", "-b:a", "256k", "-shortest",
        str(mp4_path),
    ]
    proc = subprocess.Popen(cmd, stdin=subprocess.PIPE)
    for fi in range(total_frames):
        frame = render_trailer_frame(fi, data)
        proc.stdin.write(frame.tobytes())
    proc.stdin.close()
    rc = proc.wait()
    if rc != 0:
        raise RuntimeError(f"ffmpeg exited with {rc}")
    print("Wrote real Stage 1 trailer with original OST:", mp4_path)


if __name__ == "__main__":
    main()
