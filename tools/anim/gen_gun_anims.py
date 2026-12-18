"""Generates the gun animation timelines in Holdover/Data/GunAnims/<GunId>.json.

Format: docs/animation/gun_anim_format.md. Run from the repo root:  python tools/anim/gen_gun_anims.py
Everything is in gun space (mm, degrees, seconds; X forward, Y left, Z up), using the bone pivots and sockets from
docs/weapons/<gun>.md. Edit this file, not the JSON.
"""
import json, math, os, random, sys, zlib

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.environ.get("ANIM_OUT") or os.path.join(ROOT, "Holdover", "Data", "GunAnims")

# ---------------------------------------------------------------- small vector / rigid-transform helpers
def add(a, b): return [a[i] + b[i] for i in range(3)]
def sub(a, b): return [a[i] - b[i] for i in range(3)]
def mul(a, s): return [x * s for x in a]
def dot(a, b): return sum(a[i] * b[i] for i in range(3))
def cross(a, b): return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]
def norm(a):
    l = math.sqrt(dot(a, a)); return [x / l for x in a]
def mat_vec(m, v): return [dot(m[i], v) for i in range(3)]
def mat_mul(a, b): return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
def transpose(m): return [[m[j][i] for j in range(3)] for i in range(3)]
def rot_y(deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg)); return [[c, 0, s], [0, 1, 0], [-s, 0, c]]
def rot_x(deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg)); return [[1, 0, 0], [0, c, -s], [0, s, c]]
def frame(fwd, palm):
    """hand rotation matrix (columns = hand X fwd, Y side, Z palm) from fwd and palm directions"""
    x = norm(fwd); z = norm(sub(palm, mul(x, dot(palm, x)))); y = cross(z, x)
    return [[x[i], y[i], z[i]] for i in range(3)]
def r3(v): return [round(c, 2) + 0.0 for c in v]

# ---------------------------------------------------------------- timeline helpers
CUR = None   # key value null = "whatever the channel was when the action started"

def K(t, v, interp=None):
    k = [round(t, 4), (None if v is None else round(v, 3))]
    if interp: k.append(interp)
    return k

def lerp3(a, b, u): return [x + (y - x) * u for x, y in zip(a, b)]

def hand(t, space, pos, fwd, palm, socket=None, bone=None, interp=None):
    f = norm(fwd); p = norm(sub(palm, mul(f, dot(palm, f))))
    k = {"t": round(t, 4), "space": space, "pos": r3(pos), "fwd": r3(f), "palm": r3(p)}
    if socket: k["socket"] = socket
    if bone: k["bone"] = bone
    if interp: k["interp"] = interp
    return k

def hold(t, interp=None):
    k = {"t": round(t, 4), "hold": True}
    if interp: k["interp"] = interp
    return k

def hand_for_part(part_pos, part_rot, grip):
    """hand target that holds a part (e.g. a magazine) whose pivot sits at part_pos with rotation part_rot (gun space),
    given grip = (pos, fwd, palm) of the hand in the part's own frame (part at rest)"""
    gpos, gfwd, gpalm = grip
    return add(part_pos, mat_vec(part_rot, gpos)), mat_vec(part_rot, gfwd), mat_vec(part_rot, gpalm)

class Action:
    def __init__(self, duration):
        self.d = {"duration": round(duration, 4)}
    def bone(self, name, chan, keys):
        self.d.setdefault("bones", {}).setdefault(name, {})[chan] = keys; return self
    def gun(self, chan, keys, pivot=None):
        g = self.d.setdefault("gun", {})
        if pivot: g["pivot"] = pivot
        g[chan] = keys; return self
    def hand(self, side, keys):
        self.d["hand" + side] = keys; return self
    def fingers(self, side, pose, keys):
        self.d.setdefault("fingers" + side, {})[pose] = keys; return self
    def attach(self, t, side, what):
        self.d.setdefault("attach", []).append([round(t, 4), "hand" + side, what]); return self
    def ev(self, t, name):
        self.d.setdefault("events", []).append([round(t, 4), name]); return self
    def out(self):
        if "events" in self.d: self.d["events"].sort(key=lambda e: e[0])
        if "attach" in self.d: self.d["attach"].sort(key=lambda e: e[0])
        return self.d

# ---------------------------------------------------------------- shared finger poses (degrees per joint, see spec)
FINGER_POSES = {
    #              thumb             index            middle           ring             pinky
    "Grip":         {"thumb": [20, 25, 20], "index": [10, 5, 5],   "middle": [70, 80, 45], "ring": [75, 85, 45], "pinky": [80, 85, 40]},
    "IndexTrigger": {"index": [45, 55, 25]},
    "SupportWrap":  {"thumb": [10, 10, 5],  "index": [55, 60, 35], "middle": [65, 70, 40], "ring": [70, 75, 40], "pinky": [75, 75, 35]},
    "PinchRack":    {"thumb": [35, 20, 15], "index": [60, 80, 40], "middle": [75, 90, 50], "ring": [80, 90, 50], "pinky": [80, 90, 45]},
    "OverhandRack": {"thumb": [5, 10, 10],  "index": [45, 50, 25], "middle": [50, 55, 30], "ring": [50, 55, 30], "pinky": [50, 55, 25]},
    "OverhandRake": {"thumb": [-60, 0, 0],  "index": [45, 40, 20], "middle": [45, 40, 20], "ring": [30, 40, 20], "pinky": [25, 40, 20]},
    "PalmMag":      {"thumb": [30, 20, 10], "index": [15, 10, 5],  "middle": [60, 70, 35], "ring": [65, 75, 35], "pinky": [70, 75, 30]},
    "PalmMagIndex": {"thumb": [30, 20, 10], "index": [0, 0, 0],    "middle": [60, 70, 35], "ring": [65, 75, 35], "pinky": [70, 75, 30]},
    "ClipHold":     {"thumb": [30, 30, 15], "index": [0, 5, 0],    "middle": [35, 40, 20], "ring": [40, 45, 20], "pinky": [45, 50, 20]},
    "ThumbPress":   {"thumb": [-10, 0, 0]},
    "ThumbClear":   {"thumb": [-60, 0, 0]},   # folded back away from the palm
    "Relaxed":      {"thumb": [5, 5, 5],    "index": [10, 15, 10], "middle": [15, 20, 10], "ring": [20, 20, 10], "pinky": [20, 25, 10]},
    # flat, open hand (the mannequin's reference fingers are bent; this straightens them)
    "Open":         {"thumb": [0, 0, 0],    "index": [-10, -20, -10], "middle": [-10, -20, -10], "ring": [-10, -20, -10], "pinky": [-10, -20, -10]},
}

# ---------------------------------------------------------------- gun data (from docs/weapons/*.md)
GUNS = {
    "Pistol_M9": dict(
        kind="pistol", da=True, decocker=True, grip_safety=False,
        slide="Slide", slide_travel=60.0, slide_lock=58.0,
        barrel=dict(follow=9.0, drop_tZ=-1.5, tilt_rotY=0.0),
        hammer="Hammer", hammer_cocked=-60.0,
        trigger="Trigger", trigger_chan="rotY", trigger_sa=5.0, trigger_da=15.0,
        safety="Safety", safety_on=-60.0, safety_off=0.0, safety_side="slide",
        slide_stop="SlideStop", slide_stop_up=8.0, slide_stop_pos=[66, 13.5, -19],
        mag_release="MagRelease", mag_release_chan="tY", mag_release_push=-2.5, mag_release_pos=[43.6, 14, -57.6],
        mag_view_yaw=0.0,
        mag="Magazine", mag_pivot=[42.1, 0, -18], mag_rake=15.0, mag_clear=125.0, mag_len=130.0,
        grip_socket="GripHand", grip_rake=13.0,
        rear_serrations=[16, 0, 2], slide_top_z=8.6, slide_half_width=11.7,
        ejection_port=[86, -9, 4],
        recoil=dict(rotY=-7.0, tX=-14.0, rotZ=0.8, settle=0.24),
        mag_pouch=[140, 120, 40], holster=[40, -190, 40],
    ),
    "Pistol_1911": dict(
        kind="pistol", da=False, decocker=False, grip_safety=True,
        slide="Slide", slide_travel=62.0, slide_lock=60.0,
        barrel=dict(follow=3.0, drop_tZ=-2.0, tilt_rotY=-1.5),
        hammer="Hammer", hammer_cocked=-55.0,
        trigger="Trigger", trigger_chan="tX", trigger_sa=-3.0, trigger_da=-3.0,
        safety="ThumbSafety", safety_on=0.0, safety_off=20.0, safety_side="frame",
        slide_stop="SlideStop", slide_stop_up=6.0, slide_stop_pos=[62, 13.2, -18],
        mag_release="MagRelease", mag_release_chan="tY", mag_release_push=-2.5, mag_release_pos=[50.5, 13.2, -46.3],
        mag_view_yaw=60.0,
        mag="Magazine", mag_pivot=[38.4, 0, -17.7], mag_rake=18.0, mag_clear=120.0, mag_len=110.0,
        grip_socket="GripHand", grip_rake=18.0,
        rear_serrations=[14, 0, 4], slide_top_z=11.3, slide_half_width=11.6,
        ejection_port=[78.5, -9, 5.3],
        recoil=dict(rotY=-9.0, tX=-16.0, rotZ=0.9, settle=0.26),
        mag_pouch=[140, 120, 40], holster=[40, -190, 40],
    ),
    # Glock 17-style striker pistol (2026-12-09). Pivots are the real gun's; replace them with docs/weapons/pistol_g17.md
    # once the model is built. No hammer (the striker is hidden in the slide), no safety lever.
    "Pistol_G17": dict(
        kind="pistol", da=False, decocker=False, grip_safety=False,
        slide="Slide", slide_travel=62.0, slide_lock=58.0,
        barrel=dict(follow=3.0, drop_tZ=0.0, tilt_rotY=-2.5),  # Barrel bone at the muzzle: the tilt drops the chamber end
        hammer=None, hammer_cocked=0.0,
        trigger="Trigger", trigger_chan="rotY", trigger_sa=10.0, trigger_da=10.0,
        safety=None, safety_on=0.0, safety_off=0.0, safety_side="frame",
        slide_stop="SlideStop", slide_stop_up=5.0, slide_stop_pos=[83.5, 12.1, -19.8],
        mag_release="MagRelease", mag_release_chan="tY", mag_release_push=-2.0, mag_release_pos=[54.4, 16.9, -44],
        mag_view_yaw=0.0,
        mag="Magazine", mag_pivot=[50, 0, -19], mag_rake=22.0, mag_clear=130.0, mag_len=125.0,
        grip_socket="GripHand", grip_rake=22.0,
        rear_serrations=[15, 0, 2], slide_top_z=9.0, slide_half_width=12.75,
        ejection_port=[82, -9, 4],
        recoil=dict(rotY=-7.5, tX=-14.0, rotZ=0.8, settle=0.22),
        mag_pouch=[140, 120, 40], holster=[40, -190, 40],
    ),
    "Rifle_AK": dict(
        kind="rifle", style="ak", hold_open=False, safety_blocks_action=True,
        carrier="BoltCarrier", carrier_travel=75.0, bolt="Bolt", bolt_chan="rotX", bolt_unlock=35.0, unlock_dist=8.0,
        charging_handle=None, handle_pos=[-48, -27, 21.5], handle_moves_with_carrier=True,
        trigger="Trigger", trigger_chan="rotY", trigger_pull=12.0,
        selector="Selector", sel_safe=0.0, sel_fire=24.0, sel_auto=12.0, selector_pos=[-60, -17, 12],
        bolt_catch=None,
        mag_release="MagRelease", mag_release_chan="rotY", mag_release_push=-12.0, mag_release_pos=[-82.6, 0, -62],
        mag="Magazine", mag_style="rock", mag_pivot=[-2.7, 0, -29.1], mag_rock=-20.0, mag_clear=60.0, mag_len=170.0,
        mag_grip_center=[-30, 0, -110], mag_base=[40, 0, -198],
        dust_cover=None,
        grip_socket="GripHand", grip_rake=17.0, support_socket="SupportHand", support_radius=21.0,
        recoil=dict(rotY=-4.0, tX=-18.0, rotZ=0.6, settle=0.22),
        mag_pouch=[170, 100, 90],
    ),
    "Rifle_FAL": dict(
        kind="rifle", style="fal", hold_open=True,
        carrier="BoltCarrier", carrier_travel=125.0, bolt="Bolt", bolt_chan="rotY", bolt_unlock=4.0, unlock_dist=10.0,
        charging_handle="ChargingHandle", handle_pos=[11, 30, 3], handle_moves_with_carrier=False,
        trigger="Trigger", trigger_chan="rotY", trigger_pull=10.0,
        selector="Selector", sel_safe=0.0, sel_fire=-90.0, sel_auto=None, selector_pos=[-232, 19.5, -22],
        bolt_catch="BoltCatch", bolt_catch_up=6.0, bolt_catch_pos=[-30, 17.6, -28],
        mag_release="MagRelease", mag_release_chan="rotY", mag_release_push=-12.0, mag_release_pos=[-84, 0, -62],
        mag="Magazine", mag_style="rock", mag_pivot=[0, 0, -36], mag_rock=-15.0, mag_clear=50.0, mag_len=128.0,
        mag_grip_center=[-37, 0, -100], mag_base=[-53, 0, -163],
        dust_cover=None,
        grip_socket="GripHand", grip_rake=20.0, support_socket="SupportHand", support_radius=25.0,
        recoil=dict(rotY=-5.5, tX=-24.0, rotZ=0.7, settle=0.26),
        mag_pouch=[170, 100, 90],
    ),
    "Rifle_M16": dict(
        kind="rifle", style="ar", hold_open=True,
        carrier="BoltCarrier", carrier_travel=95.0, bolt="Bolt", bolt_chan="rotX", bolt_unlock=22.0, unlock_dist=8.0,
        charging_handle="ChargingHandle", handle_pos=[-178, 18, 13.5], handle_moves_with_carrier=False,
        trigger="Trigger", trigger_chan="rotY", trigger_pull=8.0,
        selector="Selector", sel_safe=0.0, sel_fire=-90.0, sel_auto=None, selector_pos=[-131, 17.2, -37.2],
        bolt_catch="BoltCatch", bolt_catch_up=-8.0, bolt_catch_pos=[-60, 16.6, -27],
        mag_release="MagRelease", mag_release_chan="tY", mag_release_push=3.0, mag_release_pos=[-67, -16.7, -37],
        mag="Magazine", mag_style="straight", mag_pivot=[-29, 0, -14], mag_axis=[0, 0, -1], mag_clear=170.0, mag_len=175.0,
        mag_grip_center=[-29, 0, -100], mag_base=[-40, 0, -189],
        dust_cover="DustCover", dust_open=100.0,
        grip_socket="GripHand", grip_rake=24.0, support_socket="SupportHand", support_radius=27.0,
        recoil=dict(rotY=-3.2, tX=-13.0, rotZ=0.4, settle=0.19),
        mag_pouch=[170, 100, 90],
    ),
    "Carbine_AR": dict(legacy=True,     # the AR-15 carbine keeps its earlier timelines unchanged
        kind="rifle", style="ar", hold_open=True,
        carrier="BoltCarrier", carrier_travel=95.0, bolt="Bolt", bolt_chan="rotX", bolt_unlock=22.0, unlock_dist=8.0,
        charging_handle="ChargingHandle", handle_pos=[-168, 20, 13], handle_moves_with_carrier=False,
        trigger="Trigger", trigger_chan="rotY", trigger_pull=8.0,
        selector="Selector", sel_safe=0.0, sel_fire=-90.0, sel_auto=None, selector_pos=[-128, 16, -26],
        bolt_catch="BoltCatch", bolt_catch_up=-8.0, bolt_catch_pos=[-68, 16, -22],
        mag_release="MagRelease", mag_release_chan="tY", mag_release_push=3.0, mag_release_pos=[-73, -16, -36],
        mag="Magazine", mag_style="straight", mag_pivot=[-29, 0, -11], mag_axis=[0, 0, -1], mag_clear=170.0, mag_len=190.0,
        mag_grip_center=[-29, 0, -100],
        dust_cover="DustCover", dust_open=100.0,
        grip_socket="GripHand", grip_rake=25.0, support_socket="SupportHand", support_radius=22.0,
        recoil=dict(rotY=-3.0, tX=-12.0, rotZ=0.4, settle=0.18),
        mag_pouch=[170, 100, 90],
    ),
}

# Bolt-action rifles (style "bolt"): the shooting hand works the bolt; numbers from docs/weapons/rifle_mosin.md.
# The gun code turns the bolt (LockingMotion) over the first part of its travel, so the timelines key only the bolt's
# travel (BoltOpen, which drives the rack through the bolt's track) and fire ActionClose when the hand starts pushing
# it home (BoltClose); the gun then runs it forward in SpringReturnTime and turns it down.
GUNS["Rifle_Mosin"] = dict(
    kind="rifle", style="bolt",
    bolt="Bolt", bolt_travel=95.0, bolt_turn=-90.0, bolt_turn_frac=0.06, knob=[-76.0, -46.0, 0.0], push_time=0.22,
    trigger="Trigger", trigger_pull=12.0,
    floor_latch=[-100.0, 0.0, -84.0], magwell=[-47.0, 0.0, 12.0],
    grip_socket="GripHand", grip_rake=35.0, support_socket="SupportHand", support_radius=22.0,
    recoil=dict(rotY=-3.0, tX=-22.0, rotZ=0.5, settle=0.3),
    ammo_pouch=[120, -170, 70],
    cycle_gun=dict(tX=60.0, tZ=-45.0, rotX=-12.0),      # rifle eased forward and down off the cheek while the bolt works
    load_gun=dict(tX=-40.0, tZ=-60.0, rotX=-15.0),      # top of the action turned toward the eyes to load it
)

# SKS-style carbine (numbers from docs/weapons/rifle_sks.md): AK-like gas action with the charging handle on the carrier
# (overhand rake), but a fixed 10-round magazine loaded through the open action from a stripper clip or round by round,
# emptied by swinging the magazine open (FloorPlateDump), and a safety behind the trigger. The follower holds the
# carrier open on an empty magazine (hold_open, no bolt catch lever).
GUNS["Rifle_SKS"] = dict(
    kind="rifle", style="ak", fixed_mag=True, hold_open=True, safety_blocks_action=False,
    carrier="BoltCarrier", carrier_travel=90.0, bolt="Bolt", bolt_chan="rotY", bolt_unlock=5.0, unlock_dist=10.0,
    charging_handle=None, handle_pos=[-5, -17, 10], handle_moves_with_carrier=True,
    rake_p0=[28, 15, 45],       # palm on the receiver cover, little finger just ahead of the knob (AK: [-15, 15, 48])
    trigger="Trigger", trigger_chan="rotY", trigger_pull=10.0,
    selector="Safety", sel_safe=20.0, sel_fire=0.0, sel_auto=None, selector_pos=[-190, 0, -58], safety_finger=True,
    bolt_catch=None, dust_cover=None,
    floor_latch=[-60.0, 0.0, -88.0], magwell=[-30.0, 0.0, 6.0],
    grip_socket="GripHand", grip_rake=34.0, support_socket="SupportHand", support_radius=22.0,
    recoil=dict(rotY=-3.5, tX=-18.0, rotZ=0.5, settle=0.24),
    mag_pouch=[170, 100, 90], ammo_pouch=[120, -170, 70],
    load_gun=dict(tX=-40.0, tZ=-60.0, rotX=-15.0),
)

