"""Author the construction-site layout. Run from an Unreal Editor Python session."""

from pathlib import Path
import random
import sys

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from BuildYard import actors, assets, edit_material, levels, matte, prop, tools


MAP_PATH = "/Game/Maps/ConstructionYard"
MATERIAL_PATH = "/Game/Yard/Construction"
rng = random.Random(109)


def weathered_surface(name, dark, pale, scale):
    path = f"{MATERIAL_PATH}/{name}"
    if assets.does_asset_exist(path):
        material = assets.load_asset(path)
        edit_material.delete_all_material_expressions(material)
    else:
        material = tools.create_asset(name, MATERIAL_PATH, unreal.Material, unreal.MaterialFactoryNew())
    noise = edit_material.create_material_expression(material, unreal.MaterialExpressionNoise, -510, 100)
    noise.set_editor_property("scale", scale)
    noise.set_editor_property("levels", 2)
    noise.set_editor_property("output_min", 0.0)
    noise.set_editor_property("output_max", 1.0)
    blend = edit_material.create_material_expression(
        material, unreal.MaterialExpressionLinearInterpolate, -160, 80
    )
    for index, (name, color) in enumerate((("A", dark), ("B", pale))):
        swatch = edit_material.create_material_expression(
            material, unreal.MaterialExpressionConstant3Vector, -530, index * 140 - 230
        )
        swatch.set_editor_property("constant", unreal.LinearColor(*color, 1))
        edit_material.connect_material_expressions(swatch, "", blend, name)
    edit_material.connect_material_expressions(noise, "", blend, "Alpha")
    edit_material.connect_material_property(blend, "", unreal.MaterialProperty.MP_BASE_COLOR)
    roughness = edit_material.create_material_expression(
        material, unreal.MaterialExpressionConstant, -170, 260
    )
    roughness.set_editor_property("r", 0.9)
    edit_material.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)
    edit_material.recompile_material(material)
    assets.save_loaded_asset(material)
    return material


def light_yard():
    sun = actors.spawn_actor_from_class(
        unreal.DirectionalLight, unreal.Vector(0, 0, 755), unreal.Rotator(0, -31, -119)
    )
    sun.set_actor_label("Low afternoon sun")
    sun.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    sun.light_component.set_editor_property("intensity", 1350.0)
    sun.light_component.set_editor_property("atmosphere_sun_light", True)
    sun.light_component.set_editor_property("light_source_angle", 2.6)

    actors.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector())
    ambient = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 360))
    ambient.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    ambient.light_component.set_editor_property("real_time_capture", True)
    ambient.light_component.set_editor_property("intensity", 1.15)

    exposure = actors.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector())
    exposure.set_editor_property("unbound", True)
    settings = exposure.get_editor_property("settings")
    settings.set_editor_property("override_auto_exposure_method", True)
    settings.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL)
    settings.set_editor_property("override_auto_exposure_apply_physical_camera_exposure", True)
    settings.set_editor_property("auto_exposure_apply_physical_camera_exposure", False)
    settings.set_editor_property("override_auto_exposure_bias", True)
    settings.set_editor_property("auto_exposure_bias", -7.6)
    exposure.set_editor_property("settings", settings)


