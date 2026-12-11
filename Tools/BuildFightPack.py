"""Retarget the installed Fight Animations Pack without changing the vendor assets."""
import sys
from pathlib import Path
import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parent))
from RetargetFighters import assets, asset_or_create, build_rig, required_asset

root = "/Game/Characters/BackyardFighters/FightPack"
source = required_asset("/Game/FightAnimations/Mannequin/Character/Mesh/SK_Mannequin")
paths = {p.split(".")[-1]: p for p in assets.list_assets("/Game/FightAnimations/Animations") if ".A_" in p}
rig = build_rig("IK_FightPack", root, source)
targets = {
    "Frey": "/Game/MetaHumans/FreyComplete/Body/SKM_MHC_Frey_Casual_BodyMesh",
    "Daquan": "/Game/MetaHumans/Daquan/Body/SKM_TestCharacter_BodyMesh",
    "EdoCitizen": "/Game/EDO_CITIZEN_X/RIGS/SK_EDO_CITIZEN_X",
    "Survival": "/Game/Survival_Character/Meshes/SK_Survival_Character",
    "Bubba": "/Game/Handyman/Meshes/Full_bodies/SK_Handyman_full_ver2",
    "Ranger": "/Game/Man/Mesh/Full/SK_Man_Full_03",
    "Scout": "/Game/Adventures_woman/Mesh/Adventures_woman/Mesh_UE5/Full/SK_UE5_Adventures_woman_Full_01",
}

def process(name, path):
    mesh = required_asset(path)
    folder = root + "/" + name
    target = build_rig("IK_Pack_" + name, root, mesh)
    rtg = asset_or_create("RTG_Pack_" + name, root, u.IKRetargeter, u.IKRetargetFactory())
    c = u.IKRetargeterController.get_controller(rtg)
    for side, definition, model in [(u.RetargetSourceOrTarget.SOURCE, rig, source),
                                     (u.RetargetSourceOrTarget.TARGET, target, mesh)]:
        c.set_ik_rig(side, definition)
        c.set_preview_mesh(side, model)
    c.add_default_ops()
    c.auto_map_chains(u.AutoMapChainType.FUZZY, True)
    c.auto_align_all_bones(u.RetargetSourceOrTarget.TARGET)
    assets.save_loaded_asset(rtg, False)
    missing = [assets.find_asset_data(p) for key, p in paths.items()
               if not assets.does_asset_exist(folder + "/" + key)]
    if missing:
        inputs = u.IKRetargetBatchOperationInputs(assets_to_retarget=missing, source_mesh=source,
            target_mesh=mesh, ik_retarget_asset=rtg, target_path=folder, overwrite_existing_files=False)
        for data in u.IKRetargetBatchOperation.run_batch_retarget(inputs):
            assets.save_loaded_asset(data.get_asset(), False)
    for key in paths:
        clip = required_asset(folder + "/" + key)
        if clip.get_editor_property("skeleton") != mesh.get_editor_property("skeleton") or clip.get_play_length() <= 0:
            raise RuntimeError(clip.get_path_name())
        if name == "Frey" and key in ("A_JabHead_L_IP","A_PunchHead_R_IP","A_HookHead_R_IP",
                "A_UppercutHead_L_IP","A_MiddleKick_R","A_LowKick_R","A_FrontKick_R","A_Move_F","A_Run_F",
                "A_FallBack","A_StandUp_Back","A_Idle_Active"):
            samples = []
            for i in range(41):
                pose = u.AnimPoseExtensions.get_anim_pose_at_time(clip, i*clip.get_play_length()/40, u.AnimPoseEvaluationOptions())
                def pos(b):
                    return u.AnimPoseExtensions.get_bone_pose(pose,b,u.AnimPoseSpaces.WORLD).translation
                samples.append([round((pos(b)-pos("root")).y) for b in ["hand_l","hand_r","foot_r"]]
                               + [round(pos("pelvis").z),round(pos("root").y),round(pos("hand_l").z)])
            u.log(f"PACK_SAMPLE {key} {clip.get_play_length():.2f} " + str([(v[0],max(v),v.index(max(v)),v[-1]) for v in zip(*samples)]))
    u.log(f"PACK_READY {name} {len(paths)}")

for fighter, model_path in targets.items():
    process(fighter, model_path)
