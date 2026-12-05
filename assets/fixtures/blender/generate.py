"""Make two real GLB exports of one animated rig using Blender 4.5 LTS."""

import math
from pathlib import Path

import bpy
from mathutils import Quaternion


DIRECTORY = Path(__file__).resolve().parent
FPS = 30
JOINTS = ("Root", "Hinge", "Tip")


def make_rig():
    armature = bpy.data.armatures.new("Comparison armature")
    rig = bpy.data.objects.new("ComparisonRig", armature)
    bpy.context.collection.objects.link(rig)
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)

    bpy.ops.object.mode_set(mode="EDIT")
    parent = None
    for index, name in enumerate(JOINTS):
        bone = armature.edit_bones.new(name)
        bone.head = (0, 0, index * 0.55)
        bone.tail = (0, 0, (index + 1) * 0.55)
        bone.parent = parent
        parent = bone
    bpy.ops.object.mode_set(mode="OBJECT")
    return rig


def make_skin(rig):
    vertices = []
    faces = []
    for joint, width in enumerate((0.24, 0.17, 0.21)):
        floor = joint * 0.55 + 0.02
        ceiling = floor + 0.49
        start = len(vertices)
        vertices.extend([
            (-width, -0.16, floor), (width, -0.16, floor),
            (width, 0.16, floor), (-width, 0.16, floor),
            (-width, -0.16, ceiling), (width, -0.16, ceiling),
            (width, 0.16, ceiling), (-width, 0.16, ceiling),
        ])
        for face in [(3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4),
                     (2, 3, 7, 6), (3, 0, 4, 7), (1, 2, 6, 5)]:
            faces.append(tuple(start + vertex for vertex in face))

    mesh = bpy.data.meshes.new("Segment mesh")
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    surface = bpy.data.objects.new("Segmented arm", mesh)
    bpy.context.collection.objects.link(surface)
    surface.parent = rig
    modifier = surface.modifiers.new("Skin", "ARMATURE")
    modifier.object = rig

    colors = [(0.28, 0.45, 0.70, 1.0), (0.21, 0.67, 0.57, 1.0), (0.92, 0.57, 0.23, 1.0)]
    for index, name in enumerate(JOINTS):
        group = surface.vertex_groups.new(name=name)
        group.add(list(range(index * 8, (index + 1) * 8)), 1.0, "REPLACE")
        material = bpy.data.materials.new(name)
        material.use_nodes = True
        shader = material.node_tree.nodes.get("Principled BSDF")
        shader.inputs["Base Color"].default_value = colors[index]
        shader.inputs["Roughness"].default_value = 0.8
        mesh.materials.append(material)
        for face in mesh.polygons[index * 6:(index + 1) * 6]:
            face.material_index = index


def key_hinge(rig, edited):
    hinge = rig.pose.bones["Hinge"]
    hinge.rotation_mode = "QUATERNION"
    for frame in (0, FPS, 2 * FPS):
        changed = edited and frame >= FPS
        hinge.location = (0.02 if changed else 0.0, 0.0, 0.0)
        angle = math.radians(15) if changed else 0.0
        hinge.rotation_quaternion = Quaternion((0.0, 0.0, 1.0), angle)
        hinge.keyframe_insert("location", frame=frame, group="Hinge")
        hinge.keyframe_insert("rotation_quaternion", frame=frame, group="Hinge")

    action = rig.animation_data.action
    action.name = "Inspect"
    slot = rig.animation_data.action_slot
    curves = action.layers[0].strips[0].channelbag(slot).fcurves
    for curve in curves:
        for key in curve.keyframe_points:
            key.interpolation = "CONSTANT" if '"Hinge"' in curve.data_path else "LINEAR"


def export_scene(rig, filename, edited):
    key_hinge(rig, edited)
    bpy.context.scene.frame_set(0)
    bpy.ops.export_scene.gltf(
        filepath=str(DIRECTORY / filename),
        export_format="GLB",
        export_animations=True,
        export_animation_mode="ACTIONS",
        export_force_sampling=False,
        export_armature_object_remove=True,
    )


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.fps = FPS
    scene.frame_start = 0
    scene.frame_end = 2 * FPS
    rig = make_rig()
    make_skin(rig)
    root = rig.pose.bones["Root"]
    for frame, offset in [(0, 0.0), (2 * FPS, 0.24)]:
        root.location.x = offset
        root.keyframe_insert("location", frame=frame, group="Root")
    export_scene(rig, "Blender-A.glb", edited=False)
    export_scene(rig, "Blender-B.glb", edited=True)


if __name__ == "__main__":
    main()
