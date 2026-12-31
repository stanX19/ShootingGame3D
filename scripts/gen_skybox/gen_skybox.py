"""Seed-driven procedural 3D-unit-sphere equirectangular skybox generator.

All nebulae, dust lanes, gradients, and galaxies are evaluated from the 3D unit direction (x, y, z)
to avoid seams at u=0/1 and polar pinching. Matches project/shaders/sunlight.fs env UV mapping:
    u = 0.5 - atan2(d.z, d.x) / (2*pi)
    v = 0.5 - asin(d.y) / pi

Usage:
    py scripts/gen_skybox/gen_skybox.py --count 10 --seed 1337 --out ../scratch/model-qc/skybox
    py scripts/gen_skybox/gen_skybox.py --seeds 42,777 --width 4096 --height 2048 --out ../scratch/model-qc/skybox
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import pathlib
import time
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, map_coordinates


# Curated high-craft sci-fi color harmony families (linear RGB prior to ACES tonemap).
# Each entry pairs a dominant warm/bright hero core against a cooler complementary galactic band
# and distinct zenith/nadir tints so 3D yaw/pitch/roll turning cues stay unmistakable.
PALETTE_FAMILIES: list[dict] = [
    {
        "name": "amber_cobalt",
        "void_mid": [0.0010, 0.0022, 0.0068],
        "pole_up": [0.0010, 0.0052, 0.0135],
        "pole_dn": [0.0004, 0.0006, 0.0022],
        "band_deep": [0.012, 0.042, 0.145],
        "band_mid": [0.016, 0.145, 0.215],
        "filament": [0.082, 0.420, 0.540],
        "hero_mid": [0.540, 0.165, 0.036],
        "hero_core": [1.000, 0.450, 0.110],
        "sec_col": [0.028, 0.090, 0.225],
        "dust_tint": [0.022, 0.010, 0.006],
        "gal_arm": [0.18, 0.44, 0.88],
        "gal_core": [0.95, 0.80, 0.60],
    },
    {
        "name": "ember_indigo",
        "void_mid": [0.0007, 0.0014, 0.0046],
        "pole_up": [0.0010, 0.0038, 0.0110],
        "pole_dn": [0.0004, 0.0004, 0.0016],
        "band_deep": [0.010, 0.034, 0.138],
        "band_mid": [0.014, 0.132, 0.205],
        "filament": [0.075, 0.370, 0.515],
        "hero_mid": [0.580, 0.140, 0.028],
        "hero_core": [1.000, 0.380, 0.082],
        "sec_col": [0.030, 0.125, 0.220],
        "dust_tint": [0.020, 0.008, 0.005],
        "gal_arm": [0.16, 0.42, 0.92],
        "gal_core": [0.85, 0.90, 1.00],
    },
    {
        "name": "crimson_cyan",
        "void_mid": [0.0010, 0.0016, 0.0052],
        "pole_up": [0.0016, 0.0035, 0.0105],
        "pole_dn": [0.0008, 0.0005, 0.0016],
        "band_deep": [0.010, 0.052, 0.120],
        "band_mid": [0.018, 0.155, 0.185],
        "filament": [0.070, 0.400, 0.460],
        "hero_mid": [0.560, 0.058, 0.095],
        "hero_core": [1.000, 0.220, 0.195],
        "sec_col": [0.025, 0.115, 0.185],
        "dust_tint": [0.024, 0.008, 0.010],
        "gal_arm": [0.18, 0.50, 0.78],
        "gal_core": [0.98, 0.80, 0.72],
    },
    {
        "name": "gold_violet",
        "void_mid": [0.0012, 0.0012, 0.0056],
        "pole_up": [0.0028, 0.0024, 0.0115],
        "pole_dn": [0.0007, 0.0005, 0.0020],
        "band_deep": [0.048, 0.022, 0.145],
        "band_mid": [0.098, 0.042, 0.215],
        "filament": [0.260, 0.130, 0.460],
        "hero_mid": [0.580, 0.300, 0.042],
        "hero_core": [1.000, 0.680, 0.210],
        "sec_col": [0.125, 0.052, 0.265],
        "dust_tint": [0.022, 0.012, 0.014],
        "gal_arm": [0.42, 0.24, 0.84],
        "gal_core": [1.00, 0.86, 0.62],
    },
    {
        "name": "magenta_teal",
        "void_mid": [0.0010, 0.0016, 0.0050],
        "pole_up": [0.0020, 0.0026, 0.0110],
        "pole_dn": [0.0004, 0.0009, 0.0024],
        "band_deep": [0.008, 0.055, 0.105],
        "band_mid": [0.016, 0.165, 0.185],
        "filament": [0.075, 0.440, 0.430],
        "hero_mid": [0.480, 0.068, 0.285],
        "hero_core": [0.960, 0.250, 0.560],
        "sec_col": [0.120, 0.036, 0.175],
        "dust_tint": [0.022, 0.008, 0.016],
        "gal_arm": [0.22, 0.56, 0.72],
        "gal_core": [1.00, 0.76, 0.88],
    },
    {
        "name": "coral_sapphire",
        "void_mid": [0.0009, 0.0018, 0.0062],
        "pole_up": [0.0014, 0.0040, 0.0130],
        "pole_dn": [0.0006, 0.0005, 0.0018],
        "band_deep": [0.014, 0.036, 0.155],
        "band_mid": [0.024, 0.088, 0.225],
        "filament": [0.105, 0.250, 0.520],
        "hero_mid": [0.560, 0.135, 0.075],
        "hero_core": [1.000, 0.410, 0.235],
        "sec_col": [0.068, 0.048, 0.195],
        "dust_tint": [0.022, 0.010, 0.009],
        "gal_arm": [0.24, 0.44, 0.90],
        "gal_core": [1.00, 0.80, 0.66],
    },
    {
        "name": "copper_glacial",
        "void_mid": [0.0008, 0.0020, 0.0058],
        "pole_up": [0.0012, 0.0058, 0.0125],
        "pole_dn": [0.0005, 0.0006, 0.0016],
        "band_deep": [0.018, 0.056, 0.125],
        "band_mid": [0.042, 0.155, 0.235],
        "filament": [0.165, 0.420, 0.560],
        "hero_mid": [0.490, 0.160, 0.052],
        "hero_core": [0.950, 0.455, 0.185],
        "sec_col": [0.038, 0.120, 0.205],
        "dust_tint": [0.020, 0.011, 0.007],
        "gal_arm": [0.34, 0.62, 0.92],
        "gal_core": [0.95, 0.92, 0.86],
    },
    {
        "name": "amethyst_emerald",
        "void_mid": [0.0008, 0.0018, 0.0046],
        "pole_up": [0.0020, 0.0028, 0.0105],
        "pole_dn": [0.0004, 0.0012, 0.0020],
        "band_deep": [0.008, 0.062, 0.088],
        "band_mid": [0.016, 0.165, 0.145],
        "filament": [0.078, 0.420, 0.340],
        "hero_mid": [0.310, 0.085, 0.460],
        "hero_core": [0.760, 0.340, 0.950],
        "sec_col": [0.040, 0.135, 0.145],
        "dust_tint": [0.014, 0.010, 0.020],
        "gal_arm": [0.22, 0.62, 0.58],
        "gal_core": [0.90, 0.80, 1.00],
    },
    {
        "name": "scarlet_obsidian",
        "void_mid": [0.0008, 0.0010, 0.0034],
        "pole_up": [0.0016, 0.0022, 0.0078],
        "pole_dn": [0.0006, 0.0003, 0.0010],
        "band_deep": [0.018, 0.028, 0.082],
        "band_mid": [0.046, 0.066, 0.125],
        "filament": [0.165, 0.215, 0.340],
        "hero_mid": [0.580, 0.062, 0.032],
        "hero_core": [1.000, 0.240, 0.078],
        "sec_col": [0.095, 0.024, 0.055],
        "dust_tint": [0.020, 0.007, 0.005],
        "gal_arm": [0.40, 0.48, 0.72],
        "gal_core": [1.00, 0.64, 0.46],
    },
    {
        "name": "cerulean_peach",
        "void_mid": [0.0008, 0.0018, 0.0062],
        "pole_up": [0.0014, 0.0046, 0.0140],
        "pole_dn": [0.0006, 0.0008, 0.0024],
        "band_deep": [0.012, 0.048, 0.165],
        "band_mid": [0.022, 0.140, 0.245],
        "filament": [0.110, 0.390, 0.580],
        "hero_mid": [0.520, 0.215, 0.105],
        "hero_core": [1.000, 0.580, 0.355],
        "sec_col": [0.042, 0.110, 0.245],
        "dust_tint": [0.020, 0.012, 0.010],
        "gal_arm": [0.22, 0.52, 0.94],
        "gal_core": [1.00, 0.88, 0.76],
    },
]


def normalize(v: np.ndarray) -> np.ndarray:
    n = np.linalg.norm(v, axis=-1, keepdims=True)
    return v / np.maximum(n, 1e-8)


def hash3(ix: np.ndarray, iy: np.ndarray, iz: np.ndarray, seed: int) -> np.ndarray:
    h = (
        ix.astype(np.uint32) * np.uint32(374761393)
        + iy.astype(np.uint32) * np.uint32(668265263)
        + iz.astype(np.uint32) * np.uint32(2147483647)
        + np.uint32(seed)
    )
    h = (h ^ (h >> np.uint32(13))) * np.uint32(1274126177)
    h = h ^ (h >> np.uint32(16))
    return h.astype(np.float32) * np.float32(1.0 / 4294967295.0)


def value_noise3(x: np.ndarray, y: np.ndarray, z: np.ndarray, seed: int) -> np.ndarray:
    ix = np.floor(x).astype(np.int32)
    iy = np.floor(y).astype(np.int32)
    iz = np.floor(z).astype(np.int32)
    fx = x - ix
    fy = y - iy
    fz = z - iz
    ux = fx * fx * (3.0 - 2.0 * fx)
    uy = fy * fy * (3.0 - 2.0 * fy)
    uz = fz * fz * (3.0 - 2.0 * fz)

    c000 = hash3(ix, iy, iz, seed)
    c100 = hash3(ix + 1, iy, iz, seed)
    c010 = hash3(ix, iy + 1, iz, seed)
    c110 = hash3(ix + 1, iy + 1, iz, seed)
    c001 = hash3(ix, iy, iz + 1, seed)
    c101 = hash3(ix + 1, iy, iz + 1, seed)
    c011 = hash3(ix, iy + 1, iz + 1, seed)
    c111 = hash3(ix + 1, iy + 1, iz + 1, seed)

    x00 = c000 + (c100 - c000) * ux
    x10 = c010 + (c110 - c010) * ux
    x01 = c001 + (c101 - c001) * ux
    x11 = c011 + (c111 - c011) * ux
    y0 = x00 + (x10 - x00) * uy
    y1 = x01 + (x11 - x01) * uy
    return y0 + (y1 - y0) * uz


def fbm3(
    x: np.ndarray,
    y: np.ndarray,
    z: np.ndarray,
    seed: int,
    octaves: int = 5,
    lacunarity: float = 2.07,
    gain: float = 0.5,
) -> np.ndarray:
    total = np.zeros_like(x, dtype=np.float32)
    amp = np.float32(0.5)
    freq = np.float32(1.0)
    norm = np.float32(0.0)
    for i in range(octaves):
        total += amp * value_noise3(x * freq, y * freq, z * freq, seed + i * 97)
        norm += amp
        freq *= np.float32(lacunarity)
        amp *= np.float32(gain)
    return total / norm


def ridged_fbm3(
    x: np.ndarray,
    y: np.ndarray,
    z: np.ndarray,
    seed: int,
    octaves: int = 5,
    lacunarity: float = 2.13,
    gain: float = 0.52,
) -> np.ndarray:
    total = np.zeros_like(x, dtype=np.float32)
    amp = np.float32(0.5)
    freq = np.float32(1.0)
    norm = np.float32(0.0)
    for i in range(octaves):
        n = value_noise3(x * freq, y * freq, z * freq, seed + i * 131)
        r = 1.0 - np.abs(n * 2.0 - 1.0)
        total += amp * (r * r)
        norm += amp
        freq *= np.float32(lacunarity)
        amp *= np.float32(gain)
    return total / norm


def billow_fbm3(
    x: np.ndarray,
    y: np.ndarray,
    z: np.ndarray,
    seed: int,
    octaves: int = 5,
    lacunarity: float = 2.09,
    gain: float = 0.52,
) -> np.ndarray:
    """Un-folded multi-octave FBM with per-octave domain decorrelation (fluffy clouds, zero contour veins)."""
    total = np.zeros_like(x, dtype=np.float32)
    amp = np.float32(0.55)
    freq = np.float32(1.0)
    norm = np.float32(0.0)
    for i in range(octaves):
        ox = np.float32((i * 1.73) % 7.0 - 3.5)
        oy = np.float32((i * 2.41) % 7.0 - 3.5)
        oz = np.float32((i * 3.17) % 7.0 - 3.5)
        n = value_noise3(x * freq + ox, y * freq + oy, z * freq + oz, seed + i * 157)
        total += amp * n
        norm += amp
        freq *= np.float32(lacunarity)
        amp *= np.float32(gain)
    return total / norm


def smoothstep(edge0: float, edge1: float, x: np.ndarray) -> np.ndarray:
    t = np.clip((x - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def make_basis(normal: np.ndarray | list[float], hint: np.ndarray | list[float] | None = None) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    n = normalize(np.asarray(normal, dtype=np.float32))
    h = np.asarray(hint if hint is not None else [1.0, 0.0, 0.0], dtype=np.float32)
    if abs(float(np.dot(n, normalize(h)))) > 0.9:
        h = np.array([0.0, 0.0, 1.0], dtype=np.float32)
    u = normalize(np.cross(h, n))
    v = normalize(np.cross(n, u))
    return u, v, n


def rotate_hue_rgb(rgb: list[float], angle_rad: float) -> np.ndarray:
    """Rodrigues rotation around (1,1,1)/sqrt(3) keeps luminance balanced while shifting hue."""
    c = np.asarray(rgb, dtype=np.float32)
    if abs(angle_rad) < 1e-5:
        return c
    k = np.array([1.0, 1.0, 1.0], dtype=np.float32) / np.sqrt(3.0)
    cos_a = float(np.cos(angle_rad))
    sin_a = float(np.sin(angle_rad))
    rotated = c * cos_a + np.cross(k, c) * sin_a + k * (float(np.dot(k, c)) * (1.0 - cos_a))
    return np.maximum(rotated, 0.0).astype(np.float32)


def dir_grid_chunk(w: int, h: int, y0: int, y1: int) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    u = (np.arange(w, dtype=np.float32) + 0.5) / float(w)
    v = (np.arange(y0, y1, dtype=np.float32) + 0.5) / float(h)
    lon = (0.5 - u) * np.float32(2.0 * np.pi)
    lat = (0.5 - v) * np.float32(np.pi)
    cos_lat = np.cos(lat)[:, None]
    dx = cos_lat * np.cos(lon)[None, :]
    dy = np.broadcast_to(np.sin(lat)[:, None], (y1 - y0, w)).copy()
    dz = cos_lat * np.sin(lon)[None, :]
    return dx, dy, dz


def random_unit_vec(rng: np.random.Generator) -> np.ndarray:
    z = float(rng.uniform(-1.0, 1.0))
    phi = float(rng.uniform(0.0, 2.0 * math.pi))
    r = math.sqrt(max(0.0, 1.0 - z * z))
    return np.array([r * math.cos(phi), z, r * math.sin(phi)], dtype=np.float32)


# Distinct structural skybox archetypes cycled alongside the 10 curated palettes.
ARCHETYPES: list[str] = [
    "milky_way",
    "nebula_pillars",
    "supernova_shell",
    "black_hole",
]


def build_preset(seed: int, palette_index: int | None = None, archetype: str | None = None) -> dict:
    """Deterministically build a full muted astrophotography skybox configuration from a seed."""
    rng = np.random.default_rng(seed)
    pal_idx = int(rng.integers(0, len(PALETTE_FAMILIES))) if palette_index is None else (palette_index % len(PALETTE_FAMILIES))
    pal = PALETTE_FAMILIES[pal_idx]
    chosen_archetype = archetype if archetype is not None else ARCHETYPES[int(rng.integers(0, len(ARCHETYPES)))]

    hue_hero = float(rng.uniform(-0.14, 0.14))
    hue_band = float(rng.uniform(-0.12, 0.12))

    # Sweeping galactic plane tilt between 17 and 36 deg (avoids flat pinched horizon strips).
    tilt_rad = float(np.deg2rad(rng.uniform(17.0, 36.0)))
    tilt_az = float(rng.uniform(0.0, 2.0 * math.pi))
    gal_normal = normalize(np.array([
        math.sin(tilt_rad) * math.cos(tilt_az),
        math.cos(tilt_rad),
        math.sin(tilt_rad) * math.sin(tilt_az),
    ], dtype=np.float32))
    gu, gv, _ = make_basis(gal_normal)

    # Place hero nebula core on the galactic band; place opposite void + spiral galaxy across the sphere.
    hero_az = float(rng.uniform(0.0, 2.0 * math.pi))
    hero_lat = float(rng.uniform(-0.14, 0.14))
    hero_dir = normalize(
        math.cos(hero_lat) * (math.cos(hero_az) * gu + math.sin(hero_az) * gv)
        + math.sin(hero_lat) * gal_normal
    )
    flank_az = hero_az + float(rng.uniform(1.15, 1.85)) * (1.0 if rng.random() < 0.5 else -1.0)
    flank_lat = float(rng.uniform(-0.22, 0.28))
    teal_dir = normalize(
        math.cos(flank_lat) * (math.cos(flank_az) * gu + math.sin(flank_az) * gv)
        + math.sin(flank_lat) * gal_normal
    )
    void_dir = normalize(-hero_dir + random_unit_vec(rng) * 0.22)
    sec_az = hero_az + math.pi + float(rng.uniform(0.95, 1.55)) * (-1.0 if flank_az > hero_az else 1.0)
    sec_dir = normalize(0.75 * (math.cos(sec_az) * gu + math.sin(sec_az) * gv) + 0.45 * gal_normal)

    gal_main_dir = normalize(void_dir + random_unit_vec(rng) * 0.28)
    galaxies: list[dict] = []
    # Keep 1 hero spiral galaxy (2- or 3-arm only; small & 4-arm pinwheel galaxies removed).
    arm_choices = [2.0, 2.0, 3.0]
    g_hue = hue_band + float(rng.uniform(-0.22, 0.22))
    g_scale = 0.86
    starlight_cool = np.array([0.76, 0.80, 0.88], dtype=np.float32)
    starlight_warm = np.array([0.96, 0.90, 0.82], dtype=np.float32)
    raw_arm = rotate_hue_rgb(pal["gal_arm"], g_hue)
    raw_core = rotate_hue_rgb(pal["gal_core"], hue_hero * 0.35 + float(rng.uniform(-0.12, 0.12)))
    galaxies.append({
        "dir": gal_main_dir.tolist(),
        "tilt": normalize(gal_normal + random_unit_vec(rng) * 0.95).tolist(),
        "roll": float(rng.uniform(0.0, 2.0 * math.pi)),
        "radius": float(rng.uniform(0.24, 0.36)),
        "ellip": float(rng.uniform(0.42, 0.92)),
        "n_arms": float(arm_choices[int(rng.integers(0, len(arm_choices)))]),
        "falloff": float(rng.uniform(1.8, 5.2)),
        "bulge_w": float(rng.uniform(42.0, 68.0)),
        # Desaturate strongly toward natural starlight so galaxies read as distant haze instead of neon decals.
        "arm_col": (raw_arm * 0.38 + starlight_cool * 0.62) * g_scale,
        "core_col": (raw_core * 0.32 + starlight_warm * 0.68) * g_scale,
        "twist": float(rng.uniform(4.5, 16.0)) * (1.0 if rng.random() < 0.5 else -1.0),
    })

    black_hole = None
    if chosen_archetype == "black_hole":
        # Keep the lensed black hole off the extreme poles for clean visual readability.
        bh_dir = normalize(np.array([hero_dir[0], float(np.clip(hero_dir[1], -0.45, 0.45)), hero_dir[2]], dtype=np.float32))
        hero_dir = bh_dir
        void_dir = normalize(-bh_dir + random_unit_vec(rng) * 0.22)
        galaxies[0]["dir"] = normalize(void_dir + random_unit_vec(rng) * 0.25).tolist()
        black_hole = {
            "dir": bh_dir.tolist(),
            # Compact dark glass-marble shadow (~3.7-4.8 deg diameter); Einstein ring wraps at ~2.0x r_shadow.
            "r_shadow": float(rng.uniform(0.032, 0.042)),
            "lens_d": float(rng.uniform(12.0, 15.0)),
            "lens_fade_in": 4.4,
            "lens_fade_out": 6.8,
            "photon_glint": 0.06,
        }

    supernova = None
    if chosen_archetype == "supernova_shell":
        supernova = {
            "dir": hero_dir.tolist(),
            "radius": float(rng.uniform(0.44, 0.56)),
            "shell_w": float(rng.uniform(0.055, 0.085)),
            "bias_dir": normalize(gu * float(rng.uniform(-1.0, 1.0)) + gv * float(rng.uniform(-1.0, 1.0)) + gal_normal * 0.35).tolist(),
            "col_inner": rotate_hue_rgb(pal["hero_mid"], hue_hero),
            "col_outer": rotate_hue_rgb(pal["filament"], hue_band),
            "col_core": rotate_hue_rgb(pal["hero_core"], hue_hero * 0.5),
        }

    return {
        "seed": int(seed),
        "palette": pal["name"],
        "archetype": chosen_archetype,
        "exposure": float(rng.uniform(0.88, 0.98)),
        "contrast": float(rng.uniform(1.54, 1.66)),
        "gal_normal": gal_normal.tolist(),
        # Single gentle warp prevents stirred-water / acrylic-paint advection swirls.
        "warp": float(rng.uniform(0.10, 0.16)),
        "band_warp": float(rng.uniform(0.20, 0.30)),
        "band_width_wide": float(rng.uniform(0.23, 0.29)),
        "band_width_core": float(rng.uniform(0.085, 0.115)),
        # Broader, elongated FBM dust lanes avoid pinched round blackspot holes (fixed vs B_horizon_beacon).
        "dust_width": float(rng.uniform(0.16, 0.22)),
        "dust_thresh": float(rng.uniform(0.44, 0.50)),
        "dust_strength": float(rng.uniform(2.05, 2.65)),
        "dust_rim_gain": float(rng.uniform(0.012, 0.022)),
        "zenith_glow": float(rng.uniform(0.030, 0.052)),
        "zenith_col": rotate_hue_rgb(pal["filament"], hue_band) * 0.68,
        "void_mid": np.asarray(pal["void_mid"], dtype=np.float32) * 0.60,
        "pole_up_tint": rotate_hue_rgb(pal["pole_up"], hue_band) * 0.72,
        "pole_dn_tint": np.asarray(pal["pole_dn"], dtype=np.float32) * 0.60,
        "cobalt_col": rotate_hue_rgb(pal["band_deep"], hue_band),
        "teal_col": rotate_hue_rgb(pal["band_mid"], hue_band),
        "cyan_filament": rotate_hue_rgb(pal["filament"], hue_band),
        "amber_dir": hero_dir.tolist(),
        "amber_power": float(rng.uniform(2.9, 3.8)),
        "amber_tight_power": float(rng.uniform(10.5, 13.8)),
        "amber_col": rotate_hue_rgb(pal["hero_mid"], hue_hero),
        "gold_core_col": rotate_hue_rgb(pal["hero_core"], hue_hero),
        "teal_dir": teal_dir.tolist(),
        "teal_power": float(rng.uniform(1.6, 2.3)),
        "void_dir": void_dir.tolist(),
        "void_depth": float(rng.uniform(0.48, 0.64)),
        "sec_dir": sec_dir.tolist(),
        "sec_power": float(rng.uniform(2.6, 3.8)),
        "sec_col": rotate_hue_rgb(pal["sec_col"], hue_band),
        "extra_lobes": [
            {
                "dir": normalize(
                    (void_dir if i < 2 else (sec_dir if i < 4 else teal_dir))
                    + random_unit_vec(rng) * float(rng.uniform(0.55, 0.95))
                ).tolist(),
                "power": float(rng.uniform(2.0, 3.8)),
                "col": (
                    (
                        rotate_hue_rgb(pal["hero_mid"], hue_hero + float(rng.uniform(-0.18, 0.18)))
                        * float(rng.uniform(0.28, 0.44))
                    )
                    if i in (1, 4)
                    else (
                        rotate_hue_rgb(pal["band_mid"], hue_band + float(rng.uniform(-0.45, 0.45)))
                        * float(rng.uniform(0.38, 0.62))
                    )
                ).tolist(),
            }
            for i in range(5)
        ],
        # Jittered Fibonacci-sphere filler clouds keep every camera angle organically populated
        # without dead voids or a flat wash. Colors harmonize with each palette (muted cool filler +
        # gentle warm accent patches), never mandating blue.
        "void_blue_clouds": [
            {
                "dir": normalize(
                    np.array([
                        math.cos(2.3999632 * i) * math.sqrt(max(0.0, 1.0 - (1.0 - 2.0 * (i + 0.5) / n_vc) ** 2)),
                        1.0 - 2.0 * (i + 0.5) / n_vc,
                        math.sin(2.3999632 * i) * math.sqrt(max(0.0, 1.0 - (1.0 - 2.0 * (i + 0.5) / n_vc) ** 2)),
                    ], dtype=np.float32)
                    + random_unit_vec(rng) * 0.34
                ).tolist(),
                "power": float(rng.uniform(3.0, 7.2)),
                "col": (
                    (
                        (
                            rotate_hue_rgb(pal["band_mid"], hue_band + float(rng.uniform(-0.18, 0.18))) * 0.50
                            + rotate_hue_rgb([0.24, 0.34, 0.54], float(rng.uniform(-0.18, 0.18))) * 0.50
                        )
                        if (i % 3 != 0)
                        else (
                            rotate_hue_rgb(pal["hero_mid"], hue_hero + float(rng.uniform(-0.14, 0.14))) * 0.42
                            + np.asarray(pal["sec_col"], dtype=np.float32) * 0.58
                        )
                    )
                    * float(rng.uniform(0.68, 1.05))
                ).tolist(),
            }
            for n_vc in (int(rng.integers(16, 22)),)
            for i in range(n_vc)
        ],
        "dust_tint": rotate_hue_rgb(pal["dust_tint"], hue_hero * 0.5),
        "stars_dust": int(rng.integers(92000, 114000)),
        "stars_mid": int(rng.integers(11000, 14500)),
        "stars_bright": int(rng.integers(260, 350)),
        # Two seed-picked desaturated reflection whispers (peach, dusty rose, lavender, pale gold, seafoam)
        # dissolve softly inside cool/filler clouds without blotches or rainbow mud.
        "drift_tints": [
            [
                [0.58, 0.34, 0.22],
                [0.54, 0.28, 0.38],
                [0.38, 0.28, 0.52],
                [0.56, 0.50, 0.26],
                [0.24, 0.48, 0.42],
            ][int(idx)]
            for idx in rng.choice(5, size=2, replace=False)
        ],
        # Small contrasting ionization color pockets nestled inside big clouds (purple, rose-red,
        # gold-yellow, emerald-green, cerulean) — skip hues too close to the host cloud.
        "color_pockets": _build_color_pockets(
            rng,
            [
                (hero_dir, rotate_hue_rgb(pal["hero_mid"], hue_hero)),
                (teal_dir, rotate_hue_rgb(pal["band_mid"], hue_band)),
                (sec_dir, rotate_hue_rgb(pal["sec_col"], hue_band)),
            ],
        ),
        "galaxies": galaxies,
        "black_hole": black_hole,
        "supernova": supernova,
    }


def eval_spiral_galaxy(
    dx: np.ndarray,
    dy: np.ndarray,
    dz: np.ndarray,
    center_dir: list[float],
    tilt_axis: list[float],
    radius: float,
    ellipticity: float,
    arm_color: np.ndarray,
    core_color: np.ndarray,
    twist: float,
    wisps: np.ndarray,
    fine: np.ndarray,
    micro: np.ndarray,
    n_arms: float = 2.0,
    falloff: float = 3.1,
    bulge_w: float = 28.0,
    roll: float = 0.0,
) -> np.ndarray:
    c = normalize(np.asarray(center_dir, dtype=np.float32))
    t_ax = normalize(np.asarray(tilt_axis, dtype=np.float32))
    u0 = normalize(np.cross(t_ax, c))
    v0 = normalize(np.cross(c, u0))
    cos_r, sin_r = math.cos(roll), math.sin(roll)
    u = cos_r * u0 + sin_r * v0
    v = -sin_r * u0 + cos_r * v0
    facing = dx * c[0] + dy * c[1] + dz * c[2]
    mask = facing > 0.65
    out = np.zeros(dx.shape + (3,), dtype=np.float32)
    if not np.any(mask):
        return out
    lx = (dx[mask] * u[0] + dy[mask] * u[1] + dz[mask] * u[2]) / radius
    ly = (dx[mask] * v[0] + dy[mask] * v[1] + dz[mask] * v[2]) / (radius * ellipticity)
    r = np.sqrt(lx * lx + ly * ly)
    ang = np.arctan2(ly, lx)
    w_m = wisps[mask]
    f_m = fine[mask]
    m_m = micro[mask]
    # Perturb spiral phase slightly, smooth arms near r=0 (removes pinched bowtie center), and vary tail falloff.
    phase_warp = (w_m - 0.5) * 1.15 + (f_m - 0.5) * 0.45
    arm_blend = smoothstep(0.06, 0.28, r)
    raw_wave = 0.5 + 0.5 * np.cos(n_arms * ang + r * twist + phase_warp)
    spiral_wave = 0.5 + (raw_wave - 0.5) * arm_blend
    # High internal contrast (sharp dark dust lanes + crisp core + fine star-forming knots) prevents blurry fog
    # while pale starlight colors avoid neon sticker saturation.
    arms = np.power(spiral_wave, 2.8)
    dust_lanes = np.exp(-np.power(np.clip(1.0 - spiral_wave, 0.0, 1.0) * f_m, 1.25) * 3.8)
    radial_env = np.exp(-r * r * falloff)
    knots = np.power(np.clip(f_m * 0.45 + m_m * 0.55, 0.0, 1.0), 5.2) * (0.25 + 0.75 * arms) * radial_env
    granularity = 0.45 + 1.05 * m_m
    disk = radial_env * (0.14 + 1.15 * arms) * (0.35 + 0.80 * w_m) * dust_lanes * granularity
    core = np.exp(-r * r * bulge_w) * (1.65 + 0.45 * w_m)
    halo = np.exp(-r * r * max(falloff * 0.42, 0.70)) * 0.14 * (0.65 + 0.50 * m_m)
    facing_fade = smoothstep(0.65, 0.78, facing[mask])
    out[mask] = facing_fade[:, None] * (
        (disk + knots * 3.6)[:, None] * arm_color
        + core[:, None] * core_color
        + halo[:, None] * (0.55 * arm_color + 0.45 * core_color)
    )
    return out


def eval_supernova_remnant(
    dx: np.ndarray,
    dy: np.ndarray,
    dz: np.ndarray,
    sn: dict,
    broad: np.ndarray,
    wisps: np.ndarray,
    fine: np.ndarray,
) -> np.ndarray:
    c = normalize(np.asarray(sn["dir"], dtype=np.float32))
    bias = normalize(np.asarray(sn["bias_dir"], dtype=np.float32))
    dot_c = np.clip(dx * c[0] + dy * c[1] + dz * c[2], -1.0, 1.0)
    ang = np.arccos(dot_c)
    radius = sn["radius"]
    mask = ang < radius * 1.95
    out = np.zeros(dx.shape + (3,), dtype=np.float32)
    if not np.any(mask):
        return out

    ang_w = ang[mask] + (broad[mask] - 0.5) * 0.24 + (wisps[mask] - 0.5) * 0.09
    dot_b = dx[mask] * bias[0] + dy[mask] * bias[1] + dz[mask] * bias[2]
    asym = 0.42 + 0.85 * smoothstep(-0.4, 0.65, dot_b)

    lace = np.power(np.clip(fine[mask] * 0.62 + wisps[mask] * 0.38, 0.0, 1.0), 1.9)
    outer_shell = np.exp(-((ang_w - radius) / sn["shell_w"]) ** 2) * (0.30 + 1.65 * lace) * asym
    inner_shock = np.exp(-((ang_w - radius * 0.66) / (sn["shell_w"] * 1.45)) ** 2) * (0.24 + 1.15 * wisps[mask]) * asym
    ejecta_veil = np.exp(-((ang_w) / (radius * 1.45)) ** 2) * (0.14 + 0.45 * broad[mask]) * asym * 0.42
    interior = smoothstep(radius * 1.06, 0.0, ang_w) * (0.20 + 0.58 * wisps[mask]) * 0.44
    # Tight bright neutron-star core instead of a blurry ball.
    core = np.exp(-((ang[mask]) / 0.018) ** 2) * 1.65 + np.exp(-((ang[mask]) / 0.055) ** 2) * 0.28

    out[mask] = (
        (outer_shell + ejecta_veil * 0.45)[:, None] * sn["col_outer"]
        + (inner_shock + interior + ejecta_veil * 0.35)[:, None] * sn["col_inner"]
        + core[:, None] * (0.65 * sn["col_core"] + 0.35 * np.array([1.0, 0.96, 0.92], dtype=np.float32))
    )
    return out


def _blackbody_disk_rgb(temp: np.ndarray) -> np.ndarray:
    """Smooth piecewise linear blackbody ramp (deep ember -> molten orange -> honey-gold -> warm cream)."""
    stops = [
        (0.00, np.array([0.16, 0.022, 0.006], dtype=np.float32)),
        (0.38, np.array([0.92, 0.240, 0.030], dtype=np.float32)),
        (0.72, np.array([1.00, 0.560, 0.145], dtype=np.float32)),
        (1.05, np.array([1.00, 0.800, 0.460], dtype=np.float32)),
        (1.35, np.array([1.00, 0.900, 0.700], dtype=np.float32)),
    ]
    t = np.clip(temp, 0.0, 1.35)
    out = np.empty(t.shape + (3,), dtype=np.float32)
    out[:] = stops[-1][1]
    for (t0, c0), (t1, c1) in zip(stops[:-1], stops[1:]):
        m = (t >= t0) & (t < t1)
        if np.any(m):
            f = ((t[m] - t0) / (t1 - t0))[:, None]
            out[m] = c0 + (c1 - c0) * f
    return out


def _build_color_pockets(
    rng: np.random.Generator,
    hosts: list[tuple[np.ndarray, np.ndarray]],
) -> list[dict]:
    """Build 6-8 small contrasting ionization pockets nestled organically inside big nebula lobes."""
    palette = [
        np.array([0.44, 0.22, 0.72], dtype=np.float32),  # violet-purple
        np.array([0.70, 0.20, 0.34], dtype=np.float32),  # rose-red
        np.array([0.76, 0.58, 0.18], dtype=np.float32),  # gold-yellow
        np.array([0.18, 0.60, 0.42], dtype=np.float32),  # emerald-green
        np.array([0.22, 0.48, 0.80], dtype=np.float32),  # cerulean-blue
    ]
    n_pockets = int(rng.integers(2, 4))
    pockets: list[dict] = []
    chosen_dirs: list[np.ndarray] = []
    for i in range(n_pockets):
        host_d, host_col = hosts[i % len(hosts)]
        h_norm = host_col / max(float(np.linalg.norm(host_col)), 1e-4)
        # Filter out hues too close to the host cloud so every small pocket reads as real variation.
        choices = [c for c in palette if float(np.dot(c / max(float(np.linalg.norm(c)), 1e-4), h_norm)) <= 0.90]
        if not choices:
            choices = palette
        tint = choices[int(rng.integers(0, len(choices)))] * float(rng.uniform(0.42, 0.66))
        p_dir = normalize(host_d + random_unit_vec(rng) * float(rng.uniform(0.10, 0.30)))
        for _ in range(10):
            cand = normalize(host_d + random_unit_vec(rng) * float(rng.uniform(0.10, 0.30)))
            if all(float(np.dot(cand, prev)) < math.cos(0.55) for prev in chosen_dirs):
                p_dir = cand
                break
        chosen_dirs.append(p_dir)
        pockets.append({
            "dir": p_dir.tolist(),
            "power": float(rng.uniform(38.0, 78.0)),
            "col": tint.tolist(),
        })
    return pockets


def _build_schwarzschild_lut(d_cam: float, x_max: float = 7.0, n_samples: int = 4096) -> tuple[np.ndarray, np.ndarray, float]:
    """Precompute exact Schwarzschild null-geodesic inward deflection delta(x) for x = alpha / r_shadow."""
    b_crit = 1.5 * math.sqrt(3.0)
    alpha_crit = math.asin(min(b_crit / d_cam, 0.999))
    x_grid = np.linspace(1.0005, x_max, n_samples, dtype=np.float64)
    a_phys = np.minimum(x_grid * alpha_crit, 0.98 * math.pi * 0.5)
    b_arr = np.maximum(d_cam * np.sin(a_phys), b_crit * 1.0002)
    inv_b2 = 1.0 / (b_arr * b_arr)
    u0 = 1.0 / d_cam

    # Bisect periapsis u_max in [u0, 2/3] solving 1/b^2 - u^2 * (1 - u) = 0.
    lo = np.full(n_samples, u0, dtype=np.float64)
    hi = np.full(n_samples, 2.0 / 3.0, dtype=np.float64)
    for _ in range(36):
        mid = 0.5 * (lo + hi)
        val = inv_b2 - mid * mid * (1.0 - mid)
        lo = np.where(val > 0.0, mid, lo)
        hi = np.where(val <= 0.0, mid, hi)
    u_max = 0.5 * (lo + hi)

    # Substitution u = u_max * (1 - t^2) removes the square-root singularity at periapsis.
    n_q = 128
    t_mid = (np.arange(n_q, dtype=np.float64) + 0.5) / float(n_q)
    dt = 1.0 / float(n_q)

    def _integrate_from(t_upper: np.ndarray) -> np.ndarray:
        t_grid = t_upper[:, None] * t_mid[None, :]
        u_grid = u_max[:, None] * (1.0 - t_grid * t_grid)
        radicand = np.maximum(inv_b2[:, None] - u_grid * u_grid * (1.0 - u_grid), 1e-18)
        integrand = (2.0 * u_max[:, None] * t_grid) / np.sqrt(radicand)
        return (integrand.mean(axis=1)) * t_upper

    phi_out = _integrate_from(np.ones(n_samples, dtype=np.float64))
    t_cam = np.sqrt(np.clip(1.0 - u0 / np.maximum(u_max, u0 * 1.0001), 0.0, 1.0))
    phi_in = _integrate_from(t_cam)
    delta = np.maximum((phi_in + phi_out) - (math.pi - a_phys), 0.0)
    # Cap multi-orbit wrapping smoothly to avoid moire noise right against the shadow edge.
    delta = np.minimum(delta, math.pi + 0.5)
    return x_grid.astype(np.float32), delta.astype(np.float32), float(alpha_crit)


def _sample_canvas_bilinear(canvas: np.ndarray, dirs: np.ndarray) -> np.ndarray:
    """Bilinear sample equirectangular canvas from unit directions (wrap X, clamp Y)."""
    h, w, _ = canvas.shape
    sx = dirs[..., 0]
    sy = np.clip(dirs[..., 1], -1.0, 1.0)
    sz = dirs[..., 2]
    u = 0.5 - np.arctan2(sz, sx) / np.float32(2.0 * math.pi)
    v = 0.5 - np.arcsin(sy) / np.float32(math.pi)
    px = u * w - 0.5
    py = np.clip(v * h - 0.5, 0.0, float(h - 1))
    x0 = np.floor(px).astype(np.int32)
    y0 = np.floor(py).astype(np.int32)
    fx = (px - x0)[..., None]
    fy = (py - y0)[..., None]
    x0_w = x0 % w
    x1_w = (x0 + 1) % w
    y1 = np.minimum(y0 + 1, h - 1)
    c00 = canvas[y0, x0_w]
    c10 = canvas[y0, x1_w]
    c01 = canvas[y1, x0_w]
    c11 = canvas[y1, x1_w]
    return (c00 * (1.0 - fx) + c10 * fx) * (1.0 - fy) + (c01 * (1.0 - fx) + c11 * fx) * fy


def apply_gravitational_lens(canvas: np.ndarray, bh: dict) -> None:
    """Warp the rendered skybox canvas in-place using exact Schwarzschild glass-marble lensing."""
    h, w, _ = canvas.shape
    c = normalize(np.asarray(bh["dir"], dtype=np.float32))
    r_sh = float(bh["r_shadow"])
    d_cam = float(bh.get("lens_d", 13.5))
    fade_in = float(bh.get("lens_fade_in", 4.4))
    fade_out = float(bh.get("lens_fade_out", 6.8))
    glint_amp = float(bh.get("photon_glint", 0.06))
    alpha_max = r_sh * fade_out

    x_grid, delta_grid, alpha_crit = _build_schwarzschild_lut(d_cam, x_max=fade_out + 0.2)
    scale_ang = r_sh / alpha_crit

    # Sample the lensing region from a frozen copy so warped reads never see overwritten writes.
    src_canvas = canvas
    lat_c = math.asin(float(np.clip(c[1], -1.0, 1.0)))
    lon_c = math.atan2(float(c[2]), float(c[0]))
    u_c = 0.5 - lon_c / (2.0 * math.pi)
    v_c = 0.5 - lat_c / math.pi
    cos_lat_min = max(math.cos(min(abs(lat_c) + alpha_max, math.pi * 0.49)), 0.08)
    half_y = int(math.ceil((alpha_max / math.pi) * h)) + 2
    half_x = min(w // 2, int(math.ceil((alpha_max / (2.0 * math.pi * cos_lat_min)) * w)) + 2)
    cy = int(round(v_c * h - 0.5))
    cx = int(round(u_c * w - 0.5))
    ys = np.arange(max(0, cy - half_y), min(h, cy + half_y + 1), dtype=np.int32)
    xs = (np.arange(cx - half_x, cx + half_x + 1, dtype=np.int32)) % w

    # 3x3 sub-pixel supersampling keeps curved Einstein starlight arcs razor smooth.
    offsets = (-1.0 / 3.0, 0.0, 1.0 / 3.0)
    accum = np.zeros((ys.size, xs.size, 3), dtype=np.float32)
    ring_samples: list[np.ndarray] = []
    # Also compute pixel-center radius for edge feathering and subtle photon-ring glint.
    u_p0 = (xs.astype(np.float32) + 0.5) / float(w)
    v_p0 = (ys.astype(np.float32) + 0.5) / float(h)
    lon_0 = (0.5 - u_p0) * np.float32(2.0 * math.pi)
    lat_0 = (0.5 - v_p0) * np.float32(math.pi)
    clat_0 = np.cos(lat_0)[:, None]
    d0 = np.stack([clat_0 * np.cos(lon_0)[None, :], np.broadcast_to(np.sin(lat_0)[:, None], (ys.size, xs.size)), clat_0 * np.sin(lon_0)[None, :]], axis=-1)
    alpha_0 = np.arccos(np.clip(d0 @ c, -1.0, 1.0))
    inside_roi = alpha_0 < alpha_max
    if not np.any(inside_roi):
        return

    for oy in offsets:
        v_p = (ys.astype(np.float32) + 0.5 + oy) / float(h)
        lat_p = (0.5 - v_p) * np.float32(math.pi)
        clat_p = np.cos(lat_p)[:, None]
        slat_p = np.sin(lat_p)[:, None]
        for ox in offsets:
            u_p = (xs.astype(np.float32) + 0.5 + ox) / float(w)
            lon_p = (0.5 - u_p) * np.float32(2.0 * math.pi)
            d_sub = np.stack([clat_p * np.cos(lon_p)[None, :], np.broadcast_to(slat_p, (ys.size, xs.size)), clat_p * np.sin(lon_p)[None, :]], axis=-1)
            dot_c = np.clip(d_sub @ c, -1.0, 1.0)
            alpha = np.arccos(dot_c)
            x_val = alpha / r_sh
            rad_raw = d_sub - dot_c[..., None] * c[None, None, :]
            rad_len = np.maximum(np.linalg.norm(rad_raw, axis=-1, keepdims=True), 1e-6)
            rad_dir = rad_raw / rad_len

            delta_phys = np.interp(x_val, x_grid, delta_grid, left=float(delta_grid[0]), right=0.0).astype(np.float32)
            taper = 1.0 - smoothstep(fade_in, fade_out, x_val)
            theta_src = alpha - delta_phys * scale_ang * taper
            d_bent = np.cos(theta_src)[..., None] * c[None, None, :] + np.sin(theta_src)[..., None] * rad_dir
            col_s = _sample_canvas_bilinear(src_canvas, d_bent)
            # Soft 4% anti-aliased horizon edge prevents jagged black pixel stair-stepping.
            edge_keep = smoothstep(1.00, 1.045, x_val)[..., None]
            accum += col_s * edge_keep
            if oy == 0.0 and ox == 0.0:
                ring_mask = (x_val >= 1.15) & (x_val <= 2.35)
                if np.any(ring_mask):
                    ring_samples.append(col_s[ring_mask].mean(axis=0))

    warped = accum * np.float32(1.0 / 9.0)
    # Subtle palette-native photon-ring glint right at b_crit (zero yellow disk).
    x0 = alpha_0 / r_sh
    if glint_amp > 0.0 and ring_samples:
        ring_col = np.maximum(ring_samples[0], np.array([0.04, 0.04, 0.06], dtype=np.float32))
        ring_col = ring_col / max(float(ring_col.max()), 1e-4)
        glint = (np.exp(-((x0 - 1.06) / 0.065) ** 2) * smoothstep(0.99, 1.03, x0) * glint_amp)[..., None]
        warped = warped + glint * ring_col[None, None, :]

    patch_dst = canvas[ys[:, None], xs[None, :]]
    canvas[ys[:, None], xs[None, :]] = np.where(inside_roi[..., None], warped, patch_dst)


def _eval_dust_geometry(dx: np.ndarray, dy: np.ndarray, dz: np.ndarray, preset: dict) -> dict[str, np.ndarray]:
    """Shared gentle single-warp + dust-lane fields so emission gas and star extinction stay aligned 1:1."""
    s = preset["seed"] * 17 + 101
    gu, gv, gal_n = make_basis(preset["gal_normal"])
    w_amp = preset["warp"]
    wx = fbm3(dx * 1.45 + 3.1, dy * 1.45 - 1.7, dz * 1.45 + 0.9, s + 11, octaves=3) - 0.5
    wy = fbm3(dx * 1.45 - 2.3, dy * 1.45 + 4.1, dz * 1.45 - 1.2, s + 29, octaves=3) - 0.5
    wz = fbm3(dx * 1.45 + 1.4, dy * 1.45 + 0.8, dz * 1.45 - 3.6, s + 47, octaves=3) - 0.5
    qx = dx + wx * w_amp
    qy = dy + wy * w_amp
    qz = dz + wz * w_amp

    du_p = qx * gu[0] + qy * gu[1] + qz * gu[2]
    dv_p = qx * gv[0] + qy * gv[1] + qz * gv[2]
    dn_p = qx * gal_n[0] + qy * gal_n[1] + qz * gal_n[2]
    dust_long = fbm3(du_p * 1.65 + 1.1, dv_p * 1.65 - 0.8, dn_p * 4.2 + 2.0, s + 521, octaves=5)
    dust_soft = billow_fbm3(dx * 2.45 - 1.2, dy * 2.45 + 0.7, dz * 2.45 + 1.9, s + 631, octaves=5)
    smoke = billow_fbm3(dx * 6.2 - 3.7, dy * 6.2 + 2.9, dz * 6.2 - 1.4, s + 419, octaves=4)
    dust_field = dust_long * 0.54 + dust_soft * 0.30 + smoke * 0.16
    return {
        "qx": qx, "qy": qy, "qz": qz,
        "du_p": du_p, "dv_p": dv_p, "dn_p": dn_p,
        "gu": gu, "gv": gv, "gal_n": gal_n,
        "dust_long": dust_long, "dust_soft": dust_soft, "smoke": smoke, "dust_field": dust_field,
    }


def eval_chunk(dx: np.ndarray, dy: np.ndarray, dz: np.ndarray, preset: dict) -> np.ndarray:
    s = preset["seed"] * 17 + 101
    arch = preset.get("archetype", "milky_way")
    dg = _eval_dust_geometry(dx, dy, dz, preset)
    qx, qy, qz = dg["qx"], dg["qy"], dg["qz"]
    du_p, dv_p, dn_p = dg["du_p"], dg["dv_p"], dg["dn_p"]
    gu, gv, gal_n = dg["gu"], dg["gv"], dg["gal_n"]
    dust_long, dust_soft, smoke, dust_field = dg["dust_long"], dg["dust_soft"], dg["smoke"], dg["dust_field"]
    gal_lat = dx * gal_n[0] + dy * gal_n[1] + dz * gal_n[2]
    abs_lat = np.abs(gal_lat)

    # Independent un-folded multi-octave FBM layers billow like gas/smoke (zero water caustics or paint swirls).
    broad = fbm3(qx * 1.75, qy * 1.75, qz * 1.75, s + 211, octaves=5)
    puff_a = billow_fbm3(dx * 2.75 + 4.3, dy * 2.75 - 2.1, dz * 2.75 + 1.7, s + 313, octaves=5)
    puff_b = billow_fbm3(dx * 3.85 - 2.6, dy * 3.85 + 3.4, dz * 3.85 - 0.8, s + 353, octaves=4)
    # Multiplicative decorrelated puffs break up contour ribbons into organic volumetric gas pockets.
    wisps = np.clip(smoothstep(0.22, 0.78, puff_a) * (0.45 + 0.75 * smoothstep(0.18, 0.82, puff_b)), 0.0, 1.0)
    fine = np.clip(smoke * (0.55 + 0.65 * puff_b), 0.0, 1.0)
    mid_breakup = billow_fbm3(dx * 13.5 + 1.9, dy * 13.5 - 3.4, dz * 13.5 + 2.6, s + 743, octaves=4, lacunarity=2.12, gain=0.52)
    grain_mod = 0.72 + 0.56 * mid_breakup

    # Soft independent 3D drift fields scatter faint secondary hues inside cool/filler clouds.
    drift_1 = smoothstep(0.38, 0.72, fbm3(dx * 1.45 - 2.9, dy * 1.45 + 1.6, dz * 1.45 + 3.2, s + 811, octaves=3))
    drift_2 = smoothstep(0.40, 0.74, fbm3(dx * 1.65 + 2.1, dy * 1.65 - 3.1, dz * 1.65 - 1.5, s + 863, octaves=3))
    drift_tints = preset.get("drift_tints", [[0.56, 0.34, 0.24], [0.26, 0.46, 0.42]])
    dt0 = np.asarray(drift_tints[0], dtype=np.float32)
    dt1 = np.asarray(drift_tints[1], dtype=np.float32)
    dt0_lum = max(float(0.2126 * dt0[0] + 0.7152 * dt0[1] + 0.0722 * dt0[2]), 1e-4)
    dt1_lum = max(float(0.2126 * dt1[0] + 0.7152 * dt1[1] + 0.0722 * dt1[2]), 1e-4)
    dt0_unit = dt0 / dt0_lum
    dt1_unit = dt1 / dt1_lum
    micro = mid_breakup

    band_warp = (broad - 0.5) * preset["band_warp"]
    band_wide = np.exp(-((abs_lat + band_warp * 0.35) / preset["band_width_wide"]) ** 2)
    band_core = np.exp(-((abs_lat + band_warp * 0.18) / preset["band_width_core"]) ** 2)

    up_mask = smoothstep(-0.15, 0.75, dy)
    dn_mask = smoothstep(0.15, -0.75, dy)
    rgb = (
        preset["void_mid"][None, None, :]
        + up_mask[:, :, None] * preset["pole_up_tint"][None, None, :]
        + dn_mask[:, :, None] * preset["pole_dn_tint"][None, None, :]
    )

    amber_dir = normalize(np.asarray(preset["amber_dir"], dtype=np.float32))
    teal_dir = normalize(np.asarray(preset["teal_dir"], dtype=np.float32))
    void_dir = normalize(np.asarray(preset["void_dir"], dtype=np.float32))
    dot_amber = np.clip(dx * amber_dir[0] + dy * amber_dir[1] + dz * amber_dir[2], 0.0, 1.0)
    dot_teal = np.clip(dx * teal_dir[0] + dy * teal_dir[1] + dz * teal_dir[2], 0.0, 1.0)
    dot_void = np.clip(dx * void_dir[0] + dy * void_dir[1] + dz * void_dir[2], 0.0, 1.0)

    amber_lobe = np.power(dot_amber, preset["amber_power"])
    amber_tight = np.power(dot_amber, preset["amber_tight_power"])
    teal_lobe = np.power(dot_teal, preset["teal_power"])
    void_atten = 1.0 - preset["void_depth"] * np.power(dot_void, 2.2)

    if arch == "milky_way":
        teal_density = band_wide * (0.28 + 0.90 * smoothstep(0.28, 0.85, broad) + 0.65 * wisps) * void_atten
        cobalt_cloud = np.power(np.clip(broad * 0.65 + wisps * 0.35, 0.0, 1.0), 1.7) * (0.35 + 0.95 * band_wide)
        rgb += (cobalt_cloud * void_atten)[:, :, None] * preset["cobalt_col"][None, None, :]
        rgb += (teal_density * (0.45 + 0.85 * teal_lobe))[:, :, None] * preset["teal_col"][None, None, :]

        fil_mask = np.power(np.clip(fine * 0.6 + wisps * 0.4, 0.0, 1.0), 3.6) * (0.25 + 1.15 * band_core) * void_atten
        rgb += fil_mask[:, :, None] * preset["cyan_filament"][None, None, :]

        core_sculpt = np.power(np.clip(0.35 + 0.85 * wisps + 0.45 * broad, 0.0, 1.4), 1.35)
        core_cavern = smoothstep(0.28, 0.78, dust_soft * 0.55 + broad * 0.45)
        hero_gas = (
            amber_lobe * (0.20 + 1.05 * band_wide) * core_sculpt * (0.65 + 0.55 * core_cavern)
            + amber_tight * (0.35 + 0.95 * np.power(np.clip(wisps * 0.7 + fine * 0.3, 0.0, 1.0), 1.45)) * core_cavern
        )
        rgb += hero_gas[:, :, None] * preset["amber_col"][None, None, :]
        rgb += (amber_tight * np.power(np.clip(fine * 0.6 + wisps * 0.4, 0.0, 1.0), 1.7) * (0.35 + 0.90 * core_cavern))[:, :, None] * preset["gold_core_col"][None, None, :]
    elif arch == "nebula_pillars":
        # Billowing deep-space emission nebula (no full-sky Milky Way ribbon).
        neb_env = np.power(np.clip(broad * 0.62 + wisps * 0.38, 0.0, 1.0), 1.35)
        lobe_warm = np.power(dot_amber, 1.85) * neb_env * (0.55 + 0.75 * smoothstep(0.30, 0.80, dust_soft))
        lobe_cool = np.power(dot_teal, 1.55) * np.power(np.clip(broad * 0.55 + wisps * 0.45, 0.0, 1.0), 1.55) * void_atten
        rgb += (lobe_cool * 0.95)[:, :, None] * preset["teal_col"][None, None, :]
        rgb += (lobe_cool * 0.65 * broad)[:, :, None] * preset["cobalt_col"][None, None, :]
        rgb += (lobe_warm * 1.15)[:, :, None] * preset["amber_col"][None, None, :]
        rgb += (amber_tight * np.power(np.clip(fine * 0.55 + wisps * 0.45, 0.0, 1.0), 1.8))[:, :, None] * preset["gold_core_col"][None, None, :]
        edge_fil = np.power(np.clip(fine, 0.0, 1.0), 3.4) * (0.55 * lobe_warm + 0.85 * lobe_cool)
        rgb += edge_fil[:, :, None] * preset["cyan_filament"][None, None, :]
    elif arch == "black_hole":
        # Rich billowing palette-native nebula draped behind the lensing orb so Einstein arcs glow.
        neb_env = np.power(np.clip(broad * 0.62 + wisps * 0.38, 0.0, 1.0), 1.32)
        bg_hero = np.power(dot_amber, 1.45) * neb_env * (0.72 + 0.68 * smoothstep(0.28, 0.82, dust_soft))
        bg_cool = np.power(dot_teal, 1.35) * np.power(np.clip(broad * 0.58 + wisps * 0.42, 0.0, 1.0), 1.45) * void_atten
        bg_halo = band_wide * (0.35 + 0.75 * broad) * void_atten
        rgb += (bg_cool * 0.95 + bg_halo * 0.55)[:, :, None] * preset["cobalt_col"][None, None, :]
        rgb += (bg_cool * 0.75 + bg_halo * 0.42)[:, :, None] * preset["teal_col"][None, None, :]
        rgb += (bg_hero * 1.15)[:, :, None] * preset["amber_col"][None, None, :]
        rgb += (amber_tight * np.power(np.clip(fine * 0.5 + wisps * 0.5, 0.0, 1.0), 1.6) * 0.65)[:, :, None] * preset["gold_core_col"][None, None, :]
        rgb += (np.power(dot_amber, 2.2) * np.power(np.clip(fine, 0.0, 1.0), 2.6) * 0.55)[:, :, None] * preset["cyan_filament"][None, None, :]
    else:
        # Quiet deep-space backdrop with subtle dusty ambient clouds cradling the supernova.
        ambient = np.power(np.clip(broad * 0.68 + wisps * 0.32, 0.0, 1.0), 1.85) * (0.35 + 0.72 * amber_lobe + 0.50 * teal_lobe) * void_atten
        rgb += (ambient * 0.95)[:, :, None] * preset["cobalt_col"][None, None, :]
        rgb += (ambient * 0.60 * band_wide)[:, :, None] * preset["teal_col"][None, None, :]
        rgb += (np.power(dot_amber, 1.8) * (0.20 + 0.60 * wisps) * 0.28)[:, :, None] * preset["amber_col"][None, None, :]

    sec_dir = normalize(np.asarray(preset["sec_dir"], dtype=np.float32))
    dot_sec = np.clip(dx * sec_dir[0] + dy * sec_dir[1] + dz * sec_dir[2], 0.0, 1.0)
    sec_lobe = np.power(dot_sec, preset["sec_power"]) * (0.35 + 0.85 * wisps)
    rgb += sec_lobe[:, :, None] * preset["sec_col"][None, None, :]
    for lobe in preset.get("extra_lobes", []):
        l_dir = normalize(np.asarray(lobe["dir"], dtype=np.float32))
        l_dot = np.clip(dx * l_dir[0] + dy * l_dir[1] + dz * l_dir[2], 0.0, 1.0)
        l_w = np.power(l_dot, lobe["power"]) * (0.30 + 0.75 * broad + 0.40 * wisps)
        rgb += l_w[:, :, None] * np.asarray(lobe["col"], dtype=np.float32)[None, None, :]

    # Small contrasting ionization pockets embedded inside big clouds (share smoke & dust lanes).
    pocket_tex = np.clip(wisps * (0.45 + 0.55 * smoke) * (0.55 + 0.45 * broad), 0.0, 1.0)
    for pkt in preset.get("color_pockets", []):
        p_dir = normalize(np.asarray(pkt["dir"], dtype=np.float32))
        p_dot = np.clip(dx * p_dir[0] + dy * p_dir[1] + dz * p_dir[2], 0.0, 1.0)
        p_w = np.power(p_dot, pkt["power"]) * pocket_tex
        rgb += p_w[:, :, None] * np.asarray(pkt["col"], dtype=np.float32)[None, None, :]

    # Smooth sweeping Beer-Lambert dust lanes + 1-tap directional backlit cloud rims facing hero core.
    dust_belt = np.exp(-((abs_lat + (dust_long - 0.5) * 0.22) / preset["dust_width"]) ** 2) if arch == "milky_way" else (0.35 + 0.65 * amber_lobe)
    dust_struct = smoothstep(preset["dust_thresh"], 0.86, dust_field)
    dust_density = dust_belt * dust_struct * (0.45 + 0.90 * (amber_lobe + 0.50 * teal_lobe))
    transmittance = np.exp(-dust_density * preset["dust_strength"] * (1.0 if arch == "milky_way" else 0.70))

    ad_u = float(np.dot(amber_dir, gu))
    ad_v = float(np.dot(amber_dir, gv))
    ad_n = float(np.dot(amber_dir, gal_n))
    dust_lit_tap = fbm3(
        (du_p + ad_u * 0.085) * 1.65 + 1.1,
        (dv_p + ad_v * 0.085) * 1.65 - 0.8,
        (dn_p + ad_n * 0.085) * 4.2 + 2.0,
        s + 521,
        octaves=5,
    )
    backlit_edge = (
        np.clip((dust_long - dust_lit_tap) * 6.5, 0.0, 1.0)
        * dust_belt
        * smoothstep(preset["dust_thresh"] - 0.08, preset["dust_thresh"] + 0.18, dust_field)
    )
    rim_col = preset["gold_core_col"] * 0.72 + preset["cyan_filament"] * 0.28
    # Explicit cool/violet edge whisper on outer warm nebula gas (never random warm drift tint).
    cool_rim_col = preset["cyan_filament"] * 0.55 + preset["sec_col"] * 0.45
    cool_whisper = ((1.0 - amber_tight) * amber_lobe * wisps * drift_2 * 0.14)[:, :, None] * cool_rim_col[None, None, :]
    rgb = (
        ((rgb + cool_whisper) * grain_mod[:, :, None]) * transmittance[:, :, None]
        + (dust_density * preset["dust_rim_gain"])[:, :, None] * preset["dust_tint"][None, None, :]
        + (backlit_edge * (0.095 + 0.22 * amber_lobe))[:, :, None] * rim_col[None, None, :]
    )

    zen = np.exp(-((np.clip(dy, -1.0, 1.0) - 0.92) / 0.18) ** 2) * (0.45 + 0.55 * broad)
    rgb += (zen * preset["zenith_glow"])[:, :, None] * preset["zenith_col"][None, None, :]

    # Scattered billowing filler clouds + luma-matched, mutually exclusive secondary color whispers
    # (peach/rose/lavender/gold/seafoam drift chromatically inside smoke without brightening or mud).
    scatter_rgb = np.zeros_like(rgb)
    cloud_tex = np.clip(smoothstep(0.24, 0.80, broad) * (0.35 + 0.85 * wisps) * (0.68 + 0.52 * mid_breakup), 0.0, 1.2)
    w_d0 = (drift_1 * (0.42 + 0.58 * smoke))[:, :, None] * 0.20
    w_d1 = ((1.0 - drift_1) * drift_2 * (0.42 + 0.58 * puff_b))[:, :, None] * 0.20
    w_sum = np.clip(w_d0 + w_d1, 0.0, 0.22)
    for vc in preset.get("void_blue_clouds", []):
        v_dir = normalize(np.asarray(vc["dir"], dtype=np.float32))
        v_dot = np.clip(dx * v_dir[0] + dy * v_dir[1] + dz * v_dir[2], 0.0, 1.0)
        v_w = np.power(v_dot, vc["power"]) * cloud_tex
        base_vc = np.asarray(vc["col"], dtype=np.float32)
        vc_lum = float(0.2126 * base_vc[0] + 0.7152 * base_vc[1] + 0.0722 * base_vc[2])
        blended_vc = (
            base_vc[None, None, :] * (1.0 - w_sum)
            + (dt0_unit * vc_lum)[None, None, :] * w_d0
            + (dt1_unit * vc_lum)[None, None, :] * w_d1
        )
        scatter_rgb += v_w[:, :, None] * blended_vc
    rgb = np.sqrt(rgb * rgb + scatter_rgb * scatter_rgb)

    for gal in preset["galaxies"]:
        rgb += eval_spiral_galaxy(
            dx, dy, dz,
            gal["dir"], gal["tilt"], gal["radius"], gal["ellip"],
            gal["arm_col"], gal["core_col"], gal["twist"],
            wisps, fine, micro,
            gal.get("n_arms", 2.0), gal.get("falloff", 3.1), gal.get("bulge_w", 28.0), gal.get("roll", 0.0),
        )

    if preset.get("supernova") is not None:
        sn_rim = ridged_fbm3(dx * 5.2 + 0.7, dy * 5.2 - 0.5, dz * 5.2 + 1.1, s + 997, octaves=4, lacunarity=2.14, gain=0.52)
        sn_lace = np.clip(0.32 * sn_rim + 0.68 * fine, 0.0, 1.0)
        rgb += eval_supernova_remnant(dx, dy, dz, preset["supernova"], broad, wisps, sn_lace)

    # Black hole is composited after splat_stars() in generate_skybox() so plasma/shadow occlude stars 1:1.
    return rgb


def blackbody_tint(rng: np.random.Generator, count: int) -> np.ndarray:
    t = rng.uniform(0.0, 1.0, size=count).astype(np.float32)
    c = np.zeros((count, 3), dtype=np.float32)
    stops = [
        (0.0, np.array([0.62, 0.78, 1.00]), 0.30, np.array([0.84, 0.91, 1.00])),
        (0.30, np.array([0.84, 0.91, 1.00]), 0.65, np.array([1.00, 0.98, 0.94])),
        (0.65, np.array([1.00, 0.98, 0.94]), 0.88, np.array([1.00, 0.86, 0.68])),
        (0.88, np.array([1.00, 0.86, 0.68]), 1.00, np.array([1.00, 0.72, 0.48])),
    ]
    for i, (t0, c0, t1, c1) in enumerate(stops):
        m = (t >= t0) & (t <= t1 if i == 3 else t < t1)
        if np.any(m):
            f = ((t[m] - t0) / max(t1 - t0, 1e-5))[:, None]
            c[m] = c0 + (c1 - c0) * f
    return c


def eval_star_dust_tau(dx: np.ndarray, dy: np.ndarray, dz: np.ndarray, preset: dict) -> np.ndarray:
    """Evaluate Beer-Lambert interstellar dust optical depth directly at 3D star directions."""
    arch = preset.get("archetype", "milky_way")
    dg = _eval_dust_geometry(dx, dy, dz, preset)
    gal_n, dust_long, dust_field = dg["gal_n"], dg["dust_long"], dg["dust_field"]
    abs_lat = np.abs(dx * gal_n[0] + dy * gal_n[1] + dz * gal_n[2])
    amber_dir = normalize(np.asarray(preset["amber_dir"], dtype=np.float32))
    teal_dir = normalize(np.asarray(preset["teal_dir"], dtype=np.float32))
    amber_lobe = np.power(np.clip(dx * amber_dir[0] + dy * amber_dir[1] + dz * amber_dir[2], 0.0, 1.0), preset["amber_power"])
    teal_lobe = np.power(np.clip(dx * teal_dir[0] + dy * teal_dir[1] + dz * teal_dir[2], 0.0, 1.0), preset["teal_power"])

    dust_belt = np.exp(-((abs_lat + (dust_long - 0.5) * 0.22) / preset["dust_width"]) ** 2) if arch == "milky_way" else (0.35 + 0.65 * amber_lobe)
    dust_struct = smoothstep(preset["dust_thresh"], 0.86, dust_field)
    dust_density = dust_belt * dust_struct * (0.45 + 0.90 * (amber_lobe + 0.50 * teal_lobe))
    return dust_density * preset["dust_strength"] * (1.0 if arch == "milky_way" else 0.70)


def _splat_cluster_star(
    canvas: np.ndarray,
    glow: np.ndarray,
    cx: float,
    cy: float,
    cos_lat_i: float,
    sigma_px: float,
    bright: float,
    color: np.ndarray,
) -> None:
    h, w, _ = canvas.shape
    iy0, ix0 = int(round(cy)), int(round(cx))
    if iy0 < 0 or iy0 >= h:
        return
    rad_y = max(1, int(math.ceil(sigma_px * 2.8)))
    rad_x = max(1, int(math.ceil((sigma_px / cos_lat_i) * 2.8)))
    y_start, y_end = max(0, iy0 - rad_y), min(h, iy0 + rad_y + 1)
    col_raw = np.arange(ix0 - rad_x, ix0 + rad_x + 1)
    xs = col_raw % w
    dy_p = np.arange(y_start, y_end, dtype=np.float32) - cy
    dx_p = (col_raw.astype(np.float32) - cx) * cos_lat_i
    inv_2s2 = 0.5 / (sigma_px * sigma_px)
    g = np.exp(-inv_2s2 * (dy_p[:, None] * dy_p[:, None] + dx_p[None, :] * dx_p[None, :])) * bright
    patch = g[:, :, None] * color
    canvas[y_start:y_end, xs] += patch
    glow[y_start:y_end, xs] += patch


def _pick_nebula_cluster_anchors(rng: np.random.Generator, preset: dict, count: int) -> list[tuple[np.ndarray, np.ndarray]]:
    """Bias cluster centers onto the skybox's actual warm/cool nebula lobes for structured star-cloud harmony."""
    gu, gv, gn = make_basis(preset["gal_normal"])
    hero_d = normalize(np.asarray(preset["amber_dir"], dtype=np.float32))
    teal_d = normalize(np.asarray(preset["teal_dir"], dtype=np.float32))
    sec_d = normalize(np.asarray(preset["sec_dir"], dtype=np.float32))
    warm_tint = normalize(np.maximum(np.asarray(preset["gold_core_col"], dtype=np.float32), 0.15))
    cool_tint = normalize(np.maximum(np.asarray(preset["cyan_filament"], dtype=np.float32), 0.15))

    sources: list[tuple[np.ndarray, np.ndarray, float]] = [
        (hero_d, warm_tint * 0.55 + np.array([1.0, 0.94, 0.88], dtype=np.float32) * 0.45, 0.42),
        (teal_d, cool_tint * 0.55 + np.array([0.84, 0.92, 1.00], dtype=np.float32) * 0.45, 0.50),
        (sec_d, np.asarray(preset["sec_col"], dtype=np.float32) * 0.5 + np.array([0.86, 0.90, 1.00], dtype=np.float32) * 0.5, 0.46),
    ]
    for lobe in preset.get("extra_lobes", []):
        lc = np.asarray(lobe["col"], dtype=np.float32)
        l_n = lc / max(float(lc.max()), 1e-4)
        sources.append((normalize(np.asarray(lobe["dir"], dtype=np.float32)), l_n * 0.42 + 0.58, 0.48))

    bh = preset.get("black_hole")
    bh_dir = normalize(np.asarray(bh["dir"], dtype=np.float32)) if bh is not None else None
    bh_cut = math.cos(0.05)

    anchors: list[tuple[np.ndarray, np.ndarray]] = []
    for i in range(count):
        if i < int(count * 0.72):
            src_d, src_tint, spread = sources[int(rng.integers(0, len(sources)))]
            c_dir = normalize(src_d + random_unit_vec(rng) * float(rng.uniform(0.08, spread)))
        else:
            c_phi = float(rng.uniform(0.0, 2.0 * math.pi))
            c_lat = float(np.clip(rng.normal(0.0, 0.28), -0.82, 0.82))
            c_dir = normalize(math.cos(c_lat) * (math.cos(c_phi) * gu + math.sin(c_phi) * gv) + math.sin(c_lat) * gn)
            src_tint = cool_tint * 0.45 + np.array([0.86, 0.90, 1.00], dtype=np.float32) * 0.55
        if bh_dir is not None and float(np.dot(c_dir, bh_dir)) > bh_cut:
            continue
        anchors.append((c_dir, np.clip(src_tint, 0.25, 1.0).astype(np.float32)))
    return anchors


