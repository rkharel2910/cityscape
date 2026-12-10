"""Export the supplied Blender scenes as portable, packed glTF binary assets."""

from pathlib import Path

import bpy


MODEL_DIR = Path(__file__).resolve().parent


def should_export(obj):
    name = obj.name.lower()
    return (
        obj.type in {"MESH", "CURVE", "SURFACE", "FONT"}
        and not obj.hide_render
        and not obj.hide_get()
        and not name.startswith("ctrl_")
        and "shadow" not in name
        and "catcher" not in name
        and name not in {"cube", "roof_bool"}
    )


def convert_curves():
    for obj in list(bpy.context.scene.objects):
        if obj.type != "CURVE" or not should_export(obj):
            continue
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.convert(target="MESH")
        obj.select_set(False)


for model_index in range(1, 6):
    source = MODEL_DIR / f"house_{model_index}.blend"
    destination = MODEL_DIR / f"house_{model_index}.glb"
    bpy.ops.wm.open_mainfile(filepath=str(source))
    convert_curves()

    bpy.ops.object.select_all(action="DESELECT")
    export_objects = [obj for obj in bpy.context.scene.objects if should_export(obj)]
    if not export_objects:
        raise RuntimeError(f"No visible house geometry to export from {source}")
    for obj in export_objects:
        obj.select_set(True)

    bpy.ops.export_scene.gltf(
        filepath=str(destination),
        export_format="GLB",
        use_selection=True,
        # Leave expensive source modifiers unevaluated for realtime use.
        export_apply=False,
    )
    print(f"Exported {source.name} -> {destination.name} ({len(export_objects)} objects)")
