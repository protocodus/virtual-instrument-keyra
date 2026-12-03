#!/usr/bin/env python3
"""Offline 2D Kirchhoff FEM/variational modal solver for Keyra's five ribbed,
tapered, wing-shaped/cutoff piano soundboards.

Solves the continuous 2D orthotropic Kirchhoff plate bending eigenvalue problem:
    nabla . nabla : (D(x,y) nabla nabla w) = omega^2 rho_h(x,y) w
with:
  - Wing-shaped grand soundboard contours (straight bass spine & belly rail,
    S-curved treble bentside, rounded tail) and diagonal-cutoff upright board,
  - Rotated orthotropic spruce stiffness tensor (Sitka / Alpine spruce),
  - Tapered plate thickness (thicker along treble bridge, thinner on bass apron),
  - Discrete cross-grain spruce ribs (forming rib-bay waveguides above ~1 kHz),
  - Separate curved treble bridge and cantilevered bass bridge (16 bridge points:
    points 0..11 treble bridge, points 12..15 bass bridge),
  - Exact 2D Rayleigh surface radiation integral for all 5 microphone pairs
    (direct, floor image, and 3 lid angles) + half-space far-field power.

Generates Source/DSP/RibbedBoardData.h (C++17, zero allocations).
"""
from __future__ import annotations

import math
import time
from dataclasses import dataclass
from pathlib import Path

import numpy as np
import scipy.sparse as sp
import scipy.sparse.linalg as spla

ROOT = Path(__file__).resolve().parents[1]
OUT_HEADER = ROOT / "Source/DSP/RibbedBoardData.h"

PI = math.pi
SOUND_SPEED = 343.0
AIR_DENSITY = 1.2
MAX_MODES = 224
MODES_TOP = 2600.0
POINTS = 16
TREBLE_POINTS = 12
BASS_POINTS = 4
LID_STOPS = 3
LID_ANGLES = (0.0, 14.0 * PI / 180.0, 38.0 * PI / 180.0)
BRIDGE_WAVE = 16.3
BOARD_LOW_DAMP = 0.08
BOARD_DAMP_KNEE = 180.0
KEYBOARD_WIDTH = 1.23


@dataclass(frozen=True)
class BodySpec:
    name: str
    upright: bool
    board_x: float
    board_y: float
    plain_key: int
    treble_end: tuple[float, float]
    bass_split: tuple[float, float]
    bass_bridge_hi: tuple[float, float]
    bass_bridge_lo: tuple[float, float]
    dipole_hz: float
    # Orthotropic spruce plate properties
    grain_deg: float          # spruce grain angle from x-axis
    spruce_rho: float         # kg/m^3
    e_long: float             # Pa along grain
    e_cross: float            # Pa across grain
    g_shear: float            # Pa in-plane shear
    nu_lc: float              # major Poisson ratio
    h_treble_mm: float        # thickness near treble bridge
    h_bass_mm: float          # thickness on bass apron / rim
    # Ribs perpendicular to spruce grain
    rib_count: int
    rib_width_m: float
    rib_height_mm: float
    rib_e: float              # spruce rib E (Pa)
    # Bridge maple beam
    bridge_mass_kg_m: float
    bridge_width_m: float
    bridge_stiff_nm2: float
    # Rim rotational stiffness factor (0 = hinged, 1 = stiffly clamped)
    rim_clamp: float
    # Base viscoelastic loss factor
    board_loss: float
    # Tail width fraction (grands)
    tail_frac: float


