#!/usr/bin/env python3
"""Generate README showcase assets and a cinematic 1080p @ 30fps Before/After Re:Frame trailer
for ProjectGauntlet (Thunder Force V — HD PBR Texture Packs, Ray Tracing & Path Tracing).

Supports `--audio /path/to/original_tf5_track.flac|mp3|wav` to mux the original Thunder Force V
CD-DA soundtrack directly into the trailer; otherwise synthesizes a rich cinematic
Hyakutaro Tsukumo-inspired progressive rock / orchestral metal arrangement.
"""
import argparse
import math
import os
import subprocess
import wave
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

CYAN = (0, 245, 255)
MAGENTA = (255, 16, 128)
NEON_PURPLE = (168, 70, 255)
AMBER = (255, 174, 36)
LIME = (50, 255, 110)
DARK_BG = (5, 2, 11)
PANEL_BG = (10, 6, 20)
WHITE = (242, 248, 255)
MUTED = (165, 180, 205)

W, H, FPS = 1920, 1080, 30
DURATION = 24.0
BPM = 136.0


def load_font(size: int, bold: bool = False):
    candidates = [
        "/System/Library/Fonts/Supplemental/Menlo.ttc",
        "/System/Library/Fonts/Menlo.ttc",
        "/System/Library/Fonts/SFNSMono.ttf",
        "/System/Library/Fonts/Helvetica.ttc",
    ]
    for p in candidates:
        if os.path.exists(p):
            try:
                return ImageFont.truetype(p, size)
            except Exception:
                pass
    return ImageFont.load_default()


F_XL = load_font(78, True)
F_LG = load_font(44, True)
F_MD = load_font(28, True)
F_SM = load_font(22, False)
F_XS = load_font(18, False)


def one_pole_lp(x: np.ndarray, cutoff_hz: float, sr: int) -> np.ndarray:
    """Fast vectorized-friendly smooth lowpass via FFT brickwall/butterworth curve."""
    spec = np.fft.rfft(x)
    freqs = np.fft.rfftfreq(len(x), d=1.0 / sr)
    gain = 1.0 / np.sqrt(1.0 + (freqs / max(cutoff_hz, 20.0)) ** 4)
    return np.fft.irfft(spec * gain, n=len(x))


