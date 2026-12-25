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


def lights():
    """The two strongest lights of fires and blasts: where (x, z, radius) and what colour. AFx sets them every frame."""
    path = "/Game/Materials/MPC_Lights"
    if LIB.does_asset_exist(path):
        return unreal.load_asset(path)
    c = TOOLS.create_asset("MPC_Lights", "/Game/Materials", unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    slots = []
    for n in ("PlaceA", "ColorA", "PlaceB", "ColorB"):
        v = unreal.CollectionVectorParameter()
        v.set_editor_property("parameter_name", n)
        v.set_editor_property("default_value", unreal.LinearColor(0, 0, 1, 0) if n[0] == "P" else unreal.LinearColor(0, 0, 0, 0))
        slots.append(v)
    c.set_editor_property("vector_parameters", slots)
    LIB.save_loaded_asset(c)
    return c


def sprite(node, link, out, custom, m):
    """Painted art: tint, a white hit flash, a glow boost that feeds bloom, a gentle sway from the base, and light from blasts."""
    tex = node("TextureSampleParameter2D", -900, 0, parameter_name="Tex", texture=unreal.load_asset("/Game/Art/bird_body"))
    tint = node("VectorParameter", -900, 300, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
    flash = node("ScalarParameter", -900, 500, parameter_name="Flash", default_value=0)
    glow = node("ScalarParameter", -900, 600, parameter_name="Glow", default_value=0)
    hue = node("ScalarParameter", -900, 700, parameter_name="Hue", default_value=0)
    sat = node("ScalarParameter", -900, 750, parameter_name="Sat", default_value=1)
    lit = node("ScalarParameter", -900, 780, parameter_name="Lit", default_value=1)
    world = node("WorldPosition", -1500, 1200)
    place = {}
    for i, n in enumerate(("PlaceA", "ColorA", "PlaceB", "ColorB")):
        c = node("CollectionParameter", -1500, 1300 + 100 * i, collection=lights())
        c.set_editor_property("parameter_name", n)
        place[n] = (c, "")
    # A second look at the picture, a few pixels nearer to the strongest light. Screen steps, so turned and mirrored pictures work too.
    nudge = custom("float2 d = normalize(P.xy - W.xz + .001) * 6; return U + ddx(U) * d.x - ddy(U) * d.y;",
                   {"P": place["PlaceA"], "W": (world, ""), "U": (node("TextureCoordinate", -1500, 1100), "")}, unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1200, 1100)
    tex2 = node("TextureSampleParameter2D", -900, 1200, parameter_name="Tex", texture=unreal.load_asset("/Game/Art/bird_body"))
    link(nudge, "", tex2, "UVs")
    # The hue turns on screen values (gamma 2.2) and keeps lightness, so light and dark stay where they were painted.
    colour = custom("""float3 g = pow(max(T, 0), 1 / 2.2);
float y = dot(g, float3(.299, .587, .114));
float2 iq = float2(dot(g, float3(.596, -.274, -.322)), dot(g, float3(.211, -.523, .312))) * Sa;
float s, c; sincos(radians(H), s, c);
iq = float2(iq.x * c - iq.y * s, iq.x * s + iq.y * c);
float3 p = pow(saturate(float3(y + .956 * iq.x + .621 * iq.y, y - .272 * iq.x - .647 * iq.y, y - 1.106 * iq.x + 1.703 * iq.y)), 2.2);
p = (abs(H) + abs(Sa - 1) < .001) ? T : p;
float b = dot(p, float3(.3,.6,.1)); float3 sum = lerp(p * C, float3(1.6,1.5,1.3), F) + p * G * smoothstep(.25,.9,b);
// Light of a blast: the paint takes its colour, and edges that face it catch a rim.
float2 da = PA.xy - W.xz, db = PB.xy - W.xz;
float fa = saturate(1 - dot(da, da) / (PA.z * PA.z)), fb = saturate(1 - dot(db, db) / (PB.z * PB.z));
float edge = saturate(A - A2);
return sum + (CA.rgb * fa * fa + CB.rgb * fb * fb) * L * (p * 1.1 + .03 + edge * .8);""",
                    {"PA": place["PlaceA"], "CA": place["ColorA"], "PB": place["PlaceB"], "CB": place["ColorB"], "W": (world, ""), "L": (lit, ""), "A": (tex, "A"), "A2": (tex2, "A"),
                     "T": (tex, "RGB"), "C": (tint, ""), "F": (flash, ""), "G": (glow, ""), "H": (hue, ""), "Sa": (sat, "")}, F3)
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


def book(node, link, out, custom, m):
    """A painted animation: two neighbouring frames melt into each other. Fire keeps its paint, or takes the blast's colour."""
    data = {c: (node("PerInstanceCustomData", -1200, 300 + 100 * i, data_index=i, const_default_value=float(i < 4)), "") for i, c in enumerate("RGBAF")}
    size = {"X": (node("ScalarParameter", -1500, 0, parameter_name="Across", default_value=1), ""),
            "Y": (node("ScalarParameter", -1500, 100, parameter_name="Down", default_value=1), "")}
    uv = (node("TextureCoordinate", -1500, 200), "")
    sheets = []
    for i, frame in enumerate(("floor(F)", "min(floor(F) + 1, X * Y - 1)")):
        t = node("TextureSampleParameter2D", -700, 250 * i, parameter_name="Tex", texture=unreal.load_asset("/Game/Art/fx_glow"))
        link(custom(f"float f = {frame}; return (float2(fmod(f, X), floor(f / X)) + U) / float2(X, Y);", {"F": data["F"], "U": uv, **size},
                    unreal.CustomMaterialOutputType.CMOT_FLOAT2, -950, 250 * i), "", t, "UVs")
        sheets.append(t)
    a, b = sheets
    alpha = {"AA": (a, "A"), "BA": (b, "A"), "F": data["F"]}
    out(custom("""float k = frac(F), wa = AA * (1 - k), wb = BA * k;
float3 t = (TA * wa + TB * wb) / max(wa + wb, .001), c = float3(R, G, B);
float heat = max(t.r, max(t.g, t.b)), glow = saturate((t.r - t.b) * 1.6);
float3 own = t * (1 + 2.2 * glow * heat);
float3 dyed = lerp(t, c * heat * 1.5 + pow(heat, 7) * .4, glow);
float other = saturate((.94 - dot(normalize(c + .001), normalize(float3(1, .42, .1)))) * 9);
return lerp(t * c, lerp(own, dyed, other), Fire);""",
               {"TA": (a, "RGB"), "TB": (b, "RGB"), "Fire": (node("ScalarParameter", -700, 600, parameter_name="Fire", default_value=0), ""), **alpha, **{c: data[c] for c in "RGB"}}, F3), "", EMISSIVE)
    out(custom("return saturate(lerp(AA, BA, frac(F)) * A);", {**alpha, "A": data["A"]}, F1, -300, 300), "", OPACITY)
    MAT.set_base_material_usage(m, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES, True)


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
material("M_Book", unreal.BlendMode.BLEND_TRANSLUCENT, book)
material("M_Lens", None, lens, unreal.MaterialDomain.MD_POST_PROCESS)
if not ONLY:
    LIB.save_directory("/Game/Art", False, True)
    LIB.save_directory("/Game/Sound", False, True)
unreal.log("IMPORT DONE")
