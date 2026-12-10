"""Generate the initial graybox in the Unreal Editor once."""

import math
import random

import unreal


MAP_PATH = "/Game/Maps/Backyard"
MATERIALS = "/Game/Yard/Materials"
assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
tools = unreal.AssetToolsHelpers.get_asset_tools()
edit_material = unreal.MaterialEditingLibrary
rng = random.Random(86)


def matte(name, color, roughness=0.86):
    material = assets.load_asset(f"{MATERIALS}/{name}") if assets.does_asset_exist(
        f"{MATERIALS}/{name}"
    ) else None
    if material:
        return material
    material = tools.create_asset(name, MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
    pigment = edit_material.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -250, 0)
    pigment.set_editor_property("constant", unreal.LinearColor(*color, 1))
    texture = edit_material.create_material_expression(material, unreal.MaterialExpressionConstant, -250, 120)
    texture.set_editor_property("r", roughness)
    edit_material.connect_material_property(pigment, "", unreal.MaterialProperty.MP_BASE_COLOR)
    edit_material.connect_material_property(texture, "", unreal.MaterialProperty.MP_ROUGHNESS)
    edit_material.recompile_material(material)
    assets.save_loaded_asset(material)
    return material


def prop(name, mesh, location, dimensions, paint=None, rotation=(0, 0, 0), collision=False):
    actor = actors.spawn_actor_from_class(
        unreal.StaticMeshActor, unreal.Vector(*location), unreal.Rotator(*rotation)
    )
    component = actor.static_mesh_component
    component.set_static_mesh(mesh)
    if paint:
        component.set_material(0, paint)
    component.set_collision_profile_name("BlockAll" if collision else "NoCollision")
    actor.set_actor_label(name)
    actor.set_actor_scale3d(unreal.Vector(*(axis / 100 for axis in dimensions)))
    return actor


def build():
    if assets.does_asset_exist(MAP_PATH):
        raise RuntimeError(f"{MAP_PATH} already exists. Create the graybox only in an empty map path.")
    if not levels.new_level(MAP_PATH, False):
        raise RuntimeError(f"Could not create {MAP_PATH}.")

    cube = assets.load_asset("/Engine/BasicShapes/Cube")
    cylinder = assets.load_asset("/Engine/BasicShapes/Cylinder")
    sphere = assets.load_asset("/Engine/BasicShapes/Sphere")

    grass = matte("M_OliveGrass", (0.095, 0.14, 0.064))
    packed_earth = matte("M_PackedEarth", (0.29, 0.20, 0.12))
    sand = matte("M_DrySoil", (0.35, 0.25, 0.155))
    bark = matte("M_TreeBark", (0.095, 0.062, 0.034))
    foliage = matte("M_TreeCanopy", (0.080, 0.12, 0.042))
    foliage_light = matte("M_TreeCanopyLight", (0.14, 0.20, 0.067))
    fence = [
        matte(f"M_Fence_{index + 1}", color)
        for index, color in enumerate(((0.20, 0.115, 0.059), (0.26, 0.15, 0.075), (0.16, 0.093, 0.050)))
    ]
    sage = matte("M_Shed", (0.073, 0.137, 0.126))
    charcoal = matte("M_Charcoal", (0.04, 0.043, 0.04))
    enamel = matte("M_Enamel", (0.47, 0.28, 0.098))

    prop("Yard floor", cube, (0, 0, -30), (4500, 4200, 60), grass, collision=True)
    prop("Clearing", cylinder, (0, 0, -9.5), (1370, 885, 20), packed_earth)
    for index in range(34):
        angle = rng.uniform(0, math.tau)
        distance = rng.uniform(0.20, 0.88)
        x = math.cos(angle) * 665 * distance
        y = math.sin(angle) * 424 * distance
        prop(f"Dry patch {index + 1:02}", cylinder, (x, y, 0.6),
             (rng.uniform(12, 55), rng.uniform(7, 24), 0.4), sand)

    for index, x in enumerate(range(-980, 981, 25)):
        height = rng.uniform(188, 207)
        prop(f"Back fence plank {index + 1:02}", cube, (x, -658, height / 2), (24, 8, height),
             rng.choice(fence))
    for x in (-998, 998):
        for index, y in enumerate(range(-646, 676, 25)):
            height = rng.uniform(188, 202)
            prop(f"Side fence plank {x} {index + 1:02}", cube, (x, y, height / 2), (8, 24, height),
                 rng.choice(fence))
    for x in range(-975, 976, 195):
        prop(f"Fence post {x}", cube, (x, -651, 107), (19, 19, 214), bark)

    prop("Shed walls", cube, (545, -535, 115), (312, 210, 230), sage)
    prop("Shed door frame", cube, (553, -428, 97), (91, 10, 194), charcoal)
    prop("Shed door", cube, (553, -420, 95), (79, 10, 180), fence[0])
    prop("Shed handle", cube, (579, -410, 100), (8, 7, 5), enamel)
    prop("Shed roof", cube, (545, -535, 241), (338, 243, 24), charcoal, rotation=(6, 0, 0))
    prop("Bench seat", cube, (-559, -495, 52), (183, 43, 11), fence[1])
    for x in (-624, -496):
        prop(f"Bench leg {x}", cube, (x, -495, 25), (11, 30, 50), charcoal)
    prop("Planter", cylinder, (-711, -470, 27), (68, 68, 54), fence[0])
    prop("Planter leaves", sphere, (-710, -466, 69), (85, 87, 75), foliage_light)

    for index, (x, y, height) in enumerate(((-870, -824, 402), (-404, -890, 520),
                                             (58, -947, 483), (804, -849, 470), (1069, -558, 450))):
        prop(f"Tree trunk {index + 1}", cylinder, (x, y, height / 2), (44, 44, height), bark)
        for branch in range(4):
            prop(f"Canopy {index + 1}.{branch + 1}", sphere,
                 (x + rng.uniform(-110, 110), y + rng.uniform(-95, 95), height + rng.uniform(-20, 128)),
                 (rng.uniform(220, 350), rng.uniform(220, 285), rng.uniform(220, 320)),
                 foliage if branch % 2 else foliage_light)

    for index, (location, size) in enumerate((
        ((-726, 0, 180), (24, 965, 360)), ((726, 0, 180), (24, 965, 360)),
        ((0, -478, 180), (1460, 24, 360)), ((0, 478, 180), (1460, 24, 360)),
    )):
        wall = prop(f"Arena boundary {index + 1}", cube, location, size, collision=True)
        wall.set_actor_hidden_in_game(True)

    for name, x, yaw in (("Corner A", -135, 0), ("Corner B", 135, 180)):
        start = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(x, 0, 97), unreal.Rotator(0, 0, yaw))
        start.set_actor_label(name)

    sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 400),
                                        unreal.Rotator(0, -35, -38))
    sun.set_actor_label("Late afternoon sun")
    sun.light_component.set_editor_property("intensity", 4.5)
    sun.light_component.set_editor_property("light_color", unreal.Color(255, 226, 187))
    sun.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    actors.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector())
    skylight = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 360))
    skylight.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    skylight.light_component.set_editor_property("real_time_capture", True)

    if not levels.save_current_level():
        raise RuntimeError(f"Could not save {MAP_PATH}.")
    unreal.log("BACKYARD_MAP_READY")


if __name__ == "__main__":
    build()