def synthesize_cinematic_rock(wav_path: Path, duration: float = DURATION, sr: int = 44100):
    """Synthesize a rich, warm cinematic progressive-rock / orchestral-metal shmup track
    (distorted power-chord guitars, wide stereo strings, rock drums, vibrato guitar lead)."""
    n = int(duration * sr)
    t = np.arange(n, dtype=np.float64) / sr
    beat_dur = 60.0 / BPM
    eighth = beat_dur * 0.5
    bar_dur = beat_dur * 4.0

    # Dramatic Thunder Force V-style minor heroic progression: Em -> C -> D -> Bm -> Em -> C -> G -> B7
    prog_hz = [82.41, 65.41, 73.42, 61.74, 82.41, 65.41, 98.00, 61.74]
    bar_idx = ((t / bar_dur).astype(np.int64)) % len(prog_hz)
    root = np.array([prog_hz[b] for b in bar_idx])

    # 1. Lush wide stereo orchestral strings pad (root + 5th + octave + minor 3rd/major 3rd)
    is_major = np.isin(bar_idx, [1, 2, 5, 6, 7])
    third_ratio = np.where(is_major, 2.0 ** (4.0 / 12.0), 2.0 ** (3.0 / 12.0))
    pad_l = np.zeros(n)
    pad_r = np.zeros(n)
    for ratio, det, amp in [(2.0, 1.003, 0.24), (3.0, 0.997, 0.18), (4.0, 1.004, 0.15)]:
        ph_l = np.cumsum(root * ratio * det / sr) * 2.0 * np.pi
        ph_r = np.cumsum(root * ratio / det / sr) * 2.0 * np.pi
        pad_l += (np.sin(ph_l) + 0.35 * np.sin(2 * ph_l)) * amp
        pad_r += (np.sin(ph_r) + 0.35 * np.sin(2 * ph_r)) * amp
    ph_3 = np.cumsum(root * 2.0 * third_ratio / sr) * 2.0 * np.pi
    pad_l += np.sin(ph_3 * 1.002) * 0.14
    pad_r += np.sin(ph_3 * 0.998) * 0.14
    pad_l = one_pole_lp(pad_l, 1600.0, sr) * 0.35
    pad_r = one_pole_lp(pad_r, 1600.0, sr) * 0.35

    # 2. Palm-muted & open distorted rhythm guitar power chords (Root + 5th + Oct through tube saturation)
    e_idx = (t / eighth).astype(np.int64)
    e_ph = (t % eighth) / eighth
    palm = np.where((e_idx % 8) == 0, np.exp(-e_ph * 2.2), np.exp(-e_ph * 6.5))
    g_ph1 = np.cumsum(root * 2.0 / sr) % 1.0
    g_ph5 = np.cumsum(root * 3.0 / sr) % 1.0
    g_raw = (2.0 * g_ph1 - 1.0) * 0.55 + (2.0 * g_ph5 - 1.0) * 0.45
    g_dist = np.tanh(g_raw * 4.5) * palm
    g_cab = one_pole_lp(g_dist, 2600.0, sr) * np.clip((t - 2.6) / 0.5, 0.0, 1.0)
    # Double-tracked L/R delay (14ms Haas stereo width)
    shift = int(0.014 * sr)
    gtr_l = g_cab * 0.28
    gtr_r = np.roll(g_cab, shift) * 0.28

    # 3. Deep picked rock bass guitar
    b_ph = np.cumsum(root / sr) * 2.0 * np.pi
    bass = np.tanh((np.sin(b_ph) * 0.8 + np.sin(2.0 * b_ph) * 0.35) * 1.6) * np.exp(-e_ph * 3.5) * 0.30
    bass = one_pole_lp(bass, 420.0, sr)

    # 4. Soaring heroic electric guitar lead melody with expressive vibrato
    melody = [12, 14, 15, 19, 17, 15, 14, 12, 14, 15, 19, 22, 24, 22, 19, 15]
    q_idx = (t / beat_dur).astype(np.int64)
    q_ph = (t % beat_dur) / beat_dur
    m_semi = np.array([melody[i % len(melody)] for i in q_idx])
    vib = 1.0 + 0.006 * np.sin(2.0 * np.pi * 5.8 * t) * np.clip(q_ph * 2.5, 0.0, 1.0)
    m_freq = 164.81 * (2.0 ** (m_semi / 12.0)) * vib
    m_ph = np.cumsum(m_freq / sr) % 1.0
    m_raw = (2.0 * m_ph - 1.0) * 0.65 + np.sin(2.0 * np.pi * m_ph) * 0.35
    m_env = (1.0 - np.exp(-q_ph * 30.0)) * np.exp(-q_ph * 1.6)
    lead = one_pole_lp(np.tanh(m_raw * 3.8) * m_env, 3400.0, sr)
    lead_gate = np.clip((t - 3.0) / 0.8, 0.0, 1.0) * np.clip((duration - 2.0 - t) / 1.5, 0.0, 1.0)
    # Stereo ping-pong echo on lead
    dly = int(beat_dur * 0.75 * sr)
    lead_l = (lead + 0.32 * np.roll(lead, dly)) * lead_gate * 0.24
    lead_r = (lead * 0.92 + 0.36 * np.roll(lead, int(dly * 1.5))) * lead_gate * 0.24

    # 5. Punchy rock drums (kick, gated reverb snare, hi-hat, crash on bar 1)
    beat_ph = (t % beat_dur) / beat_dur
    beat_num = (t / beat_dur).astype(np.int64)
    kick_f = 135.0 * np.exp(-beat_ph * 28.0) + 48.0
    kick = np.sin(2.0 * np.pi * np.cumsum(kick_f / sr)) * np.exp(-beat_ph * 12.0) * 0.52 * (t > 2.5)
    rng = np.random.default_rng(101)
    noise = rng.standard_normal(n)
    sn_noise = one_pole_lp(noise, 5500.0, sr)
    sn_mask = (beat_num % 2) == 1
    snare = (sn_noise * 0.72 + np.sin(2.0 * np.pi * 185.0 * t) * 0.38) * np.where(sn_mask, np.exp(-beat_ph * 12.0), 0.0) * 0.28 * (t > 2.8)
    bar_ph = (t % (bar_dur * 2.0)) / (bar_dur * 2.0)
    crash = one_pole_lp(noise, 8500.0, sr) * np.exp(-bar_ph * 4.5) * 0.14 * (t > 2.8)

    left = pad_l + gtr_l + bass + lead_l + kick + snare + crash
    right = pad_r + gtr_r + bass + lead_r + kick + snare + crash * 0.9

    fade_in = np.clip(t / 0.8, 0.0, 1.0)
    fade_out = np.clip((duration - t) / 1.8, 0.0, 1.0)
    stereo = np.stack([left * fade_in * fade_out, right * fade_in * fade_out], axis=1)
    stereo = np.tanh(stereo * 1.1) * 0.89
    pcm = np.clip(stereo * 32767.0, -32767, 32767).astype(np.int16)

    wav_path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(wav_path), "wb") as wf:
        wf.setnchannels(2)
        wf.setsampwidth(2)
        wf.setframerate(sr)
        wf.writeframes(pcm.tobytes())
    return pcm


