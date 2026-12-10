"""Import the original Trapstar studio mark as a UI texture."""

from pathlib import Path

import unreal


source = Path(__file__).resolve().parents[1] / "ArtSource" / "UI" / "GrittyStudiosLogo.png"
task = unreal.AssetImportTask()
task.set_editor_property("filename", str(source))
task.set_editor_property("destination_path", "/Game/UI")
task.set_editor_property("automated", True)
task.set_editor_property("replace_existing", False)
tools = unreal.AssetToolsHelpers.get_asset_tools()
assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
path = "/Game/UI/GrittyStudiosLogo"
if not assets.does_asset_exist(path):
    tools.import_asset_tasks([task])
texture = assets.load_asset(path)
if not texture:
    raise RuntimeError(f"Could not import {source}")
texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
if not assets.save_loaded_asset(texture):
    raise RuntimeError(f"Could not save {path}")
unreal.log("BACKYARD_STUDIO_LOGO_READY")
