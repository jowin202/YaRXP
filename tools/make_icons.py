#!/usr/bin/env python3
"""
Generates the application icons from icons/yarxp.svg:

    icons/yarxp.ico    Windows (embedded into the .exe via RC_ICONS)
    icons/yarxp.icns   macOS   (copied into the .app bundle via ICON)

Run it after changing icons/yarxp.svg:

    python3 tools/make_icons.py

Requirements:
    - Qt with qmake (qmake6 or qmake) and a C++ compiler, used to build the
      small helper tools/svgrender which renders the SVG with Qt's SVG plugin
    - Pillow (pip install Pillow) to write .ico and .icns
"""

import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SVG = os.path.join(ROOT, "icons", "yarxp.svg")
ICO = os.path.join(ROOT, "icons", "yarxp.ico")
ICNS = os.path.join(ROOT, "icons", "yarxp.icns")
HELPER_SRC = os.path.join(ROOT, "tools", "svgrender")

ICO_SIZES = [16, 24, 32, 48, 64, 128, 256]
ICNS_SIZES = [16, 32, 64, 128, 256, 512, 1024]


def fail(msg):
    print("error: " + msg, file=sys.stderr)
    sys.exit(1)


def find_qmake():
    for name in ("qmake6", "qmake"):
        path = shutil.which(name)
        if path:
            return path
    fail("qmake not found, add the bin directory of your Qt installation to PATH")


def build_helper(build_dir):
    qmake = find_qmake()
    subprocess.run([qmake, os.path.join(HELPER_SRC, "svgrender.pro")], cwd=build_dir, check=True)

    if sys.platform == "win32":
        make = shutil.which("nmake") or shutil.which("jom") or shutil.which("mingw32-make")
    else:
        make = shutil.which("make")
    if not make:
        fail("no make tool found (make / nmake / jom / mingw32-make)")
    subprocess.run([make], cwd=build_dir, check=True)

    for candidate in ("svgrender", "svgrender.exe",
                      os.path.join("release", "svgrender.exe"),
                      os.path.join("debug", "svgrender.exe")):
        path = os.path.join(build_dir, candidate)
        if os.path.isfile(path):
            return path
    fail("svgrender was built, but the executable was not found")


def main():
    try:
        from PIL import Image
    except ImportError:
        fail("Pillow is missing: pip install Pillow")

    if not os.path.isfile(SVG):
        fail(SVG + " not found")

    with tempfile.TemporaryDirectory() as tmp:
        build_dir = os.path.join(tmp, "build")
        png_dir = os.path.join(tmp, "png")
        os.makedirs(build_dir)
        os.makedirs(png_dir)

        print("building svgrender ...")
        helper = build_helper(build_dir)

        sizes = sorted(set(ICO_SIZES + ICNS_SIZES))
        env = dict(os.environ)
        if sys.platform.startswith("linux") and "DISPLAY" not in env and "WAYLAND_DISPLAY" not in env:
            env["QT_QPA_PLATFORM"] = "offscreen"
        print("rendering " + ", ".join(str(s) for s in sizes) + " px ...")
        subprocess.run([helper, SVG, png_dir] + [str(s) for s in sizes], check=True, env=env)

        def png(size):
            return Image.open(os.path.join(png_dir, "%d.png" % size)).convert("RGBA")

        # every size is rendered from the SVG separately (sharper than downscaling)
        largest = max(ICO_SIZES)
        png(largest).save(ICO, format="ICO",
                          sizes=[(s, s) for s in ICO_SIZES],
                          append_images=[png(s) for s in ICO_SIZES if s != largest])
        print("wrote " + os.path.relpath(ICO, ROOT))

        largest = max(ICNS_SIZES)
        png(largest).save(ICNS, format="ICNS",
                          append_images=[png(s) for s in ICNS_SIZES if s != largest])
        print("wrote " + os.path.relpath(ICNS, ROOT))


if __name__ == "__main__":
    main()
