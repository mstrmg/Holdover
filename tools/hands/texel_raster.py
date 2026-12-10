"""UV-space rasteriser for procedural texture bakes in numpy (used by arms_realism.py and tools/body/).

rasterise(me, size) -> dict of per-texel arrays (H, W, ...) for a Blender mesh in its rest shape:
  'mask' (bool), 'P' rest position, 'N' normal, 'T' tangent, 'B' bitangent (MikkTSpace, as UE uses), 'tri', 'bary',
  and 'cm_per_px' (texel size in cm, for slopes in the normal bake). Extra per-vertex arrays can be interpolated with
  interp(r, values). Pixel row 0 is the top of the image (v = 1)."""
import numpy as np


def rasterise(me, size=2048, uv_name=None):
    me.calc_tangents(uvmap=uv_name or me.uv_layers.active.name)
    uvl = me.uv_layers[uv_name] if uv_name else me.uv_layers.active
    nl = len(me.loops)
    UV = np.zeros(nl * 2); uvl.data.foreach_get("uv", UV); UV = UV.reshape(-1, 2)
    LN = np.zeros(nl * 3); me.loops.foreach_get("normal", LN); LN = LN.reshape(-1, 3)
    LT = np.zeros(nl * 3); me.loops.foreach_get("tangent", LT); LT = LT.reshape(-1, 3)
    LS = np.zeros(nl); me.loops.foreach_get("bitangent_sign", LS)
    LV = np.zeros(nl, dtype=np.int64); me.loops.foreach_get("vertex_index", LV)
    P = np.zeros(len(me.vertices) * 3); me.vertices.foreach_get("co", P); P = P.reshape(-1, 3)
    me.calc_loop_triangles()
    nt = len(me.loop_triangles)
    TL = np.zeros(nt * 3, dtype=np.int64); me.loop_triangles.foreach_get("loops", TL); TL = TL.reshape(-1, 3)
    H = W = size
    tri_id = np.full((H, W), -1, dtype=np.int64)
    bary = np.zeros((H, W, 3), dtype=np.float32)
    px = UV[:, 0] * W - 0.5
    py = (1.0 - UV[:, 1]) * H - 0.5
    for t in range(nt):
        l0, l1, l2 = TL[t]
        x0, y0, x1, y1, x2, y2 = px[l0], py[l0], px[l1], py[l1], px[l2], py[l2]
        xmin = max(int(np.floor(min(x0, x1, x2))), 0); xmax = min(int(np.ceil(max(x0, x1, x2))), W - 1)
        ymin = max(int(np.floor(min(y0, y1, y2))), 0); ymax = min(int(np.ceil(max(y0, y1, y2))), H - 1)
        if xmax < xmin or ymax < ymin:
            continue
        den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
        if abs(den) < 1e-12:
            continue
        gx, gy = np.meshgrid(np.arange(xmin, xmax + 1), np.arange(ymin, ymax + 1))
        a = ((y1 - y2) * (gx - x2) + (x2 - x1) * (gy - y2)) / den
        b = ((y2 - y0) * (gx - x2) + (x0 - x2) * (gy - y2)) / den
        c = 1 - a - b
        ins = (a >= -1e-4) & (b >= -1e-4) & (c >= -1e-4)
        if not ins.any():
            continue
        yy, xx = gy[ins], gx[ins]
        tri_id[yy, xx] = t
        bary[yy, xx] = np.stack([a[ins], b[ins], c[ins]], -1)
    m = tri_id >= 0
    r = {"mask": m, "tri": tri_id, "bary": bary, "TL": TL, "LV": LV}
    r["P"] = interp_loops(r, P[LV])
    r["N"] = _norm(interp_loops(r, LN))
    T = interp_loops(r, LT)
    T = _norm(T - r["N"] * np.sum(T * r["N"], -1, keepdims=True))
    sgn = interp_loops(r, LS[:, None])[..., 0]
    r["T"] = T
    r["B"] = np.cross(r["N"], T) * np.where(sgn < 0, -1.0, 1.0)[..., None]
    # texel size (cm): distance to the next texel's position along x, where both are in the same island
    d = np.zeros((H, W))
    dx = np.linalg.norm(np.diff(r["P"], axis=1), axis=-1)
    ok = m[:, 1:] & m[:, :-1]
    d[:, :-1] = np.where(ok, dx, 0)
    med = np.median(d[d > 0]) if (d > 0).any() else 0.01
    d[(d <= 0) | (d > 6 * med)] = med
    r["cm_per_px"] = d
    return r


