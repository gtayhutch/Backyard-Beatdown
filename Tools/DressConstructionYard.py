"""Dress the playable slab with selected meshes and surfaces from Unfinished Building."""

import math

import unreal


MAP = "/Game/Maps/ConstructionYard"
MEGASCANS = "/Game/Scene_UnfinishedBuilding/Assets/Megascans"
assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
tools = unreal.AssetToolsHelpers.get_asset_tools()


def load(path):
    asset = assets.load_asset(path)
    if not asset:
        raise RuntimeError(f"Missing {path}")
    return asset


def scan(name):
    return load(f"{MEGASCANS}/3D_Assets/{name}/SM_{name}")


def surface(name):
    return load(f"{MEGASCANS}/Surfaces/{name}/MI_{name}")


def tiled_surface(name, source, repeats):
    folder = "/Game/Yard/Construction"
    path = f"{folder}/{name}"
    instance = load(path) if assets.does_asset_exist(path) else tools.create_asset(
        name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()
    )
    unreal.MaterialEditingLibrary.set_material_instance_parent(instance, surface(source))
    unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(
        instance, "Tiling/Offset", unreal.LinearColor(*repeats, 0, 0)
    )
    tiling = unreal.MaterialEditingLibrary.get_material_instance_vector_parameter_value(instance, "Tiling/Offset")
    if (tiling.r, tiling.g) != repeats:
        raise RuntimeError(f"Could not set the surface tiling on {path}")
    if not assets.save_loaded_asset(instance):
        raise RuntimeError(f"Could not save {path}")
    return instance


def dress_surfaces(existing):
    floor = tiled_surface("MI_ArenaSlab", "Floor_Concrete_Dusty_01", (8, 5))
    gravel = tiled_surface("MI_ArenaGravel", "Ground_Gravel_Rough_01", (28, 25))
    concrete = tiled_surface("MI_ArenaConcrete", "Wall_Concrete_Stained_01", (8, 2.5))
    existing["Poured fighting slab"].static_mesh_component.set_material(0, floor)
    existing["Packed earth"].static_mesh_component.set_material(0, gravel)
    for label in ("Back footing", "Back wall foundation", "Upper slab", "Right lintel"):
        existing[label].static_mesh_component.set_material(0, concrete)


def place(label, mesh, base, yaw=0, scale=(1, 1, 1)):
    bounds = mesh.get_bounding_box()
    center_x = (bounds.min.x + bounds.max.x) * 0.5 * scale[0]
    center_y = (bounds.min.y + bounds.max.y) * 0.5 * scale[1]
    radians = math.radians(yaw)
    offset_x = center_x * math.cos(radians) - center_y * math.sin(radians)
    offset_y = center_x * math.sin(radians) + center_y * math.cos(radians)
    location = unreal.Vector(base[0] - offset_x, base[1] - offset_y, base[2] - bounds.min.z * scale[2])
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, location, unreal.Rotator(0, 0, yaw))
    actor.set_actor_label(label)
    actor.set_folder_path("Unfinished Building")
    actor.set_actor_scale3d(unreal.Vector(*scale))
    actor.static_mesh_component.set_static_mesh(mesh)
    actor.static_mesh_component.set_collision_profile_name("NoCollision")
    return actor


def dress():
    if not levels.load_level(MAP):
        raise RuntimeError(f"Could not open {MAP}")
    existing = {actor.get_actor_label(): actor for actor in actors.get_all_level_actors()}
    if "Scanned stair bay" in existing:
        raise RuntimeError("This level already has the Fab dressing.")

    pillar = scan("Ind_Con_Pillar_Square_Concrete_Stained_01")
    stair = scan("Ind_Con_Stairs_Concrete_Worn_01")
    pallet = scan("Ind_War_Storage_Pallet_Wood_Worn_01")
    drum = scan("Ind_Fac_Container_Drum_Metal_Worn_02")
    rubble = scan("Ind_Rub_Pile_Debris_Concrete_M_05")
    block = scan("Ind_Rub_Block_Cinder_Concrete_Chipped_03")

    dress_surfaces(existing)

    pillar_bounds = pillar.get_bounding_box()
    pillar_size = pillar_bounds.max - pillar_bounds.min
    scale = (56 / pillar_size.x, 65 / pillar_size.y, 484 / pillar_size.z)
    for x in (-845, -468, -79, 310, 701, 845):
        existing[f"Concrete column {x}"].static_mesh_component.set_visibility(False, True)
        place(f"Scanned concrete column {x}", pillar, (x, -645, 68), scale=scale)

    for label, actor in existing.items():
        if label.startswith(("Slab fragments ", "Barrel ", "Barrel rim ", "Timber stack ")):
            actor.static_mesh_component.set_visibility(False, True)

    stair_bounds = stair.get_bounding_box()
    stair_height = stair_bounds.max.z - stair_bounds.min.z
    stair_size = stair_bounds.max - stair_bounds.min
    stair_scale = min(355 / stair_height, 370 / max(stair_size.x, stair_size.y))
    place("Scanned stair bay", stair, (487, -742, 70), yaw=90, scale=(stair_scale,) * 3)
    place("Pallet by the left column", pallet, (-610, -532, -1.1), yaw=-18)
    place("Pallet by the right column", pallet, (739, -547, -1.1), yaw=21)
    place("Weathered drum left", drum, (-736, -610, 0), yaw=33)
    place("Weathered drum right", drum, (823, -530, -1.1), yaw=-21)
    for index, (x, y, yaw, size) in enumerate((
        (-645, -526, 52, 0.7), (675, -502, -27, 0.65), (-851, -404, 32, 0.85), (867, -355, 13, 0.75)
    )):
        place(f"Scanned concrete debris {index + 1}", rubble, (x, y, -1.1), yaw, (size,) * 3)
    for index, (x, y, yaw) in enumerate(((-540, -485, 15), (-563, -501, 25), (597, -485, -33))):
        place(f"Chipped concrete block {index + 1}", block, (x, y, -1.1), yaw)
    if not levels.save_current_level():
        raise RuntimeError(f"Could not save {MAP}")
    unreal.log("BACKYARD_FAB_DRESSING_READY")


if __name__ == "__main__":
    dress()
