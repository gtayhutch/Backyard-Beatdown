"""Retarget the prototype's combat and locomotion animations onto its test fighters."""

import unreal


MANNEQUIN = "/Game/Characters/Mannequins"
ANIMATIONS = f"{MANNEQUIN}/Anims/Unarmed"
TARGET_ROOT = "/Game/Characters/BackyardFighters"
assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
tools = unreal.AssetToolsHelpers.get_asset_tools()


def required_asset(path):
    asset = assets.load_asset(path)
    if not asset:
        raise RuntimeError(f"Missing asset {path}")
    return asset


def asset_or_create(name, folder, asset_class, factory):
    path = f"{folder}/{name}"
    if assets.does_asset_exist(path):
        return required_asset(path)
    asset = tools.create_asset(name, folder, asset_class, factory)
    if not asset:
        raise RuntimeError(f"Could not create {path}")
    return asset


def build_rig(name, folder, mesh):
    rig = asset_or_create(name, folder, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    controller = unreal.IKRigController.get_controller(rig)
    if not controller.set_skeletal_mesh(mesh):
        raise RuntimeError(f"Could not set {mesh.get_name()} on {name}")
    if not controller.apply_auto_generated_retarget_definition() or not controller.get_retarget_chains():
        raise RuntimeError(f"No retarget chains generated for {mesh.get_name()}")
    if not assets.save_loaded_asset(rig):
        raise RuntimeError(f"Could not save {name}")
    return rig


def retarget(name, target_path):
    source_mesh = required_asset(f"{MANNEQUIN}/Meshes/SKM_Manny_Simple")
    target_mesh = required_asset(target_path)
    folder = f"{TARGET_ROOT}/{name}"
    source_assets = [
        f"{ANIMATIONS}/BS_Idle_Walk_Run",
        f"{ANIMATIONS}/Attack/MM_Attack_01",
        f"{ANIMATIONS}/Attack/MM_ChargedAttack",
    ]
    target_skeleton = target_mesh.get_editor_property("skeleton")
    animation_folder = f"{folder}/Animation"
    output_paths = [f"{animation_folder}/{path.rsplit('/', 1)[-1]}" for path in source_assets]
    if all(
        assets.does_asset_exist(path)
        and required_asset(path).get_editor_property("skeleton") == target_skeleton
        for path in output_paths
    ):
        unreal.log(f"BACKYARD_RETARGET_READY {name} (existing)")
        return

    source_rig = build_rig("IK_PrototypeMannequin", TARGET_ROOT, source_mesh)
    target_rig = build_rig(f"IK_{name}", folder, target_mesh)
    retargeter = asset_or_create(f"RTG_Prototype_{name}", folder, unreal.IKRetargeter, unreal.IKRetargetFactory())
    controller = unreal.IKRetargeterController.get_controller(retargeter)
    source = unreal.RetargetSourceOrTarget.SOURCE
    target = unreal.RetargetSourceOrTarget.TARGET
    controller.set_ik_rig(source, source_rig)
    controller.set_ik_rig(target, target_rig)
    controller.set_preview_mesh(source, source_mesh)
    controller.set_preview_mesh(target, target_mesh)
    controller.add_default_ops()
    controller.auto_map_chains(unreal.AutoMapChainType.FUZZY, True)
    controller.auto_align_all_bones(target)

    if not assets.save_loaded_asset(retargeter):
        raise RuntimeError(f"Could not save {name} retargeter")
    inputs = unreal.IKRetargetBatchOperationInputs(
        assets_to_retarget=[assets.find_asset_data(path) for path in source_assets],
        source_mesh=source_mesh,
        target_mesh=target_mesh,
        ik_retarget_asset=retargeter,
        target_path=animation_folder,
        overwrite_existing_files=True,
    )
    result = unreal.IKRetargetBatchOperation.run_batch_retarget(inputs)
    generated = {str(item.asset_name): item.get_asset() for item in result}
    for path in source_assets:
        short_name = path.rsplit("/", 1)[-1]
        animation = generated.get(short_name)
        if not animation or animation.get_editor_property("skeleton") != target_skeleton:
            raise RuntimeError(f"{short_name} was not retargeted to {name}")
    for animation in generated.values():
        if not assets.save_loaded_asset(animation):
            raise RuntimeError(f"Could not save {animation.get_path_name()}")
    unreal.log(f"BACKYARD_RETARGET_READY {name} {len(generated)} assets")


if __name__ == "__main__":
    retarget("Bubba", "/Game/Handyman/Meshes/Full_bodies/SK_Handyman_full_ver2")
    retarget("Survival", "/Game/Survival_Character/Meshes/SK_Survival_Character")
