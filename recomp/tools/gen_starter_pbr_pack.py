#!/usr/bin/env python3
"""Generate a high-resolution (256x256) Re:Frame Starter HD PBR Texture Pack for
ProjectGauntlet (Thunder Force V): Albedo, Tangent Normal, Roughness, Metallic,
Emissive maps + materials.ini.

Can be used directly with `--textures DIR` on real gameplay (matching dumped hashes)
or with `fhgpu --demo-scene` to showcase custom per-primitive HD PBR replacement.
"""
import argparse
import math
from pathlib import Path
import numpy as np
from PIL import Image


def height_to_normal(h: np.ndarray, strength: float = 3.5) -> np.ndarray:
    """Sobel height-to-tangent-normal map in RGB8."""
    gy, gx = np.gradient(h)
    nx = -gx * strength
    ny = -gy * strength
    nz = np.ones_like(h)
    inv = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-8)
    rgb = np.stack([(nx * inv) * 0.5 + 0.5, (ny * inv) * 0.5 + 0.5, (nz * inv) * 0.5 + 0.5], axis=-1)
    return np.clip(rgb * 255.0, 0, 255).astype(np.uint8)


def save_pbr_set(out_dir: Path, name: str, albedo_rgba: np.ndarray, height: np.ndarray,
                 rough: np.ndarray, metal: np.ndarray, emissive_rgba: np.ndarray):
    out_dir.mkdir(parents=True, exist_ok=True)
    Image.fromarray(albedo_rgba, "RGBA").save(out_dir / f"{name}.png")
    Image.fromarray(height_to_normal(height, 4.0), "RGB").save(out_dir / f"{name}_normal.png")
    r8 = np.clip(rough * 255.0, 0, 255).astype(np.uint8)
    m8 = np.clip(metal * 255.0, 0, 255).astype(np.uint8)
    Image.fromarray(np.stack([r8, r8, r8], axis=-1), "RGB").save(out_dir / f"{name}_roughness.png")
    Image.fromarray(np.stack([m8, m8, m8], axis=-1), "RGB").save(out_dir / f"{name}_metallic.png")
    Image.fromarray(emissive_rgba, "RGBA").save(out_dir / f"{name}_emissive.png")


def gen_deep_purple_armor(size: int = 256):
    """256x256 Anodized Titanium Deep Purple boss armor with beveled plates, vents & glowing core."""
    y, x = np.mgrid[0:size, 0:size].astype(np.float32)
    u, v = x / size, y / size
    rng = np.random.default_rng(7)
    # Brushed metal grain
    grain = rng.normal(0.0, 0.025, (size, size))
    grain = (np.roll(grain, 1, axis=1) + grain + np.roll(grain, -1, axis=1)) / 3.0

    # Aerospace armor plate grid + diagonal tech ribs
    gx, gy = (x % 64) / 64.0, (y % 64) / 64.0
    seam = ((gx < 0.045) | (gx > 0.955) | (gy < 0.045) | (gy > 0.955)).astype(np.float32)
    bevel = np.clip(np.minimum(np.minimum(gx, 1.0 - gx), np.minimum(gy, 1.0 - gy)) * 12.0, 0.0, 1.0)

    # Rivets at panel corners
    rx = np.minimum(np.abs(gx - 0.12), np.abs(gx - 0.88))
    ry = np.minimum(np.abs(gy - 0.12), np.abs(gy - 0.88))
    rivet = (np.hypot(rx, ry) < 0.035).astype(np.float32)

    # Central glowing magenta/cyan plasma reactor core
    dist = np.hypot(u - 0.5, v - 0.5)
    core = np.clip(1.0 - dist / 0.19, 0.0, 1.0)
    core_ring = ((dist > 0.18) & (dist < 0.22)).astype(np.float32)
    # Energy conduits radiating from core
    conduit = (((np.abs(u - 0.5) < 0.015) | (np.abs(v - 0.5) < 0.015)) & (dist > 0.18) & (dist < 0.44)).astype(np.float32)

    height = 0.5 + 0.35 * bevel - 0.45 * seam + 0.25 * rivet + 0.20 * core_ring + grain * 1.5
    rough = np.clip(0.22 + 0.35 * seam - 0.08 * rivet + grain * 0.8, 0.08, 0.85)
    metal = np.clip(0.88 - 0.50 * seam - 0.85 * (core > 0.1) - 0.80 * conduit, 0.0, 0.96)

    # Anodized deep violet-titanium base color
    r = 0.48 + 0.14 * bevel - 0.35 * seam + 0.18 * rivet + grain
    g = 0.24 + 0.08 * bevel - 0.18 * seam + 0.14 * rivet + grain
    b = 0.66 + 0.18 * bevel - 0.42 * seam + 0.16 * rivet + grain

    # Add chrome ring around core
    r = np.where(core_ring > 0.5, 0.78, r)
    g = np.where(core_ring > 0.5, 0.82, g)
    b = np.where(core_ring > 0.5, 0.92, b)

    # Emissive cyan/magenta core & conduits
    er = np.zeros_like(r)
    eg = np.zeros_like(g)
    eb = np.zeros_like(b)
    ea = np.zeros_like(r)

    em_mask = core > 0.02
    r = np.where(em_mask, 0.35 + 0.65 * core, r)
    g = np.where(em_mask, 0.85 * core + 0.15, g)
    b = np.where(em_mask, 1.0, b)
    er = np.where(em_mask, 0.95 * core + 0.35, er)
    eg = np.where(em_mask, 0.45 * core + 0.10, eg)
    eb = np.where(em_mask, 1.0, eb)
    ea = np.where(em_mask, np.clip(core * 1.4, 0.0, 1.0), ea)

    c_mask = conduit > 0.5
    r = np.where(c_mask, 0.0, r)
    g = np.where(c_mask, 0.96, g)
    b = np.where(c_mask, 1.0, b)
    er = np.where(c_mask, 0.0, er)
    eg = np.where(c_mask, 0.96, eg)
    eb = np.where(c_mask, 1.0, eb)
    ea = np.where(c_mask, 1.0, ea)

    albedo = np.stack([r, g, b, np.ones_like(r)], axis=-1)
    emis = np.stack([er, eg, eb, ea], axis=-1)
    return (np.clip(albedo * 255.0, 0, 255).astype(np.uint8),
            height, rough, metal,
            np.clip(emis * 255.0, 0, 255).astype(np.uint8))


