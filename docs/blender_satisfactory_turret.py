# -*- coding: utf-8 -*-
"""
Generateur de TOURELLE constructible (base + tete pivotante + canon) pret pour UE5.
-----------------------------------------------------------------------------------
A lancer dans Blender :
    - Ouvre Blender (>= 3.6, teste aussi 4.x)
    - Onglet "Scripting" -> Ouvrir ce fichier -> "Run Script" (Alt+P)
    OU en ligne de commande (depuis la racine du mod, Mods/HostilePlanet/) :
        blender --python docs/blender_satisfactory_turret.py

POURQUOI 3 OBJETS SEPARES (et pas un skeletal mesh) :
    La visee est faite EN C++ en pivotant des composants (code-first, zero Anim Blueprint,
    zero squelette). Il faut donc que chaque piece mobile soit un mesh independant, et
    surtout que son ORIGINE soit EXACTEMENT sur son axe de rotation (son pivot). C'est ce
    que ce script garantit :
      - SM_Turret_Base   : fixe. Origine au sol, au centre de l'empreinte. Recoit les tapis.
      - SM_Turret_Yaw    : tete. Origine SUR l'axe vertical de rotation (pivote autour de Z).
      - SM_Turret_Barrel : canon. Origine SUR l'axe de tourillon (bascule autour de Y).
    Plus un empty "SOCKET_Muzzle" au bout du canon : a l'import FBX, Unreal en fait
    automatiquement un socket "Muzzle" sur le static mesh (prefixe SOCKET_ reconnu par UE).
    Le C++ tire depuis ce socket s'il existe, sinon il estime le bout du canon par les bounds.

CONVENTION (identique au reste du mod / au code de tir et des connecteurs) :
    +X = AVANT (le canon pointe vers +X), +Z = HAUT, unites en metres reels.
    Empreinte calee sur le Constructor : ~8 m (X) x ~9.5 m (Y). Ajuste CONSTRUCTOR_X/Y
    ci-dessous si tu lis une autre valeur dans mClearanceData de Build_ConstructorMk1.

EXPORT (voir docs/sml-dev-docs/pages/Modeling/setup.md, MAIS voir la note d'echelle ci-dessous) :
    Scene > Units : Metric, Unit Scale = 1.0 (defaut ; le script le regle deja). On MODELISE en
    metres (un objet "8" = 8 m) et l'exporteur FBX convertit tout seul metres -> cm pour UE.
    NE PAS mettre Unit Scale = 0.01 (conseil obsolete de la vieille doc UE 4.22) : ca retrecit le
    mesh d'un facteur ~100 en jeu. Aucun scale manuel a appliquer ni dans Blender ni dans le BP.
    Selectionne les 3 meshes (+ l'empty du socket) et File > Export > FBX :
      - Include > Selected Objects = true ; Object Types : Mesh (+ Empty pour le socket)
      - Geometry > Smoothing = Face ; preset UE5
    Import UE : Static Mesh (PAS Skeletal), Convert Scene coche, Import Normals,
    Material Import Method = Do Not Create Materials, dans Content/HostilePlanet/Buildables/Turret/.
    Assigne ensuite MI_Factory_Base_01 (/Game/FactoryGame/-Shared/Material) sur chaque mesh.
"""

import bpy
import bmesh
import os
from mathutils import Vector

# ----------------------------------------------------------------------------
# Export automatique : passe a True et relance le script -> ecrit les 3 FBX.
# ----------------------------------------------------------------------------
EXPORT_FBX = False                       # True = genere ET exporte les FBX
EXPORT_DIR = ""                          # "" = dossier "fbx/" a cote de ce script

# ----------------------------------------------------------------------------
# Dimensions (metres). Cale la base sur le Constructor.
# ----------------------------------------------------------------------------
CONSTRUCTOR_X = 8.0    # profondeur (avant/arriere), sens des tapis
CONSTRUCTOR_Y = 9.5    # largeur
BASE_HEIGHT   = 2.0    # hauteur du corps de la base (le socle qui recoit les tapis)

YAW_SIZE      = 3.0    # cote de la tete pivotante (boitier carre)
YAW_HEIGHT    = 1.6    # hauteur de la tete
TRUNNION_Z    = 1.0    # hauteur de l'axe de tourillon AU-DESSUS du sommet de la base

