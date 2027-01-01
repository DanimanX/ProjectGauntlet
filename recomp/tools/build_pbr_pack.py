#!/usr/bin/env python3
"""ProjectGauntlet Re:Frame — Multi-Tier HD PBR Texture Pack Builder (1080p / 2K / 4K).

Reads original Sega Saturn VDP1 textures exported by `--dump-textures DIR` (RGBA PNGs +
manifest.csv) and synthesizes genuine high-resolution PBR texture sets:
  - <hash>.png            (HD Albedo RGBA8, edge-preserved & anti-aliased)
  - <hash>_normal.png     (Tangent-space Normal RGB8 from macro-bevels + brushed grain)
  - <hash>_roughness.png  (Per-pixel Roughness map)
  - <hash>_metallic.png   (Per-pixel Metallic map)
  - <hash>_emissive.png   (Selective HDR Emissive mask for engines, lasers, explosions)
  - materials.ini         (Per-hash PBR surface manifest)

Tiers:
  - 1080p: 4x upscale (max 256px/sprite) -> textures/1080p/
  - 2k:    6x upscale (max 384px/sprite) -> textures/2k/
  - 4k:    8x upscale (max 512px/sprite) -> textures/4k/
"""
import argparse
import csv
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter


TIER_CFG = {
    "1080p": (4, 256),
    "2k":    (6, 384),
    "4k":    (8, 512),
}


def sobel_normal(height: np.ndarray, strength: float = 2.6) -> np.ndarray:
    gy, gx = np.gradient(height)
    nx = -gx * strength
    ny = -gy * strength
    nz = np.ones_like(height)
    inv = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-8)
    rgb = np.stack([(nx * inv) * 0.5 + 0.5, (ny * inv) * 0.5 + 0.5, (nz * inv) * 0.5 + 0.5], axis=-1)
    return np.clip(rgb * 255.0, 0, 255).astype(np.uint8)


def classify_sprite(arr: np.ndarray, w: int, h: int, csv_surface: str) -> str:
    """Accurate classification of dumped Thunder Force V Saturn VDP1 sprites."""
    alpha = arr[:, :, 3] > 128
    n_op = int(np.count_nonzero(alpha))
    if n_op == 0:
        return "default"

    rgb = arr[:, :, :3][alpha].astype(np.float32) / 255.0
    r, g, b = rgb[:, 0], rgb[:, 1], rgb[:, 2]
    lum = 0.2126 * r + 0.7152 * g + 0.0722 * b
    mx = np.maximum(np.maximum(r, g), b)
    mn = np.minimum(np.minimum(r, g), b)
    sat = np.where(mx > 1e-4, (mx - mn) / mx, 0.0)

    avg_lum = float(np.mean(lum))
    avg_sat = float(np.mean(sat))
    fiery = float(np.mean((r > 0.72) & (g > 0.30) & (b < 0.42)))
    white_hot = float(np.mean((r > 0.88) & (g > 0.84) & (b > 0.65)))
    neon_energy = float(np.mean(((b > 0.75) & (g > 0.55) & (r < 0.55)) |
                                ((g > 0.75) & (r < 0.35) & (b < 0.35)) |
                                ((r > 0.60) & (b > 0.82) & (g < 0.45))))
    spray_water = float(np.mean((b > r * 1.15) & (lum > 0.45)))

    # Pure white/red typography, Continue/DANGER banners, score digits
    if (w >= 48 and h <= 20) or (avg_lum > 0.78 and avg_sat < 0.12 and n_op < w * h * 0.65):
        return "ui"
    if (fiery > 0.25 and avg_lum > 0.35) or (fiery > 0.15 and white_hot > 0.22):
        return "explosion"
    if neon_energy > 0.28 and avg_lum > 0.32:
        return "energy"
    if spray_water > 0.55 and avg_lum > 0.58:
        return "water"
    if csv_surface == "hull" or avg_sat < 0.45:
        return "hull"
    return "hull"


