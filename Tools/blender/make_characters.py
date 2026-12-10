# Zumiez - realistic character builder (Blender 5.3 + MPFB2 + MakeHuman CC0 system assets)
#
#   blender -b --factory-startup -P Tools/blender/make_characters.py -- <out_dir> [name ...]
#
# For each character:
#   1. MPFB2 builds the MakeHuman base human from a phenotype (gender / age / muscle / weight / height / race)
#      plus detail targets (face, nose, jaw, ...), with skin, eyes, brows, lashes, teeth, hair, clothes and shoes.
#   2. The game_engine rig (Unreal mannequin bone names, 53 bones) is exported with 4 skin weights per vertex;
#      the game animates it (idle / walk / run). Rest pose = MakeHuman A-pose.
#   3. Body: helper geometry removed, Catmull-Clark subdivision level 2, then a sculpt pass that moves every
#      vertex (muscle definition along the skin, fine skin surface noise) - well over 100,000 vertices per model.
#      Clothes get subdivision level 1 and a cloth-wrinkle pass.
#   4. Writes <name>.zmesh (full detail) + <name>_lod1.zmesh (no subdivision, older phones), textures/, a rigged
#      <name>.glb (Blender / Unreal import), a preview render <name>.jpg and <name>.json with vertex / triangle counts.
import bpy, bmesh, sys, os, json, math, struct, importlib, random
from mathutils import Vector, noise

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = os.path.abspath(argv[0] if argv else "out")
ONLY = set(argv[1:])
os.makedirs(OUT, exist_ok=True)

import addon_utils
addon_utils.enable("bl_ext.user_default.mpfb", default_set=True, handle_error=lambda e: print("MPFB ERR", e))
M = "bl_ext.user_default.mpfb.services."
HumanService = importlib.import_module(M + "humanservice").HumanService
ObjectService = importlib.import_module(M + "objectservice").ObjectService

CHARACTERS = [
    dict(name="Marcus", seed=11, gender=1.0, age=0.72, muscle=0.68, weight=0.58, height=0.62, proportions=0.7,
         race=dict(caucasian=0.9, african=0.05, asian=0.05), skin="middleage_caucasian_male/middleage_caucasian_male.mhmat",
         hair="short02/short02.mhclo", eyebrows="eyebrow001/eyebrow001.mhclo", eyelashes="eyelashes02/eyelashes02.mhclo",
         clothes=["male_worksuit01/male_worksuit01.mhclo", "shoes06/shoes06.mhclo"],
         targets={"head/head-square": 0.35, "chin/chin-jaw-drop-incr": 0.2, "nose/nose-width1-incr": 0.25, "eyebrows/eyebrows-trans-down": 0.3}),
    dict(name="Aiko", seed=22, gender=0.0, age=0.48, muscle=0.5, weight=0.45, height=0.42, proportions=0.75, cupsize=0.55,
         race=dict(caucasian=0.1, african=0.0, asian=0.9), skin="young_asian_female/young_asian_female.mhmat",
         hair="bob02/bob02.mhclo", eyebrows="eyebrow010/eyebrow010.mhclo", eyelashes="eyelashes03/eyelashes03.mhclo",
         clothes=["female_casualsuit01/female_casualsuit01.mhclo", "shoes02/shoes02.mhclo"],
         targets={"cheek/l-cheek-bones-incr": 0.3, "cheek/r-cheek-bones-incr": 0.3, "nose/nose-scale-horiz-decr": 0.2}),
    dict(name="Dante", seed=33, gender=1.0, age=0.5, muscle=0.8, weight=0.52, height=0.7, proportions=0.8,
         race=dict(caucasian=0.05, african=0.9, asian=0.05), skin="young_african_male/young_african_male.mhmat",
         hair="short04/short04.mhclo", eyebrows="eyebrow006/eyebrow006.mhclo", eyelashes="eyelashes01/eyelashes01.mhclo",
         clothes=["male_casualsuit03/male_casualsuit03.mhclo", "shoes01/shoes01.mhclo"],
         targets={"chin/chin-width-incr": 0.3, "mouth/mouth-scale-horiz-incr": 0.15}),
    dict(name="Elena", seed=44, gender=0.0, age=0.55, muscle=0.62, weight=0.48, height=0.55, proportions=0.8, cupsize=0.5,
         race=dict(caucasian=0.85, african=0.05, asian=0.1), skin="young_caucasian_female/young_caucasian_female.mhmat",
         hair="ponytail01/ponytail01.mhclo", eyebrows="eyebrow011/eyebrow011.mhclo", eyelashes="eyelashes04/eyelashes04.mhclo",
         clothes=["female_sportsuit01/female_sportsuit01.mhclo", "shoes03/shoes03.mhclo"],
         targets={"nose/nose-point-width-decr": 0.25, "eyes/r-eye-height2-incr": 0.15, "eyes/l-eye-height2-incr": 0.15}),
]


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    addon_utils.enable("bl_ext.user_default.mpfb", default_set=True)


