#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Genere INDEX.md (carte du corpus) a partir des pages Markdown converties."""
import os, re, glob, sys

DST = sys.argv[1]                      # .../sml-dev-docs
PAGES = os.path.join(DST, "pages")

# Ordre + libelles des sections (dossiers de premier niveau)
SECTIONS = [
    ("BeginnersGuide", "Guide du debutant", "Parcours pas-a-pas : setup projet, structure du starter, premier mod complet (SimpleMod), publication."),
    ("Cpp",            "C++",               "Mise en place du toolchain C++, cookbook, hooking, debugging, recuperation de donnees Blueprint."),
    ("ModLoader",      "SML (ModLoader)",   "APIs de Satisfactory Mod Loader : subsystems, modules, registres, hooks Blueprint, config, logging, chat commands."),
    ("Satisfactory",   "Systemes du jeu",   "Sous-systemes concrets du jeu a etendre : inventaire, crafting, connecteurs, reseau electrique, sauvegarde, holograms, multijoueur..."),
    ("UnrealEngine",   "Unreal Engine",     "Notions UE5 utiles au modding : code, Blueprints, CoreRedirects, classes de string, ressources d'apprentissage."),
    ("Linux",          "Linux",             "Setup de l'environnement de dev sous Linux et integration continue Linux. >>> Cle pour ce projet <<<"),
    ("Modeling",       "Modelisation 3D",   "Import de meshes, materiaux principaux du jeu, projection Panini, conventions de style."),
    ("EditorTools",    "Outils editeur",    "Outils de l'editeur fournis par SML (SMLEditor, editeur d'arbre de recherche, tests de fonctionnalites)."),
    ("Migration",      "Migrations",        "Guides de migration de code (hooks Blueprint, Simple Construction Script)."),
    ("_root_",         "Pages generales",   "Concepts de modding, extraction/reutilisation des fichiers du jeu, dependances, localisation, mises a jour de version SML."),
]

def title_and_desc(path):
    """Titre = 1er heading; desc = 1er paragraphe non vide, tronque."""
    title = os.path.splitext(os.path.basename(path))[0]
    desc = ""
    lines = open(path, encoding="utf-8").read().splitlines()
    for i, ln in enumerate(lines):
        if ln.startswith("# "):
            title = ln[2:].strip()
            # cherche 1er paragraphe apres
            for ln2 in lines[i+1:]:
                s = ln2.strip()
                if not s: continue
                if s.startswith(("#", "|", "!", ">", "```", "*", "-", ":")): continue
                # nettoyer liens markdown -> texte
                s = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", s)
                s = re.sub(r"[`*_]", "", s)
                desc = s
                break
            break
    if len(desc) > 155:
        desc = desc[:152].rsplit(" ", 1)[0] + "..."
    return title, desc

# Regrouper les pages par section
all_md = sorted(glob.glob(os.path.join(PAGES, "**/*.md"), recursive=True))
by_section = {s[0]: [] for s in SECTIONS}
for p in all_md:
    rel = os.path.relpath(p, PAGES)
    top = rel.split(os.sep)[0]
    key = top if top in by_section and top != rel else ("_root_" if os.sep not in rel else top)
    if key not in by_section:
        key = top
    by_section.setdefault(key, []).append((rel, p))

out = []
out.append("# Index — Doc de developpement SML (corpus local)\n")
out.append("Corpus Markdown de la doc officielle **Development** de Satisfactory Modding, "
           "converti pour lecture directe (par un LLM ou a la main). "
           "Focus Linux : voir le parcours ci-dessous.\n")
out.append("> Source : `satisfactorymodding/Documentation`, dossier "
           "`modules/ROOT/pages/Development` — commit `397f6e0` (2026-07-19). "
           "Voir [README.md](README.md) pour re-synchroniser.\n")

# --- Parcours Linux recommande ---
out.append("## Parcours de demarrage (Linux)\n")
linux_path = [
    ("pages/Linux/LinuxSetup.md", "Installer l'environnement de dev complet sous Linux (toolchain, moteur modde, dependances)."),
    ("pages/BeginnersGuide/StarterProjectStructure.md", "Comprendre la structure du starter project une fois installe."),
    ("pages/BeginnersGuide/project_setup.md", "Configurer le projet et generer les fichiers (etapes agnostiques + specifiques)."),
    ("pages/Cpp/setup.md", "Mettre en place la compilation C++ (UBT, modules, targets)."),
    ("pages/BeginnersGuide/SimpleMod/index.md", "Construire un premier mod complet de bout en bout."),
    ("pages/ModLoader/index.md", "Explorer les APIs SML une fois les bases acquises."),
    ("pages/Linux/LinuxCi.md", "Automatiser les builds Linux en CI."),
]
for i, (rel, why) in enumerate(linux_path, 1):
    name = os.path.basename(rel)[:-3]
    out.append(f"{i}. **[{name}]({rel})** — {why}")
out.append("")

# --- Carte complete par section ---
out.append("## Carte complete du corpus\n")
for key, label, blurb in SECTIONS:
    entries = by_section.get(key, [])
    if not entries:
        continue
    out.append(f"### {label}\n")
    out.append(f"_{blurb}_\n")
    for rel, p in sorted(entries):
        title, desc = title_and_desc(p)
        link = "pages/" + rel.replace(os.sep, "/")
        line = f"- [{title}]({link})"
        if desc:
            line += f" — {desc}"
        out.append(line)
    out.append("")

with open(os.path.join(DST, "INDEX.md"), "w", encoding="utf-8") as fh:
    fh.write("\n".join(out) + "\n")
print("INDEX.md ecrit :", sum(len(v) for v in by_section.values()), "pages")