def process_sprite(src_path: Path, out_dir: Path, hash_hex: str, csv_surface: str,
                   scale: int, max_dim: int) -> dict:
    im = Image.open(src_path).convert("RGBA")
    sw, sh = im.size
    if sw < 2 or sh < 2:
        return {}

    arr0 = np.asarray(im)
    surf = classify_sprite(arr0, sw, sh, csv_surface)

    dw = min(max_dim, max(sw * scale, sw))
    dh = min(max_dim, max(sh * scale, sh))
    # Preserve aspect ratio if capped by max_dim
    if sw * scale > max_dim or sh * scale > max_dim:
        s = min(max_dim / float(sw), max_dim / float(sh))
        dw = max(2, int(round(sw * s)))
        dh = max(2, int(round(sh * s)))

    # Upscale RGB & Alpha separately (prevents dark halo fringes around sprite cutouts!)
    rgb0 = im.convert("RGB")
    a0 = im.getchannel("A")
    # Pre-multiply-safe dilation of RGB into transparent borders before Lanczos
    rgb_arr = np.asarray(rgb0, dtype=np.float32)
    a_mask = (np.asarray(a0) > 128)
    if np.any(a_mask) and not np.all(a_mask):
        # 2-pass neighbor fill into transparent fringe to eliminate black outline bleed
        filled = rgb_arr.copy()
        valid = a_mask.copy()
        for _ in range(2):
            acc = np.zeros_like(filled)
            cnt = np.zeros(valid.shape, dtype=np.float32)
            for dy, dx in [(-1, 0), (1, 0), (0, -1), (0, 1)]:
                nv = np.roll(np.roll(valid, dy, axis=0), dx, axis=1)
                nr = np.roll(np.roll(filled, dy, axis=0), dx, axis=1)
                acc += nr * nv[:, :, None]
                cnt += nv.astype(np.float32)
            fill_here = (~valid) & (cnt > 0)
            filled[fill_here] = acc[fill_here] / cnt[fill_here, None]
            valid |= fill_here
        rgb0 = Image.fromarray(np.clip(filled, 0, 255).astype(np.uint8))

    up_rgb = rgb0.resize((dw, dh), Image.LANCZOS)
    if surf != "explosion":
        up_rgb = up_rgb.filter(ImageFilter.UnsharpMask(radius=1.2, percent=135, threshold=2))
    up_a = a0.resize((dw, dh), Image.BICUBIC)
    a_f = np.asarray(up_a, dtype=np.float32) / 255.0
    if surf == "explosion":
        a_f = np.clip((a_f - 0.12) / 0.88, 0.0, 1.0)
    else:
        # Clean anti-aliased silhouette edge
        a_f = np.clip((a_f - 0.35) * 3.2, 0.0, 1.0)

    rgb_f = np.asarray(up_rgb, dtype=np.float32) / 255.0
    lum = 0.2126 * rgb_f[:, :, 0] + 0.7152 * rgb_f[:, :, 1] + 0.0722 * rgb_f[:, :, 2]

    # Build PBR material layers per surface class
    yy, xx = np.mgrid[0:dh, 0:dw].astype(np.float32)
    rng = np.random.default_rng(int(hash_hex[:8], 16))

    if surf == "ui":
        # Ultra-crisp UI: no metallic/normal distortion, zero emissive washout
        albedo = np.concatenate([rgb_f, a_f[:, :, None]], axis=-1)
        Image.fromarray(np.clip(albedo * 255.0, 0, 255).astype(np.uint8)).save(out_dir / f"{hash_hex}.png")
        return {"surface": "ui", "metallic": 0.0, "roughness": 0.85, "emissive": 0.0}

    elif surf == "explosion":
        # Smooth incandescent fireball with HDR glowing center
        hot = np.clip((lum - 0.25) / 0.75, 0.0, 1.0)
        # Boost warm core richness
        r = np.clip(rgb_f[:, :, 0] * 1.12, 0.0, 1.0)
        g = np.clip(rgb_f[:, :, 1] * (0.95 + 0.15 * hot), 0.0, 1.0)
        b = np.clip(rgb_f[:, :, 2] * (0.85 + 0.20 * hot), 0.0, 1.0)
        albedo = np.stack([r, g, b, a_f], axis=-1)
        emis = np.stack([r * hot, g * hot * 0.92, b * hot * 0.75, hot * a_f], axis=-1)
        Image.fromarray(np.clip(albedo * 255.0, 0, 255).astype(np.uint8)).save(out_dir / f"{hash_hex}.png")
        Image.fromarray(np.clip(emis * 255.0, 0, 255).astype(np.uint8)).save(out_dir / f"{hash_hex}_emissive.png")
        return {"surface": "explosion", "metallic": 0.0, "roughness": 0.55, "emissive": 2.4}

    elif surf == "energy":
        hot = np.clip((lum - 0.18) / 0.82, 0.0, 1.0)
        albedo = np.concatenate([rgb_f, a_f[:, :, None]], axis=-1)
        emis = np.concatenate([rgb_f * hot[:, :, None], (hot * a_f)[:, :, None]], axis=-1)
        Image.fromarray(np.clip(albedo * 255.0, 0, 255).astype(np.uint8)).save(out_dir / f"{hash_hex}.png")
        Image.fromarray(np.clip(emis * 255.0, 0, 255).astype(np.uint8)).save(out_dir / f"{hash_hex}_emissive.png")
        return {"surface": "energy", "metallic": 0.05, "roughness": 0.18, "emissive": 2.2}

    elif surf == "water":
        # Crisp water spray / glacial ice: glossy specular, NO overblown bloom
        albedo = np.concatenate([rgb_f, a_f[:, :, None]], axis=-1)
        nrm = sobel_normal(lum, 2.2)
        Image.fromarray(np.clip(albedo * 255.0, 0, 255).astype(np.uint8)).save(out_dir / f"{hash_hex}.png")
        Image.fromarray(nrm).save(out_dir / f"{hash_hex}_normal.png")
        return {"surface": "water", "metallic": 0.15, "roughness": 0.16, "emissive": 0.0}

    else:
        # Aerospace metallic hull / boss / enemy / submerged steel structure!
        # Subtle brushed titanium grain along X + micro panel contrast
        grain = rng.normal(0.0, 0.018, (dh, dw)).astype(np.float32)
        grain = (np.roll(grain, 1, axis=1) + grain + np.roll(grain, -1, axis=1)) / 3.0

        # Extract structural edge crevices from luminance gradient
        gy, gx = np.gradient(lum)
        edge = np.clip(np.hypot(gx, gy) * 3.8, 0.0, 1.0)
        crevice = np.clip(1.0 - lum * 2.2, 0.0, 1.0)

        # Crisp enhanced albedo with subtle brushed sheen
        alb_rgb = np.clip(rgb_f * (1.0 + grain * 1.4 - edge * 0.08)[:, :, None], 0.0, 1.0)
        albedo = np.concatenate([alb_rgb, a_f[:, :, None]], axis=-1)

        # Tangent-space normal map combining macro-shading relief + brushed grain
        height = lum * 0.85 + grain * 0.9 - edge * 0.15
        nrm = sobel_normal(height, 3.0)

        # Roughness: gleaming clearcoat on armor faces (0.18), rougher in dark panel seams (0.58)
        rough = np.clip(0.20 + 0.34 * crevice + 0.18 * edge + grain, 0.10, 0.78)
        # Metallic: strong aerospace alloy on lit hull (0.82), lower inside dark seams
        metal = np.clip(0.84 - 0.45 * crevice - 0.25 * edge, 0.20, 0.94)

        # Selective emissive: ONLY saturated neon accents (cockpit cyan/green LEDs/thrusters)
        mx = np.maximum(np.maximum(rgb_f[:, :, 0], rgb_f[:, :, 1]), rgb_f[:, :, 2])
        mn = np.minimum(np.minimum(rgb_f[:, :, 0], rgb_f[:, :, 1]), rgb_f[:, :, 2])
        sat = np.where(mx > 1e-4, (mx - mn) / mx, 0.0)
        em_mask = np.clip((lum - 0.72) * 3.5, 0.0, 1.0) * np.clip((sat - 0.35) * 3.0, 0.0, 1.0) * a_f
        emis = np.concatenate([rgb_f * em_mask[:, :, None], em_mask[:, :, None]], axis=-1)

        Image.fromarray(np.clip(albedo * 255.0, 0, 255).astype(np.uint8)).save(out_dir / f"{hash_hex}.png")
        Image.fromarray(nrm).save(out_dir / f"{hash_hex}_normal.png")
        r8 = np.clip(rough * 255.0, 0, 255).astype(np.uint8)
        m8 = np.clip(metal * 255.0, 0, 255).astype(np.uint8)
        Image.fromarray(np.stack([r8, r8, r8], axis=-1)).save(out_dir / f"{hash_hex}_roughness.png")
        Image.fromarray(np.stack([m8, m8, m8], axis=-1)).save(out_dir / f"{hash_hex}_metallic.png")
        has_em = float(np.max(em_mask)) > 0.25
        if has_em:
            Image.fromarray(np.clip(emis * 255.0, 0, 255).astype(np.uint8)).save(out_dir / f"{hash_hex}_emissive.png")
        return {"surface": "hull", "metallic": 0.78, "roughness": 0.24, "emissive": 1.6 if has_em else 0.0}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dump-dir", required=True, help="Directory created by --dump-textures")
    ap.add_argument("--out-root", required=True, help="Output root (creates 1080p/, 2k/, 4k/)")
    ap.add_argument("--tiers", default="1080p,2k,4k", help="Comma-separated tiers to build")
    args = ap.parse_args()

    dump_dir = Path(args.dump_dir)
    out_root = Path(args.out_root)
    manifest_csv = dump_dir / "manifest.csv"

    rows = {}
    if manifest_csv.exists():
        with open(manifest_csv, "r", newline="") as f:
            for r in csv.DictReader(f):
                rows[r["hash"]] = r

    pngs = sorted(dump_dir.glob("*.png"))
    pngs = [p for p in pngs if len(p.stem) == 16]
    print(f"Found {len(pngs)} unique dumped Saturn VDP1 sprites in {dump_dir}")

    for tier in [t.strip().lower() for t in args.tiers.split(",") if t.strip()]:
        if tier not in TIER_CFG:
            raise SystemExit(f"Unknown tier: {tier}")
        scale, max_dim = TIER_CFG[tier]
        out_dir = out_root / tier
        out_dir.mkdir(parents=True, exist_ok=True)
        counts = {}
        with open(out_dir / "materials.ini", "w") as mf:
            mf.write(f"# ProjectGauntlet Re:Frame HD PBR Pack — Tier: {tier.upper()} ({scale}x, max {max_dim}px)\n")
            for p in pngs:
                h = p.stem
                csv_surf = rows.get(h, {}).get("surface", "default")
                info = process_sprite(p, out_dir, h, csv_surf, scale, max_dim)
                if not info:
                    continue
                s = info["surface"]
                counts[s] = counts.get(s, 0) + 1
                mf.write(
                    f"[{h}]\n"
                    f"surface={s}\n"
                    f"metallic={info['metallic']:.2f}\n"
                    f"roughness={info['roughness']:.2f}\n"
                    f"emissive_strength={info['emissive']:.2f}\n\n"
                )
        print(f"Built {tier.upper():5s} PBR pack -> {out_dir} ({sum(counts.values())} sprites: {counts})")


if __name__ == "__main__":
    main()
