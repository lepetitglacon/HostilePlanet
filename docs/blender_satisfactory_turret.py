# -*- coding: utf-8 -*-
"""
Generateur de TOURELLE constructible (base + tete pivotante + canon + chargeur) pret pour UE5.
-----------------------------------------------------------------------------------
A lancer dans Blender :
    - Ouvre Blender (>= 3.6, teste aussi 4.x)
    - Onglet "Scripting" -> Ouvrir ce fichier -> "Run Script" (Alt+P)
    OU en ligne de commande (depuis la racine du mod, Mods/HostilePlanet/) :
        blender --python docs/blender_satisfactory_turret.py

Reference visuelle = camera PTZ (Panasonic AW-UE150 style) -- socle rond court, puis un BRAS qui monte
et se PENCHE VERS L'AVANT en porte-a-faux pour porter la tete (PAS une tour droite avec la tete posee
au sommet -- c'est le piege de la premiere passe : ca faisait "tour", pas "bras de camera"). La bande
de munitions est VISIBLE, elle longe le bras du socle jusqu'a la tete et tourne AVEC lui (comme le
ferait une vraie bande fixee sur le berceau de l'arme). L'empattement au sol (FOOTPRINT_X/Y) reste
cale sur le Constructor, inchange depuis la toute premiere passe.

POURQUOI 4 OBJETS SEPARES (et pas un skeletal mesh) :
    La visee est faite EN C++ en pivotant des composants (code-first, zero Anim Blueprint,
    zero squelette). Il faut donc que chaque piece mobile soit un mesh independant, et
    surtout que son ORIGINE soit EXACTEMENT sur son axe de rotation/translation. C'est ce
    que ce script garantit :
      - SM_Turret_Base   : fixe. Origine au sol, au centre de l'empreinte. Porte les tapis, les pieds,
        et le socle rond court sur lequel le bras vient s'emboiter.
      - SM_Turret_Yaw    : le BRAS (stem vertical + bend incline, cf. build_yaw) ET la tete au bout,
        EN PORTE-A-FAUX. Origine SUR l'axe vertical de rotation (pivote autour de Z), au sommet du
        socle -- PAS au centre de la tete, qui est deportee par le bras.
      - SM_Turret_Barrel : canon. Origine SUR l'axe de tourillon (bascule autour de Y), au bout du bras.
      - SM_Turret_Feed   : bande de munitions. Origine a son premier maillon (juste au-dessus du socle),
        longe le flanc du bras jusqu'a la tete. ENFANT DE LA TETE (tourne avec le bras, comme
        BarrelMesh), et TRANSLATE en plus le long de FEED_AXIS en boucle, pilotee par
        UHP_TurretComponent d'apres la progression de fabrication du manufacturer (voir
        HP_TurretComponent.cpp::GetOwnerProductionProgress).

LES SOCKETS = LE CONTRAT BLENDER -> C++
    Tout empty nomme "SOCKET_<X>" devient a l'import FBX un socket "<X>" sur le static mesh.
    On s'en sert pour que la GEOMETRIE decide de tout ce qui est spatial, et plus le C++ :

      Sur SM_Turret_Barrel :
        SOCKET_Muzzle    -> d'ou part le tir (deja utilise par UHP_TurretComponent).

      Sur SM_Turret_Base :
        SOCKET_Input0    -> connecteur de tapis ENTREE  (munitions)
        SOCKET_Output0   -> connecteur de tapis SORTIE  (douilles)
        SOCKET_Power     -> connecteur electrique
        SOCKET_foot_01..04 -> pieds (UFGFactoryLegsComponent, cf. HP_TurretLegs.h). Format foot_xx
          zero-pad hardcode cote moteur (docs/sml-dev-docs/pages/Satisfactory/FactoryLegs.md) : ne
          JAMAIS renommer differemment, meme en ajoutant/retirant des pieds.

    AHP_BuildableTurret::BeginPlay lit Input0/Output0/Power sur le mesh de base (le composant portant
    le tag `hp.base` dans BP_Turret) et y pose les connecteurs, ROTATION COMPRISE. Si un socket manque,
    il retombe sur l'ancien calcul par bounds. Les sockets foot_xx sont lus directement par le composant
    UHP_TurretLegs (pas de code a nous : le moteur les trouve tout seul par nom).

    /!\\ L'ORIENTATION de l'empty compte pour Input0/Output0/Power : le +X du socket est la direction
    dans laquelle le tapis SORT du batiment. Les empties d'entree/sortie sont donc tournes de 180 deg
    autour de Z (ils regardent vers -X, la face arriere), et le socket electrique vers +Y. Les empties
    foot_xx n'ont pas besoin d'orientation particuliere (seule leur position compte).

CONVENTION (identique au reste du mod / au code de tir et des connecteurs) :
    +X = AVANT (le canon pointe vers +X), +Z = HAUT, unites en metres reels.
    Empreinte calee sur le Constructor : ~8 m (X) x ~9.5 m (Y), INCHANGEE depuis la v1 (verifiee cote
    a cote avec le mesh du Constructor importe dans la scene : coherente avec sa hull de collision
    ~7.46 x 9.59 m). Les DEUX tapis arrivent par l'ARRIERE (-X) : la face avant reste degagee pour le
    canon.

MATERIAUX : le script cree 3 slots par piece (Body / Dark / Accent) pour qu'a l'import UE
    tu puisses assigner 3 materiaux differents (carrosserie claire, structure sombre, liseres
    oranges) au lieu d'un aplat unique. Voir la recette docs/recette_BP_Turret.md.

EXPORT (voir docs/sml-dev-docs/pages/Modeling/setup.md, MAIS voir la note d'echelle ci-dessous) :
    Scene > Units : Metric, Unit Scale = 1.0 (defaut ; le script le regle deja). On MODELISE en
    metres (un objet "8" = 8 m) et l'exporteur FBX convertit tout seul metres -> cm pour UE.
    NE PAS mettre Unit Scale = 0.01 (conseil obsolete de la vieille doc UE 4.22) : ca retrecit le
    mesh d'un facteur ~100 en jeu. Aucun scale manuel a appliquer ni dans Blender ni dans le BP.
    L'export est un script SEPARE : docs/blender_export_fbx.py -- generique, pas specifique a
    la tourelle, donc reutilisable telle quelle sur une scene modifiee/creee a la main (ex: skin
    retouche). Lance ce script-ci pour generer, PUIS blender_export_fbx.py pour ecrire les FBX.
    Import UE : Static Mesh (PAS Skeletal), Convert Scene coche, Import Normals,
    Material Import Method = Do Not Create Materials, dans Content/HostilePlanet/Buildables/Turret/.
"""