# Lever-action rifles (style "lever"; numbers from docs/weapons/rifle_lever.md). The fingers stay in the lever's loop:
# LeverOpen swings the loop down and forward (the timeline keys the bolt's travel, which drives the action; the gun
# turns the lever, drops the locking bolt and cocks the hammer from it), LeverClose fires ActionClose as the hand
# starts pulling the loop back up (the gun runs the bolt home). Rounds go in one at a time through the loading gate
# on the right side of the receiver, with the action shut (RoundLoad).
GUNS["Rifle_Lever"] = dict(
    kind="rifle", style="lever",
    bolt="Bolt", bolt_travel=75.0, lever="Lever", lever_pivot=[-76.0, 0.0, -37.0], lever_open=-55.0,
    lever_link="LeverLink", link_open=-10.0, carrier="Carrier", carrier_up=-13.0, gate="LoadingGate", gate_push=-18.0,
    push_time=0.16, trigger="Trigger", trigger_pull=10.0,
    magwell=[-36.0, -14.6, -16.4],
    grip_socket="GripHand", grip_rake=35.0, support_socket="SupportHand", support_radius=20.0,
    recoil=dict(rotY=-3.5, tX=-20.0, rotZ=0.5, settle=0.28),
    ammo_pouch=[150, -220, 70],   # further out than the bolt guns: the forearm sank into the side of the chest
    load_gun=dict(tX=-40.0, tZ=-60.0, rotX=-35.0),     # rolled so the loading gate on the right faces up toward the eyes
)

# ---------------------------------------------------------------- hand holds
def grip_hold(g):
    """shooting (right) hand on the pistol grip: palm on the right panel, fingers around the front strap"""
    r = math.radians(g["grip_rake"])
    axis = [-math.sin(r), 0, -math.cos(r)]          # down the grip
    perp = [math.cos(r), 0, -math.sin(r)]           # forward, square to the grip
    fwd = norm(add(mul(perp, 0.87), mul(axis, 0.5)))
    return {"socket": g["grip_socket"], "pos": [0, -17, 0], "fwd": r3(fwd), "palm": [0, 1, 0]}

def support_hold(g):
    if g["kind"] == "pistol":   # thumbs-forward grip: left palm on the left panel, fingers over the shooting hand's fingers
        return {"socket": g["grip_socket"], "pos": [8, 24, -12], "fwd": r3(norm([0.55, -0.3, -0.78])), "palm": [0, -1, 0]}
    # rifle: left hand under the handguard, palm up, fingers curling round the right side
    return {"socket": g["support_socket"], "pos": [0, 0, -g["support_radius"]], "fwd": r3(norm([0.35, -0.85, 0.2])), "palm": [0, 0, 1]}

def H(t, h, interp=None):
    return hand(t, "gun", h["pos"], h["fwd"], h["palm"], socket=h["socket"], interp=interp)

# ---------------------------------------------------------------- mag geometry
def mag_axis(g):
    if g.get("mag_axis"): return norm(g["mag_axis"])
    r = math.radians(g.get("mag_rake", 0.0)); return [-math.sin(r), 0, -math.cos(r)]

def mag_grip(g):
    """left hand on the magazine, in the mag's own (rest) frame relative to its pivot"""
    if g["kind"] == "pistol":   # palm under the base plate, index finger along the front
        ax = mag_axis(g); fwdv = [math.cos(math.radians(g["mag_rake"])), 0, -math.sin(math.radians(g["mag_rake"]))]
        return (mul(ax, g["mag_len"] + 4), fwdv, mul(ax, -1))
    c = sub(g["mag_grip_center"], g["mag_pivot"])          # rifle: hand wrapped round the mag body from the left
    # fingers forward round the front of the mag (the old fingers-down grip put the wrist above the hand, which
    # lifted the elbow up beside the face)
    f = [0.25, -0.35, -0.9] if g.get("legacy") else MAG_F
    return (add(c, [0, 30, 0]), norm(f), [0, -1, 0])

def mag_pose_out(g, s):
    """(translation, rotation) of the Magazine bone when pulled s mm out (pistols/AR: along the axis)"""
    return mul(mag_axis(g), s), [[1, 0, 0], [0, 1, 0], [0, 0, 1]]

def mag_tracks_along(a, g, keys):
    """keys: [(t, s_mm, interp)] -> tX/tZ tracks of the Magazine bone along its axis"""
    ax = mag_axis(g)
    a.bone(g["mag"], "tX", [K(t, ax[0] * s, i) for t, s, i in keys])
    a.bone(g["mag"], "tZ", [K(t, ax[2] * s, i) for t, s, i in keys])

MAG_F = json.loads(os.environ.get("ANIM_TUNE", "{}")).get("mag_f", [0.25, -0.35, -0.9])
PEEL_F = json.loads(os.environ.get("ANIM_TUNE", "{}")).get("peel_f", [0.95, -0.2, 0.15])

def hand_on_mag(t, g, s=0.0, rock=0.0, extra=None, tilt=0.0, interp=None, side=0.0):
    """left-hand target holding the mag at s mm out (along axis) or rocked `rock` degrees about its pivot,
    then rolled `tilt` degrees about the gun's X axis (to show the top round)"""
    trans = mul(mag_axis(g), s) if g.get("mag_style", "straight") != "rock" else (extra or [0, 0, 0])
    R = mat_mul(rot_x(tilt), rot_y(rock))
    gp, gf, gpl = mag_grip(g)
    pos = add(add(add(g["mag_pivot"], trans), mat_vec(R, gp)), [0, side, 0])
    return hand(t, "gun", pos, mat_vec(R, gf), mat_vec(R, gpl), interp=interp)

# ---------------------------------------------------------------- recoil + fire cycle pieces
def recoil(a, g, t0):
    rc = g["recoil"]; s = rc["settle"]
    a.gun("rotY", [K(0, 0), K(t0, 0, "lin"), K(t0 + 0.028, rc["rotY"]), K(t0 + s, 0)], pivot=g["grip_socket"])
    a.gun("tX", [K(0, 0), K(t0, 0, "lin"), K(t0 + 0.022, rc["tX"]), K(t0 + s, 0)])
    a.gun("rotZ", [K(0, 0), K(t0, 0, "lin"), K(t0 + 0.035, rc["rotZ"]), K(t0 + s, 0)])

