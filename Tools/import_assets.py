"""Imports the files from build_art.py into the project and builds its materials.

Run inside the editor, headless:
UnrealEditor-Cmd <project> -EnablePlugins=PythonScriptPlugin -run=pythonscript -script="Tools/import_assets.py <art folder>"

With M_Lens (or another material) instead of a folder, it only builds that material again.
"""
import os, sys
import unreal

ART = sys.argv[1]
ONLY = ART if ART.startswith("M_") else None
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
LIB = unreal.EditorAssetLibrary
MAT = unreal.MaterialEditingLibrary


def import_folder(sub, dest):
    tasks = []
    for f in sorted(os.listdir(os.path.join(ART, sub))):
        t = unreal.AssetImportTask()
        t.filename, t.destination_path = os.path.join(ART, sub, f), dest
        t.automated, t.replace_existing, t.save = True, True, False
        tasks.append(t)
    TOOLS.import_asset_tasks(tasks)
    return [unreal.load_asset(f"{dest}/{os.path.splitext(os.path.basename(t.filename))[0]}") for t in tasks]


def textures():
    for t in import_folder("tex", "/Game/Art"):
        t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI if t.get_name() in ("font", "logo") else unreal.TextureGroup.TEXTUREGROUP_WORLD)
        t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
        t.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SHARPEN1)
        t.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
        t.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
        t.set_editor_property("never_stream", True)
        t.set_editor_property("srgb", True)


def sounds():
    for s in import_folder("sfx", "/Game/Sound"):
        if s.get_name().startswith("music"):
            s.set_editor_property("looping", True)


