"""Author and assign the deterministic combat test moves in Unreal."""

import unreal


FOLDER = "/Game/Maps/CombatTest/Moves"
LEVEL = "/Game/Maps/L_CombatTest"


def build():
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    tools = unreal.AssetToolsHelpers.get_asset_tools()

    def asset(name, asset_class):
        path = f"{FOLDER}/{name}"
        existing = assets.load_asset(path) if assets.does_asset_exist(path) else None
        if existing:
            return existing, False
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", asset_class)
        created = tools.create_asset(name, FOLDER, asset_class, factory)
        if not created:
            raise RuntimeError(f"Unable to create {path}.")
        return created, True

    specs = [
        ("M_Jab_1", 0, 1, 1, 10, {"recovery_frames": 15, "block_advantage": 1, "hit_advantage": 8}),
        ("M_JabString_12", 0, 2, 0, 10, {"block_advantage": -3, "hit_advantage": 8}),
        ("M_JabString_12_d4", 2, 8, 0, 14, {
            "hit_level": unreal.HitLevel.LOW, "crush_property": unreal.CrushProperty.HIGH_CRUSH,
            "crush_start_frame": 4, "crush_end_frame": 16,
        }),
        ("M_DF1", 3, 1, 1, 13, {"hit_level": unreal.HitLevel.MID, "block_advantage": -1, "hit_advantage": 6}),
        ("M_WS4", 0, 8, 4, 11, {"hit_level": unreal.HitLevel.MID, "block_advantage": -6, "hit_advantage": 5}),
        ("M_Homing_b4", 4, 8, 1, 16, {"tracking_type": unreal.TrackingType.HOMING, "launches_on_ch": True,
                                        "ch_launch_velocity": unreal.Vector(2.5, 0, 11)}),
        ("M_Launcher_df2", 3, 2, 1, 15, {"hit_level": unreal.HitLevel.MID, "launches_on_hit": True,
                                           "launch_velocity": unreal.Vector(2.5, 0, 11)}),
        ("M_PowerCrush_f12", 6, 3, 1, 18, {"hit_level": unreal.HitLevel.MID, "is_power_crush": True,
                                              "armor_start_frame": 7, "armor_end_frame": 17,
                                              "is_tornado": True, "is_wall_splat": True}),
        ("M_OTG_d3", 2, 4, 1, 16, {"hit_level": unreal.HitLevel.LOW, "hits_grounded": True, "damage": 20}),
        ("M_Wakeup_Low", 0, 4, 0, 16, {"hit_level": unreal.HitLevel.LOW, "wakeup_option": unreal.WakeupOption.WAKEUP_LOW_KICK,
                                           "crush_property": unreal.CrushProperty.HIGH_CRUSH, "crush_end_frame": 16,
                                           "knocks_down_on_ch": True}),
        ("M_Wakeup_Mid", 0, 8, 0, 16, {"hit_level": unreal.HitLevel.MID, "wakeup_option": unreal.WakeupOption.WAKEUP_MID_KICK,
                                           "block_advantage": -9}),
        ("M_Wakeup_Ankle", 2, 4, 0, 14, {"hit_level": unreal.HitLevel.LOW, "wakeup_option": unreal.WakeupOption.ANKLE_KICK,
                                            "ends_in_full_crouch": True}),
        ("M_Wakeup_Spring", 0, 12, 0, 20, {"hit_level": unreal.HitLevel.MID, "wakeup_option": unreal.WakeupOption.SPRING_KICK,
                                               "block_advantage": -18, "recovery_frames": 26}),
    ]
    moves = [asset(spec[0], unreal.MoveDataAsset) for spec in specs]
    capsules = [
        ((20, 10, 145), (115, 10, 145), 14),
        ((20, -10, 145), (115, -10, 145), 14),
        ((15, 0, 15), (115, 0, 15), 15),
        ((20, 0, 110), (110, 0, 110), 16),
        ((15, 0, 105), (112, 0, 105), 16),
        ((10, -40, 140), (120, 40, 140), 18),
        ((18, 0, 108), (118, 0, 142), 19),
        ((20, 0, 117), (125, 0, 117), 22),
        ((14, 0, 15), (100, 0, 15), 17),
        ((16, 0, 17), (110, 0, 17), 16),
        ((18, 0, 105), (112, 0, 105), 18),
        ((15, 0, 12), (91, 0, 12), 14),
        ((22, 0, 19), (110, 0, 19), 19),
    ]
    for index, ((name, direction, buttons, contexts, startup, properties), (move, created)) in enumerate(zip(specs, moves)):
        if not move.get_editor_property("hitboxes"):
            start, end, radius = capsules[index]
            hitbox = unreal.HitboxAuthoring()
            first = startup if created else move.get_editor_property("startup_frames")
            count = move.get_editor_property("active_frames")
            hitbox.set_editor_property("active_start_frame", first)
            hitbox.set_editor_property("active_end_frame", first + count - 1)
            hitbox.set_editor_property("start", unreal.Vector(*start))
            hitbox.set_editor_property("end", unreal.Vector(*end))
            hitbox.set_editor_property("radius", radius)
            move.set_editor_property("hitboxes", [hitbox])
            if index == 2 and not created:
                move.set_editor_property("crush_end_frame", 16)
            if not created and not assets.save_loaded_asset(move):
                raise RuntimeError(f"Unable to save collision data for {name}.")
        if not created:
            if index == 5 and not move.get_editor_property("ch_launch_velocity").length():
                move.set_editor_property("ch_launch_velocity", properties["ch_launch_velocity"])
                if not assets.save_loaded_asset(move):
                    raise RuntimeError(f"Unable to save {name}.")
            continue
        values = {
            "move_tag": name, "required_direction": direction, "required_button_mask": buttons,
            "allowed_entry_contexts": contexts, "startup_frames": startup, **properties,
        }
        for key, value in values.items():
            move.set_editor_property(key, value)
        if index < 2:
            branch = unreal.StringBranchAuthoring()
            branch.set_editor_property("target_move", moves[index + 1][0])
            branch.set_editor_property("required_direction", 0 if index == 0 else 2)
            branch.set_editor_property("required_button_mask", 2 if index == 0 else 8)
            branch.set_editor_property("buffer_window_start_frame", 5)
            branch.set_editor_property("buffer_window_end_frame", 18)
            branch.set_editor_property("branch_execute_frame", 13)
            move.set_editor_property("string_branches", [branch])
        if not assets.save_loaded_asset(move):
            raise RuntimeError(f"Unable to save {name}.")

    moveset, created = asset("DA_Moveset_TestFighter", unreal.FighterMovesetDataAsset)
    existing = [] if created else list(moveset.get_editor_property("moves"))
    all_moves = existing + [move for move, _ in moves if move not in existing]
    if all_moves != existing:
        moveset.set_editor_property("moves", all_moves)
        if not assets.save_loaded_asset(moveset):
            raise RuntimeError("Unable to save the test moveset.")
    throws = [
        ("T_Generic_13", 0, 5, unreal.ThrowCategory.GENERIC, unreal.ThrowBreakButton.ANY_GENERIC_1_OR2, 35, False, 0),
        ("T_Command_12", 6, 3, unreal.ThrowCategory.COMMAND, unreal.ThrowBreakButton.BOTH_12, 42, True, 0),
        ("T_Crouch_d13", 2, 5, unreal.ThrowCategory.CROUCH_THROW, unreal.ThrowBreakButton.LP_1, 30, False, 3),
    ]
    existing_throws = list(moveset.get_editor_property("throws"))
    for name, direction, buttons, category, rule, damage, side_switch, orientation in throws:
        throw, made = asset(name, unreal.ThrowDataAsset)
        if made:
            values = {
                "required_direction": direction, "required_button_mask": buttons, "category": category,
                "break_button": rule, "damage": damage, "side_switch_on_complete": side_switch,
                "end_knockdown_orientation": orientation,
            }
            for key, value in values.items():
                throw.set_editor_property(key, value)
            if not assets.save_loaded_asset(throw):
                raise RuntimeError(f"Unable to save {name}.")
        if throw not in existing_throws:
            existing_throws.append(throw)
    moveset.set_editor_property("throws", existing_throws)
    if not assets.save_loaded_asset(moveset):
        raise RuntimeError("Unable to save the test throws.")
    if not levels.load_level(LEVEL):
        raise RuntimeError(f"Could not load {LEVEL}. Run BuildCombatTest.py first.")
    match = next(actor for actor in actors.get_all_level_actors() if isinstance(actor, unreal.FightingMatchManager))
    for field in ("fighter_one_moveset", "fighter_two_moveset"):
        if not match.get_editor_property(field):
            match.set_editor_property(field, moveset)
    if not levels.save_current_level():
        raise RuntimeError(f"Could not save {LEVEL}.")
    unreal.log("Test moveset and authored moves are ready in L_CombatTest.")


if __name__ == "__main__":
    build()
