"""Art direction for the UE6 edition: "sky and space", colors a little more saturated than life, gentle shadows.

The UEFN edition could not touch the sky, the lighting or the world around the courses (Fortnite owns them). In UE6 the
level is ours, so this builds them:
  - altitude: the atmosphere's ground is put far below (ALTITUDE_KM), so the courses float high in the sky: deep indigo
    overhead, a bright saturated blue at the horizon, the curve of the planet far away
  - a sea of clouds: a volumetric cloud layer well under the courses
  - stars: a huge sky sphere with an unlit, additive star field that only shows where the sky is dark (overhead)
  - light: a clean white high-altitude sun with soft, lighter shadows; a sky light that follows the sky
  - grading: one unbound post process volume (saturation a bit up, soft bloom, a light vignette, exposure kept in a band)
Everything it places is tagged "SC_Art" and lives in the folder "Art" of the World Outliner, so running it again
replaces it. Materials go to /SlimeCube/Art.

Run from the editor:  from slime_cube_tools import art_direction; art_direction.apply()
"""
import unreal

ART = "/SlimeCube/Art"
TAG = "SC_Art"
FOLDER = "Art"

ALTITUDE_KM = 9.0            # how high the courses are above the atmosphere's ground (22 km made the sky nearly black)
CLOUD_BOTTOM_KM = 1.5        # the sea of clouds (above that ground), its top 4.5 km below the courses
CLOUD_HEIGHT_KM = 3.0
SKY_SPHERE_CM = 9.0e6        # radius of the star sphere (inside the far clip, outside everything else)
STAR_BRIGHTNESS = 6.0

# assets of the earlier "toy world" pass that this one no longer uses
OLD_ASSETS = ["M_ToyPlastic", "M_PlayMat"] + ["MI_Toy_%s" % n for n in
                                             ("Red", "Orange", "Yellow", "Green", "Teal", "Blue", "Purple", "Pink")]

STAR_CODE = r"""
float3 d = normalize(-V);
float2 uv = float2(atan2(d.y, d.x) / 6.2831853 + 0.5, acos(clamp(d.z, -1.0, 1.0)) / 3.1415927);
float3 col = 0;
// two layers of cells: many small dim stars and a few bright ones
for (int layer = 0; layer < 2; layer++)
{
    float2 grid = layer == 0 ? float2(2200.0, 1100.0) : float2(700.0, 350.0);
    float keep  = layer == 0 ? 0.975 : 0.992;
    float2 g = uv * grid;
    float2 c = floor(g);
    float2 f = frac(g) - 0.5;
    float h  = frac(sin(dot(c, float2(12.9898, 78.233))) * 43758.5453);
    float h2 = frac(sin(dot(c, float2(39.3468, 11.1350))) * 24634.6345);
    float h3 = frac(sin(dot(c, float2(73.1560, 52.2350))) * 13871.2391);
    float2 o = float2(h2, h3) - 0.5;
    float s = step(keep, h) * saturate(1.0 - length(f - o * 0.6) * 3.0);
    // a few warm and cool tints
    float3 tint = lerp(float3(0.75, 0.85, 1.0), float3(1.0, 0.9, 0.75), h3);
    col += s * s * tint * (layer == 0 ? 0.6 : 1.6) * (0.5 + h2);
}
// stars only up where the sky turns dark; none near the horizon or below it
float fade = saturate((d.z - 0.12) * 2.0);
return col * fade * Brightness;
"""


def _lin(rgb):
    return unreal.LinearColor(*(((c / 255.0) ** 2.2) for c in rgb), 1.0)


def _mel():
    return unreal.MaterialEditingLibrary


