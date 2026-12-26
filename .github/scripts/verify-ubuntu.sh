#!/usr/bin/env bash
# Run inside a fresh native Ubuntu container with only the package and test input.
set -euo pipefail
trap 'echo "::error::$1 validation failed at line $LINENO" >&2' ERR
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y --no-install-recommends xvfb xauth fonts-dejavu-core libgl1 libegl1 libopengl0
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