def build():
    if assets.does_asset_exist(MAP_PATH):
        raise RuntimeError(f"The existing arena at {MAP_PATH} was preserved.")
    if not levels.new_level(MAP_PATH, False):
        raise RuntimeError(f"Could not create {MAP_PATH}.")

    cube = assets.load_asset("/Engine/BasicShapes/Cube")
    cylinder = assets.load_asset("/Engine/BasicShapes/Cylinder")
    grass = assets.load_asset("/Game/Yard/Materials/M_OliveGrass")
    hardpan = weathered_surface("M_WeatheredHardpan", (0.13, 0.092, 0.053), (0.25, 0.18, 0.108), 0.038)
    concrete = weathered_surface("M_PouredConcrete", (0.28, 0.253, 0.217), (0.43, 0.40, 0.35), 0.026)
    plywood = weathered_surface("M_WornPlywood", (0.18, 0.115, 0.059), (0.29, 0.195, 0.092), 0.044)
    mortar = matte("M_ConstructionMortar", (0.109, 0.119, 0.114))
    steel = matte("M_WeatheredSteel", (0.057, 0.081, 0.081), 0.66)
    oxide = matte("M_OxidePrimer", (0.274, 0.092, 0.033))
    chalk = matte("M_WornSafetyOrange", (0.68, 0.25, 0.058))

    prop("Packed earth", cube, (0, 0, -31.1), (5500, 5000, 60), hardpan, collision=True)
    prop("Poured fighting slab", cube, (0, 0, -20), (1450, 950, 40), concrete, collision=True)

    for x in (-481, 0, 481):
        prop(f"Slab control joint {x}", cube, (x, 0, 0.35), (0.65, 945, 0.23), mortar)
    for x in (-667, 667):
        prop(f"Weathered painted edge {x}", cube, (x, 0, 0.41), (4, 780, 0.15), chalk)

    # The front apron stays open for the shared camera and the full sparring floor.
    for index, (center, size) in enumerate((
        ((-723, 0, 180), (24, 955, 360)), ((723, 0, 180), (24, 955, 360)),
        ((0, -470, 180), (1450, 24, 360)), ((0, 470, 180), (1450, 24, 360)),
    )):
        boundary = prop(f"Arena boundary {index + 1}", cube, center, size, collision=True)
        boundary.set_actor_hidden_in_game(True)
        boundary.static_mesh_component.set_visibility(False, True)

    prop("Back footing", cube, (0, -703, 35), (1760, 460, 70), concrete)
    prop("Back wall foundation", cube, (0, -877, 266), (1760, 54, 428), mortar)
    for x in (-845, -468, -79, 310, 701, 845):
        prop(f"Concrete column {x}", cube, (x, -645, 305), (52, 67, 486), concrete)
    prop("Upper slab", cube, (-208, -740, 539), (1370, 339, 41), concrete)
    prop("Right lintel", cube, (634, -641, 507), (441, 75, 36), concrete)
    prop("Cinderblock knee wall", cube, (-239, -756, 113), (397, 48, 103), mortar)
    for row in range(4):
        for col in range(9):
            x = -416 + col * 40 + (row % 2) * 13
            prop(f"Block infill {row + 1}.{col + 1}", cube, (x, -730, 83 + 19 * row),
                 (37, 13, 16), concrete)
    for x in (-395, -270, -90, 11, 216, 493, 594):
        prop(f"Temporary steel shore {x}", cylinder, (x, -600, 303), (12, 12, 470), oxide)
        prop(f"Shore bearing plate {x}", cube, (x, -600, 73), (28, 27, 5), steel)
    for x in (-790, -656, 661, 788):
        prop(f"Upper exposed rebar {x}", cylinder, (x, -668, 597), (3.6, 3.6, 124), oxide,
             rotation=(rng.uniform(-9, 9), rng.uniform(-8, 8), 0))

    for x in (-940, 942):
        for y in range(-681, 531, 160):
            prop(f"Fence stake {x} {y}", cube, (x, y, 118), (9, 10, 236), steel)
        for y in range(-676, 489, 31):
            prop(f"Hoarding panel {x} {y}", cube, (x + 5, y, 89), (7, 30, rng.uniform(166, 182)),
                 plywood)
        for z in (35, 149):
            prop(f"Fence stringer {x} {z}", cube, (x, -91, z), (11, 1180, 7), steel)

    for index, (x, y, width) in enumerate(((-693, -532, 133), (589, -550, 174), (764, -506, 104))):
        for row in range(4):
            prop(f"Timber stack {index + 1}.{row + 1}", cube,
                 (x + rng.uniform(-8, 8), y + row * 3, 6 + row * 9),
                 (width, rng.uniform(42, 60), 8), plywood, rotation=(0, 0, rng.uniform(-5, 5)))
    for index in range(18):
        x = rng.choice((-1, 1)) * rng.uniform(520, 930)
        y = rng.uniform(-625, -489)
        prop(f"Slab fragments {index + 1}", cube, (x, y, rng.uniform(4, 10)),
             (rng.uniform(11, 42), rng.uniform(10, 41), rng.uniform(6, 15)), concrete,
             rotation=(rng.uniform(2, 32), rng.uniform(-15, 18), rng.uniform(0, 180)))
    for index in range(6):
        x = 432 + index * 26
        prop(f"Rebar stock {index + 1}", cylinder, (x, -533, 14), (3.6, 3.6, 160), oxide,
             rotation=(0, 90, 0))
    for x in (-779, 830):
        prop(f"Barrel {x}", cylinder, (x, -520, 49), (60, 60, 98), steel)
        for z in (17, 77):
            prop(f"Barrel rim {x} {z}", cylinder, (x, -520, z), (63, 63, 6), oxide)

    if grass:
        prop("Grass beyond the site", cube, (0, -1570, -24), (4000, 1350, 35), grass)
    for name, x, yaw in (("Corner A", -135, 0), ("Corner B", 135, 180)):
        start = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(x, 0, 97), unreal.Rotator(0, 0, yaw))
        start.set_actor_label(name)

    light_yard()
    if not levels.save_current_level():
        raise RuntimeError(f"Could not save {MAP_PATH}.")
    unreal.log("CONSTRUCTION_YARD_READY")


if __name__ == "__main__":
    build()