def build(c):
    phen = {"gender": c["gender"], "age": c["age"], "muscle": c["muscle"], "weight": c["weight"],
            "proportions": c["proportions"], "height": c["height"], "cupsize": c.get("cupsize", 0.5),
            "firmness": c.get("firmness", 0.55), "race": c["race"]}
    info = {"name": c["name"], "phenotype": phen, "rig": "game_engine",
            "eyes": "high-poly/high-poly.mhclo", "eyebrows": c["eyebrows"], "eyelashes": c["eyelashes"],
            "teeth": "teeth_base/teeth_base.mhclo", "tongue": "tongue01/tongue01.mhclo", "hair": c["hair"],
            "clothes": c["clothes"], "skin_mhmat": c["skin"], "skin_material_type": "MAKESKIN",
            "eyes_material_type": "MAKESKIN", "clothes_material_type": "MAKESKIN",
            "targets": [{"target": k.split("/")[-1], "value": v} for k, v in c["targets"].items()]}
    s = HumanService.get_default_deserialization_settings()
    s["subdiv_levels"] = 0
    s["scale"] = 0.1
    s["override_rig"] = "game_engine"
    body = HumanService.deserialize_from_dict(info, s)
    return body


def find_rig(body):
    for o in bpy.data.objects:
        if o.type == "ARMATURE":
            return o
    return None


import numpy as np
C_YUP = np.array([[1, 0, 0], [0, 0, 1], [0, -1, 0]], dtype=np.float64)   # Blender Z-up -> game Y-up (x, z, -y)


def log(*a):
    print(*a, flush=True)


def mesh_children(body):
    return [body] + [o for o in bpy.data.objects if o.type == "MESH" and o is not body]


def kind_of(o, body):
    if o is body:
        return "skin"
    t = (ObjectService.get_object_type(o) or "").lower()
    if t in ("eyes", "eyebrows", "eyelashes", "teeth", "tongue", "hair"):
        return "hair" if t in ("hair", "eyebrows", "eyelashes") else "part"
    return "cloth"


def vnoise(p, seed):
    """Smooth value-ish noise from summed sines (vectorised, deterministic)."""
    rng = np.random.default_rng(seed)
    out = np.zeros(len(p))
    for _ in range(4):
        d = rng.normal(size=3); d /= np.linalg.norm(d)
        out += np.sin(p @ d + rng.uniform(0, 6.283))
    return out / 4.0


def sculpt(co, nrm, kind, seed):
    """Moves EVERY vertex along its normal: muscle / fat definition and fine skin detail (skin), or folds (cloth)."""
    if kind == "skin":
        d = 0.0011 * vnoise(co * 9.0, seed) + 0.00035 * vnoise(co * 57.0, seed + 1) + 0.00012 * vnoise(co * 230.0, seed + 2)
    else:
        sc = np.array([6.0, 6.0, 2.4])
        d = 0.0022 * vnoise(co * sc, seed + 3) + 0.0006 * vnoise(co * 41.0, seed + 4)
    return co + nrm * d[:, None]


