#!/usr/bin/env bash
set -euo pipefail
trap 'echo "::error::AppImage packaging failed at line $LINENO" >&2' ERR
arch=$(uname -m)
case "$arch" in
  x86_64) digest=617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46 ;;
  aarch64) digest=9a72a744d221576c9347ec074243acc5c3c7568896b12714e0e82e9f0bf47900 ;;
  *) exit 1 ;;
esac
# Pin the type-2 runtime bytes even though the upstream release tag moves.
curl -fLsS --retry 3 "https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-$arch" -o runtime.bin
echo "$digest  runtime.bin" | sha256sum -c -

mkdir -p AppDir/usr/{lib,plugins}
cp -a pkg/usr/. AppDir/usr/
cd AppDir
cp usr/share/applications/vexo.desktop .
cp usr/share/icons/hicolor/256x256/apps/vexo.png .
ln -s vexo.png .DirIcon
plugins=$(qmake6 -query QT_INSTALL_PLUGINS)
for plugin in platforms/libqxcb.so xcbglintegrations/libqxcb-egl-integration.so \
              platforms/libqwayland.so wayland-shell-integration/libxdg-shell.so \
              wayland-decoration-client/libbradient.so \
              wayland-graphics-integration-client/libqt-plugin-wayland-egl.so \
              imageformats/libqsvg.so iconengines/libqsvgicon.so; do
  install -Dm755 "$plugins/$plugin" "usr/plugins/$plugin"
done
printf '[Paths]\nPlugins=../plugins\n' > usr/bin/qt.conf

# Keep glibc and the graphics driver stack provided by the host.
ldd usr/bin/vexo usr/bin/vexo-conv usr/plugins/*/*.so > ../dependencies.txt
if grep 'not found' ../dependencies.txt; then exit 1; fi
awk '$2 == "=>" && $3 ~ /^\// {print $3}' ../dependencies.txt | sort -u |
while read -r lib; do
  case "${lib##*/}" in
    libTK*.so.*|libc.so.*|libm.so.*|libdl.so.*|librt.so.*|libpthread.so.*|libresolv.so.*|libutil.so.*|libGL*.so.*|libEGL*.so.*|libOpenGL.so.*|libdrm*.so.*) continue ;;
  esac
  cp -L "$lib" usr/lib/
done
cat > AppRun <<'EOF'
#!/bin/sh
set -eu
root=$(dirname "$(readlink -f "$0")")/usr
export LD_LIBRARY_PATH="$root/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$root/plugins"
export CSF_ShadersDirectory="$root/share/vexo/occt/Shaders"
export CSF_XSMessage="$root/share/vexo/occt/XSMessage"
export CSF_STEPDefaults="$root/share/vexo/occt/XSTEPResource"
export CSF_IGESDefaults="$CSF_STEPDefaults"
if [ "${1:-}" = --convert ]; then
  shift
  exec "$root/bin/vexo-conv" "$@"
fi
exec "$root/bin/vexo" "$@"
EOF
chmod +x AppRun
cd ..
mksquashfs AppDir app.squashfs -noappend -root-owned -no-progress -comp zstd
cat runtime.bin app.squashfs > "$PACKAGE.AppImage"
chmod +x "$PACKAGE.AppImage"