import bpy
import bmesh
import math
from mathutils import Vector

# ----------------------------------------------------------------------------
# Dimensions (metres). Empattement cale sur le Constructor (INCHANGE depuis la v1) ; tout le reste
# a ete retaille pour une silhouette "petite mitrailleuse", pas un blockhaus.
# Tout est derive de ces valeurs : change une ligne, la geometrie ET les sockets suivent.
# ----------------------------------------------------------------------------
FOOTPRINT_X   = 8.0     # profondeur (avant/arriere) : le canon regarde +X -- INCHANGE (cf. Constructor)
FOOTPRINT_Y   = 9.5     # largeur -- INCHANGE (cf. Constructor)

FOOT_SIZE     = 1.10    # patins de coin (poses au sol)
FOOT_H        = 0.30

DECK_H        = 0.40    # plateforme basse UNIQUE (remplace skirt+body+plinth+deck de la v1) : recoit
                         # les ports de tapis, la prise elec et les 4 pieds. Volontairement plate.

PEDESTAL_R    = 0.65    # socle rond trapu (style base de camera PTZ) -- COURT : c'est le BRAS (dans
PEDESTAL_H    = 0.55    # build_yaw, pas ici) qui donne la hauteur, pas un simple tube vertical.

RING_R        = 0.50    # petite bride de pivot au sommet du socle : juste large pour le bras.
RING_H        = 0.20

# --- Le BRAS (dans SM_Turret_Yaw, pas ici) : segment vertical (stem) PUIS segment incline vers l'avant
#     (bend) qui porte la tete EN PORTE-A-FAUX -- c'est la forme "camera PTZ" de la reference, pas une
#     tour droite. Il tourne avec la tete (c'est lui, le "yaw"), pas le socle qui reste fixe en dessous.
ARM_STEM_R    = 0.26
ARM_STEM_H    = 0.40
ARM_BEND_R    = 0.24
ARM_BEND_LEN  = 0.95
ARM_BEND_ANGLE_DEG = 42.0   # inclinaison du bras par rapport a la verticale, vers +X (le canon regarde +X)

PORT_Y        = 2.60    # ecartement des deux ports de tapis sur la face arriere (inchange : deja bon)
# PORT_Z n'est PLUS une constante fixe (piege v2 vecu : une valeur figee a laisse les ports flotter
# 0.4-0.9m au-dessus du plateau apres l'aplatissement de la base) -- calcule dans build_base() depuis
# FOOT_H/DECK_H, pour que "changer une ligne, la geometrie ET les sockets suivent" reste vrai.
PORT_W        = 0.50    # section du collier de port (doit rester <= DECK_H, sinon il deborde du plateau)
PORT_OUT      = 0.30    # de combien le collier depasse de la face

YAW_HULL_X    = 0.85    # petit boitier culasse de mitrailleuse (au lieu du caisson blinde 3.2x2.8x1.5 v1)
YAW_HULL_Y    = 0.55
YAW_HULL_H    = 0.40
TRUNNION_Z    = 0.26    # hauteur de l'axe de tourillon AU-DESSUS de l'origine de la tete

