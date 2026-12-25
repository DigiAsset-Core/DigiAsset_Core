#!/usr/bin/env bash
# Builds and installs the same libjson-rpc-cpp that the Windows release uses.
#
# Ubuntu 22.04 packages version 0.7, whose headers do not compile as C++17, and Qt 6 needs
# C++17.  Version and checksum come from the vcpkg port, so there is one place to update.
#
# usage: packaging/build-libjson-rpc-cpp.sh [install prefix]   (default /usr/local)
set -euo pipefail

PORT="$(cd "$(dirname "$0")" && pwd)/vcpkg-ports/libjson-rpc-cpp"
PREFIX="${1:-/usr/local}"
VERSION=$(sed -n 's/.*"version": "\(.*\)".*/\1/p' "$PORT/vcpkg.json" | tr -d '\r')
SHA512=$(sed -n 's/^ *SHA512 \([0-9a-f]*\).*/\1/p' "$PORT/portfile.cmake")

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
curl -fsSL -o "$WORK/src.tar.gz" "https://github.com/cinemast/libjson-rpc-cpp/archive/v$VERSION.tar.gz"
echo "$SHA512  $WORK/src.tar.gz" | sha512sum -c -
tar -xzf "$WORK/src.tar.gz" -C "$WORK"
SRC="$WORK/libjson-rpc-cpp-$VERSION"
cp "$PORT/CMakeLists.txt" "$PORT/libjson-rpc-cppConfig.cmake" "$SRC/"

cmake -S "$SRC" -B "$WORK/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PREFIX"
cmake --build "$WORK/build" -j"$(nproc)"
if [ -w "$PREFIX" ]; then
  cmake --install "$WORK/build"
else
  sudo cmake --install "$WORK/build"
fi
