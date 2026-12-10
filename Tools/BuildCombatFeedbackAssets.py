"""Build and retarget the roster's combat animations and contact sounds."""

import math
from pathlib import Path
import random
import struct
import sys
import wave

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from RetargetFighters import retarget as retarget_locomotion


BASE = "/Game/Characters/Mannequins"
FIGHTERS = "/Game/Characters/BackyardFighters"
SOURCE = f"{BASE}/Anims/CombatFeedback"
assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
tools = unreal.AssetToolsHelpers.get_asset_tools()
poses = unreal.AnimPoseExtensions
ROSTER = (
    ("Survival", "/Game/Survival_Character/Meshes/SK_Survival_Character"),
    ("Bubba", "/Game/Handyman/Meshes/Full_bodies/SK_Handyman_full_ver2"),
    ("Ranger", "/Game/Man/Mesh/Full/SK_Man_Full_03"),
    ("Scout", "/Game/Adventures_woman/Mesh/Adventures_woman/Mesh_UE5/Full/SK_UE5_Adventures_woman_Full_01"),
)


def load(path):
    asset = assets.load_asset(path)
    if not asset:
        raise RuntimeError(f"Missing {path}")
    return asset


def read_pose(asset, time):
    pose = poses.get_anim_pose_at_time(asset, time, unreal.AnimPoseEvaluationOptions())
    return {str(bone): poses.get_bone_pose(pose, bone) for bone in poses.get_bone_names(pose)}

def transform(position, rotation):
    pose = unreal.Transform()
    pose.translation = position
    pose.rotation = rotation
    return pose


def blend(first, second, alpha):
    result = {}
    for name, a in first.items():
        b = second.get(name, a)
        point = a.translation + (b.translation - a.translation) * alpha
        rot_a, rot_b = a.rotation, b.rotation
        qa, qb = [rot_a.x, rot_a.y, rot_a.z, rot_a.w], [rot_b.x, rot_b.y, rot_b.z, rot_b.w]
        sign = -1 if sum(x * y for x, y in zip(qa, qb)) < 0 else 1
        q = [x * (1 - alpha) + y * alpha * sign for x, y in zip(qa, qb)]
        norm = math.sqrt(sum(x * x for x in q))
        result[name] = transform(point, unreal.Quat(*(x / norm for x in q)))
    return result


def normalize_root(pose, root_rotation, height=0):
    pose["root"] = transform(unreal.Vector(0, 0, height), root_rotation)
    return pose


def bake(name, frames, sample, skeleton):
    path = f"{SOURCE}/{name}"
    if assets.does_asset_exist(path):
        clip = load(path)
    else:
        factory = unreal.AnimSequenceFactory()
        factory.set_editor_property("target_skeleton", skeleton)
        clip = tools.create_asset(name, SOURCE, unreal.AnimSequence, factory)
    if not clip:
        raise RuntimeError(f"Could not create {path}")
    controller = clip.get_editor_property("controller")
    controller.open_bracket("Author combat feedback", False)
    try:
        controller.set_frame_rate(unreal.FrameRate(30, 1), False)
        controller.set_number_of_frames(unreal.FrameNumber(frames), False)
        samples = [sample(frame / frames) for frame in range(frames + 1)]
        for bone in samples[0]:
            transforms = [pose[bone] for pose in samples]
            controller.add_bone_curve(bone, False)
            if not controller.set_bone_track_keys(
                bone, [p.translation for p in transforms], [p.rotation for p in transforms],
                [unreal.Vector(1, 1, 1)] * len(transforms), False
            ):
                raise RuntimeError(f"Could not key {bone} in {name}")
    finally:
        controller.close_bracket(False)
    if not assets.save_loaded_asset(clip):
        raise RuntimeError(f"Could not save {path}")
    return path


