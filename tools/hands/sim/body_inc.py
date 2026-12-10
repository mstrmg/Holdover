# exec'd by run.py when BODY is set: add the body pieces onto the same armature
import os as _os
_dir = _os.environ.get("BODY_DIR", "/tmp/work/body/out")
_arm = bpy.data.objects["root"]
for _name, _pref in (("SKM_BodyUpper", "T_BodyUpper"), ("SKM_BodyLower", "T_BodyLower")):
    _before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=_os.path.join(_dir, _name + ".fbx"))
    _new = [o for o in bpy.data.objects if o not in _before]
    for _o in _new:
        if _o.type == 'MESH':
            _mw = _o.matrix_world.copy(); _o.parent = _arm; _o.matrix_world = _mw
            for _m in _o.modifiers:
                if _m.type == 'ARMATURE': _m.object = _arm
            SC.skin_material(_o, _dir, _pref)
    for _o in _new:
        if _o.type == 'ARMATURE': bpy.data.objects.remove(_o)
