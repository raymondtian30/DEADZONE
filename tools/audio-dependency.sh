#!/bin/sh
# Reuse the verified web source cache, or fetch just the two licensed headers.
set -eu
file=$1
out=$2
case "$file" in
    miniaudio.h) digest=ac7af4de748b7e26b777f37e01cee313a308a7296a3eb080e2906b320cc55c89 ;;
    stb_vorbis.c) digest=4c7cb2ff1f7011e9d67950446b7eb9ca044f2e464d76bfbb0b84dd2e23e65636 ;;
    *) exit 2 ;;
esac
mkdir -p "$(dirname "$out")"
tmp=$(mktemp "$out.XXXXXX")
trap 'rm -f "$tmp"' EXIT
cached="build/web-deps/raylib-6.2/src/external/$file"
if [ -f "$cached" ]; then cp "$cached" "$tmp"
else curl -fsSL --retry 3 "https://raw.githubusercontent.com/raysan5/raylib/6.2/src/external/$file" -o "$tmp"
fi
printf '%s  %s\n' "$digest" "$tmp" | shasum -a 256 -c - >/dev/null
mv "$tmp" "$out"