SPECS: tuple[BodySpec, ...] = (
    BodySpec(
        name="concertGrand",
        upright=False,
        board_x=1.45,
        board_y=1.55,
        plain_key=20,
        treble_end=(0.86, 0.10),
        bass_split=(0.38, 0.66),
        bass_bridge_hi=(0.43, 0.50),
        bass_bridge_lo=(0.22, 0.80),
        dipole_hz=50.0,
        grain_deg=38.0,
        spruce_rho=1220.0,       # effective spruce + varnish + rib/bridge/air-loaded mass density
        e_long=23.2e9,
        e_cross=1.70e9,
        g_shear=1.41e9,
        nu_lc=0.42,
        h_treble_mm=11.8,       # gentle realistic soundboard crown/taper
        h_bass_mm=9.8,
        rib_count=14,
        rib_width_m=0.022,
        rib_height_mm=12.0,
        rib_e=19.8e9,
        bridge_mass_kg_m=1.60,
        bridge_width_m=0.036,
        bridge_stiff_nm2=640.0,
        rim_clamp=0.22,
        board_loss=0.025,
        tail_frac=0.56,
    ),
    BodySpec(
        name="parlorGrand",
        upright=False,
        board_x=1.42,
        board_y=1.12,
        plain_key=26,
        treble_end=(0.86, 0.11),
        bass_split=(0.36, 0.64),
        bass_bridge_hi=(0.40, 0.48),
        bass_bridge_lo=(0.20, 0.82),
        dipole_hz=65.0,
        grain_deg=40.0,
        spruce_rho=1320.0,
        e_long=19.5e9,
        e_cross=1.45e9,
        g_shear=1.25e9,
        nu_lc=0.42,
        h_treble_mm=10.2,
        h_bass_mm=8.4,
        rib_count=11,
        rib_width_m=0.021,
        rib_height_mm=10.4,
        rib_e=17.5e9,
        bridge_mass_kg_m=1.65,
        bridge_width_m=0.034,
        bridge_stiff_nm2=620.0,
        rim_clamp=0.50,          # stiffer parlor belly/case clamping preserves f1=55.6 Hz (A1 lone-mode coupling) with lighter effective board+rib mass
        board_loss=0.031,
        tail_frac=0.54,
    ),
    BodySpec(
        name="babyGrand",
        upright=False,
        board_x=1.40,
        board_y=0.86,
        plain_key=28,
        treble_end=(0.86, 0.13),
        bass_split=(0.34, 0.65),
        bass_bridge_hi=(0.38, 0.48),
        bass_bridge_lo=(0.18, 0.84),
        dipole_hz=80.0,
        grain_deg=42.0,
        spruce_rho=1280.0,
        e_long=16.8e9,
        e_cross=1.30e9,
        g_shear=1.10e9,
        nu_lc=0.42,
        h_treble_mm=9.5,
        h_bass_mm=7.9,
        rib_count=10,
        rib_width_m=0.020,
        rib_height_mm=9.6,
        rib_e=15.4e9,
        bridge_mass_kg_m=1.50,
        bridge_width_m=0.032,
        bridge_stiff_nm2=510.0,
        rim_clamp=0.16,
        board_loss=0.031,
        tail_frac=0.53,
    ),
    BodySpec(
        name="upright",
        upright=True,
        board_x=1.40,
        board_y=0.95,
        plain_key=30,
        treble_end=(0.84, 0.80),
        bass_split=(0.34, 0.36),
        bass_bridge_hi=(0.28, 0.46),
        bass_bridge_lo=(0.14, 0.22),
        dipole_hz=90.0,
        grain_deg=-34.0,
        spruce_rho=1420.0,
        e_long=21.2e9,
        e_cross=1.60e9,
        g_shear=1.38e9,
        nu_lc=0.42,
        h_treble_mm=10.1,
        h_bass_mm=8.4,
        rib_count=11,
        rib_width_m=0.022,
        rib_height_mm=10.6,
        rib_e=19.2e9,
        bridge_mass_kg_m=1.90,
        bridge_width_m=0.038,
        bridge_stiff_nm2=740.0,
        rim_clamp=0.16,
        board_loss=0.027,
        tail_frac=1.0,
    ),
    BodySpec(
        name="studioGrand",
        upright=False,
        board_x=1.43,
        board_y=1.22,
        plain_key=26,
        treble_end=(0.86, 0.11),
        bass_split=(0.36, 0.64),
        bass_bridge_hi=(0.41, 0.49),
        bass_bridge_lo=(0.20, 0.82),
        dipole_hz=62.0,
        grain_deg=38.0,
        spruce_rho=1280.0,
        e_long=19.0e9,
        e_cross=1.40e9,
        g_shear=1.20e9,
        nu_lc=0.42,
        h_treble_mm=10.0,
        h_bass_mm=8.2,
        rib_count=13,
        rib_width_m=0.022,
        rib_height_mm=10.4,
        rib_e=17.0e9,
        bridge_mass_kg_m=1.60,
        bridge_width_m=0.036,
        bridge_stiff_nm2=600.0,
        rim_clamp=0.16,
        board_loss=0.026,
        tail_frac=0.54,
    ),
    BodySpec(
        name="cimbalom",
        upright=False,
        board_x=1.38,
        board_y=0.72,
        plain_key=14,
        treble_end=(0.86, 0.14),
        bass_split=(0.35, 0.65),
        bass_bridge_hi=(0.40, 0.48),
        bass_bridge_lo=(0.18, 0.84),
        dipole_hz=110.0,
        grain_deg=24.0,
        spruce_rho=1150.0,
        e_long=18.0e9,
        e_cross=1.35e9,
        g_shear=1.15e9,
        nu_lc=0.42,
        h_treble_mm=6.2,
        h_bass_mm=5.4,
        rib_count=7,
        rib_width_m=0.016,
        rib_height_mm=7.5,
        rib_e=15.0e9,
        bridge_mass_kg_m=0.28,
        bridge_width_m=0.018,
        bridge_stiff_nm2=180.0,
        rim_clamp=0.22,
        board_loss=0.022,
        tail_frac=0.68,
    ),
)


def rotate_stiffness(d_l: float, d_c: float, d_lc: float, d_s: float, theta_rad: float) -> np.ndarray:
    """Return 3x3 symmetric bending stiffness matrix [D11, D12, D16; D12, D22, D26; D16, D26, D66]
    relating [w_xx, w_yy, 2 w_xy]^T to moments [M_x, M_y, M_xy]^T in board (x, y) coords."""
    c = math.cos(theta_rad)
    s = math.sin(theta_rad)
    c2, s2 = c * c, s * s
    c3, s3 = c2 * c, s2 * s
    c4, s4 = c2 * c2, s2 * s2
    # Voigt engineering strain transformation for curvatures [exx, eyy, 2*exy]
    # In material frame:
    q11, q22, q12, q66 = d_l, d_c, d_lc, d_s
    d11 = q11 * c4 + 2.0 * (q12 + 2.0 * q66) * s2 * c2 + q22 * s4
    d22 = q11 * s4 + 2.0 * (q12 + 2.0 * q66) * s2 * c2 + q22 * c4
    d12 = (q11 + q22 - 4.0 * q66) * s2 * c2 + q12 * (s4 + c4)
    d66 = (q11 + q22 - 2.0 * q12 - 2.0 * q66) * s2 * c2 + q66 * (s4 + c4)
    d16 = (q11 - q12 - 2.0 * q66) * s * c3 + (q12 - q22 + 2.0 * q66) * s3 * c
    d26 = (q11 - q12 - 2.0 * q66) * s3 * c + (q12 - q22 + 2.0 * q66) * s * c3
    return np.array([[d11, d12, d16], [d12, d22, d26], [d16, d26, d66]], dtype=np.float64)


