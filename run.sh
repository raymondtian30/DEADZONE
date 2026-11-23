#!/bin/bash
# Install the native game's prerequisites, build incrementally, and launch.
set -euo pipefail
cd "$(dirname "$0")"

# V15: on macOS the Metal build is the default when its SDK is configured (OGRE_SOURCE and OGRE_BUILD, see
# docs/ogre/P02-build.md); otherwise, and on Linux, the legacy renderer.
if [[ ${1:-} != --renderer && ${DEADZONE_RENDERER:-} != legacy && $(uname -s) == Darwin && -n ${OGRE_SOURCE:-} && -n ${OGRE_BUILD:-} ]]; then
  set -- --renderer ogre "$@"
fi
if [[ ${1:-} == --renderer ]]; then
  case ${2:-} in
    ogre)
      shift 2
      make ogre
      exec ./build/fpsgame-ogre "$@"
      ;;
    legacy) shift 2; export DEADZONE_RENDERER=legacy ;;
    *) echo "Usage: ./run.sh [--renderer legacy|ogre] [game options]" >&2; exit 2 ;;
  esac
fi

has_command() { command -v "$1" >/dev/null 2>&1; }
as_root() {
  if [ "$(id -u)" -eq 0 ]; then "$@"; else sudo "$@"; fi
}

local_prefix=build/native-deps
install_local_raylib() (
  set -e
  local work archive expected
  work=$(mktemp -d)
  trap 'rm -rf "$work"' EXIT
  archive="$work/raylib.tar.gz"
  expected=df7a13129b1bec9e73a6962efff170beba310ee6eab8f94cd000b7316b4db5ee
  curl -fL --retry 3 https://codeload.github.com/raysan5/raylib/tar.gz/refs/tags/6.2 -o "$archive"
  if has_command sha256sum; then
    echo "$expected  $archive" | sha256sum -c -
  else
    echo "$expected  $archive" | shasum -a 256 -c -
  fi
  tar -xzf "$archive" -C "$work"
  local src="$work/raylib-6.2/src"
  make -C "$src" -j4 PLATFORM=PLATFORM_DESKTOP
  mkdir -p "$local_prefix/lib" "$local_prefix/include"
  cp "$src"/{raylib,raymath,rlgl}.h "$local_prefix/include/"
  cp "$src/libraylib.a" "$local_prefix/lib/"
)

has_raylib_archive() {
  [ -f "$1/include/raylib.h" ] && [ -f "$1/lib/libraylib.a" ]
}

if [ "$(uname -s)" = Darwin ]; then
  if ! xcrun --find clang++ >/dev/null 2>&1 || ! xcrun --find make >/dev/null 2>&1; then
    xcode-select --install
    echo "Finish the Command Line Tools installer, then run ./run.sh again." >&2
    exit 1
  fi
  if [ -z "${RAYLIB_PREFIX:-}" ]; then
    if has_raylib_archive "$local_prefix"; then
      RAYLIB_PREFIX=$local_prefix
    elif has_command brew; then
      RAYLIB_PREFIX=$(brew --prefix raylib)
    else
      RAYLIB_PREFIX=$local_prefix
    fi
  fi
  if ! has_raylib_archive "$RAYLIB_PREFIX"; then
    if has_command brew && [ "$RAYLIB_PREFIX" = "$(brew --prefix raylib)" ]; then
      brew install raylib
    else
      install_local_raylib
      RAYLIB_PREFIX=$local_prefix
    fi
  fi
  export RAYLIB_PREFIX
else
  export PKG_CONFIG_PATH="$PWD/$local_prefix/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
  if ! has_command make || ! has_command g++ || ! pkg-config --exists raylib gl 2>/dev/null; then
    if has_command apt-get; then
      as_root apt-get update
      as_root apt-get install -y build-essential pkg-config libgl-dev
      if ! pkg-config --exists raylib; then
        if apt-cache show libraylib-dev >/dev/null 2>&1; then
          as_root apt-get install -y libraylib-dev
        else
          as_root apt-get install -y curl libx11-dev libxrandr-dev libxi-dev libxcursor-dev libxinerama-dev
          install_local_raylib
          mkdir -p "$local_prefix/lib/pkgconfig"
          cat > "$local_prefix/lib/pkgconfig/raylib.pc" <<PC
Name: raylib
Description: raylib desktop static library
Version: 6.2
Libs: -L$local_prefix/lib -lraylib
Cflags: -I$local_prefix/include
PC
        fi
      fi
    elif has_command dnf; then
      as_root dnf install -y gcc-c++ make pkgconf-pkg-config raylib-devel mesa-libGL-devel
    elif has_command pacman; then
      as_root pacman -S --needed --noconfirm base-devel pkgconf raylib libglvnd
    else
      echo "Install make, g++, pkg-config, raylib and OpenGL development libraries for this distribution." >&2
      exit 1
    fi
  fi
fi

./build.sh >/dev/null
exec ./build/fpsgame "$@"
