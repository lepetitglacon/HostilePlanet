# -*- coding: utf-8 -*-
"""
Generateur de mob quadrupede (type Hog / Satisfactory) pret pour UE5.
-----------------------------------------------------------------------
A lancer dans Blender :
    - Ouvre Blender (>= 3.6, teste aussi 4.x)
    - Onglet "Scripting" -> Ouvrir ce fichier -> "Run Script" (Alt+P)
    OU en ligne de commande (depuis la racine du mod, Mods/HostilePlanet/) :
        blender --python docs/blender_satisfactory_mob.py

Ce que le script cree :
    - Une armature "SK_Mob_Quadruped_Armature" avec un os "root" a l'origine
      (obligatoire pour le root motion UE5), colonne, cou, tete, queue et 4 pattes.
    - Un mesh placeholder "SK_Mob_Quadruped" en primitives, skinne rigidement
      sur les bons os (weights propres, pas d'auto-weight foireux).
    - Convention de nommage et orientation compatibles export FBX -> UE5.

Echelle : construit en metres reels (~1.4 m de long). Voir EXPORT en bas.
Convention monde : +Y = avant (le museau regarde +Y), +Z = haut, +X = cote gauche.
"""

import bpy
import bmesh
from mathutils import Vector

# ----------------------------------------------------------------------------
# 0. Nettoyage de la scene (repart propre)
# ----------------------------------------------------------------------------
def clean_scene():
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.object.delete(use_global=False)
    for block in (bpy.data.meshes, bpy.data.armatures, bpy.data.materials):
        for item in list(block):
            if item.users == 0:
                block.remove(item)


# ----------------------------------------------------------------------------
# 1. Definition du squelette
#    Chaque os : nom -> (tete, queue, parent)
#    Positions en metres. Symetrie _l / _r geree plus bas.
# ----------------------------------------------------------------------------
# Os centraux (colonne / tete / queue)
CENTER_BONES = [
    # nom            tete (x,y,z)          queue (x,y,z)         parent
    ("root",        (0.0, -0.45, 0.0),   (0.0, -0.25, 0.0),    None),
    ("pelvis",      (0.0, -0.45, 0.60),  (0.0, -0.20, 0.62),   "root"),
    ("spine_01",    (0.0, -0.20, 0.62),  (0.0,  0.10, 0.64),   "pelvis"),
    ("spine_02",    (0.0,  0.10, 0.64),  (0.0,  0.35, 0.63),   "spine_01"),
    ("neck_01",     (0.0,  0.35, 0.63),  (0.0,  0.55, 0.72),   "spine_02"),
    ("head",        (0.0,  0.55, 0.72),  (0.0,  0.80, 0.74),   "neck_01"),
    ("jaw",         (0.0,  0.70, 0.68),  (0.0,  0.86, 0.66),   "head"),
    ("tail_01",     (0.0, -0.45, 0.60),  (0.0, -0.68, 0.54),   "pelvis"),
    ("tail_02",     (0.0, -0.68, 0.54),  (0.0, -0.88, 0.46),   "tail_01"),
    ("tail_03",     (0.0, -0.88, 0.46),  (0.0, -1.05, 0.36),   "tail_02"),
]

# Une patte = 3 os (cuisse, tibia, pied). On la definit cote GAUCHE (+X)
# puis on la miroite en _r. front = avant, back = arriere.
def leg_bones(side_sign, y_hip, tag, parent):
    """side_sign: +1 (left/_l) ou -1 (right/_r). Retourne la liste d'os."""
    x = 0.22 * side_sign
    suffix = "_l" if side_sign > 0 else "_r"
    return [
        (f"thigh_{tag}{suffix}", (x, y_hip, 0.58),  (x, y_hip + 0.02, 0.34), parent),
        (f"shin_{tag}{suffix}",  (x, y_hip + 0.02, 0.34), (x, y_hip + 0.06, 0.13), f"thigh_{tag}{suffix}"),
        (f"foot_{tag}{suffix}",  (x, y_hip + 0.06, 0.13), (x, y_hip + 0.16, 0.0),  f"shin_{tag}{suffix}"),
    ]