def material(name, blend, build, domain=None):
    if ONLY not in (None, name):
        return
    path = f"/Game/Materials/{name}"
    if LIB.does_asset_exist(path):
        LIB.delete_asset(path)
    m = TOOLS.create_asset(name, "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())
    if domain is not None:
        m.set_editor_property("material_domain", domain)
    else:
        m.set_editor_property("blend_mode", blend)
        m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        m.set_editor_property("two_sided", True)

    def node(cls, x=0, y=0, **props):
        n = MAT.create_material_expression(m, getattr(unreal, "MaterialExpression" + cls), x, y)
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n

    def link(a, out, b, pin):
        if not MAT.connect_material_expressions(a, out, b, pin):
            raise RuntimeError(f"{name}: cannot link {out!r} to {pin!r}")

    def out(a, pin, prop):
        if not MAT.connect_material_property(a, pin, prop):
            raise RuntimeError(f"{name}: cannot link output {prop}")

    def custom(code, inputs, kind, x=-300, y=0):
        pins = []
        for i in inputs:
            c = unreal.CustomInput()
            c.set_editor_property("input_name", i)
            pins.append(c)
        n = node("Custom", x, y, code=code, output_type=kind, inputs=pins)
        for i, (src, pin) in inputs.items():
            link(src, pin, n, i)
        return n

    build(node, link, out, custom, m)
    problems = MAT.recompile_material(m)
    if problems:
        raise RuntimeError(f"{name}: {problems}")
    LIB.save_loaded_asset(m)


F1, F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3
EMISSIVE, OPACITY, OFFSET = unreal.MaterialProperty.MP_EMISSIVE_COLOR, unreal.MaterialProperty.MP_OPACITY, unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET


def sprite(node, link, out, custom, m):
    """Painted art: tint, a white hit flash, a glow boost that feeds bloom, and a gentle sway from the base."""
    tex = node("TextureSampleParameter2D", -900, 0, parameter_name="Tex", texture=unreal.load_asset("/Game/Art/bird_body"))
    tint = node("VectorParameter", -900, 300, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
    flash = node("ScalarParameter", -900, 500, parameter_name="Flash", default_value=0)
    glow = node("ScalarParameter", -900, 600, parameter_name="Glow", default_value=0)
    hue = node("ScalarParameter", -900, 700, parameter_name="Hue", default_value=0)
    sat = node("ScalarParameter", -900, 750, parameter_name="Sat", default_value=1)
    # The hue turns on screen values (gamma 2.2) and keeps lightness, so light and dark stay where they were painted.
    colour = custom("""float3 g = pow(max(T, 0), 1 / 2.2);
float y = dot(g, float3(.299, .587, .114));
float2 iq = float2(dot(g, float3(.596, -.274, -.322)), dot(g, float3(.211, -.523, .312))) * Sa;
float s, c; sincos(radians(H), s, c);
iq = float2(iq.x * c - iq.y * s, iq.x * s + iq.y * c);
float3 p = pow(saturate(float3(y + .956 * iq.x + .621 * iq.y, y - .272 * iq.x - .647 * iq.y, y - 1.106 * iq.x + 1.703 * iq.y)), 2.2);
p = (abs(H) + abs(Sa - 1) < .001) ? T : p;
float b = dot(p, float3(.3,.6,.1)); return lerp(p * C, float3(1.6,1.5,1.3), F) + p * G * smoothstep(.25,.9,b);""",
                    {"T": (tex, "RGB"), "C": (tint, ""), "F": (flash, ""), "G": (glow, ""), "H": (hue, ""), "Sa": (sat, "")}, F3)
    out(colour, "", EMISSIVE)
    alpha = custom("return A * O;", {"A": (tex, "A"), "O": (tint, "A")}, F1, -300, 300)
    out(alpha, "", OPACITY)
    uv, time, sway = node("TextureCoordinate", -900, 800), node("Time", -900, 900), node("ScalarParameter", -900, 1000, parameter_name="Sway", default_value=0)
    phase = node("ScalarParameter", -900, 1100, parameter_name="Phase", default_value=0)
    bend = custom("return float3((sin(T*1.7+P) + .4*sin(T*3.1+P*2)) * S * (1-U.y), 0, 0);",
                  {"T": (time, ""), "S": (sway, ""), "U": (uv, ""), "P": (phase, "")}, F3, -300, 800)
    out(bend, "", OFFSET)


def particle(additive):
    def build(node, link, out, custom, m):
        tex = node("TextureSampleParameter2D", -900, 0, parameter_name="Tex", texture=unreal.load_asset("/Game/Art/fx_glow"))
        data = {c: (node("PerInstanceCustomData", -900, 300 + 100 * i, data_index=i, const_default_value=1.0), "") for i, c in enumerate("RGBA")}
        out(custom("return T * float3(R,G,B)" + (" * O * A;" if additive else ";"), {"T": (tex, "RGB"), "O": (tex, "A"), **data}, F3), "", EMISSIVE)
        out(custom("return saturate(O * A);", {"O": (tex, "A"), "A": data["A"]}, F1, -300, 300), "", OPACITY)
        MAT.set_base_material_usage(m, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES, True)
    return build


def lens(node, link, out, custom, m):
    """Full-screen pass: a rippling shock ring, a touch of colour split on big hits, and a vignette."""
    scene = node("SceneTexture", -900, 0, scene_texture_id=unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    uv = node("ScreenPosition", -900, 200)
    wave = node("VectorParameter", -900, 300, parameter_name="Wave", default_value=unreal.LinearColor(.5, .5, 0, 0))
    split = node("ScalarParameter", -900, 500, parameter_name="Split", default_value=0)
    shade = node("VectorParameter", -900, 600, parameter_name="Shade", default_value=unreal.LinearColor(0, 0, 0, .3))
    code = """float2 d = (U - W.xy) * float2(1.7778, 1);
float r = length(d) + 1e-4;
float band = exp(-pow((r - W.z) * 16, 2)) * WS;
float2 o = -d / r * band * float2(.5625, 1);
float2 c = (U - .5) * (Sp + band * .25);
float2 p = saturate(U + o);
float3 col;
#if SHADING_PATH_MOBILE // Phones read the picture through a function of their own.
#define SEEN(At) MobileSceneTextureLookup(Parameters, 14, ViewportUVToSceneTextureUV(At, 14))
#else
#define SEEN(At) SceneTextureLookup(ViewportUVToSceneTextureUV(At, 14), 14, true)
#endif
col.r = SEEN(saturate(p + c)).r;
col.g = SEEN(p).g;
col.b = SEEN(saturate(p - c)).b;
#undef SEEN
float v = smoothstep(.35, 1.0, length((U - .5) * float2(1.25, 1.1)) * 1.25);
return lerp(col, V, v * VA) + 0 * S.rgb;"""
    out(custom(code, {"S": (scene, "Color"), "U": (uv, "ViewportUV"), "W": (wave, ""), "WS": (wave, "A"), "Sp": (split, ""), "V": (shade, ""), "VA": (shade, "A")}, F3), "", EMISSIVE)


if not ONLY:
    textures()
    sounds()
material("M_Sprite", unreal.BlendMode.BLEND_TRANSLUCENT, sprite)
material("M_Add", unreal.BlendMode.BLEND_ADDITIVE, particle(True))
material("M_Blend", unreal.BlendMode.BLEND_TRANSLUCENT, particle(False))
material("M_Lens", None, lens, unreal.MaterialDomain.MD_POST_PROCESS)
if not ONLY:
    LIB.save_directory("/Game/Art", False, True)
    LIB.save_directory("/Game/Sound", False, True)
unreal.log("IMPORT DONE")
