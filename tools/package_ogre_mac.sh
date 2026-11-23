#!/bin/bash
# V12: stage the Metal build as a self-contained macOS app, build/package/DEADZONE.app:
#   Contents/MacOS/fpsgame-ogre        the game (build/fpsgame-ogre; build it first with make ogre)
#   Contents/Frameworks/               OgreMain, HlmsPbs, HlmsUnlit, the Metal plugin, SDL2 (sdl2-compat) and SDL3
#   Contents/Resources/assets          the game's assets
#   Contents/Resources/ogre-media/Hlms OGRE's HLMS templates (Common, Pbs, Unlit)
# Every library is referenced through @rpath = Contents/Frameworks; the build-tree rpath is removed. Signed ad hoc.
set -eu
: "${OGRE_SOURCE:?Set OGRE_SOURCE (see docs/ogre/P02-build.md)}"
: "${OGRE_BUILD:?Set OGRE_BUILD to the Metal build directory}"
lib="$OGRE_BUILD/lib/macosx"
exe=build/fpsgame-ogre
[ -x "$exe" ] || { echo "Build $exe first (make ogre)" >&2; exit 1; }
sdl2=$(otool -L "$exe" | awk '/libSDL2-2.0.0.dylib/ {print $1}')
sdl3=$(brew --prefix sdl3)/lib/libSDL3.0.dylib
app=build/package/DEADZONE.app
rm -rf "$app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Frameworks" "$app/Contents/Resources/ogre-media/Hlms"
cp "$exe" "$app/Contents/MacOS/fpsgame-ogre"
for f in libOgreMain.3.0.dylib libOgreHlmsPbs.3.0.dylib libOgreHlmsUnlit.3.0.dylib; do cp "$lib/$f" "$app/Contents/Frameworks/"; done
cp "$lib/RenderSystem_Metal.3.0.dylib" "$app/Contents/Frameworks/RenderSystem_Metal.dylib"
cp "$sdl2" "$app/Contents/Frameworks/libSDL2-2.0.0.dylib"
cp "$sdl3" "$app/Contents/Frameworks/libSDL3.dylib"   # sdl2-compat loads @loader_path/libSDL3.dylib
chmod u+w "$app"/Contents/Frameworks/*
cp -R assets "$app/Contents/Resources/assets"
for d in Common Pbs Unlit; do cp -R "$OGRE_SOURCE/Samples/Media/Hlms/$d" "$app/Contents/Resources/ogre-media/Hlms/"; done
# The real minimum macOS: the highest any shipped binary was built for (V14b; brew bottles and the OGRE build target
# the build host unless built otherwise).
minos=$(for f in "$exe" "$app"/Contents/Frameworks/*.dylib; do vtool -show-build "$f" 2>/dev/null | awk '/minos/ {print $2}'; done |
        sort -t. -k1,1n -k2,2n -k3,3n | tail -1)
[ -n "$minos" ] || { echo "Cannot read the binaries' minimum macOS" >&2; exit 1; }
version=$(awk '/^version / {print $2; exit}' README.md)
cat > "$app/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>fpsgame-ogre</string>
<key>CFBundleIdentifier</key><string>com.deadzone.fpsgame</string>
<key>CFBundleName</key><string>DEADZONE</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>LSMinimumSystemVersion</key><string>$minos</string>
<key>CFBundleShortVersionString</key><string>$version</string>
<key>NSHighResolutionCapable</key><true/>
</dict></plist>
PLIST
# Library references: the build tree's rpath out, the bundle's Frameworks in; SDL2 by @rpath.
fix() {
    local f=$1
    while IFS= read -r r; do
        case "$r" in @*) ;; *) install_name_tool -delete_rpath "$r" "$f" ;; esac
    done < <(otool -l "$f" | awk '/cmd LC_RPATH$/ {getline; getline; sub(/^[[:space:]]*path /, ""); sub(/ \(offset [0-9]+\)$/, ""); print}')
}
fix "$app/Contents/MacOS/fpsgame-ogre"
install_name_tool -add_rpath @executable_path/../Frameworks "$app/Contents/MacOS/fpsgame-ogre"
install_name_tool -change "$sdl2" @rpath/libSDL2-2.0.0.dylib "$app/Contents/MacOS/fpsgame-ogre"
for f in "$app"/Contents/Frameworks/*.dylib; do
    fix "$f"
    install_name_tool -id "@rpath/$(basename "$f")" "$f" 2>/dev/null || true
done
# Every reference outside the system must now resolve inside the bundle.
bad=$(for f in "$app/Contents/MacOS/fpsgame-ogre" "$app"/Contents/Frameworks/*.dylib; do
          otool -L "$f" | tail -n +2 | awk '{print $1}' | grep -Ev '^(/System/|/usr/lib/|@rpath/|@loader_path/|@executable_path/)' || true
      done)
[ -z "$bad" ] || { echo "Unbundled references:" >&2; echo "$bad" >&2; exit 1; }
codesign --force --sign - "$app"/Contents/Frameworks/*.dylib
codesign --force --sign - "$app"
echo "$app ($(du -sh "$app" | cut -f1), macOS $minos or later, arm64 only)"