# Pattes avant accrochees au thorax (spine_02), pattes arriere au bassin (pelvis)
ALL_BONES = list(CENTER_BONES)
ALL_BONES += leg_bones(+1, 0.30, "front", "spine_02")
ALL_BONES += leg_bones(-1, 0.30, "front", "spine_02")
ALL_BONES += leg_bones(+1, -0.40, "back", "pelvis")
ALL_BONES += leg_bones(-1, -0.40, "back", "pelvis")


def build_armature():
    arm_data = bpy.data.armatures.new("SK_Mob_Quadruped_Armature")
    arm_obj = bpy.data.objects.new("SK_Mob_Quadruped_Armature", arm_data)
    bpy.context.collection.objects.link(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj

    bpy.ops.object.mode_set(mode='EDIT')
    ebones = arm_data.edit_bones

    created = {}
    for name, head, tail, parent in ALL_BONES:
        b = ebones.new(name)
        b.head = Vector(head)
        b.tail = Vector(tail)
        b.use_connect = False
        created[name] = b

    # Parentage (2e passe, tous les os existent maintenant)
    for name, head, tail, parent in ALL_BONES:
        if parent:
            created[name].parent = created[parent]

    bpy.ops.object.mode_set(mode='OBJECT')
    return arm_obj


# ----------------------------------------------------------------------------
# 2. Mesh placeholder : une "capsule-box" par os, skinnee rigidement.
# ----------------------------------------------------------------------------
# nom_du_groupe -> (tete, queue, rayon)  pour construire un volume autour de l'os
def box_between(bm, p0, p1, radius):
    """Ajoute au bmesh une boite orientee entre p0 et p1, retourne ses verts."""
    p0, p1 = Vector(p0), Vector(p1)
    axis = (p1 - p0)
    length = axis.length
    if length < 1e-6:
        axis = Vector((0, 0, 1)); length = 1e-3
    axis.normalize()
    # base orthonormee
    up = Vector((0, 0, 1))
    if abs(axis.dot(up)) > 0.95:
        up = Vector((0, 1, 0))
    right = axis.cross(up).normalized()
    up = right.cross(axis).normalized()
    verts = []
    for t in (0.0, 1.0):
        center = p0 + axis * (length * t)
        for sx in (-1, 1):
            for sy in (-1, 1):
                v = center + right * (radius * sx) + up * (radius * sy)
                verts.append(bm.verts.new(v))
    # faces de la boite (indices dans verts: 0-3 base, 4-7 sommet)
    faces = [
        (0, 1, 3, 2), (4, 6, 7, 5),
        (0, 2, 6, 4), (1, 5, 7, 3),
        (0, 4, 5, 1), (2, 3, 7, 6),
    ]
    for f in faces:
        bm.faces.new([verts[i] for i in f])
    return verts


# Volumes du corps : chaque entree cree une boite affectee a 100% a un os.
BODY_PARTS = [
    # os cible        tete                 queue                rayon
    ("pelvis",   (0.0, -0.45, 0.60), (0.0, -0.20, 0.62), 0.20),
    ("spine_01", (0.0, -0.20, 0.62), (0.0,  0.10, 0.64), 0.21),
    ("spine_02", (0.0,  0.10, 0.64), (0.0,  0.35, 0.63), 0.20),
    ("neck_01",  (0.0,  0.35, 0.63), (0.0,  0.55, 0.72), 0.13),
    ("head",     (0.0,  0.55, 0.72), (0.0,  0.80, 0.74), 0.14),
    ("jaw",      (0.0,  0.70, 0.66), (0.0,  0.86, 0.64), 0.08),
    ("tail_01",  (0.0, -0.45, 0.60), (0.0, -0.68, 0.54), 0.09),
    ("tail_02",  (0.0, -0.68, 0.54), (0.0, -0.88, 0.46), 0.07),
    ("tail_03",  (0.0, -0.88, 0.46), (0.0, -1.05, 0.36), 0.05),
]

def leg_parts(side_sign, y_hip, tag):
    x = 0.22 * side_sign
    suffix = "_l" if side_sign > 0 else "_r"
    return [
        (f"thigh_{tag}{suffix}", (x, y_hip, 0.58),        (x, y_hip + 0.02, 0.34), 0.09),
        (f"shin_{tag}{suffix}",  (x, y_hip + 0.02, 0.34), (x, y_hip + 0.06, 0.13), 0.06),
        (f"foot_{tag}{suffix}",  (x, y_hip + 0.06, 0.13), (x, y_hip + 0.16, 0.0),  0.05),
    ]

BODY_PARTS += leg_parts(+1, 0.30, "front")
BODY_PARTS += leg_parts(-1, 0.30, "front")
BODY_PARTS += leg_parts(+1, -0.40, "back")
BODY_PARTS += leg_parts(-1, -0.40, "back")


def build_mesh(arm_obj):
    mesh = bpy.data.meshes.new("SK_Mob_Quadruped")
    obj = bpy.data.objects.new("SK_Mob_Quadruped", mesh)
    bpy.context.collection.objects.link(obj)

    bm = bmesh.new()
    # On retient quels verts appartiennent a quel os
    vert_groups = {}   # nom_os -> liste d'index de verts
    for bone_name, p0, p1, radius in BODY_PARTS:
        start = len(bm.verts)
        box_between(bm, p0, p1, radius)
        bm.verts.ensure_lookup_table()
        idxs = list(range(start, len(bm.verts)))
        vert_groups.setdefault(bone_name, []).extend(idxs)

    bm.normal_update()
    bm.to_mesh(mesh)
    bm.free()

    # Vertex groups + skin rigide (weight 1.0 sur l'os correspondant)
    for bone_name, idxs in vert_groups.items():
        vg = obj.vertex_groups.new(name=bone_name)
        vg.add(idxs, 1.0, 'REPLACE')

    # Modifier Armature + parentage
    mod = obj.modifiers.new(name="Armature", type='ARMATURE')
    mod.object = arm_obj
    obj.parent = arm_obj

    # Matiere placeholder
    mat = bpy.data.materials.new("M_Mob_Placeholder")
    mat.diffuse_color = (0.55, 0.35, 0.25, 1.0)
    mesh.materials.append(mat)

    # Lissage doux
    for poly in mesh.polygons:
        poly.use_smooth = False
    return obj


# ----------------------------------------------------------------------------
# 3. Execution
# ----------------------------------------------------------------------------
def main():
    clean_scene()
    arm = build_armature()
    mesh = build_mesh(arm)

    # Selection finale : mesh + armature actifs, pret a l'export
    bpy.ops.object.select_all(action='DESELECT')
    mesh.select_set(True)
    arm.select_set(True)
    bpy.context.view_layer.objects.active = arm
    print("[OK] Mob quadrupede genere : armature + mesh skinne pret pour UE5.")

main()

# ============================================================================
# EXPORT FBX -> UE5
# ----------------------------------------------------------------------------
# Skeletal mesh (armature + mesh skinne) : ce mob a une armature, docs/blender_export_fbx.py
# (generique, meshes seuls) ne convient pas tel quel. Exporte a la main via File > Export > FBX :
#   - Selected Objects : COCHE (armature + mesh selectionnes)
#   - Object Types     : Armature + Mesh uniquement
#   - Transform: Scale = 1.00, Apply Scalings = "All Local", Forward = "-Z Forward", Up = "Y Up",
#     Apply Unit : COCHE, Apply Transform : DECOCHE
#     /!\ PAS "FBX All" : ce reglage range le facteur metres->centimetres dans l'en-tete du
#     FBX (UnitScaleFactor=100) au lieu de l'appliquer aux coordonnees. UE5 ignore cet
#     en-tete et lit les valeurs brutes -> le mob arrive 100x trop petit (2 cm au lieu de
#     2 m). "All Local" applique le facteur a la geometrie, ce que UE attend.
#     /!\ "Apply Transform" (bake_space_transform) casse les armatures a l'import : le
#     laisser DECOCHE sur un skeletal mesh, l'orientation est portee par Forward/Up.
#   - Armature: Add Leaf Bones DECOCHE (evite les os "_end" parasites), Primary Bone Axis = Y,
#     Secondary Bone Axis = X
#   - Bake Animation : DECOCHE tant que tu n'as pas d'anim
#
# Import dans UE5 :
#   - Import as Skeletal Mesh : COCHE
#   - Skeleton : None (cree un nouveau squelette la 1ere fois)
#   - Import Mesh + Import Normals
#   - L'os "root" sert de racine pour le root motion.
#
# Pour un buildable SANS armature (statique, meme si construit/retouche a la main), c'est
# docs/blender_export_fbx.py qu'il faut utiliser -- voir sa docstring.
# ============================================================================
