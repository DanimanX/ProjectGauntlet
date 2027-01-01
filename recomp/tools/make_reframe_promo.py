#!/usr/bin/env python3
"""Generate README showcase assets and a 1080p @ 30fps Before/After Re:Frame trailer
for ProjectGauntlet (Thunder Force V — PBR, Ray Tracing & Path Tracing).

Follows the Replicant Promo Pipeline (1920x1080 @ 30fps, Cyberpunk neon palette,
synthesized 132 BPM Synthwave audio track, --preview keyframe inspection).
"""
import argparse
import math
import os
import subprocess
import wave
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

# Official Replicant / Cyberpunk Palette
CYAN = (0, 245, 255)
MAGENTA = (255, 16, 128)
NEON_PURPLE = (168, 70, 255)
AMBER = (255, 174, 36)
LIME = (50, 255, 110)
DARK_BG = (5, 2, 11)
PANEL_BG = (10, 6, 20)
WHITE = (242, 248, 255)
MUTED = (155, 170, 195)

W, H, FPS = 1920, 1080, 30
DURATION = 24.0
BPM = 132.0


def load_font(size: int, bold: bool = False):
    candidates = [
        "/System/Library/Fonts/Supplemental/Menlo.ttc",
        "/System/Library/Fonts/Menlo.ttc",
        "/System/Library/Fonts/SFNSMono.ttf",
        "/Library/Fonts/JetBrainsMono-Bold.ttf" if bold else "/Library/Fonts/JetBrainsMono-Regular.ttf",
        "/System/Library/Fonts/Helvetica.ttc",
    ]
    for p in candidates:
        if os.path.exists(p):
            try:
                return ImageFont.truetype(p, size)
            except Exception:
                pass
    return ImageFont.load_default()


F_XL = load_font(76, True)
F_LG = load_font(44, True)
F_MD = load_font(28, True)
F_SM = load_font(22, False)
F_XS = load_font(18, False)


