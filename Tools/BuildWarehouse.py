"""Build the Warehouse match map around assets from the Quixel Warehouse pack."""

from pathlib import Path
import sys

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from BuildYard import actors, assets, levels, matte, prop


MAP = "/Game/Maps/Warehouse"
STOCK_PLACEMENTS = (
    (-870, -530, 118, -5), (-405, -620, 120, 8), (350, -648, 155, -2),
    (792, -590, 136, 6), (955, -503, 114, -7), (-690, -745, 144, 0),
)
STOCK_MESHES = (
    "Ind_War_Storage_Pallet_Wood_Worn_04",
    "Ind_War_Storage_Crate_Trap_Covered_01",
    "Ind_War_Storage_Shelf_Metal_Rusted_02",
    "Ind_Aba_Storage_Barrel_Metal_Rust_01",
    "Ind_War_Storage_Cabinet_Metal_Rusty_01",
    "Ind_War_Storage_Box_Cardboard_Worn_02",
)


def place_asset(mesh, label, xyz, width, yaw, actor=None):
    if actor is None:
        actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*xyz), unreal.Rotator(0, 0, yaw))
    component = actor.static_mesh_component
    component.set_static_mesh(mesh)
    component.set_collision_profile_name("NoCollision")
    actor.set_actor_label(label)
    bounds = mesh.get_bounding_box()
    span = bounds.max - bounds.min
    scale = width / max(span.x, span.y)
    actor.set_actor_scale3d(unreal.Vector(scale, scale, scale))
    actor.set_actor_location(unreal.Vector(xyz[0], xyz[1], xyz[2] - bounds.min.z * scale), False, False)


def find_stock_meshes():
    root = "/Game/Scene_Warehouse/Assets/MS/3D"
    return [f"{root}/{name}/SM_{name}" for name in STOCK_MESHES]


def dress(stock):
    prior = {actor.get_actor_label(): actor for actor in actors.get_all_level_actors()}
    for index, (path, (x, y, width, yaw)) in enumerate(zip(stock, STOCK_PLACEMENTS)):
        label = f"Warehouse stock {index + 1}"
        place_asset(assets.load_asset(path), label, (x, y, 0), width, yaw, prior.get(label))
        unreal.log(f"WAREHOUSE_PROP {path}")
    surfaces = "/Game/Scene_Warehouse/Assets/MS/Surfaces"
    for label, name in (("Concrete warehouse floor", "Ind_War_Floor_Concrete_Smooth_01"),
                        ("Back wall", "Ind_War_Wall_Facade_Concrete_New_01")):
        material = assets.load_asset(f"{surfaces}/{name}/MI_{name}_A")
        if not material:
            raise RuntimeError(f"Missing Warehouse surface {name}.")
        prior[label].static_mesh_component.set_material(0, material)


def build():
    stock = find_stock_meshes()
    if not all(assets.does_asset_exist(path) for path in stock):
        raise RuntimeError("Missing meshes from the Quixel Warehouse pack.")
    if assets.does_asset_exist(MAP):
        if not levels.load_level(MAP):
            raise RuntimeError(f"Could not update stock in {MAP}.")
        dress(stock)
        if not levels.save_current_level():
            raise RuntimeError(f"Could not save {MAP}.")
        unreal.log("WAREHOUSE_MAP_READY")
        return
    if not levels.new_level(MAP, False):
        raise RuntimeError(f"Could not create {MAP}.")

    cube = assets.load_asset("/Engine/BasicShapes/Cube")
    floor = assets.load_asset("/Game/Yard/Construction/M_PouredConcrete")
    wall = matte("M_WarehousePlaster", (0.23, 0.237, 0.219))
    skirt = matte("M_WarehouseGreen", (0.075, 0.16, 0.139))
    frame = matte("M_WarehouseIron", (0.046, 0.059, 0.068), 0.62)
    stripe = matte("M_WarehouseStripe", (0.66, 0.38, 0.073))
    joint = matte("M_WarehouseJoint", (0.11, 0.131, 0.125))
    prop("Concrete warehouse floor", cube, (0, 0, -30), (2800, 2900, 60), floor, collision=True)
    for x in (-720, -360, 0, 360, 720):
        prop("Slab joint", cube, (x, 0, 0.22), (0.72, 1720, 0.2), joint)
    for x in (-650, 650):
        for y in range(-392, 425, 90):
            prop("Faded loading lanes", cube, (x, y, 0.5), (5, 51, 0.21), stripe)
    for index, (center, size) in enumerate((
        ((-724, 0, 178), (24, 960, 356)), ((724, 0, 178), (24, 960, 356)),
        ((0, -472, 178), (1460, 24, 356)), ((0, 472, 178), (1460, 24, 356)),
    )):
        boundary = prop(f"Arena boundary {index + 1}", cube, center, size, collision=True)
        boundary.set_actor_hidden_in_game(True)
        boundary.static_mesh_component.set_visibility(False, True)

    prop("Back wall", cube, (0, -830, 320), (2380, 38, 640), wall)
    prop("Painted wall base", cube, (0, -809, 57), (2380, 5, 114), skirt)
    prop("Rear ceiling", cube, (0, -590, 607), (2390, 530, 20), frame)
    for x in (-955, -478, 0, 478, 955):
        prop("Steel support", cube, (x, -684, 300), (33, 34, 600), frame)
        prop("Steel header", cube, (x, -490, 582), (29, 435, 30), frame)
    for center in (-590, 590):
        prop("Loading door recess", cube, (center, -792, 159), (350, 13, 318), frame)
        for z in range(15, 308, 15):
            prop("Door slat", cube, (center, -783, z), (324, 8, 12), skirt)
        for x in (center - 172, center + 172):
            prop("Safety strip", cube, (x, -777, 52), (11, 11, 104), stripe)
    for z in (380, 480):
        prop("Wall conduit", cube, (0, -796, z), (2140, 7, 6), frame)

    dress(stock)

    fill = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 755), unreal.Rotator(0, -51, 115))
    fill.set_actor_label("Cool light through upper windows")
    fill.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    fill.light_component.set_editor_property("intensity", 580)
    fill.light_component.set_editor_property("light_color", unreal.Color(181, 204, 255, 255))
    for x, y, warmth in ((-620, -360, True), (620, -360, True), (0, 370, False)):
        light = actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector(x, y, 373))
        light.set_actor_label("Warehouse overhead fixture")
        light.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        light.light_component.set_editor_property("intensity", 10500 if warmth else 14500)
        light.light_component.set_editor_property("attenuation_radius", 1150)
        light.light_component.set_editor_property("light_color", unreal.Color(255, 180, 109, 255) if warmth
                                                 else unreal.Color(194, 223, 255, 255))
    exposure = actors.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector())
    exposure.set_editor_property("unbound", True)
    settings = exposure.get_editor_property("settings")
    settings.set_editor_property("override_auto_exposure_method", True)
    settings.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL)
    settings.set_editor_property("override_auto_exposure_apply_physical_camera_exposure", True)
    settings.set_editor_property("auto_exposure_apply_physical_camera_exposure", False)
    settings.set_editor_property("override_auto_exposure_bias", True)
    settings.set_editor_property("auto_exposure_bias", -6.6)
    exposure.set_editor_property("settings", settings)

    for name, x, yaw in (("Corner A", -135, 0), ("Corner B", 135, 180)):
        start = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(x, 0, 97), unreal.Rotator(0, 0, yaw))
        start.set_actor_label(name)
    if not levels.save_current_level():
        raise RuntimeError(f"Could not save {MAP}.")
    unreal.log("WAREHOUSE_MAP_READY")


build()