BARREL_R      = 0.055   # canon fin, calibre mitrailleuse (au lieu de 0.28 -- canon de char -- v1)
BARREL_X0     = 0.55    # ou commence le tube (apres le manchon/culasse)
BARREL_X1     = 1.65    # ou il finit
JACKET_R      = 0.085   # manchon de refroidissement perfore, couvre le 1er tiers du tube
JACKET_LEN_FRAC = 0.45  # fraction de la longueur du tube couverte par le manchon

# Bande de munitions VISIBLE : longe le flanc +Y du BRAS (stem puis bend, cf. build_yaw), du socle
# jusqu'a la tete -- "suit la base jusqu'au canon en suivant le socle". Rail + maillons, tout dans un
# seul objet rigide (SM_Turret_Feed), ENFANT DE LA TETE (tourne avec le bras, cf. build()) : le
# realisme du defilement vient du fait que TOUTE la bande avance d'un cran a chaque tir (comme une
# vraie bande souple), pas d'un mesh qui suit une courbe complexe au pixel pres.
FEED_LINK_SIZE = 0.10
FEED_LINK_GAP  = 0.13    # espacement entre deux maillons -- FEED_TRAVEL avance d'exactement un maillon
FEED_STANDOFF  = 0.08    # jeu entre la bande et la surface de la colonne (evite le clipping visuel)
FEED_AXIS     = Vector((0.0, 0.0, 1.0))  # translation locale VERS LE HAUT (la bande "monte" vers le canon)
FEED_TRAVEL   = FEED_LINK_GAP             # amplitude (m) -- doit matcher HP_TurretComponent::FeedTravel (cm = *100)

CYL_VERTS     = 24      # segments des cylindres (24 = rond sans exploser le tricount)
BEVEL_WIDTH   = 0.025   # chanfrein plus fin qu'en v1 (silhouette plus petite -> chanfrein plus discret)


# ----------------------------------------------------------------------------
# Utilitaires scene / materiaux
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


def make_material(name, rgba):
    """Materiau de preview Blender. En jeu, seul l'ORDRE des slots compte : c'est lui qui devient
    l'ordre des Material Slots du static mesh UE, ou on branche les MI du jeu."""
    mat = bpy.data.materials.get(name)
    if mat is None:
        mat = bpy.data.materials.new(name)
        mat.use_nodes = True
        bsdf = mat.node_tree.nodes.get("Principled BSDF")
        if bsdf:
            bsdf.inputs["Base Color"].default_value = rgba
            if "Metallic" in bsdf.inputs:
                bsdf.inputs["Metallic"].default_value = 0.8
            if "Roughness" in bsdf.inputs:
                bsdf.inputs["Roughness"].default_value = 0.45
    return mat


# Slot 0 = carrosserie, slot 1 = structure sombre, slot 2 = liseres. Ordre garanti par
# `ensure_slots()` : chaque piece expose LES TROIS slots meme si elle n'en utilise que deux,
# sinon l'index des materiaux changerait d'un mesh a l'autre a l'import UE.
MAT_NAMES = ("M_HP_Body", "M_HP_Dark", "M_HP_Accent")
MAT_COLORS = ((0.62, 0.63, 0.65, 1.0), (0.13, 0.14, 0.16, 1.0), (0.90, 0.42, 0.06, 1.0))


def assign_slots(obj, mat_index):
    """
    Donne a `obj` LES TROIS slots dans l'ordre canonique, et affecte toutes ses faces au slot voulu.

    C'est fait des la CREATION de chaque morceau, pas apres le join, et c'est important : quand on
    fusionne des objets qui partagent exactement la meme liste de materiaux, Blender les fait
    correspondre un pour un et chaque face garde son slot. Si on essayait au contraire de reaffecter
    les faces apres coup en supposant l'ordre des polygones, on se tromperait de piece — l'ordre du
    join n'est pas celui de la liste qu'on lui passe (bug vecu : le caisson de munitions ressortait
    en carrosserie claire au lieu du gris sombre).
    """
    obj.data.materials.clear()
    for name, color in zip(MAT_NAMES, MAT_COLORS):
        obj.data.materials.append(make_material(name, color))
    for poly in obj.data.polygons:
        poly.material_index = mat_index


# ----------------------------------------------------------------------------
# Utilitaires geometrie
# ----------------------------------------------------------------------------
def apply_transforms(obj, location=False):
    """Fige rotation + echelle (et eventuellement la position) : indispensable avant export UE."""
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.transform_apply(location=location, rotation=True, scale=True)


def add_box(name, size, center, mat_index=0):
    """Caisse `size` (x,y,z en metres) centree sur `center`."""
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=center)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = size
    apply_transforms(obj)
    assign_slots(obj, mat_index)
    return obj


