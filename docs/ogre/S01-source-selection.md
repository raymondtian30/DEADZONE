# OGRE-Next source selection

Use release v3.0.0 (Eris), commit `75643c3997f5b6d2aa1d7bd8400b9be6736d9908`. The published release includes Apple Silicon unified-memory work for Metal. Using the tag gives the spike a repeatable reference. Verified the tag with git ls-remote. [Official release](https://github.com/OGRECave/ogre-next/releases/tag/v3.0.0)

The official macOS build uses CMake and Xcode, builds the dependency package first, exposes its install prefix as Dependencies, and enables the second-generation samples. Pin the dependency package at `20dd36410a81a2b05214cf37f99e58e00810a291`. Its inventory includes FreeImage (image codecs), FreeType (fonts), SDL2 and OIS (window/input), zlib and zziplib (compression/archives). Fetch SDL2 at the package's gitlink. Cg is Windows-only and the Vulkan shader tools are outside this Metal configuration. [macOS build script](https://github.com/OGRECave/ogre-next/blob/v3.0.0/Scripts/BuildScripts/output/build_ogre_macOS.sh) · [Dependency inventory](https://github.com/OGRECave/ogre-next-deps/blob/20dd36410a81a2b05214cf37f99e58e00810a291/versions.txt)

OGRE's MIT license requires retaining the copyright and permission notice with copies or substantial portions. Bundled libraries and sample media require their own license review before redistribution. [Engine license](https://github.com/OGRECave/ogre-next/blob/v3.0.0/COPYING)