# ---------------------------------------------------------------- PISTOL actions
def pistol_actions(g):
    A = {}
    gh, sh = grip_hold(g), support_hold(g)
    trig, tch = g["trigger"], g["trigger_chan"]
    ax = mag_axis(g)

    def fire(da=False):
        # the game code cycles slide, barrel and hammer from recoil, so this only keys the trigger press
        # (and the M9's double-action hammer rise up to the break), the trigger finger and the whole-gun recoil
        brk = 0.30 if da else 0.06
        a = Action(brk + g["recoil"]["settle"] + 0.06)
        pull = g["trigger_da"] if da else g["trigger_sa"]
        if da:
            a.bone(trig, tch, [K(0, 0, "lin"), K(brk, pull, "easeOut"), K(brk + 0.14, 0)])
            a.bone(g["hammer"], "rotY", [K(0, 0, "lin"), K(brk - 0.004, g["hammer_cocked"], "lin"), K(brk, 0)])
        else:
            a.bone(trig, tch, [K(0, 0, "easeIn"), K(brk, pull, "easeOut"), K(brk + 0.10, 0)])
        if g["grip_safety"]:
            a.bone("GripSafety", "rotY", [K(0, -6)])
        # no whole-gun kick here: recoil is physical and random per shot, done in code (Player/HoldoverCharacter)
        a.fingers("R", "IndexTrigger", [K(0, 0.7, "easeIn"), K(brk, 1), K(brk + 0.10, 0.7)])
        a.ev(brk - 0.002, "HammerDrop").ev(brk, "ShotBreak").ev(brk + 0.09, "TriggerReset")
        return a.out()

    A["Fire"] = fire()
    if g["da"]:
        A["FireDA"] = fire(da=True)

    # dry fire (hammer cocked, nothing in the chamber)
    a = Action(0.25)
    a.bone(trig, tch, [K(0, 0, "easeIn"), K(0.07, g["trigger_sa"], "easeOut"), K(0.20, 0)])
    if g["hammer"]:
        a.bone(g["hammer"], "rotY", [K(0.068, g["hammer_cocked"], "lin"), K(0.072, 0)])
    a.fingers("R", "IndexTrigger", [K(0, 0.7), K(0.07, 1), K(0.2, 0.7)])
    a.ev(0.072, "HammerDrop").ev(0.072, "Sound:DryFire")
    A["DryFire"] = a.out()

    # rack the slide, overhand (whatever is in the chamber comes out, the next round goes in)
    # reload workspace: the gun comes in closer and a little higher, muzzle tipped up and the magwell turned toward the
    # support hand, so the eyes see the magazine leave and go in
    WS = {"tX": -60.0, "tZ": 40.0, "rotY": -20.0, "rotX": -15.0}

    def rack(lock_open=False, from_locked=False, start_pose=None, pinch=False):
        a = Action(0.85 if lock_open else 0.78)
        sp = start_pose or {}
        tr, lk = g["slide_travel"], g["slide_lock"]
        top = [g["rear_serrations"][0], 0, g["slide_top_z"] + 4]          # palm centre over the rear of the slide
        if pinch:   # thumb and index pinch the rear serrations from behind (the press check's grip), not the whole hand
            top = [g["rear_serrations"][0] + 10, 0, g["slide_top_z"] + 6]
        # the gun comes in a little and drops into the workspace in front of the chest, canted, so the support arm
        # works it well below the eyes (brought close and high, the forearm crossed right in front of the face)
        a.gun("tX", [K(0, sp.get("tX", 0)), K(0.16, -40), K(0.58, -40), K(0.75, 0)], pivot=g["grip_socket"])
        a.gun("tZ", [K(0, sp.get("tZ", 0)), K(0.16, -70), K(0.58, -70), K(0.75, 0)])
        a.gun("rotX", [K(0, sp.get("rotX", 0)), K(0.16, -25), K(0.58, -25), K(0.75, 0)])
        if sp.get("rotY"):
            a.gun("rotY", [K(0, sp["rotY"]), K(0.16, 0)])
        start = -lk if from_locked else 0
        grab, pulled = 0.22, 0.36
        a.bone(g["slide"], "tX", [K(grab, start, "easeIn"), K(pulled, -tr, "lin")] +
               ([K(0.40, -tr, "lin"), K(0.43, -lk)] if lock_open else [K(0.385, 0)]))
        # hand rides on the slide: same X offset as the slide while gripping
        # overhand: fingers across the slide angled forward about 35 degrees, so the wrist stays straight with the
        # forearm coming in from the left (straight across, the wrist bent sideways about 60 degrees)
        fwd, palm = ([0, -1, -0.4] if pinch else [0.7, -1, -0.15]), [0, 0, -1]
        hk = [hold(0), hand(0.14, "gun", add(top, [0, 30, 25]), fwd, palm, interp="easeOut"),
              hand(grab, "gun", add(top, [start, 0, 0]), fwd, palm),
              hand(pulled, "gun", add(top, [-tr, 0, 0]), fwd, palm, interp="easeOut")]
        if lock_open:   # hold it back while the right thumb pushes the slide stop up, then ease it onto the stop
            hk += [hand(0.42, "gun", add(top, [-tr, 0, 0]), fwd, palm), hand(0.50, "gun", add(top, [-lk + 25, 40, 30]), fwd, palm)]
            a.bone(g["slide_stop"], "rotY", [K(0.36, 0), K(0.40, g["slide_stop_up"])])
            a.fingers("R", "ThumbPress", [K(0.30, 0), K(0.36, 1), K(0.44, 1), K(0.50, 0)])
            a.ev(0.43, "SlideLock").ev(0.43, "Sound:SlideLock")
        elif pinch:     # slingshot: the fingers pull on past the slide's travel and open, the hand flies back toward the chest
            hk += [hand(0.44, "gun", add(top, [-tr - 45, 35, -15]), fwd, palm)]
        else:           # let go at the back: the slide flies forward on its own
            hk += [hand(0.44, "gun", add(top, [-tr - 20, 50, 0]), fwd, palm)]   # back and out to the side, not up at the face
        hk += [hold(0.72, "easeOut")]
        a.hand("L", hk)
        a.fingers("L", "SupportWrap", [K(0, 1), K(0.10, 0), K(0.62, 0), K(0.72, 1)])
        a.fingers("L", "PinchRack" if pinch else "OverhandRack", [K(0.10, 0), K(grab, 1), K(pulled + 0.02, 1), K(pulled + 0.08, 0)])
        b = g["barrel"]; f = grab + (pulled - grab) * b["follow"] / tr
        if not from_locked:
            a.bone("Barrel", "tX", [K(grab, 0, "easeIn"), K(f, -b["follow"])] + ([] if lock_open else [K(0.378, -b["follow"], "lin"), K(0.385, 0)]))
            a.bone("Barrel", "tZ", [K(f, 0, "lin"), K(f + 0.01, b["drop_tZ"])] + ([] if lock_open else [K(0.376, b["drop_tZ"], "lin"), K(0.381, 0)]))
            if b["tilt_rotY"]:
                a.bone("Barrel", "rotY", [K(f, 0, "lin"), K(f + 0.01, b["tilt_rotY"])] + ([] if lock_open else [K(0.376, b["tilt_rotY"], "lin"), K(0.381, 0)]))
        elif not lock_open:
            a.bone("Barrel", "tX", [K(0.36, -b["follow"], "lin"), K(0.385, 0)])
            a.bone("Barrel", "tZ", [K(0.374, b["drop_tZ"], "lin"), K(0.381, 0)])
            if b["tilt_rotY"]:
                a.bone("Barrel", "rotY", [K(0.374, b["tilt_rotY"], "lin"), K(0.381, 0)])
            a.bone(g["slide_stop"], "rotY", [K(0.30, g["slide_stop_up"]), K(0.32, 0)])
        if g["hammer"]:
            a.bone(g["hammer"], "rotY", [K(grab, CUR, "lin"), K(grab + 0.05, g["hammer_cocked"])])
        a.ev(grab + 0.02, "Sound:SlideBack").ev(pulled - 0.03, "SlideToRear").ev(grab + 0.05, "HammerCock")
        if not lock_open:
            a.ev(0.38, "InBattery").ev(0.385, "Sound:SlideForward")
            if not from_locked:
                a.d["holdAt"] = pulled      # manual controls: slide stays at the rear while the rack key is held
        return a.out()

    A["RackSlide"] = rack()
    # (a pinch-and-slingshot third version was tried: from behind the slide the forearm filled the bottom of the view,
    # like the press check, so the rack keeps its overhand grip in every version)
    A["LockOpen"] = rack(lock_open=True)
    A["SlingshotRelease"] = rack(from_locked=True)

    # slide release with the support-hand thumb on the slide stop
    a = Action(0.45)
    stop = g["slide_stop_pos"]
    tp = hand(0.14, "gun", add(stop, [-28, 14, -26]), [0.75, -0.2, 0.62], [0, -1, 0.3], interp="easeOut")
    a.hand("L", [hold(0), tp, hand(0.20, "gun", add(stop, [-28, 14, -30]), [0.75, -0.2, 0.62], [0, -1, 0.3]), hold(0.40)])
    a.fingers("L", "ThumbPress", [K(0.06, 0), K(0.14, 1), K(0.24, 1), K(0.34, 0)])
    a.bone(g["slide_stop"], "rotY", [K(0.17, g["slide_stop_up"], "lin"), K(0.20, 0)])
    a.bone(g["slide"], "tX", [K(0.20, -g["slide_lock"], "lin"), K(0.225, 0)])
    b = g["barrel"]
    a.bone("Barrel", "tX", [K(0.21, -b["follow"], "lin"), K(0.225, 0)])
    a.bone("Barrel", "tZ", [K(0.216, b["drop_tZ"], "lin"), K(0.222, 0)])
    if b["tilt_rotY"]:
        a.bone("Barrel", "rotY", [K(0.216, b["tilt_rotY"], "lin"), K(0.222, 0)])
    a.ev(0.20, "SlideRelease").ev(0.22, "InBattery").ev(0.225, "Sound:SlideForward")
    A["SlideRelease"] = a.out()

    # ---- magazine work
    push = g["mag_release_push"]
    def ws(a, keys):
        """gun into / out of the reload workspace; keys: [(t, fraction of the workspace pose)]"""
        for ch, v in WS.items():
            a.gun(ch, [K(t, v * f) for t, f in keys], pivot=g["grip_socket"])
    def ws_override(d, keys):
        """same, on an already built (merged) action"""
        for ch, v in WS.items():
            d.setdefault("gun", {})[ch] = [K(t, v * f) for t, f in keys]
        d["gun"]["pivot"] = g["grip_socket"]
    # support hand off the grip: below and left of the gun, open, fingers forward and wrist low, so the magazine falls
    # past it. (The old target reused the support grip's fingers-down direction away from the gun, which needs the wrist
    # above the hand: the elbow flew up beside the face.)
    peel = ([40, 95, -70], PEEL_F, [0, -1, 0])
    def peel_key(t, interp=None):
        return hand(t, "gun", peel[0], peel[1], peel[2], socket=g["grip_socket"], interp=interp)
    def press_release(a, t):
        """right thumb on the magazine release; the magazine comes free at t + 0.01"""
        a.fingers("R", "ThumbPress", [K(max(t - 0.10, 0), 0), K(t, 1), K(t + 0.08, 1), K(t + 0.16, 0)])
        a.bone(g["mag_release"], g["mag_release_chan"], [K(t - 0.02, 0, "lin"), K(t + 0.01, push), K(t + 0.08, push), K(t + 0.12, 0)])
        a.ev(t + 0.01, "MagDetach").ev(t + 0.01, "Sound:MagRelease")
    def drop_free(a, t):
        """thumb at t, the empty magazine slides out under its own weight and falls"""
        press_release(a, t)
        mag_tracks_along(a, g, [(t + 0.01, 0, "easeIn"), (t + 0.10, g["mag_clear"], None)])
        a.ev(t + 0.10, "MagDrop")

    # drop the magazine: support hand peels off, gun into the workspace, thumb the release, the mag falls free,
    # support hand back on
    a = Action(0.75)
    ws(a, [(0, 0), (0.15, 1), (0.45, 1), (0.70, 0)])
    drop_free(a, 0.14)
    a.hand("L", [hold(0), peel_key(0.12, interp="easeOut"), peel_key(0.46), hold(0.68)])
    a.fingers("L", "SupportWrap", [K(0, 1), K(0.08, 0), K(0.56, 0), K(0.70, 1)]).fingers("L", "Relaxed", [K(0.04, 0), K(0.12, 1), K(0.50, 1), K(0.60, 0)])
    A["MagDrop"] = a.out()

    # magazine out and kept: the support hand catches it under the gun and stows it in the pouch
    a = Action(1.0)
    ws(a, [(0, 0), (0.15, 1), (0.50, 1), (0.92, 0)])
    press_release(a, 0.14)
    mag_tracks_along(a, g, [(0.15, 0, "easeOut"), (0.20, 18, None), (0.32, 18, "easeIn"), (0.48, g["mag_clear"] + 10, None)])
    a.hand("L", [hold(0), hand_on_mag(0.30, g, 18, interp="easeOut"), hand_on_mag(0.33, g, 18), hand_on_mag(0.48, g, g["mag_clear"] + 10),
                 hand(0.84, "body", g["mag_pouch"], [0, 0, -1], [-1, 0, 0], interp="easeIn")])
    a.fingers("L", "SupportWrap", [K(0, 1), K(0.12, 0)]).fingers("L", "PalmMag", [K(0.22, 0), K(0.32, 1)])
    a.attach(0.48, "L", g["mag"]).ev(0.84, "MagStow").ev(0.86, "Sound:MagPouch")
    A["MagOut"] = a.out()

    # magazine in: from the pouch, line up with the well, push home, palm slap
    def mag_in(t0=0.0, in_ws=False):
        a = Action(t0 + 0.95)
        a.attach(t0, "L", g["mag"]).ev(t0, "MagFromPouch").ev(t0, "Sound:MagPouch")
        ws(a, [(t0, 1 if in_ws else 0), (t0 + 0.25, 1), (t0 + 0.72, 1), (t0 + 0.92, 0)])
        a.hand("L", [hand(t0, "body", g["mag_pouch"], [0, 0, -1], [-1, 0, 0]),
                     hand_on_mag(t0 + 0.42, g, 60, interp="easeOut"),
                     hand_on_mag(t0 + 0.48, g, 30, interp="lin"),
                     hand_on_mag(t0 + 0.56, g, 0),
                     hand_on_mag(t0 + 0.60, g, -2),
                     hold(t0 + 0.85)])
        mag_tracks_along(a, g, [(t0 + 0.42, 60, "easeOut"), (t0 + 0.48, 30, "lin"), (t0 + 0.56, 0, None)])
        a.attach(t0 + 0.56, "L", None)
        a.fingers("L", "PalmMag", [K(t0, 1), K(t0 + 0.56, 1), K(t0 + 0.66, 0)]).fingers("L", "SupportWrap", [K(t0 + 0.62, 0), K(t0 + 0.82, 1)])
        a.ev(t0 + 0.56, "MagAttach").ev(t0 + 0.57, "MagSeat").ev(t0 + 0.57, "Sound:MagIn")
        return a

    A["MagIn"] = mag_in().out()

    # tactical reload = mag out (kept) + mag in, the gun staying in the workspace throughout
    mi = mag_in(0.85, in_ws=True).out()
    merged = merge(A["MagOut"], mi, 0.0)
    merged["duration"] = mi["duration"]
    ws_override(merged, [(0, 0), (0.15, 1), (0.85 + 0.72, 1), (0.85 + 0.92, 0)])
    A["ReloadTactical"] = merged

    # empty reload from slide lock: the mag drops free while the support hand is already on its way to the pouch,
    # new mag in, then the support hand goes straight from the base of the mag over the slide and slingshots it
    a = Action(0.45)
    drop_free(a, 0.14)
    a.hand("L", [hold(0), peel_key(0.14, interp="easeOut")])
    a.fingers("L", "SupportWrap", [K(0, 1), K(0.08, 0)]).fingers("L", "Relaxed", [K(0.04, 0), K(0.12, 1), K(0.30, 1), K(0.40, 0)])
    t_in = 0.42
    t_rack = t_in + 0.74
    re = merge(a.out(), mag_in(t_in, in_ws=True).out(), 0.0)
    # the rack starts with the support hand back on its grip for a moment: going straight from the base of the mag
    # over the slide twisted the wrist half way and lifted the upper arm into the eyes
    re = merge(re, rack(from_locked=True, start_pose=WS), t_rack)
    g_ws = re["gun"]
    for ch, v in WS.items():   # into the workspace as the thumb hits the release
        keys = g_ws.get(ch, [])
        g_ws[ch] = [K(0, 0), K(0.15, v)] + [k for k in keys if k[0] >= t_in - 1e-6]
    A["ReloadEmpty"] = re
    if not g.get("legacy"):
        # now and then the empty mag is caught and stowed instead of dropped (rare: picked in code)
        t2 = 0.85
        re2 = merge(A["MagOut"], mag_in(t2, in_ws=True).out(), 0.0)
        re2 = merge(re2, rack(from_locked=True, start_pose=WS), t2 + 0.74)
        for ch, v in WS.items():
            keys = re2["gun"].get(ch, [])
            re2["gun"][ch] = [K(0, 0), K(0.15, v)] + [k for k in keys if k[0] >= t2 - 1e-6]
        A["ReloadEmpty_rare2"] = re2

    # mag check: thumb the release, catch the mag, lift it into view to read the witness holes, put it back
    a = Action(1.6)
    a.gun("rotX", [K(0, 0), K(0.2, -15), K(1.3, -15), K(1.55, 0)], pivot=g["grip_socket"])
    a.gun("tX", [K(0, 0), K(0.2, -60), K(1.3, -60), K(1.55, 0)])
    a.fingers("R", "ThumbPress", [K(0.12, 0), K(0.2, 1), K(0.28, 1), K(0.34, 0)])
    a.bone(g["mag_release"], g["mag_release_chan"], [K(0.18, 0, "lin"), K(0.21, g["mag_release_push"]), K(0.28, g["mag_release_push"]), K(0.31, 0)])
    clear = g["mag_clear"] + 10
    # in view: mag upright in the palm, top tipped 20 degrees toward the eye, turned by mag_view_yaw to show the holes
    yaw = math.radians(g["mag_view_yaw"])
    vf = norm([math.cos(yaw) * 0.94, math.sin(yaw) * 0.94, 0.34]); vp = [-0.34 * math.cos(yaw), -0.34 * math.sin(yaw), 0.94]
    view = [300, 90, -170]
    a.hand("L", [hold(0), hand_on_mag(0.25, g, 0, interp="easeOut"), hand_on_mag(0.42, g, clear),
                 hand(0.70, "camera", view, vf, vp), hand(0.90, "camera", view, vf, vp),
                 hand_on_mag(1.12, g, clear, interp="lin"), hand_on_mag(1.24, g, 20, interp="lin"), hand_on_mag(1.30, g, 0),
                 hand_on_mag(1.33, g, -2), hold(1.55)])
    a.fingers("L", "SupportWrap", [K(0, 1), K(0.15, 0), K(1.36, 0), K(1.55, 1)]).fingers("L", "PalmMag", [K(0.15, 0), K(0.25, 1), K(1.30, 1), K(1.38, 0)])
    a.attach(0.25, "L", g["mag"]).attach(1.30, "L", None)
    a.ev(0.21, "Sound:MagRelease").ev(0.25, "MagDetach").ev(0.70, "MagCheckView").ev(1.30, "MagAttach").ev(1.31, "MagSeat").ev(1.31, "Sound:MagIn")
    a.d["holdAt"] = 0.75
    A["MagCheck"] = a.out()

    # press check: pinch the front of the slide, open 12 mm, tilt to see brass, close
    a = Action(1.1)
    open_mm = 12.0
    a.gun("rotX", [K(0, 0), K(0.2, -25), K(0.8, -25), K(1.0, 0)], pivot=g["grip_socket"])
    a.gun("tX", [K(0, 0), K(0.2, -70), K(0.8, -70), K(1.0, 0)])
    pinch = [g["rear_serrations"][0] + 10, 0, g["slide_top_z"] - 4]
    pf, pp = [PINCH_FX, -1, -0.4], [0, 0, -1]      # fingers angled forward over the slide, wrist straight
    a.hand("L", [hold(0), hand(0.22, "gun", add(pinch, [0, 0, 10]), pf, pp, interp="easeOut"),
                 hand(0.36, "gun", add(pinch, [-open_mm, 0, 10]), pf, pp), hand(0.70, "gun", add(pinch, [-open_mm, 0, 10]), pf, pp),
                 hand(0.78, "gun", add(pinch, [0, 0, 10]), pf, pp), hold(1.0)])
    a.fingers("L", "SupportWrap", [K(0, 1), K(0.12, 0), K(0.85, 0), K(1.0, 1)]).fingers("L", "PinchRack", [K(0.12, 0), K(0.22, 1), K(0.78, 1), K(0.88, 0)])
    a.bone(g["slide"], "tX", [K(0.24, 0), K(0.36, -open_mm), K(0.70, -open_mm), K(0.78, 0)])
    b = g["barrel"]
    a.bone("Barrel", "tX", [K(0.24, 0), K(0.30, -min(open_mm, b["follow"])), K(0.72, -min(open_mm, b["follow"])), K(0.78, 0)])
    a.ev(0.45, "ChamberView").ev(0.78, "Sound:SlideSeat")
    a.d["holdAt"] = 0.45
    A["PressCheck"] = a.out()

    # safety on / off
    def safety(on):
        a = Action(0.45)
        val_from, val_to = (g["safety_off"], g["safety_on"]) if on else (g["safety_on"], g["safety_off"])
        a.bone(g["safety"], "rotY", [K(0.12, val_from, "easeIn"), K(0.20, val_to)])
        a.fingers("R", "ThumbPress", [K(0, 0), K(0.10, 1), K(0.24, 1), K(0.36, 0)])
        a.gun("rotX", [K(0, 0), K(0.10, 4), K(0.30, 4), K(0.45, 0)], pivot=g["grip_socket"])
        a.ev(0.20, "SafetyOn" if on else "SafetyOff").ev(0.20, "Sound:SafetyClick")
        if on and g["decocker"]:   # the M9 lever also drops the hammer safely
            a.bone(g["hammer"], "rotY", [K(0.19, CUR, "lin"), K(0.21, 0)]).ev(0.21, "HammerDrop").ev(0.21, "Sound:Decock")
        return a.out()
    if g["safety"]:   # striker pistols have no safety lever
        A["SafetyOn"] = safety(True)
        A["SafetyOff"] = safety(False)
    if g["decocker"]:
        A["Decock"] = merge(A["SafetyOn"], safety(False), 0.40)

    # tap-rack: palm the base of the mag up, then rack
    a = Action(0.30)
    a.hand("L", [hold(0), hand_on_mag(0.10, g, 8, interp="easeOut"), hand_on_mag(0.14, g, -2), hold(0.28)])
    a.fingers("L", "SupportWrap", [K(0, 1), K(0.06, 0), K(0.2, 0), K(0.28, 1)]).fingers("L", "PalmMag", [K(0.06, 0), K(0.1, 1), K(0.16, 1), K(0.22, 0)])
    a.ev(0.14, "MagSeat").ev(0.14, "Sound:MagTap")
    A["TapRack"] = merge(a.out(), A["RackSlide"], 0.24)

    # stovepipe: sweep the slide with the support-hand edge (rack)
    A["ClearStovepipe"] = dict(A["RackSlide"], events=sorted(A["RackSlide"]["events"] + [[0.30, "ClearMalfunction"]], key=lambda e: e[0]))
    A["ClearStovepipe"].pop("holdAt", None)

    # double feed: lock open, strip the mag, rack x3, mag in, rack
    seq = A["LockOpen"]
    seq = merge(seq, A["MagDrop"], seq["duration"])
    t = seq["duration"]
    for i in range(3):
        seq = merge(seq, A["SlingshotRelease"] if i == 0 else A["RackSlide"], t); t = seq["duration"]
    seq = merge(seq, A["MagIn"], t); t = seq["duration"]
    seq = merge(seq, A["RackSlide"], t)
    seq["events"].append([round(A["LockOpen"]["duration"] + 1.0, 4), "ClearMalfunction"]); seq["events"].sort(key=lambda e: e[0])
    A["ClearDoubleFeed"] = seq

    # draw from the right hip holster / holster
    hip = g["holster"]
    def draw(reverse):
        a = Action(1.0)
        keys_gun = [K(0, 0), K(0.35, -1), K(1.0, 0)]
        a.gun("tZ", [K(0, -260), K(0.30, -200), K(0.55, -60), K(0.9, 0)] if not reverse else [K(0, 0), K(0.35, -60), K(0.7, -200), K(1.0, -260)], pivot=g["grip_socket"])
        a.gun("tY", [K(0, -150), K(0.55, -40), K(0.9, 0)] if not reverse else [K(0, 0), K(0.45, -40), K(1.0, -150)])
        a.gun("rotY", [K(0, 80), K(0.30, 70), K(0.55, 10), K(0.9, 0)] if not reverse else [K(0, 0), K(0.45, 10), K(0.7, 70), K(1.0, 80)])
        a.gun("tX", [K(0, -150), K(0.55, -120), K(0.9, 0)] if not reverse else [K(0, 0), K(0.45, -120), K(1.0, -150)])
        # the support hand waits flat on the chest, palm in, fingers across toward the right (fingers up, the
        # wrist had to bend about 90 degrees, since the forearm lies across the body at that height)
        if not reverse:
            a.hand("L", [hand(0, "body", [140, 50, 140], [0.1, -0.9, -0.3], [-1, 0, 0]), hold(0.75, "easeOut")])
            a.fingers("L", "Relaxed", [K(0, 1), K(0.55, 0)]).fingers("L", "SupportWrap", [K(0.55, 0), K(0.8, 1)])
            a.ev(0.0, "HolsterOut").ev(0.05, "Sound:Draw")
        else:
            a.hand("L", [hold(0), hand(0.40, "body", [140, 50, 140], [0.1, -0.9, -0.3], [-1, 0, 0])])
            a.fingers("L", "SupportWrap", [K(0, 1), K(0.25, 0)]).fingers("L", "Relaxed", [K(0.2, 0), K(0.45, 1)])
            a.ev(0.95, "HolsterIn").ev(0.92, "Sound:Holster")
        a.fingers("R", "IndexTrigger", [K(0, 0)])
        return a.out()
    A["Draw"] = draw(False)
    A["Holster"] = draw(True)

    # look the gun over (idle flavour): brought in a little, turned to show one side then the other, while the support
    # hand rests low on the left. The hand only goes back on the grip after the gun has turned square again (going
    # back to a turned grip lifted the left elbow up past the eyes).
    a = Action(2.8)
    a.gun("tX", [K(0, 0), K(0.4, -70), K(2.3, -70), K(2.75, 0)], pivot=g["grip_socket"])
    a.gun("tZ", [K(0, 0), K(0.4, 30), K(2.3, 30), K(2.75, 0)])
    a.gun("rotX", [K(0, 0), K(0.5, -45), K(1.2, -45), K(1.6, 35), K(2.05, 35), K(2.35, 0)])
    a.gun("rotZ", [K(0, 0), K(0.5, 20), K(1.2, 20), K(1.6, -15), K(2.05, -15), K(2.35, 0)])
    rest_l = ([330, 130, -300], [0.5, -0.2, 0.85], [0, -1, 0])
    a.hand("L", [hold(0), hand(0.35, "camera", *rest_l, interp="easeOut"), hand(2.35, "camera", *rest_l), hold(2.7)])
    a.fingers("L", "SupportWrap", [K(0, 1), K(0.2, 0), K(2.45, 0), K(2.72, 1)]).fingers("L", "Relaxed", [K(0.15, 0), K(0.35, 1), K(2.4, 1), K(2.6, 0)])
    A["Inspect"] = a.out()

    states = {
        "SlideHome": {g["slide"]: {"tX": 0}, "Barrel": {"tX": 0, "tZ": 0}, g["slide_stop"]: {"rotY": 0}},
        "SlideLocked": {g["slide"]: {"tX": -g["slide_lock"]}, "Barrel": dict({"tX": -g["barrel"]["follow"], "tZ": g["barrel"]["drop_tZ"]}, **({"rotY": g["barrel"]["tilt_rotY"]} if g["barrel"]["tilt_rotY"] else {})), g["slide_stop"]: {"rotY": g["slide_stop_up"]}},
        "MagIn": {g["mag"]: {"tX": 0, "tZ": 0}}, "MagOut": {g["mag"]: {"tX": ax[0] * 400, "tZ": ax[2] * 400}},
    }
    if g["hammer"]:
        states["HammerDown"] = {g["hammer"]: {"rotY": 0}}; states["HammerCocked"] = {g["hammer"]: {"rotY": g["hammer_cocked"]}}
    if g["safety"]:
        states["SafetyOn"] = {g["safety"]: {"rotY": g["safety_on"]}}; states["SafetyOff"] = {g["safety"]: {"rotY": g["safety_off"]}}
    if g["grip_safety"]:
        states["GripSafetyPressed"] = {"GripSafety": {"rotY": -6}}; states["GripSafetyReleased"] = {"GripSafety": {"rotY": 0}}
    return A, states, {"handR": grip_hold(g), "handL": support_hold(g), "fingersR": {"Grip": 1, "IndexTrigger": 0}, "fingersL": {"SupportWrap": 1}}

# ---------------------------------------------------------------- RIFLE actions
# Tuning found with the frame-by-frame check (tools/anim/anim_check.py); ANIM_TUNE='{"rake_fx": ...}' overrides
# any of them for experiments.
import os as _os, json as _json
_T = _json.loads(_os.environ.get("ANIM_TUNE", "{}"))
PINCH_FX = _T.get("pinch_fx", 0.9)        # pistol press check pinch: fingers angled forward
INSP_TX, INSP_TZ = _T.get("insp", [-50, -30])
TAP_GAP = _T.get("tap_gap", 12)
WAY_DOWN = _T.get("way_down", 100)            # on the way to the base plate: straight down from the handguard (mm)...
WAY_AHEAD = _T.get("way_ahead", 90)           # ...then under the magazine from ahead of its base plate (mm)
def way_to_mag(g, fw, up):
    """two waypoints that keep the support hand clear of the magazine between the handguard and the base plate"""
    b = g["mag_base"]
    return (lambda t: hand(t, "gun", [0, 0, -(g["support_radius"] + WAY_DOWN)], fw, up, socket=g["support_socket"]),
            lambda t: hand(t, "gun", add(b, [WAY_AHEAD, 0, -45]), fw, up))
TAP_SIDE = _T.get("tap_side", 30)  # mm: palm slaps the mag from beside it, not through it
BR_F = _T.get("br_f", [0.6, -0.3, -0.75])
FAL_PC_OUT = _T.get("fal_pc_out", [40, -90]); FAL_PC_ROLL = _T.get("fal_pc_roll", 10)   # FAL press check: lower, less roll
RAKE_FX = _T.get("rake_fx", 0.5)          # AK rake: fingers angled forward (wrist straight)
FAL_HF = _T.get("fal_hf", [0.7, -0.2, -0.7])
FAL_OFF = _T.get("fal_off", [0, 44, -12])   # palm 4.4 cm out from the handle: curled fingers reach it, not the receiver
FAL_PALM = _T.get("fal_palm", [0, -1, 0]); FAL_POSE = _T.get("fal_pose", "PinchRack")
AR_OUT = _T.get("ar_out", [120, -90])     # AR charge: rifle out 12 cm and down 9 cm
UNDER_F = _T.get("under_f", [0.9, -0.45, 0])
BLOCKED_PLAY = 2.0     # AK on safe: how far (mm) the handle gives before it knocks against the selector lever
BLOCKED_JOLT = 4.0     # and how far (mm) the tug pulls the whole rifle back toward the hand
SIDE_F = _T.get("side_f", [0.9, 0, 0.45]); SIDE_Z = _T.get("side_z", 30)
AR_HF = _T.get("ar_hf", [0.2, -0.95, 0.1]); AR_PALM = _T.get("ar_palm", [-0.25, 0, -1]); AR_OFF = _T.get("ar_off", [-6, 10, 14])

