#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
if [[ $# -gt 0 ]]; then
    FILES=("$@")
else
    FILES=("$ROOT_DIR"/package/contents/ui/config*.qml)
fi

# Strip comments before checking for Hub identifier/imports so prose comments don't false-positive.
for f in "${FILES[@]}"; do
    if sed 's://.*$::' "$f" | grep -nE '\bHub\b'; then
        printf 'Settings page %s must not import or reference Hub.\n' "$f" >&2
        exit 1
    fi
done
