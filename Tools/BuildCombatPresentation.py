"""Bind local fighter meshes and frame-locked animations to L_CombatTest."""

import math

import unreal


FOLDER = "/Game/Maps/CombatTest/Presentation"
LEVEL = "/Game/Maps/L_CombatTest"
FIGHTERS = "/Game/Characters/BackyardFighters"


def build():
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    tools = unreal.AssetToolsHelpers.get_asset_tools()

    def load(path):
        asset = assets.load_asset(path)
        if not asset:
            raise RuntimeError(f"Missing art asset {path}.")
        return asset

    def save(asset):
        if not assets.save_loaded_asset(asset):
            raise RuntimeError(f"Could not save {asset.get_path_name()}.")

    if not levels.load_level(LEVEL):
        raise RuntimeError("Create L_CombatTest before adding its presentation.")
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    editor.get_editor_world().get_world_settings().set_editor_property("default_game_mode", unreal.CombatTestGameMode)
    match = next(actor for actor in actors.get_all_level_actors() if isinstance(actor, unreal.FightingMatchManager))
    match.set_editor_property("enable_match_flow", True)
    match.set_editor_property("draw_spatial_debug", False)
    feedback = match.get_editor_property("feedback")
    feedback.set_editor_property("draw_debug_feedback", True)
    impact = load("/Game/Audio/Combat/SW_Impact")
    guard = load("/Game/Audio/Combat/SW_GuardImpact")
    event_type = unreal.HitPresentationType
    feedback.set_editor_property("sounds", {
        event_type.NORMAL_HIT: impact, event_type.COUNTER_HIT: impact, event_type.BLOCKED: guard,
        event_type.POWER_CRUSH_ABSORB: guard, event_type.TORNADO: impact, event_type.WALL_SPLAT: impact,
        event_type.WALL_BREAK: impact, event_type.THROW_CONNECT: guard, event_type.THROW_BREAK: guard,
        event_type.ROUND_KO: impact,
    })
    moveset = match.get_editor_property("fighter_one_moveset")
    if not moveset:
        raise RuntimeError("Run BuildCombatMoveset.py before adding its presentation.")

    ranger_heavy = load(f"{FIGHTERS}/Ranger/Animation/MM_ChargedAttack")
    advancing_path = f"{FOLDER}/AS_Ranger_AdvancingHeavy"
    if assets.does_asset_exist(advancing_path):
        advancing = load(advancing_path)
    else:
        advancing = assets.duplicate_asset(ranger_heavy.get_path_name(), advancing_path)
        if not advancing:
            raise RuntimeError("Unable to duplicate the advancing attack.")
        options = unreal.AnimPoseEvaluationOptions()
        poses = unreal.AnimPoseExtensions
        frames = unreal.AnimationLibrary.get_num_keys(advancing)
        transforms = [poses.get_bone_pose(poses.get_anim_pose_at_frame(advancing, frame, options), "root")
                      for frame in range(frames)]
        origin = transforms[0].translation
        length = advancing.get_play_length()
        knot = [
            min(1.0, max(0.0, ((frame / max(1, frames - 1)) * length - 0.03) / 0.23))
            for frame in range(frames)
        ]
        points = [origin + unreal.Vector(0, 45.0 * t * t * (3 - 2 * t), 0) for t in knot]
        controller = advancing.get_editor_property("controller")
        if not controller.set_bone_track_keys("root", points, [item.rotation for item in transforms],
                                              [item.scale3d for item in transforms], False):
            raise RuntimeError("Unable to key the advancing root track.")
        advancing.set_editor_property("enable_root_motion", True)
        advancing.set_editor_property("force_root_lock", True)
        save(advancing)

    fighter_state = unreal.FighterState
    state_tracks = {
        "WALK_FORWARD": "Animation/MF_Unarmed_Walk_Fwd", "WALK_BACKWARD": "Animation/MF_Unarmed_Walk_Bwd",
        "DASH_FORWARD": "Animation/MF_Unarmed_Jog_Fwd", "WHILE_RUNNING": "Animation/MF_Unarmed_Jog_Fwd",
        "BACKDASH": "Combat/BB_DodgeBack", "SIDESTEP_LEFT": "Combat/BB_DodgeLeft",
        "SIDESTEP_RIGHT": "Combat/BB_DodgeRight", "SIDEWALK_LEFT": "Animation/MF_Unarmed_Walk_Left",
        "SIDEWALK_RIGHT": "Animation/MF_Unarmed_Walk_Right", "CROUCH_TRANSITION": "Combat/BB_Guard",
        "FULL_CROUCH": "Combat/BB_Guard", "WHILE_STANDING_WINDOW": "Combat/BB_Guard",
        "BLOCKSTUN_HIGH_MID": "Combat/BB_BlockReaction", "BLOCKSTUN_LOW": "Combat/BB_BlockReaction",
        "HITSTUN": "Combat/BB_LightReaction", "COUNTER_HIT_STUN": "Combat/BB_HeavyReaction",
        "AIRBORNE_LAUNCH": "Combat/BB_Knockdown", "TORNADO_SPIN": "Combat/BB_Knockdown",
        "JUMP": "Combat/BB_GetUp", "WALL_SPLAT": "Combat/BB_HeavyReaction",
        "GROUNDED": "Combat/BB_Knockdown", "WAKEUP": "Combat/BB_GetUp",
        "THROW_STARTUP": "Combat/MM_Attack_02", "THROW_LOCKED": "Combat/BB_HeavyReaction",
        "THROW_BREAK": "Combat/BB_DodgeBack",
    }
    move_tracks = ["Animation/MM_Attack_01", "Combat/MM_Attack_02", "Combat/BB_LowKick", "Combat/MM_Attack_02",
                   "Combat/BB_LowKick", "Combat/BB_LowKick", "Animation/MM_ChargedAttack", "Animation/MM_ChargedAttack",
                   "Combat/BB_LowKick", "Combat/BB_LowKick", "Combat/BB_LowKick", "Combat/BB_LowKick", "Combat/BB_LowKick"]
    roster = [
        ("Ranger", "/Game/Man/Mesh/Full/SK_Man_Full_03"),
        ("Scout", "/Game/Adventures_woman/Mesh/Adventures_woman/Mesh_UE5/Full/SK_UE5_Adventures_woman_Full_01"),
    ]
    for index, (name, mesh_path) in enumerate(roster):
        folder = f"{FIGHTERS}/{name}"
        set_name = f"DA_CombatAnimSet_{name}"
        anim_set = assets.load_asset(f"{FOLDER}/{set_name}") if assets.does_asset_exist(f"{FOLDER}/{set_name}") else None
        if not anim_set:
            factory = unreal.DataAssetFactory()
            factory.set_editor_property("data_asset_class", unreal.FighterAnimSetDataAsset)
            anim_set = tools.create_asset(set_name, FOLDER, unreal.FighterAnimSetDataAsset, factory)
        states = {getattr(fighter_state, state): load(f"{folder}/{track}") for state, track in state_tracks.items()}
        states[fighter_state.IDLE] = load(f"{folder}/Animation/MM_Idle")
        fall = states[fighter_state.GROUNDED]
        states[fighter_state.STANCE] = states[fighter_state.IDLE]
        anim_set.set_editor_property("state_animations", states)
        anim_set.set_editor_property("ground_animations", {
            getattr(unreal.GroundedOrientation, label): fall for label in
            ("FACE_UP_FEET_TOWARD", "FACE_UP_FEET_AWAY", "FACE_DOWN_FEET_TOWARD", "FACE_DOWN_FEET_AWAY")
        })
        anim_set.set_editor_property("wakeup_animations", {
            unreal.WakeupOption.TECH_ROLL_LEFT: states[fighter_state.SIDESTEP_LEFT],
            unreal.WakeupOption.TECH_ROLL_RIGHT: states[fighter_state.SIDESTEP_RIGHT],
            unreal.WakeupOption.BACK_ROLL: states[fighter_state.BACKDASH],
            unreal.WakeupOption.QUICK_STAND: states[fighter_state.WAKEUP],
            unreal.WakeupOption.SIDE_ROLL_LEFT: states[fighter_state.SIDESTEP_LEFT],
            unreal.WakeupOption.SIDE_ROLL_RIGHT: states[fighter_state.SIDESTEP_RIGHT],
        })
        animations = {move_id: load(f"{folder}/{track}") for move_id, track in enumerate(move_tracks)}
        if index == 0:
            animations[7] = advancing
        anim_set.set_editor_property("move_animations", animations)
        anim_set.set_editor_property("throw_animations", {
            throw_id: states[fighter_state.THROW_STARTUP] for throw_id in range(3)
        })
        save(anim_set)

        pawn = next((actor for actor in actors.get_all_level_actors()
                     if isinstance(actor, unreal.FightingCharacterPawn)
                     and actor.get_editor_property("fighter_index") == index), None)
        if not pawn:
            pawn = actors.spawn_actor_from_class(unreal.FightingCharacterPawn,
                                                  unreal.Vector(-150 if index == 0 else 150, 0, 0))
        pawn.set_actor_label(f"Fighter {index + 1} - {name}")
        pawn.set_editor_property("fighter_index", index)
        pawn.set_editor_property("anim_set", anim_set)
        pawn.get_editor_property("mesh_comp").set_skeletal_mesh_asset(load(mesh_path))

        if index == 0:
            for move_id, move in enumerate(moveset.get_editor_property("moves")):
                if move_id in animations and not move.get_editor_property("anim_sequence"):
                    move.set_editor_property("anim_sequence", animations[move_id])
                    save(move)
                if move_id in (0, 7) and move.get_editor_property("hitstop_frames") == 8:
                    move.set_editor_property("hitstop_frames", 10 if move_id == 0 else 12)
                    save(move)

    heavy = moveset.get_editor_property("moves")[7]
    heavy.set_editor_property("anim_sequence", advancing)
    heavy.set_editor_property("is_heat_engager", True)
    heavy.set_editor_property("root_motion_yaw_offset", 0.0)
    if not unreal.FighterAnimBaker.bake_move_root_motion(heavy):
        raise RuntimeError("Unable to bake the advancing attack.")
    samples = [item.get_editor_property("delta_position_raw") for item in heavy.get_editor_property("baked_root_motion_deltas")]
    x, y = sum(item.x for item in samples), sum(item.y for item in samples)
    if math.hypot(x, y) < 30000:
        raise RuntimeError(f"Expected visible root travel, got {x}, {y} in fixed-point units.")
    heavy.set_editor_property("root_motion_yaw_offset", -math.degrees(math.atan2(y, x)))
    if not unreal.FighterAnimBaker.bake_move_root_motion(heavy):
        raise RuntimeError("Unable to align the advancing attack with fighter forward.")
    save(heavy)

    cameras = actors.get_all_level_actors()
    for camera in cameras:
        if isinstance(camera, unreal.CameraActor) and camera.get_actor_label() == "Combat Test Camera":
            camera.set_editor_property("auto_activate_for_player", unreal.AutoReceiveInput.DISABLED)
    fighting_camera = next((camera for camera in cameras if isinstance(camera, unreal.FightingCameraActor)), None)
    if not fighting_camera:
        fighting_camera = actors.spawn_actor_from_class(unreal.FightingCameraActor, unreal.Vector(0, 480, 185))
        fighting_camera.set_actor_label("Fighting Camera")
    fill = next((actor for actor in cameras if actor.get_actor_label() == "Combat Test Fill"), None)
    if not fill:
        fill = actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector(0, 280, 225))
        fill.set_actor_label("Combat Test Fill")
    light = fill.get_component_by_class(unreal.PointLightComponent)
    light.set_editor_property("intensity_units", unreal.LightUnits.LUMENS)
    light.set_intensity(300.0)
    light.set_attenuation_radius(760.0)
    light.set_cast_shadows(False)
    if not levels.save_current_level():
        raise RuntimeError(f"Unable to save {LEVEL}.")
    unreal.log("Combat presentation ready with two animated fighters and baked advancing root motion.")


if __name__ == "__main__":
    build()
