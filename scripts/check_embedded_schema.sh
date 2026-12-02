#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
PACKAGED="${1:-$ROOT_DIR/package/contents/config/main.xml}"

if [[ $# -ge 2 ]]; then
    EMBEDDED="$2"
else
    QRC_FILE="$ROOT_DIR/plugin/resources.qrc"
    REL_PATH="$(sed -n 's:.*<file[^>]*alias="main\.xml"[^>]*>\([^<]*\)</file>.*:\1:p' "$QRC_FILE" | head -n 1)"
    if [[ -z "$REL_PATH" ]]; then
        echo "ERROR: main.xml resource entry missing in $QRC_FILE" >&2
        exit 1
    fi
    EMBEDDED="$(cd "$(dirname "$QRC_FILE")" && realpath "$REL_PATH")"
fi

if [[ ! -f "$PACKAGED" ]]; then
    echo "ERROR: packaged schema not found: $PACKAGED" >&2
    exit 1
fi
if [[ ! -f "$EMBEDDED" ]]; then
    echo "ERROR: embedded schema not found: $EMBEDDED" >&2
    exit 1
fi

if ! cmp -s "$PACKAGED" "$EMBEDDED"; then
    echo "ERROR: embedded schema ($EMBEDDED) differs from packaged schema ($PACKAGED)" >&2
    exit 1
fi
