#!/usr/bin/env bash
# Build ISE-LTS-<version>-x86_64.AppImage (Qt bundled via linuxdeploy-plugin-qt).
# Requires: cmake, ninja, g++, Qt6 dev (qt6-base-dev libqt6svg6-dev), curl.
# Usage: bash scripts/package-linux-appimage.sh [build-dir]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="${1:-$ROOT/build-appimage}"
VER="$(sed -n 's/^project(ISELTS VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt")"
cmake -S "$ROOT" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$BUILD" -j"$(nproc)" >/dev/null
TOOLS="$BUILD/linuxdeploy"
mkdir -p "$TOOLS"
for t in linuxdeploy linuxdeploy-plugin-qt; do
  if [ ! -x "$TOOLS/$t-x86_64.AppImage" ]; then
    curl -sSL -o "$TOOLS/$t-x86_64.AppImage" \
      "https://github.com/linuxdeploy/$t/releases/download/continuous/$t-x86_64.AppImage"
    chmod +x "$TOOLS/$t-x86_64.AppImage"
  fi
done
APPDIR="$BUILD/AppDir"
rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/share/icons/hicolor/512x512/apps"
cp "$BUILD/iselts" "$APPDIR/usr/bin/iselts"
cp "$ROOT/docs/appicon-preview.png" "$APPDIR/usr/share/icons/hicolor/512x512/apps/iselts.png"
cp "$ROOT/docs/appicon-preview.png" "$APPDIR/iselts.png"
cat > "$APPDIR/iselts.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=ISE(LTS)
Comment=BASYS2 (Spartan-3E) native FPGA tool
Exec=iselts
Icon=iselts
Categories=Development;Electronics;
Terminal=false
DESKTOP
export QMAKE="${QMAKE:-$(command -v qmake6 || echo /usr/lib/qt6/bin/qmake6)}"
export APPIMAGE_EXTRACT_AND_RUN=1
export PATH="$TOOLS:$PATH"
cd "$BUILD"
"$TOOLS/linuxdeploy-x86_64.AppImage" --appdir "$APPDIR" --plugin qt --output appimage \
  --desktop-file "$APPDIR/iselts.desktop" --icon-file "$APPDIR/iselts.png" >/dev/null 2>&1
OUT="$(ls -t "$BUILD"/*.AppImage | head -1)"
FINAL="$ROOT/dist/ISE-LTS-$VER-x86_64.AppImage"
mkdir -p "$ROOT/dist"
mv "$OUT" "$FINAL"
echo "$FINAL"