def add_cylinder(name, radius, length, center, axis='Z', mat_index=0, verts=CYL_VERTS):
    """Cylindre de longueur `length` centre sur `center`, couche le long de l'axe demande."""
    bpy.ops.mesh.primitive_cylinder_add(radius=radius, depth=length, location=(0, 0, 0), vertices=verts)
    obj = bpy.context.active_object
    obj.name = name
    if axis == 'X':
        obj.rotation_euler = (0.0, math.radians(90.0), 0.0)
    elif axis == 'Y':
        obj.rotation_euler = (math.radians(90.0), 0.0, 0.0)
    apply_transforms(obj)                 # fige la rotation AVANT de placer
    obj.location = center
    apply_transforms(obj)
    assign_slots(obj, mat_index)
    return obj


def add_tilted_cylinder(name, radius, length, start_point, tilt_deg, mat_index=0, verts=CYL_VERTS):
    """
    Cylindre qui PART de `start_point` et monte sur `length`, incline de `tilt_deg` par rapport a la
    verticale (bascule vers +X) -- c'est le segment "bend" du bras (build_yaw), pas un axe X/Y/Z pur
    comme add_cylinder. Retourne (objet, point d'arrivee monde) pour chainer d'autres segments dessus.
    """
    bpy.ops.mesh.primitive_cylinder_add(radius=radius, depth=length, location=(0, 0, 0), vertices=verts)
    obj = bpy.context.active_object
    obj.name = name
    obj.rotation_euler = (0.0, math.radians(tilt_deg), 0.0)   # bascule l'axe Z du cylindre vers +X
    apply_transforms(obj)                  # fige la rotation AVANT de placer

    dx = math.sin(math.radians(tilt_deg))
    dz = math.cos(math.radians(tilt_deg))
    end_point = (start_point[0] + dx * length, start_point[1], start_point[2] + dz * length)
    center = (start_point[0] + dx * length * 0.5, start_point[1], start_point[2] + dz * length * 0.5)

    obj.location = center
    apply_transforms(obj)
    assign_slots(obj, mat_index)
    return obj, end_point


def join_parts(name, parts):
    """
    Fusionne `parts` en un seul objet nomme `name`. Chaque morceau porte deja les 3 memes slots dans
    le meme ordre (voir assign_slots), donc le join les fait correspondre un pour un : rien a
    recalculer ici, les faces gardent le materiau qu'on leur a donne a la construction.
    """
    bpy.ops.object.select_all(action='DESELECT')
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()

    obj = bpy.context.active_object
    obj.name = name

    # Nettoyage : soude les sommets confondus aux jonctions (sinon chanfrein sale et normales moches).
    bpy.ops.object.mode_set(mode='EDIT')
    bm = bmesh.from_edit_mesh(obj.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0005)
    bmesh.update_edit_mesh(obj.data)
    bpy.ops.object.mode_set(mode='OBJECT')
    return obj


def bevel(obj, width=BEVEL_WIDTH, segments=1):
    """Chanfrein applique : casse les aretes vives, la lumiere accroche, ca cesse de faire 'cube'."""
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    mod = obj.modifiers.new(name="HP_Bevel", type='BEVEL')
    mod.width = width
    mod.segments = segments
    mod.limit_method = 'ANGLE'
    mod.angle_limit = math.radians(40.0)
    mod.harden_normals = False
    bpy.ops.object.modifier_apply(modifier=mod.name)


def set_origin_to(obj, world_pivot):
    """Place l'ORIGINE de l'objet exactement sur `world_pivot` (le pivot de rotation/translation)."""
    cursor = bpy.context.scene.cursor
    saved = cursor.location.copy()
    cursor.location = Vector(world_pivot)
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.origin_set(type='ORIGIN_CURSOR')
    cursor.location = saved


def add_socket(name, world_loc, parent, yaw_deg=0.0, pitch_deg=0.0):
    """
    Empty 'SOCKET_<name>' -> devient un socket static mesh a l'import UE.
    `yaw_deg` oriente le +X du socket : c'est la direction SORTANTE (celle que prend le tapis
    ou le tir). 180 = vers l'arriere (-X), 90 = vers +Y, -90 = vers -Y. Sans effet sur les
    sockets foot_xx (seule la position compte pour eux).
    """
    bpy.ops.object.empty_add(type='ARROWS', location=world_loc, radius=0.25)
    e = bpy.context.active_object
    e.name = "SOCKET_" + name
    e.rotation_euler = (0.0, math.radians(pitch_deg), math.radians(yaw_deg))
    e.parent = parent
    e.matrix_parent_inverse = parent.matrix_world.inverted()
    return e


