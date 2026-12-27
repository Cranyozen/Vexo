#!/usr/bin/env bash
# Build the unmodified OCCT release with its desktop EGL backend.
set -euo pipefail
prefix=$(realpath -m "${1:-deps/occt}")
if [[ -n ${OCCT_SOURCE:-} ]]; then OCCT_SOURCE=$(realpath "$OCCT_SOURCE"); fi
work=${2:-"$PWD/build-occt"}
mkdir -p "$work"
cd "$work"
if [[ -z ${OCCT_SOURCE:-} ]]; then
  curl -fsSL --retry 3 https://codeload.github.com/Open-Cascade-SAS/OCCT/tar.gz/V7_9_3 -o occt.tar.gz
  echo '5ecf094ec6b12d5413dfb851d8c3590c354058aee556e32e408bdfbf8c357d57  occt.tar.gz' | sha256sum -c -
  tar -xzf occt.tar.gz
  OCCT_SOURCE="$PWD/OCCT-7_9_3"
fi
cmake -S "$OCCT_SOURCE" -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" \
  -DCMAKE_INSTALL_RPATH='$ORIGIN' -DINSTALL_DIR_LIB=lib \
  -DINSTALL_DIR_CMAKE=lib/cmake/opencascade -DINSTALL_DIR_RESOURCE=share/opencascade/resources \
  -DBUILD_USE_PCH=ON -DBUILD_MODULE_Draw=OFF -DBUILD_MODULE_DETools=OFF \
  -DUSE_XLIB=OFF -DUSE_OPENGL=ON -DUSE_FREEIMAGE=ON -DUSE_FREETYPE=ON -DUSE_RAPIDJSON=ON -DUSE_DRACO=ON
cmake --build build --target install --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-$(nproc)}"
