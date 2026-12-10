"""Create the local spatial simulation test map and its stage data asset."""

import math

import unreal


MAP_PATH = "/Game/Maps/L_CombatTest"
STAGE_FOLDER = "/Game/Maps/CombatTest"
STAGE_NAME = "DA_Stage_OctagonTest"
STAGE_PATH = f"{STAGE_FOLDER}/{STAGE_NAME}"


def build():
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)

    if assets.does_asset_exist(MAP_PATH):
        raise RuntimeError(f"{MAP_PATH} already exists.")

    stage = assets.load_asset(STAGE_PATH) if assets.does_asset_exist(STAGE_PATH) else None
    if stage is None:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.StageDataAsset)
        stage = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            STAGE_NAME, STAGE_FOLDER, unreal.StageDataAsset, factory
        )
        if stage is None:
            raise RuntimeError("Could not create the octagon stage data.")
        angles = [index * math.tau / 8 for index in range(8)]
        stage.set_editor_property(
            "polygon_vertices",
            [unreal.Vector2D(900 * math.cos(angle), 900 * math.sin(angle)) for angle in angles],
        )
        properties = [unreal.WallProperty.STANDARD] * len(angles)
        properties[0] = unreal.WallProperty.BREAKABLE_WALL
        properties[4] = unreal.WallProperty.BALCONY_BREAK
        stage.set_editor_property("segment_properties", properties)
        if not assets.save_loaded_asset(stage):
            raise RuntimeError(f"Could not save {STAGE_PATH}.")

    if not levels.new_level(MAP_PATH, False):
        raise RuntimeError(f"Could not create {MAP_PATH}.")
    editor.get_editor_world().get_world_settings().set_editor_property(
        "default_game_mode", unreal.GameModeBase
    )

    manager = actors.spawn_actor_from_class(unreal.FightingMatchManager, unreal.Vector())
    manager.set_actor_label("Deterministic Match Manager")
    manager.set_editor_property("stage_data_asset", stage)
    manager.set_editor_property("draw_spatial_debug", True)
    manager.set_editor_property("enable_debug_keyboard", True)

    floor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, -10))
    floor.set_actor_label("Test Floor")
    floor.set_actor_scale3d(unreal.Vector(25, 25, 0.2))
    floor.static_mesh_component.set_static_mesh(assets.load_asset("/Engine/BasicShapes/Cube"))
    floor.static_mesh_component.set_collision_profile_name("NoCollision")

    actors.spawn_actor_from_class(
        unreal.DirectionalLight, unreal.Vector(0, 0, 800), unreal.Rotator(pitch=-62, yaw=-35)
    )
    actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(0, -1250, 150))

    camera = actors.spawn_actor_from_class(
        unreal.CameraActor, unreal.Vector(0, -1650, 1450), unreal.Rotator(pitch=-39, yaw=90)
    )
    camera.set_actor_label("Combat Test Camera")
    camera.set_editor_property("auto_activate_for_player", unreal.AutoReceiveInput.PLAYER0)
    camera.camera_component.set_editor_property("projection_mode", unreal.CameraProjectionMode.ORTHOGRAPHIC)
    camera.camera_component.set_editor_property("ortho_width", 2600.0)
    camera.camera_component.set_editor_property("constrain_aspect_ratio", True)
    editor.set_level_viewport_camera_info(camera.get_actor_location(), camera.get_actor_rotation())

    if not levels.save_current_level():
        raise RuntimeError(f"Could not save {MAP_PATH}.")
    unreal.log(f"Saved {MAP_PATH} with {STAGE_PATH} and its debug camera.")


if __name__ == "__main__":
    build()