def _custom(mat, code, inputs, x, y, out=None):
    c = _mel().create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    c.set_editor_property("code", code)
    c.set_editor_property("output_type", out or unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    ins = []
    for n in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    return c


def _star_material(rebuild=False):
    """M_Stars: unlit, additive, two-sided star field by view direction (no fog, no depth test against the sky)."""
    path = ART + "/M_Stars"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        if not rebuild:
            return unreal.load_asset(path)
        unreal.EditorAssetLibrary.delete_asset(path)
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_Stars", ART, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("two_sided", True)
    for prop in ("is_sky", "disable_depth_test"):
        try:
            mat.set_editor_property(prop, False)
        except Exception:
            pass
    try:
        mat.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)
    except Exception:
        pass
    try:
        mat.set_editor_property("use_translucency_vertex_fog", False)
    except Exception:
        pass
    mel = _mel()
    cam = mel.create_material_expression(mat, unreal.MaterialExpressionCameraVectorWS, -700, 0)
    bright = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -700, 150)
    bright.set_editor_property("parameter_name", "Brightness")
    bright.set_editor_property("default_value", STAR_BRIGHTNESS)
    stars = _custom(mat, STAR_CODE, ("V", "Brightness"), -350, 0)
    mel.connect_material_expressions(cam, "", stars, "V")
    mel.connect_material_expressions(bright, "", stars, "Brightness")
    mel.connect_material_property(stars, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


def _clear():
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    gone = [a for a in sub.get_all_level_actors()
            if str(a.get_folder_path()) == FOLDER or TAG in [str(t) for t in a.get_editor_property("tags")]]
    for a in gone:
        sub.destroy_actor(a)
    for name in OLD_ASSETS:
        p = "%s/%s" % (ART, name)
        if unreal.EditorAssetLibrary.does_asset_exist(p):
            unreal.EditorAssetLibrary.delete_asset(p)
    return len(gone)


def _spawn(cls, loc, rot=None, label=None):
    a = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(
        cls, loc, rot or unreal.Rotator(0, 0, 0))
    a.set_editor_property("tags", [unreal.Name(TAG)])
    a.set_folder_path(FOLDER)
    if label:
        a.set_actor_label(label)
    return a


def _light():
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    by = {a.get_actor_label(): a for a in sub.get_all_level_actors()}
    ground_z = -ALTITUDE_KM * 100000.0
    if sun := by.get("Sun"):
        sun.set_actor_rotation(unreal.Rotator(pitch=-40.0, yaw=-55.0, roll=0.0), False)
        c = sun.light_component
        c.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
        c.set_editor_property("intensity", 10.0)
        c.set_editor_property("use_temperature", True)
        c.set_editor_property("temperature", 6000.0)       # high up the sun is close to white
        c.set_editor_property("atmosphere_sun_light", True)
        c.set_editor_property("light_source_angle", 2.5)   # soft edges
        c.set_editor_property("shadow_amount", 0.65)       # lighter shadows (art direction)
    if sky := by.get("Sky"):
        c = sky.light_component
        c.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
        c.set_editor_property("real_time_capture", True)
        c.set_editor_property("intensity", 1.8)            # more fill also lifts the shadows
        try:
            c.set_editor_property("lower_hemisphere_is_black", False)   # light bounces up from the clouds below
        except Exception:
            pass
    if atm := by.get("SkyAtmosphere"):
        c = atm.get_component_by_class(unreal.SkyAtmosphereComponent)
        c.set_editor_property("rayleigh_scattering_scale", 0.04)   # a deep, saturated blue
        c.set_editor_property("mie_scattering_scale", 0.002)       # little haze
        c.set_editor_property("multi_scattering_factor", 1.0)
        c.set_editor_property("ground_albedo", unreal.Color(60, 110, 170, 255))   # a blue ocean far below the clouds
        # the default puts the planet's top at the world origin and ignores where the actor is: use the actor's place
        c.set_editor_property("transform_mode", unreal.SkyAtmosphereTransformMode.PLANET_TOP_AT_COMPONENT_TRANSFORM)
        atm.set_actor_location(unreal.Vector(0, 0, ground_z), False, False)
    if fog := by.get("ExponentialHeightFog"):
        # height fog would paint the whole view at this altitude; the atmosphere already gives the distance
        fog.set_is_temporarily_hidden_in_editor(False)
        c = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
        c.set_editor_property("fog_density", 0.0)
        c.set_visibility(False)
        fog.set_actor_location(unreal.Vector(0, 0, ground_z), False, False)


def _clouds():
    a = _spawn(unreal.VolumetricCloud, unreal.Vector(0, 0, 0), label="SC_CloudSea")
    c = a.get_component_by_class(unreal.VolumetricCloudComponent)
    c.set_editor_property("layer_bottom_altitude", CLOUD_BOTTOM_KM)
    c.set_editor_property("layer_height", CLOUD_HEIGHT_KM)
    return a


def _stars(mat):
    sphere = unreal.load_asset("/Engine/BasicShapes/Sphere")
    a = _spawn(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), label="SC_StarSphere")
    c = a.static_mesh_component
    c.set_static_mesh(sphere)
    c.set_material(0, mat)
    s = SKY_SPHERE_CM / 50.0                 # the engine sphere is 100 cm across
    c.set_world_scale3d(unreal.Vector(s, s, s))
    c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    c.set_editor_property("cast_shadow", False)
    c.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
    try:
        c.set_editor_property("bounds_scale", 1.0)
        c.set_editor_property("never_distance_cull", True)
    except Exception:
        pass
    return a


def _grade():
    pp = _spawn(unreal.PostProcessVolume, unreal.Vector(0, 0, 0), label="SC_Grade")
    pp.set_editor_property("unbound", True)
    s = pp.settings
    s.override_color_saturation = True
    s.color_saturation = unreal.Vector4(1.18, 1.18, 1.18, 1.0)
    s.override_color_contrast = True
    s.color_contrast = unreal.Vector4(1.05, 1.05, 1.05, 1.0)
    s.override_bloom_intensity = True
    s.bloom_intensity = 0.9
    s.override_vignette_intensity = True
    s.vignette_intensity = 0.3
    # keep exposure in a band, so looking up at the dark sky or down at the bright clouds does not swing it
    s.override_auto_exposure_min_brightness = True
    s.auto_exposure_min_brightness = 0.8
    s.override_auto_exposure_max_brightness = True
    s.auto_exposure_max_brightness = 1.6
    s.override_auto_exposure_bias = True
    s.auto_exposure_bias = 0.0
    pp.settings = s


def apply(save=True, rebuild_materials=False):
    removed = _clear()
    _light()
    _grade()
    _clouds()
    _stars(_star_material(rebuild_materials))
    saved = bool(unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()) if save else False
    return {"removed": removed, "placed": 3, "saved": saved}
