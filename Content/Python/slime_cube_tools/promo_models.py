"""Promo-only models for the kinds whose in-game look is an effect, not a block (gravity, wind).

In the game a gravity or wind zone is a see-through box with moving particles, which does not read as an icon. For the
promo renders each gets a plain cube (SM_Box) with a static material whose pattern faces the camera, in the style of
the other blocks: a light frame, a groove, and the kind's mark on the faces.
  - gravity: purple, a bold arrow pointing down on the sides, a ring with a dot (a sink) on top
  - wind:    teal, three wavy gust lines on every face

Assets go to /SlimeCube/Promo (M_Promo_<Kind>, PF_Promo_<kind>); running build() again rebuilds them.
Render:  from slime_cube_tools import promo_models; promo_models.render(r"<folder>")  (writes PF_Kind_<kind>.png there)
"""
import unreal

from slime_cube_tools import scene_graph

FOLDER = "/SlimeCube/Promo"
BOX_FROM = "/SlimeCube/LevelKinds/PF_Kind_solid"     # a prefab with an SM_Box on its root (for the component class)

# Shared part: face UV (SM_Box: 100 cm, origin at the middle of its bottom), frame, groove. MARK computes `mark` (0..1).
CODE = r"""
float3 a = abs(N);
float2 uv; float face;
if (a.z >= a.x && a.z >= a.y) { uv = (P.xy + 50.0) / 100.0; face = N.z > 0 ? 1.0 : 2.0; }
else if (a.x >= a.y) { uv = float2((P.y * sign(N.x) + 50.0) / 100.0, P.z / 100.0); face = 0.0; }
else { uv = float2((-P.x * sign(N.y) + 50.0) / 100.0, P.z / 100.0); face = 0.0; }
float aa = 0.006;
float edge = min(min(uv.x, 1.0 - uv.x), min(uv.y, 1.0 - uv.y));
float rim = 1.0 - smoothstep(0.075 - aa, 0.075 + aa, edge);
float groove = (1.0 - smoothstep(0.012, 0.012 + aa, abs(edge - 0.095))) * (1.0 - rim);
float2 q = uv - 0.5;
float mark = 0.0;
%MARK%
if (face > 1.5) { mark = 0.0; groove = 0.0; }
float3 faceC = %FACE%; float3 rimC = %RIM%; float3 grooveC = %GROOVE%; float3 markC = %MARKC%;
float3 base = lerp(faceC, rimC, rim);
base = lerp(base, grooveC, groove);
base = lerp(base, markC, mark);
float3 glow = markC * mark * 0.35 + rimC * rim * 0.08;
return Mode > 0.5 ? glow : base;
"""

GRAVITY_MARK = r"""
if (face < 0.5) {
    // a bold arrow pointing down: a stem and a head (reads well on the slanted faces of the icon view)
    float stem = (1.0 - smoothstep(0.075, 0.075 + aa, abs(q.x))) * smoothstep(0.40 - aa, 0.40 + aa, uv.y) * (1.0 - smoothstep(0.80 - aa, 0.80 + aa, uv.y));
    float head = smoothstep(-aa, aa, uv.y - (0.18 + abs(q.x) * 1.1)) * (1.0 - smoothstep(0.47 - aa, 0.47 + aa, uv.y));
    mark = max(stem, head);
} else {
    float r = length(q);
    mark = max(1.0 - smoothstep(0.035, 0.035 + aa, abs(r - 0.25)), 1.0 - smoothstep(0.085, 0.085 + aa, r));
}
"""

WIND_MARK = r"""
float x0[3] = {0.20, 0.30, 0.20};
float x1[3] = {0.70, 0.80, 0.60};
for (int i = 0; i < 3; i++) {
    float yc = 0.32 + 0.18 * i;
    float y = yc + 0.035 * sin(uv.x * 6.2831853 * 1.6 + i * 1.3);
    float d = abs(uv.y - y);
    float t = 0.032;
    float ends = smoothstep(x0[i] - aa, x0[i] + aa, uv.x) * (1.0 - smoothstep(x1[i] - aa, x1[i] + aa, uv.x));
    mark = max(mark, (1.0 - smoothstep(t, t + aa, d)) * ends);
    float2 c0 = float2(x0[i], yc + 0.035 * sin(x0[i] * 6.2831853 * 1.6 + i * 1.3));
    float2 c1 = float2(x1[i], yc + 0.035 * sin(x1[i] * 6.2831853 * 1.6 + i * 1.3));
    mark = max(mark, 1.0 - smoothstep(t, t + aa, min(length(uv - c0), length(uv - c1))));
}
"""


