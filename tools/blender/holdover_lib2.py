# Holdover weapon helpers, version 2 (2026-11-28 rebuild from real reference photos).
# Load holdover_lib.py first (shapes, materials, bake, export), then this file. Units: mm, X forward, Y left, Z up.
import bpy, bmesh, math, os
import numpy as np
from mathutils import Vector, Matrix
hb = bpy.app.driver_namespace["hb"]
MM = 0.001

def _polys(polys):
    """accepts [(x,z),...] or {"outer":[...],"holes":[[...]]} or a list of those"""
    if isinstance(polys, dict): return [polys]
    if polys and isinstance(polys[0], (tuple, list)) and len(polys[0]) == 2 and isinstance(polys[0][0], (int, float)):
        return [{"outer": polys, "holes": []}]
    out = []
    for p in polys:
        out.extend(_polys(p))
    return out

def _fit(polys, b, smooth=0):
    """make outlines safe for a rounded extrusion: drop repeated points, and round every convex corner to at least the
    bevel radius (a morphological opening), because the curve offset folds over itself at tighter corners and the
    folded mesh breaks EXACT booleans. If the opening would split a thin part, the bevel is reduced until it doesn't."""
    try:
        from shapely.geometry import Polygon, MultiPolygon
    except ImportError:
        return polys, b
    src = []
    for p in polys:
        P = Polygon(smooth_ring([tuple(v) for v in p["outer"]], smooth), [smooth_ring([tuple(v) for v in h], smooth) for h in p.get("holes", [])]).buffer(0)
        src.extend(P.geoms if isinstance(P, MultiPolygon) else [P])
    def opened(P, r):
        if r <= 0: return P
        return P.buffer(-r*1.05, join_style=1, quad_segs=8).buffer(r*1.05, join_style=1, quad_segs=8)
    while True:
        out = []
        for P in src:
            Q = opened(P, b)
            if not isinstance(Q, Polygon) or Q.is_empty or Q.area < 0.93*P.area or len(Q.interiors) != len(P.interiors):
                out = None; break
            out.append(Q.simplify(0.02))
        if out is not None or b < 0.05: break
        b *= 0.7
    if out is None: out = [P.simplify(0.02) for P in src]; b = 0.0
    return [{"outer": list(Q.exterior.coords)[:-1], "holes": [list(h.coords)[:-1] for h in Q.interiors]} for Q in out], b

def smooth_ring(pts, it=1):
    return hb["chaikin"](pts, it, closed=True) if it else pts

def slab(name, polys, y0, y1, c, mat=None, bev=0.0, res=2, smooth=0):
    """extrude side-view (x,z) outlines (holes allowed) between y0 and y1 with rounded edges of radius bev.
    The outline keeps its size (curve offset pulls it in by the bevel)."""
    cu = bpy.data.curves.new(name, "CURVE"); cu.dimensions = "2D"; cu.fill_mode = "BOTH"
    th = abs(y1 - y0)
    b = min(bev, th/2 - 0.01) if bev > 0 else 0.0
    polys, b = _fit(_polys(polys), b, smooth)
    smooth = 0
    cu.extrude = max(th/2 - b, 0.0)*MM; cu.bevel_depth = b*MM; cu.bevel_resolution = res
    cu.offset = -b*MM if b else 0.0
    for p in _polys(polys):
        for ring in [p["outer"]] + list(p.get("holes", [])):
            ring = smooth_ring([tuple(v) for v in ring], smooth)
            sp = cu.splines.new("POLY"); sp.points.add(len(ring)-1)
            for i, (x, z) in enumerate(ring): sp.points[i].co = (x*MM, z*MM, 0, 1)
            sp.use_cyclic_u = True
    ob = bpy.data.objects.new(name+"_cu", cu); c.objects.link(ob)
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(ob.evaluated_get(dg)); me.name = name
    bpy.data.objects.remove(ob); bpy.data.curves.remove(cu)
    me.transform(Matrix.Translation((0, (y0+y1)/2*MM, 0)) @ Matrix.Rotation(math.radians(90), 4, "X"))
    bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-7)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me); c.objects.link(o)
    if mat: me.materials.append(mat)
    return o

def plan(name, polys, z0, z1, c, mat=None, bev=0.0, res=2):
    """top-view (x,y) outline extruded between z0 and z1"""
    o = slab(name, [{"outer": [(x, y) for x, y in p["outer"]], "holes": p.get("holes", [])} for p in _polys(polys)], z0, z1, c, mat, bev, res)
    # slab built x,z outline at y; rotate so its 'z' becomes y: rotate -90 about X around (0,(z0+z1)/2,0) then swap
    me = o.data; cy = (z0+z1)/2*MM
    me.transform(Matrix.Translation((0, 0, cy)) @ Matrix.Rotation(math.radians(-90), 4, "X") @ Matrix.Translation((0, -cy, 0)))
    return o