def synthesize_soundtrack(wav_path: Path, duration: float = DURATION, sr: int = 44100):
    """Synthesize a punchy 132 BPM Cyber-Shmup Synthwave track in stereo WAV (-1.0 dBFS)."""
    n = int(duration * sr)
    t = np.arange(n, dtype=np.float64) / sr
    beat_dur = 60.0 / BPM
    step_dur = beat_dur / 4.0  # 16th notes

    # Minor progression (D minor -> Bb -> C -> A)
    roots = [146.83, 116.54, 130.81, 110.00]
    arp_offsets = [0, 3, 7, 12, 7, 3, 10, 7]

    left = np.zeros(n, dtype=np.float64)
    right = np.zeros(n, dtype=np.float64)

    # 1. Driving 16th-note analog saw bass
    step_idx = (t / step_dur).astype(np.int64)
    bar_idx = (step_idx // 16) % len(roots)
    step_phase = (t % step_dur) / step_dur
    bass_freq = np.array([roots[b] * 0.5 for b in bar_idx])
    bass_phase = np.cumsum(bass_freq / sr) % 1.0
    bass_saw = 2.0 * bass_phase - 1.0
    bass_env = np.exp(-step_phase * 5.2) * (1.0 - np.exp(-step_phase * 45.0))
    # Simple 1-pole lowpass via moving average feel
    bass = (bass_saw * 0.65 + np.sin(2.0 * np.pi * bass_phase) * 0.55) * bass_env * 0.34
    left += bass
    right += bass

    # 2. Shimmering Cyberpunk arpeggio (detuned stereo)
    arp_semi = np.array([arp_offsets[s % len(arp_offsets)] for s in step_idx])
    arp_freq = np.array([roots[b] * (2.0 ** (semi / 12.0)) for b, semi in zip(bar_idx, arp_semi)])
    arp_env = np.exp(-step_phase * 7.5) * (0.35 + 0.65 * (t > 3.2))
    ph_l = np.cumsum(arp_freq * 1.003 / sr) % 1.0
    ph_r = np.cumsum(arp_freq * 0.997 / sr) % 1.0
    arp_l = ((2.0 * ph_l - 1.0) * 0.5 + np.sign(np.sin(2 * np.pi * ph_l)) * 0.3) * arp_env * 0.14
    arp_r = ((2.0 * ph_r - 1.0) * 0.5 + np.sign(np.sin(2 * np.pi * ph_r)) * 0.3) * arp_env * 0.14
    left += arp_l
    right += arp_r

    # 3. Heroic FM-style shmup lead melody (enters at Act 2)
    lead_notes = [12, 12, 15, 14, 12, 10, 7, 10, 12, 15, 17, 15, 14, 12, 10, 14]
    eighth_idx = (t / (beat_dur * 0.5)).astype(np.int64)
    eighth_ph = (t % (beat_dur * 0.5)) / (beat_dur * 0.5)
    l_semi = np.array([lead_notes[i % len(lead_notes)] for i in eighth_idx])
    l_freq = np.array([roots[b] * (2.0 ** (s / 12.0)) for b, s in zip(bar_idx, l_semi)])
    l_ph = np.cumsum(l_freq / sr) * 2.0 * np.pi
    lead_sig = np.sin(l_ph + 1.8 * np.sin(2.0 * l_ph)) * np.exp(-eighth_ph * 2.6)
    lead_gate = np.clip((t - 3.5) / 1.0, 0.0, 1.0) * np.clip((duration - 1.2 - t) / 1.2, 0.0, 1.0)
    left += lead_sig * lead_gate * 0.16
    right += lead_sig * lead_gate * 0.14

    # 4. Four-on-the-floor punchy kick & crisp snare + hi-hat
    beat_ph = (t % beat_dur) / beat_dur
    kick_f = 155.0 * np.exp(-beat_ph * 26.0) + 46.0
    kick = np.sin(2.0 * np.pi * np.cumsum(kick_f / sr)) * np.exp(-beat_ph * 11.0) * 0.55
    kick *= (t > 1.5)

    rng = np.random.default_rng(42)
    noise = rng.standard_normal(n)
    beat_num = (t / beat_dur).astype(np.int64)
    is_snare = (beat_num % 2) == 1
    snare_env = np.where(is_snare, np.exp(-beat_ph * 16.0), 0.0)
    snare = (noise * 0.65 + np.sin(2.0 * np.pi * 190.0 * t) * 0.35) * snare_env * 0.28 * (t > 3.2)

    hat_env = np.exp(-step_phase * 38.0) * np.where((step_idx % 2) == 1, 1.0, 0.35)
    hat = noise * hat_env * 0.08 * (t > 3.2)

    left += kick + snare + hat
    right += kick + snare + hat * 0.85

    # 5. Subtle stereo pad & outro fade
    fade_in = np.clip(t / 0.8, 0.0, 1.0)
    fade_out = np.clip((duration - t) / 1.6, 0.0, 1.0)
    left *= fade_in * fade_out
    right *= fade_in * fade_out

    # Soft limiter to -1.0 dBFS (~0.89)
    stereo = np.stack([left, right], axis=1)
    stereo = np.tanh(stereo * 1.15) * 0.89
    pcm = np.clip(stereo * 32767.0, -32767, 32767).astype(np.int16)

    wav_path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(wav_path), "wb") as wf:
        wf.setnchannels(2)
        wf.setsampwidth(2)
        wf.setframerate(sr)
        wf.writeframes(pcm.tobytes())
    return pcm


def draw_badge(draw: ImageDraw.ImageDraw, x: int, y: int, text: str, color, bg=(10, 8, 22, 225), font=F_MD):
    bbox = draw.textbbox((0, 0), text, font=font)
    tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
    pad_x, pad_y = 18, 10
    rect = [x, y, x + tw + pad_x * 2, y + th + pad_y * 2]
    draw.rectangle(rect, fill=bg, outline=color, width=2)
    draw.rectangle([x, y, x + 6, y + th + pad_y * 2], fill=color)
    draw.text((x + pad_x + 4, y + pad_y - 2), text, font=font, fill=WHITE)
    return rect[2] - rect[0], rect[3] - rect[1]


