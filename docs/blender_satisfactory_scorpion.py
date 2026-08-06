# -*- coding: utf-8 -*-
r"""
Generateur de SCORPION riggé pret pour UE5 (mob HostilePlanet).
-----------------------------------------------------------------------
Meme philosophie que docs/blender_satisfactory_mob.py (quadrupede), mais
anatomie arachnide : prosoma + mesosoma + queue (metasoma) en arc, telson
avec dard, 2 pedipalpes a pince ouvrante, 8 pattes.

A lancer dans Blender :
    - Onglet "Scripting" -> Ouvrir ce fichier -> "Run Script" (Alt+P)
    - ou depuis la console Python :  exec(open("<chemin>/blender_satisfactory_scorpion.py").read())

/!\ Contrairement au script quadrupede, celui-ci NE VIDE PAS la scene :
    il ne supprime que ses propres objets (prefixe SK_Scorpion). Les Empty
    d'image de reference sont donc preserves.

Conventions (identiques au script quadrupede, cf. docs/Mob_Hierarchy_Guide.md) :
    - Unites METRIQUES, Unit Scale = 1.0, construit en metres reels.
    - +Y = AVANT (les pinces pointent vers +Y), +Z = haut, +X = cote GAUCHE (_l).
    - Un os "root" a l'origine exacte (0,0,0), obligatoire pour le root motion UE5.
    - Suffixes _l / _r pour tout ce qui est lateral (permet le mirroring d'anim).

Dimensions cibles : ~2.2 m de long, queue dressee culminant a ~1.4 m.
Voir la section EXPORT en bas du fichier.
"""

import bpy
import bmesh
import os
from math import cos, sin, pi
from mathutils import Vector

PREFIX = "SK_Scorpion"
MESH_NAME = PREFIX
ARM_NAME = PREFIX + "_Armature"

# Nombre de cotes des tubes. 8 = low poly lisible ; monter a 12 pour un rendu plus rond.
SIDES = 8

# Mettre a True pour ecrire docs/fbx/SK_Scorpion.fbx en fin de script.
# L'export est SCRIPTE volontairement : les reglages FBX d'un skeletal mesh sont
# nombreux et une seule case oubliee (Add Leaf Bones, Apply Unit...) casse l'import UE.
EXPORT_FBX = False

# Ou ecrire le FBX. Laisser "" pour la deduction automatique (voir resolve_fbx_dir).
# Le .blend vit dans assets/creatures/, HORS du depot du mod : on ne peut donc pas
# se contenter d'ecrire "a cote du .blend", le FBX doit atterrir dans le mod.
FBX_DIR = ""
FBX_DIR_DEFAUT = ("/home/esteban/SatisfactoryModding/SatisfactoryModLoader"
                  "/Mods/HostilePlanet/docs/fbx")


# ============================================================================
# 0. Nettoyage cible : on ne touche QUE nos objets, pas la reference
# ============================================================================
def clean_previous():
    """Supprime le mesh + l'armature generes par une execution precedente."""
    for obj in [o for o in bpy.data.objects if o.name.startswith(PREFIX)]:
        bpy.data.objects.remove(obj, do_unlink=True)
    for block in (bpy.data.meshes, bpy.data.armatures):
        for item in list(block):
            if item.name.startswith(PREFIX) and item.users == 0:
                block.remove(item)
    if bpy.context.object and bpy.context.object.mode != 'OBJECT':
        bpy.ops.object.mode_set(mode='OBJECT')


# ============================================================================
# 1. Definition du squelette
#    Chaque os : (nom, tete, queue, parent). Positions en metres.
# ============================================================================

# --- Corps central : root -> mesosoma (abdomen) -> prosoma (cephalothorax) ---
# Le scorpion est bas sur pattes : le dos du corps est a Z ~= 0.40.
CENTER_BONES = [
    # nom          tete (x,y,z)          queue (x,y,z)         parent
    ("root",      (0.00,  0.00, 0.00),  (0.00,  0.20, 0.00),  None),
    ("pelvis",    (0.00, -0.32, 0.36),  (0.00,  0.02, 0.38),  "root"),    # mesosoma arriere
    ("spine_01",  (0.00,  0.02, 0.38),  (0.00,  0.30, 0.38),  "pelvis"),  # mesosoma avant
    ("spine_02",  (0.00,  0.30, 0.37),  (0.00,  0.72, 0.34),  "spine_01"),# prosoma (porte pattes+pinces)
    ("head",      (0.00,  0.72, 0.34),  (0.00,  0.88, 0.30),  "spine_02"),# chelice res / avant du prosoma
]

