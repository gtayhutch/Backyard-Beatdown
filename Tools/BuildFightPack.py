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
targets = {name: f"/Game/Characters/BackyardFighters/{name}/SK_{name}"
           for name in ("Bubba2", "Liberal", "Latino", "Gopnik")}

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
    u.log(f"PACK_READY {name} {len(paths)}")

for fighter, model_path in targets.items():
    process(fighter, model_path)