def bridge_points_xy(spec: BodySpec) -> tuple[np.ndarray, np.ndarray]:
    """Return 16 (x, y) bridge coordinates in metres:
    0..11 curved treble bridge (C8 -> plain/wound break),
    12..15 cantilevered bass bridge (highest wound -> A0)."""
    X, Y = spec.board_x, spec.board_y
    bx = np.zeros(POINTS, dtype=np.float64)
    by = np.zeros(POINTS, dtype=np.float64)
    for p in range(TREBLE_POINTS):
        s = p / (TREBLE_POINTS - 1.0)
        if not spec.upright:
            # S-curved treble bridge bending slightly toward the center waist
            curve = 0.045 * math.sin(PI * s)
            fx = spec.treble_end[0] + (spec.bass_split[0] - spec.treble_end[0]) * s - curve
            fy = spec.treble_end[1] + (spec.bass_split[1] - spec.treble_end[1]) * (s ** 0.90)
        else:
            fx = spec.treble_end[0] + (spec.bass_split[0] - spec.treble_end[0]) * s
            fy = spec.treble_end[1] + (spec.bass_split[1] - spec.treble_end[1]) * s
        bx[p] = X * fx
        by[p] = Y * fy
    for p in range(BASS_POINTS):
        s = p / (BASS_POINTS - 1.0)
        fx = spec.bass_bridge_hi[0] + (spec.bass_bridge_lo[0] - spec.bass_bridge_hi[0]) * s
        fy = spec.bass_bridge_hi[1] + (spec.bass_bridge_lo[1] - spec.bass_bridge_hi[1]) * s
        bx[TREBLE_POINTS + p] = X * fx
        by[TREBLE_POINTS + p] = Y * fy
    return bx, by


def active_mask(spec: BodySpec, x: np.ndarray, y: np.ndarray) -> np.ndarray:
    """Boolean mask of active soundboard area Omega."""
    X, Y = spec.board_x, spec.board_y
    nx = x / X
    ny = y / Y
    if not spec.upright:
        # Grand wing: spine at x=0, belly rail at y=0, S-curved bentside on treble, rounded tail at y=Y
        # Bentside width narrows smoothly from 1.0 at ny=0 to tail_frac at ny=0.82, then rounds to tail
        waist = 0.5 - 0.5 * np.cos(PI * np.clip((ny - 0.06) / 0.72, 0.0, 1.0))
        x_bentside = 1.0 - (1.0 - spec.tail_frac) * waist
        # Rounded tail cap for ny > 0.78
        xc = 0.5 * spec.tail_frac
        yc = 0.78
        rx = 0.5 * spec.tail_frac
        ry = 0.22
        in_tail = (ny <= yc) | (((nx - xc) / rx) ** 2 + ((ny - yc) / ry) ** 2 <= 1.0)
        return (nx > 0.02) & (nx < x_bentside - 0.02) & (ny > 0.02) & (ny < 0.98) & in_tail
    else:
        # Upright: rectangle with clamped diagonal bass-top and treble-bottom cutoff bars
        # Cutoffs leave diagonal parallelogram holding both treble (0.84, 0.80) and bass (0.14, 0.22) bridges
        not_bass_top = (ny - 0.52) < 1.15 * nx + 0.08
        not_treble_bot = ny > 0.72 * (nx - 0.42)
        return (nx > 0.02) & (nx < 0.98) & (ny > 0.02) & (ny < 0.98) & not_bass_top & not_treble_bot


