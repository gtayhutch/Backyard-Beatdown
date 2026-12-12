"""Build the Trailer Park arena from local art and the installed Quixel sets."""
import math
from pathlib import Path
import random
import sys
import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parent))
from BuildYard import actors, assets, levels, prop, tools, edit_material as edit
from DressConstructionYard import place, scan, MEGASCANS

LEVEL = "/Game/Maps/TrailerPark"
ART = "/Game/Yard/TrailerPark"
SOURCE = Path(__file__).resolve().parents[1] / "ArtSource" / "TrailerPark"
rng = random.Random(138)
V = u.Vector
MP = u.MaterialProperty


def load(path):
    asset = assets.load_asset(path)
    if not asset:
        raise RuntimeError(path)
    return asset


def texture(name):
    path = ART + "/T_" + name
    if not assets.does_asset_exist(path):
        task = u.AssetImportTask()
        for k, v in dict(filename=str(SOURCE / (name + ".png")), destination_path=ART,
                         destination_name="T_" + name, automated=True, save=True).items():
            task.set_editor_property(k, v)
        tools.import_asset_tasks([task])
    tex = load(path)
    tex.set_editor_property("address_x", u.TextureAddress.TA_MIRROR)
    tex.set_editor_property("address_y", u.TextureAddress.TA_CLAMP)
    tex.set_editor_property("never_stream", True)
    assets.save_loaded_asset(tex, False)
    return tex


def material(name):
    path = ART + "/M_" + name
    m = load(path) if assets.does_asset_exist(path) else tools.create_asset(
        "M_" + name, ART, u.Material, u.MaterialFactoryNew())
    edit.delete_all_material_expressions(m)
    return m


def node(m, kind, x, y, **properties):
    n = edit.create_material_expression(m, getattr(u, "MaterialExpression" + kind), x, y)
    for k, v in properties.items():
        n.set_editor_property(k, v)
    return n


def wire(a, b, port, channel=""):
    if not edit.connect_material_expressions(a, channel, b, port):
        raise RuntimeError(f"Material input {port}")


def output(a, target, channel=""):
    if not edit.connect_material_property(a, channel, target):
        raise RuntimeError(f"Material output {target}")


def finish(m):
    edit.recompile_material(m)
    if not assets.save_loaded_asset(m, False):
        raise RuntimeError(m.get_name())
    return m


def card(name, brightness):
    m = material(name)
    m.set_editor_property("two_sided", True)
    m.set_editor_property("shading_model", u.MaterialShadingModel.MSM_UNLIT)
    sample = node(m, "TextureSample", -570, 0, texture=texture(name))
    if name == "Hollow":
        # Static scenery in world space, mirrored beyond the wings for wide camera pulls.
        pos = node(m, "WorldPosition", -1480, 0)
        mask = node(m, "ComponentMask", -1280, 0, r=True, g=False, b=True, a=False)
        wire(pos, mask, "")
        scale = node(m, "Multiply", -1060, 0)
        wire(mask, scale, "A")
        wire(node(m, "Constant2Vector", -1280, 160, r=1/2850, g=-1/1010), scale, "B")
        uv = node(m, "Add", -840, 0)
        wire(scale, uv, "A")
        wire(node(m, "Constant2Vector", -1040, 175, r=.5, g=.963), uv, "B")
        wire(uv, sample, "UVs")
    else:
        m.set_editor_property("blend_mode", u.BlendMode.BLEND_MASKED)
        m.set_editor_property("opacity_mask_clip_value", .48)
        output(sample, MP.MP_OPACITY_MASK, "A")
    color = node(m, "Multiply", -240, 0, const_b=brightness)
    wire(sample, color, "A")
    output(color, MP.MP_EMISSIVE_COLOR)
    return finish(m)


def paint(name, rgb, glow=False):
    m = material(name)
    color = node(m, "Constant3Vector", -250, 0, constant=u.LinearColor(*rgb, 1))
    output(color, MP.MP_EMISSIVE_COLOR if glow else MP.MP_BASE_COLOR)
    output(node(m, "Constant", -245, 155, r=.58), MP.MP_ROUGHNESS)
    return finish(m)


