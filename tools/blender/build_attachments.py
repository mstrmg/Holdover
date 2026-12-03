# Gun attachments for Holdover (2026-12-02): optics, mounts and suppressors, built at real size from published
# dimensions of common real designs, with no maker names or logos.
#
#   SM_Opt_MiniDot     pistol mini reflex sight (45 x 27 x 25 mm class, 3 MOA dot, protective hood "ears")
#   SM_Opt_TubeDot     30 mm tube red dot (2 MOA) on a lower-third cantilever-free QD mount, flip caps open
#   SM_Opt_Prism4x     4x32 prism sight with an illuminated chevron, integrated twin thumb-nut mount
#   SM_Mount_M16       Picatinny rail that bolts onto the M16 carry handle (thumbscrew knob inside the handle)
#   SM_Mount_AK        riveted side rail plate + side mount with cam lever, rail bridged over the dust cover
#   SM_Mount_FAL       Picatinny rail clamped over the FAL top cover
#   SM_Mount_M9 / _1911  slide plates that sit over the rear sight, two screws
#   SM_Sup_9mm / _45   pistol suppressors with a recoil booster housing
#   SM_Sup_556 / _AK / _FAL  rifle suppressors that lock over the gun's own flash hider or brake
#
# Coordinates in millimetres. Optics: origin on the rail top (or plate top) at the clamp centre, X along the sight
# line, Z up. Mounts: built directly in their gun's space (same as the gun build scripts: X forward from the bolt face,
# Y left, Z up from the bore). Suppressors: origin at the muzzle, X forward.
#
# Run in Blender 5.x (or the bpy module) after holdover_lib.py and holdover_lib2.py. Every asset is its own collection
# ATT_<name>; tools/blender/finish_attachments.py bakes and exports them. Sizes that the game code needs (sight height,
# eye relief, rail length, suppressor length) are printed into ATT_INFO and copied into
# Holdover/Source/Holdover/Weapons/HoldoverAttachmentCatalog.cpp.
import bpy, bmesh, math
from mathutils import Vector, Matrix
globals().update(bpy.app.driver_namespace["hb"]); globals().update(bpy.app.driver_namespace["hb2"]); hb = bpy.app.driver_namespace["hb"]

ATT_INFO = {}

# ---------------------------------------------------------------- materials
M_ANOD = worn("Att_Anod", (0.028, 0.029, 0.031), 0.25, 0.46, (0.52, 0.53, 0.55), 1.0, 0.32, edge=0.6, scratch=0.45, wear_lo=0.40, wear_hi=0.52)
M_ANOD_M = worn("Att_AnodMatte", (0.034, 0.035, 0.036), 0.15, 0.62, (0.50, 0.51, 0.53), 1.0, 0.34, edge=0.5, scratch=0.3, wear_lo=0.42, wear_hi=0.54)
M_STEEL = worn("Att_Steel", (0.045, 0.046, 0.048), 0.6, 0.42, (0.6, 0.6, 0.62), 1.0, 0.25, edge=0.8, scratch=0.5)
M_PARK = worn("Att_Parkerized", (0.055, 0.056, 0.054), 0.3, 0.7, (0.42, 0.42, 0.43), 1.0, 0.3, edge=0.7, scratch=0.4)
M_FDE = worn("Att_Cerakote_FDE", (0.19, 0.145, 0.09), 0.0, 0.6, (0.46, 0.45, 0.44), 1.0, 0.32, edge=0.5, scratch=0.35, wear_lo=0.44, wear_hi=0.56)
M_BLK = worn("Att_Cerakote_Black", (0.03, 0.03, 0.032), 0.0, 0.58, (0.4, 0.4, 0.41), 1.0, 0.3, edge=0.5, scratch=0.35, wear_lo=0.44, wear_hi=0.56)
M_RUB = plain_mat("Att_Rubber", (0.018, 0.018, 0.019), 0.0, 0.82)
M_POLY = plain_mat("Att_Polymer", (0.025, 0.025, 0.027), 0.0, 0.55)
M_KNURL = checker_mat("Att_Knurl", (0.035, 0.036, 0.038), 0.42, 0.9, 1.0, 0.6, 1.0)
M_KNURL_FDE = checker_mat("Att_KnurlFDE", (0.18, 0.14, 0.085), 0.55, 1.1, 0.8, 0.0, 1.0)
M_WHITE = plain_mat("Att_WhitePaint", (0.75, 0.75, 0.72), 0.0, 0.6)
M_RED = plain_mat("Att_Emitter", (0.25, 0.02, 0.015), 0.0, 0.3)
M_BRASS = plain_mat("Att_Brass", (0.55, 0.4, 0.18), 1.0, 0.35)
# lens slots: not baked; the game gives each its own material (see tools/unreal/import_attachments.py)
L_DOT = plain_mat("Lens_Dot", (0.6, 0.35, 0.3), 0.0, 0.05)        # collimated dot is drawn on this glass
L_CLEAR = plain_mat("Lens_Clear", (0.5, 0.6, 0.6), 0.0, 0.05)     # plain glass
L_SCOPE = plain_mat("Lens_Scope", (0.02, 0.03, 0.04), 0.0, 0.05)  # magnified picture + reticle is drawn on this glass
L_OBJ = plain_mat("Lens_Objective", (0.05, 0.08, 0.1), 0.0, 0.03) # coated objective seen from outside
LENS_MATS = ("Lens_Dot", "Lens_Clear", "Lens_Scope", "Lens_Objective")

# ---------------------------------------------------------------- helpers
def circle(r, cy=0.0, cz=0.0, n=48, a0=0.0):
    return [(cy + r*math.cos(a0 + 2*math.pi*i/n), cz + r*math.sin(a0 + 2*math.pi*i/n)) for i in range(n)]

