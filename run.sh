#!/bin/bash
# Run script for FPS Game: installs raylib if needed, builds incrementally, then launches.
set -euo pipefail

cd "$(dirname "$0")"

has_command() {
  command -v "$1" >/dev/null 2>&1
}

as_root() {
  if [ "$(id -u)" -eq 0 ]; then
    "$@"
  else
    sudo "$@"
  fi
}

raylib_installed() {
  if [ "$(uname -s)" = "Darwin" ]; then
    local prefix="${RAYLIB_PREFIX:-}"
    if [ -z "$prefix" ] && has_command brew; then
      prefix="$(brew --prefix raylib 2>/dev/null || true)"
    fi
    [ -n "$prefix" ] && [ -f "$prefix/include/raylib.h" ]
  else
    has_command pkg-config && pkg-config --exists raylib
  fi
}

install_dependencies() {
  if [ "$(uname -s)" = "Darwin" ]; then
    if ! has_command brew; then
      echo "Required dependencies are missing, and Homebrew is not installed." >&2
      echo "Install Homebrew from https://brew.sh, then run ./run.sh again." >&2
      exit 1
    fi
    echo "Installing required dependencies with Homebrew..."
    brew install raylib
    return
  fi

  if has_command apt-get; then
    echo "Installing required dependencies with apt..."
    as_root apt-get update
    as_root apt-get install -y build-essential pkg-config libraylib-dev
  elif has_command dnf; then
    echo "Installing required dependencies with dnf..."
    as_root dnf install -y gcc-c++ make pkgconf-pkg-config raylib-devel
  elif has_command pacman; then
    echo "Installing required dependencies with pacman..."
    as_root pacman -S --needed --noconfirm base-devel pkgconf raylib
  else
    echo "Required dependencies are missing, and no supported package manager was found." >&2
    echo "Install raylib and pkg-config for your Linux distribution, then run ./run.sh again." >&2
    exit 1
  fi
}

if ! raylib_installed || ! has_command make || ! has_command c++; then
  install_dependencies
fi

if ! has_command make || ! has_command c++; then
  echo "A C++ compiler and make are required to build the game." >&2
  echo "Install your platform's C++ build tools, then run ./run.sh again." >&2
  exit 1
fi

./build.sh >/dev/null
exec ./build/fpsgame "$@"