def rifle_actions(g):
    A = {}
    gh, sh = grip_hold(g), support_hold(g)
    trig = g["trigger"]; car = g["carrier"]; tr = g["carrier_travel"]

    def bolt_unlock(a, t0, t_unl, relock_t=None, relock_from=None):
        """bolt turns/tilts to unlock between t0 and t_unl, and back when the carrier returns home"""
        k = [K(t0, 0, "lin"), K(t_unl, g["bolt_unlock"])]
        if relock_t is not None:
            k += [K(relock_from, g["bolt_unlock"], "lin"), K(relock_t, 0)]
        a.bone(g["bolt"], g["bolt_chan"], k)

    def dust_cover(a, t):
        if g.get("dust_cover"):
            a.bone(g["dust_cover"], "rotX", [K(t, CUR, "lin"), K(t + 0.03, g["dust_open"])]).ev(t, "DustCoverOpen")

    def fire():
        # the game code cycles carrier, bolt and dust cover from recoil: only trigger, finger and whole-gun recoil here
        brk = 0.05
        a = Action(brk + g["recoil"]["settle"] + 0.08)
        a.bone(trig, "rotY", [K(0, 0, "easeIn"), K(brk, g["trigger_pull"], "easeOut"), K(brk + 0.10, 0)])
        # no whole-gun kick here: recoil is physical and random per shot, done in code (Player/HoldoverCharacter)
        a.fingers("R", "IndexTrigger", [K(0, 0.7, "easeIn"), K(brk, 1), K(brk + 0.10, 0.7)])
        a.ev(brk - 0.002, "HammerDrop").ev(brk, "ShotBreak").ev(brk + 0.09, "TriggerReset")
        return a.out()
    A["Fire"] = fire()

    a = Action(0.22)
    a.bone(trig, "rotY", [K(0, 0, "easeIn"), K(0.07, g["trigger_pull"], "easeOut"), K(0.18, 0)])
    a.fingers("R", "IndexTrigger", [K(0, 0.7), K(0.07, 1), K(0.18, 0.7)])
    a.ev(0.07, "Sound:DryFire").ev(0.07, "HammerDrop")
    A["DryFire"] = a.out()

    # charge: pull the charging handle fully back and let it go
    hp = g["handle_pos"]
    def charge(lock_open=False, from_locked=False, blocked=False):
        # blocked (AK on safe): the selector lever closes the handle's slot, so the hand comes over, tugs, the handle
        # knocks against the lever after a couple of millimetres and the hand goes back; the bolt never opens
        a = Action(1.0 if not lock_open else 1.15)
        grab, pulled = (0.30, 0.36) if blocked else (0.30, 0.48)
        start = -(tr - 4) if from_locked else 0
        if g["style"] == "ak":
            # overhand rake: the support hand comes over the top of the receiver, palm down on the dust cover just
            # behind the rear sight, fingers nearly straight across it and down the right side, the little finger
            # just in front of the knob, and rakes it back (palm height, finger curl and thumb checked in Blender
            # against the gun mesh with the game's own hand placement: nothing inside the gun; the thumb is opened
            # well out, at least 7 mm off the receiver, because a nearly-touching thumb showed inside it in the game)
            side, fingers_hold = "L", "OverhandRake"
            hf, hpalm = [RAKE_FX, -1, 0], [0, 0, -1]
            off = None
        elif g["style"] == "fal":
            # support hand comes back to the left-side handle (the handle does not move when firing)
            side, fingers_hold = "L", "SupportWrap"
            hf, hpalm = FAL_HF, FAL_PALM
            off = FAL_OFF
        else:
            # AR: support hand to the T-handle at the back of the upper, pinch and pull straight back
            side, fingers_hold = "L", "SupportWrap"
            hf, hpalm = AR_HF, AR_PALM
            off = AR_OFF
        shift = [start if g["handle_moves_with_carrier"] else 0, 0, 0]
        p0 = add(g.get("rake_p0", [-15, 15, 48]), shift) if off is None else add(hp, add(off, shift))
        approach = [10, 40, 50] if off is None else [10, 15 if side == "L" else -25, 30]
        handle_bone = car if g["handle_moves_with_carrier"] else g["charging_handle"]
        # overhand rake: the hand leaves the handguard by dropping under it, comes up past its side, rises well
        # clear of the receiver and only then turns palm down over the top; it goes back the same way. Every
        # waypoint and the moves between them were checked in Blender against the gun mesh (nothing inside it).
        below, under_left, beside = [150, 0, -140], [150, 95, -120], [40, 95, -15]
        up_f, up_p = [0.15, 0, 1], [0, -1, 0]            # fingers up, palm toward the gun
        under_f, under_p = UNDER_F, [0, 0, 1]            # fingers across under the handguard and forward, palm up
        hk = [hold(0)]
        if off is None:
            hk += [hand(0.07, "gun", below, under_f, under_p), hand(0.12, "gun", under_left, under_f, under_p),
                   hand(0.17, "gun", beside, up_f, up_p), hand(0.22, "gun", [-5, 125, 110], hf, hpalm)]
            approach = [10, 0, 60]
        # side handles (FAL, AR): the hand first comes out from under the handguard to beside it, so its path to the
        # handle never cuts through the handguard or the receiver (straight across, the palm went 1 cm into the gun)
        side_out = hand(0.10, "gun", [0, g["support_radius"] + 45, SIDE_Z], SIDE_F, [0, -1, 0], socket=g["support_socket"])
        if off is not None and not g.get("legacy"):
            hk += [side_out]
        pull_to = -BLOCKED_PLAY if blocked else -tr
        hk += [hand(0.26 if off is None else 0.22, "gun", add(p0, approach), hf, hpalm, interp="easeOut"),
              hand(grab, "gun", p0, hf, hpalm), hand(pulled, "gun", add(p0, [pull_to, 0, 0]), hf, hpalm, interp="easeOut")]
        if blocked:
            pass
        elif g["handle_moves_with_carrier"]:
            a.bone(car, "tX", [K(grab, start, "easeIn"), K(pulled, -tr, "lin")] + ([K(pulled + 0.04, -tr)] if lock_open else [K(pulled + 0.035, 0)]))
        else:
            a.bone(g["charging_handle"], "tX", [K(grab, 0, "easeIn"), K(pulled, -tr, "lin"),
                                                 K(pulled + (0.10 if g["style"] == "ar" else 0.035), 0)])
            a.bone(car, "tX", [K(grab, start, "easeIn"), K(pulled, -tr, "lin")] +
                   ([K(pulled + 0.03, -(tr - 4))] if lock_open else [K(pulled + 0.035, 0)]))
        if blocked:     # a moment against the lever, then the hand lets go and lifts off the handle
            hk += [hand(pulled + 0.06, "gun", add(p0, [pull_to, 0, 0]), hf, hpalm), hand(pulled + 0.14, "gun", add(p0, [-10, 0, 60]), hf, hpalm)]
            if off is None:
                hk += [hand(0.58, "gun", [-60, 125, 110], hf, hpalm), hand(0.66, "gun", beside, up_f, up_p),
                       hand(0.73, "gun", under_left, under_f, under_p), hand(0.80, "gun", below, under_f, under_p)]
        elif g["style"] == "ar":   # AR handle is ridden home by the hand
            hk += [hand(pulled + 0.10, "gun", p0, hf, hpalm)]
        else:
            release = [-tr, 0, 60] if off is None else [-tr - 20, 25 if side == "L" else -35, 20]
            hk += [hand(pulled + (0.04 if off is None else 0.06), "gun", add(p0, release), hf, hpalm)]
            if off is None:
                hk += [hand(0.58, "gun", [-60, 125, 110], hf, hpalm), hand(0.66, "gun", beside, up_f, up_p),
                       hand(0.73, "gun", under_left, under_f, under_p), hand(0.80, "gun", below, under_f, under_p)]
        if lock_open and g.get("bolt_catch"):
            a.bone(g["bolt_catch"], "rotY", [K(pulled - 0.02, 0), K(pulled + 0.02, g["bolt_catch_up"])])
            a.ev(pulled + 0.03, "BoltLock").ev(pulled + 0.03, "Sound:BoltLock")
            a.fingers("R", "ThumbPress", [K(0.35, 0), K(0.45, 1), K(0.55, 1), K(0.65, 0)])
        if off is not None and not g.get("legacy"):
            back = 0.80 if not lock_open else 0.95
            hk += [hand(back, "gun", [0, g["support_radius"] + 45, SIDE_Z], SIDE_F, [0, -1, 0], socket=g["support_socket"])]
        hk += [hold(0.90 if not lock_open else 1.05, "easeOut")]
        a.hand(side, hk)
        if off is None:
            # fingers stay nearly straight the whole time; the hand-made grip blends into this as the hand leaves
            a.fingers(side, fingers_hold, [K(0, 0), K(0.18, 1), K(pulled + 0.12, 1), K(0.85, 0)])
        else:
            a.fingers(side, fingers_hold, [K(0, 1), K(0.15, 0), K(0.75, 0), K(0.92, 1)])
            if g["style"] == "fal" and not g.get("legacy"):
                # the fingers stay open while the hand travels with its palm toward the gun (curled, they reached
                # through the handguard and the receiver) and close on the handle only at the grab
                a.fingers(side, FAL_POSE, [K(grab - 0.06, 0), K(grab, 1), K(pulled + 0.03, 1), K(pulled + 0.08, 0)])
                # the mannequin's resting fingers are bent; travelling palm-toward-the-gun they are held open and flat
                end = 0.80 if not lock_open else 0.95
                a.fingers(side, "Open", [K(0.04, 0), K(0.13, 1), K(grab - 0.06, 1), K(grab, 0), K(pulled + 0.03, 0), K(pulled + 0.10, 1),
                                         K(end - 0.04, 1), K(end + 0.08, 0)])
            else:
                a.fingers(side, "PinchRack", [K(0.15, 0), K(grab, 1), K(pulled + 0.04, 1), K(pulled + 0.12, 0)])
        roll = 10 if (side == "R" or off is None) else -12
        a.gun("rotX", [K(0, 0), K(0.25, roll), K(0.75, roll), K(0.95, 0)], pivot=g["grip_socket"])
        if g["style"] == "ar" and not g.get("legacy"):
            # the AR's handle sits right under the eye: the rifle comes off the cheek, out and down, so the hand
            # pulling it works in front of the chin instead of passing through the eye
            a.gun("tX", [K(0, 0), K(0.25, AR_OUT[0]), K(0.75, AR_OUT[0]), K(0.95, 0)])
            a.gun("tZ", [K(0, 0), K(0.25, AR_OUT[1]), K(0.75, AR_OUT[1]), K(0.95, 0)])
        if off is None:
            # push the rifle out in front and in toward the middle of the view, a little lower, so the receiver and
            # the hand raking it stay in sight below the eyes (on the cheek the arm crossed the eyes; dropped lower,
            # the gun left the view and only the arm showed)
            tug = [K(grab + 0.02, 100), K(pulled, 100 - BLOCKED_JOLT, "easeOut"), K(pulled + 0.12, 100)] if blocked else []
            a.gun("tX", [K(0, 0), K(0.25, 100)] + tug + [K(0.75, 100), K(0.95, 0)])
            a.gun("tY", [K(0, 0), K(0.25, 50), K(0.75, 50), K(0.95, 0)])
            a.gun("tZ", [K(0, 0), K(0.25, -20), K(0.75, -20), K(0.95, 0)])
            a.gun("rotY", [K(0, 0), K(0.25, 5), K(0.75, 5), K(0.95, 0)])
        if blocked:
            a.ev(pulled - 0.01, "Sound:SafetyClick")   # the handle knocks against the selector lever
            return a.out()
        f_unl = grab + (pulled - grab) * g["unlock_dist"] / tr
        if not from_locked:
            bolt_unlock(a, grab, f_unl, None if lock_open else pulled + 0.035, None if lock_open else pulled + 0.03)
        elif not lock_open:
            a.bone(g["bolt"], g["bolt_chan"], [K(pulled + 0.03, g["bolt_unlock"], "lin"), K(pulled + 0.035, 0)])
            if g.get("bolt_catch"):
                a.bone(g["bolt_catch"], "rotY", [K(grab + 0.02, g["bolt_catch_up"]), K(grab + 0.05, 0)])
        dust_cover(a, grab)
        a.ev(grab + 0.04, "Sound:ChargeBack").ev(pulled - 0.03, "SlideToRear")
        if not lock_open:
            a.ev(pulled + 0.03, "InBattery").ev(pulled + 0.035, "Sound:BoltForward")
            if not from_locked:
                a.d["holdAt"] = pulled
        return a.out()
    A["ChargeHandle"] = charge()
    if g.get("safety_blocks_action"):
        A["ChargeBlocked"] = charge(blocked=True)
    if g["hold_open"]:
        A["LockOpen"] = charge(lock_open=True)
        A["ChargeFromLock"] = charge(from_locked=True)

    # bolt release (guns with a hold-open): slap the bolt catch / press the FAL catch
    if g["hold_open"] and g.get("bolt_catch"):
        a = Action(0.55)
        bc = g["bolt_catch_pos"]
        bf = [0.1, -0.6, -0.8] if g.get("legacy") else BR_F
        bkeys = [hold(0)]
        if not g.get("legacy"):     # out beside the handguard first, so the hand never cuts through it
            bkeys += [hand(0.10, "gun", [0, g["support_radius"] + 45, SIDE_Z], SIDE_F, [0, -1, 0], socket=g["support_socket"])]
        bkeys += [hand(0.22, "gun", add(bc, [-10, 30, 10]), bf, [0, -1, 0], interp="easeOut"),
                  hand(0.27, "gun", add(bc, [-6, 22, 4]), bf, [0, -1, 0])]
        if not g.get("legacy"):
            bkeys += [hand(0.40, "gun", [0, g["support_radius"] + 45, SIDE_Z], SIDE_F, [0, -1, 0], socket=g["support_socket"])]
        a.hand("L", bkeys + [hold(0.50)])
        a.fingers("L", "SupportWrap", [K(0, 1), K(0.1, 0), K(0.36, 0), K(0.5, 1)]).fingers("L", "ThumbPress", [K(0.1, 0), K(0.2, 1), K(0.3, 1), K(0.4, 0)])
        a.bone(g["bolt_catch"], "rotY", [K(0.25, g["bolt_catch_up"], "lin"), K(0.27, 0)])
        a.bone(car, "tX", [K(0.27, -(tr - 4), "lin"), K(0.305, 0)])
        a.bone(g["bolt"], g["bolt_chan"], [K(0.30, g["bolt_unlock"], "lin"), K(0.305, 0)])
        a.ev(0.27, "BoltRelease").ev(0.30, "InBattery").ev(0.305, "Sound:BoltForward")
        A["BoltRelease"] = a.out()

    fixed = g.get("fixed_mag")
    if fixed:
        # fixed magazine (SKS): loaded through the open action, emptied by swinging it open; no magazine moves
        A["ClipLoad"] = load_action(g, True)
        A["RoundLoad"] = load_action(g, False)
        A["FloorPlateDump"] = floor_plate_action(g)
    else:
        # magazines
        rock = g["mag_style"] == "rock"
        mr = g["mag_release_pos"]
        def mag_unlatch(a, t):
            a.bone(g["mag_release"], g["mag_release_chan"], [K(t - 0.04, 0, "lin"), K(t, g["mag_release_push"]), K(t + 0.08, g["mag_release_push"]), K(t + 0.12, 0)])
            a.ev(t, "MagDetach").ev(t, "Sound:MagRelease")

        # reload workspace: the rifle comes down off the eye line a little (butt still at the shoulder; at 9 cm the whole
        # rifle left the view), canted, so the
        # support hand works the magazine below the face instead of right in front of it
        RWS = {"tX": -30.0, "tZ": -55.0, "rotY": 4.0, "rotX": 20.0}
        def rws(a, keys):
            for ch, v in RWS.items():
                a.gun(ch, [K(t, v * f) for t, f in keys], pivot=g["grip_socket"])
        def rws_override(d, keys, until=None):
            """workspace keys on a built action; with until, the later keys of each channel (a charge after the reload) stay"""
            gd = d.setdefault("gun", {})
            for ch, v in RWS.items():
                later = [k for k in gd.get(ch, []) if until is not None and k[0] >= until - 1e-6]
                mine = [K(t, v * f) for t, f in keys if not (later and t >= later[0][0] - 1e-6)]
                gd[ch] = mine + later
            gd["pivot"] = g["grip_socket"]

        def mag_out(retain):
            a = Action(1.0 if retain else 0.6)
            t_rel = 0.25
            rws(a, [(0, 0), (0.2, 1), (0.6 if retain else 0.4, 1), (0.85 if retain else 0.58, 0)])
            if rock:
                a.hand("L", [hold(0), hand_on_mag(0.20, g, rock=0, interp="easeOut"), hand_on_mag(0.32, g, rock=g["mag_rock"]),
                             hand_on_mag(0.42, g, rock=g["mag_rock"], extra=[25, 0, -g["mag_clear"]])] +
                       ([hand(0.85, "body", g["mag_pouch"], [0, 0, -1], [-1, 0, 0], interp="easeIn")] if retain else [hold(0.58)]))
                a.bone(g["mag"], "rotY", [K(t_rel, 0, "easeOut"), K(0.32, g["mag_rock"])])
                a.bone(g["mag"], "tX", [K(0.32, 0), K(0.42, 25)]); a.bone(g["mag"], "tZ", [K(0.32, 0), K(0.42, -g["mag_clear"])])
                a.fingers("L", "ThumbPress", [K(0.12, 0), K(0.2, 1), K(0.3, 1), K(0.36, 0)])
            else:
                # AR: right index finger presses the release; mag drops or the left hand strips it
                a.fingers("R", "IndexTrigger", [K(0.12, 0), K(0.18, 0)])
                if retain:
                    mag_tracks_along(a, g, [(t_rel, 0, "easeOut"), (0.42, g["mag_clear"], None)])
                    a.hand("L", [hold(0), hand_on_mag(0.22, g, 0, interp="easeOut"), hand_on_mag(0.42, g, g["mag_clear"]),
                                 hand(0.85, "body", g["mag_pouch"], [0, 0, -1], [-1, 0, 0], interp="easeIn")])
                else:
                    mag_tracks_along(a, g, [(t_rel, 0, "easeIn"), (0.36, g["mag_clear"], None)])
                    a.hand("L", [hold(0), hand(0.2, "gun", add(sh["pos"], [-40, 0, -30]), sh["fwd"], sh["palm"], socket=sh["socket"]), hold(0.55)])
            mag_unlatch(a, t_rel)
            if retain:
                a.attach(0.42, "L", g["mag"]).ev(0.85, "MagStow").ev(0.87, "Sound:MagPouch")
                a.fingers("L", "SupportWrap", [K(0, 1), K(0.12, 0)]).fingers("L", "PalmMag", [K(0.15, 0), K(0.22, 1)])
            else:
                a.ev(0.42 if rock else 0.36, "MagDrop")
                if rock:
                    a.fingers("L", "SupportWrap", [K(0, 1), K(0.12, 0), K(0.45, 0), K(0.58, 1)]).fingers("L", "PalmMag", [K(0.12, 0), K(0.2, 1), K(0.4, 1), K(0.45, 0)])
            return a.out()
        A["MagOut"] = mag_out(True)
        A["MagDrop"] = mag_out(False)

        def mag_in(t0=0.0, in_ws=False):
            a = Action(t0 + 1.1)
            a.attach(t0, "L", g["mag"]).ev(t0, "MagFromPouch").ev(t0, "Sound:MagPouch")
            rws(a, [(t0, 1 if in_ws else 0), (t0 + 0.3, 1), (t0 + 0.85, 1), (t0 + 1.05, 0)])
            hk = [hand(t0, "body", g["mag_pouch"], [0, 0, -1], [-1, 0, 0])]
            if rock:   # hook the front lug, then rock the back up until it clicks
                hk += [hand_on_mag(t0 + 0.45, g, rock=g["mag_rock"], extra=[25, 0, -40], interp="easeOut"),
                       hand_on_mag(t0 + 0.55, g, rock=g["mag_rock"], extra=[0, 0, 0]),
                       hand_on_mag(t0 + 0.66, g, rock=0), hold(t0 + 0.95)]
                a.bone(g["mag"], "tX", [K(t0 + 0.45, 25), K(t0 + 0.55, 0)]); a.bone(g["mag"], "tZ", [K(t0 + 0.45, -40), K(t0 + 0.55, 0)])
                a.bone(g["mag"], "rotY", [K(t0 + 0.45, g["mag_rock"]), K(t0 + 0.55, g["mag_rock"], "easeIn"), K(t0 + 0.66, 0)])
                a.bone(g["mag_release"], g["mag_release_chan"], [K(t0 + 0.62, 0, "lin"), K(t0 + 0.65, g["mag_release_push"] * 0.5, "lin"), K(t0 + 0.67, 0)])
                seat = t0 + 0.66
            else:
                hk += [hand_on_mag(t0 + 0.45, g, 60, interp="easeOut"), hand_on_mag(t0 + 0.52, g, 30, interp="lin"), hand_on_mag(t0 + 0.60, g, 0),
                       hand_on_mag(t0 + 0.66, g, -3), hand_on_mag(t0 + 0.70, g, 0), hold(t0 + 0.95)]
                mag_tracks_along(a, g, [(t0 + 0.45, 60, "easeOut"), (t0 + 0.52, 30, "lin"), (t0 + 0.60, 0, None)])
                seat = t0 + 0.62
            a.hand("L", hk)
            a.attach(seat, "L", None)
            a.fingers("L", "PalmMag", [K(t0, 1), K(seat, 1), K(seat + 0.12, 0)]).fingers("L", "SupportWrap", [K(seat + 0.08, 0), K(t0 + 0.95, 1)])
            a.ev(seat, "MagAttach").ev(seat, "MagSeat").ev(seat, "Sound:MagIn")
            return a
        A["MagIn"] = mag_in().out()
        # the reloads keep the rifle in the workspace from the first mag move to the seat
        tac = merge(A["MagOut"], mag_in(0.9, in_ws=True).out(), 0.0)
        rws_override(tac, [(0, 0), (0.2, 1), (0.9 + 0.85, 1), (0.9 + 1.05, 0)])
        A["ReloadTactical"] = tac
        # empty: drop, insert, then the bolt release (FAL, AR) or a charge (AK, no hold-open)
        re = merge(merge(A["MagDrop"], mag_in(0.45, in_ws=True).out(), 0.0), A["BoltRelease"] if g["hold_open"] else A["ChargeHandle"], 1.5)
        rws_override(re, [(0, 0), (0.2, 1), (0.45 + 0.85, 1), (1.5, 0)], until=1.5)
        A["ReloadEmpty"] = re
        if not g.get("legacy"):
            # now and then the empty mag is caught and stowed instead of dropped (rare: picked in code)
            re2 = merge(merge(A["MagOut"], mag_in(0.9, in_ws=True).out(), 0.0), A["BoltRelease"] if g["hold_open"] else A["ChargeHandle"], 1.95)
            rws_override(re2, [(0, 0), (0.2, 1), (0.9 + 0.85, 1), (1.95, 0)], until=1.95)
            A["ReloadEmpty_rare2"] = re2

        # mag check: take the mag out, lift it to the eye with its top tipped back to show the top round, put it back
        a = Action(1.8)
        a.gun("rotX", [K(0, 0), K(0.2, 20), K(1.4, 20), K(1.65, 0)], pivot=g["grip_socket"])
        view = [340, 70, -110]
        Rm = rot_y(-45)
        def at_view(t):
            gp, gf, gpl = mag_grip(g)
            return hand(t, "camera", add(view, mat_vec(Rm, gp)), mat_vec(Rm, gf), mat_vec(Rm, gpl))
        if rock:
            clear = [25, 0, -g["mag_clear"]]
            a.hand("L", [hold(0), hand_on_mag(0.2, g, rock=0, interp="easeOut"), hand_on_mag(0.34, g, rock=g["mag_rock"]),
                         hand_on_mag(0.46, g, rock=g["mag_rock"], extra=clear), at_view(0.75), at_view(1.0),
                         hand_on_mag(1.2, g, rock=g["mag_rock"], extra=clear), hand_on_mag(1.32, g, rock=g["mag_rock"]),
                         hand_on_mag(1.44, g, rock=0), hold(1.72)])
            seat = 1.44
        else:
            a.hand("L", [hold(0), hand_on_mag(0.2, g, 0, interp="easeOut"), hand_on_mag(0.42, g, g["mag_clear"]), at_view(0.72), at_view(1.0),
                         hand_on_mag(1.2, g, g["mag_clear"], interp="lin"), hand_on_mag(1.3, g, 30, interp="lin"), hand_on_mag(1.36, g, 0),
                         hand_on_mag(1.40, g, -3), hold(1.7)])
            seat = 1.36
        mag_unlatch(a, 0.25)
        a.attach(0.25, "L", g["mag"]).attach(seat, "L", None)
        a.fingers("L", "SupportWrap", [K(0, 1), K(0.12, 0), K(1.5, 0), K(1.7, 1)]).fingers("L", "PalmMag", [K(0.12, 0), K(0.2, 1), K(seat, 1), K(seat + 0.1, 0)])
        a.ev(0.75, "MagCheckView").ev(seat, "MagAttach").ev(seat, "MagSeat").ev(seat, "Sound:MagIn")
        a.d["holdAt"] = 0.8
        A["MagCheck"] = a.out()

    # chamber (press) check: ease the bolt back 25 mm with the handle, look, let it close, tap forward
    a = Action(1.4)
    open_mm = 25.0
    if g["style"] == "ak":
        side, hf, hpalm, off = "R", [0.3, 0.2, -0.93], [0, 1, 0], [0, -14, 6]
    elif g["style"] == "fal":
        side, hf, hpalm, off = "L", FAL_HF, FAL_PALM, FAL_OFF
    elif g.get("legacy"):
        side, hf, hpalm, off = "L", [0.2, -0.95, 0.1], [-0.25, 0, -1], [-6, 10, 14]
    else:
        side, hf, hpalm, off = "L", AR_HF, AR_PALM, AR_OFF
    p0 = add(hp, off)
    new_path = side == "L" and not g.get("legacy")
    beside = hand(0.15, "gun", [0, g["support_radius"] + 45, SIDE_Z], SIDE_F, [0, -1, 0], socket=g["support_socket"])
    a.hand(side, [hold(0)] + ([beside] if new_path else []) + [hand(0.3, "gun", p0, hf, hpalm, interp="easeOut"), hand(0.45, "gun", add(p0, [-open_mm, 0, 0]), hf, hpalm),
                  hand(0.95, "gun", add(p0, [-open_mm, 0, 0]), hf, hpalm), hand(1.05, "gun", p0, hf, hpalm)]
           + ([hand(1.2, "gun", [0, g["support_radius"] + 45, SIDE_Z], SIDE_F, [0, -1, 0], socket=g["support_socket"])] if new_path else []) + [hold(1.35)])
    if g["style"] in ("ar", "fal") and not g.get("legacy"):     # off the cheek, out and down, as for charging
        out = AR_OUT if g["style"] == "ar" else FAL_PC_OUT
        a.gun("tX", [K(0, 0), K(0.3, out[0]), K(1.05, out[0]), K(1.3, 0)])
        a.gun("tZ", [K(0, 0), K(0.3, out[1]), K(1.05, out[1]), K(1.3, 0)])
    hold_pose = "Grip" if side == "R" else "SupportWrap"
    a.fingers(side, hold_pose, [K(0, 1), K(0.15, 0), K(1.15, 0), K(1.35, 1)]).fingers(side, FAL_POSE if g["style"] == "fal" else "PinchRack",
        [K(0.24, 0), K(0.3, 1), K(1.05, 1), K(1.11, 0)] if g["style"] == "fal" else [K(0.15, 0), K(0.3, 1), K(1.05, 1), K(1.15, 0)])
    if g["style"] == "fal" and not g.get("legacy"):
        a.fingers(side, "Open", [K(0.05, 0), K(0.15, 1), K(0.24, 1), K(0.3, 0), K(1.05, 0), K(1.11, 1), K(1.18, 1), K(1.3, 0)])
    if g["handle_moves_with_carrier"]:
        a.bone(car, "tX", [K(0.3, 0), K(0.45, -open_mm), K(0.95, -open_mm), K(1.05, 0)])
    else:
        a.bone(g["charging_handle"], "tX", [K(0.3, 0), K(0.45, -open_mm), K(0.95, -open_mm), K(1.05, 0)])
        a.bone(car, "tX", [K(0.3, 0), K(0.45, -open_mm), K(0.95, -open_mm), K(1.05, 0)])
    a.bone(g["bolt"], g["bolt_chan"], [K(0.3, 0), K(0.36, g["bolt_unlock"]), K(1.0, g["bolt_unlock"]), K(1.05, 0)])
    pc_roll = -30 if g["style"] != "fal" else FAL_PC_ROLL
    a.gun("rotX", [K(0, 0), K(0.3, pc_roll), K(1.0, pc_roll), K(1.3, 0)], pivot=g["grip_socket"])
    dust_cover(a, 0.3)
    a.ev(0.6, "ChamberView").ev(1.05, "Sound:BoltForward")
    a.d["holdAt"] = 0.6
    A["PressCheck"] = a.out()

    # safety / selector
    def safety(on):
        a = Action(0.45)
        fr, to = (g["sel_fire"], g["sel_safe"]) if on else (g["sel_safe"], g["sel_fire"])
        a.bone(g["selector"], "rotY", [K(0.12, fr, "easeIn"), K(0.22, to)])
        if g.get("safety_finger"):   # safety behind the trigger: the trigger finger pushes it
            a.fingers("R", "IndexTrigger", [K(0.0, 0.7), K(0.08, 0), K(0.14, 1), K(0.24, 1), K(0.34, 0.7)])
        elif g["style"] == "ak":   # long lever on the right: right index finger / thumb sweeps it
            a.fingers("R", "IndexTrigger", [K(0.0, 0), K(0.1, 0)])
            a.hand("R", [hold(0), hand(0.12, "gun", add(g["selector_pos"], [40, -22, -14]), [0.2, 0.3, -0.93], [0, 1, 0], interp="easeOut"),
                         hand(0.22, "gun", add(g["selector_pos"], [40, -22, -20 if not on else -8]), [0.2, 0.3, -0.93], [0, 1, 0]), hold(0.42)])
        else:
            a.fingers("R", "ThumbPress", [K(0, 0), K(0.10, 1), K(0.26, 1), K(0.38, 0)])
        a.ev(0.22, "SafetyOn" if on else "SafetyOff").ev(0.22, "Sound:SafetyClick")
        return a.out()
    A["SafetyOn"] = safety(True)
    A["SafetyOff"] = safety(False)

    if fixed:
        # no magazine to slap or strip: tap-rack is a charge; a double feed is cleared by locking the carrier back,
        # swinging the magazine open to dump the rounds, and charging twice
        A["TapRack"] = A["ChargeHandle"]
        A["ClearStovepipe"] = dict(A["ChargeHandle"], events=sorted(A["ChargeHandle"]["events"] + [[0.40, "ClearMalfunction"]], key=lambda e: e[0]))
        A["ClearStovepipe"].pop("holdAt", None)
        seq = A["LockOpen"]
        seq = merge(seq, A["FloorPlateDump"], seq["duration"]); t = seq["duration"]
        for i in range(2):
            seq = merge(seq, A["ChargeHandle"], t); t = seq["duration"]
        seq["events"].append([round(A["LockOpen"]["duration"] + 0.5, 4), "ClearMalfunction"]); seq["events"].sort(key=lambda e: e[0])
        A["ClearDoubleFeed"] = seq
    else:
        # tap-rack
        tap_side = 0 if g.get("legacy") else TAP_SIDE
        a = Action(0.34)
        if g.get("mag_base") and not g.get("legacy"):
            # a real slap: palm up under the base plate, fingers forward, forearm coming from below (a hand wrapped on the
            # mag side has its fingers down, which lifts the elbow out beside the face)
            b = g["mag_base"]; fw = norm([1, 0, 0.1]); up = [0, 0, 1]
            # out and down ahead of the base plate first, so the hand never cuts through the magazine on its way
            w1, w2 = way_to_mag(g, fw, up)
            a.hand("L", [hold(0), w1(0.05), w2(0.09), hand(0.13, "gun", add(b, [-15, 0, -45]), fw, up, interp="easeOut"),
                         hand(0.16, "gun", add(b, [-15, 0, -TAP_GAP]), fw, up), hand(0.21, "gun", add(b, [-15, 0, -40]), fw, up),
                         w2(0.25), w1(0.29), hold(0.34)])
        elif rock:
            a.hand("L", [hold(0), hand_on_mag(0.12, g, rock=0, extra=[0, 0, -8], interp="easeOut", side=tap_side), hand_on_mag(0.16, g, rock=0, side=tap_side), hold(0.32)])
        else:
            a.hand("L", [hold(0), hand_on_mag(0.12, g, 8, interp="easeOut", side=tap_side), hand_on_mag(0.16, g, -2, side=tap_side), hold(0.32)])
        a.fingers("L", "SupportWrap", [K(0, 1), K(0.06, 0), K(0.24, 0), K(0.32, 1)]).fingers("L", "PalmMag", [K(0.06, 0), K(0.12, 1), K(0.18, 1), K(0.24, 0)])
        a.ev(0.16, "MagSeat").ev(0.16, "Sound:MagTap")
        A["TapRack"] = merge(a.out(), A["ChargeHandle"], 0.28)
        A["ClearStovepipe"] = dict(A["ChargeHandle"], events=sorted(A["ChargeHandle"]["events"] + [[0.40, "ClearMalfunction"]], key=lambda e: e[0]))
        A["ClearStovepipe"].pop("holdAt", None)
        seq = A.get("LockOpen", A["ChargeHandle"])
        seq = merge(seq, A["MagDrop"], seq["duration"]); t = seq["duration"]
        for i in range(3):
            seq = merge(seq, A["ChargeHandle"], t); t = seq["duration"]
        seq = merge(seq, A["MagIn"], t); t = seq["duration"]
        seq = merge(seq, A["ChargeHandle"], t)
        seq["events"].append([round(A.get("LockOpen", A["ChargeHandle"])["duration"] + 1.0, 4), "ClearMalfunction"]); seq["events"].sort(key=lambda e: e[0])
        A["ClearDoubleFeed"] = seq

    # low ready <-> shouldered
    def shoulder(up):
        a = Action(0.55)
        lo = {"tZ": -170, "tX": -60, "rotY": 30}
        for ch, v in lo.items():
            a.gun(ch, [K(0, v), K(0.5, 0)] if up else [K(0, 0), K(0.5, v)], pivot=g["grip_socket"])
        a.ev(0.5 if up else 0.0, "Shouldered" if up else "LowReady")
        return a.out()
    A["Draw"] = shoulder(True)
    A["Holster"] = shoulder(False)

    a = Action(2.6)
    if g.get("legacy"):
        a.gun("tX", [K(0, 0), K(0.4, -80), K(2.2, -80), K(2.6, 0)], pivot=g["grip_socket"])
    else:     # less far back and a little lower, so the hands stay clear of the eyes
        a.gun("tX", [K(0, 0), K(0.4, INSP_TX), K(2.2, INSP_TX), K(2.6, 0)], pivot=g["grip_socket"])
        a.gun("tZ", [K(0, 0), K(0.4, INSP_TZ), K(2.2, INSP_TZ), K(2.6, 0)], pivot=g["grip_socket"])
    a.gun("rotX", [K(0, 0), K(0.5, -45), K(1.2, -45), K(1.6, 35), K(2.1, 35), K(2.6, 0)])
    a.gun("rotZ", [K(0, 0), K(0.5, 15), K(1.2, 15), K(1.6, -12), K(2.1, -12), K(2.6, 0)])
    A["Inspect"] = a.out()

    states = {
        "BoltHome": {car: {"tX": 0}, g["bolt"]: {g["bolt_chan"]: 0}},
        "BoltLocked": {car: {"tX": -(tr - 4)}, g["bolt"]: {g["bolt_chan"]: g["bolt_unlock"]}},
        "SafetyOn": {g["selector"]: {"rotY": g["sel_safe"]}}, "SafetyOff": {g["selector"]: {"rotY": g["sel_fire"]}},
    }
    if not fixed:
        states["MagIn"] = {g["mag"]: {"tX": 0, "tZ": 0, "rotY": 0}}; states["MagOut"] = {g["mag"]: {"tZ": -500}}
    if g.get("bolt_catch"):
        states["BoltLocked"][g["bolt_catch"]] = {"rotY": g["bolt_catch_up"]}; states["BoltHome"][g["bolt_catch"]] = {"rotY": 0}
    if g.get("sel_auto") is not None:
        states["FullAuto"] = {g["selector"]: {"rotY": g["sel_auto"]}}
    if g.get("dust_cover"):
        states["DustCoverOpen"] = {g["dust_cover"]: {"rotX": g["dust_open"]}}; states["DustCoverClosed"] = {g["dust_cover"]: {"rotX": 0}}
    return A, states, {"handR": grip_hold(g), "handL": support_hold(g), "fingersR": {"Grip": 1, "IndexTrigger": 0}, "fingersL": {"SupportWrap": 1}}

