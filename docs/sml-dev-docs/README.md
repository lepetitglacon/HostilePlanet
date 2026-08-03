# SML Dev Docs — corpus local

Copie **Markdown** de la section **Development** de la doc officielle Satisfactory Modding
(https://docs.ficsit.app/satisfactory-modding/latest/Development/index.html), convertie depuis
la source AsciiDoc pour être lue directement — par un LLM comme par un humain — sans navigateur.

- **Source** : dépôt [`satisfactorymodding/Documentation`](https://github.com/satisfactorymodding/Documentation),
  dossier `modules/ROOT/pages/Development`.
- **Commit figé** : `397f6e0` (2026-07-19).
- **115 pages** rangées sous [`pages/`](pages/), miroir de l'arborescence d'origine
  (`BeginnersGuide/`, `Cpp/`, `ModLoader/`, `Satisfactory/`, `UnrealEngine/`, `Linux/`,
  `Modeling/`, `EditorTools/`, `Migration/`, + pages générales à la racine).

## Par où commencer

👉 **[INDEX.md](INDEX.md)** — la carte du corpus : un **parcours de démarrage Linux** ordonné,
puis une ligne par page (titre + résumé) regroupée par section.

## Ce qui a été fait à la conversion

Le but est un corpus lisible d'un coup, sans artefacts AsciiDoc :

- `.adoc` → `.md` via [`downdoc`](https://www.npmjs.com/package/downdoc) (résout les `include::`).
- **Attributs de site résolus** : `{cpp}` → `C++`, `{engine-version}` → `5.6.1`, versions Wwise/clang, etc.
- **Liens internes** (`xref:`) réécrits en **liens relatifs `.md`** (ancres préservées) — 166 liens, 0 mort.
- **Liens hors section** (autres modules, `CommunityResources`, `SMLChatCommands`…) → URL absolue
  vers `docs.ficsit.app`.
- **Admonitions** (NOTE / WARNING / IMPORTANT / TIP) → blockquotes Markdown (`> **NOTE**`).
- **Entités échappées** (`&lt;` etc.) rétablies dans les blocs de code.

### Limites connues

- **Images & pièces jointes** ne sont **pas téléchargées** : elles pointent vers
  `docs.ficsit.app/.../_images/…` et `…/_attachments/…` (donc besoin du réseau pour les voir).
- Quelques placeholders **littéraux** restent volontairement en `{…}` : `${workspaceFolder}`
  (VS Code), `{s} {m}` (nom de fichier Wwise), `\{KeyName}` (gabarit de doc). Ce sont des littéraux
  du texte source, pas des attributs.
- Focus **Linux** = mise en avant dans l'INDEX ; **aucune page Windows n'a été supprimée**
  (≈90 % du contenu est agnostique OS et reste utile).

## Re-synchroniser

La doc amont évolue. Pour régénérer ce corpus depuis la dernière version :

```bash
./_regen/sync.sh
```

Le script re-clone (sparse) le dossier `Development`, relance la conversion et régénère `INDEX.md`.
Éditer `_regen/convert.py` si de nouveaux attributs de site apparaissent en amont.