def solve_board(spec: BodySpec) -> dict:
    t0 = time.perf_counter()
    # Grid resolution: ~46 x 50 gives ~1400-1800 active nodes, plenty for modes < 2.6 kHz
    nx_pts = 46
    ny_pts = 50 if not spec.upright else 42
    hx = spec.board_x / (nx_pts + 1)
    hy = spec.board_y / (ny_pts + 1)
    xs = (np.arange(nx_pts) + 1.0) * hx
    ys = (np.arange(ny_pts) + 1.0) * hy
    gx, gy = np.meshgrid(xs, ys, indexing="ij")  # shape (nx_pts, ny_pts)

    omega = active_mask(spec, gx, gy)
    node_id = np.full((nx_pts, ny_pts), -1, dtype=np.int32)
    active_coords = np.argwhere(omega)
    ndof = len(active_coords)
    for idx, (ix, iy) in enumerate(active_coords):
        node_id[ix, iy] = idx

    # Spatially varying spruce thickness (mm -> m): thicker along treble bridge, thinner on bass apron
    bx_pts, by_pts = bridge_points_xy(spec)
    # Distance to treble bridge
    d_treble = np.full((nx_pts, ny_pts), 1e9)
    for p in range(TREBLE_POINTS):
        d = np.hypot(gx - bx_pts[p], gy - by_pts[p])
        d_treble = np.minimum(d_treble, d)
    t_blend = np.exp(- (d_treble / (0.38 * spec.board_y)) ** 2)
    h_plate = (spec.h_bass_mm + (spec.h_treble_mm - spec.h_bass_mm) * t_blend) * 1e-3

    # Base orthotropic spruce bending stiffness
    nu_cl = spec.nu_lc * (spec.e_cross / spec.e_long)
    denom = 1.0 - spec.nu_lc * nu_cl
    theta = math.radians(spec.grain_deg)
    ux, uy = math.cos(theta), math.sin(theta)       # along grain
    vx, vy = -math.sin(theta), math.cos(theta)     # perpendicular to grain (rib direction!)

    h3 = (h_plate ** 3) / (12.0 * denom)
    d_l = spec.e_long * h3
    d_c = spec.e_cross * h3
    d_lc = spec.nu_lc * spec.e_cross * h3
    d_s = spec.g_shear * (h_plate ** 3) / 12.0 * denom
    areal_mass = spec.spruce_rho * h_plate

    # Rib array running along (vx, vy), spaced across (ux, uy)
    proj_u = gx * ux + gy * uy
    active_u = proj_u[omega]
    u_min, u_max = float(active_u.min()), float(active_u.max())
    rib_positions = np.linspace(u_min + 0.06, u_max - 0.06, spec.rib_count)
    rib_sigma = max(0.5 * spec.rib_width_m, 0.55 * max(hx, hy))
    rib_d_add = np.zeros((nx_pts, ny_pts), dtype=np.float64)
    rib_m_add = np.zeros((nx_pts, ny_pts), dtype=np.float64)
    # Taper ribs near board boundary
    # Approximate distance to rim via smooth envelope
    proj_v = gx * vx + gy * vy
    v_vals = proj_v[omega]
    v_mid = 0.5 * (float(v_vals.min()) + float(v_vals.max()))
    v_half = 0.5 * (float(v_vals.max()) - float(v_vals.min())) + 1e-6
    rib_taper = np.clip(1.0 - 0.65 * ((proj_v - v_mid) / v_half) ** 4, 0.30, 1.0)
    # Effective bending stiffness per unit rib-spacing smeared over Gaussian strip
    h_rib_eff = (spec.rib_height_mm * 1e-3) * rib_taper
    i_rib_strip = (spec.rib_width_m * (h_rib_eff ** 3) / 12.0 +
                   spec.rib_width_m * h_rib_eff * ((0.5 * h_rib_eff + 0.5 * h_plate) ** 2))
    rib_norm = spec.rib_width_m / (math.sqrt(2.0 * PI) * rib_sigma)
    for ur in rib_positions:
        g = np.exp(-0.5 * ((proj_u - ur) / rib_sigma) ** 2) * rib_norm
        # Rib runs in v-direction (cross-grain), so it stiffens cross-grain bending d_c!
        rib_d_add += g * (spec.rib_e * i_rib_strip / spec.rib_width_m)
        rib_m_add += g * (spec.spruce_rho * h_rib_eff)

    d_c_eff = d_c + rib_d_add
    areal_mass_eff = areal_mass + rib_m_add

    # Maple bridges: add localized isotropic stiffness & mass along treble and bass bridge paths
    bridge_sigma = max(0.5 * spec.bridge_width_m, 0.6 * max(hx, hy))
    bridge_norm = spec.bridge_width_m / (math.sqrt(2.0 * PI) * bridge_sigma)
    bridge_d = np.zeros((nx_pts, ny_pts), dtype=np.float64)
    bridge_m = np.zeros((nx_pts, ny_pts), dtype=np.float64)

    def add_bridge_segment(p0: int, p1: int) -> None:
        nonlocal bridge_d, bridge_m
        x0, y0 = bx_pts[p0], by_pts[p0]
        x1, y1 = bx_pts[p1], by_pts[p1]
        dx, dy = x1 - x0, y1 - y0
        seg_len2 = dx * dx + dy * dy + 1e-12
        t = np.clip(((gx - x0) * dx + (gy - y0) * dy) / seg_len2, 0.0, 1.0)
        dist = np.hypot(gx - (x0 + t * dx), gy - (y0 + t * dy))
        g = np.exp(-0.5 * (dist / bridge_sigma) ** 2) * bridge_norm
        bridge_d = np.maximum(bridge_d, g * (spec.bridge_stiff_nm2 / spec.bridge_width_m))
        bridge_m = np.maximum(bridge_m, g * (spec.bridge_mass_kg_m / spec.bridge_width_m))

    for p in range(TREBLE_POINTS - 1):
        add_bridge_segment(p, p + 1)
    for p in range(TREBLE_POINTS, POINTS - 1):
        add_bridge_segment(p, p + 1)

    areal_mass_eff = areal_mass_eff + bridge_m

    # Assemble variational stiffness matrix K = sum B^T D B dA
    # Curvature operators at every active node (ix, iy):
    # w_xx = (w[ix+1,iy] - 2 w[ix,iy] + w[ix-1,iy]) / hx^2
    # w_yy = (w[ix,iy+1] - 2 w[ix,iy] + w[ix,iy-1]) / hy^2
    # w_xy = (w[ix+1,iy+1] - w[ix+1,iy-1] - w[ix-1,iy+1] + w[ix-1,iy-1]) / (4 hx hy)
    # Boundary conditions: w = 0 outside omega; rotational clamping at boundary adds
    # spring penalty k_rot * (w_interior / h)^2 proportional to rim_clamp.
    rows: list[int] = []
    cols: list[int] = []
    vals: list[float] = []
    cell_area = hx * hy
    inv_hx2 = 1.0 / (hx * hx)
    inv_hy2 = 1.0 / (hy * hy)
    inv_4hxhy = 1.0 / (4.0 * hx * hy)

    # Precompute rotated D matrix at every active node
    for ix, iy in active_coords:
        d_mat = rotate_stiffness(
            d_l[ix, iy], d_c_eff[ix, iy], d_lc[ix, iy], d_s[ix, iy], theta
        )
        bd = bridge_d[ix, iy]
        if bd > 0.0:
            d_mat[0, 0] += bd
            d_mat[1, 1] += bd
            d_mat[0, 1] += 0.3 * bd
            d_mat[1, 0] += 0.3 * bd
            d_mat[2, 2] += 0.35 * bd

        # Build sparse curvature rows for w_xx, w_yy, 2*w_xy at (ix, iy)
        def add_term(row_dict: dict[int, float], jx: int, jy: int, coeff: float) -> None:
            if 0 <= jx < nx_pts and 0 <= jy < ny_pts:
                nid = int(node_id[jx, jy])
                if nid >= 0:
                    row_dict[nid] = row_dict.get(nid, 0.0) + coeff

        r_xx: dict[int, float] = {}
        add_term(r_xx, ix - 1, iy, inv_hx2)
        add_term(r_xx, ix, iy, -2.0 * inv_hx2)
        add_term(r_xx, ix + 1, iy, inv_hx2)

        r_yy: dict[int, float] = {}
        add_term(r_yy, ix, iy - 1, inv_hy2)
        add_term(r_yy, ix, iy, -2.0 * inv_hy2)
        add_term(r_yy, ix, iy + 1, inv_hy2)

        r_2xy: dict[int, float] = {}
        add_term(r_2xy, ix + 1, iy + 1, 2.0 * inv_4hxhy)
        add_term(r_2xy, ix + 1, iy - 1, -2.0 * inv_4hxhy)
        add_term(r_2xy, ix - 1, iy + 1, -2.0 * inv_4hxhy)
        add_term(r_2xy, ix - 1, iy - 1, 2.0 * inv_4hxhy)

        # Collect unique DOFs in stencil
        stencil_dofs = sorted(set(r_xx) | set(r_yy) | set(r_2xy))
        b_mat = np.zeros((3, len(stencil_dofs)), dtype=np.float64)
        for col_i, dof in enumerate(stencil_dofs):
            b_mat[0, col_i] = r_xx.get(dof, 0.0)
            b_mat[1, col_i] = r_yy.get(dof, 0.0)
            b_mat[2, col_i] = r_2xy.get(dof, 0.0)

        ke = (b_mat.T @ d_mat @ b_mat) * cell_area

        # Boundary rotational clamping spring when neighbor is outside Omega
        d_iso = math.sqrt(d_mat[0, 0] * d_mat[1, 1])
        c_nid = int(node_id[ix, iy])
        for dx_n, dy_n, h_n in ((-1, 0, hx), (1, 0, hx), (0, -1, hy), (0, 1, hy)):
            jx, jy = ix + dx_n, iy + dy_n
            inside = (0 <= jx < nx_pts and 0 <= jy < ny_pts and node_id[jx, jy] >= 0)
            if not inside:
                # Rotational spring energy ~ rim_clamp * D / h^4 * area
                k_clamp = spec.rim_clamp * 2.2 * d_iso / (h_n ** 4) * cell_area
                idx_c = stencil_dofs.index(c_nid)
                ke[idx_c, idx_c] += k_clamp

        for a_i, dof_a in enumerate(stencil_dofs):
            for b_i, dof_b in enumerate(stencil_dofs):
                v = ke[a_i, b_i]
                if v != 0.0:
                    rows.append(dof_a)
                    cols.append(dof_b)
                    vals.append(v)

    k_mat = sp.coo_matrix((vals, (rows, cols)), shape=(ndof, ndof)).tocsc()
    k_mat = 0.5 * (k_mat + k_mat.T)
    m_diag = np.array([areal_mass_eff[ix, iy] * cell_area for ix, iy in active_coords], dtype=np.float64)
    m_mat = sp.diags(m_diag, format="csc")

    # Solve lowest MAX_MODES + 8 eigenmodes using shift-invert eigsh
    k_req = min(MAX_MODES + 8, ndof - 2)
    eigvals, eigvecs = spla.eigsh(k_mat, k=k_req, M=m_mat, sigma=-1.0, which="LM")
    order = np.argsort(eigvals)
    eigvals = eigvals[order]
    eigvecs = eigvecs[:, order]

    freqs = np.sqrt(np.maximum(eigvals, 0.0)) / (2.0 * PI)
    keep = np.where((freqs > 5.0) & (freqs < MODES_TOP))[0][:MAX_MODES]
    n_modes = len(keep)
    freqs = freqs[keep]
    # Mass-normalize phi_k so sum_cells phi_k^2 * rho_h * dA = 1
    phis = np.zeros((n_modes, nx_pts, ny_pts), dtype=np.float64)
    for m_idx, ev_idx in enumerate(keep):
        v = eigvecs[:, ev_idx]
        norm_m = math.sqrt(float(np.sum((v * v) * m_diag)))
        v = v / norm_m
        # Deterministic sign convention (positive at strongest antinode)
        if v[int(np.argmax(np.abs(v)))] < 0.0:
            v = -v
        for dof, (ix, iy) in enumerate(active_coords):
            phis[m_idx, ix, iy] = v[dof]

    # Bilinear interpolation helper on grid (0 outside Omega)
    def sample_phis(px: float, py: float) -> np.ndarray:
        fx = px / hx - 1.0
        fy = py / hy - 1.0
        ix0 = int(math.floor(fx))
        iy0 = int(math.floor(fy))
        tx = fx - ix0
        ty = fy - iy0
        out = np.zeros(n_modes, dtype=np.float64)
        for dx_i, wx in ((0, 1.0 - tx), (1, tx)):
            ix = ix0 + dx_i
            if 0 <= ix < nx_pts:
                for dy_i, wy in ((0, 1.0 - ty), (1, ty)):
                    iy = iy0 + dy_i
                    if 0 <= iy < ny_pts:
                        out += (wx * wy) * phis[:, ix, iy]
        return out

    # Bridge-beam averaged mode shapes at all 16 bridge points
    mode_in = np.zeros((POINTS, n_modes), dtype=np.float64)
    # Pre-sample treble bridge densely for wavelength averaging
    treble_s = np.linspace(0.0, TREBLE_POINTS - 1.0, 96)
    treble_xy = np.array([
        (
            np.interp(s, np.arange(TREBLE_POINTS), bx_pts[:TREBLE_POINTS]),
            np.interp(s, np.arange(TREBLE_POINTS), by_pts[:TREBLE_POINTS]),
        )
        for s in treble_s
    ])
    treble_phis = np.array([sample_phis(px, py) for px, py in treble_xy])  # (96, n_modes)
    ds_treble = float(np.mean(np.hypot(np.diff(bx_pts[:TREBLE_POINTS]), np.diff(by_pts[:TREBLE_POINTS]))))

    for k in range(n_modes):
        wk = 2.0 * PI * freqs[k]
        half_pts = 0.25 * BRIDGE_WAVE / math.sqrt(freqs[k]) / max(ds_treble, 1e-4)
        for p in range(TREBLE_POINTS):
            if half_pts < 0.25:
                val = float(sample_phis(bx_pts[p], by_pts[p])[k])
            else:
                s_min = max(0.0, p - half_pts)
                s_max = min(TREBLE_POINTS - 1.0, p + half_pts)
                # Hann-weighted average along treble bridge
                mask_s = (treble_s >= s_min) & (treble_s <= s_max)
                if not np.any(mask_s):
                    val = float(sample_phis(bx_pts[p], by_pts[p])[k])
                else:
                    u = (treble_s[mask_s] - p) / max(half_pts, 1e-6)
                    w = 0.5 + 0.5 * np.cos(PI * np.clip(u, -1.0, 1.0))
                    val = float(np.sum(w * treble_phis[mask_s, k]) / np.sum(w))
            mode_in[p, k] = val / wk
        for p in range(TREBLE_POINTS, POINTS):
            mode_in[p, k] = float(sample_phis(bx_pts[p], by_pts[p])[k]) / wk

    # Rim / edge slope & area heave
    mode_heave = np.zeros(n_modes, dtype=np.float64)
    mode_edge = np.zeros((POINTS, n_modes), dtype=np.float64)
    area_omega = float(np.sum(omega)) * cell_area
    margin_x = 0.5 * (spec.board_x - KEYBOARD_WIDTH)
    for k in range(n_modes):
        wk = 2.0 * PI * freqs[k]
        mode_heave[k] = float(np.sum(phis[k]) * cell_area / max(area_omega, 1e-6)) / wk
        edge_y = spec.board_y * 0.94 if spec.treble_end[1] > 0.5 else spec.board_y * 0.06
        sign_y = -1.0 if spec.treble_end[1] > 0.5 else 1.0
        for p in range(POINTS):
            px = margin_x + (KEYBOARD_WIDTH * p / (POINTS - 1.0))
            # Finite difference normal slope near belly rail / top rim
            p_a = sample_phis(px, edge_y)[k]
            p_b = sample_phis(px, edge_y + sign_y * 0.04)[k]
            mode_edge[p, k] = ((p_b - p_a) / 0.04) / wk

    # Representative plate point impedance along the bridge (from median D and rho*h)
    d_eff_geo = np.sqrt(d_l[omega] * d_c_eff[omega])
    inf_vals = 8.0 * np.sqrt(d_eff_geo * areal_mass_eff[omega])
    infinite_z = float(np.median(inf_vals))

    # Active cell coordinates for Rayleigh radiation integral
    act_x = gx[omega]
    act_y = gy[omega]
    phi_act = phis[:, omega]  # (n_modes, ndof)

    # Microphone specs matching PianoModel.cpp exact geometry
    X, Y = spec.board_x, spec.board_y

    def unit_vec(v: np.ndarray) -> np.ndarray:
        return v / np.linalg.norm(v)

    def toward(frm: tuple[float, float, float], to: tuple[float, float, float], turn: float) -> np.ndarray:
        a = unit_vec(np.array(to) - np.array(frm))
        ct, st = math.cos(turn), math.sin(turn)
        return np.array([a[0] * ct - a[1] * st, a[0] * st + a[1] * ct, a[2]])

    if not spec.upright:
        mics = [
            ([(0.30 * X, 0.22, 0.20), (0.72 * X, 0.20, 0.20)], [np.array([0., 0., -1.]), np.array([0., 0., -1.])], 0.0, 1.0, 0.0, 0.5),
            ([(X + 0.8, 0.45 * Y, 1.3), (X + 0.8, 0.45 * Y, 1.3)],
             [toward((X + 0.8, 0.45 * Y, 1.3), (0.5 * X, 0.4 * Y, 0.0), -PI / 4),
              toward((X + 0.8, 0.45 * Y, 1.3), (0.5 * X, 0.4 * Y, 0.0), PI / 4)], 1.0, 1.0, -0.3, 0.6),
            ([(X + 2.3, 0.5 * Y - 0.6, 1.6), (X + 2.3, 0.5 * Y + 0.6, 1.6)], [np.array([-1., 0., 0.]), np.array([-1., 0., 0.])], 0.0, 1.0, -0.3, 0.6),
            ([(X + 6.0, 0.5 * Y - 1.5, 2.5), (X + 6.0, 0.5 * Y + 1.5, 2.5)], [np.array([-1., 0., 0.]), np.array([-1., 0., 0.])], 0.0, 1.0, -0.3, 0.6),
            ([(0.6 * X, 0.3 * Y, 0.45), (0.6 * X, 0.3 * Y, 0.45)], [np.array([0., 0., -1.]), np.array([0., 0., -1.])], 1.0, 1.0, 0.0, 0.45),
        ]
        floor_n = np.array([0.0, 0.0, 1.0])
        floor_d = -0.7
    else:
        mics = [
            ([(0.30 * X, 0.55 * Y, 0.30), (0.70 * X, 0.55 * Y, 0.30)], [np.array([0., 0., -1.]), np.array([0., 0., -1.])], 0.0, 1.0, 0.3, 0.0),
            ([(0.5 * X, 0.6 * Y, 1.0), (0.5 * X, 0.6 * Y, 1.0)], [unit_vec(np.array([-1., 0., -1.])), unit_vec(np.array([1., 0., -1.]))], 1.0, 1.0, 0.4, 0.0),
            ([(0.25 * X, Y + 0.45, -0.45), (0.75 * X, Y + 0.45, -0.45)], [np.array([0., -1., 0.]), np.array([0., -1., 0.])], 0.0, -1.0, 0.0, 0.0),
            ([(0.5 * X - 1.5, 1.3, -4.0), (0.5 * X + 1.5, 1.3, -4.0)], [np.array([0., 0., 1.]), np.array([0., 0., 1.])], 0.0, -1.0, 0.4, 0.0),
            ([(0.5 * X, Y + 0.3, -0.1), (0.5 * X, Y + 0.3, -0.1)], [np.array([0., -1., 0.]), np.array([0., -1., 0.])], 1.0, -1.0, 0.0, 0.0),
        ]
        floor_n = np.array([0.0, 1.0, 0.0])
        floor_d = -0.25

    def mirror_pt(p: np.ndarray, n: np.ndarray, d: float) -> np.ndarray:
        return p - 2.0 * (float(np.dot(n, p)) - d) * n

    def mirror_dir(a: np.ndarray, n: np.ndarray) -> np.ndarray:
        return a - 2.0 * float(np.dot(n, a)) * n

    src_xyz = np.stack([act_x, act_y, np.zeros_like(act_x)], axis=1)  # (ndof, 3)
    brg_xyz = np.stack([bx_pts, by_pts, np.zeros_like(bx_pts)], axis=1)  # (POINTS, 3)

    # Radiation arrays: [mic][ch][part][k]
    direct = np.zeros((5, 2, 2, n_modes), dtype=np.float64)
    floor = np.zeros((5, 2, 2, n_modes), dtype=np.float64)
    lid = np.zeros((LID_STOPS, 5, 2, 2, n_modes), dtype=np.float64)

    w_arr = 2.0 * PI * freqs
    wave_arr = w_arr / SOUND_SPEED
    dipole_arr = freqs / np.sqrt(freqs * freqs + spec.dipole_hz * spec.dipole_hz)
    rad_corner_arr = 1.0 / np.sqrt(1.0 + (freqs / 6000.0) ** 2)
    scale_base = -AIR_DENSITY * (w_arr ** 2) * cell_area / (2.0 * PI) * dipole_arr * rad_corner_arr

    for mic_i, (pos_pair, axis_pair, cardioid, side, fl_gain, lid_gain) in enumerate(mics):
        # Nearest distance from bridge points to either capsule
        nearest = 1e9
        for ch in range(2):
            dists = np.linalg.norm(brg_xyz - np.array(pos_pair[ch]), axis=1)
            nearest = min(nearest, float(dists.min()))

        for ch in range(2):
            p_at = np.array(pos_pair[ch], dtype=np.float64)
            p_ax = axis_pair[ch]
            receivers: list[tuple[np.ndarray, np.ndarray, bool]] = [(p_at, p_ax, True)]
            receivers.append((mirror_pt(p_at, floor_n, floor_d), mirror_dir(p_ax, floor_n), fl_gain != 0.0))
            for stop in range(LID_STOPS):
                ang = LID_ANGLES[stop]
                ln = np.array([-math.sin(ang), 0.0, math.cos(ang)])
                ld = 0.28 * math.cos(ang)
                under = (not spec.upright) and (lid_gain != 0.0) and (float(np.dot(ln, p_at)) < ld)
                receivers.append((mirror_pt(p_at, ln, ld), mirror_dir(p_ax, ln), under))

            for img_i, (rec_at, rec_ax, on) in enumerate(receivers):
                if not on:
                    continue
                path = src_xyz - rec_at[None, :]
                r_dist = np.linalg.norm(path, axis=1)
                heard = 1.0 - cardioid + cardioid * 0.5 * (1.0 + (path @ rec_ax) / r_dist)
                # Matrix (n_modes, ndof): exp(-i * wave * (R - nearest))
                phase = -wave_arr[:, None] * (r_dist[None, :] - nearest)
                kern_re = np.cos(phase) * (heard / r_dist)[None, :]
                kern_im = np.sin(phase) * (heard / r_dist)[None, :]
                sum_re = np.sum(phi_act * kern_re, axis=1)
                sum_im = np.sum(phi_act * kern_im, axis=1)
                sc = scale_base * side
                # p = scale * Im(z C): on Re z -> sum_im, on Im z -> sum_re
                if img_i == 0:
                    direct[mic_i, ch, 0] = sc * sum_im
                    direct[mic_i, ch, 1] = sc * sum_re
                elif img_i == 1:
                    floor[mic_i, ch, 0] = sc * sum_im
                    floor[mic_i, ch, 1] = sc * sum_re
                else:
                    lid[img_i - 2, mic_i, ch, 0] = sc * sum_im
                    lid[img_i - 2, mic_i, ch, 1] = sc * sum_re

    # Half-space integrated far-field radiated power over 512 Fibonacci directions
    n_dir = 512
    iz = (np.arange(n_dir) + 0.5) / n_dir
    rho_d = np.sqrt(1.0 - iz * iz)
    turn_d = np.arange(n_dir) * 2.39996323
    dx_d = rho_d * np.cos(turn_d)
    dy_d = rho_d * np.sin(turn_d)
    # Far field projection of each mode along (dx_d, dy_d):
    # F_k(dir) = sum_cell phi_k(x,y) * cell_area * exp(i * wave_k * (x*dx + y*dy))
    proj_xy = act_x[:, None] * dx_d[None, :] + act_y[:, None] * dy_d[None, :]  # (ndof, n_dir)
    power = np.zeros(n_modes, dtype=np.float64)
    for k in range(n_modes):
        ang = wave_arr[k] * proj_xy  # (ndof, n_dir)
        f_re = phi_act[k] @ np.cos(ang)
        f_im = phi_act[k] @ np.sin(ang)
        mean_sq = float(np.mean(f_re * f_re + f_im * f_im)) * (cell_area ** 2)
        power[k] = mean_sq * ((w_arr[k] ** 2) * dipole_arr[k] * rad_corner_arr[k]) ** 2

    # Physical modal loss factor per mode
    r_knee = freqs / BOARD_DAMP_KNEE
    loss_arr = spec.board_loss * (1.0 + BOARD_LOW_DAMP / (1.0 + r_knee * r_knee))

    elapsed = time.perf_counter() - t0
    print(
        f"[{spec.name:12s}] dof={ndof:4d} modes={n_modes} "
        f"f1={freqs[0]:.1f}Hz f10={freqs[9]:.1f}Hz f_top={freqs[-1]:.1f}Hz "
        f"Z_inf={infinite_z:.1f}kg/s ({elapsed:.2f}s)"
    )
    return {
        "spec": spec,
        "modes": n_modes,
        "crossover": MODES_TOP if n_modes < MAX_MODES else float(freqs[-1]),
        "infinite": infinite_z,
        "bridge_x": bx_pts,
        "bridge_y": by_pts,
        "hertz": freqs,
        "loss": loss_arr,
        "mode_in": mode_in,
        "mode_heave": mode_heave,
        "mode_edge": mode_edge,
        "direct": direct,
        "floor": floor,
        "lid": lid,
        "power": power,
    }