def front(name, polys, x0, x1, c, mat=None, bev=0.0, res=2):
    """front-view (y,z) outline extruded between x0 and x1"""
    o = slab(name, polys, x0, x1, c, mat, bev, res)
    # built in x,z at y-range [x0,x1]; rotate 90 about Z so x->y, y->-x ; then mirror
    me = o.data; cx = (x0+x1)/2*MM
    me.transform(Matrix.Rotation(math.radians(-90), 4, "Z"))
    # now (a, y, z) -> (y, -a, z): outline y coordinate came from x; flip sign of y to keep (y,z) as given
    me.transform(Matrix.Diagonal((1, -1, 1, 1)))
    bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.reverse_faces(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    return o

def _manifold(ob):
    bm = bmesh.new(); bm.from_mesh(ob.data)
    ok = len(bm.faces) > 0 and all(e.is_manifold for e in bm.edges)
    bm.free(); return ok

def boolean(ob, others, op="DIFFERENCE", apply=True, transfer=False):
    """boolean ob with each of others in turn. Uses Blender's MANIFOLD solver when both meshes are closed (robust and
    fast), else EXACT with hole tolerance; if a solver returns an empty mesh the other one is tried; if both do, it fails
    loudly. transfer=True keeps the cutter's materials on the cut faces (EXACT first)."""
    others = list(others) if isinstance(others, (list, tuple)) else [others]
    if not apply:
        for ot in others:
            m = ob.modifiers.new("B_"+ot.name, "BOOLEAN"); m.operation = op; m.object = ot; m.solver = "EXACT"
            m.use_hole_tolerant = True; ot.hide_set(True); ot.hide_render = True
        return ob
    for ot in others:
        ot.hide_set(True); ot.hide_render = True
        before = len(ob.data.polygons)
        order = ["MANIFOLD", "EXACT"] if (_manifold(ob) and _manifold(ot)) else ["EXACT"]
        if transfer: order = ["EXACT"] + [s for s in order if s != "EXACT"]
        done = False
        for solver in order:
            m = ob.modifiers.new("B_"+ot.name, "BOOLEAN"); m.operation = op; m.object = ot; m.solver = solver
            if solver == "EXACT":
                m.use_hole_tolerant = True   # plain EXACT sometimes keeps a cutter's outer faces as stray plates
                if transfer:
                    try: m.material_mode = "TRANSFER"
                    except Exception: pass
            dg = bpy.context.evaluated_depsgraph_get()
            me = bpy.data.meshes.new_from_object(ob.evaluated_get(dg))
            ob.modifiers.remove(m)
            if len(me.polygons) or not before:
                old = ob.data; ob.data = me; me.name = ob.name
                if old.users == 0: bpy.data.meshes.remove(old)
                done = True; break
            bpy.data.meshes.remove(me)
        if not done:
            raise RuntimeError("boolean %s on %s with %s gave an empty mesh" % (op, ob.name, ot.name))
        if ot.name in bpy.data.objects:
            d = ot.data; bpy.data.objects.remove(ot, do_unlink=True)
            if d and d.users == 0: bpy.data.meshes.remove(d)
    hb["clean_slots"](ob); hb["snap_planes"](ob)
    return ob

def bevel_mod(ob, w, seg=2, angle=30, apply=False):
    m = ob.modifiers.new("Bevel", "BEVEL"); m.width = w*MM; m.segments = seg; m.limit_method = "ANGLE"
    m.angle_limit = math.radians(angle); m.harden_normals = False
    try: m.use_clamp_overlap = True
    except Exception: pass
    if apply: hb["bake"](ob, delete_cutters=False)
    return m

def cyl_axis(name, p0, p1, r, c, mat=None, seg=32):
    """cylinder between points p0 and p1 (mm)"""
    a = Vector(p0); b = Vector(p1); L = (b-a).length
    o = hb["lathe"](name, [(0, r), (L, r)], c, mat, seg)
    q = Vector((1, 0, 0)).rotation_difference((b-a).normalized())
    o.data.transform(Matrix.Translation(a*MM) @ q.to_matrix().to_4x4())
    return o

def lathe_axis(name, prof, p0, direction, c, mat=None, seg=32):
    o = hb["lathe"](name, prof, c, mat, seg)
    q = Vector((1, 0, 0)).rotation_difference(Vector(direction).normalized())
    o.data.transform(Matrix.Translation(Vector(p0)*MM) @ q.to_matrix().to_4x4())
    return o

def text_cutter(name, text, size, origin, xdir, updir, depth, c, font_bold=False):
    """text as a mesh for engraving: baseline starts at origin, reads along xdir, letters up along updir,
    depth goes both ways around the surface (use as a DIFFERENCE cutter)."""
    cu = bpy.data.curves.new(name, "FONT"); cu.body = text; cu.size = size*MM; cu.extrude = depth*MM
    cu.align_x = "LEFT"; cu.space_character = 1.05
    ob = bpy.data.objects.new(name+"_t", cu); c.objects.link(ob)
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(ob.evaluated_get(dg)); bpy.data.objects.remove(ob); bpy.data.curves.remove(cu)
    X = Vector(xdir).normalized(); Y = Vector(updir).normalized(); Z = X.cross(Y)
    M = Matrix((X, Y, Z)).transposed().to_4x4(); M.translation = Vector(origin)*MM
    me.transform(M)
    # weld the letter caps to their sides: unwelded font meshes are non-manifold and upset EXACT booleans
    bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-7)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me); c.objects.link(o); return o