def rrect(w, h, r, cy=0.0, cz=0.0, seg=6):
    return rounded_rect_yz(w, h, r, cy, cz, seg)

def lathe_x(name, prof, c, mat=None, seg=48, z=0.0, y=0.0):
    o = lathe(name, prof, c, mat, seg)
    if z or y: o.data.transform(Matrix.Translation((0, y*MM, z*MM)))
    return o

def tube(name, x0, x1, r_out, r_in, c, mat=None, seg=48, z=0.0, ch=0.4):
    """hollow round tube along X with small chamfers"""
    prof = [(x0, r_in), (x0, r_out - ch), (x0 + ch, r_out), (x1 - ch, r_out), (x1, r_out - ch), (x1, r_in)]
    o = lathe(name, prof, c, mat, seg)
    # lathe fills the ends: open the bore with a cutter
    cutter = cyl(name + "_bore", x0 - 1, x1 + 1, r_in, 0, 0, c, None, seg)
    boolean(o, [cutter])
    if z: o.data.transform(Matrix.Translation((0, 0, z*MM)))
    return o

def flutes(target, x0, x1, r, n, w, depth, c, z=0.0, a0=0.0):
    """n straight grip flutes along X cut into a round part of radius r"""
    cs = []
    for i in range(n):
        a = a0 + 2*math.pi*i/n
        b = box(target.name + "_fl%d" % i, x0, x1, -w/2, w/2, r - depth, r + 3, c)
        b.data.transform(Matrix.Rotation(a - math.pi/2, 4, "X"))
        if z: b.data.transform(Matrix.Translation((0, 0, z*MM)))
        cs.append(b)
    boolean(target, cs)

def radial_ribs(target, axis_p0, axis_dir, r, n, w, depth, length, c, a0=0.0):
    """ribs for a dial whose axis is given (cut n slots in the rim)"""
    cs = []
    d = Vector(axis_dir).normalized(); q = Vector((1, 0, 0)).rotation_difference(d)
    for i in range(n):
        a = a0 + 2*math.pi*i/n
        b = box(target.name + "_rb%d" % i, -0.5, length + 0.5, -w/2, w/2, r - depth, r + 3, c)
        b.data.transform(Matrix.Rotation(a, 4, "X"))
        b.data.transform(Matrix.Translation(Vector(axis_p0)*MM) @ q.to_matrix().to_4x4())
        cs.append(b)
    boolean(target, cs)

def screw_head(name, p, direction, r, h, c, mat=None, socket="hex"):
    """socket-head or flat screw head standing on a surface at p (mm), pointing along direction"""
    o = lathe_axis(name, [(0, r*0.98), (h*0.75, r), (h, r*0.85), (h, 0.01)], p, direction, c, mat or M_STEEL, 24)
    d = Vector(direction).normalized()
    if socket == "hex":
        s = lathe_axis(name + "_sk", [(0, r*0.45), (h + 1, r*0.45)], Vector(p) + d*(h*0.45), direction, c, None, 6)
    else:
        q = Vector((1, 0, 0)).rotation_difference(d)
        s = box(name + "_sk", 0, h + 1, -r*1.2, r*1.2, -r*0.12, r*0.12, c)
        s.data.transform(Matrix.Translation(Vector(p)*MM + d*(h*0.5)*MM) @ q.to_matrix().to_4x4())
    boolean(o, [s])
    return o