# --- Queue (metasoma) : arc qui part du bas-arriere, monte, et se recourbe ---
# vers l'avant au-dessus du corps. Le dard pointe vers l'avant-bas.
TAIL_BONES = [
    ("tail_01",      (0.00, -0.35, 0.42),  (0.00, -0.52, 0.62),  "pelvis"),
    ("tail_02",      (0.00, -0.52, 0.62),  (0.00, -0.58, 0.88),  "tail_01"),
    ("tail_03",      (0.00, -0.58, 0.88),  (0.00, -0.50, 1.14),  "tail_02"),
    ("tail_04",      (0.00, -0.50, 1.14),  (0.00, -0.28, 1.32),  "tail_03"),
    ("tail_05",      (0.00, -0.28, 1.32),  (0.00,  0.00, 1.36),  "tail_04"),
    ("telson",       (0.00,  0.00, 1.36),  (0.00,  0.16, 1.22),  "tail_05"),  # bulbe a venin
    # Os terminal servant de point d'accroche pour le socket de tir UE
    # (cf. mProjectileFiringSocketName, Mob_Hierarchy_Guide.md 3.8).
    ("socket_venom", (0.00,  0.16, 1.22),  (0.00,  0.23, 1.15),  "telson"),
]


def pedipalp_bones(side_sign):
    """Une pince (pedipalpe) : 7 os. side_sign: +1 = gauche (_l), -1 = droite (_r).

    C'est la partie GAMEPLAY du scorpion (saisie, attaque, menace), donc elle est
    riggee finement -- une chaine complete coxa/femur/patella/manus + les DEUX
    doigts separes + un os de socket au creux de la pince.

    Anatomie reelle suivie : coxa -> femur -> patella ("coude") -> manus (la paume,
    qui porte le doigt fixe) -> doigt fixe + doigt mobile.

    Noter que le bras s'ecarte au coude puis REVIENT vers l'axe : les pinces se
    referment devant le corps au lieu de partir en V.
    """
    s = side_sign
    sfx = "_l" if s > 0 else "_r"
    return [
        # epaule : fait pivoter tout le bras (avancer / ecarter la pince)
        (f"pedipalp_coxa{sfx}",         (0.13 * s, 0.62, 0.34), (0.20 * s, 0.74, 0.33), "spine_02"),
        (f"pedipalp_femur{sfx}",        (0.20 * s, 0.74, 0.33), (0.31 * s, 0.96, 0.30), f"pedipalp_coxa{sfx}"),
        # patella = le coude ; c'est ici que le bras revient vers l'interieur
        (f"pedipalp_patella{sfx}",      (0.31 * s, 0.96, 0.30), (0.26 * s, 1.16, 0.27), f"pedipalp_femur{sfx}"),
        # manus = la paume seule (plus le doigt fixe !) -> rotation du poignet possible
        (f"claw_manus{sfx}",            (0.26 * s, 1.16, 0.270), (0.23 * s, 1.38, 0.275), f"pedipalp_patella{sfx}"),
        # Les DEUX doigts ont leur propre os : la pince s'ouvre, se ferme et se tord.
        # Leurs TETES sont posees de part et d'autre du bout de la manus, a ecart egal
        # de son axe : sinon un doigt semble demarrer au milieu de la paume et
        # l'articulation se tord de travers des qu'on anime.
        (f"claw_finger_fixed{sfx}",     (0.185 * s, 1.375, 0.265), (0.15 * s, 1.66, 0.235), f"claw_manus{sfx}"),
        # rest pose volontairement ENTROUVERTE : la pince peut se fermer ET s'ouvrir
        # en anim sans que les deux doigts s'interpenetrent.
        (f"claw_finger_move{sfx}",      (0.275 * s, 1.375, 0.285), (0.28 * s, 1.62, 0.300), f"claw_manus{sfx}"),
        # PAS d'os de "grip" ici : un socket UE se pose sur n'importe quel os avec un
        # offset, donc le point d'accroche d'un grab se cree cote Unreal sur
        # claw_manus. Un os sans geometrie ni animation ne ferait qu'alourdir le rig.
    ]