BARREL_LEN    = 4.5    # longueur du canon (part du pivot vers +X)
BARREL_RADIUS = 0.35   # rayon du canon


# ----------------------------------------------------------------------------
# Utilitaires
# ----------------------------------------------------------------------------
def clean_scene():
    """Repart d'une scene vide (objets + datablocks orphelins)."""
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.object.delete(use_global=False)
    for block in (bpy.data.meshes, bpy.data.objects, bpy.data.materials):
        for item in list(block):
            if item.users == 0:
                block.remove(item)


def set_metric_units():
    """Metric + Unit Scale 1.0 (defaut) : on modelise en METRES et l'export FBX convertit m -> cm tout
    seul (apply_unit_scale). NE PAS mettre 0.01 : ca rentre le mesh ~100x trop petit en jeu."""
    scene = bpy.context.scene
    scene.unit_settings.system = 'METRIC'
    scene.unit_settings.scale_length = 1.0


def set_origin_to(obj, world_pivot):
    """Place l'ORIGINE de l'objet exactement sur `world_pivot` (le pivot de rotation)."""
    cursor = bpy.context.scene.cursor
    saved = cursor.location.copy()
    cursor.location = Vector(world_pivot)
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.origin_set(type='ORIGIN_CURSOR')
    cursor.location = saved


def apply_rotation_scale(obj):
    """Fige rotation + echelle (l'origine, elle, ne bouge pas) : indispensable avant export UE."""
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)


def add_box(name, size_xyz, center_z):
    """Cree une caisse (size_xyz en metres) centree en (0,0,center_z)."""
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=(0.0, 0.0, center_z))
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = (size_xyz[0], size_xyz[1], size_xyz[2])
    apply_rotation_scale(obj)
    return obj


def add_cylinder_x(name, radius, length, base_x, axis_z):
    """
    Cree un cylindre couche le long de +X (le canon), demarrant a base_x et long de `length`,
    a la hauteur axis_z. Depth par defaut sur Z -> on tourne de 90 deg autour de Y pour pointer +X.
    """
    bpy.ops.mesh.primitive_cylinder_add(radius=radius, depth=length, location=(0, 0, 0), vertices=16)
    obj = bpy.context.active_object
    obj.name = name
    obj.rotation_euler = (0.0, 1.5707963, 0.0)      # +Z depth -> +X
    apply_rotation_scale(obj)                        # fige la rotation
    obj.location = (base_x + length * 0.5, 0.0, axis_z)  # centre du canon
    apply_rotation_scale(obj)
    return obj


def add_socket_empty(name, world_loc, parent):
    """Empty 'SOCKET_<name>' -> devient un socket static mesh a l'import UE (bout du canon)."""
    bpy.ops.object.empty_add(type='ARROWS', location=world_loc, radius=0.3)
    e = bpy.context.active_object
    e.name = "SOCKET_" + name
    e.parent = parent
    e.matrix_parent_inverse = parent.matrix_world.inverted()
    return e