def baked_mesh(o, levels):
    """Rest pose (armature off), masks + shape keys applied, subdivided."""
    arm = [m for m in o.modifiers if m.type == "ARMATURE"]
    for m in arm:
        m.show_viewport = False
    sub = None
    if levels:
        sub = o.modifiers.new("ZSubdiv", "SUBSURF"); sub.levels = levels; sub.render_levels = levels; sub.quality = 3
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(o.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
    me.transform(o.matrix_world)
    if sub:
        o.modifiers.remove(sub)
    for m in arm:
        m.show_viewport = True
    return me


def refine_head(me, o):
    """Extra subdivision of the head + face region (pores, lips, eyelids and ears get 4x the vertices)."""
    import bmesh
    names = {"head", "neck_01"}
    gidx = {g.index for g in o.vertex_groups if g.name in names}
    if not gidx:
        return 0
    bm = bmesh.new(); bm.from_mesh(me)
    dl = bm.verts.layers.deform.active
    if dl is None:
        bm.free(); return 0
    cand = []
    for v in bm.verts:
        w = sum(wt for gi, wt in v[dl].items() if gi in gidx)
        if w >= 0.5:
            cand.append(v)
    if not cand:
        bm.free(); return 0
    # front of the face only (Blender: -Y is the front), from the ears forward
    ys = sorted(v.co.y for v in cand)
    ycut = ys[int(len(ys) * 0.42)]
    sel = {v for v in cand if v.co.y <= ycut}
    faces = [f for f in bm.faces if all(v in sel for v in f.verts)]
    edges = list({e for f in faces for e in f.edges})
    before = len(bm.verts)
    bmesh.ops.subdivide_edges(bm, edges=edges, cuts=1, use_grid_fill=True, smooth=1.0)
    added = len(bm.verts) - before
    bm.to_mesh(me); bm.free(); me.update()
    return added


def export_parts(o, me, kind, seed, bone_index, sculpt_on):
    nv = len(me.vertices)
    co = np.empty(nv * 3); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3)
    vn = np.empty(nv * 3); me.vertices.foreach_get("normal", vn); vn = vn.reshape(-1, 3)
    edits = 0
    if sculpt_on and kind in ("skin", "cloth"):
        co = sculpt(co, vn, kind, seed); edits = nv
        me.vertices.foreach_set("co", co.ravel()); me.update()
    me.calc_loop_triangles()
    nt = len(me.loop_triangles)
    tl = np.empty(nt * 3, dtype=np.int64); me.loop_triangles.foreach_get("loops", tl)
    tm = np.empty(nt, dtype=np.int64); me.loop_triangles.foreach_get("material_index", tm)
    lv = np.empty(len(me.loops), dtype=np.int64); me.loops.foreach_get("vertex_index", lv)
    cn = np.empty(len(me.loops) * 3); me.corner_normals.foreach_get("vector", cn); cn = cn.reshape(-1, 3)
    uv = np.zeros((len(me.loops), 2))
    if me.uv_layers.active:
        u = np.empty(len(me.loops) * 2); me.uv_layers.active.data.foreach_get("uv", u); uv = u.reshape(-1, 2)
    # skin weights: top 4 groups per vertex
    bi = np.zeros((nv, 4), dtype=np.uint8); bw = np.zeros((nv, 4), dtype=np.float64)
    gmap = {g.index: bone_index.get(g.name, -1) for g in o.vertex_groups}
    for v in me.vertices:
        gs = [(g.weight, gmap.get(g.group, -1)) for g in v.groups]
        gs = sorted([g for g in gs if g[1] >= 0 and g[0] > 0.001], reverse=True)[:4]
        for k, (w, b) in enumerate(gs):
            bi[v.index, k] = b; bw[v.index, k] = w
    s = bw.sum(1); s[s == 0] = 1; bw = bw / s[:, None]
    if bone_index:
        noweights = bw.sum(1) < 0.5
        bi[noweights, 0] = bone_index.get("head", 0) if kind == "part" else bone_index.get("pelvis", 0); bw[noweights, 0] = 1.0
    parts = []
    for mi in np.unique(tm):
        loops = tl.reshape(-1, 3)[tm == mi].ravel()
        vi = lv[loops]
        key = np.column_stack([vi, np.round(cn[loops] * 200).astype(np.int64), np.round(uv[loops] * 20000).astype(np.int64)])
        uniq, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
        L = loops[first]; V = lv[L]
        P = co[V] @ C_YUP.T
        N = cn[L] @ C_YUP.T
        rec = np.zeros(len(L), dtype=[("p", "<f4", 3), ("n", "i1", 4), ("uv", "<f4", 2), ("bi", "u1", 4), ("bw", "u1", 4)])
        rec["p"] = P
        rec["n"][:, :3] = np.clip(np.round(N * 127), -127, 127)
        rec["uv"][:, 0] = uv[L, 0]; rec["uv"][:, 1] = 1.0 - uv[L, 1]
        rec["bi"] = bi[V]
        w = np.round(bw[V] * 255).astype(np.int64); w[:, 0] += 255 - w.sum(1)
        rec["bw"] = np.clip(w, 0, 255)
        mat = me.materials[mi] if mi < len(me.materials) else (o.data.materials[mi] if mi < len(o.data.materials) else None)
        dif, nrm = tex_of(mat)
        name = mat.name if mat else o.name
        fl = 2 if kind == "skin" else 0
        low = (name + o.name).lower()
        if kind == "hair":
            fl |= 1 | 4
        if (ObjectService.get_object_type(o) or "").lower() == "eyes":
            fl |= 8
        parts.append(dict(name=name, obj=o.name, kind=kind, tex=dif or "", nrm=nrm or "", flags=fl,
                          v=rec.tobytes(), i=inv.astype("<u4").ravel().tobytes(), verts=len(L), tris=len(inv.ravel()) // 3))
    return parts, edits


def tex_of(mat):
    """Diffuse and normal image paths from a MakeSkin node tree."""
    dif = nrm = None
    if not mat or not mat.node_tree:
        return dif, nrm
    for nd in mat.node_tree.nodes:
        if nd.type == "TEX_IMAGE" and nd.image:
            p = bpy.path.abspath(nd.image.filepath)
            low = (nd.name + nd.label + os.path.basename(p)).lower()
            if "normal" in low or "nrm" in low:
                nrm = nrm or p
            elif not any(k in low for k in ("bump", "rough", "spec", "displ", "_ao", "metal")):
                if dif is None or "diffuse" in low or "color" in low:
                    dif = p if (dif is None or "diffuse" in low) else dif
    return dif, nrm


def skeleton(rig):
    bones = list(rig.data.bones)
    idx = {b.name: i for i, b in enumerate(bones)}
    out = []
    W = np.array(rig.matrix_world)
    C4 = np.eye(4); C4[:3, :3] = C_YUP
    for b in bones:
        m = C4 @ W @ np.array(b.matrix_local) @ np.linalg.inv(C4)
        out.append((b.name, idx[b.parent.name] if b.parent else -1, m, b.length * rig.matrix_world.to_scale()[0]))
    return out, idx


def write_zmesh(path, bones, parts):
    """ZMSH v2 (little endian):
       'ZMSH' u32 version=2
       u32 boneCount; per bone: str name, i32 parent, f32 length, f32[16] rest matrix (model space, Y-up, column-major)
       u32 partCount; per part: str name, str diffuse, str normal, u32 flags (1 alpha test, 2 skin, 4 two-sided, 8 eye),
                      u32 vertexCount, u32 indexCount, vertices (32 bytes: f32 pos[3], i8 normal[4], f32 uv[2], u8 bone[4], u8 weight[4]),
                      u32 indices[]
       str = u32 length + bytes."""
    def ws(f, s):
        b = s.encode(); f.write(struct.pack("<I", len(b))); f.write(b)
    with open(path, "wb") as f:
        f.write(b"ZMSH"); f.write(struct.pack("<I", 2))
        f.write(struct.pack("<I", len(bones)))
        for name, parent, m, ln in bones:
            ws(f, name); f.write(struct.pack("<if", parent, ln)); f.write(np.asarray(m, dtype="<f4").T.ravel().tobytes())
        f.write(struct.pack("<I", len(parts)))
        for p in parts:
            ws(f, p["name"]); ws(f, p["gtex"]); ws(f, p["gnrm"])
            f.write(struct.pack("<III", p["flags"], p["verts"], len(p["i"]) // 4)); f.write(p["v"]); f.write(p["i"])


def convert_texture(src, outdir, alpha, maxsize):
    """Copies a texture for the game: PNG (alpha) or JPG, at most maxsize pixels."""
    if not src or not os.path.exists(src):
        return ""
    base = os.path.splitext(os.path.basename(src))[0]
    ext = ".png" if alpha else ".jpg"
    dst = os.path.join(outdir, base + ext)
    if not os.path.exists(dst):
        img = bpy.data.images.load(src, check_existing=True)
        w, h = img.size
        if max(w, h) > maxsize:
            k = maxsize / max(w, h); img.scale(max(1, int(w * k)), max(1, int(h * k)))
        sc = bpy.context.scene
        sc.render.image_settings.file_format = "PNG" if alpha else "JPEG"
        sc.render.image_settings.color_mode = "RGBA" if alpha else "RGB"
        if not alpha:
            sc.render.image_settings.quality = 88
        img.save_render(dst, scene=sc)
    return os.path.basename(dst)


def preview(meshes, path):
    scn = bpy.context.scene
    for o in list(bpy.data.objects):
        o.hide_render = True
    objs = []
    for me in meshes:
        ob = bpy.data.objects.new("pv", me); scn.collection.objects.link(ob); objs.append(ob)
    scn.render.engine = "CYCLES"; scn.cycles.samples = 40; scn.cycles.device = "CPU"
    scn.render.resolution_x = 600; scn.render.resolution_y = 900
    w = bpy.data.worlds.new("w"); scn.world = w; w.use_nodes = True
    bg = w.node_tree.nodes["Background"]; bg.inputs[0].default_value = (0.05, 0.05, 0.06, 1); bg.inputs[1].default_value = 0.7
    top = max((o.matrix_world @ Vector(b))[2] for o in objs for b in o.bound_box)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); scn.collection.objects.link(cam)
    cam.data.lens = 60; cam.location = (0.0, -5.8, top * 0.52); cam.rotation_euler = (math.radians(90), 0, 0); scn.camera = cam
    for loc, e in (((2.5, -3, 3), 900), ((-3, -2, 2), 350), ((0, 3, 3), 600)):
        l = bpy.data.objects.new("l", bpy.data.lights.new("l", "AREA")); l.data.energy = e; l.data.size = 2.5
        l.location = loc; scn.collection.objects.link(l)
        d = Vector((0, 0, top * 0.55)) - Vector(loc); l.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    scn.render.filepath = path
    bpy.ops.render.render(write_still=True)


def run(c):
    clear_scene()
    body = build(c)
    rig = next((o for o in bpy.data.objects if o.type == "ARMATURE"), None)
    bones, bidx = skeleton(rig) if rig else ([], {})
    srcs = mesh_children(body)
    texdir = os.path.join(OUT, "textures"); os.makedirs(texdir, exist_ok=True)
    summary = dict(name=c["name"], bones=len(bones))
    preview_meshes = []
    for lod, (lv_skin, lv_cloth, lv_hair, do_sculpt, suffix) in enumerate(((2, 2, 1, True, ""), (2, 1, 1, True, "_high"), (0, 0, 0, False, "_lod1"))):
        parts, edits = [], 0
        for o in srcs:
            k = kind_of(o, body)
            thin = o.name.lower().find("brow") >= 0 or o.name.lower().find("lash") >= 0
            lv = lv_skin if k == "skin" else (lv_cloth if k == "cloth" else (lv_hair if k == "hair" and not thin else 0))
            me = baked_mesh(o, lv)
            if k == "skin" and suffix == "":
                log("head refine +", refine_head(me, o))
            ps, e = export_parts(o, me, k, c["seed"], bidx, do_sculpt)
            edits += e; parts += ps
            if lod == 0:
                preview_meshes.append(me)
            elif lod == 1:
                bpy.data.meshes.remove(me)
            elif lod == 2:
                bpy.data.meshes.remove(me)
        for p in parts:
            alpha = bool(p["flags"] & 1)
            p["gtex"] = convert_texture(p["tex"], texdir, alpha, 2048 if p["kind"] == "skin" else 1024)
            p["gnrm"] = convert_texture(p["nrm"], texdir, False, 1024)
        write_zmesh(os.path.join(OUT, c["name"] + suffix + ".zmesh"), bones, parts)
        summary["lod%d" % lod] = dict(vertices=sum(p["verts"] for p in parts), triangles=sum(len(p["i"]) // 12 for p in parts),
                                      sculpted_vertex_edits=edits,
                                      parts=[dict(name=p["name"], object=p["obj"], kind=p["kind"], vertices=p["verts"], triangles=len(p["i"]) // 12,
                                                  texture=p["gtex"], normal=p["gnrm"], flags=p["flags"]) for p in parts])
        log("CHAR", c["name"], "lod", lod, "verts", summary["lod%d" % lod]["vertices"], "tris", summary["lod%d" % lod]["triangles"], "edits", edits)
    json.dump(summary, open(os.path.join(OUT, c["name"] + ".json"), "w"), indent=1)
    # rigged GLB for Blender / Unreal (subdivision level 1 on body applied at export)
    bpy.ops.object.select_all(action="DESELECT")
    for o in srcs:
        o.select_set(True)
    if rig:
        rig.select_set(True)
    try:
        bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, c["name"] + ".glb"), use_selection=True, export_apply=True,
                                  export_yup=True, export_image_format="JPEG", export_jpeg_quality=85)
        log("GLB ok")
    except Exception as ex:
        log("GLB export failed", ex)
    if os.environ.get("ZPREVIEW", "1") == "1":
        preview(preview_meshes, os.path.join(OUT, c["name"] + ".png"))


for c in CHARACTERS:
    if ONLY and c["name"] not in ONLY:
        continue
    run(c)
print("DONE")