# ----------------------------------------------------------------------------
# Construction — BASE
# ----------------------------------------------------------------------------
def build_base():
    """
    Socle fixe : plateforme basse (ports de tapis, prise elec, 4 pieds) + socle rond court, jusqu'a la
    bride de pivot sur laquelle le BRAS (build_yaw) vient s'emboiter et monter en porte-a-faux.
    Origine finale : (0,0,0), au sol, au centre de l'empreinte.
    Retourne (objet, hauteur du sommet).
    """
    parts = []

    z = 0.0
    # --- Patins de coin : ce qui pose la machine au sol et lui donne son empreinte reelle.
    fx = FOOTPRINT_X * 0.5 - FOOT_SIZE * 0.5
    fy = FOOTPRINT_Y * 0.5 - FOOT_SIZE * 0.5
    foot_positions = []
    for i, (sx, sy) in enumerate(((1, 1), (1, -1), (-1, 1), (-1, -1))):
        pos = (sx * fx, sy * fy, FOOT_H * 0.5)
        parts.append(add_box("foot_%d" % i, (FOOT_SIZE, FOOT_SIZE, FOOT_H), pos, mat_index=1))
        foot_positions.append((sx * fx, sy * fy, FOOT_H))   # sommet du pied = point de contact sol
    z += FOOT_H

    # --- Plateforme basse UNIQUE : remplace skirt+body+plinth+deck de la v1. Un seul volume plat qui
    #     porte tout (ports, prise elec, bride de pivot). C'est LUI qui fait "petit engin monte sur une
    #     plateforme", et non "socle qui monte par paliers vers un gros disque".
    deck_x = FOOTPRINT_X - 0.5
    deck_y = FOOTPRINT_Y - 0.5
    parts.append(add_box("deck", (deck_x, deck_y, DECK_H), (0.0, 0.0, z + DECK_H * 0.5), mat_index=0))

    # --- Fine ceinture accent juste sous le sommet du deck : souligne l'arete haute.
    parts.append(add_box("deck_stripe", (deck_x + 0.05, deck_y + 0.05, 0.08),
                         (0.0, 0.0, z + DECK_H - 0.10), mat_index=2))

    deck_top = z + DECK_H

    # --- Colliers de tapis sur la face ARRIERE (-X). La face avant reste libre pour le canon.
    #     port_z = CENTRE VERTICAL DU DECK (et non une constante figee) : le collier reste toujours
    #     cale sur le plateau, meme si FOOT_H/DECK_H changent -- c'est le bug v2 qu'on evite ici.
    back_x = -deck_x * 0.5
    port_z = z + DECK_H * 0.5
    for label, sy in (("in", -1), ("out", 1)):
        parts.append(add_box("port_%s" % label, (PORT_OUT * 2.0, PORT_W, PORT_W),
                             (back_x, sy * PORT_Y, port_z), mat_index=1))
        parts.append(add_box("port_%s_trim" % label, (PORT_OUT * 2.0 + 0.05, PORT_W + 0.05, 0.08),
                             (back_x, sy * PORT_Y, port_z + PORT_W * 0.5 - 0.10), mat_index=2))
        # Bouche : un pave clair legerement en retrait, pour qu'on voie une ouverture et pas un bloc.
        parts.append(add_box("port_%s_mouth" % label, (0.14, PORT_W - 0.28, PORT_W - 0.28),
                             (back_x - PORT_OUT + 0.02, sy * PORT_Y, port_z), mat_index=0))

    # --- Prise electrique sur le flanc +Y.
    parts.append(add_box("power_box", (0.55, 0.32, 0.55), (0.0, deck_y * 0.5 + 0.10, deck_top - 0.35),
                         mat_index=1))

    # --- Socle rond trapu (style base de camera PTZ) : COURT, c'est le BRAS (dans build_yaw, pas ici)
    #     qui monte et se penche pour porter la tete -- pas un simple tube vertical.
    pedestal_z = deck_top
    parts.append(add_cylinder("pedestal", PEDESTAL_R, PEDESTAL_H, (0.0, 0.0, pedestal_z + PEDESTAL_H * 0.5),
                              axis='Z', mat_index=0))
    pedestal_top = pedestal_z + PEDESTAL_H
    parts.append(add_cylinder("pedestal_collar", PEDESTAL_R + 0.03, 0.08, (0.0, 0.0, pedestal_top),
                              axis='Z', mat_index=2))

    # --- Bride de pivot : petite, centree, juste assez large pour le bras, au sommet du socle.
    ring_z = pedestal_top
    parts.append(add_cylinder("ring", RING_R, RING_H, (0.0, 0.0, ring_z + RING_H * 0.5),
                              axis='Z', mat_index=1))
    parts.append(add_cylinder("ring_trim", RING_R + 0.03, 0.06,
                              (0.0, 0.0, ring_z + RING_H * 0.5), axis='Z', mat_index=2))

    base = join_parts("SM_Turret_Base", parts)
    bevel(base)
    set_origin_to(base, (0.0, 0.0, 0.0))

    base_top = ring_z + RING_H

    # --- LES SOCKETS : c'est la geometrie qui decide ou vont les connecteurs, plus le C++.
    #     +X du socket = direction sortante -> yaw 180 pour les deux tapis (ils partent vers l'arriere).
    socket_x = back_x - PORT_OUT - 0.08
    add_socket("Input0", (socket_x, -PORT_Y, port_z), parent=base, yaw_deg=180.0)
    add_socket("Output0", (socket_x, PORT_Y, port_z), parent=base, yaw_deg=180.0)
    add_socket("Power", (0.0, deck_y * 0.5 + 0.20, deck_top - 0.35), parent=base, yaw_deg=90.0)

    # --- Sockets de pieds (UFGFactoryLegsComponent, cf. HP_TurretLegs.h). Position = sommet du pied
    #     (point de contact sol), format foot_01..04 fige par le moteur (ne jamais renommer).
    for i, pos in enumerate(foot_positions):
        add_socket("foot_%02d" % (i + 1), pos, parent=base)

    return base, base_top


