# Unwrap + bake (2K) for a gun built with a build_*_v2.py script. Set before exec: GUN_PARTS (object names),
# TEX_PREFIX (e.g. "T_Pistol_M9"), TEX_DIR, LOGKEY. Baking runs on timers; poll bpy.app.driver_namespace[LOGKEY].
import bpy, math
hb = bpy.app.driver_namespace["hb"]
obs = [bpy.data.objects[n] for n in GUN_PARTS]
for o in obs:
    o.hide_set(False); o.hide_render = False
    # bake the live modifiers (bevels) into the mesh first: faces a live bevel adds between UV islands
    # get UVs stretched across the whole atlas and smear streaks over the bake
    for m in [m for m in o.modifiers if m.type != "WEIGHTED_NORMAL"]:
        with bpy.context.temp_override(object=o, active_object=o):
            bpy.ops.object.modifier_apply(modifier=m.name)
    # clamped bevels leave thousands of zero-area faces; in the UV pack each one blows up to fill the atlas
    import bmesh
    bm = bmesh.new(); bm.from_mesh(o.data)
    bmesh.ops.dissolve_degenerate(bm, dist=1e-5, edges=bm.edges)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.calc_area() < 1e-11], context="FACES_ONLY")
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    bm.to_mesh(o.data); bm.free()
    # needle triangles from the engravings get their own sub-texel UV islands and bake to thin dark lines: collapse them
    hb["kill_slivers"](o.data)
    # applying a bevel modifier drops every sharp edge, so the whole part shaded as one smooth blob: big flat faces took
    # normals tilted up to 80 degrees from engravings and pins and showed thin dark lines. Mark them again (the two-segment
    # bevel steps are 22.5 and 45 degrees, so the bevels stay round)
    o.data.set_sharp_from_angle(angle=math.radians(50))
    while o.data.uv_layers: o.data.uv_layers.remove(o.data.uv_layers[0])
# 66 degrees keeps two-segment bevel strips on their faces' islands: sliver islands come out sub-texel and pick up
# neighbouring colours (light flecks on wood)
hb["unwrap"](obs, 0.004, 66)
hb["bake_queue"](TEX_PREFIX, GUN_PARTS, TEX_DIR, LOGKEY, True, 2048)