def build_source_clips(guard_only=False):
    idle = load(f"{BASE}/Anims/Unarmed/MM_Idle")
    skeleton = idle.get_editor_property("skeleton")
    idle_pose = read_pose(idle, 0)
    rotation = idle_pose["root"].rotation
    recovery = load(f"{BASE}/Anims/Unarmed/Attack/MM_Attack_02")
    guard = normalize_root(read_pose(recovery, 0.74 * recovery.get_play_length()), rotation)
    relaxed = read_pose(recovery, 0.83 * recovery.get_play_length())
    # Keep the feet planted and cycle only the upper body's settling motion.
    guard_motion = ("spine_", "neck_", "head", "clavicle", "upperarm", "lowerarm",
                    "hand", "thumb", "index", "middle", "ring", "pinky", "ik_hand")
    relaxed = {bone: relaxed[bone] if bone.startswith(guard_motion) else pose
               for bone, pose in guard.items()}

    def sample_guard(t):
        return blend(guard, relaxed, 0.24 * (1 - math.cos(2 * math.pi * t)))

    sources = [bake("BB_Guard", 42, sample_guard, skeleton)]
    recoil_bones = [bone for bone in guard if bone.startswith(("spine_", "neck_", "head", "clavicle"))]

    def reaction_pose(clip, reference, t):
        recoil = read_pose(clip, t * clip.get_play_length())
        reacted = dict(guard)
        for bone in recoil_bones:
            delta = unreal.MathLibrary.make_relative_transform(recoil[bone], reference[bone])
            reacted[bone] = unreal.MathLibrary.compose_transforms(delta, guard[bone])
        return reacted

    light_recoil = load(f"{BASE}/Anims/Rifle/HitReact/MM_HitReact_Front_Lgt_02")
    light_reference = read_pose(light_recoil, light_recoil.get_play_length())

    def sample_block(t):
        reacted = reaction_pose(light_recoil, light_reference, t)
        return blend(guard, reacted, 0.55 * min(1, t * 8, (1 - t) * 7))

    sources.append(bake("BB_BlockReaction", 8, sample_block, skeleton))
    for name, source_name, frames in (
        ("BB_LightReaction", "MM_HitReact_Front_Lgt_02", 9),
        ("BB_HeavyReaction", "MM_HitReact_Front_Hvy_01", 13),
    ):
        hit = load(f"{BASE}/Anims/Rifle/HitReact/{source_name}")
        base = read_pose(hit, hit.get_play_length())

        def sample_reaction(t):
            reacted = reaction_pose(hit, base, t)
            return blend(guard, reacted, min(1, t * 9, (1 - t) * 6))

        sources.append(bake(name, frames, sample_reaction, skeleton))

    prone = "/Game/FreeAnimationLibrary/Animations/UnarmedProne"
    fall = load(f"{prone}/anim_Stand_To_Prone")

    def sample_recovery(sequence, time):
        pose = read_pose(sequence, time)
        root = pose["root"]
        # Preserve the imported root orientation in its children while removing travel.
        basis = transform(unreal.Vector(), root.rotation)
        for bone in ("pelvis", "ik_foot_root", "ik_hand_root"):
            if bone in pose:
                pose[bone] = unreal.MathLibrary.compose_transforms(pose[bone], basis)
        return normalize_root(pose, rotation, root.translation.z)

    def sample_fall(t):
        landing = sample_recovery(fall, 0.3 + t * (fall.get_play_length() - 0.3))
        weight = min(1, t / 0.24)
        return blend(guard, landing, weight * weight * (3 - 2 * weight))

    sources.append(bake("BB_Knockdown", 22, sample_fall, skeleton))
    if guard_only:
        return sources

    for direction, suffix in (("Back", "Bwd"), ("Left", "Left"), ("Right", "Right")):
        step = load(f"{BASE}/Anims/Unarmed/Walk/MF_Unarmed_Walk_{suffix}")

        def sample_step(t):
            step_pose = read_pose(step, (0.10 + t * 0.66) * step.get_play_length())
            weight = min(1.0, t * 7, (1 - t) * 5)
            pose = blend(idle_pose, step_pose, weight)
            hip = pose["pelvis"]
            hip.translation = hip.translation + unreal.Vector(0, 0, -6 * math.sin(math.pi * t))
            pose["pelvis"] = hip
            return normalize_root(pose, rotation)

        sources.append(bake(f"BB_Dodge{direction}", 13, sample_step, skeleton))

    rise = load(f"{prone}/anim_Prone_To_Stand")

    def sample_rise(t):
        pose = sample_recovery(rise, t * rise.get_play_length())
        return blend(pose, idle_pose, max(0, (t - 0.85) / 0.15))

    sources.append(bake("BB_GetUp", 29, sample_rise, skeleton))
    kick = load("/Game/FreeAnimationLibrary/Animations/Update_2/Door/AS_KickDoor")

    def sample_kick(t):
        # Put full extension at the gameplay contact frame and blend back into the idle stance.
        source_time = 0.04 + t * 1.32 if t <= 0.40 else 0.568 + (t - 0.40) * 0.49
        kick_pose = normalize_root(read_pose(kick, source_time), rotation)
        weight = min(1, t / 0.17, (1 - t) / 0.30)
        return blend(idle_pose, kick_pose, weight * weight * (3 - 2 * weight))

    sources.append(bake("BB_LowKick", 21, sample_kick, skeleton))
    sources.append(f"{BASE}/Anims/Unarmed/Attack/MM_Attack_02")
    return sources