# ---------------------------------------------------------------- loading a fixed magazine (bolt-action, SKS)
# loading through the open action: rifle turned so the top of the receiver faces the eyes, right hand from the
# ammo pouch to above the magazine well, thumb pushes the rounds down
def load_action(g, clip):
    piv = g["grip_socket"]
    # round 9: the way up took 0.15 s for a round (9 m/s peak, whippy); 0.15 s more for both
    a = Action(1.85 if clip else 1.4)
    t_top = 0.9 if clip else 0.72
    t_push = t_top + (0.25 if clip else 0.12)
    mw = g["magwell"]
    end = a.d["duration"] - 0.05
    for ch, v in g["load_gun"].items():
        a.gun(ch, [K(0, 0), K(0.3, v), K(t_push + 0.2, v), K(end, 0)], pivot=piv)
    over_f, over_p = [0.55, -0.3, -0.78], [0.0, 0.25, -0.97]        # fingers forward and down, palm down over the action
    # the hand 4.2 cm right of the clip (the game's HandPropShift puts the clip 2 cm left of the hand to match): at 2.2
    # the fingertips reached round the far side of these 4-5 cm wide rifles and showed through the stock and magazine
    above = add(mw, [-25, -42, 75 if clip else 50])
    pressed = add(mw, [-25, -42, 30 if clip else 25])
    t_pouch = 0.35 if clip else 0.25
    t_back = t_push + 0.12 + (end - t_push - 0.12) * 0.4
    # on the way up from the pouch the hand goes round under the right side of the rifle (14 cm below the action, 11 cm
    # right of centre): straight from the pouch it passed up through the stock and magazine (round 7, ~0.05 s)
    # (round 8: with smoothstep on both halves the hand stopped dead at that point; it now speeds up out of the pouch
    # and slows only on the way in)
    a.hand("R", [hold(0), hand(t_pouch, "body", g["ammo_pouch"], [0, 0, -1], [-1, 0, 0], interp="accel"),
                 hand((t_pouch + t_top - 0.12) / 2, "gun", add(mw, [-40, -110, -140]), over_f, over_p, interp="decel"),
                 hand(t_top - 0.12, "gun", add(above, [0, -40, 40]), over_f, over_p), hand(t_top, "gun", above, over_f, over_p),
                 hand(t_push, "gun", pressed, over_f, over_p, interp="easeIn"),
                 hand(t_push + 0.12, "gun", add(above, [0, -30, 20]), over_f, over_p, interp="accel"),
                 # back to the grip out round the right side (straight down over the top the fingers went through the stock)
                 hand(t_back, "gun", add(mw, [-110, -110, -30]), over_f, over_p, interp="decel"),
                 hold(end, "easeOut")])
    a.fingers("R", "Grip", [K(0, 1), K(0.12, 0), K(t_back, 0), K(end, 1)])
    # held through the push (with only the thumb pressing) so the index stays straight along the side of the gun
    a.fingers("R", "ClipHold", [K(0.2, 0), K(0.35 if clip else 0.25, 1), K(t_push + 0.1, 1), K(t_push + 0.18, 0)])
    a.fingers("R", "ThumbPress", [K(t_top - 0.05, 0), K(t_top, 1), K(t_push + 0.05, 1), K(t_push + 0.12, 0)])
    # the thumb folds back out of the way on the way back and wraps only once the hand is on the grip (closing on the
    # way it went through the stock, round 10; only lifted, it still pointed across the palm into it, round 11)
    a.fingers("R", "ThumbClear", [K(t_back - 0.06, 0), K(t_back + 0.04, 1), K(end - 0.05, 1), K(end, 0)])
    a.ev(0.35 if clip else 0.25, "Sound:MagPouch")
    if clip:
        # the empty clip is let go as the hand comes up off the action (PropAway hides it in the hand)
        a.ev(t_top, "Sound:MagBump").ev(t_push, "ClipStrip").ev(t_push, "Sound:MagIn").ev(t_push + 0.1, "PropAway")
    else:
        a.ev(t_push, "RoundIn").ev(t_push, "Sound:MagIn")
    return a.out()