def draw_badge(draw: ImageDraw.ImageDraw, x: int, y: int, text: str, color, bg=(8, 6, 18, 225), font=F_SM):
    bbox = draw.textbbox((0, 0), text, font=font)
    tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
    pad_x, pad_y = 16, 9
    rect = [x, y, x + tw + pad_x * 2, y + th + pad_y * 2]
    draw.rectangle(rect, fill=bg, outline=color, width=2)
    draw.rectangle([x, y, x + 5, y + th + pad_y * 2], fill=color)
    draw.text((x + pad_x + 4, y + pad_y - 2), text, font=font, fill=WHITE)
    return rect[2] - rect[0], rect[3] - rect[1]


def generate_readme_assets(scratch: Path, demo_out: Path, assets_dir: Path):
    assets_dir.mkdir(parents=True, exist_ok=True)

    # 1. assets/reframe_menu_video.png (1280x720)
    menu_img = Image.open(scratch / "menu_video.bmp").convert("RGB").resize((1280, 720), Image.LANCZOS)
    menu_img.save(assets_dir / "reframe_menu_video.png", optimize=True)
    print("Wrote", assets_dir / "reframe_menu_video.png")

    # 2. assets/reframe_modes_showcase.png (1600x960 2x2 comparison grid + PBR maps inset)
    orig = Image.open(scratch / "hero_orig/hero.png").convert("RGB")
    pbr = Image.open(scratch / "hero_pbr/hero.png").convert("RGB")
    rt = Image.open(scratch / "hero_rt/hero.png").convert("RGB")
    pt = Image.open(scratch / "hero_pt/hero.png").convert("RGB")
    starter = demo_out / "starter_pack"
    boss_alb = Image.open(starter / "8a3aa66e065e25d3.png").convert("RGB")
    boss_nrm = Image.open(starter / "8a3aa66e065e25d3_normal.png").convert("RGB")
    boss_emi = Image.open(starter / "8a3aa66e065e25d3_emissive.png").convert("RGB")

    cw, ch = 1600, 960
    canvas = Image.new("RGBA", (cw, ch), DARK_BG + (255,))
    draw = ImageDraw.Draw(canvas)

    draw.rectangle([0, 0, cw, 78], fill=PANEL_BG + (255,))
    draw.rectangle([0, 76, cw, 79], fill=CYAN + (255,))
    draw.text((34, 20), "PROJECT GAUNTLET // RE:FRAME NEXT-GEN GPU PIPELINE", font=F_MD, fill=CYAN)
    hdr_r = "VULKAN SPIR-V + APPLE METAL MSL  |  F8 / F9 LIVE TOGGLE"
    hdr_rw = draw.textlength(hdr_r, font=F_XS)
    draw.text((cw - hdr_rw - 34, 26), hdr_r, font=F_XS, fill=AMBER)

    pw, ph = 756, 405
    panels = [
        (32, 102, orig, "1. ORIGINAL (1997 SATURN 1x)", MUTED),
        (812, 102, pbr, "2. HD PBR (AUTO-MATERIALS + ANAMORPHIC BLOOM)", LIME),
        (32, 530, rt, "3. RAY TRACING (OCEAN REFLECTIONS + SOFT SHADOWS)", CYAN),
        (812, 530, pt, "4. PATH TRACING (2-BOUNCE GI + SVGF DENOISE)", MAGENTA),
    ]
    for x, y, im, label, col in panels:
        rs = im.resize((pw, ph), Image.LANCZOS).convert("RGBA")
        canvas.paste(rs, (x, y))
        draw.rectangle([x - 2, y - 2, x + pw + 2, y + ph + 2], outline=col + (255,), width=2)
        draw_badge(draw, x + 12, y + ph - 50, label, col + (255,), font=F_XS)

    # Compact 3-map 256x256 PBR strip in bottom-left of panel 4
    ts = 76
    ix0, iy0 = 812 + 14, 530 + 162
    for idx_m, (m_img, m_lbl) in enumerate([(boss_alb, "ALB"), (boss_nrm, "NRM"), (boss_emi, "EMI")]):
        mx = ix0 + idx_m * (ts + 6)
        canvas.paste(m_img.resize((ts, ts), Image.LANCZOS).convert("RGBA"), (mx, iy0))
        draw.rectangle([mx - 1, iy0 - 1, mx + ts + 1, iy0 + ts + 1], outline=AMBER + (255,), width=1)
        draw.rectangle([mx, iy0 + ts - 16, mx + ts, iy0 + ts], fill=(5, 2, 11, 210))
        draw.text((mx + 20, iy0 + ts - 15), m_lbl, font=load_font(12, True), fill=AMBER)

    canvas.convert("RGB").save(assets_dir / "reframe_modes_showcase.png", optimize=True)
    print("Wrote", assets_dir / "reframe_modes_showcase.png")

    # 3. assets/reframe_before_after.gif (760x475 smooth animated laser wipe)
    orig_frames = sorted((scratch / "orig").glob("f_*.png"))
    pt_frames = sorted((scratch / "pt").glob("f_*.png"))
    gif_frames = []
    n_gif = min(len(orig_frames), len(pt_frames), 72)
    gw, gh = 760, 475
    for idx in range(n_gif):
        im_o = Image.open(orig_frames[idx]).convert("RGB").resize((gw, gh), Image.LANCZOS)
        im_p = Image.open(pt_frames[idx]).convert("RGB").resize((gw, gh), Image.LANCZOS)
        t_norm = idx / float(n_gif)
        split_x = int(gw * (0.50 - 0.38 * math.cos(2.0 * math.pi * t_norm)))
        comp = im_p.copy()
        comp.paste(im_o.crop((0, 0, split_x, gh)), (0, 0))
        d = ImageDraw.Draw(comp)
        d.rectangle([split_x - 3, 0, split_x + 3, gh], fill=(0, 140, 190))
        d.rectangle([split_x - 1, 0, split_x + 1, gh], fill=CYAN)

        d.rectangle([10, gh - 38, 224, gh - 10], fill=(10, 6, 20))
        d.rectangle([10, gh - 38, 224, gh - 10], outline=MUTED, width=1)
        d.text((18, gh - 33), "ORIGINAL (1997)", font=F_XS, fill=WHITE)

        d.rectangle([gw - 258, gh - 38, gw - 10, gh - 10], fill=(10, 6, 20))
        d.rectangle([gw - 258, gh - 38, gw - 10, gh - 10], outline=CYAN, width=1)
        d.text((gw - 248, gh - 33), "RE:FRAME PATH TRACING", font=F_XS, fill=CYAN)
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


