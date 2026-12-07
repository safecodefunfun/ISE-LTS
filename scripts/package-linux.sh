#!/usr/bin/env bash
# ISE(LTS) Linux 便携版打包（在装有 Qt6 的开发机上运行）
# 用法: bash scripts/package-linux.sh [版本号]
set -euo pipefail
VERSION="${1:-0.4.0}"
REPO="$(cd "$(dirname "$0")/.." && pwd)"
EXE="$REPO/build/iselts"
[ -f "$EXE" ] || { echo "先编译: cmake --build build"; exit 1; }

DIST="$REPO/dist/ISE-LTS-$VERSION-linux64"
rm -rf "$DIST"
mkdir -p "$DIST/lib" "$DIST/examples/blinky"
cp "$EXE" "$DIST/"
cp "$REPO/README.md" "$REPO/LICENSE" "$DIST/"
cp "$REPO/examples/blinky/top.v" "$REPO/examples/blinky/basys2.ucf" "$REPO/examples/blinky/blinky.ilsproj" "$DIST/examples/blinky/"

# 收集 Qt 与编译器运行库
ldd "$EXE" | awk '/=>/ {print $3}' | grep -E 'libQt6|libstdc\+\+|libgcc' | while read -r lib; do
  [ -f "$lib" ] && cp -L "$lib" "$DIST/lib/"
done
# Qt 平台插件
QT_PLUGINS="$(qmake6 -query QT_INSTALL_PLUGINS 2>/dev/null || qmake -query QT_INSTALL_PLUGINS)"
mkdir -p "$DIST/plugins/platforms"
cp "$QT_PLUGINS/platforms/libqxcb.so" "$DIST/plugins/platforms/" 2>/dev/null || true
ldd "$DIST/plugins/platforms/libqxcb.so" 2>/dev/null | awk '/=>/ {print $3}' | grep -E 'libQt6|libxcb' | while read -r lib; do
  [ -f "$lib" ] && cp -Ln "$lib" "$DIST/lib/" 2>/dev/null || true
done

cat > "$DIST/iselts.sh" <<'EOF'
#!/usr/bin/env bash
HERE="$(cd "$(dirname "$0")" && pwd)"
export LD_LIBRARY_PATH="$HERE/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$HERE/plugins"
exec "$HERE/iselts" "$@"
EOF
chmod +x "$DIST/iselts.sh"

tar -czf "$REPO/dist/ISE-LTS-$VERSION-linux64.tar.gz" -C "$REPO/dist" "ISE-LTS-$VERSION-linux64"
echo "打包完成: $REPO/dist/ISE-LTS-$VERSION-linux64.tar.gz"