def mirror_y(ob, name=None):
    o = ob.copy(); o.data = ob.data.copy(); o.name = name or ob.name + "_R"
    for cl in ob.users_collection: cl.objects.link(o)
    o.data.transform(Matrix.Diagonal((1, -1, 1, 1)))
    bm = bmesh.new(); bm.from_mesh(o.data); bmesh.ops.reverse_faces(bm, faces=bm.faces); bm.to_mesh(o.data); bm.free()
    return o

def joinp(name, obs):
    obs = [o for o in obs if o]
    return hb["join"](name, obs) if len(obs) > 1 else obs[0]

def shift_all(c, dx, dz):
    """move every mesh in collection c by (dx, 0, dz) mm, in the mesh data"""
    for o in c.all_objects:
        if o.type == "MESH": o.data.transform(Matrix.Translation((dx*MM, 0, dz*MM)))
        elif o.type == "EMPTY": o.location = o.location + Vector((dx*MM, 0, dz*MM))

def grooves(name, x0, pitch, n, w, zb, zt, lean, y_out, depth, c, both=True):
    """vertical (leaning) slide serrations: n parallelogram cutters, lean = forward shift of the top in mm"""
    pts = []
    for i in range(n):
        x = x0 + i*pitch
        pts.append({"outer": [(x, zb), (x+w, zb), (x+w+lean, zt), (x+lean, zt)], "holes": []})
    obs = [slab(name+"_L", pts, y_out-depth, y_out+2, c)]
    if both: obs.append(slab(name+"_R", pts, -y_out-2, -y_out+depth, c))
    return obs

def checker_mat(name, base, rough=0.55, pitch_mm=1.3, height=1.0, metal=0.0, aspect=1.0):
    """plastic/wood with pyramid checkering (bump, baked into the normal map), pattern in object space XZ;
    aspect > 1 stretches the diamonds vertically (Z)"""
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.use_nodes = True; nt = m.node_tree; nt.nodes.clear(); N = nt.nodes; L = nt.links
    out = N.new("ShaderNodeOutputMaterial"); b = N.new("ShaderNodeBsdfPrincipled")
    b.inputs["Base Color"].default_value = (*base, 1); b.inputs["Roughness"].default_value = rough; b.inputs["Metallic"].default_value = metal
    tc = N.new("ShaderNodeTexCoord")
    hs = []
    for ang in (45, -45):
        mp = N.new("ShaderNodeMapping"); mp.inputs["Rotation"].default_value = (0, math.radians(ang), 0)
        mp.inputs["Scale"].default_value = (1, 1, 1.0/aspect)
        L.new(tc.outputs["Object"], mp.inputs["Vector"])
        sep = N.new("ShaderNodeSeparateXYZ"); L.new(mp.outputs["Vector"], sep.inputs["Vector"])
        mul = N.new("ShaderNodeMath"); mul.operation = "MULTIPLY"; mul.inputs[1].default_value = 1.0/(pitch_mm*MM)
        L.new(sep.outputs["X"], mul.inputs[0])
        fr = N.new("ShaderNodeMath"); fr.operation = "PINGPONG"; fr.inputs[1].default_value = 0.5
        L.new(mul.outputs[0], fr.inputs[0]); hs.append(fr)
    mn = N.new("ShaderNodeMath"); mn.operation = "MINIMUM"; L.new(hs[0].outputs[0], mn.inputs[0]); L.new(hs[1].outputs[0], mn.inputs[1])
    bu = N.new("ShaderNodeBump"); bu.inputs["Strength"].default_value = height; bu.inputs["Distance"].default_value = 0.0004
    L.new(mn.outputs[0], bu.inputs["Height"])
    ao = N.new("ShaderNodeMath"); ao.operation = "MULTIPLY_ADD"; ao.inputs[1].default_value = 0.9; ao.inputs[2].default_value = 0.55
    L.new(mn.outputs[0], ao.inputs[0])
    cm = N.new("ShaderNodeMix"); cm.data_type = "RGBA"; cm.blend_type = "MULTIPLY"; cm.inputs["Factor"].default_value = 1.0
    cm.inputs["A"].default_value = (*base, 1); L.new(ao.outputs[0], cm.inputs["B"])
    L.new(cm.outputs["Result"], b.inputs["Base Color"]); L.new(bu.outputs["Normal"], b.inputs["Normal"]); L.new(b.outputs["BSDF"], out.inputs["Surface"])
    m.diffuse_color = (*base, 1); return m