def crop_16_9(img: Image.Image, target_w: int = W, target_h: int = H) -> Image.Image:
    """Full-bleed 16:9 widescreen crop from 4:3 gameplay (keeping upper HUD & ocean reflection)."""
    iw, ih = img.size
    # Crop vertically to 16:9 aspect (slightly biased upward to keep boss & ocean reflection)
    crop_h = int(iw * target_h / target_w)
    y0 = max(0, (ih - crop_h) // 2)
    return img.crop((0, y0, iw, y0 + crop_h)).resize((target_w, target_h), Image.LANCZOS)


def render_trailer_frame(fi: int, assets: dict) -> Image.Image:
    t = fi / float(FPS)
    orig_list = assets["orig"]
    pbr_list = assets["pbr"]
    rt_list = assets["rt"]
    pt_list = assets["pt"]
    gidx = (fi // 2) % len(orig_list)

    canvas = Image.new("RGBA", (W, H), DARK_BG + (255,))
    draw = ImageDraw.Draw(canvas)

    # ---- ACT 1 (0.0 - 3.0s): Full-bleed Path Traced Deep Purple Title Reveal ----
    if t < 3.0:
        bg = crop_16_9(pt_list[gidx]).convert("RGBA")
        arr = np.asarray(bg, dtype=np.float32)
        fade = min(1.0, t / 0.6)
        arr[:, :, :3] *= 0.42 * fade
        canvas.paste(Image.fromarray(arr.astype(np.uint8)), (0, 0))
        draw = ImageDraw.Draw(canvas)

        draw.rectangle([200, 330, W - 200, 334], fill=CYAN + (255,))
        draw.rectangle([200, 690, W - 200, 694], fill=MAGENTA + (255,))

        title = "PROJECT GAUNTLET"
        sub = "THUNDER FORCE V  //  RE:FRAME NEXT-GEN"
        tag = "HD PBR TEXTURE PACKS  •  RAY TRACING  •  PATH TRACING"
        tw = draw.textlength(title, font=F_XL)
        draw.text(((W - tw) / 2 + 4, 385 + 4), title, font=F_XL, fill=(0, 0, 0, 220))
        draw.text(((W - tw) / 2, 385), title, font=F_XL, fill=WHITE + (255,))
        sw = draw.textlength(sub, font=F_LG)
        draw.text(((W - sw) / 2, 492), sub, font=F_LG, fill=CYAN + (255,))
        gw = draw.textlength(tag, font=F_MD)
        draw.text(((W - gw) / 2, 578), tag, font=F_MD, fill=AMBER + (255,))

    # ---- ACT 2 (3.0 - 11.0s): Full-Bleed 16:9 BEFORE vs AFTER Laser Wipe ----
    elif t < 11.0:
        local = (t - 3.0) / 8.0
        im_o = crop_16_9(orig_list[gidx])
        im_p = crop_16_9(pt_list[gidx])
        split = int(W * (0.50 - 0.44 * math.cos(2.0 * math.pi * local)))
        comp = im_p.copy()
        comp.paste(im_o.crop((0, 0, split, H)), (0, 0))
        canvas.paste(comp.convert("RGBA"), (0, 0))
        draw = ImageDraw.Draw(canvas)

        # Glowing cyan laser divider
        draw.rectangle([split - 5, 0, split + 5, H], fill=(0, 140, 200, 180))
        draw.rectangle([split - 2, 0, split + 2, H], fill=CYAN + (255,))

        draw_badge(draw, 36, 36, "BEFORE // 1997 SATURN ORIGINAL", MUTED + (255,), font=F_MD)
        r_txt = "AFTER // RE:FRAME PATH TRACING"
        r_w = int(draw.textlength(r_txt, font=F_MD)) + 42
        draw_badge(draw, W - r_w - 36, 36, r_txt, CYAN + (255,), font=F_MD)

        draw_badge(draw, 36, H - 78, "REAL-TIME OCEAN REFLECTIONS  •  ANODIZED PBR HULLS  •  2-BOUNCE GI  •  ANAMORPHIC BLOOM", AMBER + (255,), font=F_SM)

    # ---- ACT 3 (11.0 - 16.5s): 4-Mode Live Grid + 256x256 HD PBR Texture Pack ----
    elif t < 16.5:
        local = t - 11.0
        if local < 3.0:
            pw, ph = 910, 490
            coords = [
                (40, 36, orig_list[gidx], "1. ORIGINAL (BIT-EXACT 1x)", MUTED),
                (970, 36, pbr_list[gidx], "2. HD PBR + ANAMORPHIC BLOOM", LIME),
                (40, 550, rt_list[gidx], "3. RAY TRACING (OCEAN REFL + SHADOWS)", CYAN),
                (970, 550, pt_list[gidx], "4. PATH TRACING (2-BOUNCE GI + SVGF)", MAGENTA),
            ]
            for x, y, im, lbl, col in coords:
                canvas.paste(im.resize((pw, ph), Image.LANCZOS).convert("RGBA"), (x, y))
                draw.rectangle([x - 2, y - 2, x + pw + 2, y + ph + 2], outline=col + (255,), width=2)
                draw_badge(draw, x + 14, y + ph - 58, lbl, col + (255,), font=F_SM)
        else:
            # 256x256 HD PBR Texture Pack Showcase (Albedo / Normal / Roughness / Emissive + Live Metal Split)
            bg = crop_16_9(assets["hero_pt"]).convert("RGBA")
            arr = np.asarray(bg, dtype=np.float32)
            arr[:, :, :3] *= 0.22
            canvas.paste(Image.fromarray(arr.astype(np.uint8)), (0, 0))
            draw = ImageDraw.Draw(canvas)

            draw_badge(draw, 48, 36, "256x256 HD PBR TEXTURE PACK REPLACEMENT (textures/<hash>.png)", AMBER + (255,), font=F_MD)

            # Left: 4 PBR maps for Deep Purple & RVR-01
            maps = [
                (assets["pbr_alb"], "ALBEDO (RGBA)"),
                (assets["pbr_nrm"], "TANGENT NORMAL"),
                (assets["pbr_met"], "METALLIC / ROUGH"),
                (assets["pbr_emi"], "EMISSIVE GLOW"),
            ]
            ms = 210
            for idx_m, (m_im, m_lbl) in enumerate(maps):
                mx = 54 + (idx_m % 2) * (ms + 24)
                my = 140 + (idx_m // 2) * (ms + 58)
                canvas.paste(m_im.resize((ms, ms), Image.LANCZOS).convert("RGBA"), (mx, my))
                draw.rectangle([mx - 2, my - 2, mx + ms + 2, my + ms + 2], outline=CYAN + (255,), width=2)
                draw.text((mx, my + ms + 10), m_lbl, font=F_XS, fill=WHITE + (255,))

            # Right: Live Apple Metal Split-Screen Render
            rw, rh = 1280, 814
            rx, ry = 580, 140
            canvas.paste(assets["demo_split"].resize((rw, rh), Image.LANCZOS).convert("RGBA"), (rx, ry))
            draw.rectangle([rx - 3, ry - 3, rx + rw + 3, ry + rh + 3], outline=AMBER + (255,), width=3)
            draw_badge(draw, rx + 20, ry + 20, "ORIGINAL 32x32 VDP1", MUTED + (255,), font=F_SM)
            r_txt = "CUSTOM HD PBR + PATH TRACING"
            r_w = int(draw.textlength(r_txt, font=F_SM)) + 40
            draw_badge(draw, rx + rw - r_w - 20, ry + 20, r_txt, AMBER + (255,), font=F_SM)

    # ---- ACT 4 (16.5 - 20.5s): New In-App VIDEO Menu ----
    elif t < 20.5:
        menu = assets["menu"].resize((1728, 972), Image.LANCZOS).convert("RGBA")
        mx, my = (W - 1728) // 2, 24
        canvas.paste(menu, (mx, my))
        draw = ImageDraw.Draw(canvas)
        draw.rectangle([mx - 2, my - 2, mx + 1730, my + 974], outline=CYAN + (255,), width=2)
        draw_badge(draw, 48, H - 74, "IN-APP VIDEO MENU  •  F8: TOGGLE ORIGINAL/NEXT-GEN  •  F9: CYCLE RENDER MODE", CYAN + (255,), font=F_SM)

    # ---- ACT 5 (20.5 - 24.0s): Full-Screen Path Traced Finale & Outro ----
    else:
        local = t - 20.5
        bg = crop_16_9(pt_list[gidx]).convert("RGBA")
        arr = np.asarray(bg, dtype=np.float32)
        arr[:, :, :3] *= 0.45
        canvas.paste(Image.fromarray(arr.astype(np.uint8)), (0, 0))
        draw = ImageDraw.Draw(canvas)

        draw.rectangle([220, 340, W - 220, 344], fill=CYAN + (255,))
        draw.rectangle([220, 690, W - 220, 694], fill=MAGENTA + (255,))
        for text, y, fnt, col in [
            ("THUNDER FORCE V // NEXT-GEN", 400, F_LG, WHITE),
            ("ORIGINAL 1997  •  HD PBR  •  RAY TRACING  •  PATH TRACING", 495, F_MD, CYAN),
            ("github.com/DanimanX/ProjectGauntlet", 590, F_MD, AMBER),
        ]:
            tw = draw.textlength(text, font=fnt)
            draw.text(((W - tw) / 2, y), text, font=fnt, fill=col + (255,))

        if local > 2.2:
            fade = max(0.0, 1.0 - (local - 2.2) / 1.3)
            arr2 = np.asarray(canvas, dtype=np.float32)
            arr2[:, :, :3] *= fade
            canvas = Image.fromarray(arr2.astype(np.uint8))

    return canvas.convert("RGB")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--scratch", required=True)
    ap.add_argument("--demo-out", required=True)
    ap.add_argument("--assets-dir", default="assets")
    ap.add_argument("--audio", default=None, help="Optional path to original Thunder Force V CD-DA track (wav/flac/ogg/mp3)")
    ap.add_argument("--preview", action="store_true")
    args = ap.parse_args()

    scratch = Path(args.scratch)
    demo_out = Path(args.demo_out)
    assets_dir = Path(args.assets_dir)

    generate_readme_assets(scratch, demo_out, assets_dir)

    audio_path = Path(args.audio) if args.audio else (scratch / "reframe_trailer.wav")
    if not args.audio:
        synthesize_cinematic_rock(audio_path, DURATION)
        print(f"Synthesized {DURATION:.1f}s cinematic progressive-rock track -> {audio_path}")
    else:
        print(f"Using user-supplied original audio -> {audio_path}")

    starter = demo_out / "starter_pack"
    assets = {
        "orig": [Image.open(p).convert("RGB") for p in sorted((scratch / "orig").glob("f_*.png"))],
        "pbr": [Image.open(p).convert("RGB") for p in sorted((scratch / "pbr").glob("f_*.png"))],
        "rt": [Image.open(p).convert("RGB") for p in sorted((scratch / "rt").glob("f_*.png"))],
        "pt": [Image.open(p).convert("RGB") for p in sorted((scratch / "pt").glob("f_*.png"))],
        "hero_pt": Image.open(scratch / "hero_pt/hero.png").convert("RGB"),
        "demo_split": Image.open(demo_out / "demo_split_compare.png").convert("RGB"),
        "menu": Image.open(scratch / "menu_video.bmp").convert("RGB"),
        "pbr_alb": Image.open(starter / "8a3aa66e065e25d3.png").convert("RGB"),
        "pbr_nrm": Image.open(starter / "8a3aa66e065e25d3_normal.png").convert("RGB"),
        "pbr_met": Image.open(starter / "8a3aa66e065e25d3_metallic.png").convert("RGB"),
        "pbr_emi": Image.open(starter / "8a3aa66e065e25d3_emissive.png").convert("RGB"),
    }

    total_frames = int(DURATION * FPS)
    if args.preview:
        prev_dir = scratch / "preview_v2"
        prev_dir.mkdir(parents=True, exist_ok=True)
        for sec in [1.2, 6.8, 12.2, 15.0, 18.0]:
            img = render_trailer_frame(int(sec * FPS), assets)
            out_p = prev_dir / f"preview_{sec:04.1f}s.png"
            img.save(out_p)
            print("Saved preview:", out_p)
        return

    mp4_path = assets_dir / "reframe_trailer.mp4"
    cmd = [
        "ffmpeg", "-y",
        "-f", "rawvideo", "-vcodec", "rawvideo",
        "-s", f"{W}x{H}", "-pix_fmt", "rgb24", "-r", str(FPS), "-i", "-",
        "-i", str(audio_path),
        "-c:v", "libx264", "-pix_fmt", "yuv420p", "-preset", "medium", "-crf", "18",
        "-c:a", "aac", "-b:a", "256k", "-shortest",
        str(mp4_path),
    ]
    proc = subprocess.Popen(cmd, stdin=subprocess.PIPE)
    for fi in range(total_frames):
        frame = render_trailer_frame(fi, assets)
        proc.stdin.write(frame.tobytes())
    proc.stdin.close()
    rc = proc.wait()
    if rc != 0:
        raise RuntimeError(f"ffmpeg exited with {rc}")
    print("Wrote trailer:", mp4_path)


if __name__ == "__main__":
    main()