# --- 8 pattes : 4 paires accrochees au prosoma (spine_02) ---
# y_hip = position avant/arriere de la hanche, splay = ouverture (avant +, arriere -),
# x_end = ecartement du pied au sol. Les pattes avant pointent vers l'avant,
# les arriere vers l'arriere : silhouette arachnide.
LEG_SETUP = [
    # index, y_hip, splay, x_end
    (1, 0.62,  0.34, 0.44),
    (2, 0.50,  0.10, 0.50),
    (3, 0.40, -0.14, 0.54),
    (4, 0.30, -0.40, 0.60),
]


def leg_bones(idx, y_hip, splay, x_end, side_sign):
    """Une patte = femur (monte vers l'exterieur) + tibia + tarse (au sol)."""
    s = side_sign
    sfx = "_l" if s > 0 else "_r"
    tag = f"leg_{idx:02d}"
    x_mid = x_end * 0.85
    hip  = (0.16 * s, y_hip,               0.30)
    knee = (0.30 * s, y_hip + splay * 0.40, 0.42)   # genou plus HAUT que la hanche (arachnide)
    ankl = (x_mid * s, y_hip + splay * 0.80, 0.18)
    tip  = (x_end * s, y_hip + splay,        0.00)
    return [
        (f"{tag}_femur{sfx}",  hip,  knee, "spine_02"),
        (f"{tag}_tibia{sfx}",  knee, ankl, f"{tag}_femur{sfx}"),
        (f"{tag}_tarsus{sfx}", ankl, tip,  f"{tag}_tibia{sfx}"),
    ]


ALL_BONES = list(CENTER_BONES) + list(TAIL_BONES)
for _s in (+1, -1):
    ALL_BONES += pedipalp_bones(_s)
    for _idx, _y, _sp, _xe in LEG_SETUP:
        ALL_BONES += leg_bones(_idx, _y, _sp, _xe, _s)


def build_armature():
    arm_data = bpy.data.armatures.new(ARM_NAME)
    arm_obj = bpy.data.objects.new(ARM_NAME, arm_data)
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

    # Parentage en 2e passe (tous les os existent maintenant)
    for name, head, tail, parent in ALL_BONES:
        if parent:
            created[name].parent = created[parent]

    bpy.ops.object.mode_set(mode='OBJECT')
    arm_obj.show_in_front = True
    return arm_obj


# ============================================================================
# 2. Mesh : un tube conique par os, skinne rigidement (weight 1.0)
# ============================================================================
def tube_between(bm, p0, p1, r0, r1, sides=SIDES, flatten=1.0):
    """Tube ferme entre p0 et p1, rayon r0 -> r1.

    `flatten` ecrase le tube dans l'axe vertical local (1.0 = rond,
    0.6 = section ovale aplatie -> utilise pour le corps du scorpion).
    Retourne la liste des verts crees.
    """
    p0, p1 = Vector(p0), Vector(p1)
    axis = p1 - p0
    length = axis.length
    if length < 1e-6:
        axis = Vector((0, 0, 1))
        length = 1e-3
    axis = axis.normalized()

    # Base orthonormee : `up` reste au plus proche du Z monde,
    # pour que `flatten` aplatisse bien dans le plan vertical.
    ref = Vector((0, 0, 1))
    if abs(axis.dot(ref)) > 0.95:
        ref = Vector((0, 1, 0))
    right = axis.cross(ref).normalized()
    up = right.cross(axis).normalized()

    rings = []
    for t, r in ((0.0, r0), (1.0, r1)):
        center = p0 + axis * (length * t)
        ring = []
        for i in range(sides):
            a = 2.0 * pi * i / sides
            v = center + right * (r * cos(a)) + up * (r * flatten * sin(a))
            ring.append(bm.verts.new(v))
        rings.append(ring)

    r0v, r1v = rings
    for i in range(sides):
        j = (i + 1) % sides
        try:
            bm.faces.new((r0v[i], r0v[j], r1v[j], r1v[i]))
        except ValueError:
            pass  # face dupliquee : on ignore
    # Bouchons
    for ring in (list(reversed(r0v)), r1v):
        try:
            bm.faces.new(ring)
        except ValueError:
            pass
    return r0v + r1v


