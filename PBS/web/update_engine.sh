#!/bin/bash
# Takes the browser engine of Essentials Web (essential-port) into YaRXP.
#
# Builds the TypeScript engine with Vite into a temporary folder (essential-port itself
# is not changed), copies the result into PBS/web/engine/ and writes PBS/web/engine.qrc.
# Node.js is only needed for this step; YaRXP ships the compiled engine as Qt resource.
#
# usage: update_engine.sh <essential-port folder>
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
PORT=$(cd "${1:?usage: update_engine.sh <essential-port folder>}" && pwd)
ENGINE="$PORT/engine"
[ -f "$ENGINE/vite.config.ts" ] || { echo "no essential-port engine in $PORT" >&2; exit 1; }

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
cd "$ENGINE"
[ -d node_modules ] || npm install --no-fund --no-audit
npx vite build --logLevel warn --outDir "$TMP/dist" --emptyOutDir

rm -rf "$HERE/engine"
cp -R "$TMP/dist" "$HERE/engine"

VERSION="$(git -C "$PORT" log -1 --format='%h %cd' --date=short 2>/dev/null || echo unknown)"
if [ -n "$(git -C "$PORT" status --porcelain -- engine/src engine/index.html 2>/dev/null)" ]; then
    VERSION="$VERSION (modified)"
fi
echo "$VERSION" > "$HERE/engine/VERSION"

{
    echo '<RCC>'
    echo '    <qresource prefix="/web">'
    (cd "$HERE" && find engine -type f | LC_ALL=C sort | sed 's|.*|        <file>&</file>|')
    echo '    </qresource>'
    echo '</RCC>'
} > "$HERE/engine.qrc"

echo "Engine $VERSION -> $HERE/engine"