def _lin(hexrgb):
    r, g, b = (int(hexrgb[i:i + 2], 16) / 255.0 for i in (0, 2, 4))
    return "float3(%.4f, %.4f, %.4f)" % tuple(c ** 2.2 for c in (r, g, b))


KINDS = {
    "gravity": dict(mark=GRAVITY_MARK, face="6a3fd0", rim="b48cff", groove="2e1a6e", markc="f2e9ff"),
    "wind": dict(mark=WIND_MARK, face="1fa6c2", rim="8ff0ff", groove="0b4f63", markc="f2feff"),
}


def _material(kind):
    k = KINDS[kind]
    name = "M_Promo_%s" % kind.capitalize()
    path = "%s/%s" % (FOLDER, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    mel = unreal.MaterialEditingLibrary
    code = CODE.replace("%MARK%", k["mark"]).replace("%FACE%", _lin(k["face"])).replace("%RIM%", _lin(k["rim"])) \
        .replace("%GROOVE%", _lin(k["groove"])).replace("%MARKC%", _lin(k["markc"]))
    wp = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1100, 0)
    lp = mel.create_material_expression(mat, unreal.MaterialExpressionTransformPosition, -850, 0)
    lp.set_editor_property("transform_source_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
    lp.set_editor_property("transform_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    mel.connect_material_expressions(wp, "", lp, "")
    nw = mel.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -1100, 200)
    nl = mel.create_material_expression(mat, unreal.MaterialExpressionTransform, -850, 200)
    nl.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD)
    nl.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    mel.connect_material_expressions(nw, "", nl, "")
    for mode, y, prop in ((0.0, 0, unreal.MaterialProperty.MP_BASE_COLOR), (1.0, 300, unreal.MaterialProperty.MP_EMISSIVE_COLOR)):
        m = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -600, y + 200)
        m.set_editor_property("r", mode)
        c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -400, y)
        c.set_editor_property("code", code)
        c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
        ins = []
        for n in ("P", "N", "Mode"):
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", n)
            ins.append(ci)
        c.set_editor_property("inputs", ins)
        mel.connect_material_expressions(lp, "", c, "P")
        mel.connect_material_expressions(nl, "", c, "N")
        mel.connect_material_expressions(m, "", c, "Mode")
        mel.connect_material_property(c, "", prop)
    rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -200, 600)
    rough.set_editor_property("r", 0.45)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


def _box_class():
    for c in scene_graph.components_of(scene_graph.root_of(unreal.load_asset(BOX_FROM))):
        if c.get_class().get_name().endswith("SM_Box"):
            return c.get_class()
    raise RuntimeError("no SM_Box on %s" % BOX_FROM)


def _prefab(kind, mat):
    name = "PF_Promo_%s" % kind
    path = "%s/%s" % (FOLDER, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    sg = scene_graph.subsystem()
    prefab = sg.create_prefab(FOLDER, name, None).get_editor_property("prefab")
    box = sg.add_component(scene_graph.root_of(prefab), _box_class()).get_editor_property("component")
    scene_graph.set_values(box, {"boxMat": {"refPath": mat.get_path_name()}, "collidable": False})
    sg.apply_prefab_edits(prefab)
    unreal.EditorAssetLibrary.save_loaded_asset(prefab, False)
    return path


def build():
    return [_prefab(k, _material(k)) for k in KINDS]


def render(folder, contrast=1.3, saturation=1.15):
    """Queues the promo renders (PNG named PF_Promo_<kind>.png; copy over PF_Kind_<kind>.png when done)."""
    from slime_cube_tools import thumbnail_queue
    return thumbnail_queue.enqueue_promo(["%s/PF_Promo_%s" % (FOLDER, k) for k in KINDS], folder, contrast=contrast, saturation=saturation)