# --- Volumes du corps : (os cible, p0, p1, r0, r1, flatten) ---
BODY_PARTS = [
    # Mesosoma (abdomen) : LARGE et bien aplati -- rayon fort + flatten faible,
    # sinon le corps lit comme un tube au lieu d'une carapace.
    ("pelvis",   (0.00, -0.36, 0.36), (0.00,  0.02, 0.38), 0.165, 0.245, 0.50),
    ("spine_01", (0.00,  0.02, 0.38), (0.00,  0.30, 0.38), 0.245, 0.260, 0.50),
    # Prosoma (cephalothorax) : le plus large, porte pattes + pinces
    ("spine_02", (0.00,  0.30, 0.37), (0.00,  0.72, 0.34), 0.260, 0.180, 0.48),
    ("head",     (0.00,  0.72, 0.34), (0.00,  0.86, 0.31), 0.180, 0.090, 0.50),
    # Queue : nettement PLUS FINE que le corps -- c'est ce contraste qui
    # fait lire la silhouette de scorpion.
    ("tail_01",      (0.00, -0.35, 0.42), (0.00, -0.52, 0.62), 0.105, 0.098, 1.0),
    ("tail_02",      (0.00, -0.52, 0.62), (0.00, -0.58, 0.88), 0.098, 0.090, 1.0),
    ("tail_03",      (0.00, -0.58, 0.88), (0.00, -0.50, 1.14), 0.090, 0.081, 1.0),
    ("tail_04",      (0.00, -0.50, 1.14), (0.00, -0.28, 1.32), 0.081, 0.073, 1.0),
    ("tail_05",      (0.00, -0.28, 1.32), (0.00,  0.00, 1.36), 0.073, 0.066, 1.0),
    ("telson",       (0.00,  0.00, 1.36), (0.00,  0.16, 1.22), 0.085, 0.038, 1.0),  # bulbe a venin
    ("socket_venom", (0.00,  0.16, 1.22), (0.00,  0.23, 1.15), 0.030, 0.005, 1.0),  # dard
]


def pedipalp_parts(side_sign):
    s = side_sign
    sfx = "_l" if s > 0 else "_r"
    return [
        (f"pedipalp_coxa{sfx}",     (0.13 * s, 0.62, 0.34), (0.20 * s, 0.74, 0.33), 0.075, 0.080, 1.0),
        (f"pedipalp_femur{sfx}",    (0.20 * s, 0.74, 0.33), (0.31 * s, 0.96, 0.30), 0.080, 0.070, 1.0),
        (f"pedipalp_patella{sfx}",  (0.31 * s, 0.96, 0.30), (0.26 * s, 1.16, 0.27), 0.070, 0.078, 1.0),
        # manus : LA masse de la pince, large et aplatie (flatten fort)
        (f"claw_manus{sfx}",        (0.26 * s, 1.16, 0.270), (0.23 * s, 1.38, 0.275), 0.100, 0.130, 0.58),
        # chaque doigt porte sa propre geometrie, alignee sur son propre os
        (f"claw_finger_fixed{sfx}", (0.185 * s, 1.375, 0.265), (0.15 * s, 1.66, 0.235), 0.055, 0.010, 0.75),
        (f"claw_finger_move{sfx}",  (0.275 * s, 1.375, 0.285), (0.28 * s, 1.62, 0.300), 0.050, 0.010, 0.75),
    ]


def leg_parts(idx, y_hip, splay, x_end, side_sign):
    s = side_sign
    sfx = "_l" if s > 0 else "_r"
    tag = f"leg_{idx:02d}"
    x_mid = x_end * 0.85
    hip  = (0.16 * s, y_hip,                0.30)
    knee = (0.30 * s, y_hip + splay * 0.40, 0.42)
    ankl = (x_mid * s, y_hip + splay * 0.80, 0.18)
    tip  = (x_end * s, y_hip + splay,        0.00)
    return [
        (f"{tag}_femur{sfx}",  hip,  knee, 0.055, 0.045, 1.0),
        (f"{tag}_tibia{sfx}",  knee, ankl, 0.042, 0.030, 1.0),
        (f"{tag}_tarsus{sfx}", ankl, tip,  0.030, 0.012, 1.0),
    ]