def floor_plate_action(g):
    """the support hand comes under the magazine, the thumb presses the latch, the rounds fall into the palm
    and out; the gun drops the plate open and swings it shut again by itself (FloorPlateMotion)"""
    piv = g["grip_socket"]
    a = Action(1.0)
    fl = g["floor_latch"]
    under_f, under_p = [0.2, -0.95, 0.1], [0.0, 0.0, 1.0]
    a.hand("L", [hold(0), hand(0.22, "gun", add(fl, [40, 10, -60]), under_f, under_p, interp="easeOut"),
                 hand(0.32, "gun", add(fl, [30, 10, -30]), under_f, under_p), hand(0.55, "gun", add(fl, [40, 10, -70]), under_f, under_p),
                 hold(0.92, "easeOut")])
    a.fingers("L", "SupportWrap", [K(0, 1), K(0.12, 0), K(0.6, 0), K(0.92, 1)]).fingers("L", "ThumbPress", [K(0.24, 0), K(0.32, 1), K(0.42, 1), K(0.5, 0)])
    for ch, v in (("rotX", 15.0), ("tZ", -40.0)):
        a.gun(ch, [K(0, 0), K(0.25, v), K(0.6, v), K(0.9, 0)], pivot=piv)
    a.ev(0.32, "FloorPlateOpen").ev(0.32, "Sound:MagRelease")
    return a.out()

# ---------------------------------------------------------------- BOLT-ACTION rifles
def bolt_actions(g):
    """Bolt-action rifle moves: Fire (no cycling: the bolt is worked by hand), DryFire, BoltOpen (lift the handle and
    pull the bolt back; it stays open), BoltClose (push it home and turn it down), ClipLoad (strip a clip into the
    magazine through the open action), RoundLoad (one round), FloorPlateDump, Draw, Holster, Inspect."""
    A = {}
    trig, bolt, tr = g["trigger"], g["bolt"], g["bolt_travel"]
    piv = g["grip_socket"]
    K0 = g["knob"]
    # the hand pinches the knob from behind with thumb and index, palm toward the gun, wrist low behind it
    OFF, FWD, PALM = [-22.0, -6.0, -4.0], [0.75, 0.1, 0.65], [0.0, 1.0, 0.0]

    def knob_hand(t, turn_u, back_mm, interp=None):
        """right hand on the knob with the bolt turned turn_u (0 shut .. 1 fully up) and pulled back_mm"""
        R = rot_x(g["bolt_turn"] * turn_u)
        pos = add(add(mat_vec(R, K0), [-back_mm, 0, 0]), mat_vec(R, OFF))
        return hand(t, "gun", pos, mat_vec(R, FWD), mat_vec(R, PALM), interp=interp)

    def cycle_gun(a, t_in, t_out, end):
        for ch, v in g["cycle_gun"].items():
            a.gun(ch, [K(0, 0), K(t_in, v), K(t_out, v), K(end, 0)], pivot=piv)

    def fire():
        brk = 0.05
        a = Action(brk + g["recoil"]["settle"] + 0.08)
        a.bone(trig, "rotY", [K(0, 0, "easeIn"), K(brk, g["trigger_pull"], "easeOut"), K(brk + 0.10, 0)])
        a.fingers("R", "IndexTrigger", [K(0, 0.7, "easeIn"), K(brk, 1), K(brk + 0.10, 0.7)])
        a.ev(brk - 0.002, "HammerDrop").ev(brk, "ShotBreak").ev(brk + 0.09, "TriggerReset")
        return a.out()
    A["Fire"] = fire()

    a = Action(0.22)
    a.bone(trig, "rotY", [K(0, 0, "easeIn"), K(0.07, g["trigger_pull"], "easeOut"), K(0.18, 0)])
    a.fingers("R", "IndexTrigger", [K(0, 0.7), K(0.07, 1), K(0.18, 0.7)])
    a.ev(0.07, "Sound:DryFire").ev(0.07, "HammerDrop")
    A["DryFire"] = a.out()

    # BoltOpen: hand off the grip to the knob, lift it (the gun turns the bolt over the first bolt_turn_frac of the
    # travel), pull it all the way back, and the hand returns to the grip; the bolt stays open (manual action)
    turn_mm = tr * g["bolt_turn_frac"]
    a = Action(0.78)
    t_grab, t_up, t_back = 0.20, 0.30, 0.44
    a.hand("R", [hold(0), knob_hand(t_grab - 0.06, 0, 0, "easeOut"), knob_hand(t_grab, 0, 0), knob_hand(t_up - 0.05, 0.5, turn_mm * 0.5),
                 knob_hand(t_up, 1, turn_mm), knob_hand(t_back, 1, tr, "easeOut"), knob_hand(t_back + 0.05, 1, tr), hold(0.74, "easeOut")])
    a.bone(bolt, "tX", [K(t_grab, 0, "lin"), K(t_up, -turn_mm, "easeIn"), K(t_back, -tr)])
    a.fingers("R", "Grip", [K(0, 1), K(0.1, 0), K(t_back + 0.08, 0), K(0.74, 1)])
    a.fingers("R", "PinchRack", [K(0.08, 0), K(t_grab, 1), K(t_back + 0.04, 1), K(t_back + 0.12, 0)])
    cycle_gun(a, 0.18, t_back + 0.06, 0.76)
    a.ev(t_up - 0.02, "Sound:BoltLock").ev(t_up + 0.03, "Sound:ChargeBack").ev(t_back - 0.02, "SlideToRear")
    A["BoltOpen"] = a.out()

    # BoltClose: hand to the knob at the back, push home (ActionClose: the gun runs the bolt forward, stripping a round,
    # and turns it down), turn the handle down, hand back to the grip
    a = Action(0.80)
    t_grab = 0.20; t_home = t_grab + g["push_time"]
    a.hand("R", [hold(0), knob_hand(t_grab - 0.06, 1, tr + 10, "easeOut"), knob_hand(t_grab, 1, tr),
                 knob_hand(t_home - 0.04, 1, turn_mm, "easeIn"), knob_hand(t_home, 0.4, turn_mm * 0.4), knob_hand(t_home + 0.05, 0, 0),
                 hold(0.76, "easeOut")])
    a.fingers("R", "Grip", [K(0, 1), K(0.1, 0), K(t_home + 0.08, 0), K(0.76, 1)])
    a.fingers("R", "PinchRack", [K(0.08, 0), K(t_grab, 1), K(t_home + 0.04, 1), K(t_home + 0.12, 0)])
    cycle_gun(a, 0.16, t_home + 0.06, 0.78)
    a.ev(t_grab, "ActionClose").ev(t_home - 0.03, "Sound:BoltForward").ev(t_home + 0.04, "Sound:BoltLock").ev(t_home + 0.05, "InBattery")
    A["BoltClose"] = a.out()

    A["ClipLoad"] = load_action(g, True)
    A["RoundLoad"] = load_action(g, False)
    A["FloorPlateDump"] = floor_plate_action(g)

    def shoulder(up):
        a = Action(0.6)
        lo = {"tZ": -170, "tX": -60, "rotY": 30}
        for ch, v in lo.items():
            a.gun(ch, [K(0, v), K(0.55, 0)] if up else [K(0, 0), K(0.55, v)], pivot=piv)
        a.ev(0.55 if up else 0.0, "Shouldered" if up else "LowReady")
        return a.out()
    A["Draw"] = shoulder(True)
    A["Holster"] = shoulder(False)

    a = Action(2.6)
    a.gun("tX", [K(0, 0), K(0.4, INSP_TX), K(2.2, INSP_TX), K(2.6, 0)], pivot=piv)
    a.gun("tZ", [K(0, 0), K(0.4, INSP_TZ), K(2.2, INSP_TZ), K(2.6, 0)], pivot=piv)
    a.gun("rotX", [K(0, 0), K(0.5, -45), K(1.2, -45), K(1.6, 35), K(2.1, 35), K(2.6, 0)])
    a.gun("rotZ", [K(0, 0), K(0.5, 15), K(1.2, 15), K(1.6, -12), K(2.1, -12), K(2.6, 0)])
    A["Inspect"] = a.out()

    states = {"BoltHome": {bolt: {"tX": 0, "rotX": 0}}, "BoltLocked": {bolt: {"tX": -tr, "rotX": g["bolt_turn"]}}}
    return A, states, {"handR": grip_hold(g), "handL": support_hold(g), "fingersR": {"Grip": 1, "IndexTrigger": 0}, "fingersL": {"SupportWrap": 1}}

# ---------------------------------------------------------------- LEVER-ACTION rifles
def lever_actions(g):
    """Lever-action moves: Fire, DryFire, LeverOpen (the fingers in the loop swing it down; it stays open), LeverClose
    (pull it back up: ActionClose), RoundLoad (a round pushed into the loading gate), Draw, Holster, Inspect."""
    A = {}
    trig, bolt, tr = g["trigger"], g["bolt"], g["bolt_travel"]
    piv = g["grip_socket"]; LP = g["lever_pivot"]
    gh = grip_hold(g)
    gpos = add(SOCKETS["Rifle_Lever"][g["grip_socket"]], gh["pos"])
    # the hand goes with the loop, but only part of the way round (the palm stays near the wrist of the stock):
    # done in the game (UHoldoverGunData::GripHandRidesActionHandle = 0.6), not with hand keys

    brk = 0.05
    a = Action(brk + g["recoil"]["settle"] + 0.08)
    a.bone(trig, "rotY", [K(0, 0, "easeIn"), K(brk, g["trigger_pull"], "easeOut"), K(brk + 0.10, 0)])
    a.fingers("R", "IndexTrigger", [K(0, 0.7, "easeIn"), K(brk, 1), K(brk + 0.10, 0.7)])
    a.ev(brk - 0.002, "HammerDrop").ev(brk, "ShotBreak").ev(brk + 0.09, "TriggerReset")
    A["Fire"] = a.out()

    a = Action(0.22)
    a.bone(trig, "rotY", [K(0, 0, "easeIn"), K(0.07, g["trigger_pull"], "easeOut"), K(0.18, 0)])
    a.fingers("R", "IndexTrigger", [K(0, 0.7), K(0.07, 1), K(0.18, 0.7)])
    a.ev(0.07, "Sound:DryFire").ev(0.07, "HammerDrop")
    A["DryFire"] = a.out()

    # LeverOpen: the trigger finger leaves the trigger, the hand pushes the loop down and forward; the bolt's track
    # drives the action (lever, locking bolt, hammer follow it in the gun code); the carrier lifts the next round
    a = Action(0.55)
    t0, t1 = 0.10, 0.30
    # the hand stays in the loop: the game turns it with the lever (GripHandRidesActionHandle), so it
    # also stays there while the lever is held open; as timeline keys it let go of the lever when the move ended
    a.bone(bolt, "tX", [K(t0, 0, "easeIn"), K(t1, -tr)])
    a.bone(g["carrier"], "rotY", [K(t1 - 0.06, 0, "easeIn"), K(t1, g["carrier_up"])])
    a.bone(g["lever_link"], "rotY", [K(t0, 0, "easeIn"), K(t1, g["link_open"])])
    a.fingers("R", "IndexTrigger", [K(0, 0.7), K(0.08, 0)])
    a.gun("rotX", [K(0, 0), K(t1, 6), K(0.55, 4)], pivot=piv)          # the rifle rolls a little with the push
    a.ev(t0 + 0.02, "Sound:BoltLock").ev(t0 + 0.06, "Sound:ChargeBack").ev(t1 - 0.02, "SlideToRear")
    A["LeverOpen"] = a.out()

    # LeverClose: the hand pulls the loop back up against the wrist (ActionClose: the gun runs the bolt home, chambering
    # a round, and raises the locking bolt); the trigger finger goes back in
    a = Action(0.45)
    t0 = 0.04; t1 = t0 + g["push_time"]
    a.bone(g["carrier"], "rotY", [K(t0, g["carrier_up"], "easeIn"), K(t0 + 0.05, 0)])
    a.bone(g["lever_link"], "rotY", [K(t0, g["link_open"], "easeIn"), K(t1, 0)])
    a.fingers("R", "IndexTrigger", [K(t1, 0), K(0.42, 0.7)])
    a.gun("rotX", [K(0, 4), K(t1, 0)], pivot=piv)
    a.ev(t0, "ActionClose").ev(t1 - 0.02, "Sound:BoltForward").ev(t1, "Sound:BoltLock").ev(t1 + 0.01, "InBattery")
    A["LeverClose"] = a.out()

    # RoundLoad: the rifle rolls so the gate faces up; the right hand brings a round from the pouch, sets its nose in
    # the gate and the thumb pushes it forward into the tube (the gate swings in and snaps back)
    a = Action(1.4)     # round 9: 0.15 s more for the way up (it was the fastest of the loads)
    mw = g["magwell"]; t_at = 0.75; t_push = 0.93; end = 1.35
    t_back = t_push + 0.12 + (end - t_push - 0.12) * 0.4
    for ch, v in g["load_gun"].items():
        a.gun(ch, [K(0, 0), K(0.3, v), K(t_push + 0.2, v), K(end, 0)], pivot=piv)
    side_f, side_p = [0.95, 0.0, -0.3], [0.0, 1.0, 0.0]          # fingers forward along the receiver, palm toward it
    # the palm 3 cm further right than the round (the game's HandPropShift puts the round 3 cm left of the hand): at
    # -38 the curled fingertips reached 6.6 cm left of centre, through the receiver
    # up from the pouch round under the right side of the rifle (straight up, the forearm cut 4 cm into it)
    a.hand("R", [hold(0), hand(0.25, "body", g["ammo_pouch"], [0, 0, -1], [-1, 0, 0], interp="accel"),
                 hand((0.25 + t_at - 0.12) / 2, "gun", add(mw, [-90, -160, -170]), side_f, side_p, interp="decel"),
                 hand(t_at - 0.12, "gun", add(mw, [-95, -100, 20]), side_f, side_p), hand(t_at, "gun", add(mw, [-90, -68, 0]), side_f, side_p),
                 hand(t_push, "gun", add(mw, [-60, -66, 0]), side_f, side_p, interp="easeIn"),
                 hand(t_push + 0.12, "gun", add(mw, [-90, -90, 10]), side_f, side_p, interp="accel"),
                 hand(t_back, "gun", add(mw, [-110, -130, -40]), side_f, side_p, interp="decel"),   # out round the right side
                 hold(end, "easeOut")])
    a.fingers("R", "Grip", [K(0, 1), K(0.12, 0), K(t_back, 0), K(end, 1)])
    a.fingers("R", "ClipHold", [K(0.15, 0), K(0.25, 1), K(t_push + 0.1, 1), K(t_push + 0.18, 0)])
    a.fingers("R", "ThumbPress", [K(t_at - 0.05, 0), K(t_at, 1), K(t_push + 0.05, 1), K(t_push + 0.12, 0)])
    a.fingers("R", "ThumbClear", [K(t_back - 0.06, 0), K(t_back + 0.04, 1), K(end - 0.05, 1), K(end, 0)])
    a.bone(g["gate"], "rotZ", [K(t_at + 0.04, 0, "easeIn"), K(t_at + 0.10, g["gate_push"]), K(t_push + 0.02, g["gate_push"]), K(t_push + 0.06, 0)])
    a.ev(0.25, "Sound:MagPouch").ev(t_at + 0.08, "Sound:MagBump").ev(t_push, "RoundIn").ev(t_push, "Sound:MagIn")
    A["RoundLoad"] = a.out()

    def shoulder(up):
        a = Action(0.6)
        lo = {"tZ": -170, "tX": -60, "rotY": 30}
        for ch, v in lo.items():
            a.gun(ch, [K(0, v), K(0.55, 0)] if up else [K(0, 0), K(0.55, v)], pivot=piv)
        a.ev(0.55 if up else 0.0, "Shouldered" if up else "LowReady")
        return a.out()
    A["Draw"] = shoulder(True)
    A["Holster"] = shoulder(False)

    a = Action(2.6)
    a.gun("tX", [K(0, 0), K(0.4, INSP_TX), K(2.2, INSP_TX), K(2.6, 0)], pivot=piv)
    a.gun("tZ", [K(0, 0), K(0.4, INSP_TZ), K(2.2, INSP_TZ), K(2.6, 0)], pivot=piv)
    a.gun("rotX", [K(0, 0), K(0.5, -45), K(1.2, -45), K(1.6, 35), K(2.1, 35), K(2.6, 0)])
    a.gun("rotZ", [K(0, 0), K(0.5, 15), K(1.2, 15), K(1.6, -12), K(2.1, -12), K(2.6, 0)])
    A["Inspect"] = a.out()

    states = {"BoltHome": {bolt: {"tX": 0}, g["lever"]: {"rotY": 0}, g["carrier"]: {"rotY": 0}, g["lever_link"]: {"rotY": 0}},
              "BoltLocked": {bolt: {"tX": -tr}, g["lever"]: {"rotY": g["lever_open"]}, g["carrier"]: {"rotY": g["carrier_up"]},
                             g["lever_link"]: {"rotY": g["link_open"]}}}
    return A, states, {"handR": grip_hold(g), "handL": support_hold(g), "fingersR": {"Grip": 1, "IndexTrigger": 0}, "fingersL": {"SupportWrap": 1}}

# ---------------------------------------------------------------- merging actions in sequence
def shift_keys(keys, dt):
    return [[round(k[0] + dt, 4)] + k[1:] for k in keys]

def merge(a, b, dt):
    """returns action a with action b appended, starting at time dt. Per channel, a's keys are kept up to the
    moment b's own keys for that channel begin (so b may start its tracks later than dt)"""
    out = json.loads(json.dumps(a))
    out.pop("holdAt", None)          # chained drills play straight through
    out["duration"] = round(max(a["duration"], dt + b["duration"]), 4)
    def join(old, new):
        if not new: return old
        cut = new[0][0] + dt
        return [k for k in old if k[0] < cut - 1e-9] + shift_keys(new, dt)
    for bone, chans in b.get("bones", {}).items():
        for ch, keys in chans.items():
            old = out.setdefault("bones", {}).setdefault(bone, {}).get(ch, [])
            out["bones"][bone][ch] = join(old, keys)
    if "gun" in b:
        g = out.setdefault("gun", {})
        for ch, keys in b["gun"].items():
            if ch == "pivot": g.setdefault("pivot", keys); continue
            g[ch] = join(g.get(ch, []), keys)
    for side in ("L", "R"):
        hk = b.get("hand" + side)
        if hk:
            cut = hk[0]["t"] + dt
            old = [k for k in out.get("hand" + side, []) if k["t"] < cut - 1e-9]
            out["hand" + side] = old + [dict(k, t=round(k["t"] + dt, 4)) for k in hk]
        for pose, keys in b.get("fingers" + side, {}).items():
            fs = out.setdefault("fingers" + side, {}); fs[pose] = join(fs.get(pose, []), keys)
    out["events"] = sorted(out.get("events", []) + [[round(e[0] + dt, 4), e[1]] for e in b.get("events", [])], key=lambda e: e[0])
    att = out.get("attach", []) + [[round(e[0] + dt, 4)] + e[1:] for e in b.get("attach", [])]
    if att: out["attach"] = sorted(att, key=lambda e: e[0])
    return out

