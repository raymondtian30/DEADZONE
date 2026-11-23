# OGRE-Next browser renderer status

Checked November 18, 2026. The stock OGRE-Next build does not provide a working
Emscripten renderer through its configured GLES2 path. This applies to both the
spike's v3.0.0 release (75643c3) and upstream master (c13fa29, November 15).

| Official source | What the build actually does |
|---|---|
| [v3.0.0 platform selection](https://github.com/OGRECave/ogre-next/blob/75643c3997f5b6d2aa1d7bd8400b9be6736d9908/CMakeLists.txt#L371-L386) and [renderer registration](https://github.com/OGRECave/ogre-next/blob/75643c3997f5b6d2aa1d7bd8400b9be6736d9908/RenderSystems/CMakeLists.txt#L32-L41) | The Emscripten branch requests GLES2. The renderer build comments out the GLES2 subdirectory and explicitly reports that the renderer is broken and skipped. |
| [Upstream master platform selection](https://github.com/OGRECave/ogre-next/blob/c13fa29e69b5f4deb9ef88f145fda239273f88c0/CMakeLists.txt#L361-L378) and [renderer registration](https://github.com/OGRECave/ogre-next/blob/c13fa29e69b5f4deb9ef88f145fda239273f88c0/RenderSystems/CMakeLists.txt#L22-L51) | The current development revision still selects and skips GLES2. Its registered alternatives include desktop GL3+, Metal, Vulkan and the null renderer. |
| [WebGPU discussion with an OGRE-Next maintainer](https://github.com/OGRECave/ogre-next/issues/525#issuecomment-2888642570) | The maintainer describes a prospective port, funding and WGSL work. The discussion supplies no shipping WebGPU backend. |

The repository does contain Emscripten EGL code. Its presence is consistent
with the platform checks above. Renderer registration prevents that code from
establishing a stock browser render path. This was a source verification. No
OGRE-Next Wasm build, community fork, or browser rendering session was tested.

DEADZONE's current Emscripten target uses raylib/WebGL2 and selects the classic
raycaster in main.cpp. Keeping that renderer for web is an option for the owner
at S26. The Metal measurements in S17 establish no browser performance or
shader compatibility result.