def _splat_nebula_clusters(canvas: np.ndarray, glow: np.ndarray, preset: dict, rng: np.random.Generator) -> None:
    """Hierarchical anisotropic OB star-forming clusters nestled inside nebula knots (zero uniform sand)."""
    h, w, _ = canvas.shape
    anchors = _pick_nebula_cluster_anchors(rng, preset, 48)
    if not anchors:
        return

    dirs_list: list[np.ndarray] = []
    cols_list: list[np.ndarray] = []
    br_list: list[np.ndarray] = []
    for c_center, base_tint in anchors:
        cu, cv, _ = make_basis(c_center)
        roll = float(rng.uniform(0.0, 2.0 * math.pi))
        cr, sr = math.cos(roll), math.sin(roll)
        tu = cr * cu + sr * cv
        tv = -sr * cu + cr * cv
        n_mem = int(rng.integers(45, 130))
        c_rad = float(rng.uniform(0.020, 0.062))
        c_aspect = float(rng.uniform(0.45, 0.95))
        ox = rng.normal(0.0, c_rad, size=n_mem).astype(np.float32)
        oy = rng.normal(0.0, c_rad * c_aspect, size=n_mem).astype(np.float32)
        c_dirs = normalize(c_center[None, :] + ox[:, None] * tu[None, :] + oy[:, None] * tv[None, :])
        c_cols = blackbody_tint(rng, n_mem) * 0.52 + base_tint[None, :] * 0.48
        c_mag = rng.uniform(0.0, 1.0, size=n_mem).astype(np.float32)
        c_br = (0.28 + 4.2 * np.power(c_mag, 3.6)).astype(np.float32)
        dirs_list.append(c_dirs)
        cols_list.append(c_cols)
        br_list.append(c_br)

    all_dirs = np.concatenate(dirs_list, axis=0)
    all_cols = np.concatenate(cols_list, axis=0)
    all_br = np.concatenate(br_list, axis=0)
    c_tau = eval_star_dust_tau(all_dirs[:, 0], all_dirs[:, 1], all_dirs[:, 2], preset) * 0.42
    all_cols[:, 0] *= np.exp(-0.55 * c_tau)
    all_cols[:, 1] *= np.exp(-0.95 * c_tau)
    all_cols[:, 2] *= np.exp(-1.55 * c_tau)
    px_arr = (0.5 - np.arctan2(all_dirs[:, 2], all_dirs[:, 0]) / (2.0 * math.pi)) * w - 0.5
    py_arr = (0.5 - np.arcsin(np.clip(all_dirs[:, 1], -1.0, 1.0)) / math.pi) * h - 0.5
    for i in range(all_dirs.shape[0]):
        sy = float(all_dirs[i, 1])
        cos_lat_i = max(float(math.sqrt(max(0.0, 1.0 - sy * sy))), 1e-4)
        if cos_lat_i <= 0.20:
            continue
        _splat_cluster_star(canvas, glow, float(px_arr[i]), float(py_arr[i]), cos_lat_i, 0.36, float(all_br[i]), all_cols[i])