# ----------------------------------------------------------------------------
# Construction — TETE (yaw)
# ----------------------------------------------------------------------------
def build_yaw(base_top):
    """
    Tete pivotante, montee sur un BRAS en porte-a-faux (pas une tour droite) -- la forme de la
    reference (camera PTZ) : un segment vertical (stem) puis un segment incline vers l'avant (bend)
    qui porte la tete DECALEE de l'axe de rotation. Origine de l'objet SUR l'axe vertical de rotation
    (au sommet du socle, base_top) : le decalage horizontal vient de la geometrie, pas de l'origine
    (comme une vraie camera qui pivote autour de son pied meme si la tete est deportee).

    Retourne (objet, arm) ou `arm` donne les points cles du bras (stem_base, head_origin, angle) pour
    que build_feed() puisse longer exactement le meme trace sans redupliquer la trigonometrie.
    """
    parts = []

    def at(x, y, z_rel):
        return (x, y, base_top + z_rel)

    # --- Embase tournante qui coiffe la bride de pivot.
    turn_h = 0.10
    parts.append(add_cylinder("turn", RING_R * 0.9, turn_h, at(0, 0, turn_h * 0.5),
                              axis='Z', mat_index=1))

    # --- BRAS : stem vertical (part de l'axe de rotation) puis bend incline vers +X (le canon regarde
    #     +X) -- c'est ce coude qui donne la silhouette "bras camera", pas une tour droite.
    stem_base = at(0.0, 0.0, turn_h)
    parts.append(add_cylinder("arm_stem", ARM_STEM_R, ARM_STEM_H,
                              (stem_base[0], stem_base[1], stem_base[2] + ARM_STEM_H * 0.5),
                              axis='Z', mat_index=0))
    stem_top = (stem_base[0], stem_base[1], stem_base[2] + ARM_STEM_H)
    parts.append(add_cylinder("arm_joint", ARM_STEM_R + 0.03, 0.06, stem_top, axis='Z', mat_index=2))

    bend_obj, head_origin = add_tilted_cylinder(
        "arm_bend", ARM_BEND_R, ARM_BEND_LEN, stem_top, ARM_BEND_ANGLE_DEG, mat_index=0)
    parts.append(bend_obj)

    # --- Tout ce qui suit est construit AUTOUR DE head_origin (bout du bras), pas de l'axe de
    #     rotation : c'est le porte-a-faux qui fait la silhouette de la reference.
    def at_head(dx, dy, dz):
        return (head_origin[0] + dx, head_origin[1] + dy, head_origin[2] + dz)

    # --- Boitier culasse, centre sur le bout du bras.
    parts.append(add_box("hull", (YAW_HULL_X, YAW_HULL_Y, YAW_HULL_H), at_head(0, 0, 0), mat_index=0))
    # --- Fin lisere accent sur le flanc (lecture visuelle, pas de grosses joues blindees).
    for side in (1, -1):
        parts.append(add_box("hull_stripe_%d" % side, (YAW_HULL_X - 0.30, 0.03, 0.05),
                             at_head(0, side * (YAW_HULL_Y * 0.5 + 0.02), 0.10), mat_index=2))

    # --- Mantelet : petit bloc avant dans lequel le canon s'emboite, centre sur le tourillon.
    trunnion_world = at_head(YAW_HULL_X * 0.5 + 0.13, 0, TRUNNION_Z)
    parts.append(add_box("mantlet", (0.26, 0.42, 0.34), trunnion_world, mat_index=0))
    # --- Tourillons visibles de part et d'autre du mantelet.
    for side in (1, -1):
        parts.append(add_cylinder("trunnion_%d" % side, 0.045, 0.06,
                                  at_head(YAW_HULL_X * 0.5 + 0.13, side * 0.24, TRUNNION_Z),
                                  axis='Y', mat_index=1, verts=16))

    # --- Petit senseur sur le toit : ce qui fait lire "ca me cherche" plutot que "c'est un bloc".
    top_z = YAW_HULL_H * 0.5
    parts.append(add_box("sensor", (0.16, 0.20, 0.09), at_head(-0.18, 0, top_z + 0.05), mat_index=1))
    parts.append(add_cylinder("sensor_lens", 0.045, 0.03, at_head(-0.09, 0, top_z + 0.05),
                              axis='X', mat_index=2, verts=16))
    parts.append(add_cylinder("antenna", 0.015, 0.28, at_head(-0.32, 0.14, top_z + 0.14),
                              axis='Z', mat_index=1, verts=8))

    yaw = join_parts("SM_Turret_Yaw", parts)
    bevel(yaw)
    set_origin_to(yaw, (0.0, 0.0, base_top))

    arm = {"stem_base": stem_base, "stem_top": stem_top, "head_origin": head_origin,
           "trunnion_world": trunnion_world}
    return yaw, arm