def keep_recovery_above_floor(clip):
    clip.set_editor_property("enable_root_motion", False)
    clip.set_editor_property("force_root_lock", False)
    frame_count = 1 + round(clip.get_play_length() * 30)
    options = unreal.AnimPoseEvaluationOptions()
    clearances = {"pelvis": 18, "spine_01": 13, "spine_02": 13, "head": 11,
                  "foot_l": 2, "foot_r": 2, "hand_l": 4, "hand_r": 4}
    offsets, tracks = [], []
    for frame in range(frame_count):
        pose = poses.get_anim_pose_at_frame(clip, frame, options)
        bones = {str(name) for name in poses.get_bone_names(pose)}
        offsets.append(max([0] + [
            limit - poses.get_bone_pose(pose, name, unreal.AnimPoseSpaces.WORLD).translation.z
            for name, limit in clearances.items() if name in bones
        ]))
        tracks.append(poses.get_bone_pose(pose, "root"))
    # Look one frame ahead and behind so the floor correction eases into contact.
    positions = [
        pose.translation + unreal.Vector(0, 0, max(
            offsets[i], (offsets[max(0, i - 1)] + offsets[min(frame_count - 1, i + 1)]) * 0.5
        )) for i, pose in enumerate(tracks)
    ]
    controller = clip.get_editor_property("controller")
    if not controller.set_bone_track_keys("root", positions, [pose.rotation for pose in tracks],
                                          [pose.scale3d for pose in tracks], False):
        raise RuntimeError(f"Could not correct floor clearance for {clip.get_path_name()}")
    unreal.log(f"BACKYARD_FLOOR_CLEARANCE {clip.get_path_name()} Lift={max(offsets):.1f}cm")


def retarget(sources, name, mesh_path):
    folder = f"{FIGHTERS}/{name}"
    mesh = load(mesh_path)
    output = f"{folder}/Combat"
    operation = unreal.IKRetargetBatchOperationInputs(
        assets_to_retarget=[assets.find_asset_data(path) for path in sources],
        source_mesh=load(f"{BASE}/Meshes/SKM_Manny_Simple"),
        target_mesh=mesh,
        ik_retarget_asset=load(f"{folder}/RTG_Prototype_{name}"),
        target_path=output,
        overwrite_existing_files=True,
    )
    unreal.IKRetargetBatchOperation.run_batch_retarget(operation)
    for source in sources:
        clip = load(f"{output}/{source.rsplit('/', 1)[-1]}")
        if clip.get_name() in ("BB_Knockdown", "BB_GetUp"):
            keep_recovery_above_floor(clip)
        if clip.get_editor_property("skeleton") != mesh.get_editor_property("skeleton") or not assets.save_loaded_asset(clip):
            raise RuntimeError(f"Invalid retargeted clip {clip.get_path_name()}")
    unreal.log(f"BACKYARD_COMBAT_RETARGET_READY {name}")


def contact_sound(name, blocked):
    project = Path(unreal.Paths.project_dir()).resolve()
    output = project / "ArtSource" / "Audio" / f"{name}.wav"
    output.parent.mkdir(parents=True, exist_ok=True)
    rng = random.Random(281 if blocked else 319)
    rate = 44100
    samples = []
    noise = 0
    for index in range(int(rate * 0.18)):
        t = index / rate
        raw = rng.uniform(-1, 1)
        noise = noise * 0.78 + raw * 0.22
        rise = min(1, t / 0.0018)
        fundamental = (175 if blocked else 95) - t * 230
        body = math.sin(2 * math.pi * fundamental * t) * math.exp(-t * (64 if blocked else 35))
        crack = (raw * 0.42 + noise * 0.36) * math.exp(-t * (140 if blocked else 90))
        value = rise * (body * (0.27 if blocked else 0.58) + crack)
        samples.append(int(max(-1, min(1, value)) * 32767))
    with wave.open(str(output), "wb") as file:
        file.setparams((1, 2, rate, 0, "NONE", "not compressed"))
        file.writeframes(struct.pack(f"<{len(samples)}h", *samples))
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(output))
    task.set_editor_property("destination_path", "/Game/Audio/Combat")
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", False)
    task.set_editor_property("save", True)
    if not assets.does_asset_exist(f"/Game/Audio/Combat/{name}"):
        tools.import_asset_tasks([task])
    load(f"/Game/Audio/Combat/{name}")


def build(guard_only=False):
    source = build_source_clips(guard_only)
    for name, mesh in ROSTER:
        if not guard_only:
            retarget_locomotion(name, mesh)
        retarget(source, name, mesh)
    if not guard_only:
        contact_sound("SW_Impact", False)
        contact_sound("SW_GuardImpact", True)
    unreal.log("BACKYARD_COMBAT_ASSETS_READY")


if __name__ == "__main__":
    build()