# ---------------------------------------------------------------- checks
def check(gun, data):
    errs = []
    for name, a in data["actions"].items():
        d = a["duration"]
        def keys_ok(where, keys):
            ts = [k[0] for k in keys]
            if ts != sorted(ts): errs.append("%s %s %s: keys out of order" % (gun, name, where))
            if ts and (ts[0] < 0 or ts[-1] > d + 1e-6): errs.append("%s %s %s: key outside 0..%s" % (gun, name, where, d))
        for bone, chans in a.get("bones", {}).items():
            for ch, keys in chans.items(): keys_ok(bone + "." + ch, keys)
        for ch, keys in a.get("gun", {}).items():
            if ch != "pivot": keys_ok("gun." + ch, keys)
        for side in ("L", "R"):
            hk = a.get("hand" + side, [])
            ts = [k["t"] for k in hk]
            if ts != sorted(ts): errs.append("%s %s hand%s: keys out of order" % (gun, name, side))
            if ts and ts[-1] > d + 1e-6: errs.append("%s %s hand%s: key after the end" % (gun, name, side))
            for pose, keys in a.get("fingers" + side, {}).items(): keys_ok("fingers%s.%s" % (side, pose), keys)
        for e in a.get("events", []):
            if e[0] > d + 1e-6: errs.append("%s %s: event %s after the end" % (gun, name, e[1]))
    return errs

# ---------------------------------------------------------------- export to the game's format (docs/animation/gun_anim_format.md)
# Above, tracks are authored per channel (tX, rotY, ...) with [t, value, interp] keys. The game wants one location
# track and one rotation track per bone, rotations as axis + degrees, keys as {"t", "v", "ease"}, hand targets with
# absolute gun-space positions, and finger weights as {"t", "pose", "weight"} keys. This section converts.

SOCKETS = {   # socket bones used as hand anchors (gun space, mm), from docs/weapons/<gun>.md
    "Pistol_M9":   {"GripHand": [18, 0, -80]},
    "Pistol_1911": {"GripHand": [16.5, 0, -80]},
    "Pistol_G17":  {"GripHand": [22.5, 0, -78]},
    "Rifle_AK":    {"GripHand": [-183.6, 0, -84], "SupportHand": [130, 0, -12]},
    "Rifle_FAL":   {"GripHand": [-196.7, 0, -84], "SupportHand": [190, 0, -10]},
    "Rifle_M16":   {"GripHand": [-154.4, 0, -84], "SupportHand": [170, 0, -18]},
    "Carbine_AR":  {"GripHand": [-171, 0, -73], "SupportHand": [150, 0, -10]},
    "Rifle_Mosin": {"GripHand": [-185, 0, -40], "SupportHand": [170, 0, -20]},
    "Rifle_SKS":   {"GripHand": [-228, 0, -50], "SupportHand": [130, 0, -20]},
    "Rifle_Lever": {"GripHand": [-165, 0, -44], "SupportHand": [120, 0, -14]},
}
BODY_Z = 980.0     # body space origin is the pawn root at the feet; the belt numbers above are from the pelvis
SAMPLE = 1.0 / 60  # where channels with different curves are combined, sample at 60 per second
# "easeIn"/"easeOut" were written before the game had one-sided eases and stay smoothstep; "accel" (slow start, full
# speed at the next key) and "decel" (full speed away, slow stop) let a hand pass through a key without stopping
EASE = {None: "smooth", "ease": "smooth", "easeIn": "smooth", "easeOut": "smooth", "lin": "linear", "step": "step",
        "accel": "in", "decel": "out"}

def shape(interp, u):
    if interp == "lin": return u
    if interp == "step": return 0.0
    if interp in ("easeIn", "accel"): return u * u
    if interp in ("easeOut", "decel"): return 1 - (1 - u) * (1 - u)
    return u * u * (3 - 2 * u)

def resolve_cur(keys):
    """a null value after the first key means 'hold the previous value'; only a first key may stay null"""
    out = []
    for k in keys:
        if k[1] is None and out:
            k = [k[0], out[-1][1]] + k[2:]
        out.append(k)
    return out

def ch_eval(keys, t):
    if t <= keys[0][0]: return keys[0][1]
    for k in keys:
        if abs(k[0] - t) < 1e-9: return k[1]
    for i in range(len(keys) - 1):
        a, b = keys[i], keys[i + 1]
        if a[0] <= t <= b[0]:
            if b[0] == a[0]: return b[1]
            u = (t - a[0]) / (b[0] - a[0])
            return a[1] + (b[1] - a[1]) * shape(a[2] if len(a) > 2 else None, u)
    return keys[-1][1]

def ch_interp_at(keys, t):
    """the curve a channel is on just after time t: (interp, starts exactly at t, ends at next union time?)"""
    for i in range(len(keys) - 1):
        if keys[i][0] <= t < keys[i + 1][0]:
            return (keys[i][2] if len(keys[i]) > 2 else None), keys[i][0], keys[i + 1][0], keys[i][1] != keys[i + 1][1]
    return None, None, None, False

def combine(chans, names, to_value):
    """chans: {name: keys}; returns [{"t","v","ease"}] with v = to_value({name: value})"""
    chans = {n: resolve_cur(k) for n, k in chans.items() if n in names and k}
    if not chans: return None
    times = sorted({k[0] for ks in chans.values() for k in ks})
    out = []
    def val(t):
        vals = {}
        for n in names:
            if n not in chans: vals[n] = 0.0; continue
            v = ch_eval(chans[n], t)
            vals[n] = v
        if any(v is None for v in vals.values()):
            if all(vals[n] is None for n in chans): return None
            raise ValueError("a null key shares a moment with a numeric key: %s" % vals)
        return to_value(vals)
    for i, t in enumerate(times):
        if i == len(times) - 1:
            out.append({"t": round(t, 4), "v": val(t), "ease": "smooth"}); break
        tn = times[i + 1]
        moving = []
        for n, ks in chans.items():
            ip, a0, a1, changes = ch_interp_at(ks, t)
            if changes: moving.append((ip, a0, a1))
        ips = {EASE[m[0]] for m in moving}
        exact = all(m[0] in (None, "ease", "lin", "step", "accel", "decel") for m in moving) and len(ips) <= 1 and \
            all(m[0] == "lin" or (abs(m[1] - t) < 1e-9 and abs(m[2] - tn) < 1e-9) for m in moving)
        if exact:
            out.append({"t": round(t, 4), "v": val(t), "ease": ips.pop() if ips else "linear"})
        else:   # curves differ: sample this stretch
            n = max(2, int(math.ceil((tn - t) / SAMPLE)))
            for j in range(n):
                tj = t + (tn - t) * j / n
                out.append({"t": round(tj, 4), "v": val(tj), "ease": "linear"})
    # drop keys that repeat the value of both neighbours (holds)
    slim = []
    for i, k in enumerate(out):
        if 0 < i < len(out) - 1 and k["v"] == out[i - 1]["v"] == out[i + 1]["v"]: continue
        slim.append(k)
    return slim

def loc_value(v): return [round(v[c], 3) + 0.0 for c in ("tX", "tY", "tZ")]

def axis_angle(R):
    """rotation matrix -> {"axis", "deg"}"""
    c = max(-1.0, min(1.0, (R[0][0] + R[1][1] + R[2][2] - 1) / 2))
    ang = math.acos(c)
    if ang < 1e-9: return {"axis": [0, 0, 1], "deg": 0.0}
    ax = [R[2][1] - R[1][2], R[0][2] - R[2][0], R[1][0] - R[0][1]]
    l = math.sqrt(dot(ax, ax))
    if l < 1e-9:   # 180 degrees
        ax = norm([math.sqrt(max(0, (R[i][i] + 1) / 2)) for i in range(3)])
    else:
        ax = [x / l for x in ax]
    return {"axis": r3(ax), "deg": round(math.degrees(ang), 3)}

def rot_z(deg):
    c, s_ = math.cos(math.radians(deg)), math.sin(math.radians(deg)); return [[c, -s_, 0], [s_, c, 0], [0, 0, 1]]

def rot_value_for(used):
    def f(v):
        nz = [c for c in ("rotX", "rotY", "rotZ") if c in used]
        if len(nz) == 1:   # one axis: keep the sign so the curve passes cleanly through zero
            ax = {"rotX": [1, 0, 0], "rotY": [0, 1, 0], "rotZ": [0, 0, 1]}[nz[0]]
            return {"axis": ax, "deg": round(v[nz[0]], 3)}
        R = mat_mul(rot_z(v["rotZ"]), mat_mul(rot_y(v["rotY"]), rot_x(v["rotX"])))   # roll, then pitch, then yaw
        return axis_angle(R)
    return f

def export_channels(chans):
    out = {}
    loc = combine(chans, ("tX", "tY", "tZ"), loc_value)
    if loc: out["loc"] = loc
    used = [c for c in ("rotX", "rotY", "rotZ") if chans.get(c)]
    rot = combine(chans, ("rotX", "rotY", "rotZ"), rot_value_for(used)) if used else None
    if rot: out["rot"] = rot
    return out

def export_hand_key(k, gun):
    if k.get("hold"):
        o = {"t": k["t"], "hold": True}
    else:
        pos = k["pos"]
        if k.get("socket"): pos = add(SOCKETS[gun][k["socket"]], pos)
        if k["space"] == "body": pos = add(pos, [0, 0, BODY_Z])
        o = {"t": k["t"], "space": k["space"], "pos": r3(pos), "fingersDir": k["fwd"], "palmNormal": k["palm"]}
    o["ease"] = EASE[k.get("interp")]
    return o

def export_fingers(tracks):
    out = []
    for pose, keys in tracks.items():
        assert pose in FINGER_POSES, pose
        for k in keys:
            out.append({"t": k[0], "pose": pose, "weight": k[1], "ease": EASE[k[2] if len(k) > 2 else None]})
    return sorted(out, key=lambda k: (k["t"], k["pose"]))

def strip_attached(a):
    """while a hand carries a bone (attach .. detach) the bone follows the hand, so its own keys in between are dropped"""
    spans = {}
    open_ = {}
    for t, side, what in a.get("attach", []):
        if side in open_:   # picking something else up (or letting go) ends what that hand carried
            w, t0 = open_.pop(side); spans.setdefault(w, []).append((t0, t))
        if what is not None:
            open_[side] = (what, t)
            continue
    for side, (w, t0) in open_.items():
        spans.setdefault(w, []).append((t0, 1e9))
    for bone, sp in spans.items():
        chans = a.get("bones", {}).get(bone)
        if not chans: continue
        for ch in list(chans):
            keys = [k for k in chans[ch] if not any(t0 < k[0] < t1 for t0, t1 in sp)]
            # let go = seated: the bone's own track must read its rest value from the release on
            for t0, t1 in sp:
                if t1 < 1e8:
                    keys = [k for k in keys if k[0] < t1 - 1e-9] + [[round(t1, 4), 0.0, "step"]] + [k for k in keys if k[0] > t1 + 1e-9]
            chans[ch] = keys
            if not chans[ch]: del chans[ch]
        if not chans: del a["bones"][bone]

def export_action(a, gun):
    a = json.loads(json.dumps(a))
    strip_attached(a)
    o = {"duration": a["duration"]}
    if "holdAt" in a: o["holdAt"] = round(a["holdAt"], 4)
    if a.get("bones"):
        o["bones"] = {b: export_channels(ch) for b, ch in sorted(a["bones"].items())}
        o["bones"] = {b: v for b, v in o["bones"].items() if v}
    if a.get("gun"):
        # the whole-gun offset starts every action at zero, so a leading "current value" key is simply 0
        gch = {k: [[kk[0], 0.0 if kk[1] is None else kk[1]] + kk[2:] for kk in v] for k, v in a["gun"].items() if k != "pivot"}
        o["gun"] = dict({"pivot": a["gun"].get("pivot", "GripHand")}, **export_channels(gch))
    for side in ("L", "R"):
        if a.get("hand" + side): o["hand" + side] = [export_hand_key(k, gun) for k in a["hand" + side]]
        if a.get("fingers" + side): o["fingers" + side] = export_fingers(a["fingers" + side])
    if a.get("attach"):
        o["attach"] = []
        for t, side, w in a["attach"]:
            e = {"t": t, "hand": side, "bone": w}
            if w is not None:   # where this hand holds the part when the part sits at its rest (seated) pose
                k = hand_on_mag(0, GUNS[gun], 0)
                e["grip"] = {"pos": k["pos"], "fingersDir": k["fwd"], "palmNormal": k["palm"]}
            o["attach"].append(e)
    if a.get("events"): o["events"] = [{"t": t, "name": n} for t, n in a["events"]]
    return o

def export_state(st):
    out = {}
    for bone, chans in st.items():
        o = {}
        if any(c in chans for c in ("tX", "tY", "tZ")):
            o["loc"] = [round(chans.get(c, 0.0), 3) for c in ("tX", "tY", "tZ")]
        used = [c for c in ("rotX", "rotY", "rotZ") if c in chans]
        if used:
            o["rot"] = rot_value_for(used)({c: chans.get(c, 0.0) for c in ("rotX", "rotY", "rotZ")})
        out[bone] = o
    return out

def export_hold(h, gun):
    o = {}
    for side in ("L", "R"):
        k = h["hand" + side]
        f = norm(k["fwd"]); pn = norm(sub(k["palm"], mul(f, dot(k["palm"], f))))
        o["hand" + side] = {"space": "gun", "pos": r3(add(SOCKETS[gun][k["socket"]], k["pos"])),
                            "fingersDir": r3(f), "palmNormal": r3(pn)}
        o["fingers" + side] = [{"pose": p, "weight": w} for p, w in h["fingers" + side].items()]
    return o

def check_export(gun, data):
    errs = []
    for name, a in data["actions"].items():
        d = a["duration"]
        def ok(where, keys):
            ts = [k["t"] for k in keys]
            if ts != sorted(ts): errs.append("%s %s %s: keys out of order" % (gun, name, where))
            if ts and (ts[0] < -1e-9 or ts[-1] > d + 1e-6): errs.append("%s %s %s: key outside 0..%s" % (gun, name, where, d))
            for k in keys:
                if k.get("ease", "smooth") not in ("linear", "smooth", "step", "in", "out"): errs.append("%s %s %s: bad ease" % (gun, name, where))
        for b, tr in a.get("bones", {}).items():
            for c, keys in tr.items(): ok(b + "." + c, keys)
        for c in ("loc", "rot"):
            if c in a.get("gun", {}): ok("gun." + c, a["gun"][c])
        for side in ("L", "R"):
            ok("hand" + side, a.get("hand" + side, []))
            for k in a.get("hand" + side, []):
                if not k.get("hold"):
                    if abs(dot(k["fingersDir"], k["palmNormal"])) > 0.02: errs.append("%s %s hand%s t=%s: palm not square to fingers" % (gun, name, side, k["t"]))
            for k in a.get("fingers" + side, []):
                if not 0 <= k["weight"] <= 1: errs.append("%s %s fingers%s: weight out of 0..1" % (gun, name, side))
        if "holdAt" in a and not 0 < a["holdAt"] < d: errs.append("%s %s: holdAt outside the action" % (gun, name))
        for e in a.get("events", []):
            if e["t"] > d + 1e-6: errs.append("%s %s: event %s after the end" % (gun, name, e["name"]))
    return errs

def dump(o, ind=0):
    """JSON with one key, vector or small object per line, so diffs and reading stay easy"""
    pad = "  " * ind
    if isinstance(o, dict) and ("t" in o or "axis" in o or "pose" in o or (o and all(k in ("loc", "rot") for k in o) and not any(isinstance(v, list) and v and isinstance(v[0], dict) for v in o.values()))):
        return json.dumps(o, separators=(", ", ": "))
    if isinstance(o, list) and all(not isinstance(x, (dict, list)) for x in o):
        return json.dumps(o, separators=(", ", ": "))
    if isinstance(o, dict):
        if not o: return "{}"
        return "{\n" + ",\n".join(pad + "  " + json.dumps(k) + ": " + dump(v, ind + 1) for k, v in o.items()) + "\n" + pad + "}"
    if isinstance(o, list):
        if not o: return "[]"
        return "[\n" + ",\n".join(pad + "  " + dump(v, ind + 1) for v in o) + "\n" + pad + "]"
    return json.dumps(o)

# ---------------------------------------------------------------- versions of each move
# Every move except firing gets extra versions ("RackSlide_v2", "RackSlide_v3"); the game picks one at random each time
# (never the same twice in a row), so racks and reloads don't look identical. A version is the same move with:
#   - a different rhythm: the whole move a little quicker or slower, and its pace leaning to the start or the end
#   - the gun handled a little differently: how far it is tilted, turned and pulled in during the move
#   - hands that leave the gun (to the pouch, to look at the mag) arriving a little off the exact spot
# Everything that drives the gun's parts (slide, mag, hammer, events) moves with the same rhythm, so the mechanics stay in step.
VARIANTS = 5                                  # extra versions per move (v2, v3 fixed styles; v4-v6 drawn inside STYLE_BOUNDS)
NO_VARIANTS = ("Fire", "FireDA", "DryFire")   # recoil already varies shot to shot in code

# Each extra version is its own way of doing the move, not a small random change of it (the first try only moved the
# hands about 1 cm and the pace a few percent, and in play all three looked the same):
#   v2 brisk: about a fifth quicker, the gun turned further into the work and swung toward one side, the free hand
#      on a lower, wider path
#   v3 deliberate: about a fifth slower, the gun kept squarer and swung the other way, the free hand a little lower
#      and wider too
# Neither raises the gun or the free hand: the first try lifted v3 and its arms crossed the view and came within 4 cm
# of the eyes. A move can also bring its own _v2/_v3 with a different technique; it gets that version's pace and gun
# handling on top.
STYLES = {
    2: {"pace": 0.82, "rot": 1.25, "move": 1.0, "turn": 8.0, "lift": 0.0, "free": [0, 30, -30], "lean": 0.15},
    3: {"pace": 1.20, "rot": 0.8, "move": 1.0, "turn": -8.0, "lift": 0.0, "free": [10, 20, -15], "lean": -0.15},
}

# Versions 4 and up are drawn at random, once, inside these limits (the same every time the generator runs, so every
# version that ships has been through the frame-by-frame check: arm off the camera, hand out of the gun, wrists in range).
# The limits are the two fixed styles' own spread, which passed that check; nothing is varied at play time except speed.
STYLE_BOUNDS = {"pace": (0.85, 1.18), "rot": (0.85, 1.18), "turn": (-6.0, 6.0), "lean": (-0.15, 0.15),
                "free": ((0, 10), (15, 30), (-30, -10)), "sync": (-0.03, 0.03)}

def style_for(gun, name, n):
    if n in STYLES:
        return STYLES[n]
    r = random.Random(zlib.crc32(("%s/%s/%d" % (gun, name, n)).encode()))
    B = STYLE_BOUNDS; u = lambda k: r.uniform(*B[k])
    return {"pace": u("pace"), "rot": u("rot"), "move": 1.0, "turn": u("turn"), "lift": 0.0,
            "free": [round(r.uniform(*lim)) for lim in B["free"]], "lean": u("lean"), "sync": u("sync")}