ALL_PARTS = list(BODY_PARTS)
for _s in (+1, -1):
    ALL_PARTS += pedipalp_parts(_s)
    for _idx, _y, _sp, _xe in LEG_SETUP:
        ALL_PARTS += leg_parts(_idx, _y, _sp, _xe, _s)


def build_mesh(arm_obj):
    mesh = bpy.data.meshes.new(MESH_NAME)
    obj = bpy.data.objects.new(MESH_NAME, mesh)
    bpy.context.collection.objects.link(obj)

    bm = bmesh.new()
    vert_groups = {}   # nom d'os -> indices de verts
    for bone_name, p0, p1, r0, r1, flatten in ALL_PARTS:
        start = len(bm.verts)
        tube_between(bm, p0, p1, r0, r1, flatten=flatten)
        bm.verts.ensure_lookup_table()
        vert_groups.setdefault(bone_name, []).extend(range(start, len(bm.verts)))

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.normal_update()
    bm.to_mesh(mesh)
    bm.free()

    # Vertex groups + skin rigide (weight 1.0 sur l'os correspondant)
    for bone_name, idxs in vert_groups.items():
        vg = obj.vertex_groups.new(name=bone_name)
        vg.add(list(idxs), 1.0, 'REPLACE')

    mod = obj.modifiers.new(name="Armature", type='ARMATURE')
    mod.object = arm_obj
    obj.parent = arm_obj

    mat = bpy.data.materials.get("M_Scorpion_Placeholder")
    if mat is None:
        mat = bpy.data.materials.new("M_Scorpion_Placeholder")
        mat.diffuse_color = (0.62, 0.48, 0.22, 1.0)   # sable / chitine
    mesh.materials.append(mat)

    for poly in mesh.polygons:
        poly.use_smooth = False

    unwrap_uv(obj)
    return obj


def unwrap_uv(obj):
    """Deplie des UV automatiquement (Smart UV Project).

    Sans ca, UE5 rale a l'import -- "Mesh has no UV set. Creating a default set." --
    et toute texture posee plus tard serait ininterpretable. Le depliage auto suffit
    largement pour un mesh low-poly a materiau uni ; on le refera proprement le jour
    ou le scorpion aura une vraie texture.
    """
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj

    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=1.15, island_margin=0.02)   # 1.15 rad ~= 66 deg
    bpy.ops.object.mode_set(mode='OBJECT')


# ============================================================================
# 3. Export FBX (skeletal) -- reglages figes, cf. section EXPORT en bas de fichier
# ============================================================================
def resolve_fbx_dir():
    """Dossier ou ecrire le FBX, cree si besoin.

    /!\\ Piege : quand le script est COLLE dans un Text datablock de Blender (au lieu
    d'etre ouvert depuis le disque), __file__ existe quand meme mais vaut un
    pseudo-chemin INTERNE au fichier .blend, du genre :
        /home/.../scorpion.blend/Text
    Son dirname est donc le .blend lui-meme, et un makedirs dessus leve
    "NotADirectoryError: Not a directory". Un simple try/except NameError ne suffit
    pas a l'attraper : on verifie que le dossier deduit EXISTE vraiment.
    """
    if FBX_DIR:
        out_dir = FBX_DIR
    else:
        out_dir = None
        try:
            here = os.path.dirname(os.path.abspath(__file__))
            if os.path.isdir(here):                 # vrai fichier sur disque
                out_dir = os.path.join(here, "fbx")
        except NameError:                           # console interactive
            pass
        if out_dir is None:
            out_dir = FBX_DIR_DEFAUT
    os.makedirs(out_dir, exist_ok=True)
    return out_dir