def fmt_lit(v: float) -> str:
    if v == 0.0:
        return "0.f"
    s = f"{float(v):.6g}"
    return f"{s}f" if ("." in s or "e" in s or "E" in s) else f"{s}.f"


def fmt_floats(arr: np.ndarray, per_line: int = 12) -> str:
    arr = np.asarray(arr, dtype=np.float32)
    if arr.ndim == 1:
        if not np.any(arr):
            return "0.f"
        lines = []
        for i in range(0, len(arr), per_line):
            lines.append("    " + ", ".join(fmt_lit(v) for v in arr[i : i + per_line]))
        return ",\n".join(lines)
    parts = []
    for sub in arr:
        parts.append("{" + fmt_floats(sub, per_line) + "}")
    return ",\n".join(parts)


def write_header(boards: list[dict]) -> None:
    lines: list[str] = [
        "#pragma once",
        "// Auto-generated by Tools/solve_ribbed_boards.py — do not edit by hand.",
        "// 2D Kirchhoff FEM modal solutions for Keyra's five ribbed, tapered,",
        "// wing-shaped/cutoff piano soundboards (zero per-note fitting).",
        "namespace keyra { namespace model { namespace ribbed {",
        f"constexpr int kBodies = {len(boards)};",
        f"constexpr int kMaxModes = {MAX_MODES};",
        f"constexpr int kPoints = {POINTS};",
        f"constexpr int kTreblePoints = {TREBLE_POINTS};",
        f"constexpr int kBassPoints = {BASS_POINTS};",
        f"constexpr int kMics = 5;",
        f"constexpr int kLidStops = {LID_STOPS};",
        "",
        "struct BoardData {",
        "  int modes;",
        "  double crossover;",
        "  double infinite;",
        "  float bridgeX[kPoints];",
        "  float bridgeY[kPoints];",
        "  float hertz[kMaxModes];",
        "  float loss[kMaxModes];",
        "  float modeIn[kPoints][kMaxModes];",
        "  float modeHeave[kMaxModes];",
        "  float modeEdge[kPoints][kMaxModes];",
        "  float direct[kMics][2][2][kMaxModes];",
        "  float floor[kMics][2][2][kMaxModes];",
        "  float lid[kLidStops][kMics][2][2][kMaxModes];",
        "  float power[kMaxModes];",
        "};",
        "",
        "inline const BoardData& board(int body) noexcept {",
    ]

    for b_idx, b in enumerate(boards):
        # Pad arrays to kMaxModes if fewer than kMaxModes
        m = b["modes"]

        def pad1(a: np.ndarray) -> np.ndarray:
            out = np.zeros(MAX_MODES, dtype=np.float32)
            out[:m] = a[:m]
            return out

        def pad2(a: np.ndarray) -> np.ndarray:
            out = np.zeros((POINTS, MAX_MODES), dtype=np.float32)
            out[:, :m] = a[:, :m]
            return out

        def pad_rad(a: np.ndarray) -> np.ndarray:
            shape = a.shape[:-1] + (MAX_MODES,)
            out = np.zeros(shape, dtype=np.float32)
            out[..., :m] = a[..., :m]
            return out

        lines.append(f"  static const BoardData b{b_idx} = {{")
        lines.append(f"    {m}, {b['crossover']:.6f}, {b['infinite']:.6f},")
        lines.append("    {\n" + fmt_floats(b["bridge_x"], 8) + "\n    },")
        lines.append("    {\n" + fmt_floats(b["bridge_y"], 8) + "\n    },")
        lines.append("    {\n" + fmt_floats(pad1(b["hertz"]), 12) + "\n    },")
        lines.append("    {\n" + fmt_floats(pad1(b["loss"]), 12) + "\n    },")
        lines.append("    {\n" + fmt_floats(pad2(b["mode_in"]), 12) + "\n    },")
        lines.append("    {\n" + fmt_floats(pad1(b["mode_heave"]), 12) + "\n    },")
        lines.append("    {\n" + fmt_floats(pad2(b["mode_edge"]), 12) + "\n    },")
        lines.append("    {\n" + fmt_floats(pad_rad(b["direct"]), 12) + "\n    },")
        lines.append("    {\n" + fmt_floats(pad_rad(b["floor"]), 12) + "\n    },")
        lines.append("    {\n" + fmt_floats(pad_rad(b["lid"]), 12) + "\n    },")
        lines.append("    {\n" + fmt_floats(pad1(b["power"]), 12) + "\n    }")
        lines.append("  };")

    ptrs = ", ".join(f"&b{i}" for i in range(len(boards)))
    lines.append(f"  static const BoardData* const all[kBodies] = {{ {ptrs} }};")
    lines.append("  return *all[body];")
    lines.append("}")
    lines.append("}}} // namespace keyra::model::ribbed")
    OUT_HEADER.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main() -> None:
    t_start = time.perf_counter()
    boards = [solve_board(spec) for spec in SPECS]
    write_header(boards)
    size_mb = OUT_HEADER.stat().st_size / (1024.0 * 1024.0)
    print(f"Wrote {OUT_HEADER} ({size_mb:.2f} MB) in {time.perf_counter() - t_start:.2f}s")


if __name__ == "__main__":
    main()