def _apply_periodic_star_bloom(canvas: np.ndarray, star_glow: np.ndarray) -> None:
    """Wrap-aware multi-scale optical starlight scatter from clusters and bright stars (zero x=0 seam)."""
    h, w, _ = canvas.shape
    res_scale = float(w) / 2048.0
    small = star_glow.reshape(h // 4, 4, w // 4, 4, 3).mean(axis=(1, 3))
    sig_tight = 1.05 * res_scale
    sig_broad = 3.85 * res_scale
    g_tight = np.stack([gaussian_filter(small[..., c], sigma=(sig_tight, sig_tight), mode=("nearest", "wrap")) for c in range(3)], axis=-1)
    g_broad = np.stack([gaussian_filter(small[..., c], sigma=(sig_broad, sig_broad), mode=("nearest", "wrap")) for c in range(3)], axis=-1)
    bloom_s = g_tight * 0.85 + g_broad * 0.65
    ys_u = np.clip((np.arange(h, dtype=np.float32) + 0.5) * 0.25 - 0.5, 0.0, float(h // 4 - 1))
    xs_u = (np.arange(w, dtype=np.float32) + 0.5) * 0.25 - 0.5
    yy_u, xx_u = np.broadcast_arrays(ys_u[:, None], xs_u[None, :])
    bloom = np.stack([map_coordinates(bloom_s[..., c], [yy_u, xx_u], order=1, mode="wrap") for c in range(3)], axis=-1).astype(np.float32)
    canvas += bloom * 0.26


def _splat_beacon(canvas: np.ndarray, direction: np.ndarray, halo_col: np.ndarray, amp: float, rng: np.random.Generator, is_hero: bool) -> None:
    """Circular 3D angular star: pinpoint tinted core (~1 screen px) + soft vague halo (never bullet-like)."""
    h, w, _ = canvas.shape
    sx, sy, sz = float(direction[0]), float(direction[1]), float(direction[2])
    hc = np.clip(halo_col, 0.15, 1.0).astype(np.float32)
    core_col = np.array([1.0, 0.98, 0.96], dtype=np.float32) * 0.35 + hc * 0.65

    rad_k = 1.15 if is_hero else 1.0
    s_core = float(rng.uniform(0.00060, 0.00085)) * rad_k
    s_inner = float(rng.uniform(0.0056, 0.0082)) * rad_k
    s_outer = float(rng.uniform(0.015, 0.024)) * rad_k
    max_ang = s_outer * 3.6
    rad_ang_unit = float(math.pi / h)
    px_c = (0.5 - math.atan2(sz, sx) / (2.0 * math.pi)) * w - 0.5
    py_c = (0.5 - math.asin(float(np.clip(sy, -1.0, 1.0))) / math.pi) * h - 0.5
    iy0, ix0 = int(round(py_c)), int(round(px_c))
    rad_y = max(2, int(math.ceil(max_ang / rad_ang_unit)))
    cos_lat = max(math.sqrt(max(0.0, 1.0 - sy * sy)), 1e-4)
    half_lon = w // 2 if (cos_lat < 0.08 or max_ang >= cos_lat * math.pi) else min(w // 2, max(2, int(math.ceil((max_ang / cos_lat) / (2.0 * math.pi) * w))))
    ys = np.arange(max(0, iy0 - rad_y), min(h, iy0 + rad_y + 1))
    xs = (np.arange(ix0 - half_lon, ix0 + half_lon + 1)) % w
    lon_p = (0.5 - (xs.astype(np.float32) + 0.5) / w) * np.float32(2.0 * math.pi)
    lat_p = (0.5 - (ys.astype(np.float32) + 0.5) / h) * np.float32(math.pi)
    clat_p = np.cos(lat_p)[:, None]
    dot_p = np.clip(clat_p * np.cos(lon_p)[None, :] * sx + np.sin(lat_p)[:, None] * sy + clat_p * np.sin(lon_p)[None, :] * sz, -1.0, 1.0)
    theta = np.sqrt(np.maximum(0.0, 2.0 * (1.0 - dot_p)))

    core = np.exp(-0.5 * (theta / s_core) ** 2) * (1.45 * amp)
    inner = np.exp(-theta / s_inner) * (0.58 * amp)
    outer = np.exp(-theta / s_outer) * (0.16 * amp)
    canvas[ys[:, None], xs[None, :]] += core[:, :, None] * core_col + (inner + outer)[:, :, None] * hc


def _splat_nebula_beacons(canvas: np.ndarray, preset: dict, rng: np.random.Generator) -> None:
    """Place 12 palette-matched circular jewel beacons inside nebula peaks and flanking clouds."""
    anchors = _pick_nebula_cluster_anchors(rng, preset, 24)
    chosen: list[np.ndarray] = []
    placed = 0
    for cand, tint in anchors:
        if placed >= 12:
            break
        if any(float(np.dot(cand, prev)) > math.cos(0.32) for prev in chosen):
            continue
        chosen.append(cand)
        is_hero = placed < 4
        amp = float(rng.uniform(0.95, 1.30)) if is_hero else float(rng.uniform(0.55, 0.80))
        _splat_beacon(canvas, cand, tint, amp, rng, is_hero)
        placed += 1


def splat_stars(canvas: np.ndarray, preset: dict) -> None:
    """Splat crisp pinpoint stars, nebula-anchored OB clusters, periodic cluster bloom, and jewel beacons."""
    h, w, _ = canvas.shape
    rng = np.random.default_rng(preset["seed"] + 9001)
    gu, gv, gn = make_basis(preset["gal_normal"])
    hero_dir = normalize(np.asarray(preset["amber_dir"], dtype=np.float32))
    star_glow = np.zeros_like(canvas)

    # Fixed sub-pixel sigmas calibrated for 8192x4096 (~1:1 on 1600x900 @ 45 deg) so stars read as crisp
    # ~1-px distant pinpoints instead of 3-6 px blobs, without harsh shimmering under trilinear mipmaps.
    tiers = [
        (preset["stars_dust"], 0.62, 0.34, 0.18, 1.10, 0.0, 1.00, False),
        (preset["stars_mid"], 0.42, 0.38, 1.40, 4.20, 0.0, 0.55, False),
        (preset["stars_bright"], 0.25, 0.44, 4.50, 12.00, 0.0, 0.15, True),
    ]
    rad_ang_unit = float(math.pi / h)
    # Black-hole occlusion runs after splat_stars() using exact ray-traced transmittance.
    bh_center = None
    bh_cos_cut = 2.0

    # Hierarchical OB star-forming clusters nestled directly on warm/cool nebula lobes.
    _splat_nebula_clusters(canvas, star_glow, preset, rng)

    for count, gal_bias, sigma_px, b_min, b_max, spike_prob, dust_depth, add_glow in tiers:
        n_band = int(count * gal_bias)
        n_uni = count - n_band

        z_u = rng.uniform(-1.0, 1.0, size=n_uni).astype(np.float32)
        phi_u = rng.uniform(0.0, 2.0 * math.pi, size=n_uni).astype(np.float32)
        r_u = np.sqrt(np.maximum(0.0, 1.0 - z_u * z_u))
        d_uni = np.stack([r_u * np.cos(phi_u), z_u, r_u * np.sin(phi_u)], axis=-1)

        phi_b = rng.uniform(0.0, 2.0 * math.pi, size=n_band).astype(np.float32)
        lat_b = np.clip(rng.normal(0.0, 0.16, size=n_band).astype(np.float32), -0.9, 0.9)
        cl = np.cos(lat_b)[:, None]
        d_band = cl * (np.cos(phi_b)[:, None] * gu + np.sin(phi_b)[:, None] * gv) + np.sin(lat_b)[:, None] * gn

        dirs = normalize(np.concatenate([d_uni, d_band], axis=0))
        u_arr = 0.5 - np.arctan2(dirs[:, 2], dirs[:, 0]) / (2.0 * math.pi)
        v_arr = 0.5 - np.arcsin(np.clip(dirs[:, 1], -1.0, 1.0)) / math.pi
        px_arr = u_arr * w - 0.5
        py_arr = v_arr * h - 0.5

        colors = blackbody_tint(rng, count)
        # Interstellar extinction + reddening: blue scatters faster than red behind dark dust rifts.
        tau_eff = eval_star_dust_tau(dirs[:, 0], dirs[:, 1], dirs[:, 2], preset) * dust_depth
        colors[:, 0] *= np.exp(-0.55 * tau_eff)
        colors[:, 1] *= np.exp(-0.95 * tau_eff)
        colors[:, 2] *= np.exp(-1.55 * tau_eff)

        mag_u = rng.uniform(0.0, 1.0, size=count).astype(np.float32)
        brights = b_min + (b_max - b_min) * np.power(mag_u, 4.3)
        brights *= (0.85 + 0.35 * np.power(np.clip(dirs @ hero_dir, 0.0, 1.0), 3.0))
        sigma_ang = sigma_px * rad_ang_unit
        inv_2s2 = 0.5 / (sigma_px * sigma_px)

        for i in range(count):
            sx, sy, sz = float(dirs[i, 0]), float(dirs[i, 1]), float(dirs[i, 2])
            if bh_center is not None and (sx * float(bh_center[0]) + sy * float(bh_center[1]) + sz * float(bh_center[2])) > bh_cos_cut:
                continue
            cx = float(px_arr[i])
            cy = float(py_arr[i])
            iy0 = int(round(cy))
            ix0 = int(round(cx))
            if iy0 < 0 or iy0 >= h:
                continue
            do_spike = spike_prob > 0.0 and rng.random() < spike_prob
            cos_lat_i = max(float(math.sqrt(max(0.0, 1.0 - sy * sy))), 1e-4)

            # Fast exact-equivalent local Gaussian for non-polar, non-spiked pinpoint stars.
            if not do_spike and cos_lat_i > 0.22:
                rad_y = max(1, int(math.ceil(sigma_px * 2.8)))
                rad_x = max(1, int(math.ceil((sigma_px / cos_lat_i) * 2.8)))
                y_start = max(0, iy0 - rad_y)
                y_end = min(h, iy0 + rad_y + 1)
                col_raw = np.arange(ix0 - rad_x, ix0 + rad_x + 1)
                xs = col_raw % w
                dy_p = np.arange(y_start, y_end, dtype=np.float32) - cy
                dx_p = (col_raw.astype(np.float32) - cx) * cos_lat_i
                g = np.exp(-inv_2s2 * (dy_p[:, None] * dy_p[:, None] + dx_p[None, :] * dx_p[None, :])) * brights[i]
                patch = g[:, :, None] * colors[i]
                canvas[y_start:y_end, xs] += patch
                if add_glow:
                    star_glow[y_start:y_end, xs] += patch
                continue

            max_ang = sigma_ang * (5.0 if do_spike else 3.0)
            rad_y = max(1, int(math.ceil(max_ang / rad_ang_unit)))
            if cos_lat_i < 0.08 or max_ang >= cos_lat_i * math.pi:
                half_lon_px = w // 2
            else:
                half_lon_px = min(w // 2, max(1, int(math.ceil((max_ang / cos_lat_i) / (2.0 * math.pi) * w))))

            ys = np.arange(max(0, iy0 - rad_y), min(h, iy0 + rad_y + 1))
            xs = (np.arange(ix0 - half_lon_px, ix0 + half_lon_px + 1)) % w
            u_p = (xs.astype(np.float32) + 0.5) / float(w)
            v_p = (ys.astype(np.float32) + 0.5) / float(h)
            lon_p = (0.5 - u_p) * np.float32(2.0 * math.pi)
            lat_p = (0.5 - v_p) * np.float32(math.pi)
            clat_p = np.cos(lat_p)[:, None]
            px_d = clat_p * np.cos(lon_p)[None, :]
            py_d = np.sin(lat_p)[:, None]
            pz_d = clat_p * np.sin(lon_p)[None, :]
            dot_p = np.clip(px_d * sx + py_d * sy + pz_d * sz, -1.0, 1.0)
            ang2 = np.maximum(0.0, 2.0 * (1.0 - dot_p))
            g = np.exp(-0.5 * ang2 / (sigma_ang * sigma_ang)) * brights[i]

            if do_spike:
                if abs(sy) < 0.9:
                    tu_x, tu_y, tu_z = -sz, 0.0, sx
                else:
                    tu_x, tu_y, tu_z = 1.0, 0.0, 0.0
                inv_tu = 1.0 / math.sqrt(tu_x * tu_x + tu_y * tu_y + tu_z * tu_z)
                tu_x, tu_y, tu_z = tu_x * inv_tu, tu_y * inv_tu, tu_z * inv_tu
                tv_x = sy * tu_z - sz * tu_y
                tv_y = sz * tu_x - sx * tu_z
                tv_z = sx * tu_y - sy * tu_x
                du = px_d * tu_x + py_d * tu_y + pz_d * tu_z
                dv = px_d * tv_x + py_d * tv_y + pz_d * tv_z
                # Razor-thin delicate glints instead of thick blurry X-crosses.
                sp_w = sigma_ang * 0.30
                sp_l = sigma_ang * 2.5
                sp1 = np.exp(-0.5 * (dv / sp_w) ** 2) * np.exp(-np.abs(du) / sp_l)
                sp2 = np.exp(-0.5 * (du / sp_w) ** 2) * np.exp(-np.abs(dv) / sp_l)
                g += (sp1 + sp2) * (brights[i] * 0.18)

            patch = g[:, :, None] * colors[i]
            canvas[ys[:, None], xs[None, :]] += patch
            if add_glow:
                star_glow[ys[:, None], xs[None, :]] += patch

    _apply_periodic_star_bloom(canvas, star_glow)
    _splat_nebula_beacons(canvas, preset, rng)


def linear_to_srgb_u8(
    linear: np.ndarray,
    exposure: float,
    contrast: float,
    saturation: float,
) -> np.ndarray:
    x = np.maximum(linear * exposure, 0.0)
    mapped = np.clip((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0)
    # Desaturate in linear space so vivid cores settle into dusty natural astrophotography.
    luma = (0.2126 * mapped[:, :, 0] + 0.7152 * mapped[:, :, 1] + 0.0722 * mapped[:, :, 2])[:, :, None]
    mapped = np.clip(luma + (mapped - luma) * saturation, 0.0, 1.0)
    mapped = np.power(mapped, contrast)
    # Match project/shaders/sunlight.fs pow(x, 2.2) decode convention, bake dark-void readability curve
    # (equivalent to srgb * srgb in float32), and add +-0.5 LSB triangular dithering in row chunks.
    srgb = np.power(np.clip(mapped, 0.0, 1.0), 1.0 / 2.2)
    srgb = srgb * srgb
    h, w, c = srgb.shape
    out = np.empty((h, w, c), dtype=np.uint8)
    rng = np.random.default_rng(1337)
    step = 256
    for y0 in range(0, h, step):
        y1 = min(h, y0 + step)
        dither = (
            rng.random((y1 - y0, w, c), dtype=np.float32)
            - rng.random((y1 - y0, w, c), dtype=np.float32)
        ) * np.float32(0.5 / 255.0)
        out[y0:y1] = np.clip((srgb[y0:y1] + dither) * 255.0 + 0.5, 0.0, 255.0).astype(np.uint8)
    return out


def audit_skybox(img_u8: np.ndarray, preset: dict) -> dict:
    f = img_u8.astype(np.float32)
    h, w, _ = f.shape
    mean_rgb = [round(float(v), 2) for v in f.mean(axis=(0, 1))]
    mean_luma = float(0.2126 * mean_rgb[0] + 0.7152 * mean_rgb[1] + 0.0722 * mean_rgb[2])
    seam_diff = float(np.abs(f[:, 0] - f[:, -1]).mean())

    # Turning-cue asymmetry: hero hemisphere vs. opposite hemisphere color delta.
    hero_d = normalize(np.asarray(preset["amber_dir"], dtype=np.float32))
    dx, dy, dz = dir_grid_chunk(w // 4, h // 4, 0, h // 4)
    small = f[1::4, 1::4]
    dot_h = dx * hero_d[0] + dy * hero_d[1] + dz * hero_d[2]
    front_rgb = small[dot_h > 0.60].mean(axis=0)
    back_rgb = small[dot_h < -0.60].mean(axis=0)
    turn_delta = float(np.linalg.norm(front_rgb - back_rgb))

    # Blackspot audit inside bright hero neighborhood (exclude intentional black-hole shadow disk).
    luma_s = 0.2126 * small[:, :, 0] + 0.7152 * small[:, :, 1] + 0.0722 * small[:, :, 2]
    local_pad = np.pad(luma_s, 3, mode="wrap")
    neigh_avg = (
        local_pad[0:-6, 3:-3] + local_pad[6:, 3:-3]
        + local_pad[3:-3, 0:-6] + local_pad[3:-3, 6:]
    ) * 0.25
    speck_mask = (dot_h > 0.55) & (neigh_avg > 55.0) & (luma_s < neigh_avg * 0.22)
    if preset.get("black_hole") is not None:
        bh_d = normalize(np.asarray(preset["black_hole"]["dir"], dtype=np.float32))
        dot_bh = dx * bh_d[0] + dy * bh_d[1] + dz * bh_d[2]
        speck_mask &= dot_bh < math.cos(preset["black_hole"]["r_shadow"] * 1.18)
    blackspot_pct = float(speck_mask.mean() * 100.0)

    min_turn = 2.0 if preset.get("black_hole") is not None else 3.0
    passed = (
        seam_diff < 2.8
        and 0.4 <= mean_luma <= 30.0
        and turn_delta >= min_turn
        and blackspot_pct < 0.25
    )
    return {
        "meanRgb": mean_rgb,
        "meanLuma": round(mean_luma, 2),
        "seamDiff": round(seam_diff, 3),
        "turnDeltaRgb": round(turn_delta, 2),
        "blackspotPct": round(blackspot_pct, 4),
        "passed": passed,
    }


def write_skybox_obj_and_mtl(
    model_dir: pathlib.Path,
    stem: str,
    png_name: str,
    rings: int = 32,
    sectors: int = 64,
) -> tuple[pathlib.Path, pathlib.Path]:
    """Write a self-contained unit-sphere OBJ + MTL pointing to png_name via standard map_Kd.

    Sphere UV convention matches project/shaders/sunlight.fs env UV mapping 1:1:
        u = 0.5 - atan2(z, x) / (2*pi)
        v = 0.5 - asin(y) / pi
    """
    mtl_path = model_dir / f"{stem}.mtl"
    obj_path = model_dir / f"{stem}.obj"
    mtl_path.write_text(
        f"# Procedural skybox material\n"
        f"newmtl {stem}\n"
        f"Ka 1.000 1.000 1.000\n"
        f"Kd 1.000 1.000 1.000\n"
        f"Ks 0.000 0.000 0.000\n"
        f"d 1.0\n"
        f"illum 0\n"
        f"map_Kd {png_name}\n",
        encoding="utf-8",
    )

    lines = [
        f"# Procedural skybox sphere ({rings}x{sectors})",
        f"mtllib {mtl_path.name}",
        f"o {stem}",
    ]
    for r in range(rings + 1):
        v = r / float(rings)
        lat = (0.5 - v) * math.pi
        cos_lat = math.cos(lat)
        sin_lat = math.sin(lat)
        for s in range(sectors + 1):
            u = s / float(sectors)
            lon = (0.5 - u) * (2.0 * math.pi)
            x = cos_lat * math.cos(lon)
            y = sin_lat
            z = cos_lat * math.sin(lon)
            lines.append(f"v {x:.6f} {y:.6f} {z:.6f}")
            # OBJ vt origin is bottom-left; raylib flips v on load, so 1.0 - v maps top row to +Y pole.
            lines.append(f"vt {u:.6f} {1.0 - v:.6f}")
            # Inward normals so the dome renders cleanly from the origin in external 3D viewers.
            lines.append(f"vn {-x:.6f} {-y:.6f} {-z:.6f}")

    lines.append(f"usemtl {stem}")
    lines.append("s 1")
    stride = sectors + 1
    for r in range(rings):
        for s in range(sectors):
            i0 = r * stride + s + 1
            i1 = i0 + 1
            i2 = (r + 1) * stride + s + 1
            i3 = i2 + 1
            if r > 0:
                lines.append(f"f {i0}/{i0}/{i0} {i1}/{i1}/{i1} {i2}/{i2}/{i2}")
            if r < rings - 1:
                lines.append(f"f {i1}/{i1}/{i1} {i3}/{i3}/{i3} {i2}/{i2}/{i2}")

    obj_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return obj_path, mtl_path


def generate_skybox(
    preset: dict,
    width: int,
    height: int,
    model_dir: pathlib.Path,
    stem: str,
    exposure_scale: float,
    saturation: float,
    export_obj: bool,
) -> dict:
    t0 = time.perf_counter()
    canvas = np.zeros((height, width, 3), dtype=np.float32)
    chunk_h = 32
    for y0 in range(0, height, chunk_h):
        y1 = min(height, y0 + chunk_h)
        dx, dy, dz = dir_grid_chunk(width, height, y0, y1)
        canvas[y0:y1] = eval_chunk(dx, dy, dz, preset)
    splat_stars(canvas, preset)
    if preset.get("black_hole") is not None:
        apply_gravitational_lens(canvas, preset["black_hole"])
    img_u8 = linear_to_srgb_u8(canvas, preset["exposure"] * exposure_scale, preset["contrast"], saturation)
    audit = audit_skybox(img_u8, preset)

    model_dir.mkdir(parents=True, exist_ok=True)
    png_path = model_dir / f"{stem}.png"
    Image.fromarray(img_u8, mode="RGB").save(png_path)
    obj_rel = None
    mtl_rel = None
    if export_obj:
        obj_path, mtl_path = write_skybox_obj_and_mtl(model_dir, stem, png_path.name)
        obj_rel = f"{stem}/{obj_path.name}"
        mtl_rel = f"{stem}/{mtl_path.name}"
    digest = hashlib.sha256(png_path.read_bytes()).hexdigest()
    dt = time.perf_counter() - t0
    status = "PASS" if audit["passed"] else "WARN"
    print(
        f"[{status}] {stem:44s} seed={preset['seed']} arch={preset['archetype']:15s} "
        f"luma={audit['meanLuma']:5.1f} seam={audit['seamDiff']:.2f} "
        f"turn={audit['turnDeltaRgb']:5.1f} spots={audit['blackspotPct']:.3f}% {dt:.1f}s"
    )
    return {
        "id": stem,
        "file": f"{stem}/{png_path.name}",
        "obj": obj_rel,
        "mtl": mtl_rel,
        "seed": preset["seed"],
        "palette": preset["palette"],
        "archetype": preset["archetype"],
        "width": width,
        "height": height,
        "exposureScale": exposure_scale,
        "saturation": saturation,
        "sha256": digest,
        "heroDir": [round(x, 4) for x in preset["amber_dir"]],
        "galNormal": [round(x, 4) for x in preset["gal_normal"]],
        "audit": audit,
    }


def resolve_seed_list(args: argparse.Namespace) -> list[tuple[int, int | None, str | None]]:
    explicit_arch = args.archetype if args.archetype else None
    if args.seeds:
        parsed = [int(tok.strip()) for tok in args.seeds.split(",") if tok.strip()]
        return [(s, None, explicit_arch) for s in parsed]
    seed_rng = np.random.default_rng(args.seed)
    # Fixed balanced mix across the 10-skybox batch (3 milky_way, 3 nebula_pillars, 2 supernova_shell, 2 black_hole).
    cycle = [
        "milky_way", "nebula_pillars", "supernova_shell", "black_hole",
        "milky_way", "nebula_pillars", "supernova_shell", "black_hole",
        "nebula_pillars", "milky_way",
    ]
    items: list[tuple[int, int | None, str | None]] = []
    for idx in range(args.count):
        item_seed = int(seed_rng.integers(1000, 999999))
        pal_idx = idx if args.distinct_palettes else None
        arch = explicit_arch if explicit_arch is not None else (cycle[idx % len(cycle)] if args.distinct_palettes else None)
        items.append((item_seed, pal_idx, arch))
    return items


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Generate seed-driven 3D procedural space skyboxes.")
    parser.add_argument("--count", type=int, default=10, help="Number of skyboxes to generate (default: 10).")
    parser.add_argument("--seed", type=int, default=1337, help="Master seed for batch generation (default: 1337).")
    parser.add_argument("--seeds", type=str, default="", help="Comma-separated explicit seeds (overrides --count/--seed).")
    parser.add_argument("--archetype", type=str, default="", choices=["", *ARCHETYPES], help="Force one archetype instead of cycling all 4.")
    parser.add_argument("--exposure-scale", type=float, default=0.48, help="Global exposure multiplier for tint=1.0 runtime (default: 0.48).")
    parser.add_argument("--saturation", type=float, default=0.62, help="Linear color saturation 0..1+ (default: 0.62; offsets baked srgb*srgb chroma).")
    parser.add_argument("--width", type=int, default=8192, help="Output panorama width (default: 8192).")
    parser.add_argument("--height", type=int, default=4096, help="Output panorama height (default: 4096).")
    parser.add_argument("--out", type=str, default="../scratch/model-qc/skybox", help="Output directory.")
    parser.add_argument("--no-obj", dest="export_obj", action="store_false", help="Write PNG only without .obj/.mtl wrappers.")
    parser.add_argument("--no-distinct-palettes", dest="distinct_palettes", action="store_false", help="Pick palettes and archetypes purely randomly.")
    parser.set_defaults(distinct_palettes=True, export_obj=True)
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    out_dir = pathlib.Path(args.out)
    items = resolve_seed_list(args)
    entries: list[dict] = []
    failed = 0
    for idx, (item_seed, pal_idx, arch) in enumerate(items, start=1):
        preset = build_preset(item_seed, pal_idx, arch)
        stem = f"skybox_{idx:02d}_{preset['archetype']}_{preset['palette']}_{item_seed}"
        entry = generate_skybox(
            preset,
            args.width,
            args.height,
            out_dir / stem,
            stem,
            args.exposure_scale,
            args.saturation,
            args.export_obj,
        )
        entries.append(entry)
        if not entry["audit"]["passed"]:
            failed += 1

    manifest_path = out_dir / "manifest.json"
    manifest = {
        "masterSeed": args.seed,
        "count": len(entries),
        "width": args.width,
        "height": args.height,
        "exposureScale": args.exposure_scale,
        "saturation": args.saturation,
        "skyboxes": entries,
    }
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"[MANIFEST] {manifest_path} ({len(entries)} skyboxes, warnings={failed})")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