def add_scanlines(img: Image.Image, alpha: float = 0.10) -> Image.Image:
    arr = np.asarray(img, dtype=np.float32)
    arr[::2, :, :3] *= (1.0 - alpha)
    return Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), img.mode)


def generate_readme_assets(scratch: Path, demo_out: Path, assets_dir: Path):
    assets_dir.mkdir(parents=True, exist_ok=True)

    # 1. assets/reframe_menu_video.png (1280x720 crisp capture of the new VIDEO menu)
    menu_img = Image.open(scratch / "menu_video.bmp").convert("RGB").resize((1280, 720), Image.LANCZOS)
    menu_img.save(assets_dir / "reframe_menu_video.png", optimize=True)
    print("Wrote", assets_dir / "reframe_menu_video.png")

    # 2. assets/reframe_modes_showcase.png (1600x900 2x2 comparison grid)
    orig = Image.open(scratch / "hero_orig/hero.png").convert("RGB")
    pbr = Image.open(scratch / "hero_pbr/hero.png").convert("RGB")
    rt = Image.open(scratch / "hero_rt/hero.png").convert("RGB")
    pt = Image.open(scratch / "hero_pt/hero.png").convert("RGB")
    tex_split = Image.open(demo_out / "demo_split_compare.png").convert("RGB")

    cw, ch = 1600, 960
    canvas = Image.new("RGBA", (cw, ch), DARK_BG + (255,))
    draw = ImageDraw.Draw(canvas)

    # Header bar
    draw.rectangle([0, 0, cw, 78], fill=PANEL_BG + (255,))
    draw.rectangle([0, 76, cw, 79], fill=CYAN + (255,))
    draw.text((34, 18), "PROJECT GAUNTLET // RE:FRAME NEXT-GEN GPU PIPELINE", font=F_MD, fill=CYAN)
    hdr_r = "VULKAN SPIR-V + APPLE METAL MSL  |  F8 / F9 LIVE TOGGLE"
    hdr_rw = draw.textlength(hdr_r, font=F_XS)
    draw.text((cw - hdr_rw - 34, 26), hdr_r, font=F_XS, fill=AMBER)

    # 2x2 panels (each 756x405)
    pw, ph = 756, 405
    panels = [
        (32, 102, orig, "1. ORIGINAL (1997 SATURN 1x)", MUTED),
        (812, 102, pbr, "2. HD PBR (AUTO-MATERIALS + BLOOM)", LIME),
        (32, 530, rt, "3. RAY TRACING (SOFT SHADOWS + REFLECTIONS)", CYAN),
        (812, 530, pt, "4. PATH TRACING (2-BOUNCE GI + SVGF DENOISE)", MAGENTA),
    ]
    for x, y, im, label, col in panels:
        rs = im.resize((pw, ph), Image.LANCZOS).convert("RGBA")
        canvas.paste(rs, (x, y))
        draw.rectangle([x - 2, y - 2, x + pw + 2, y + ph + 2], outline=col + (255,), width=2)
        draw_badge(draw, x + 12, y + ph - 52, label, col + (255,), font=F_XS)

    # Inset showing custom HD PBR texture pack replacement on Metal GPU
    inset_w, inset_h = 264, 168
    inset = tex_split.resize((inset_w, inset_h), Image.LANCZOS).convert("RGBA")
    ix, iy = 812 + pw - inset_w - 14, 530 + 14
    canvas.paste(inset, (ix, iy))
    draw.rectangle([ix - 2, iy - 2, ix + inset_w + 2, iy + inset_h + 2], outline=AMBER + (255,), width=2)
    draw.rectangle([ix, iy + inset_h - 24, ix + inset_w, iy + inset_h], fill=(5, 2, 11, 220))
    draw.text((ix + 8, iy + inset_h - 21), "CUSTOM HD PBR PACK (SPLIT)", font=load_font(14, True), fill=AMBER)

    canvas.convert("RGB").save(assets_dir / "reframe_modes_showcase.png", optimize=True)
    print("Wrote", assets_dir / "reframe_modes_showcase.png")

    # 3. assets/reframe_before_after.gif (720x450 animated before/after laser wipe on real gameplay)
    orig_frames = sorted((scratch / "orig").glob("f_*.png"))
    pt_frames = sorted((scratch / "pt").glob("f_*.png"))
    gif_frames = []
    n_gif = min(len(orig_frames), len(pt_frames), 72)
    gw, gh = 720, 450
    for idx in range(n_gif):
        im_o = Image.open(orig_frames[idx]).convert("RGB").resize((gw, gh), Image.LANCZOS)
        im_p = Image.open(pt_frames[idx]).convert("RGB").resize((gw, gh), Image.LANCZOS)
        # Smooth sinusoidal wipe from 15% to 85% and back
        t_norm = idx / float(n_gif)
        split_x = int(gw * (0.50 - 0.36 * math.cos(2.0 * math.pi * t_norm)))
        comp = im_p.copy()
        comp.paste(im_o.crop((0, 0, split_x, gh)), (0, 0))
        d = ImageDraw.Draw(comp)
        # Glowing cyan laser divider
        d.rectangle([split_x - 3, 0, split_x + 3, gh], fill=(0, 140, 180))
        d.rectangle([split_x - 1, 0, split_x + 1, gh], fill=CYAN)
        # Top/Bottom corner labels
        d.rectangle([10, gh - 38, 222, gh - 10], fill=(10, 6, 20))
        d.rectangle([10, gh - 38, 222, gh - 10], outline=MUTED, width=1)
        d.text((18, gh - 33), "ORIGINAL (1997)", font=F_XS, fill=WHITE)

        d.rectangle([gw - 252, gh - 38, gw - 10, gh - 10], fill=(10, 6, 20))
        d.rectangle([gw - 252, gh - 38, gw - 10, gh - 10], outline=CYAN, width=1)
        d.text((gw - 242, gh - 33), "RE:FRAME PATH TRACING", font=F_XS, fill=CYAN)
        gif_frames.append(comp.quantize(colors=256, method=Image.Quantize.MEDIANCUT))

    gif_frames[0].save(
        assets_dir / "reframe_before_after.gif",
        save_all=True,
        append_images=gif_frames[1:],
        duration=65,
        loop=0,
        optimize=True,
    )
    print("Wrote", assets_dir / "reframe_before_after.gif")