def wood2(name, light, mid, dark, rough=0.42, along="X", ring_mm=3.2, coat=0.25):
    """varnished hardwood: straight grain along the axis, thin dark latewood lines, long streaks and broad colour
    drift (replaces the evenly striped look of wood() which reads as contour lines once baked)"""
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.use_nodes = True; nt = m.node_tree; nt.nodes.clear(); N = nt.nodes; L = nt.links
    out = N.new("ShaderNodeOutputMaterial"); b = N.new("ShaderNodeBsdfPrincipled")
    try: b.inputs["Coat Weight"].default_value = coat; b.inputs["Coat Roughness"].default_value = 0.25
    except Exception: pass
    tc = N.new("ShaderNodeTexCoord")
    ax = {"X": 0, "Y": 1, "Z": 2}[along]
    sq = [1.0, 1.0, 1.0]; sq[ax] = 0.04                      # stretch the warp noise along the grain
    mp = N.new("ShaderNodeMapping"); mp.inputs["Scale"].default_value = sq
    L.new(tc.outputs["Object"], mp.inputs["Vector"])
    warp = N.new("ShaderNodeTexNoise"); warp.inputs["Scale"].default_value = 9.0; warp.inputs["Detail"].default_value = 2.0
    L.new(mp.outputs["Vector"], warp.inputs["Vector"])
    wm = N.new("ShaderNodeMix"); wm.data_type = "VECTOR"; wm.inputs["Factor"].default_value = 0.035
    L.new(tc.outputs["Object"], wm.inputs["A"]); L.new(warp.outputs["Color"], wm.inputs["B"])
    wave = N.new("ShaderNodeTexWave"); wave.wave_type = "RINGS"; wave.rings_direction = along; wave.wave_profile = "SAW"
    wave.inputs["Scale"].default_value = 314.16/ring_mm; wave.inputs["Distortion"].default_value = 0.6
    wave.inputs["Detail"].default_value = 1.0; wave.inputs["Detail Scale"].default_value = 1.0
    L.new(wm.outputs["Result"], wave.inputs["Vector"])
    ramp = N.new("ShaderNodeValToRGB"); e = ramp.color_ramp.elements
    e[0].position = 0.0; e[0].color = (*light, 1); e[1].position = 1.0; e[1].color = (*light, 1)
    e.new(0.78).color = (*mid, 1); e.new(0.95).color = (*dark, 1)
    L.new(wave.outputs["Fac"], ramp.inputs["Fac"])
    sm = N.new("ShaderNodeMapping"); s2 = [1.0, 1.0, 1.0]; s2[ax] = 0.025; sm.inputs["Scale"].default_value = s2
    L.new(tc.outputs["Object"], sm.inputs["Vector"])
    streak = N.new("ShaderNodeTexNoise"); streak.inputs["Scale"].default_value = 900.0; streak.inputs["Detail"].default_value = 3.0
    L.new(sm.outputs["Vector"], streak.inputs["Vector"])
    sr = N.new("ShaderNodeMapRange"); sr.inputs["To Min"].default_value = 0.78; sr.inputs["To Max"].default_value = 1.08
    L.new(streak.outputs["Fac"], sr.inputs["Value"])
    c1 = N.new("ShaderNodeMix"); c1.data_type = "RGBA"; c1.blend_type = "MULTIPLY"; c1.inputs["Factor"].default_value = 1.0
    L.new(ramp.outputs["Color"], c1.inputs["A"])
    cs = N.new("ShaderNodeCombineColor"); L.new(sr.outputs["Result"], cs.inputs[0]); L.new(sr.outputs["Result"], cs.inputs[1]); L.new(sr.outputs["Result"], cs.inputs[2])
    L.new(cs.outputs["Color"], c1.inputs["B"])
    big = N.new("ShaderNodeTexNoise"); big.inputs["Scale"].default_value = 7.0; big.inputs["Detail"].default_value = 1.0
    L.new(tc.outputs["Object"], big.inputs["Vector"])
    c2 = N.new("ShaderNodeMix"); c2.data_type = "RGBA"; c2.blend_type = "MULTIPLY"
    c2.inputs["B"].default_value = (0.62, 0.55, 0.5, 1)
    br = N.new("ShaderNodeMapRange"); br.inputs["From Min"].default_value = 0.4; br.inputs["From Max"].default_value = 0.65
    L.new(big.outputs["Fac"], br.inputs["Value"]); L.new(br.outputs["Result"], c2.inputs["Factor"]); L.new(c1.outputs["Result"], c2.inputs["A"])
    pores = N.new("ShaderNodeTexNoise"); pores.inputs["Scale"].default_value = 2500.0
    pm = N.new("ShaderNodeMix"); pm.data_type = "RGBA"; pm.blend_type = "MULTIPLY"; pm.inputs["Factor"].default_value = 0.18
    L.new(c2.outputs["Result"], pm.inputs["A"]); L.new(tc.outputs["Object"], pores.inputs["Vector"]); L.new(pores.outputs["Color"], pm.inputs["B"])
    rr = N.new("ShaderNodeMapRange"); rr.inputs["To Min"].default_value = rough - 0.06; rr.inputs["To Max"].default_value = rough + 0.08
    L.new(streak.outputs["Fac"], rr.inputs["Value"]); L.new(rr.outputs["Result"], b.inputs["Roughness"])
    bump = N.new("ShaderNodeBump"); bump.inputs["Strength"].default_value = 0.05; bump.inputs["Distance"].default_value = 0.0002
    L.new(wave.outputs["Fac"], bump.inputs["Height"]); L.new(bump.outputs["Normal"], b.inputs["Normal"])
    L.new(pm.outputs["Result"], b.inputs["Base Color"]); L.new(b.outputs["BSDF"], out.inputs["Surface"])
    m.diffuse_color = (*mid, 1); return m