def gen_rvr01_hull(size: int = 256):
    """256x256 RVR-01 Gauntlet brushed titanium & cobalt hull with cyan canopy & thruster."""
    y, x = np.mgrid[0:size, 0:size].astype(np.float32)
    u, v = x / size, y / size
    dy = np.abs(v - 0.5) * 2.0
    alpha = ((dy < (1.0 - u * 0.72)) & (u > 0.04)).astype(np.float32)

    panel = (((x % 32) < 2) | ((y % 32) < 2)).astype(np.float32)
    canopy = ((u > 0.42) & (u < 0.68) & (dy < 0.28)).astype(np.float32)
    thruster = ((u < 0.16) & (dy < 0.36)).astype(np.float32)

    r = 0.55 - 0.25 * panel + 0.18 * (1.0 - dy)
    g = 0.66 - 0.28 * panel + 0.18 * (1.0 - dy)
    b = 0.88 - 0.22 * panel + 0.10 * (1.0 - dy)

    r = np.where(canopy > 0.5, 0.05, r)
    g = np.where(canopy > 0.5, 0.88, g)
    b = np.where(canopy > 0.5, 1.00, b)

    r = np.where(thruster > 0.5, 1.0, r)
    g = np.where(thruster > 0.5, 0.75, g)
    b = np.where(thruster > 0.5, 0.25, b)

    height = (0.6 - 0.35 * panel + 0.25 * canopy) * alpha
    rough = np.where(canopy > 0.5, 0.06, np.clip(0.20 + 0.30 * panel, 0.1, 0.8))
    metal = np.where(canopy > 0.5, 0.15, np.where(thruster > 0.5, 0.0, 0.88))

    er = np.where(thruster > 0.5, 1.0, np.where(canopy > 0.5, 0.0, 0.0))
    eg = np.where(thruster > 0.5, 0.78, np.where(canopy > 0.5, 0.90, 0.0))
    eb = np.where(thruster > 0.5, 0.35, np.where(canopy > 0.5, 1.0, 0.0))
    ea = np.maximum(thruster, canopy * 0.7) * alpha

    albedo = np.stack([r, g, b, alpha], axis=-1)
    emis = np.stack([er, eg, eb, ea], axis=-1)
    return (np.clip(albedo * 255.0, 0, 255).astype(np.uint8),
            height, rough, metal,
            np.clip(emis * 255.0, 0, 255).astype(np.uint8))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="recomp/assets/textures_starter")
    ap.add_argument("--boss-hash", default="8a3aa66e065e25d3")
    ap.add_argument("--ship-hash", default="7530459cc54e14a3")
    args = ap.parse_args()
    out = Path(args.out)

    save_pbr_set(out, args.boss_hash, *gen_deep_purple_armor(256))
    save_pbr_set(out, args.ship_hash, *gen_rvr01_hull(256))

    with open(out / "materials.ini", "w") as f:
        f.write(
            f"# ProjectGauntlet Re:Frame Starter HD PBR Material Pack\n"
            f"[{args.boss_hash}]\n"
            f"surface=hull\nmetallic=0.90\nroughness=0.18\nemissive_strength=3.8\n\n"
            f"[{args.ship_hash}]\n"
            f"surface=hull\nmetallic=0.88\nroughness=0.20\nemissive_strength=2.8\n"
        )
    print(f"Generated 256x256 HD PBR Starter Pack -> {out}")


if __name__ == "__main__":
    main()
