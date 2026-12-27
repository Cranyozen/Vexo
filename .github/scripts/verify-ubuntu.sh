#!/usr/bin/env bash
# Run inside a fresh native Ubuntu container with only the package and test input.
set -euo pipefail
trap 'echo "::error::$1 validation failed at line $LINENO" >&2' ERR
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y --no-install-recommends xvfb xauth fonts-dejavu-core libgl1 libegl1 libopengl0 libgl1-mesa-dri
case "$1" in
  deb)
    apt-get install -y --no-install-recommends /tmp/vexo.deb
    dpkg-query -W vexo
    gui=(/usr/bin/vexo)
    cli=(/usr/bin/vexo-conv)
    ;;
  AppImage)
    # Avoid privileged FUSE mounts while exercising the actual runtime and AppRun.
    gui=(/tmp/vexo.AppImage --appimage-extract-and-run)
    cli=("${gui[@]}" --convert)
    ;;
  *) exit 1 ;;
esac
cd /tmp
export HOME=/tmp
timeout 90 xvfb-run -a "${gui[@]}" --version
timeout 90 xvfb-run -a "${cli[@]}" --version
timeout 90 xvfb-run -a "${cli[@]}" /tmp/cube.step --export /tmp/result.brep
test -s /tmp/result.brep
wc -c /tmp/result.brep

# The image renderer must also work without X11 or a Wayland compositor.
timeout 90 env -u DISPLAY -u WAYLAND_DISPLAY "${cli[@]}" /tmp/cube.step --export /tmp/cube.png
test "$(od -An -tx1 -N8 /tmp/cube.png | tr -d ' ')" = 89504e470d0a1a0a
