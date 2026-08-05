# -*- coding: utf-8 -*-
"""
Export FBX generique, un objet MESH = un fichier, pivot force au zero monde.
-----------------------------------------------------------------------------
Extrait des scripts de generation (blender_satisfactory_turret.py, a l'origine) pour pouvoir
exporter N'IMPORTE QUELLE scene Blender -- generee par un script OU construite/modifiee a la
main (ex: skin de la tourelle retouche) -- du moment qu'elle respecte la convention deja en
place sur les autres pieces du mod :
    - objets MESH nommes SM_* (static mesh) ou SK_* (skeletal mesh)
    - empties "SOCKET_<X>" places en ENFANTS d'un mesh -> deviennent des sockets a l'import UE

A lancer dans Blender :
    - Onglet "Scripting" -> Ouvrir ce fichier -> "Run Script" (Alt+P)
    OU en ligne de commande :
        blender mon_fichier.blend --background --python docs/blender_export_fbx.py

Quoi exporter :
    - Si des objets MESH sont SELECTIONNES au moment du lancement -> exporte seulement ceux-la.
    - Sinon -> exporte TOUS les objets MESH de la scene, un fichier par objet.
    Les objets sont exportes enfants-avant-parents (voir depth_of) : indispensable quand
    plusieurs pieces sont chainees (ex: canon enfant de la tete, cf. tourelle) pour que le
    detachement d'un parent ne deplace pas un enfant deja exporte.

LE PIEGE A EVITER (vecu sur la tourelle) : Unreal place le pivot du static mesh au ZERO du
monde du FBX, PAS a l'origine de l'objet Blender. Si on exporte la piece la ou elle est
empilee dans la scene (tete a 0.9 m, etc.), le pivot en jeu se retrouve decale et la piece
vise/tourne de travers une fois animee en C++.
La parade : ce script detache chaque piece de son parent (en gardant sa forme/position
visible via KEEP_TRANSFORM) puis amene son ORIGINE -- qui doit DEJA etre son pivot voulu,
mets-la a la main avec Object > Set Origin > Origin to 3D Cursor avant d'exporter -- pile sur
le zero monde. UE importe alors le pivot exactement la ou il a ete modelise.
"""

import bpy
import os

# ----------------------------------------------------------------------------
EXPORT_DIR = ""   # "" = dossier "fbx/" a cote de ce script (ou du .blend si lance sans fichier .py sur disque)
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


def sockets_of(obj):
    return tuple(c for c in obj.children if c.name.startswith("SOCKET_"))


def depth_of(obj):
    """Profondeur dans la hierarchie de parentage (0 = pas de parent). Sert a exporter les
    enfants avant leurs parents (voir avertissement en tete de fichier)."""
    d = 0
    p = obj.parent
    while p is not None:
        d += 1
        p = p.parent
    return d


def export_one(obj, filepath):
    """Exporte UN objet mesh en FBX, pivot force au zero monde (voir piege en tete de fichier)."""
    extras = sockets_of(obj)

    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    if obj.parent:
        bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
    obj.location = (0.0, 0.0, 0.0)               # origine (= pivot) sur le zero monde ; les sockets suivent

    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    for e in extras:
        e.select_set(True)
    bpy.context.view_layer.objects.active = obj

    bpy.ops.export_scene.fbx(
        filepath=filepath,
        use_selection=True,
        object_types={'MESH', 'EMPTY'},          # EMPTY -> les SOCKET_* deviennent des sockets UE
        mesh_smooth_type='FACE',
        add_leaf_bones=False,
        bake_anim=False,
        apply_unit_scale=True,
        use_custom_props=False,
    )
    print("[HP] Exporte : " + filepath)


def targets_to_export():
    """Objets MESH selectionnes, ou a defaut tous les MESH de la scene -- enfants d'abord."""
    selected = [o for o in bpy.context.selected_objects if o.type == 'MESH']
    objs = selected if selected else [o for o in bpy.data.objects if o.type == 'MESH']
    return sorted(objs, key=depth_of, reverse=True)


def main():
    out = resolve_export_dir()
    objs = targets_to_export()
    if not objs:
        print("[HP] Aucun objet MESH a exporter (ni selection, ni scene).")
        return
    for obj in objs:
        export_one(obj, os.path.join(out, obj.name + ".fbx"))
    print("[HP] %d FBX ecrits dans : %s" % (len(objs), out))


if __name__ == "__main__":
    main()