# ----------------------------------------------------------------------------
# Construction — CANON (pitch)
# ----------------------------------------------------------------------------
def build_barrel(trunnion_world):
    """
    Canon. Origine SUR l'axe de tourillon (bascule autour de Y), tube vers +X.
    Culasse -> tube fin -> manchon de refroidissement perfore -> SOCKET_Muzzle.
    Silhouette mitrailleuse : plus de gros frein de bouche tank.

    `trunnion_world` = point MONDE complet (x, y, z) -- pas juste une hauteur -- car le bras (v3+)
    porte la tete EN PORTE-A-FAUX : le tourillon n'est plus a la verticale de l'axe de rotation.
    """
    tx, ty, tz = trunnion_world
    parts = []

    # --- Culasse : court manchon qui sort du mantelet.
    breech_len = 0.30
    parts.append(add_cylinder("breech", 0.09, breech_len, (tx + 0.13 + breech_len * 0.5, ty, tz),
                              axis='X', mat_index=0))
    # --- Tube fin.
    tube_len = BARREL_X1 - BARREL_X0
    parts.append(add_cylinder("tube", BARREL_R, tube_len,
                              (tx + BARREL_X0 + tube_len * 0.5, ty, tz), axis='X', mat_index=1, verts=16))
    # --- Manchon de refroidissement perfore sur le 1er tiers du tube (silhouette mitrailleuse lourde).
    jacket_len = tube_len * JACKET_LEN_FRAC
    parts.append(add_cylinder("jacket", JACKET_R, jacket_len,
                              (tx + BARREL_X0 + jacket_len * 0.5, ty, tz), axis='X', mat_index=0, verts=16))
    # --- Deux bagues accent : une a l'extremite du manchon, une pres de la bouche.
    parts.append(add_cylinder("bague_0", JACKET_R + 0.01, 0.03,
                              (tx + BARREL_X0 + jacket_len, ty, tz), axis='X', mat_index=2, verts=16))
    parts.append(add_cylinder("bague_1", BARREL_R + 0.01, 0.02, (tx + BARREL_X1 - 0.05, ty, tz),
                              axis='X', mat_index=2, verts=16))

    barrel = join_parts("SM_Turret_Barrel", parts)
    bevel(barrel, width=0.012)
    set_origin_to(barrel, (tx, ty, tz))

    muzzle_x = tx + BARREL_X1 + 0.02
    add_socket("Muzzle", (muzzle_x, ty, tz), parent=barrel)
    return barrel