# ----------------------------------------------------------------------------
# Construction
# ----------------------------------------------------------------------------
def build():
    clean_scene()
    set_metric_units()

    base_top = BASE_HEIGHT
    trunnion_z = base_top + TRUNNION_Z   # hauteur monde de l'axe de tourillon (pitch)

    # --- BASE : socle fixe, origine au sol au centre de l'empreinte. -------------------------
    base = add_box("SM_Turret_Base", (CONSTRUCTOR_X, CONSTRUCTOR_Y, BASE_HEIGHT), BASE_HEIGHT * 0.5)
    set_origin_to(base, (0.0, 0.0, 0.0))

    # --- YAW : tete pivotante. Origine SUR l'axe vertical, au sommet de la base. -------------
    #     (pivote autour de Z -> direction). Le boitier est pose au-dessus de la base.
    yaw = add_box("SM_Turret_Yaw", (YAW_SIZE, YAW_SIZE, YAW_HEIGHT), base_top + YAW_HEIGHT * 0.5)
    set_origin_to(yaw, (0.0, 0.0, base_top))

    # --- BARREL : canon. Origine SUR l'axe de tourillon (bascule autour de Y). ---------------
    #     Part du pivot vers +X. Le socket Muzzle est a son extremite.
    barrel = add_cylinder_x("SM_Turret_Barrel", BARREL_RADIUS, BARREL_LEN, base_x=0.0, axis_z=trunnion_z)
    set_origin_to(barrel, (0.0, 0.0, trunnion_z))
    add_socket_empty("Muzzle", (BARREL_LEN, 0.0, trunnion_z), parent=barrel)

    # Parentage logique (pratique dans Blender ; en jeu la hierarchie est refaite en C++).
    yaw.parent = base
    yaw.matrix_parent_inverse = base.matrix_world.inverted()
    barrel.parent = yaw
    barrel.matrix_parent_inverse = yaw.matrix_world.inverted()

    # Selection prete pour l'export.
    bpy.ops.object.select_all(action='DESELECT')
    for o in (base, yaw, barrel):
        o.select_set(True)
    bpy.context.view_layer.objects.active = base

    print("[HP] Tourelle generee : SM_Turret_Base / SM_Turret_Yaw / SM_Turret_Barrel (+ SOCKET_Muzzle).")
    print("[HP] Origines = pivots. Canon vers +X, haut = +Z. Pret pour export FBX -> UE5.")
    return base, yaw, barrel


# ----------------------------------------------------------------------------
# Export FBX (une piece = un fichier)
# ----------------------------------------------------------------------------
def resolve_export_dir():
    """Dossier de sortie des FBX. Par defaut : 'fbx/' a cote de ce script."""
    if EXPORT_DIR:
        out = EXPORT_DIR
    else:
        try:
            here = os.path.dirname(os.path.abspath(__file__))
        except NameError:                        # __file__ absent (rare) -> chemin du .blend
            here = os.path.dirname(bpy.data.filepath) or os.path.expanduser("~")
        out = os.path.join(here, "fbx")
    os.makedirs(out, exist_ok=True)
    return out


def export_one(obj, filepath, extras=()):
    """
    Exporte UN objet en FBX avec son PIVOT au bon endroit.

    LE PIEGE A EVITER : Unreal place le pivot du static mesh au ZERO du monde du FBX, PAS a
    l'origine de l'objet Blender. Si on exporte l'objet la ou il est empile (tete a z=2 m, etc.),
    le pivot en jeu se retrouve decale et la tourelle vise de travers.
    La parade : on detache la piece de son parent (en gardant sa forme) et on amene son origine
    (qui EST deja le pivot) pile sur le zero monde avant d'exporter. UE importe alors le pivot
    exactement la ou on l'a modelise. `extras` = objets a inclure aussi (l'empty du socket).
    """
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    if obj.parent:
        bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
    obj.location = (0.0, 0.0, 0.0)               # origine (= pivot) sur le zero monde ; l'enfant socket suit

    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    for e in extras:
        e.select_set(True)
    bpy.context.view_layer.objects.active = obj

    bpy.ops.export_scene.fbx(
        filepath=filepath,
        use_selection=True,
        object_types={'MESH', 'EMPTY'},          # EMPTY -> le SOCKET_Muzzle devient un socket UE
        mesh_smooth_type='FACE',
        add_leaf_bones=False,
        bake_anim=False,
        apply_unit_scale=True,
        use_custom_props=False,
    )
    print("[HP] Exporte : " + filepath)


def export_all(base, yaw, barrel):
    out = resolve_export_dir()
    # Le socket est enfant du canon : on l'inclut dans l'export du canon.
    socket = next((c for c in barrel.children if c.name.startswith("SOCKET_")), None)
    extras = (socket,) if socket else ()
    # Le canon EN PREMIER (avant de casser le parentage yaw->barrel), puis yaw, puis base.
    export_one(barrel, os.path.join(out, "SM_Turret_Barrel.fbx"), extras=extras)
    export_one(yaw, os.path.join(out, "SM_Turret_Yaw.fbx"))
    export_one(base, os.path.join(out, "SM_Turret_Base.fbx"))
    print("[HP] 3 FBX ecrits dans : " + out)


if __name__ == "__main__":
    base, yaw, barrel = build()
    if EXPORT_FBX:
        export_all(base, yaw, barrel)