def render_trailer_frame(fi: int, total_frames: int, assets: dict, pcm: np.ndarray, sr: int = 44100) -> Image.Image:
    t = fi / float(FPS)
    beat_pos = (t * BPM / 60.0) % 1.0
    pulse = math.exp(-beat_pos * 5.0)

    canvas = Image.new("RGBA", (W, H), DARK_BG + (255,))
    draw = ImageDraw.Draw(canvas)

    # Subtle cyberpunk grid background
    for gx in range(0, W, 64):
        draw.line([(gx, 0), (gx, H)], fill=(18, 12, 36, 255), width=1)
    for gy in range(0, H, 64):
        draw.line([(0, gy), (W, gy)], fill=(18, 12, 36, 255), width=1)

    orig_list = assets["orig"]
    pbr_list = assets["pbr"]
    rt_list = assets["rt"]
    pt_list = assets["pt"]
    nf = len(orig_list)
    gidx = (fi // 2) % nf

    # Compute audio-reactive spectrum bars (24 bands)
    sample_start = int(t * sr)
    chunk = pcm[sample_start:sample_start + 1024, 0].astype(np.float32) / 32768.0
    if len(chunk) < 1024:
        chunk = np.pad(chunk, (0, 1024 - len(chunk)))
    spec = np.abs(np.fft.rfft(chunk * np.hanning(1024)))
    bars = [min(1.0, float(np.mean(spec[2 + b * 6:2 + (b + 1) * 6])) * 0.12) for b in range(24)]

    # ---- ACT 1 (0.0 - 3.5s): Title Reveal ----
    if t < 3.5:
        alpha = min(1.0, t / 0.7)
        bg_pt = assets["hero_pt"].resize((W, H), Image.LANCZOS).convert("RGBA")
        # Darken backdrop smoothly
        arr = np.asarray(bg_pt, dtype=np.float32)
        arr[:, :, :3] *= (0.28 + 0.10 * pulse) * alpha
        canvas.paste(Image.fromarray(arr.astype(np.uint8), "RGBA"), (0, 0))
        draw = ImageDraw.Draw(canvas)

        # Glowing horizontal bars
        draw.rectangle([180, 310, W - 180, 314], fill=CYAN + (255,))
        draw.rectangle([180, 680, W - 180, 684], fill=MAGENTA + (255,))

        title = "PROJECT GAUNTLET"
        sub = "THUNDER FORCE V  //  RE:FRAME NEXT-GEN UPDATE"
        tag = "HD PBR TEXTURE PACKS  •  RAY TRACING  •  PATH TRACING"
        tw = draw.textlength(title, font=F_XL)
        draw.text(((W - tw) / 2 + 3, 365 + 3), title, font=F_XL, fill=MAGENTA + (200,))
        draw.text(((W - tw) / 2, 365), title, font=F_XL, fill=WHITE + (255,))

        sw = draw.textlength(sub, font=F_LG)
        draw.text(((W - sw) / 2, 472), sub, font=F_LG, fill=CYAN + (255,))

        gw = draw.textlength(tag, font=F_MD)
        draw.text(((W - gw) / 2, 560), tag, font=F_MD, fill=AMBER + (255,))

        pill = "VULKAN SPIR-V  &  APPLE METAL MSL  |  REAL-TIME 60 FPS"
        pw = draw.textlength(pill, font=F_SM)
        draw.text(((W - pw) / 2, 725), pill, font=F_SM, fill=LIME + (255,))

    # ---- ACT 2 (3.5 - 10.5s): BEFORE vs AFTER Laser Wipe on live gameplay ----
    elif t < 10.5:
        local = (t - 3.5) / 7.0
        vw, vh = 1280, 960
        vx, vy = (W - vw) // 2, 62
        im_o = orig_list[gidx].resize((vw, vh), Image.LANCZOS)
        im_p = pt_list[gidx].resize((vw, vh), Image.LANCZOS)
        split = int(vw * (0.50 - 0.42 * math.cos(2.0 * math.pi * local)))
        comp = im_p.copy()
        comp.paste(im_o.crop((0, 0, split, vh)), (0, 0))
        canvas.paste(comp.convert("RGBA"), (vx, vy))
        draw = ImageDraw.Draw(canvas)
        draw.rectangle([vx - 3, vy - 3, vx + vw + 3, vy + vh + 3], outline=CYAN + (255,), width=3)
        # Laser wipe line
        lx = vx + split
        draw.rectangle([lx - 5, vy, lx + 5, vy + vh], fill=(0, 120, 160, 180))
        draw.rectangle([lx - 2, vy, lx + 2, vy + vh], fill=CYAN + (255,))

        draw_badge(draw, vx + 20, vy + 20, "BEFORE // ORIGINAL 1997 SATURN", MUTED + (255,), font=F_SM)
        r_txt = "AFTER // RE:FRAME PATH TRACING"
        r_w = int(draw.textlength(r_txt, font=F_SM)) + 40
        draw_badge(draw, vx + vw - r_w - 20, vy + 20, r_txt, CYAN + (255,), font=F_SM)
        draw_badge(draw, 48, H - 78, "LIVE STAGE 1: DEEP PURPLE BOSS  •  COOK-TORRANCE PBR + 2-BOUNCE GI + BLOOM", AMBER + (255,), font=F_SM)

    # ---- ACT 3 (10.5 - 16.0s): 4-Mode Progression + Custom HD PBR Texture Pack ----
    elif t < 16.0:
        local = t - 10.5
        if local < 3.4:
            # 2x2 live animated grid of all 4 modes simultaneously!
            pw, ph = 860, 460
            coords = [
                (80, 62, orig_list[gidx], "ORIGINAL (BIT-EXACT 1x)", MUTED),
                (980, 62, pbr_list[gidx], "HD PBR (AUTO-MATERIALS)", LIME),
                (80, 550, rt_list[gidx], "RAY TRACING (SHADOWS + REFL)", CYAN),
                (980, 550, pt_list[gidx], "PATH TRACING (GI + SVGF)", MAGENTA),
            ]
            for x, y, im, lbl, col in coords:
                canvas.paste(im.resize((pw, ph), Image.LANCZOS).convert("RGBA"), (x, y))
                draw.rectangle([x - 2, y - 2, x + pw + 2, y + ph + 2], outline=col + (255,), width=2)
                draw_badge(draw, x + 14, y + ph - 58, lbl, col + (255,), font=F_SM)
        else:
            # Real Metal GPU Custom HD PBR Texture Pack Split-Screen Showcase
            vw, vh = 1408, 896
            vx, vy = (W - vw) // 2, 74
            canvas.paste(assets["demo_split"].resize((vw, vh), Image.LANCZOS).convert("RGBA"), (vx, vy))
            draw = ImageDraw.Draw(canvas)
            draw.rectangle([vx - 3, vy - 3, vx + vw + 3, vy + vh + 3], outline=AMBER + (255,), width=3)
            draw_badge(draw, vx + 22, vy + 22, "ORIGINAL VDP1 POLYGON (32x32)", MUTED + (255,), font=F_SM)
            r_txt = "CUSTOM HD PBR PACK (128x128 + EMISSIVE + RT)"
            r_w = int(draw.textlength(r_txt, font=F_SM)) + 40
            draw_badge(draw, vx + vw - r_w - 22, vy + 22, r_txt, AMBER + (255,), font=F_SM)
            draw_badge(draw, 48, H - 78, "PER-SPRITE HASHING: textures/<hash>.png + _normal + _roughness + _metallic + _emissive", LIME + (255,), font=F_SM)

    # ---- ACT 4 (16.0 - 20.0s): New In-App VIDEO Menu Showcase ----
    elif t < 20.0:
        menu = assets["menu"].resize((1600, 900), Image.LANCZOS).convert("RGBA")
        mx, my = (W - 1600) // 2, 54
        canvas.paste(menu, (mx, my))
        draw = ImageDraw.Draw(canvas)
        draw.rectangle([mx - 3, my - 3, mx + 1603, my + 903], outline=NEON_PURPLE + (255,), width=3)
        draw_badge(draw, 48, H - 78, "NEW IN-APP VIDEO MENU  •  F8: TOGGLE ORIGINAL/NEXT-GEN  •  F9: CYCLE RENDER MODE", CYAN + (255,), font=F_SM)

    # ---- ACT 5 (20.0 - 24.0s): Finale & Outro ----
    else:
        local = t - 20.0
        bg_pt = pt_list[gidx].resize((W, H), Image.LANCZOS).convert("RGBA")
        arr = np.asarray(bg_pt, dtype=np.float32)
        arr[:, :, :3] *= 0.34
        canvas.paste(Image.fromarray(arr.astype(np.uint8), "RGBA"), (0, 0))
        draw = ImageDraw.Draw(canvas)

        draw.rectangle([220, 320, W - 220, 324], fill=CYAN + (255,))
        draw.rectangle([220, 700, W - 220, 704], fill=MAGENTA + (255,))

        t1 = "PLAY THUNDER FORCE V IN NEXT-GEN"
        t2 = "ORIGINAL 1997  •  HD PBR  •  RAY TRACING  •  PATH TRACING"
        t3 = "github.com/DanimanX/ProjectGauntlet"
        for text, y, fnt, col in [(t1, 380, F_LG, WHITE), (t2, 485, F_MD, CYAN), (t3, 585, F_MD, AMBER)]:
            tw = draw.textlength(text, font=fnt)
            draw.text(((W - tw) / 2, y), text, font=fnt, fill=col + (255,))

        if local > 2.5:
            fade = max(0.0, 1.0 - (local - 2.5) / 1.5)
            arr2 = np.asarray(canvas, dtype=np.float32)
            arr2[:, :, :3] *= fade
            canvas = Image.fromarray(arr2.astype(np.uint8), "RGBA")
            draw = ImageDraw.Draw(canvas)

    # Bottom-right reactive Cyberpunk audio spectrum visualizer
    bx0, by0 = W - 280, H - 24
    for i, val in enumerate(bars):
        bh = int(6 + val * 44)
        col = CYAN if i % 2 == 0 else MAGENTA
        draw.rectangle([bx0 + i * 10, by0 - bh, bx0 + i * 10 + 7, by0], fill=col + (220,))

    return add_scanlines(canvas.convert("RGB"), 0.08)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--scratch", required=True)
    ap.add_argument("--demo-out", required=True)
    ap.add_argument("--assets-dir", default="assets")
    ap.add_argument("--preview", action="store_true", help="Only export 5 keyframe PNGs for visual QA")
    ap.add_argument("--readme-only", action="store_true", help="Only generate README images & GIF")
    args = ap.parse_args()

    scratch = Path(args.scratch)
    demo_out = Path(args.demo_out)
    assets_dir = Path(args.assets_dir)

    generate_readme_assets(scratch, demo_out, assets_dir)
    if args.readme_only:
        return

    wav_path = scratch / "reframe_trailer.wav"
    pcm = synthesize_soundtrack(wav_path, DURATION)
    print(f"Synthesized {DURATION:.1f}s stereo soundtrack -> {wav_path}")

    # Preload gameplay frame sequences into memory for fast 1080p rendering
    assets = {
        "orig": [Image.open(p).convert("RGB") for p in sorted((scratch / "orig").glob("f_*.png"))],
        "pbr": [Image.open(p).convert("RGB") for p in sorted((scratch / "pbr").glob("f_*.png"))],
        "rt": [Image.open(p).convert("RGB") for p in sorted((scratch / "rt").glob("f_*.png"))],
        "pt": [Image.open(p).convert("RGB") for p in sorted((scratch / "pt").glob("f_*.png"))],
        "hero_pt": Image.open(scratch / "hero_pt/hero.png").convert("RGB"),
        "demo_split": Image.open(demo_out / "demo_split_compare.png").convert("RGB"),
        "menu": Image.open(scratch / "menu_video.bmp").convert("RGB"),
    }

    total_frames = int(DURATION * FPS)
    if args.preview:
        prev_dir = scratch / "preview_frames"
        prev_dir.mkdir(parents=True, exist_ok=True)
        for sec in [1.5, 6.2, 12.0, 14.8, 17.5, 21.5]:
            fi = int(sec * FPS)
            img = render_trailer_frame(fi, total_frames, assets, pcm)
            out_p = prev_dir / f"preview_{sec:04.1f}s.png"
            img.save(out_p)
            print("Saved preview:", out_p)
        return

    mp4_path = assets_dir / "reframe_trailer.mp4"
    cmd = [
        "ffmpeg", "-y",
        "-f", "rawvideo", "-vcodec", "rawvideo",
        "-s", f"{W}x{H}", "-pix_fmt", "rgb24", "-r", str(FPS), "-i", "-",
        "-i", str(wav_path),
        "-c:v", "libx264", "-pix_fmt", "yuv420p", "-preset", "medium", "-crf", "18",
        "-c:a", "aac", "-b:a", "256k", "-shortest",
        str(mp4_path),
    ]
    proc = subprocess.Popen(cmd, stdin=subprocess.PIPE)
    for fi in range(total_frames):
        frame = render_trailer_frame(fi, total_frames, assets, pcm)
        proc.stdin.write(frame.tobytes())
        if (fi + 1) % 120 == 0 or fi + 1 == total_frames:
            print(f"Encoded {fi + 1}/{total_frames} frames...", flush=True)
    proc.stdin.close()
    rc = proc.wait()
    if rc != 0:
        raise RuntimeError(f"ffmpeg exited with {rc}")
    print("Wrote trailer:", mp4_path)


if __name__ == "__main__":
    main()
