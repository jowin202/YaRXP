#!/bin/bash
# Builds a helper program together with all sources of YaRXP (main.cpp is replaced).
# usage: build_tool.sh <source.cpp> <build dir>   -> prints the path of the binary
set -e
SRC=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BUILD=$2
mkdir -p "$BUILD"
cd "$BUILD"
python3 - "$ROOT" "$SRC" <<'PY'
import re, sys
root, src = sys.argv[1], sys.argv[2]
out = []
for line in open(root + '/YaRXP.pro').read().split('\n'):
    m = re.match(r'^(\s+)([A-Za-z][\w/\.\-]*\.(cpp|h|ui|qrc))(\s*\\?)$', line)
    if m:
        f = m.group(2)
        f = src if f == 'main.cpp' else root + '/' + f
        line = m.group(1) + f + m.group(4)
    if re.match(r'^\s*(\w+\s*:\s*)?(RC_ICONS|ICON)\s*=', line): #also "macx: ICON = ..."
        continue
    out.append(line)
open('tool.pro', 'w').write('\n'.join(out) + '\nINCLUDEPATH += ' + root + '\nTARGET = tool\n')
PY
qmake6 tool.pro >/dev/null
make -j"$(nproc 2>/dev/null || sysctl -n hw.ncpu)" >/dev/null #macOS has no nproc
find "$BUILD" -name tool -type f -perm -u+x | head -1