def export_fbx(arm_obj, mesh_obj):
    """Ecrit docs/fbx/SK_Scorpion.fbx avec les reglages attendus par UE5.

    Ne PAS utiliser docs/blender_export_fbx.py ici : ce script-la est concu pour
    des static meshes (il detache les parents et n'exporte pas d'armature).
    """
    filepath = os.path.join(resolve_fbx_dir(), MESH_NAME + ".fbx")

    bpy.ops.object.select_all(action='DESELECT')
    mesh_obj.select_set(True)
    arm_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj

    bpy.ops.export_scene.fbx(
        filepath=filepath,
        use_selection=True,
        object_types={'ARMATURE', 'MESH'},   # surtout PAS 'EMPTY' : l'image de reference
        # Orientation / echelle.
        # /!\ NE PAS combiner apply_unit_scale=True avec apply_scale_options='FBX_SCALE_ALL' :
        # les deux appliquent le facteur d'unite, et le mesh arrive 100x trop petit dans UE
        # (un scorpion de 2 cm au lieu de 2,3 m). 'FBX_SCALE_NONE' (= "All Local" dans l'UI)
        # laisse apply_unit_scale faire seul la conversion metres -> centimetres.
        axis_forward='-Z',
        axis_up='Y',
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options='FBX_SCALE_NONE',
        # bake_space_transform casse les armatures/animations a l'import UE : a laisser False
        # sur un skeletal mesh, l'orientation est deja portee par axis_forward / axis_up.
        bake_space_transform=False,
        # Armature
        add_leaf_bones=False,                # sinon des os "_end" parasites
        primary_bone_axis='Y',
        secondary_bone_axis='X',
        # /!\ use_armature_deform_only=True supprimerait les os SANS vertex group,
        # donc "root" -- et on perdrait le root motion. Le laisser a False.
        use_armature_deform_only=False,
        bake_anim=False,                     # pas d'animation pour l'instant
        mesh_smooth_type='FACE',
        use_custom_props=False,
    )
    print("[HP] Exporte : " + filepath)
    return filepath


# ============================================================================
# 4. Execution
# ============================================================================
def main():
    clean_previous()
    arm = build_armature()
    mesh = build_mesh(arm)

    bpy.ops.object.select_all(action='DESELECT')
    mesh.select_set(True)
    arm.select_set(True)
    bpy.context.view_layer.objects.active = arm

    n_bones = len(arm.data.bones)
    print(f"[OK] Scorpion genere : {n_bones} os, {len(mesh.data.polygons)} faces.")

    if EXPORT_FBX:
        export_fbx(arm, mesh)

    return {"bones": n_bones, "verts": len(mesh.data.vertices), "faces": len(mesh.data.polygons)}


main()

# ============================================================================
# EXPORT FBX -> UE5  (identique au quadrupede : c'est un SKELETAL mesh)
# ----------------------------------------------------------------------------
# File > Export > FBX :
#   - Selected Objects : COCHE (armature + mesh selectionnes -- deja fait par main())
#   - Object Types     : Armature + Mesh uniquement (surtout PAS l'Empty de reference)
#   - Transform: Scale = 1.00, Apply Scalings = "All Local", Forward = "-Z Forward",
#     Up = "Y Up", Apply Unit : COCHE, Apply Transform : DECOCHE
#     (voir les commentaires de export_fbx() : "FBX All" fait arriver le mob 100x trop
#      petit, "Apply Transform" casse l'armature)
#   - Armature: Add Leaf Bones DECOCHE (sinon des os "_end" parasites),
#     Primary Bone Axis = Y, Secondary Bone Axis = X
#   - Bake Animation : DECOCHE tant qu'il n'y a pas d'anim
#
# Import dans UE5 :
#   - Import as Skeletal Mesh : COCHE, Skeleton = None (cree le squelette la 1ere fois)
#   - Import Mesh + Import Normals
#   - "root" = racine du root motion.
#
# SOCKETS A CREER DANS UE (Skeleton > clic droit sur l'os > Add Socket) :
#   - sur "socket_venom" (pointe du dard) -> mProjectileFiringSocketName d'un
#     UFGCreatureActionAmmoAttack (crachat de venin).
#   - sur "claw_manus_l" / "claw_manus_r", decale au creux de la pince -> point
#     d'accroche de la cible pour un UFGCreatureActionLeapGrabAttack.
#     (Pas d'os dedie cote Blender : un socket UE porte deja son propre offset.)
#
# Cote UE, la suite est dans docs/Mob_Hierarchy_Guide.md 6.2 / 6.3 :
# AnimBP derivee de FGCreatureAnimInstance, puis BP enfant de AFGEnemy.
# ============================================================================