def interp_loops(r, loop_values):
    """Interpolate a per-loop array (n_loops, k) to the texels."""
    lv = np.asarray(loop_values, dtype=np.float32)
    if lv.ndim == 1:
        lv = lv[:, None]
    out = np.zeros(r["tri"].shape + (lv.shape[1],), dtype=np.float32)
    m = r["mask"]
    t = r["tri"][m]
    L = r["TL"][t]
    b = r["bary"][m]
    out[m] = lv[L[:, 0]] * b[:, :1] + lv[L[:, 1]] * b[:, 1:2] + lv[L[:, 2]] * b[:, 2:3]
    return out


def interp(r, vert_values):
    """Interpolate a per-vertex array (n_verts, k) to the texels."""
    v = np.asarray(vert_values, dtype=np.float32)
    if v.ndim == 1:
        v = v[:, None]
    return interp_loops(r, v[r["LV"]])


def _norm(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def dilate(img, mask, px=8):
    """Grow each island's colours outward by px texels (stops mip-map bleeding of the black background)."""
    img = img.copy(); m = mask.copy()
    for _ in range(px):
        grown = img.copy(); gm = m.copy()
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            sm = np.roll(m, (dy, dx), (0, 1)); si = np.roll(img, (dy, dx), (0, 1))
            take = sm & ~gm
            grown[take] = si[take]; gm |= take
        img, m = grown, gm
    return img


# ---------- noise ----------
def _hash3(ix, iy, iz, seed):
    h = (ix * 73856093) ^ (iy * 19349663) ^ (iz * 83492791) ^ (seed * 2654435761)
    h = (h ^ (h >> 13)) * 1274126177
    h = h ^ (h >> 16)
    return (h & 0xFFFFFF).astype(np.float32) / float(0xFFFFFF)


def vnoise(p, freq, seed=0):
    """3D value noise in [0, 1] at points p (..., 3), cells of 1/freq."""
    q = p * freq
    i = np.floor(q).astype(np.int64); f = q - i
    f = f * f * (3 - 2 * f)
    out = 0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                w = (f[..., 0] if dx else 1 - f[..., 0]) * (f[..., 1] if dy else 1 - f[..., 1]) * (f[..., 2] if dz else 1 - f[..., 2])
                out = out + w * _hash3(i[..., 0] + dx, i[..., 1] + dy, i[..., 2] + dz, seed)
    return out


def fbm(p, freq, octaves=4, seed=0, gain=0.5):
    s = 0; a = 1; tot = 0
    for o in range(octaves):
        s = s + a * vnoise(p, freq * (2 ** o), seed + 17 * o); tot += a; a *= gain
    return s / tot


def cells(p, freq, seed=0):
    """Distance (in cell units) to the nearest jittered point (Worley F1)."""
    q = p * freq
    i = np.floor(q).astype(np.int64)
    best = np.full(p.shape[:-1], 9.0, dtype=np.float32)
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dz in (-1, 0, 1):
                c = i + np.array([dx, dy, dz])
                j = np.stack([_hash3(c[..., 0], c[..., 1], c[..., 2], seed + k) for k in range(3)], -1)
                d = np.linalg.norm(c + j - q, axis=-1)
                best = np.minimum(best, d)
    return best


def height_to_normal(h, r, strength=1.0):
    """Tangent-space normal (OpenGL, +Y = +v up) from a height field in cm on the texel grid. At island edges the slope
    comes from the one neighbour inside the island (a zero slope there drew a line along every UV seam)."""
    m = r["mask"]
    s = r["cm_per_px"]
    hp = np.where(m, h, 0)

    def grad(axis):
        fwd = np.roll(m, -1, axis); bwd = np.roll(m, 1, axis)
        hf = np.roll(hp, -1, axis); hb = np.roll(hp, 1, axis)
        g = np.where(fwd & bwd, (hf - hb) * 0.5, np.where(fwd, hf - hp, np.where(bwd, hp - hb, 0)))
        return g / s

    gx = grad(1); gy = grad(0)
    # image y grows downward = -v
    n = np.stack([-gx * strength, gy * strength, np.ones_like(h)], -1)
    return _norm(n)