def paint_mat(name, col, rough=0.5):
    return hb["plain_mat"](name, col, 0.0, rough)

def ortho_shot(path, center, view, width_mm, res=(1920, 1080), samples=24, transparent=True):
    """orthographic check render: view in ('left','right','top','bottom','front','back'); center mm"""
    sc = bpy.context.scene; P = hb["coll"]("_preview")
    cam = bpy.data.objects.get("OrthoCam")
    if not cam:
        cam = bpy.data.objects.new("OrthoCam", bpy.data.cameras.new("OrthoCam")); P.objects.link(cam)
    cam.data.type = "ORTHO"; cam.data.ortho_scale = width_mm*MM; cam.data.clip_start = 0.001; cam.data.clip_end = 10
    d = {"left": ((0, 1, 0), (0, 0, 1)), "right": ((0, -1, 0), (0, 0, 1)), "top": ((0, 0, 1), (0, 1, 0)),
         "bottom": ((0, 0, -1), (0, 1, 0)), "front": ((1, 0, 0), (0, 0, 1)), "back": ((-1, 0, 0), (0, 0, 1))}[view]
    off = Vector(d[0]); up = Vector(d[1])
    cam.location = Vector(center)*MM + off*1.0
    cam.rotation_euler = (-off).to_track_quat("-Z", "Y" if view not in ("top", "bottom") else "X").to_euler()
    if view in ("top", "bottom"):
        cam.rotation_euler = (-off).to_track_quat("-Z", "X").to_euler()
    old = sc.camera; sc.camera = cam
    sc.render.resolution_x, sc.render.resolution_y = res; sc.render.film_transparent = transparent
    sc.cycles.samples = samples; sc.render.filepath = path
    bpy.ops.render.render(write_still=True); sc.camera = old; sc.render.film_transparent = False

bpy.app.driver_namespace["hb2"] = {k: v for k, v in globals().items() if not k.startswith("__") and k not in ("hb",)}