def make_variant(a, gun, name, n):
    st = style_for(gun, name, n)
    v = json.loads(json.dumps(a))
    d = v["duration"]
    s, lean = st["pace"], st["lean"]
    def w(t): return round(s * (t + lean * d / math.pi * math.sin(math.pi * t / d)), 4)
    def wk(keys): return [[w(k[0])] + k[1:] for k in keys]
    v["duration"] = round(s * d, 4)
    if "holdAt" in v: v["holdAt"] = w(v["holdAt"])
    for b, chans in v.get("bones", {}).items():
        for c in chans: chans[c] = wk(chans[c])
    for side in ("L", "R"):
        for pose in v.get("fingers" + side, {}):
            v["fingers" + side][pose] = wk(v["fingers" + side][pose])
        for k in v.get("hand" + side, []):
            k["t"] = w(k["t"])
            if k.get("space") in ("camera", "body"): k["pos"] = r3(add(k["pos"], st["free"]))
    sync = st.get("sync", 0.0)
    if name in ("TapRack",):      # the support hand strikes the moving gun: keep the two in step
        sync = 0.0
    if sync:     # the support hand starts and finishes a touch before or after the gun hand
        dur = v["duration"]
        def sh(t): return t if t <= 1e-6 or t >= dur - 1e-6 else round(min(max(t + sync, 0.0), dur), 4)
        for k in v.get("handL", []):
            k["t"] = sh(k["t"])
        for pose in v.get("fingersL", {}):
            v["fingersL"][pose] = [[sh(k[0])] + k[1:] for k in v["fingersL"][pose]]
        hl = v.get("handL", [])
        for i in range(1, len(hl)):          # keep the keys in order
            hl[i]["t"] = max(hl[i]["t"], hl[i - 1]["t"] + 0.005)
        for pose in v.get("fingersL", {}):
            ks = v["fingersL"][pose]
            for i in range(1, len(ks)):
                ks[i][0] = max(ks[i][0], ks[i - 1][0] + 0.005)
    if n % 2 == 0 and not GUNS[gun].get("legacy") and name.startswith(("MagIn", "Reload")) and "PalmMag" in v.get("fingersL", {}):
        # every other version: the index finger along the front of the magazine as it goes in
        v["fingersL"]["PalmMagIndex"] = v["fingersL"].pop("PalmMag")
    v["attach"] = [[w(t), sd, x] for t, sd, x in v.get("attach", [])] or None
    v["events"] = [[w(t), e] for t, e in v.get("events", [])] or None
    for key in ("attach", "events"):
        if v[key] is None: del v[key]
    gch = v.get("gun", {})
    moving = [c for c in gch if c != "pivot" and any(k[1] for k in gch[c])]
    for c in moving:
        # the gun sits in the holster the same way every time: only the cant on the way up changes
        f = st["rot"] if c.startswith("rot") and not (gun.startswith("Pistol") and name in ("Draw", "Holster")) else st["move"]
        gch[c] = [[k[0], None if k[1] is None else round(k[1] * f, 3)] + k[2:] for k in gch[c]]
    for c in [c for c in gch if c != "pivot"]:
        gch[c] = wk(gch[c])
    if moving:
        # while the gun is being worked: a turn toward (or away from) the support hand and a little lower or higher
        ts = sorted({k[0] for c in moving for k in gch[c]})
        nz = sorted({k[0] for c in moving for k in gch[c] if k[1]})
        t0 = max([t for t in ts if t < nz[0]] or [0.0])
        t1 = min([t for t in ts if t > nz[-1]] or [v["duration"]])
        def env(amt): return [K(t0, 0), K(t0 + 0.3 * (t1 - t0), amt), K(t0 + 0.75 * (t1 - t0), amt * 0.8), K(t1, 0)]
        def add_env(c, amt):
            if c not in gch:
                gch[c] = env(amt)
                return
            keys = gch[c]
            times = sorted({k[0] for k in keys} | {k[0] for k in env(amt)})
            e = env(amt)
            first_cur = keys[0][1] is None      # starts from wherever the gun already is: keep that
            ev = resolve_cur([[keys[0][0], 0.0] + keys[0][2:]] + keys[1:]) if first_cur else resolve_cur(keys)
            out = []
            for t in times:
                val = round(ch_eval(ev, t) + ch_eval(e, t), 3)
                out.append([t, None if (first_cur and t <= keys[0][0] and abs(ch_eval(e, t)) < 1e-6) else val])
            gch[c] = out
        add_env("rotZ", st["turn"])
        if st["lift"]: add_env("tZ", st["lift"])
    return v

# ---------------------------------------------------------------- finger poses that share the hand
# The game averages every whole-hand finger pose that has weight. A pose a move doesn't key keeps its weight from the
# resting grip, so a move that only keyed its own pose (the AK rake) got half the resting grip mixed in: the thumb
# curled into the gun. Here the resting grip's poses give way to whatever the move keys, and a pose keyed only from
# part-way in starts from nothing instead of being on from the start.
FULL_POSES = ("Relaxed", "Grip", "SupportWrap", "PinchRack", "OverhandRack", "OverhandRake", "PalmMag", "PalmMagIndex")

def finger_w(keys, t):
    if t <= keys[0][0]: return keys[0][1]
    for k0, k1 in zip(keys, keys[1:]):
        if t < k1[0]:
            return k0[1] + (k1[1] - k0[1]) * (t - k0[0]) / max(k1[0] - k0[0], 1e-6)
    return keys[-1][1]

def fix_fingers(a, holdd):
    for side in ("L", "R"):
        tr = a.get("fingers" + side)
        if not tr: continue
        rest = {p: w for p, w in holdd["fingers" + side].items() if p in FULL_POSES}
        own = [p for p in tr if p in FULL_POSES and p not in rest]
        if not own: continue
        for p in own:
            ks, out = tr[p], []
            for i, k in enumerate(ks):
                prev = ks[i - 1] if i else None
                if k[1] > 0 and ((prev is None and k[0] > 1e-6) or (prev is not None and prev[1] == 0 and k[0] - prev[0] > 0.08)):
                    out.append(K(max(0.0, k[0] - 0.06), 0))   # comes on just before it's needed, not over the whole gap
                out.append(k)
            tr[p] = out
        for p, w0 in rest.items():
            times = sorted({k[0] for q in own + [p] if q in tr for k in tr[q]})
            new = []
            for t in times:
                w = finger_w(tr[p], t) if p in tr else w0
                new.append(K(t, max(0.0, min(w, 1.0 - sum(finger_w(tr[q], t) for q in own)))))
            tr[p] = new

# ---------------------------------------------------------------- weight and settle (every move, before its versions)
# Gun weight: when the support hand lets go, the firing hand alone carries the rifle, so the muzzle sinks a little and
# comes back up once the hand is back. A settle: when the gun comes back to the hold it carries on a hair past and
# eases back, instead of stopping dead.
WEIGHT = {"Rifle_FAL": (9.0, 1.6), "Rifle_AK": (6.0, 1.2), "Rifle_M16": (5.0, 1.0)}     # dip mm, muzzle down deg
SETTLE_T = (0.07, 0.22)                     # overshoot peak and rest, seconds after the gun gets back
SETTLE_MAX = {"rot": 1.2, "t": 3.0}          # largest overshoot: degrees, mm

def add_curve(gch, c, curve):
    """add a curve [[t, v], ...] onto gun channel c (keeping a first 'wherever it is' key)"""
    if c not in gch:
        gch[c] = [K(t, v) for t, v in curve]
        return
    keys = gch[c]
    first_cur = keys[0][1] is None
    ev = resolve_cur([[keys[0][0], 0.0] + keys[0][2:]] + keys[1:]) if first_cur else resolve_cur(keys)
    cv = [K(t, v) for t, v in curve]
    times = sorted({k[0] for k in keys} | {t for t, _ in curve})
    out = []
    for t in times:
        val = round(ch_eval(ev, t) + ch_eval(cv, t), 3)
        out.append([t, None if (first_cur and t <= keys[0][0] and abs(ch_eval(cv, t)) < 1e-6) else val])
    gch[c] = out

def naturalize(acts, g, gun):
    for name in list(acts):
        if name.split("_v")[0] in NO_VARIANTS or g.get("legacy"):
            continue
        a = acts[name] = json.loads(json.dumps(acts[name]))     # some moves share parts with others (TapRack, clears)
        gch = a.setdefault("gun", {})
        dur = a["duration"]
        # weight: muzzle sinks while the support hand is off the gun
        hl = a.get("handL", [])
        live = [k for k in hl if not k.get("hold")]
        if gun in WEIGHT and live:
            ta, tb = live[0]["t"], live[-1]["t"]
            back = [k["t"] for k in hl if k.get("hold") and k["t"] > tb]
            tr = back[0] if back else dur
            if tb - ta > 0.15 and tr > tb:
                dip, droop = WEIGHT[gun]
                t0 = max(0.0, ta - 0.04)
                add_curve(gch, "tZ", [[t0, 0], [ta + 0.12, -dip], [tb, -dip * 0.8], [tr, 0]])
                add_curve(gch, "rotY", [[t0, 0], [ta + 0.12, droop], [tb, droop * 0.8], [tr, 0]])
        # settle: a small overshoot after the gun comes back
        moved = False
        for c in [c for c in gch if c != "pivot"]:
            ks = resolve_cur([[gch[c][0][0], 0.0] + gch[c][0][2:]] + gch[c][1:]) if gch[c][0][1] is None else resolve_cur(gch[c])
            if abs(ks[-1][1]) > 1e-6 or len(ks) < 2:
                continue
            prev = next((k[1] for k in reversed(ks[:-1]) if abs(k[1]) > 1e-6), 0.0)
            if not prev:
                continue
            lim = SETTLE_MAX["rot" if c.startswith("rot") else "t"]
            over = max(-lim, min(lim, -0.1 * prev))
            if abs(over) < 0.05:
                continue
            end = ks[-1][0]
            gch[c] = gch[c] + [K(round(end + SETTLE_T[0], 4), round(over, 3)), K(round(end + SETTLE_T[1], 4), 0.0)]
            moved = True
        if moved:
            a["duration"] = round(max(dur, max(k[0] for c in gch if c != "pivot" for k in gch[c])), 4)
        if not gch:
            a.pop("gun", None)

# ---------------------------------------------------------------- rare human moments (about 1 in 30, picked in code)
# "<Move>_rareN" timelines: the game plays one now and then instead of the move's usual versions. None of them changes
# what the gun does: a missed mag only bumps the lip before going in, a slipped grab happens before the slide moves.
def shift_after(a, t0, D):
    """open a gap of D seconds at t0: everything after t0 moves later; gun, bone and finger channels hold their t0 value"""
    def chan(keys):
        ks = resolve_cur([[keys[0][0], 0.0] + keys[0][2:]] + keys[1:]) if keys[0][1] is None else resolve_cur(keys)
        v0 = ch_eval(ks, t0)
        before = [k for k in keys if k[0] <= t0 + 1e-6]
        after = [[round(k[0] + D, 4)] + k[1:] for k in keys if k[0] > t0 + 1e-6]
        if not after:
            return keys
        return before + [K(round(t0, 4), round(v0, 3)), K(round(t0 + D, 4), round(v0, 3))] + after
    g = a.get("gun", {})
    for c in [c for c in g if c != "pivot"]:
        g[c] = chan(g[c])
    for b in a.get("bones", {}).values():
        for c in b:
            b[c] = chan(b[c])
    for side in ("L", "R"):
        for pose, keys in a.get("fingers" + side, {}).items():
            a["fingers" + side][pose] = chan(keys)
        for k in a.get("hand" + side, []):
            if k["t"] > t0 + 1e-6:
                k["t"] = round(k["t"] + D, 4)
    for lst in ("events", "attach"):
        for e in a.get(lst, []):
            if e[0] > t0 + 1e-6:
                e[0] = round(e[0] + D, 4)
    if a.get("holdAt", 0) > t0:
        a["holdAt"] = round(a["holdAt"] + D, 4)
    a["duration"] = round(a["duration"] + D, 4)

def rare_mag_miss(a):
    """the mag's front catches the lip of the well, comes back a little and goes in on the second try"""
    a = json.loads(json.dumps(a))
    t_att = min(e[0] for e in a["events"] if e[1] == "MagAttach")
    hl = a["handL"]
    lb = max(i for i, k in enumerate(hl) if k["t"] < t_att and k.get("space") != "gun")
    ia = next(i for i, k in enumerate(hl) if i > lb and k.get("space") == "gun")
    ka, kb = hl[ia], hl[ia + 1]
    tb = round(ka["t"] + 0.6 * (kb["t"] - ka["t"]), 4)
    D = round(tb + 0.18 - ka["t"], 4)
    shift_after(a, ka["t"], D)
    bump = dict(ka, t=tb, pos=r3(add(lerp3(ka["pos"], kb["pos"], 0.5), [6, 0, 0])))
    back = dict(ka, t=round(tb + 0.12, 4))
    back2 = dict(ka, t=round(ka["t"] + D, 4))
    hl[ia + 1:ia + 1] = [bump, back, back2]
    a["events"].append([tb, "Sound:MagBump"]); a["events"].sort(key=lambda e: e[0])
    return a

def rare_slip_grab(a, sound):
    """the hand's first grab slips off the slide or handle before it moves; it takes hold again and racks"""
    a = json.loads(json.dumps(a))
    ts = min(e[0] for e in a["events"] if e[1] == sound)
    hl = a.get("handL", [])
    ig = max(i for i, k in enumerate(hl) if k["t"] <= ts and not k.get("hold"))
    if ig < 1:
        return None
    ka, kg = hl[ig - 1], hl[ig]
    if ka.get("hold"):
        return None
    tg = kg["t"]
    D = round(tg + 0.2 - ka["t"], 4)
    shift_after(a, ka["t"], D)
    grab = dict(kg, t=tg)
    slip = dict(kg, t=round(tg + 0.07, 4), pos=r3(add(kg["pos"], [-18, 0, 0])) if kg.get("space") == "gun" else kg["pos"])
    back = dict(ka, t=round(ka["t"] + D, 4))
    hl[ig - 1 + 1:ig - 1 + 1] = [grab, slip, back]
    return a

# ---------------------------------------------------------------- idle: fidgets and a relaxed hold
# Played by the game only while the player stands still without aiming or shooting. Small, gun-only moves (a wrist
# roll, re-seating the stock) plus the rifle's mag pat; the support hand's own regrip and the trigger finger shift are
# done in code on top of the hand-made hold. "Relax" lowers the gun and waits (holdAt) until the player does anything.
def add_idle(acts, g):
    if g.get("legacy"):
        return
    rifle = g["kind"] != "pistol"
    piv = g["grip_socket"]
    a = Action(1.3)
    a.gun("rotX", [K(0, 0), K(0.35, 5.0), K(0.75, 4.0), K(1.15, 0)], pivot=piv)
    a.gun("rotZ", [K(0, 0), K(0.35, -3.0), K(0.75, -2.5), K(1.15, 0)])
    a.gun("tZ", [K(0, 0), K(0.4, -6), K(1.1, 0)])
    acts["Fidget_Roll"] = a.out()
    if rifle:
        a = Action(0.9)
        a.gun("tX", [K(0, 0), K(0.2, 12), K(0.45, -6), K(0.8, 0)], pivot=piv)     # stock off the shoulder a touch, back in
        a.gun("tZ", [K(0, 0), K(0.25, 5), K(0.5, -2), K(0.8, 0)])
        a.gun("rotY", [K(0, 0), K(0.3, 1.5), K(0.8, 0)])
        acts["Fidget_Shoulder"] = a.out()
        if g.get("mag_base"):
            b = g["mag_base"]; fw = norm([1, 0, 0.1]); up = [0, 0, 1]
            a = Action(1.1)
            w1, w2 = way_to_mag(g, fw, up)
            a.hand("L", [hold(0), w1(0.12), w2(0.22), hand(0.32, "gun", add(b, [-15, 0, -40]), fw, up, interp="easeOut"),
                         hand(0.42, "gun", add(b, [-15, 0, -TAP_GAP - 8]), fw, up), hand(0.55, "gun", add(b, [-15, 0, -30]), fw, up),
                         w2(0.65), w1(0.75), hold(0.95)])
            a.fingers("L", "SupportWrap", [K(0, 1), K(0.15, 0), K(0.7, 0), K(0.95, 1)]).fingers("L", "Relaxed", [K(0.15, 0), K(0.3, 1), K(0.6, 1), K(0.8, 0)])
            a.ev(0.42, "Sound:MagTap")
            acts["Fidget_MagPat"] = a.out()
    a = Action(1.6)
    dz, dn = (-50, 12.0) if rifle else (-35, 9.0)
    a.gun("tZ", [K(0, 0), K(0.8, dz), K(0.9, dz), K(1.5, 0)], pivot=piv)
    a.gun("rotY", [K(0, 0), K(0.8, dn), K(0.9, dn), K(1.5, 0)])
    a.d["holdAt"] = 0.85
    acts["Relax"] = a.out()

def add_rare(acts, g):
    if g.get("legacy"):
        return
    rack = "RackSlide" if g["kind"] == "pistol" else "ChargeHandle"
    snd = "Sound:SlideBack" if g["kind"] == "pistol" else "Sound:ChargeBack"
    r = rare_slip_grab(acts[rack], snd) if rack in acts else None
    if r: acts[rack + "_rare1"] = r
    for name in ("MagIn", "ReloadTactical", "ReloadEmpty"):
        if name in acts:
            acts[name + "_rare1"] = rare_mag_miss(acts[name])

def add_variants(acts, gun):
    out = {}
    nvar = 2 if GUNS[gun].get("legacy") else VARIANTS
    for name, a in acts.items():
        if "_v" in name: continue   # a move's own other technique: styled below with its base move
        out[name] = a
        if "_rare" in name or name.startswith(("Fidget", "Relax")): continue
        if name in NO_VARIANTS: continue
        # the pistol press check sits right at the edge: even small changes swing the support arm past the eye, and
        # bringing the gun lower to make room hid the chamber the move is there to show, so it keeps its one version
        if name == "PressCheck" and gun.startswith("Pistol"): continue
        for n in range(2, 2 + nvar):
            key = "%s_v%d" % (name, n)
            out[key] = make_variant(acts.get(key, a), gun, name, n)
    return out

def main():
    os.makedirs(OUT, exist_ok=True)
    all_errs = []
    only = [x for x in os.environ.get("ANIM_ONLY", "").split(",") if x]
    for gun, g in GUNS.items():
        if only and gun not in only:
            continue
        acts, states, holdd = (pistol_actions if g["kind"] == "pistol" else bolt_actions if g.get("style") == "bolt"
                               else lever_actions if g.get("style") == "lever" else rifle_actions)(g)
        base = [n for n in acts if "_v" not in n]
        for a in acts.values(): fix_fingers(a, holdd)
        naturalize(acts, g, gun)
        add_rare(acts, g)
        add_idle(acts, g)
        acts = add_variants(acts, gun)
        all_errs += check(gun, {"actions": acts})
        data = {"gun": gun, "version": 1, "hold": export_hold(holdd, gun),
                "states": {k: export_state(v) for k, v in states.items()},
                "actions": {k: export_action(v, gun) for k, v in acts.items()}}
        all_errs += check_export(gun, data)
        with open(os.path.join(OUT, gun + ".json"), "w", newline="\n") as f:
            f.write(dump(data) + "\n")
        print("%-12s %2d moves (%d timelines with versions): %s" % (gun, len(base), len(acts), ", ".join(base)))
    if all_errs:
        print("\n".join(all_errs)); sys.exit(1)

if __name__ == "__main__":
    main()
