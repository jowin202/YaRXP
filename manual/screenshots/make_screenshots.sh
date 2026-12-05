#!/bin/bash
# Creates the demo projects (demo/build_demo.sh), builds screenshots.cpp together with all
# YaRXP sources and renders the screenshots of the manual into images/ (offscreen, no windows).
#
# usage: make_screenshots.sh
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
BUILD=${BUILD_DIR:-/tmp/yarxp_manual_build}
export BUILD_DIR=$BUILD
"$HERE/../demo/build_demo.sh" "$BUILD/projects"
TOOL=$("$HERE/../build_tool.sh" "$HERE/screenshots.cpp" "$BUILD/screenshots")
rm -f "$HERE"/../images/*.png
QT_QPA_PLATFORM=offscreen "$TOOL" "$BUILD/projects/Greenvale" "$BUILD/projects/OtherGame" "$HERE/../images"