# ----------------------------------------------------------------------------
# Construction — BANDE DE MUNITIONS (feed, visible, translation en boucle)
# ----------------------------------------------------------------------------
def build_feed(arm):
    """
    Bande de munitions VISIBLE : longe le flanc +Y du BRAS (stem PUIS bend, cf. build_yaw), du socle
    jusqu'a la tete -- "suit la base jusqu'au canon en suivant le socle". ENFANT DE LA TETE
    (SM_Turret_Yaw, cf. build()) : elle tourne avec le bras, exactement comme BarrelMesh -- sinon,
    fixee au socle, elle se desalignerait visuellement du bras des que la tourelle pivote.

    Origine au premier maillon (juste au-dessus de la bride de pivot) -- c'est la position que
    UHP_TurretComponent::SetFeedPart() capture comme "FeedRestLocation" et depuis laquelle il translate
    le long de FEED_AXIS (cf. HP_TurretComponent.cpp), proportionnellement a la progression de
    fabrication (GetProductionProgress()) -- toute la bande avance d'un maillon a chaque tir, boucle
    "tant que ca tire", sans skeletal ni shader.
    """
    parts = []
    stem_base = Vector(arm["stem_base"])
    stem_top = Vector(arm["stem_top"])
    head_origin = Vector(arm["head_origin"])

    stem_len = (stem_top - stem_base).length
    bend_len = (head_origin - stem_top).length

    def point_on_arm(t):
        """Position MONDE (sans offset lateral) a la distance `t` le long du bras (stem puis bend)."""
        if t <= stem_len:
            frac = (t / stem_len) if stem_len > 1e-6 else 0.0
            return stem_base.lerp(stem_top, frac)
        frac = ((t - stem_len) / bend_len) if bend_len > 1e-6 else 0.0
        return stem_top.lerp(head_origin, min(frac, 1.0))

    t0 = 0.15                          # marge en bas, au-dessus de la bride de pivot
    t1 = stem_len + bend_len - 0.20    # marge en haut, sous le boitier culasse

    n = max(2, int((t1 - t0) / FEED_LINK_GAP))
    rest_world = None
    for i in range(n):
        t = t0 + i * FEED_LINK_GAP
        p = point_on_arm(t)
        # Offset lateral (+Y) : rayon du stem ou du bend selon l'endroit du trace -- les colle a la
        # surface du bras sans clipper (pas besoin de redan, ARM_STEM_R et ARM_BEND_R sont proches).
        r = FEED_STANDOFF + (ARM_STEM_R if t <= stem_len else ARM_BEND_R)
        pos = tuple(p + Vector((0.0, r, 0.0)))
        if rest_world is None:
            rest_world = pos
        parts.append(add_box("feed_link_%d" % i, (FEED_LINK_SIZE, FEED_LINK_SIZE * 0.6, FEED_LINK_SIZE),
                             pos, mat_index=1))
        # Une bague de raccord tous les 3 maillons : casse l'alignement parfait, lit comme une vraie
        # chaine plutot qu'une rangee de cubes.
        if i % 3 == 1:
            parts.append(add_box("feed_clip_%d" % i, (FEED_LINK_SIZE + 0.02, 0.03, FEED_LINK_SIZE + 0.02),
                                 pos, mat_index=2))

    feed = join_parts("SM_Turret_Feed", parts)
    bevel(feed, width=0.01)
    set_origin_to(feed, rest_world)
    return feed, rest_world


# ----------------------------------------------------------------------------
# Assemblage
# ----------------------------------------------------------------------------
def build():
    clean_scene()
    set_metric_units()

    base, base_top = build_base()
    yaw, arm = build_yaw(base_top)
    barrel = build_barrel(arm["trunnion_world"])
    feed, feed_rest_world = build_feed(arm)

    # Parentage logique (pratique dans Blender ; en jeu la hierarchie est refaite dans BP_Turret).
    yaw.parent = base
    yaw.matrix_parent_inverse = base.matrix_world.inverted()
    barrel.parent = yaw
    barrel.matrix_parent_inverse = yaw.matrix_world.inverted()
    # La bande de munitions tourne AVEC le bras (elle y est fixee physiquement) : enfant de la tete,
    # comme BarrelMesh -- sinon elle se desalignerait du bras des que la tourelle pivote.
    feed.parent = yaw
    feed.matrix_parent_inverse = yaw.matrix_world.inverted()

    bpy.ops.object.select_all(action='DESELECT')
    for o in (base, yaw, barrel, feed):
        o.select_set(True)
    bpy.context.view_layer.objects.active = base

    origin = Vector((0.0, 0.0, base_top))
    trunnion_rel = Vector(arm["trunnion_world"]) - origin
    feed_rel = Vector(feed_rest_world) - origin
    print("[HP] Tourelle generee : SM_Turret_Base / SM_Turret_Yaw (bras coude) / SM_Turret_Barrel / SM_Turret_Feed.")
    print("[HP] Sockets base   : Input0 / Output0 / Power / foot_01..04")
    print("[HP] Socket canon   : Muzzle")
    print("[HP] Sommet de la base -> Location Z de YawMesh dans BP_Turret = %.3f m = %.1f cm"
          % (base_top, base_top * 100.0))
    print("[HP] Axe de tourillon -> Location de BarrelMesh (relatif a YawMesh, PLUS un seul Z -- le bras"
          " est decale) = (%.3f, %.3f, %.3f) m = (%.1f, %.1f, %.1f) cm"
          % (trunnion_rel.x, trunnion_rel.y, trunnion_rel.z,
             trunnion_rel.x * 100.0, trunnion_rel.y * 100.0, trunnion_rel.z * 100.0))
    print("[HP] Position de repos de la bande -> Location de FeedMesh (relatif a YawMesh) = (%.3f, %.3f, %.3f) m = (%.1f, %.1f, %.1f) cm"
          % (feed_rel.x, feed_rel.y, feed_rel.z, feed_rel.x * 100.0, feed_rel.y * 100.0, feed_rel.z * 100.0))
    return base, yaw, barrel, feed


# ----------------------------------------------------------------------------
# Export : voir docs/blender_export_fbx.py (script separe, generique -- une piece = un fichier,
# reutilisable sur une scene modifiee a la main). Lance-le juste apres celui-ci.
# ----------------------------------------------------------------------------
if __name__ == "__main__":
    build()