def smoke():
    m = material("CharcoalSmoke")
    m.set_editor_property("two_sided", True)
    m.set_editor_property("blend_mode", u.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("shading_model", u.MaterialShadingModel.MSM_UNLIT)
    inputs = []
    for name in ("PositionWS", "Seconds"):
        pin = u.CustomInput()
        pin.set_editor_property("input_name", name)
        inputs.append(pin)
    # The plume widens above the bowl, drifting left in a light breeze.
    plume = node(m, "Custom", -510, 0, inputs=inputs, output_type=u.CustomMaterialOutputType.CMOT_FLOAT1,
                 code="""
float h = saturate((PositionWS.z - 87.0) / 138.0);
float t = Seconds * 1.22;
float rise = 10.0 * h - t;
float bend = 35.0*h*h + (4.0 + 8.0*h)*sin(5.0*h - 0.8*t);
float x = (PositionWS.x - 384.0 + bend) / (13.0 + 30.0*h);
float eddy = 0.25*sin(rise*2.2 + sin(4.0*x)) + 0.15*cos(x*9.0 + rise*1.6);
float density = exp(-3.7*pow(abs(x + eddy),2.0)) * (0.69 + 0.26*sin(rise*3.0 + eddy));
return density * smoothstep(0.0,0.11,h) * (1.0-h) * 0.39;
""")
    wire(node(m, "WorldPosition", -850, 0), plume, "PositionWS")
    wire(node(m, "Time", -850, 160), plume, "Seconds")
    output(plume, MP.MP_OPACITY)
    output(node(m, "Constant3Vector", -220, -180, constant=u.LinearColor(95,81,64,1)), MP.MP_EMISSIVE_COLOR)
    return finish(m)


def dirt():
    m = material("CountyGravel")
    directory = MEGASCANS + "/Surfaces/Ground_Gravel_Rough_01/T_Ground_Gravel_Rough_01_"
    uv = node(m, "TextureCoordinate", -1110, 0, u_tiling=14., v_tiling=14.)
    rock = node(m, "TextureSample", -850, 0, texture=load(directory + "D"),
                sampler_type=u.MaterialSamplerType.SAMPLERTYPE_VIRTUAL_COLOR)
    normal = node(m, "TextureSample", -850, 410, texture=load(directory + "N"),
                  sampler_type=u.MaterialSamplerType.SAMPLERTYPE_VIRTUAL_NORMAL)
    wire(uv, rock, "UVs")
    wire(uv, normal, "UVs")
    noise = node(m, "Noise", -1090, -350, scale=.009, levels=3, output_min=0., output_max=1.)
    tint = node(m, "LinearInterpolate", -650, -270)
    for i, rgb in enumerate([(.46, .31, .23), (1.03, .79, .56)]):
        wire(node(m, "Constant3Vector", -910, -600+i*140, constant=u.LinearColor(*rgb, 1)), tint, "AB"[i])
    wire(noise, tint, "Alpha")
    soil = "/Game/Fab/Megascans/Surfaces/Dry_Soil_Ground_umsndibcw/High/umsndibcw_tier_1/Textures/T_umsndibcw_4K_"
    soil_uv = node(m, "TextureCoordinate", -1110, 840, u_tiling=24., v_tiling=24.)
    mask = node(m, "Noise", -1080, 1160, scale=.0045, levels=3, output_min=-.35, output_max=1.55)
    alpha = node(m, "Saturate", -850, 1160)
    wire(mask, alpha, "")
    def blend(source, suffix, sampler, y):
        sample = node(m, "TextureSample", -850, y, texture=load(soil + suffix), sampler_type=sampler)
        wire(soil_uv, sample, "UVs")
        merged = node(m, "LinearInterpolate", -530, y)
        wire(source, merged, "A")
        wire(sample, merged, "B")
        wire(alpha, merged, "Alpha")
        return merged
    color = blend(rock, "B", u.MaterialSamplerType.SAMPLERTYPE_COLOR, 710)
    normal = blend(normal, "N", u.MaterialSamplerType.SAMPLERTYPE_NORMAL, 1050)
    mix = node(m, "Multiply", -250, 0)
    wire(color, mix, "A")
    wire(tint, mix, "B")
    output(mix, MP.MP_BASE_COLOR)
    output(normal, MP.MP_NORMAL)
    output(node(m, "Constant", -250, 260, r=.91), MP.MP_ROUGHNESS)
    return finish(m)


def dress_lot():
    # Separate random stream keeps the furniture and salvage stable across edits.
    r = random.Random(532)
    def set_piece(label, mesh, x, y, yaw, scale=1., z=0.):
        a = place(label, mesh, (x,y,z), yaw, (scale,)*3)
        a.set_folder_path("Trailer park/" + label)
        return a

    fab = "/Game/Fab/Megascans/"
    fence = fab + "3D/Modular_Wooden_Fence_xfrobaziy/High/xfrobaziy_tier_1/StaticMeshes/xfrobaziy_LOD0_TIER1_"
    panel, post = load(fence+"000"), load(fence+"001")
    def plants(folder, variants):
        key = folder.split("_")[-1]
        path = f"{fab}Plants/{folder}/High/{key}_tier_1/StaticMeshes/SM_{key}_Var"
        return [load(path+v) for v in variants]
    shrubs = plants("European_Spindle_wk1ncbxja", "AB")
    grasses = (plants("Cock_s-foot_Grass_tcfoejcr", "AC"),
               plants("Tufted_Grass_tdcnfcdr", "AB"),
               plants("Velvet_Grass_tkbidaxia", "AC"))
    for side in (-1,1):
        for i in range(6):
            set_piece("Fence",panel,side*(990+198*i),-1240,r.uniform(-3,3),1.2,-4)
        set_piece("End post",post,side*1485+598,-1240,0,1.3,-3)
        for x,y,index,height in [(960,-1490,5,490),(1430,-1580,6,675),(1740,-1410,4,410)]:
            tree = load(f"/Game/BlackAlder/Geometry/SimpleWind/SM_BlackAlder_Sapling_{index:02}")
            set_piece("Alder",tree,x*side,y,r.randrange(360),height/(2*tree.get_bounds().box_extent.z),-6)
        for x,y in [(810,-1080),(1010,-1090),(1290,-1160),(1580,-1120),(910,-400)]:
            set_piece("Spindle",r.choice(shrubs),side*x,y,r.randrange(360),r.uniform(.54,.89),-5)
        for x,y in [(238,-520),(500,-510),(640,-720),(760,-580),(820,-340),
                    (810,-100),(840,170),(790,370),(395,-920),(595,-950),
                    (910,-985),(1160,-1050),(1350,-1010)]:
            for j in range(10):
                kind = r.choice((0,1,1,2,2))
                mesh = r.choice(grasses[kind])
                h = r.uniform(13,27) if kind==2 or y>-600 else r.uniform(27,63)
                scale = min(1.45,h/(2*mesh.get_bounds().box_extent.z))
                set_piece("Verge",mesh,side*(x+r.uniform(-55,55)),y+r.uniform(-32,25),
                          r.randrange(360),scale,-h*.09)

    def scrap(name,variant=""):
        return load(f"/Game/Scene_Junkyard/Assets/MS/3D/{name}/SM_{name}{variant}")
    wheel = scrap("Res_Jun_Wheel_Metal_Weathered_01")
    for x,y,z,angle in [(-557,-587,0,12),(-553,-585,20,76),(628,-535,0,-30)]:
        set_piece("Wheels",wheel,x,y,angle,z=z)
    bin_name = "Urb_Str_Bin_Trash_Metal_Worn_01"
    set_piece("Trash can",scrap(bin_name,"_B"),-474,-673,23,1.35)
    set_piece("Trash lid",scrap(bin_name,"_A"),-474,-673,23,1.35,67)
    set_piece("Paint can",scrap("Ind_Sto_PaintCan_Metal_Worn_03"),-505,-633,32)
    set_piece("Rusty hub",scrap("Ind_Jun_Wheel_Hub_Metal_Rusty_01"),589,-592,64)


def build():
    if assets.does_asset_exist(LEVEL):
        if not levels.load_level(LEVEL):
            raise RuntimeError(LEVEL)
        # Replace only actors authored by this generator.
        for a in actors.get_all_level_actors():
            if "HollowSet" in map(str, a.tags):
                actors.destroy_actor(a)
    elif not levels.new_level(LEVEL, False):
        raise RuntimeError(LEVEL)
    prior = {a.get_path_name() for a in actors.get_all_level_actors()}
    cube, plane, sphere, cyl = [load("/Engine/BasicShapes/" + k) for k in ("Cube","Plane","Sphere","Cylinder")]
    hills, weeds = card("Hollow", 145.), card("Grass", 54.)
    iron = paint("Iron", (.026,.023,.021))
    zinc = paint("Zinc", (.32,.34,.30))
    white = paint("Enamel", (.67,.59,.43))
    red = paint("Cooler", (.49,.023,.013))
    green = paint("Webbing", (.018,.22,.17))
    timber = paint("Posts", (.12,.061,.026))
    light = paint("Filament", (2450., 810., 148.), True)
    coals = paint("Coals", (630., 58., 4.), True)
    prop("County road", cube, (0,0,-30), (4800,4800,60), dirt(), collision=True)
    for i, (center, size) in enumerate((
        ((-724,0,178),(24,960,356)), ((724,0,178),(24,960,356)),
        ((0,-472,178),(1460,24,356)), ((0,472,178),(1460,24,356)))):
        wall = prop(f"Arena limit {i}", cube, center, size, collision=True)
        wall.set_actor_hidden_in_game(True)
        wall.static_mesh_component.set_visibility(False, True)
    for x, yaw in ((-135,0),(135,180)):
        actors.spawn_actor_from_class(u.PlayerStart, V(x,0,97), u.Rotator(0,0,yaw))
    def panel(label, x, y, z, width, height, mat, yaw=0):
        a = prop(label, plane, (x,y,z), (width,height,100), mat, (90,0,yaw))
        a.static_mesh_component.set_cast_shadow(False)
    panel("Appalachian Acres",0,-1700,790,7800,1650,hills)
    for row, y in enumerate((-1530,-1300)):
        for x in range(-1550,1600,130):
            h = rng.uniform(38,87)
            panel("Goldenrod", x+rng.uniform(-60,60), y+rng.uniform(-87,79), h*.38,
                  rng.choice((-1,1))*h*rng.uniform(3.1,5.5), h, weeds, rng.uniform(-25,25))
    dress_lot()
    def stock(name,x,y,yaw=0,z=0,variant=""):
        path="/Game/Scene_Warehouse/Assets/MS/3D/"+name+"/SM_"+name+variant
        a=place(name,load(path),(x,y,z),yaw)
        a.set_folder_path("Trailer park/Salvage")
    stock("Ind_Aba_Storage_Barrel_Metal_Rust_01",490,-619,23)
    stock("Ind_War_Storage_Crate_Plastic_Teal_01",547,-562,16)
    stock("Ind_War_Container_Jerrycan_Metal_Red_03",424,-628,-18)
    stock("Ind_Sto_Barrel_Metal_Rust_03",-818,-252,100)
    stock("Ind_War_Storage_Pallet_Wood_Worn_04",-694,-810,17)
    stock("Ind_War_Storage_Pallet_Wood_Worn_07",-694,-810,11,14)
    for i in range(11):
        x = rng.choice((-1,1))*rng.uniform(658,1220)
        place("Cinder block",scan("Ind_Rub_Block_Cinder_Concrete_Chipped_03"),(x,rng.uniform(-913,-488),0),rng.randint(0,180))
    for i in range(8):
        x = rng.choice((-1,1))*rng.uniform(420,975)
        place("Loose stone",scan("Ind_Con_Pile_Rubble_Gravel_Patch_01"),(x,rng.uniform(-690,-310),-.7),rng.randint(0,180),(.39,.39,.28))

    def pipe(name,a,b,d,mat):
        start,end=V(*a),V(*b)
        direction=end-start
        mid=(start+end)*.5
        rot=u.MathLibrary.make_rot_from_z(direction)
        prop(name,cyl,(mid.x,mid.y,mid.z),(d,d,direction.length()),mat,(rot.roll,rot.pitch,rot.yaw))

    # Camp furniture and a charcoal kettle behind the back line.
    def chair(x,y,angle):
        cs,sn=math.cos(angle),math.sin(angle)
        def pt(a,b,z):
            return x+cs*a-sn*b,y+sn*a+cs*b,z
        for a in (-26,26):
            for sign in (-1,1):
                pipe("Folding frame",pt(a,sign*27,1),pt(a,-sign*24,44),2.7,zinc)
            pipe("Seat back",pt(a,-22,43),pt(a,-36,94),2.8,zinc)
            pipe("Armrest",pt(a,-26,64),pt(a,23,64),4,white)
            pipe("Brace",pt(a,20,42),pt(a,18,64),2,zinc)
        for i in range(9):
            strap=green if i%4 else white
            pipe("Canvas",pt(-25,-22-i*1.6,45+i*5.7),pt(25,-22-i*1.6,45+i*5.7),5.4,strap)
            pipe("Seat",pt(-25,-21+i*5.4,44),pt(25,-21+i*5.4,44),5.4,strap)
    chair(-393,-628,-.48)
    chair(252,-727,.55)
    prop("Cooler",cube,(-302,-576,17),(59,37,33),red,(0,0,-9))
    prop("Lid",cube,(-302,-576,36),(61,39,6),white,(0,0,-9))
    for x,y in ((-291,-576),(-302,-584),(-311,-580)):
        prop("Soda",cyl,(x,y,45),(6,6,12),rng.choice((green,red)))
        prop("Can rim",cyl,(x,y,51),(6.2,6.2,1),zinc)
    x,y=384,-557
    for dx,dy in ((-24,-15),(24,-15),(0,27)):
        pipe("Kettle leg",(x+dx,y+dy,1),(x+dx*.37,y+dy*.37,60),3,zinc)
    prop("Kettle",sphere,(x,y,71),(61,61,44),iron)
    prop("Fire bowl",cyl,(x,y,81),(58,58,7),iron)
    prop("Charcoal",cyl,(x,y,85),(56,56,1.8),coals)
    for j in range(-6,7):
        h=math.sqrt(28**2-(j*4)**2)
        pipe("Grill grate",(x+j*4,y-h,86),(x+j*4,y+h,86),1.5,iron)
    for j in range(9):
        prop("Coal",sphere,(x+rng.uniform(-17,17),y+rng.uniform(-15,15),86),(9,9,4),iron)
    prop("Grill lid",sphere,(x,y-33,100),(61,17,54),iron,(-18,0,0))
    pipe("Lid handle",(x-9,y-42,123),(x+9,y-42,123),4,zinc)

    panel("Charcoal smoke",365,-554,156,190,139,smoke())

    # Each strand is strung between two posts at the rear of the lot.
    for x in (-1020,-487,505,1038):
        prop("Cedar pole",cyl,(x,-820,156),(10,10,312),timber)
    for x1,x2 in ((-1020,-487),(-487,505),(505,1038)):
        n=round((x2-x1)/61)
        for i in range(n+1):
            t=i/n
            x=x1+(x2-x1)*t
            z=303-4*t*(1-t)*(52 if n>10 else 35)
            if i:
                pipe("Cable",prev,(x,-820,z),1.25,iron)
            prev=(x,-820,z)
            if i<n:
                prop("Lamp socket",cyl,(x,-820,z-4),(4,4,8),iron)
                prop("Tungsten",sphere,(x,-820,z-11),(6,6,8.5),light)

    for label,pitch,yaw,power,color in (
            ("Dusk",-18,148,925,(1,.56,.26)),
            ("Sky fill",-38,-74,530,(.74,.82,1))):
        a=actors.spawn_actor_from_class(u.DirectionalLight,V(0,0,650),u.Rotator(0,pitch,yaw))
        a.set_actor_label(label)
        c=a.light_component
        c.set_mobility(u.ComponentMobility.MOVABLE)
        c.set_editor_property("intensity",power)
        c.set_light_color(u.LinearColor(*color,1))
        c.set_editor_property("light_source_angle",3.3)
        if label=="Dusk":
            c.set_forward_shading_priority(1)
        if label=="Sky fill":
            c.set_cast_shadows(False)
    for x,y,z,power,radius in ((384,-542,100,1600,163),(-365,-742,244,3500,420),(430,-745,265,3500,420)):
        c=actors.spawn_actor_from_class(u.PointLight,V(x,y,z)).light_component
        c.set_mobility(u.ComponentMobility.MOVABLE)
        c.set_editor_property("intensity",power)
        c.set_attenuation_radius(radius)
        c.set_light_color(u.LinearColor(1,.32,.075,1))
        c.set_cast_shadows(False)
    post=actors.spawn_actor_from_class(u.PostProcessVolume,V())
    post.set_editor_property("unbound",True)
    settings=post.get_editor_property("settings")
    for name,val in dict(auto_exposure_method=u.AutoExposureMethod.AEM_MANUAL,
                         auto_exposure_apply_physical_camera_exposure=False,
                         auto_exposure_bias=-7.0,bloom_intensity=.34).items():
        settings.set_editor_property("override_"+name,True)
        settings.set_editor_property(name,val)
    post.set_editor_property("settings",settings)
    for a in actors.get_all_level_actors():
        if a.get_path_name() not in prior:
            a.set_editor_property("tags", [u.Name("HollowSet")])
    if not levels.save_current_level():
        raise RuntimeError("Could not save the park")
    u.log("TRAILER_PARK_READY")


if __name__=="__main__":
    build()
