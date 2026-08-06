#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Controle d'un FBX AVANT de l'importer dans Unreal -- sans ouvrir l'editeur.

    python3 docs/check_fbx.py docs/fbx/SK_Scorpion.fbx

Verifie ce qui fait perdre le plus de temps sur un skeletal mesh :
    - la TAILLE EFFECTIVE en centimetres (ce que UE lira vraiment)
    - les os "_end" parasites (export fait avec Add Leaf Bones)
    - la presence de l'os "root" (root motion)
    - la presence d'UV

POURQUOI CE SCRIPT EXISTE (le piege qu'il attrape)
--------------------------------------------------
La taille d'un mesh FBX ne se lit PAS dans les coordonnees des sommets. Blender
peut ranger le facteur metres->centimetres a trois endroits differents selon le
reglage "Apply Scalings" de l'export :

    Apply Scalings = "FBX All"    -> facteur dans l'en-tete (UnitScaleFactor=100),
                                     sommets laisses en metres.
                                     /!\\ UE5 IGNORE cet en-tete -> mesh 100x trop
                                     petit, alors que le fichier "a l'air" correct.
    Apply Scalings = "All Local"  -> facteur dans la transformation de l'objet
                                     (Lcl Scaling=100). C'est ce que UE attend.

Ce script multiplie donc l'etendue des sommets par le Lcl Scaling de l'objet
racine : il donne la taille telle qu'elle arrivera dans Unreal.
"""

import struct
import sys
import zlib


def _read_node(d, o):
    """Lit un noeud FBX binaire (version 7400). Retourne (nom, proprietes, fin, offset_apres_entete)."""
    end, nprops, _plen = struct.unpack_from("<III", d, o)
    o += 12
    nlen = d[o]
    o += 1
    name = d[o:o + nlen].decode("ascii", "replace")
    o += nlen

    props = []
    for _ in range(nprops):
        t = chr(d[o])
        o += 1
        if t in "CBYILFD":
            size = {"C": 1, "B": 1, "Y": 2, "I": 4, "L": 8, "F": 4, "D": 8}[t]
            val = None
            if t == "D":
                val = struct.unpack_from("<d", d, o)[0]
            elif t == "I":
                val = struct.unpack_from("<i", d, o)[0]
            o += size
            props.append((t, val))
        elif t in "fdlbic":
            alen, enc, clen = struct.unpack_from("<III", d, o)
            o += 12
            raw = d[o:o + clen]
            o += clen
            if enc == 1:
                raw = zlib.decompress(raw)
            fmt = {"d": "d", "f": "f", "l": "q", "i": "i", "b": "b", "c": "B"}[t]
            props.append((t, struct.unpack("<%d%s" % (alen, fmt), raw[:alen * struct.calcsize(fmt)])))
        else:                                   # 'S' string / 'R' raw
            slen = struct.unpack_from("<I", d, o)[0]
            o += 4
            props.append((t, d[o:o + slen]))
            o += slen
    return name, props, end, o


def scan(d):
    """Parcourt l'arbre FBX et collecte ce qui nous interesse."""
    out = {"vertices": None, "uv": None, "unit": None, "scalings": [], "models": []}

    def walk(o, stop, path):
        while o < stop:
            if d[o:o + 13] == b"\0" * 13:
                break
            name, props, end, after = _read_node(d, o)
            if end == 0:
                break

            if name == "Vertices" and out["vertices"] is None:
                for t, v in props:
                    if t == "d" and v:
                        out["vertices"] = v
            elif name == "UV" and out["uv"] is None:
                for t, v in props:
                    if t == "d" and v:
                        out["uv"] = v
            elif name == "Model":
                # En FBX BINAIRE le nom vaut b"root\x00\x01Model" -- le separateur est
                # \x00\x01, pas "::" (ca, c'est la forme ASCII du format).
                for t, v in props:
                    if t == "S" and b"\x00\x01" in v:
                        out["models"].append(v.split(b"\x00\x01")[0].decode("ascii", "replace"))
                        break
            elif name == "P" and props:
                key = props[0][1]
                if isinstance(key, bytes):
                    k = key.decode("ascii", "replace")
                    nums = [p[1] for p in props if p[0] == "D" and p[1] is not None]
                    if k == "UnitScaleFactor" and nums:
                        out["unit"] = nums[0]
                    elif k == "Lcl Scaling" and nums and "Objects" in path:
                        out["scalings"].append(nums[0])

            if after < end:
                walk(after, end, path + "/" + name)
            o = end

    walk(27, len(d), "")
    return out


def main(path):
    with open(path, "rb") as f:
        d = f.read()

    if not d.startswith(b"Kaydara FBX Binary"):
        print("ERREUR : ce n'est pas un FBX binaire.")
        return 1

    r = scan(d)
    v = r["vertices"]
    if not v:
        print("ERREUR : aucun sommet trouve.")
        return 1

    # Le scale de l'objet racine : la plus grande valeur de Lcl Scaling rencontree
    # (les os sont a 1.0, l'armature et le mesh portent le facteur d'unite).
    scale = max(r["scalings"]) if r["scalings"] else 1.0

    # On ne nomme PAS les axes : avec bake_space_transform=False (obligatoire sur un
    # skeletal mesh) la conversion d'axes est portee par la rotation de l'objet racine,
    # pas par les donnees -- les sommets restent donc dans le repere Blender. Seules les
    # trois dimensions comptent ici, pas leur ordre.
    dims = sorted(((max(v[i::3]) - min(v[i::3])) * scale for i in range(3)), reverse=True)

    os_tous = sorted(set(r["models"]))
    leaf = [n for n in os_tous if n.endswith("_end")]

    print("Fichier            : %s" % path)
    print("UnitScaleFactor    : %g" % (r["unit"] if r["unit"] is not None else -1))
    print("Lcl Scaling racine : %g" % scale)
    print("")
    print("TAILLE VUE PAR UE5 : %.1f x %.1f x %.1f cm  (la plus grande = la longueur)"
          % tuple(dims))
    print("Sommets            : %d" % (len(v) // 3))
    print("Os / noeuds        : %d" % len(os_tous))
    print("UV                 : %s" % ("oui (%d coords)" % len(r["uv"]) if r["uv"] else "NON -> UE creera un set par defaut"))
    print("Os 'root'          : %s" % ("oui" if "root" in os_tous else "NON -> pas de root motion !"))
    print("Os '_end' parasites: %s" % (", ".join(leaf) if leaf else "aucun"))

    souci = []
    if dims[0] < 10:
        souci.append("Le mesh fait moins de 10 cm : le facteur metres->centimetres n'a pas ete "
                     "applique. Reexporter avec Apply Scalings = 'All Local' (FBX_SCALE_NONE).")
    if leaf:
        souci.append("Reexporter avec Add Leaf Bones decoche.")
    if "root" not in os_tous:
        souci.append("L'os 'root' manque : ne pas exporter avec 'Only Deform Bones'.")

    print("")
    if souci:
        for s in souci:
            print("PROBLEME : " + s)
        return 1
    print("OK -- ce FBX peut etre importe.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else "docs/fbx/SK_Scorpion.fbx"))
