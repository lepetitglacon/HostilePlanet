#!/usr/bin/env bash
# Re-synchronise le corpus SML Dev Docs depuis la source AsciiDoc amont.
# Usage : ./_regen/sync.sh   (depuis n'importe où)
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"   # .../sml-dev-docs/_regen
DST="$(dirname "$HERE")"                               # .../sml-dev-docs
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

echo ">> Clone sparse du dossier Development..."
git clone --depth 1 --filter=blob:none --sparse \
    https://github.com/satisfactorymodding/Documentation.git "$TMP/repo" >/dev/null 2>&1
git -C "$TMP/repo" sparse-checkout set \
    modules/ROOT/pages/Development antora.yml >/dev/null 2>&1

COMMIT="$(git -C "$TMP/repo" log -1 --format='%h (%ci)')"
echo ">> Source amont : $COMMIT"

echo ">> Conversion Markdown..."
rm -rf "$DST/pages"
python3 "$HERE/convert.py"   "$TMP/repo" "$DST"
python3 "$HERE/gen_index.py" "$DST"

echo ">> Terminé. Pense à mettre à jour le commit figé dans README.md / INDEX.md : $COMMIT"