def pic_rail(name, x0, x1, z0, c, mat=None, slots=True, half_base=7.8):
    """MIL-STD-1913 style rail: base at z0, top at z0+9.4, 21.2 mm across the top, cross slots 5.2 mm wide every
    10 mm. Returns the rail (union it with its mount)."""
    sec = [(-half_base, z0 - 0.5), (half_base, z0 - 0.5), (half_base, z0 + 4.2), (10.6, z0 + 7.0), (10.6, z0 + 8.8), (10.0, z0 + 9.4),
           (-10.0, z0 + 9.4), (-10.6, z0 + 8.8), (-10.6, z0 + 7.0), (-half_base, z0 + 4.2)]
    r = xsec(name, sec, x0, x1, c, mat)
    if slots:
        cs = []
        n = int((x1 - x0 - 6) // 10)
        start = (x0 + x1)/2 - (n - 1)*10/2
        for i in range(n):
            xc = start + i*10
            cs.append(box(name + "_s%d" % i, xc - 2.6, xc + 2.6, -12, 12, z0 + 6.4, z0 + 12, c))
        boolean(r, cs)
    return r

def add_info(name, **kw):
    ATT_INFO.setdefault(name, {}).update(kw)

def asset(name):
    return coll("ATT_" + name)

# ================================================================ 1. pistol mini reflex sight
def build_mini_dot():
    C = asset("Opt_MiniDot")
    L, W = 45.4, 27.0
    # base: rounded block, lower edges chamfered, recoil bosses under it fit the plate holes
    base = front("MD_Base", [rrect(W, 9.0, 2.2, 0, 4.5)], -L/2, L/2, C, M_ANOD, bev=0.8)
    # rear housing (battery, electronics) slopes down to the back
    rear = slab("MD_Rear", [[(-L/2, 4), (-L/2, 12.5), (-L/2 + 4, 15.5), (-8.5, 16.5), (-6.5, 4)]], -W/2 + 0.4, W/2 - 0.4, C, M_ANOD, bev=1.2)
    # hood: frame around the window, shark-fin ears front and back
    hood_out = slab("MD_Hood", [[(-10.5, 6), (-8.0, 24.4), (-5.5, 25.4), (6.0, 25.4), (9.0, 23.8), (13.5, 6)]], -W/2 + 0.6, W/2 - 0.6, C, M_ANOD, bev=1.4)
    win = front("MD_WinCut", [rrect(22.4, 16.2, 3.0, 0, 16.6)], -20, 20, C)
    boolean(hood_out, [win])
    # thin the hood sides: the ears are 2.6 mm thick walls with a sloping top
    side_cut = slab("MD_SideCut", [[(-6.8, 9), (-5.2, 22.5), (4.6, 22.5), (8.8, 9)]], -W/2 - 2, W/2 + 2, C)
    inner = front("MD_InnerKeep", [rrect(W - 5.6, 30, 2.0, 0, 15)], -20, 20, C)
    boolean(side_cut, [inner], "INTERSECT")
    boolean(hood_out, [side_cut])
    body = joinp("MD_Body", [base, rear, hood_out])
    # emitter window in the rear housing face and the LED dome
    em = cyl("MD_Emitter", -7.2, -5.6, 1.6, 0, 9.2, C, M_RED, 24)
    # windage screw on the right side of the rear housing, elevation on top: slotted heads with click marks
    sw = screw_head("MD_Wind", (-14.5, -W/2 + 0.4, 9.0), (0, -1, 0), 2.6, 1.2, C, M_STEEL, "slot")
    se = screw_head("MD_Elev", (-15.5, 0, 14.9), (0.25, 0, 1), 2.6, 1.2, C, M_STEEL, "slot")
    # brightness buttons, both sides: rubber pads with a raised up/down ridge
    bt = []
    for s, nm in ((1, "L"), (-1, "R")):
        pad = front("MD_Btn" + nm, [rrect(7.5, 5.0, 1.5, 0, 0)], -1.2, 1.2, C, M_RUB, bev=0.4)
        pad.data.transform(Matrix.Rotation(math.radians(90), 4, "Z"))
        pad.data.transform(Matrix.Translation((Vector((9.5, s*(W/2 - 0.6 + 0.9), 4.6))*MM)))
        bt.append(pad)
    # battery tray screws on the left side
    bs = [screw_head("MD_BatScrew%d" % i, (x, W/2 - 0.2, 4.8), (0, 1, 0), 1.3, 0.6, C, M_STEEL) for i, x in enumerate((-18.0, -11.0))]
    # mounting screws (recessed, through the base)
    ms = [screw_head("MD_Mount%d" % i, (x, 0, 9.0 - 0.6), (0, 0, 1), 2.4, 1.0, C, M_STEEL) for i, x in enumerate((-16.0, 17.0))]
    cb = [cyl_z("MD_CB%d" % i, 7.4, 12, 2.9, x, 0, C) for i, x in enumerate((-16.0, 17.0))]
    boolean(body, cb)
    # lens: slightly tilted reflective glass in the window
    lens = front("MD_Lens", [rrect(23.4, 17.2, 3.2, 0, 16.6)], -0.6, 0.6, C, L_DOT)
    rot(lens, "Y", -4.0, (0, 0, 16.6))
    move(lens, 2.0, 0, 0)
    add_info("Opt_MiniDot", axis_height=16.6, eye_end=-L/2, front_end=L/2, clamp_len=L, eye_relief=0.0, magnification=1.0,
             dot_moa=3.0, lens_x=2.0, lens_r=8.0)
    return C

# ================================================================ 2. tube red dot on a QD mount
def build_tube_dot():
    C = asset("Opt_TubeDot")
    H = 39.0                      # rail top to sight axis: "lower third" on a flat-top rifle
    R_T = 15.0                    # 30 mm tube
    # main body: ocular bell, tube, objective bell, with chamfered steps
    prof = [(-66, 12.2), (-66, 17.2), (-65.2, 18.0), (-50, 18.0), (-48.5, 16.2), (-46, R_T), (46, R_T), (48.5, 16.2), (50, 18.0),
            (65.2, 18.0), (66, 17.2), (66, 12.2)]
    tb = lathe_x("TD_Tube", prof, C, M_ANOD, 64)
    bore = cyl("TD_Bore", -70, 70, 12.2, 0, 0, C, None, 64)
    stop = lathe_x("TD_Stop", [(-58, 0.01), (-58, 13), (58, 13), (58, 0.01)], C, None, 64)  # keep a lens seat 8 mm in
    boolean(bore, [stop])
    boolean(tb, [bore])
    for x0, x1 in ((-64.5, -51.5), (51.5, 64.5)):
        flutes(tb, x0, x1, 18.0, 24, 1.6, 0.7, C)
    tb.data.transform(Matrix.Translation((0, 0, H*MM)))
    # turret block around the middle of the tube
    tblock = front("TD_TurretBlock", [superq(19.5, -16.5, 21.0, 3.2, 2.2, 64)], -17, 17, C, M_ANOD, bev=1.6)
    tblock.data.transform(Matrix.Translation((0, 0, H*MM)))
    # adjustment caps on top (elevation) and right (windage), knurled, with tether loops
    cap_e = lathe_axis("TD_CapE", [(0, 8.6), (9.0, 8.6), (10.0, 7.8), (10.0, 0.01)], (0, 0, H + 20.5), (0, 0, 1), C, M_KNURL, 48)
    cap_w = lathe_axis("TD_CapW", [(0, 8.6), (9.0, 8.6), (10.0, 7.8), (10.0, 0.01)], (0, -19.0, H), (0, -1, 0), C, M_KNURL, 48)
    teth = [torus_x("TD_Teth%d" % i, 9.3, 0.8, C, M_RUB, 32, 8) for i in range(2)]
    teth[0].data.transform(Matrix.Rotation(math.radians(90), 4, "Y")); teth[0].data.transform(Matrix.Translation(Vector((0, 0, H + 21.5))*MM))
    teth[1].data.transform(Matrix.Rotation(math.radians(90), 4, "Z")); teth[1].data.transform(Matrix.Translation(Vector((0, -20.0, H))*MM))
    # brightness dial on the left, battery cap behind it
    dial = lathe_axis("TD_Dial", [(0, 12.5), (8.5, 12.5), (9.5, 11.4), (9.5, 0.01)], (3.0, 18.0, H), (0, 1, 0), C, M_ANOD, 64)
    radial_ribs(dial, (3.0, 18.0, H), (0, 1, 0), 12.5, 30, 1.2, 0.6, 9.5, C)
    tick = box("TD_Tick", 2.6, 3.4, 27.0, 27.6, H + 9.0, H + 12.6, C, M_WHITE)
    batt = lathe_axis("TD_Batt", [(0, 9.0), (6.5, 9.0), (7.5, 8.0), (7.5, 0.01)], (-12.0, 17.0, H), (0, 1, 0), C, M_ANOD, 48)
    slotc = box("TD_BattSlot", -16.5, -7.5, 23.0, 26.0, H - 0.6, H + 0.6, C)
    boolean(batt, [slotc])
    # mount: ring clamp, split on the right with two cap screws, riser, rail clamp and QD lever
    ring = front("TD_Ring", [{"outer": circle(20.2, 0, H, 64), "holes": [circle(R_T + 0.02, 0, H, 64)]}], -14, 14, C, M_ANOD_M, bev=0.8)
    riser = slab("TD_Riser", [[(-14, 6.0), (14, 6.0), (14, H - 14), (-14, H - 14)]], -9.5, 9.5, C, M_ANOD_M, bev=1.0)
    ear = front("TD_Ear", [rrect(9.0, 16.0, 2.0, -21.5, H - 3)], -14, 14, C, M_ANOD_M, bev=0.6)
    split = box("TD_Split", -15, 15, -26, -17, H - 0.4, H + 0.4, C)
    boolean(ring, [split]); boolean(ear, [box("TD_Split2", -15, 15, -26, -17, H - 3.4, H - 2.6, C)])
    rs = [screw_head("TD_RingScrew%d" % i, (x, -26.0, H - 3), (0, -1, 0), 2.8, 2.6, C, M_STEEL) for i, x in enumerate((-7.0, 7.0))]
    clamp = front("TD_Clamp", [[(-13.5, 0.0), (13.5, 0.0), (13.5, 6.5), (9.5, 9.0), (-9.5, 9.0), (-13.5, 6.5)]], -19, 19, C, M_ANOD_M, bev=0.8)
    jaw_cut = xsec("TD_JawCut", [(-10.7, -1), (10.7, -1), (10.7, 1.0), (7.9, 3.8), (-7.9, 3.8), (-10.7, 1.0)], -25, 25, C)
    boolean(clamp, [jaw_cut])
    lug = box("TD_Lug", -2.5, 2.5, -10.6, 10.6, -1.0, 1.0, C, M_STEEL)         # recoil lug sits in a rail slot
    # QD lever on the right side, folded flat along the clamp
    lev_p = lathe_axis("TD_LevPivot", [(0, 5.0), (4.0, 5.0), (4.6, 4.2), (4.6, 0.01)], (-8.0, -13.5, 3.4), (0, -1, 0), C, M_STEEL, 32)
    lever = slab("TD_Lever", [[(-10.5, 1.6), (26.0, 3.0), (27.5, 4.2), (26.0, 5.6), (-10.5, 6.8)]], -19.6, -17.6, C, M_STEEL, bev=0.5)
    # flip caps: front cap stands up off its hinge, rear (clear) cap swung out to the left
    fcap = lathe_axis("TD_FCap", [(0, 19.6), (7.0, 19.6), (7.0, 18.6), (2.2, 18.6), (2.2, 0.01), (0, 0.01)], (0, 0, 0), (1, 0, 0), C, M_POLY, 48)
    fh = box("TD_FHinge", 0, 9, -5, 5, 18.5, 23.0, C, M_POLY)
    fcap = joinp("TD_FCapJ", [fcap, fh])
    fcap.data.transform(Matrix.Translation((0, 0, -21.0*MM)))
    fcap.data.transform(Matrix.Rotation(math.radians(-100), 4, "Y"))
    fcap.data.transform(Matrix.Translation(Vector((62.0, 0, H + 21.0))*MM))
    band_f = tube("TD_FBand", 58.0, 66.5, 18.9, 18.0, C, M_RUB, 64, H)
    rcap = lathe_axis("TD_RCap", [(0, 19.6), (6.0, 19.6), (6.0, 18.6), (1.8, 18.6), (1.8, 0.01), (0, 0.01)], (0, 0, 0), (-1, 0, 0), C, M_POLY, 48)
    rlens = lathe_axis("TD_RCapLens", [(0.4, 0.01), (0.4, 16.0), (1.4, 16.0), (1.4, 0.01)], (0, 0, 0), (-1, 0, 0), C, L_CLEAR, 48)
    rcut = cyl("TD_RCapCut", -3, 0.2, 16.0, 0, 0, C, None, 48)
    boolean(rcap, [rcut])
    rh = box("TD_RHinge", -8, 0, 17.5, 23.0, -5, 5, C, M_POLY)
    rcap = joinp("TD_RCapJ", [rcap, rh])
    for o in (rcap, rlens):
        o.data.transform(Matrix.Translation((0, -21.0*MM, 0)))
        o.data.transform(Matrix.Rotation(math.radians(-105), 4, "Z"))
        o.data.transform(Matrix.Translation(Vector((-62.0, 21.0, H))*MM))
    band_r = tube("TD_RBand", -66.5, -58.0, 18.9, 18.0, C, M_RUB, 64, H)
    # lenses: rear plain glass, front glass carries the dot
    lr = lathe_x("TD_LensRear", [(-58.6, 0.01), (-58.6, 12.25), (-57.4, 12.25), (-57.4, 0.01)], C, L_CLEAR, 64, H)
    lf = lathe_x("TD_LensFront", [(57.4, 0.01), (57.4, 12.25), (58.6, 12.25), (58.6, 0.01)], C, L_DOT, 64, H)
    add_info("Opt_TubeDot", axis_height=H, eye_end=-66.0, front_end=66.0, clamp_len=38.0, eye_relief=0.0, magnification=1.0,
             dot_moa=2.0, lens_x=58.0, lens_r=12.2)
    return C

# ================================================================ 3. 4x32 prism sight
def build_prism():
    C = asset("Opt_Prism4x")
    H = 33.0
    # objective housing (front), prism housing (middle), ocular (rear) as one lofted body
    def sec(x):
        # front: round 46 mm; middle: squarer body with flat top and sides; rear: 34 mm ocular
        if x >= 22:
            r = lerp_tab([(22, 21.0), (30, 23.0), (70, 23.0), (74, 21.5)], x)
            return [(y, z + H) for y, z in circle(r, 0, 0, 64)]
        if x >= -42:
            hw = lerp_tab([(-42, 18.0), (-30, 20.5), (22, 21.0)], x)
            zt = lerp_tab([(-42, 18.0), (-30, 21.5), (22, 21.5)], x)
            return [(y, z + H) for y, z in superq(hw, -17.5, zt, 3.6, 3.0, 64)]
        r = lerp_tab([(-74, 17.2), (-60, 15.5), (-48, 15.5), (-42, 17.5)], x)
        return [(y, z + H) for y, z in circle(r, 0, 0, 64)]
    xs = [-74, -73, -70, -66, -62, -58, -54, -50, -48, -45, -42.5, -42, -38, -34, -30, -20, -10, 0, 10, 20, 21.9, 22, 26, 30, 40, 50, 60, 70, 72, 74]
    body = xloft("P4_Body", xs, sec, C, M_ANOD)
    bevel_mod(body, 0.6, 2, 40, apply=True)
    # lens recesses front and back, sunshade lip on the objective
    boolean(body, [cyl("P4_FRec", 66, 80, 17.6, 0, H, C, None, 64), cyl("P4_RRec", -80, -69.5, 13.2, 0, H, C, None, 64)])
    # eyepiece ring with grip ribs
    eye = tube("P4_EyeRing", -74.5, -64.0, 17.8, 13.4, C, M_RUB, 64, 0)
    flutes(eye, -74, -64.5, 17.8, 36, 1.4, 0.6, C)
    eye.data.transform(Matrix.Translation((0, 0, H*MM)))
    # adjustment caps under protective covers: elevation on top, windage on the right
    cap_e = lathe_axis("P4_CapE", [(0, 9.6), (8.0, 9.6), (9.0, 8.8), (9.0, 0.01)], (2.0, 0, H + 21.2), (0, 0, 1), C, M_ANOD, 48)
    radial_ribs(cap_e, (2.0, 0, H + 21.2), (0, 0, 1), 9.6, 24, 1.5, 0.6, 8.0, C)
    cap_w = lathe_axis("P4_CapW", [(0, 9.6), (8.0, 9.6), (9.0, 8.8), (9.0, 0.01)], (2.0, -20.6, H), (0, -1, 0), C, M_ANOD, 48)
    radial_ribs(cap_w, (2.0, -20.6, H), (0, -1, 0), 9.6, 24, 1.5, 0.6, 8.0, C)
    # illumination dial on the left, with the setting marks
    dial = lathe_axis("P4_Illum", [(0, 11.0), (7.0, 11.0), (8.0, 10.0), (8.0, 0.01)], (-16.0, 20.4, H + 2.0), (0, 1, 0), C, M_ANOD, 64)
    radial_ribs(dial, (-16.0, 20.4, H + 2.0), (0, 1, 0), 11.0, 28, 1.1, 0.5, 8.0, C)
    marks = [box("P4_Mark%d" % i, -16.4, -15.6, 20.0, 20.8, H + 2.0 + 11.6 + 0.0, H + 2.0 + 13.2, C, M_WHITE) for i in range(1)]
    # short backup-sight rail on top behind the elevation cap
    tr = pic_rail("P4_TopRail", -36, -14, H + 21.0 - 4.2, C, M_ANOD, slots=True, half_base=7.0)
    # integrated mount: base with two cross bolts and big thumb nuts on the left
    base = slab("P4_Base", [[(-34, 3.0), (20, 3.0), (20, 11.0), (12, H - 14.0), (-28, H - 14.0), (-34, 11.0)]], -12.0, 12.0, C, M_ANOD_M, bev=1.2)
    clamp = front("P4_Clamp", [[(-14.0, 0.0), (14.0, 0.0), (14.0, 6.8), (10.0, 9.0), (-10.0, 9.0), (-14.0, 6.8)]], -32, 18, C, M_ANOD_M, bev=0.8)
    jaw = xsec("P4_Jaw", [(-10.7, -1), (10.7, -1), (10.7, 1.0), (7.9, 3.8), (-7.9, 3.8), (-10.7, 1.0)], -40, 26, C)
    boolean(clamp, [jaw])
    lugs = [box("P4_Lug%d" % i, x - 2.5, x + 2.5, -10.6, 10.6, -1.0, 1.0, C, M_STEEL) for i, x in enumerate((-22.0, 8.0))]
    bolts = []
    for i, x in enumerate((-22.0, 8.0)):
        bolts.append(cyl_y("P4_Bolt%d" % i, -15.5, 15.0, 2.5, x, 3.6, C, M_STEEL, 24))
        nut = lathe_axis("P4_Nut%d" % i, [(0, 7.5), (2.0, 8.6), (8.0, 8.6), (9.5, 7.2), (9.5, 0.01)], (x, 14.0, 3.6), (0, 1, 0), C, M_KNURL, 32)
        radial_ribs(nut, (x, 14.0, 3.6), (0, 1, 0), 8.6, 12, 2.2, 1.0, 9.5, C)
        bolts.append(nut)
        bolts.append(lathe_axis("P4_BoltHead%d" % i, [(0, 4.6), (3.0, 4.6), (3.6, 3.8), (3.6, 0.01)], (x, -14.0, 3.6), (0, -1, 0), C, M_STEEL, 6))
    # lenses: ocular shows the magnified picture, objective is coated glass
    lo = lathe_x("P4_LensOcular", [(-70.2, 0.01), (-70.2, 13.3), (-69.2, 13.3), (-69.2, 0.01)], C, L_SCOPE, 64, H)
    lf = lathe_x("P4_LensObjective", [(65.6, 0.01), (65.6, 17.7), (67.0, 17.7), (67.0, 0.01)], C, L_OBJ, 64, H)
    add_info("Opt_Prism4x", axis_height=H, eye_end=-74.5, front_end=74.0, clamp_len=52.0, clamp_center=-7.0, eye_relief=65.0,
             magnification=4.0, true_fov_deg=7.0, exit_pupil_mm=8.0, ocular_x=-69.7, ocular_r=13.3, objective_x=66.3, objective_r=17.7)
    return C

# ================================================================ mounts
def build_mount_m16():
    C = asset("Mount_M16")
    # carry handle top (probed from the M16 build): z = 61.2 at x=-100 falling to 53.0 at x=0; rear sight base top 63 at -147
    top = lambda x: 63.0 if x < -104 else 61.2 + (x + 100)*(53.0 - 61.2)/100.0
    zb = 64.6                                      # underside of the rail base (clears the rear sight drum, 62.5)
    x0, x1 = -150.0, 6.0
    # base: flat top, a tongue that follows the handle top, side skirts hug the handle
    outline = [(x0, zb), (x1, zb), (x1, top(x1) + 0.2)] + [(x, top(x) + 0.2) for x in range(0, -104, -8)] + [(-104, top(-103.9) + 0.2), (-104, zb - 0.6), (x0, zb - 0.6)]
    base = slab("MM_Base", [outline], -10.6, 10.6, C, M_ANOD, bev=1.0)
    sk = []
    for s in (1, -1):
        pts = [(-100, top(-100) + 2.0), (-100, top(-100) - 5.0)] + [(x, top(x) - 5.0) for x in range(-92, 6, 8)] + [(4, top(4) - 5.0), (4, top(4) + 2.0)]
        sk.append(slab("MM_Skirt%d" % (s > 0), [pts[:2] + pts[2:] + [(x, top(x) + 2.0) for x in range(4, -100, -8)]], s*9.7, s*12.0, C, M_ANOD, bev=0.6))
    rail = pic_rail("MM_Rail", x0, x1, zb + 0.0, C, M_ANOD, half_base=10.6)
    base = joinp("MM_BaseJ", [base, rail] + sk)
    # thumbscrew: rod down through the handle, big knurled wheel inside the handle window
    rod = cyl_z("MM_Rod", 30.0, zb + 3, 3.0, -52.0, 0, C, M_STEEL, 24)
    wheel = lathe_axis("MM_Wheel", [(0, 9.0), (1.0, 10.5), (6.0, 10.5), (7.0, 9.0), (7.0, 0.01), (0, 0.01)], (-52.0, 0, 29.0), (0, 0, 1), C, M_KNURL, 48)
    radial_ribs(wheel, (-52.0, 0, 29.0), (0, 0, 1), 10.5, 30, 1.4, 0.7, 7.0, C)
    # rear relief over the aperture drum so the sight still flips
    boolean(base, [box("MM_Relief", -146, -128, -8, 8, zb - 2, zb + 2.2, C)])
    add_info("Mount_M16", rail_x0=x0, rail_x1=x1, rail_top=zb + 9.4, bone="Root")
    return C

def build_mount_ak():
    C = asset("Mount_AK")
    # side rail plate on the left of the receiver (receiver side at y=12.6), riveted
    plate = slab("MA_Plate", [[(-142, -8.0), (-38, -8.0), (-38, 8.0), (-142, 8.0)]], 12.75, 15.5, C, M_PARK, bev=0.5)
    dov = xsec("MA_Dovetail", [(15.4, -7.0), (18.6, -9.0), (18.6, 9.0), (15.4, 7.0)], -138, -42, C, M_PARK)
    rv = [lathe_axis("MA_Rivet%d" % i, [(0, 2.6), (0.6, 2.4), (1.0, 1.4), (1.1, 0.01)], (x, 15.5, z), (0, 1, 0), C, M_PARK, 16)
          for i, (x, z) in enumerate(((-136, -5.5), (-136, 5.5), (-44, -5.5), (-44, 5.5)))]
    rail_plate = joinp("MA_RailPlate", [plate, dov] + rv)
    # mount body: clamp block on the dovetail, upright wall, bridge over the dust cover, rail on top
    zt = 40.0
    clamp = slab("MA_Clamp", [[(-136, -11.0), (-44, -11.0), (-44, 11.0), (-136, 11.0)]], 18.0, 29.0, C, M_ANOD, bev=1.2)
    groove = xsec("MA_Groove", [(15.0, -7.2), (18.8, -9.2), (18.8, 9.2), (15.0, 7.2)], -150, -30, C)
    wall = slab("MA_Wall", [[(-140, 9.0), (-40, 9.0), (-40, zt + 6), (-140, zt + 6)]], 22.0, 29.0, C, M_ANOD, bev=1.2)
    bridge = front("MA_Bridge", [[(29.0, zt), (29.0, zt + 7.0), (-12.0, zt + 7.0), (-14.0, zt + 5.0), (-14.0, zt), ]], -150, -36, C, M_ANOD, bev=1.0)
    rail = pic_rail("MA_Rail", -150, -36, zt + 7.0, C, M_ANOD, half_base=10.0)
    body = joinp("MA_Body", [clamp, wall, bridge, rail])
    boolean(body, [groove])
    # lightening windows in the wall
    win = [slab("MA_Win%d" % i, [rbox_pts(x - 14, x + 14, 16, zt - 3, 3.0)], 20.0, 31.0, C) for i, x in enumerate((-112, -68))]
    boolean(body, win)
    # cam lever and tension nut on the outside of the clamp
    lev_p = lathe_axis("MA_LevPivot", [(0, 6.0), (3.0, 6.0), (3.6, 5.0), (3.6, 0.01)], (-60.0, 29.0, 0.0), (0, 1, 0), C, M_STEEL, 32)
    lever = slab("MA_Lever", [[(-62, -3.6), (-112, -2.0), (-116, 0.0), (-112, 2.0), (-62, 3.6)]], 29.2, 31.8, C, M_STEEL, bev=0.6)
    nut = lathe_axis("MA_Nut", [(0, 6.5), (4.0, 6.5), (4.6, 5.6), (4.6, 0.01)], (-120.0, 29.0, 0.0), (0, 1, 0), C, M_KNURL, 32)
    radial_ribs(nut, (-120.0, 29.0, 0.0), (0, 1, 0), 6.5, 16, 1.4, 0.6, 4.6, C)
    add_info("Mount_AK", rail_x0=-150.0, rail_x1=-36.0, rail_top=zt + 7.0 + 9.4, bone="Root")
    return C

def rbox_pts(x0, x1, z0, z1, r):
    from shapely.geometry import box as sbox
    P = sbox(x0, z0, x1, z1).buffer(-r, join_style=1).buffer(r, join_style=1)
    return list(P.exterior.coords)[:-1]

def build_mount_fal():
    C = asset("Mount_FAL")
    zc = 25.5                         # top cover
    zb = 29.0
    x0, x1 = -228.0, -34.0
    base = front("MF_Base", [[(-12.4, zc), (12.4, zc), (13.6, zc + 1.2), (13.6, zb), (-13.6, zb), (-13.6, zc + 1.2)]], x0, x1, C, M_ANOD, bev=0.6)
    rail = pic_rail("MF_Rail", x0, x1, zb, C, M_ANOD, half_base=11.0)
    # side clamp plates (rear half, clear of the carry handle and the charging handle's path)
    sides = []
    for s in (1, -1):
        zlow = 12.0 if s > 0 else 9.0
        sides.append(slab("MF_Side%d" % (s > 0), [[(-224, zlow), (-120, zlow), (-120, zb), (-224, zb)]], s*16.05, s*18.6, C, M_ANOD, bev=0.6))
        for x in (-206.0, -140.0):
            sides.append(screw_head("MF_Screw%d_%d" % (s > 0, x), (x, s*18.6, zlow + 6.0), (0, s, 0), 3.2, 2.2, C, M_STEEL))
    cap = front("MF_Bridge", [[(-18.6, zb - 3.0), (18.6, zb - 3.0), (18.6, zb), (-18.6, zb)]], -224, -120, C, M_ANOD, bev=0.5)
    body = joinp("MF_Body", [base, rail, cap] + sides)
    add_info("Mount_FAL", rail_x0=x0, rail_x1=x1, rail_top=zb + 9.4, bone="Root")
    return C

def build_plate(gun, x0, x1, z_slide, rs, width, origin_x):
    """slide plate: sits on the slide top over the rear sight dovetail; rs = rear sight box (x0, x1, half_w, top)"""
    C = asset("Mount_" + gun)
    th = rs[3] - z_slide + 1.2
    zt = z_slide + th
    plate = plan("PL_" + gun, [[(x0, -width/2), (x1 - 3, -width/2), (x1, -width/2 + 3), (x1, width/2 - 3), (x1 - 3, width/2), (x0, width/2)]], z_slide, zt, C, M_STEEL, bev=0.6)
    pocket = box("PL_Pocket_" + gun, rs[0] - 0.8, rs[1] + 0.8, -rs[2] - 0.8, rs[2] + 0.8, z_slide - 1, rs[3] + 0.4, C)
    boolean(plate, [pocket])
    # bosses that key into the optic, and two screws
    bos = [cyl_z("PL_Boss%d_%s" % (i, gun), zt, zt + 1.2, 2.2, origin_x + dx, 0, C, M_STEEL, 24) for i, dx in enumerate((-12.0, 13.0))]
    scr = [screw_head("PL_Screw%d_%s" % (i, gun), (origin_x + dx, 0, zt), (0, 0, 1), 2.1, 0.8, C, M_STEEL) for i, dx in enumerate((-4.0, 5.0))]
    add_info("Mount_" + gun, plate_top=zt, origin_x=origin_x, bone="Slide")
    return C

# ================================================================ suppressors
def build_suppressor(name, r, length, sleeve, sleeve_r_in, bore, mat, knurl_mat, booster=False, cap_style="flat", inner_to=2.0):
    """r: body radius; length: from the muzzle to the front face; sleeve: how far the mount reaches back over the gun's
    own muzzle device (mm, >= 0); sleeve_r_in: its inner radius; bore: bullet hole radius."""
    C = asset(name)
    parts = []
    if booster:
        # pistol: booster housing (piston + spring) between the barrel and the can, then the main tube
        bh = lathe_x(name + "_Booster", [(0.8, 0.01), (0.8, r*0.66), (1.6, r*0.72), (20.0, r*0.72), (21.0, r*0.66), (21.0, 0.01)], C, M_STEEL, 48)
        flutes(bh, 4.0, 17.0, r*0.72, 6, 3.2, 0.9, C)
        parts.append(bh)
        xb = 21.0
    else:
        # rifle: lock collar over the gun's muzzle device, a ratchet ring, then the tube
        col = lathe_x(name + "_Collar", [(-sleeve, sleeve_r_in), (-sleeve, r*0.84 - 0.6), (-sleeve + 0.6, r*0.84), (-sleeve + 14.0, r*0.84),
                                         (-sleeve + 14.6, r*0.84 - 0.6), (-sleeve + 14.6, sleeve_r_in)], C, knurl_mat, 64)
        boolean(col, [cyl(name + "_ColBore", -sleeve - 2, -sleeve + 20, sleeve_r_in, 0, 0, C, None, 48)])
        flutes(col, -sleeve + 2.0, -sleeve + 12.6, r*0.84, 18, 2.4, 0.9, C)
        latch = box(name + "_Latch", -sleeve + 3.0, -sleeve + 13.0, -2.6, 2.6, r*0.84 - 0.2, r*0.84 + 2.2, C, M_STEEL)
        sl = lathe_x(name + "_Sleeve", [(-sleeve + 14.6, sleeve_r_in), (-sleeve + 14.6, r*0.8), (-sleeve + 22.0, r*0.8), (-sleeve + 24.0, r), (-sleeve + 26.0, r),
                                       (-sleeve + 26.0, sleeve_r_in)], C, mat, 64)
        boolean(sl, [cyl(name + "_SlBore", -sleeve, -sleeve + 30, sleeve_r_in, 0, 0, C, None, 48)])
        parts += [col, latch, sl]
        xb = -sleeve + 26.0
    # main tube with a seam where the front cap threads on; front cap with wrench flats and a slightly domed face
    xf = length
    tubep = lathe_x(name + "_Tube", [(xb, r - 0.6), (xb + 0.6, r), (xf - 14.0, r), (xf - 13.4, r - 0.5), (xf - 13.4, 0.01), (xb, 0.01)], C, mat, 64)
    if not booster:
        boolean(tubep, [cyl(name + "_TubeBore", xb - 1, inner_to, sleeve_r_in, 0, 0, C, None, 48)])
    capp = lathe_x(name + "_Cap", [(xf - 13.0, 0.01), (xf - 13.0, r - 0.5), (xf - 12.4, r), (xf - 3.0, r), (xf, r - 3.0), (xf, bore + 1.2), (xf - 0.8, bore), (xf - 4, bore), (xf - 4, 0.01)], C, mat, 64)
    if cap_style == "flats":
        boolean(capp, [box(name + "_Flat%d" % i, xf - 11, xf - 3.5, -r - 2, r + 2, s*(r - 1.6), s*(r + 4), C) for i, s in enumerate((1, -1))])
    else:
        # castellated (flash-hider-like) front face: four shallow notches
        cs = []
        for i in range(4):
            b = box(name + "_Notch%d" % i, xf - 2.2, xf + 1, -2.0, 2.0, r - 5.5, r + 2, C)
            b.data.transform(Matrix.Rotation(math.radians(45 + 90*i), 4, "X")); cs.append(b)
        boolean(capp, cs)
    boolean(capp, [cyl(name + "_CapBore", xf - 6, xf + 2, bore, 0, 0, C, None, 32)])
    parts += [tubep, capp]
    # end-cap gap ring, index mark and a laser-etched band (no text)
    mark = box(name + "_Index", xf - 22.0, xf - 16.0, -0.6, 0.6, r - 0.15, r + 0.12, C, M_WHITE)
    parts.append(mark)
    add_info(name, length=length, sleeve=sleeve, radius=r, bore=bore, booster=booster)
    return C

# ================================================================ build everything
def build_all():
    build_mini_dot()
    build_tube_dot()
    build_prism()
    build_mount_m16()
    build_mount_ak()
    build_mount_fal()
    # M9: slide top 8.6, rear sight 18.9..26.4 x +-4.6, 12.8 high; 1911: slide top 11.3, rear sight 13.5..21.8 x +-4.0, 15.2 high
    build_plate("M9", 6.0, 58.0, 8.6, (18.9, 26.4, 4.6, 12.8), 21.0, 32.0)
    build_plate("1911", 4.0, 54.0, 11.3, (13.5, 21.8, 4.0, 15.2), 19.0, 29.0)
    # 9 mm: 35 mm can, 190 mm; .45: 38 mm can, 200 mm (both start just ahead of the slide)
    build_suppressor("Sup_9mm", 17.5, 192.0, 0.0, 0.0, 5.0, M_BLK, M_KNURL, booster=True, cap_style="flats")
    build_suppressor("Sup_45", 19.0, 203.0, 0.0, 0.0, 6.4, M_BLK, M_KNURL, booster=True, cap_style="flats")
    # 5.56 over the M16 flash hider (48 mm long, r 11); 7.62 over the AK brake (32 mm, r 11.6) and the FAL hider (82 mm, r 11.2)
    build_suppressor("Sup_556", 19.0, 150.0, 50.0, 12.0, 3.6, M_FDE, M_KNURL_FDE)
    build_suppressor("Sup_AK", 22.0, 175.0, 30.0, 12.4, 4.6, M_FDE, M_KNURL_FDE, inner_to=14.0)  # the AK barrel stub runs 12 mm past the brake
    build_suppressor("Sup_FAL", 22.0, 165.0, 84.0, 12.0, 4.6, M_BLK, M_KNURL)
    for c in bpy.data.collections:
        if c.name.startswith("ATT_"):
            for o in c.objects:
                if o.type == "MESH": finish(o, 35)
    return ATT_INFO

if __name__ in ("__main__", "build"):
    INFO = build_all()
