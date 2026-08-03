#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Convertit la doc AsciiDoc "Development" de satisfactorymodding/Documentation
en un corpus Markdown optimise LLM.
- downdoc fait la conversion adoc -> md (resout les include::)
- ce script post-traite : attributs de site, liens xref, images, admonitions
Usage: convert.py <src_repo_root> <dst_dir>
"""
import os, re, subprocess, sys, shutil, json

SRC_ROOT = sys.argv[1]
DST = sys.argv[2]
DEV_REL = "modules/ROOT/pages/Development"
DEV_ABS = os.path.join(SRC_ROOT, DEV_REL)
ONLINE_BASE = "https://docs.ficsit.app/satisfactory-modding/latest"

# --- Attributs de site (antora.yml + includes de versions) ---
ATTRS = {
    "cpp": "C++",
    "engine-version": "5.6.1",
    "clang-cc-toolchain-version": "v25 clang-18.1.0-based",
    "wwise-version-major": "2023.1",
    "wwise-version-major-minor": "2023.1.14",
    "wwise-version-full": "2023.1.14.8770",
    "wwise-version-stupid-api-suffix": "3555",
    "suggested-branch": "dev",
    "this-archive-version": "NOT-AN-ARCHIVE",
    "engine-gh-release": "latest",
    "non-breaking-space": " ",
    "zero-width-join": "",
    "literal-backslash": "\\",
    "NoBreakBackslash": "\\",
    "page-toclevels": "3",
    # AsciiDoc built-ins
    "blank": "",
    "empty": "",
    "plus": "+",
    "sp": " ",
    "attachmentsdir": ONLINE_BASE + "/_attachments",
}
# lookup insensible a la casse
ATTRS_CI = {k.lower(): v for k, v in ATTRS.items()}

pages = []
for dirpath, _, files in os.walk(DEV_ABS):
    for f in files:
        if f.endswith(".adoc"):
            pages.append(os.path.join(dirpath, f))

# On ne genere PAS de .md pour les fragments _includes/ (ils sont inlines par downdoc)
def is_partial(p):
    return "/_includes/" in p.replace("\\", "/")

converted = []
for src in pages:
    if is_partial(src):
        continue
    r = subprocess.run(["npx", "-y", "downdoc", src],
                       capture_output=True, text=True)
    md_src = src[:-5] + ".md"
    if not os.path.exists(md_src):
        print("!! downdoc a echoue:", src, r.stderr[:200], file=sys.stderr)
        continue
    converted.append((src, md_src))

# --- Post-traitement ---
ATTR_RE = re.compile(r"\{([A-Za-z0-9_-]+)\}")
# lien markdown vers un .adoc : [txt](path.adoc#anchor)
LINK_RE = re.compile(r"\]\(([^)\s]+?\.adoc)(#[^)\s]*)?\)")
# image markdown ![alt](path) ou reste image::
IMG_RE = re.compile(r"!\[([^\]]*)\]\(([^)\s]+)\)")

def sub_attrs(text):
    def repl(m):
        k = m.group(1).lower()
        return ATTRS_CI.get(k, m.group(0))  # laisse tel quel si inconnu
    return ATTR_RE.sub(repl, text)

# xref residuels non convertis par downdoc :
#   xref::/Development/Path.adoc#anchor[Text]   (double colon, chemin absolu)
XREF_RES_RE = re.compile(r"xref::(/[^\[\s#]+\.adoc)(#[^\[\s]*)?\[([^\]]*)\]")

def fix_xref_residuals(text, dst_md):
    def repl(m):
        path = m.group(1).lstrip("/")   # Development/...
        anchor = m.group(2) or ""
        label = m.group(3)
        return "[" + label + rel_md_target(dst_md, path, anchor)
    text = XREF_RES_RE.sub(repl, text)
    text = text.replace("xref:[", "[")   # cas malforme "xref:[Text](url)"
    return text

def rel_md_target(src_md, adoc_target, anchor):
    """adoc_target est le chemin ecrit dans le lien (module-relatif Antora)."""
    t = adoc_target.replace("\\", "/")
    anchor = anchor or ""
    if t.startswith("Development/"):
        inside = t[len("Development/"):]  # ex: ModLoader/ModModules.adoc
        dst_page = os.path.join(DST_PAGES, inside[:-5] + ".md")
        rel = os.path.relpath(dst_page, os.path.dirname(src_md))
        return "](" + rel + anchor + ")"
    else:
        # autre module / page hors Development -> lien vers la doc en ligne
        url = ONLINE_BASE + "/" + t[:-5] + ".html"
        return "](" + url + anchor + ")"

DST_PAGES = os.path.join(DST, "pages")

# downdoc rend les admonitions en HTML :
#   <dl><dt><strong>LABEL</strong></dt><dd> ...corps... </dd></dl>
# corps sans <dl>/<dd> imbrique -> matche l'admonition la plus interne
ADMON_RE = re.compile(
    r"<dl><dt><strong>((?:(?!</?d[ld]>).)*?)</strong></dt><dd>"
    r"((?:(?!</?d[ld]>).)*?)</dd></dl>",
    re.DOTALL)

def clean_html(text):
    def admon(m):
        label = m.group(1).strip()
        body = m.group(2).strip("\n")
        lines = body.split("\n")
        quoted = "\n".join(("> " + l) if l.strip() else ">" for l in lines)
        return "> **" + label + "**\n>\n" + quoted
    # boucle : resout les admonitions imbriquees de l'interieur vers l'exterieur
    prev = None
    while prev != text:
        prev = text
        text = ADMON_RE.sub(admon, text)
    # filet de securite : fragments d'admonition mal formes (ex. dans un tableau)
    text = re.sub(r"<dl><dt><strong>(.*?)</strong></dt><d[dt]?[ >]",
                  r"**\1 :** ", text, flags=re.DOTALL)
    text = re.sub(r"\n*</dd>\s*</dl>", "", text)
    text = re.sub(r"</?(dl|dt|dd)>", "", text)
    text = re.sub(r"</?strong>", "**", text)
    # entites HTML echappees par downdoc (surtout dans le code)
    for a, b in (("&lt;", "<"), ("&gt;", ">"), ("&amp;", "&"),
                 ("&quot;", '"'), ("&#8230;", "..."), ("&hellip;", "...")):
        text = text.replace(a, b)
    # balises inline residuelles
    text = re.sub(r"</?mark>", "", text)
    text = re.sub(r"<br\s*/?>", "  \n", text)
    return text

for src, md_src in converted:
    with open(md_src, encoding="utf-8") as fh:
        text = fh.read()

    rel_from_dev = os.path.relpath(md_src, DEV_ABS)  # ex: Cpp/setup.md
    dst_md = os.path.join(DST_PAGES, rel_from_dev)

    text = fix_xref_residuals(text, dst_md)
    text = sub_attrs(text)

    def link_repl(m, _dst=dst_md):
        return rel_md_target(_dst, m.group(1), m.group(2))
    text = LINK_RE.sub(link_repl, text)

    def img_repl(m):
        alt, path = m.group(1), m.group(2)
        if path.startswith("http"):
            return m.group(0)
        # image Antora -> _images en ligne
        name = path.split("/")[-1]
        return "![%s](%s/_images/%s)" % (alt, ONLINE_BASE, name)
    text = IMG_RE.sub(img_repl, text)
    text = clean_html(text)

    os.makedirs(os.path.dirname(dst_md), exist_ok=True)
    with open(dst_md, "w", encoding="utf-8") as fh:
        fh.write(text)

print(json.dumps({"converted": len(converted), "dst": DST_PAGES}))
