#include "GlCanvas.h"

#include "FirstPerson.h"
#include "StbFonts.h"
#include "Compositor/OgreCompositorWorkspace.h"
#include "Compositor/Pass/OgreCompositorPass.h"
#include "Compositor/Pass/PassScene/OgreCompositorPassSceneDef.h"
#include "OgreTextureGpu.h"
#include "OgreRenderSystem.h"
#include "OgreRoot.h"
#include "OgreWindow.h"

#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#define GL_GLEXT_PROTOTYPES
#include <GL/glcorearb.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
struct Vertex { float x, y; RGBA color; float u{}, v{}; };
using CanvasTex = GLuint;
struct CanvasClip { uint32_t x, y, width, height; };
struct Batch { size_t start, count; CanvasClip clip; CanvasTex texture; bool smooth; };

GLuint compile(GLenum type, const std::string& source) {
    const GLuint s = glCreateShader(type);
    const char* text = source.c_str();
    glShaderSource(s, 1, &text, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        throw std::runtime_error(std::string("GL canvas shader: ") + log);
    }
    return s;
}
GLuint program(const std::string& vs, const std::string& fs) {
    const GLuint p = glCreateProgram();
    const GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
    glAttachShader(p, v);
    glAttachShader(p, f);
    glBindAttribLocation(p, 0, "aPos");
    glBindAttribLocation(p, 1, "aColour");
    glBindAttribLocation(p, 2, "aUv");
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096];
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        throw std::runtime_error(std::string("GL canvas link: ") + log);
    }
    return p;
}

const char* kCanvasVs = R"(#version 330 core
in vec2 aPos;
in vec4 aColour;
in vec2 aUv;
uniform vec2 uSize;
out vec4 vColour;
out vec2 vUv;
void main() {
    gl_Position = vec4(aPos / uSize * vec2(2.0, -2.0) + vec2(-1.0, 1.0), 0.0, 1.0);
    vColour = aColour;
    vUv = aUv;
}
)";
const char* kCanvasFs = R"(#version 330 core
in vec4 vColour;
in vec2 vUv;
uniform sampler2D uTex;
out vec4 fragColour;
void main() {
    vec4 rgba = vColour * texture(uTex, vUv);
    vec3 c = rgba.rgb;
    fragColour = vec4(mix(pow((c + 0.055) / 1.055, vec3(2.4)), c / 12.92, step(c, vec3(0.04045))), rgba.a);
}
)";

// The lens programs: a triangle over the target; vUv is legacy's fragTexCoord ((0, 0) bottom left, y up).
const char* kFullVs = R"(#version 330 core
out vec2 vUv;
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vUv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";
const char* kLensCommon = R"(#version 330 core
#define float2 vec2
#define float3 vec3
#define float4 vec4
#define int4 ivec4
in vec2 vUv;
out vec4 fragColour;
uniform int uSceneTopFirst;   // OGRE's render texture top row first: read it upside down
float2 flip(float2 uv) { return float2(uv.x, 1.0 - uv.y); }
float2 sceneUV(float2 uv) { return uSceneTopFirst != 0 ? flip(uv) : uv; }
float glmod(float x, float y) { return x - y * floor(x / y); }
float2 glmod(float2 x, float2 y) { return x - y * floor(x / y); }
float3 toLinear(float3 c) { c = clamp(c, 0.0, 1.0); return mix(pow((c + 0.055) / 1.055, float3(2.4)), c / 12.92, step(c, float3(0.04045))); }
// The frame's copy holds display values (a plain RGBA8 texture: no decode), as legacy's maths wants.
float4 scene(sampler2D t, float2 uv, float lod) { return textureLod(t, uv, lod); }
)";
const char* kBrightFs = R"(
uniform sampler2D uScene;
uniform float uThreshold;
uniform vec2 uOutputSize;
vec3 extractLight(vec3 c) {
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    return c * smoothstep(uThreshold, 1.0, max(l, max(c.r, max(c.g, c.b)) * 0.92));
}
void main() {
    ivec2 size = textureSize(uScene, 0);
    vec2 footprint = vec2(size) / uOutputSize;
    if (all(lessThanEqual(footprint, vec2(2.0)))) {
        fragColour = vec4(extractLight(scene(uScene, sceneUV(vUv), 0.0).rgb), 1.0);
        return;
    }
    vec2 start = floor(sceneUV(vUv) * uOutputSize) * footprint;
    vec2 stop = min(start + footprint, vec2(size));
    vec3 sum = vec3(0);
    for (int y = int(start.y); float(y) < stop.y; ++y)
        for (int x = int(start.x); float(x) < stop.x; ++x) {
            vec2 q = vec2(x,y);
            vec2 w = min(q+1.0,stop) - max(q,start);
            sum += extractLight(texelFetch(uScene, ivec2(x,y), 0).rgb) * w.x * w.y;
        }
    fragColour = vec4(sum / (footprint.x * footprint.y), 1.0);
}
)";
const char* kCopyFs = R"(
uniform sampler2D uSrc;
void main() { fragColour = float4(toLinear(texture(uSrc, vUv).rgb), 1.0); }
)";
// The aim focus works in the frame's own texture coordinates (its weight is symmetric, so orientation does not matter).
const char* kFocusDownFs = R"(
uniform sampler2D uScene;
uniform float4 uSize;   // logical w, h, small w, h
void main() {
    float2 base = floor(vUv * uSize.zw) * 4.0;
    float3 sum = float3(0.0);
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 4; ++i) sum += scene(uScene, (base + float2(i, j) + 0.5) / uSize.xy, 0.0).rgb;
    fragColour = float4(sum / 16.0, 1.0);
}
)";
const char* kFocusBoxFs = R"(
uniform sampler2D uSrc;
uniform float4 uSize;
uniform float uAcross;
void main() {
    float2 step = (uAcross > 0.5 ? float2(1.0, 0.0) : float2(0.0, 1.0)) / uSize.zw;
    float3 c = texture(uSrc, vUv - step).rgb + texture(uSrc, vUv).rgb + texture(uSrc, vUv + step).rgb;
    fragColour = float4(floor(c / 3.0 * 255.0) / 255.0, 1.0);
}
)";
const char* kFocusBlendFs = R"(
uniform sampler2D uScene;
uniform sampler2D uSoft;
uniform float uStrength;
void main() {
    float3 sharp = scene(uScene, vUv, 0.0).rgb;
    float t = (length(vUv * 2.0 - 1.0) - 0.3) / 0.55;
    float w = t > 0.0 ? smoothstep(0.0, 1.0, min(1.0, t)) * uStrength : 0.0;
    fragColour = float4(toLinear(mix(sharp, texture(uSoft, vUv).rgb, w)), 1.0);
}
)";
const char* kLensFs1 = R"(
layout(std140) uniform Lens {
    float4 a, b, c, vig, nvg, res, flash;
    int4 drops;
    float4 dropA[64];
    float4 dropB[64];
} u;
uniform sampler2D texture0;   // the frame (sRGB: decoded, re-encoded by scene())
uniform sampler2D uBright;
uniform sampler2D uDirt;
uniform sampler2D uPrev;
bool sweat0(float kind) { return kind > 0.5 && kind < 1.5; }
float hash12(float2 p) { return fract(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453); }
float tube(float L, float haloL, float avgL, float gainIn) {
    float gain = gainIn * 5.0 / (1.0 + avgL * gainIn * 5.0 * 1.2);
    float e = L * gain + smoothstep(0.35, 0.85, haloL) * 0.9 + 0.03;
    return 1.0 - exp(-e * 1.5);
}
float2 warp(float2 uv, float k, float aspect) {
    float2 p = uv * 2.0 - 1.0;
    float2 q = float2(p.x * aspect, p.y);
    p *= (1.0 + k * dot(q, q)) / (1.0 + k * aspect * aspect);
    return p * 0.5 + 0.5;
}
void main() {
@BODY@
}
)";

struct Uniforms {   // as MetalLens.mm's, std140
    float a[4], b[4], c[4], vig[4], nvg[4], res[4], flash[4];
    int drops[4];
    float dropA[lens::Params::kMaxDrops * 4];
    float dropB[lens::Params::kMaxDrops * 4];
};
} // namespace

struct Canvas::FontSlot {
    struct Entry {
        float left, top, advance, width, height;
        float u0, v0, u1, v1;
    };
    std::array<Entry, 95> entries;
    std::unique_ptr<platform::Font> face;
    CanvasTex atlas = 0;
};

// (Named MetalState in Canvas.h: the OGRE path's GPU canvas state. This is the GL one.)
struct Canvas::MetalState {
    std::map<int, FontSlot> fonts;
    std::vector<Vertex> vertices;
    std::vector<Batch> batches;
    CanvasTex white = 0;
    size_t start{};
    int width{}, height{}, pixelsX{}, pixelsY{};
    std::map<CanvasTex, std::pair<int, int>> sizes;
    std::vector<CanvasTex> frameTextures, spare;
    size_t allocations{};

    CanvasTex make(int w, int h) {
        GLuint t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        sizes[t] = {w, h};
        ++allocations;
        return t;
    }
    CanvasTex upload(const void* rgba, int w, int h) {
        const CanvasTex t = make(w, h);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        return t;
    }
    // Sprite pixels: a texture per frame, sized up in 64-texel steps with the last row and column repeated (as
    // MetalCanvas), returned to a pool the next frame (GL orders the uploads after the draws that read them).
    CanvasTex frameTexture(const uint32_t* rgba, int w, int h) {
        const int tw = (w + 1 + 63) / 64 * 64, th = (h + 1 + 63) / 64 * 64;
        CanvasTex t = 0;
        for (size_t i = 0; i < spare.size(); ++i)
            if (sizes[spare[i]] == std::make_pair(tw, th)) {
                t = spare[i];
                spare.erase(spare.begin() + long(i));
                break;
            }
        if (!t) t = make(tw, th);
        glBindTexture(GL_TEXTURE_2D, t);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        std::vector<uint32_t> edge(size_t(h) + 1);
        for (int y = 0; y < h; ++y) edge[size_t(y)] = rgba[size_t(y) * w + w - 1];
        edge[size_t(h)] = rgba[size_t(h) * w - 1];
        glTexSubImage2D(GL_TEXTURE_2D, 0, w, 0, 1, h + 1, GL_RGBA, GL_UNSIGNED_BYTE, edge.data());
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, h, w, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba + size_t(h - 1) * w);
        frameTextures.push_back(t);
        return t;
    }
    void endFrame() {
        for (CanvasTex t : frameTextures)
            if (spare.size() < 32) spare.push_back(t);
            else {
                glDeleteTextures(1, &t);
                sizes.erase(t);
            }
        frameTextures.clear();
    }
    static void* handle(CanvasTex t) { return reinterpret_cast<void*>(uintptr_t(t)); }
    static CanvasTex fromHandle(void* h) { return CanvasTex(reinterpret_cast<uintptr_t>(h)); }
    int texWidthOf(CanvasTex t) { return sizes[t].first; }
    int texHeightOf(CanvasTex t) { return sizes[t].second; }
    static MetalState* current;
    static int texWidth(CanvasTex t) { return current->texWidthOf(t); }
    static int texHeight(CanvasTex t) { return current->texHeightOf(t); }
};
Canvas::MetalState* Canvas::MetalState::current = nullptr;

#include "CanvasCommon.inl"

namespace platform {
namespace {
GLuint glName(Ogre::TextureGpu* t) {
    GLuint name = 0;
    t->getCustomAttribute(Ogre::TextureGpu::msFinalTextureBuffer, &name);
    return name;
}
} // namespace

// Saves and restores the GL state these passes touch, so OGRE's own bindings survive them.
struct SavedGl {
    GLint program, vao, arrayBuffer, framebuffer, readFramebuffer, activeTexture, texture[5], sampler[5], ubo,
        viewport[4], scissorBox[4], blendSrcRgb, blendDstRgb, blendSrcA, blendDstA, unpackBuffer, unpackRow,
        unpackSkipRows, unpackSkipPixels, unpackAlign;
    GLboolean blend, scissor, depth, cull, srgb, colourMask[4], depthMask, stencil, coverage, offset, discard, clamp;
    SavedGl() {
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &arrayBuffer);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFramebuffer);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
        for (int i = 0; i < 5; ++i) {
            glActiveTexture(GLenum(GL_TEXTURE0 + i));
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture[i]);
            glGetIntegerv(GL_SAMPLER_BINDING, &sampler[i]);
        }
        glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &ubo);
        glGetIntegerv(GL_VIEWPORT, viewport);
        glGetIntegerv(GL_SCISSOR_BOX, scissorBox);
        glGetIntegerv(GL_BLEND_SRC_RGB, &blendSrcRgb);
        glGetIntegerv(GL_BLEND_DST_RGB, &blendDstRgb);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendSrcA);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &blendDstA);
        blend = glIsEnabled(GL_BLEND), scissor = glIsEnabled(GL_SCISSOR_TEST), depth = glIsEnabled(GL_DEPTH_TEST);
        cull = glIsEnabled(GL_CULL_FACE), srgb = glIsEnabled(GL_FRAMEBUFFER_SRGB);
        glGetBooleanv(GL_COLOR_WRITEMASK, colourMask);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
        stencil = glIsEnabled(GL_STENCIL_TEST), coverage = glIsEnabled(GL_SAMPLE_ALPHA_TO_COVERAGE);
        offset = glIsEnabled(GL_POLYGON_OFFSET_FILL), discard = glIsEnabled(GL_RASTERIZER_DISCARD);
        clamp = glIsEnabled(GL_DEPTH_CLAMP);
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpackBuffer);
        glGetIntegerv(GL_UNPACK_ROW_LENGTH, &unpackRow);
        glGetIntegerv(GL_UNPACK_SKIP_ROWS, &unpackSkipRows);
        glGetIntegerv(GL_UNPACK_SKIP_PIXELS, &unpackSkipPixels);
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &unpackAlign);
        // A clean slate for these passes: OGRE uploads through pixel buffers and may leave raster state on.
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0), glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0), glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glDisable(GL_STENCIL_TEST), glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE), glDisable(GL_POLYGON_OFFSET_FILL);
        glDisable(GL_RASTERIZER_DISCARD), glDisable(GL_DEPTH_CLAMP);
    }
    ~SavedGl() {
        glUseProgram(GLuint(program));
        glBindVertexArray(GLuint(vao));
        glBindBuffer(GL_ARRAY_BUFFER, GLuint(arrayBuffer));
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(framebuffer));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(readFramebuffer));
        for (int i = 0; i < 5; ++i) {
            glActiveTexture(GLenum(GL_TEXTURE0 + i));
            glBindTexture(GL_TEXTURE_2D, GLuint(texture[i]));
            glBindSampler(GLuint(i), GLuint(sampler[i]));
        }
        glActiveTexture(GLenum(activeTexture));
        glBindBuffer(GL_UNIFORM_BUFFER, GLuint(ubo));
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        glScissor(scissorBox[0], scissorBox[1], scissorBox[2], scissorBox[3]);
        glBlendFuncSeparate(GLenum(blendSrcRgb), GLenum(blendDstRgb), GLenum(blendSrcA), GLenum(blendDstA));
        auto set = [](GLenum cap, GLboolean on) { on ? glEnable(cap) : glDisable(cap); };
        set(GL_BLEND, blend), set(GL_SCISSOR_TEST, scissor), set(GL_DEPTH_TEST, depth), set(GL_CULL_FACE, cull);
        set(GL_FRAMEBUFFER_SRGB, srgb);
        glColorMask(colourMask[0], colourMask[1], colourMask[2], colourMask[3]);
        glDepthMask(depthMask);
        set(GL_STENCIL_TEST, stencil), set(GL_SAMPLE_ALPHA_TO_COVERAGE, coverage), set(GL_POLYGON_OFFSET_FILL, offset);
        set(GL_RASTERIZER_DISCARD, discard), set(GL_DEPTH_CLAMP, clamp);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, GLuint(unpackBuffer));
        glPixelStorei(GL_UNPACK_ROW_LENGTH, unpackRow), glPixelStorei(GL_UNPACK_SKIP_ROWS, unpackSkipRows);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS, unpackSkipPixels), glPixelStorei(GL_UNPACK_ALIGNMENT, unpackAlign);
    }
};

struct GlCanvasPass::Gl {
    GLuint canvasProgram = 0, vao = 0, vbo = 0, emptyVao = 0, linear = 0, nearest = 0, trilinear = 0;
    GLuint lens = 0, bright = 0, copy = 0, focusDown = 0, focusBox = 0, focusBlend = 0, ubo = 0, fbo = 0;
    GLuint sceneCopy = 0, brightTex = 0, dirt = 0, history[2] = {0, 0}, small[2] = {0, 0};
    int sceneW = 0, sceneH = 0, brightW = 0, brightH = 0, smallW = 0, smallH = 0, historyCur = 0;
    bool historyValid = false;
    size_t vboBytes = 0;

    void load() {
        if (canvasProgram) return;
        canvasProgram = program(kCanvasVs, kCanvasFs);
        auto lensProgram = [](const char* fs) { return program(kFullVs, std::string(kLensCommon) + fs); };
        std::string lensFs = kLensFs1;
        lensFs.replace(lensFs.find("@BODY@"), 6, R"BODY(
    float uAspect = u.a.x, uDistort = u.a.y, uAberr = u.a.z, uGlare = u.a.w;
    float uDirtAmt = u.b.x, uDesat = u.b.y, uBlur = u.b.z, uTunnel = u.b.w;
    float uDim = u.c.x, uGrain = u.c.y, uTime = u.c.z, uLodBias = u.c.w;
    float3 uVig = u.vig.xyz;
    float uNvg = u.vig.w, uNvgGain = u.nvg.w;
    float3 uNvgTint = u.nvg.rgb;
    float2 uRes = u.res.xy;
    float uPersist = u.res.z;
    float2 fragTexCoord = vUv;
    float2 uv = fragTexCoord;
    float glowOut = 1.0;

    float2 qp = (uv * 2.0 - 1.0) * float2(uAspect, 1.0);
    float2 refrQ = float2(0.0);
    float blood = 0.0, grime = 0.0, rim = 0.0, spec = 0.0;
    for (int i = 0; i < 64; i++) {
        if (i >= u.drops.x) break;
        float4 a = u.dropA[i];
        float4 b = u.dropB[i];
        if (abs(qp.x - a.x) > a.z * 1.3 || qp.y < a.y - a.z * 1.3 || qp.y > a.y + b.x + a.z * 1.3) continue;
        float2 dv = qp - a.xy;
        float fi = float(i);
        float2 rad = length(a.xy) > 0.001 ? normalize(a.xy) : float2(0.0, 1.0);
        float stretch = sweat0(b.y) ? 1.0 : 1.0 + 0.5 * fract(fi * 0.618);
        dv = float2(dot(dv, rad) / stretch, dot(dv, float2(-rad.y, rad.x)));
        float ang = atan(dv.y, dv.x);
        float wob = 1.0 + 0.05 * sin(3.0 * ang + fi * 1.7) + 0.035 * sin(7.0 * ang + fi * 2.9) + 0.02 * sin(13.0 * ang + fi * 0.6);
        float d = length(dv) / (a.z * wob);
        float h = d < 1.0 ? sqrt(1.0 - d * d) : 0.0;
        float edge = 1.0 - smoothstep(0.85, 1.0, d);
        if (b.x > 0.0005 && qp.y > a.y && qp.y < a.y + b.x) {
            float ty = (qp.y - a.y) / b.x;
            float dt = abs(qp.x - a.x) / (a.z * mix(0.42, 0.15, ty));
            float th = dt < 1.0 ? (1.0 - dt * dt) * 0.5 * (1.0 - 0.6 * ty) : 0.0;
            if (th > h) {
                h = th;
                edge = 1.0 - smoothstep(0.7, 1.0, dt);
                d = dt;
            }
        }
        if (h <= 0.0) continue;
        float w = a.w * edge;
        bool sweat = b.y > 0.5 && b.y < 1.5;
        refrQ += (a.xy - qp) * (sweat ? 1.4 : 0.25) * h * w;
        float thick = pow(h, 1.6) * w;
        if (b.y < 0.5) blood = max(blood, thick); else if (b.y > 1.5) grime = max(grime, thick);
        float shine = sweat ? 1.0 : 0.6;
        rim = max(rim, w * smoothstep(0.6, 0.97, d) * shine);
        spec = max(spec, a.w * shine * (1.0 - smoothstep(0.0, 0.35, length(qp - (a.xy + float2(-0.30, 0.34) * a.z)) / a.z)));
    }
    uv += refrQ / float2(uAspect, 1.0) * 0.5;

    float2 uvG = warp(uv, uDistort, uAspect);
    float2 q = (uv * 2.0 - 1.0) * float2(uAspect, 1.0);
    float fr = uAberr * dot(q, q);
    float2 uvR = 0.5 + (uvG - 0.5) * (1.0 + fr);
    float2 uvB = 0.5 + (uvG - 0.5) * (1.0 - fr);
    float3 tapR = textureLod(texture0, sceneUV(clamp(uvR, 0.0, 1.0)), 0.0).rgb;
    float3 tapG = textureLod(texture0, sceneUV(clamp(uvG, 0.0, 1.0)), 0.0).rgb;
    float3 tapB = textureLod(texture0, sceneUV(clamp(uvB, 0.0, 1.0)), 0.0).rgb;
    // A small light on a dark field can land in just one radial tap.
    // Restore the centre sample at both the point and its displaced ghosts.
    float3 lumaWeights = float3(0.2126, 0.7152, 0.0722);
    float3 levels = float3(dot(tapR, lumaWeights), dot(tapG, lumaWeights), dot(tapB, lumaWeights));
    float peak = max(levels.x, max(levels.y, levels.z));
    float floorL = min(levels.x, min(levels.y, levels.z));
    float midL = levels.x + levels.y + levels.z - peak - floorL;
    float pointMask = (1.0 - smoothstep(0.12, 0.30, midL)) * smoothstep(0.025, 0.14, peak - midL);
    float3 col = mix(float3(tapR.r, tapG.g, tapB.b), tapG, pointMask);

    // Lightning painted into the picture before the lens (legacy's canvas colour 235, 240, 255).
    col = mix(col, float3(235.0, 240.0, 255.0) / 255.0, u.flash.x);

    float rEdge = uNvg > 0.5 ? length((fragTexCoord * 2.0 - 1.0) * float2(uAspect, 1.0)) / 0.97
                                   : length(fragTexCoord * 2.0 - 1.0);
    float soft = uBlur * (0.3 + 0.7 * smoothstep(0.15, 1.0, rEdge));
    if (soft > 0.01) {
        float lod = uLodBias + soft * 2.2;
        float2 o = float2(1.0 / uAspect, 1.0) * (0.004 + 0.012 * soft);
        float3 bb = textureLod(texture0, sceneUV(clamp(uvG, 0.0, 1.0)), lod).rgb * 0.28;
        bb += textureLod(texture0, sceneUV(clamp(uvG + float2(o.x, o.y * 0.3), 0.0, 1.0)), lod).rgb * 0.18;
        bb += textureLod(texture0, sceneUV(clamp(uvG - float2(o.x, o.y * 0.3), 0.0, 1.0)), lod).rgb * 0.18;
        bb += textureLod(texture0, sceneUV(clamp(uvG + float2(-o.x * 0.3, o.y), 0.0, 1.0)), lod).rgb * 0.18;
        bb += textureLod(texture0, sceneUV(clamp(uvG + float2(o.x * 0.3, -o.y), 0.0, 1.0)), lod).rgb * 0.18;
        col = mix(col, bb, min(1.0, soft * 1.3));
    }

    float3 avg = float3(0.0);
    float3 d = texture(uDirt, uv).rgb;   // (legacy reads the dirt map unflipped)
    if ((uGlare > 0.0 || uDirtAmt > 0.0) && uNvg < 0.5) {
        float3 g1 = textureLod(uBright, (uvG), 1.0).rgb;
        float3 g2 = textureLod(uBright, (uvG), 3.0).rgb;
        float3 g3 = textureLod(uBright, (uvG), 5.0).rgb;
        float3 g4 = textureLod(uBright, (uvG), 6.5).rgb;
        col += (g1 * 0.18 + g2 * 0.30 + g3 * 0.32 + g4 * 0.18) * (0.5 * uGlare);
        col += textureLod(uBright, (float2(1.0) - uvG), 4.5).rgb * float3(0.45, 0.65, 1.0) * (0.10 * uGlare);
        avg = textureLod(uBright, float2(0.5), (12.0)).rgb;
        col += avg * (0.05 * uGlare);
        float dust = d.r + d.b * 0.5;
        float3 local = textureLod(uBright, (uvG), 3.5).rgb;
        float3 wide = textureLod(uBright, (uvG), 7.0).rgb;
        float3 pointy = max(local - wide, float3(0.0));
        pointy = pointy * pointy * 3.0;
        col += (dust * (pointy * 1.6 + wide * 0.12) + d.g * pointy * 1.4) * uDirtAmt;
        col *= 1.0 - 0.035 * uDirtAmt * d.r;
    } else {
        avg = float3(0.25);
    }

    col = col * exp(-blood * float3(0.7, 5.0, 5.6)) + float3(0.11, 0.008, 0.006) * smoothstep(0.0, 0.3, blood);
    col = mix(col, col * float3(0.30, 0.26, 0.22) + float3(0.02, 0.018, 0.015), clamp(grime * 1.6, 0.0, 0.9));
    col *= 1.0 - rim * 0.35;
    col += spec * (0.12 + avg * 0.8) * float3(1.0, 0.97, 0.94);
    float dropT = dot(exp(-blood * float3(0.7, 5.0, 5.6)), float3(0.2126, 0.7152, 0.0722))
                      * (1.0 - 0.73 * clamp(grime * 1.6, 0.0, 0.9)) * (1.0 - rim * 0.35);

    if (uNvg > 0.5) {
        float3 lw = float3(0.2126, 0.7152, 0.0722);
        float L = dot(col, lw);
        float haloL = dot(textureLod(texture0, sceneUV(clamp(uvG, 0.0, 1.0)), uLodBias + 3.5).rgb, lw) * 0.55
                          + dot(textureLod(texture0, sceneUV(clamp(uvG, 0.0, 1.0)), uLodBias + 5.5).rgb, lw) * 0.45;
        float avgL = dot(textureLod(texture0, float2(0.5), (14.0)).rgb, lw);
        float2 tp = (fragTexCoord * 2.0 - 1.0) * float2(uAspect, 1.0);
        float tr = length(tp) / 0.97;
        float Lsoft = dot(textureLod(texture0, sceneUV(clamp(uvG, 0.0, 1.0)), uLodBias + 2.0).rgb, lw) * dropT;
        L = mix(L, Lsoft, smoothstep(0.62, 0.98, tr));
        float v = tube(L, haloL, avgL, uNvgGain);
        v *= 1.0 - 0.4 * smoothstep(0.45, 1.0, tr);
        v *= 1.0 - smoothstep(0.965, 1.0, tr);
        v = max(v, texture(uPrev, fragTexCoord).a * uPersist);
        glowOut = v;
        float2 pix = floor(fragTexCoord * uRes);
        float tq = glmod(floor(uTime * 30.0), 89.0);
        float n = hash12(pix + float2(tq * 13.0, tq * 29.0));
        v += (n - 0.5) * 0.28 * (1.0 - smoothstep(0.0, 0.75, v));
        v += step(0.9975, hash12(pix * 0.73 + float2(tq * 7.0, tq * 3.0))) * 0.45 * (1.0 - v);
        float2 hp = fragTexCoord * uRes / 2.6;
        float2 hr = float2(1.0, 1.7320508);
        float2 ha = glmod(hp, hr) - hr * 0.5;
        float2 hb = glmod(hp - hr * 0.5, hr) - hr * 0.5;
        float hx = length(dot(ha, ha) < dot(hb, hb) ? ha : hb);
        v *= 1.0 - 0.06 * smoothstep(0.32, 0.52, hx);
        v *= smoothstep(0.004, 0.012, length(tp - float2(0.31, -0.22)));
        v *= smoothstep(0.002, 0.008, length(tp - float2(-0.44, 0.37)));
        v *= smoothstep(0.003, 0.009, length(tp - float2(0.12, 0.58)));
        v *= 1.0 - smoothstep(0.965, 1.0, tr);
        col = uNvgTint * v + (float3(1.0) - uNvgTint) * (v * v * v * 0.55);
    }

    float lum = dot(col, float3(0.2126, 0.7152, 0.0722));
    col = mix(col, float3(lum) * float3(1.0, 0.98, 0.96), uDesat);
    col *= 1.0 - uDim;
    col *= 1.0 - uTunnel * smoothstep(0.25, 1.15, rEdge);

    if (uGrain > 0.0) {
        float lumG = dot(col, float3(0.2126, 0.7152, 0.0722));
        float2 pix = floor(fragTexCoord * uRes);
        float tq = glmod(floor(uTime * 24.0), 97.0);
        float n = fract(sin(dot(pix + float2(tq * 17.0, tq * 31.0), float2(12.9898, 78.233))) * 43758.5453) - 0.5;
        col += n * 0.05 * uGrain * (1.0 - smoothstep(0.04, 0.45, lumG));
    }

    float r = length(uv * 2.0 - 1.0);
    col *= 1.0 - smoothstep(uVig.x, uVig.y, r) * uVig.z;
    float2 e = min(uvG, float2(1.0) - uvG);
    col *= clamp(min(e.x, e.y) * 30.0 + 1.0, 0.0, 1.0);
    // Lightning over the finished picture (legacy's canvas fill after the lens, 235, 240, 255), in display values.
    col = mix(clamp(col, 0.0, 1.0), float3(235.0, 240.0, 255.0) / 255.0, u.flash.y);   // over the clipped picture

    // Legacy writes display values. The window is sRGB: hand it linear light. Night vision keeps display values and
    // the glow in alpha in its own frame for the next one (copyPixel then decodes).
    fragColour = u.res.w > 0.5 ? float4(toLinear(col), 1.0) : float4(clamp(col, 0.0, 1.0), glowOut);
)BODY");
        lens = lensProgram(lensFs.c_str());
        bright = lensProgram(kBrightFs);
        copy = lensProgram(kCopyFs);
        focusDown = lensProgram(kFocusDownFs);
        focusBox = lensProgram(kFocusBoxFs);
        focusBlend = lensProgram(kFocusBlendFs);
        glGenVertexArrays(1, &vao);
        glGenVertexArrays(1, &emptyVao);
        glGenBuffers(1, &vbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, x)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, color)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, u)));
        auto sampler = [](GLint min, GLint mag) {
            GLuint s = 0;
            glGenSamplers(1, &s);
            glSamplerParameteri(s, GL_TEXTURE_MIN_FILTER, min);
            glSamplerParameteri(s, GL_TEXTURE_MAG_FILTER, mag);
            glSamplerParameteri(s, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glSamplerParameteri(s, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            return s;
        };
        linear = sampler(GL_LINEAR, GL_LINEAR);
        nearest = sampler(GL_NEAREST, GL_NEAREST);
        trilinear = sampler(GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR);
        glGenBuffers(1, &ubo);
        glGenFramebuffers(1, &fbo);
        const std::vector<uint8_t> px = lens::dirtMap(640, 427, 0x5EEDu);
        glGenTextures(1, &dirt);
        glBindTexture(GL_TEXTURE_2D, dirt);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 640, 427, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    }
    static GLuint texture(GLenum format, int w, int h, bool mipmapped) {
        GLuint t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        const int levels = mipmapped ? 1 + int(std::floor(std::log2(std::max(w, h)))) : 1;
        for (int l = 0, lw = w, lh = h; l < levels; ++l, lw = std::max(1, lw / 2), lh = std::max(1, lh / 2))
            glTexImage2D(GL_TEXTURE_2D, l, GLint(format), lw, lh, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, levels - 1);
        return t;
    }
    void target(GLuint tex, int w, int h) {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, tex ? fbo : 0);
        if (tex) glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        glViewport(0, 0, w, h);
    }
    void bind(GLuint prog, int unit, const char* name, GLuint tex, GLuint samplerObj) {
        glActiveTexture(GLenum(GL_TEXTURE0 + unit));
        glBindTexture(GL_TEXTURE_2D, tex);
        glBindSampler(GLuint(unit), samplerObj);
        glUniform1i(glGetUniformLocation(prog, name), unit);
    }
    void full() {
        glBindVertexArray(emptyVao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    // The frame copied byte for byte into a mipmapped RGBA8 texture of its own: display values, as legacy's.
    void copyFrame(GLuint frame, int w, int h, bool mips) {
        if (!sceneCopy || sceneW != w || sceneH != h) {
            if (sceneCopy) glDeleteTextures(1, &sceneCopy);
            sceneCopy = texture(GL_RGBA8, w, h, true);   // display values as stored, mipmapped as legacy's
            sceneW = w, sceneH = h;
            for (GLuint& t : history)
                if (t) glDeleteTextures(1, &t), t = 0;
            historyValid = false;
        }
        // frame 0: the window's own framebuffer (GL can read it, unlike Metal's drawable), copied as stored.
        GLuint read = 0;
        if (frame) {
            glGenFramebuffers(1, &read);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
            glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, frame, 0);
        } else {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
            glReadBuffer(GL_BACK);
        }
        glDisable(GL_FRAMEBUFFER_SRGB);   // bytes as they are
        target(sceneCopy, w, h);
        glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        if (read) glDeleteFramebuffers(1, &read);
        if (mips) {
            glBindTexture(GL_TEXTURE_2D, sceneCopy);
            glGenerateMipmap(GL_TEXTURE_2D);
        }
    }
};

GlCanvasPass::GlCanvasPass(Ogre::CompositorWorkspace& workspace, Ogre::Window& window, Draw draw)
    : workspace_(workspace), window_(window), draw_(std::move(draw)), gl_(std::make_unique<Gl>()) {
    canvas_.init("assets", 1);
    workspace_.addListener(this);
}
GlCanvasPass::~GlCanvasPass() { workspace_.removeListener(this); }
void GlCanvasPass::rethrowPending() {
    if (auto error = std::exchange(pending_, nullptr)) std::rethrow_exception(error);
}

void GlCanvasPass::passPreExecute(Ogre::CompositorPass* pass) {
    if (pending_ || !focus_ || pass->getType() != Ogre::PASS_SCENE) return;
    if (static_cast<const Ogre::CompositorPassSceneDef*>(pass->getDefinition())->mFirstRQ != firstperson::kQueue) return;
    try {
        const float strength = focus_();
        Ogre::TextureGpu* frameTex = lensFrame_ ? lensFrame_() : nullptr;
        if (strength <= 0) return;
        Ogre::Root::getSingleton().getRenderSystem()->endRenderPassDescriptor();
        SavedGl saved;
        Gl& G = *gl_;
        G.load();
        const GLuint frame = frameTex ? glName(frameTex) : 0;   // 0: the world is in the window itself
        const int w = int(frameTex ? frameTex->getWidth() : window_.getTexture()->getWidth());
        const int h = int(frameTex ? frameTex->getHeight() : window_.getTexture()->getHeight());
        G.copyFrame(frame, w, h, false);
        const int sw = std::max(1, width_ / 4), sh = std::max(1, height_ / 4);
        if (G.smallW != sw || G.smallH != sh) {
            for (GLuint& t : G.small) {
                if (t) glDeleteTextures(1, &t);
                t = Gl::texture(GL_RGBA8, sw, sh, false);
            }
            G.smallW = sw, G.smallH = sh;
        }
        glDisable(GL_BLEND), glDisable(GL_DEPTH_TEST), glDisable(GL_CULL_FACE), glDisable(GL_SCISSOR_TEST);
        glDepthMask(GL_FALSE);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        const float size[4] = {float(width_), float(height_), float(sw), float(sh)};
        glDisable(GL_FRAMEBUFFER_SRGB);   // the small copies hold display values
        G.target(G.small[0], sw, sh);
        glUseProgram(G.focusDown);
        G.bind(G.focusDown, 0, "uScene", G.sceneCopy, G.linear);
        glUniform4fv(glGetUniformLocation(G.focusDown, "uSize"), 1, size);
        glUniform1i(glGetUniformLocation(G.focusDown, "uSceneTopFirst"), 0);
        G.full();
        for (int p = 0; p < 4; ++p) {
            G.target(G.small[(p + 1) % 2], sw, sh);
            glUseProgram(G.focusBox);
            G.bind(G.focusBox, 0, "uSrc", G.small[p % 2], G.nearest);
            glUniform4fv(glGetUniformLocation(G.focusBox, "uSize"), 1, size);
            glUniform1f(glGetUniformLocation(G.focusBox, "uAcross"), p % 2 == 0 ? 1.0f : 0.0f);
            G.full();
        }
        glEnable(GL_FRAMEBUFFER_SRGB);
        G.target(frame, w, h);
        glUseProgram(G.focusBlend);
        G.bind(G.focusBlend, 0, "uScene", G.sceneCopy, G.linear);
        G.bind(G.focusBlend, 1, "uSoft", G.small[0], G.linear);
        glUniform1f(glGetUniformLocation(G.focusBlend, "uStrength"), strength);
        G.full();
    } catch (...) {
        if (!pending_) pending_ = std::current_exception();
    }
}

void GlCanvasPass::workspacePosUpdate(Ogre::CompositorWorkspace*) {
    if (pending_ || width_ <= 0 || height_ <= 0) return;
    try {
        Ogre::Root::getSingleton().getRenderSystem()->endRenderPassDescriptor();
        SavedGl saved;
        Gl& G = *gl_;
        G.load();
        const int pw = int(window_.getTexture()->getWidth()), ph = int(window_.getTexture()->getHeight());
        glDisable(GL_DEPTH_TEST), glDisable(GL_CULL_FACE), glDisable(GL_SCISSOR_TEST);
        glDepthMask(GL_FALSE);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        if (lensParams_) {
            // F05 on GL: as MetalLens::draw. The world is in lensFrame_'s texture, or (none given) in the window.
            Ogre::TextureGpu* frameTex = lensFrame_ ? lensFrame_() : nullptr;
            const lens::Params p = lensParams_();
            const GLuint frame = frameTex ? glName(frameTex) : 0;
            const int w = frameTex ? int(frameTex->getWidth()) : pw, h = frameTex ? int(frameTex->getHeight()) : ph;
            G.copyFrame(frame, w, h, p.blur > 0.005f || p.nvg);
            glDisable(GL_BLEND);
            const int bw = std::max(1, width_ / 2), bh = std::max(1, height_ / 2);
            if (!G.brightTex || G.brightW != bw || G.brightH != bh) {
                if (G.brightTex) glDeleteTextures(1, &G.brightTex);
                G.brightTex = Gl::texture(GL_RGBA8, bw, bh, true);
                G.brightW = bw, G.brightH = bh;
            }
            if ((p.glare > 0 || p.dirt > 0) && !p.nvg) {
                glDisable(GL_FRAMEBUFFER_SRGB);
                G.target(G.brightTex, bw, bh);
                glUseProgram(G.bright);
                G.bind(G.bright, 0, "uScene", G.sceneCopy, G.trilinear);
                glUniform2f(glGetUniformLocation(G.bright, "uOutputSize"), float(bw), float(bh));
                glUniform1f(glGetUniformLocation(G.bright, "uThreshold"), 0.8f);
                glUniform1i(glGetUniformLocation(G.bright, "uSceneTopFirst"), 0);   // the lens frame is GL's, bottom row first
                G.full();
                glBindTexture(GL_TEXTURE_2D, G.brightTex);
                glGenerateMipmap(GL_TEXTURE_2D);
            }
            if (p.nvg)
                for (GLuint& t : G.history)
                    if (!t) t = Gl::texture(GL_RGBA8, w, h, false), G.historyValid = false;
            const bool toHistory = p.nvg && G.history[0] && G.history[1];
            Uniforms u{};
            const float aspect = float(width_) / float(std::max(1, height_));
            const float a[4] = {aspect, p.distortion, p.aberration, p.glare}, b[4] = {p.dirt, p.desat, p.blur, p.tunnel};
            const float c[4] = {p.dim, p.grain, p.time, std::log2(std::max(1.0f, float(w) / float(std::max(1, width_))))};
            std::copy_n(a, 4, u.a), std::copy_n(b, 4, u.b), std::copy_n(c, 4, u.c);
            u.vig[0] = p.vigR0, u.vig[1] = p.vigR1, u.vig[2] = p.vigMax, u.vig[3] = p.nvg ? 1.0f : 0.0f;
            u.nvg[0] = p.nvgTint[0], u.nvg[1] = p.nvgTint[1], u.nvg[2] = p.nvgTint[2], u.nvg[3] = p.nvgGain;
            u.res[0] = float(width_), u.res[1] = float(height_);
            u.res[2] = toHistory && G.historyValid ? std::pow(0.55f, std::max(0.0f, p.dt) * 60.0f) : 0.0f;
            u.res[3] = toHistory ? 0.0f : 1.0f;
            u.flash[0] = std::clamp(p.flash, 0.0f, 1.0f), u.flash[1] = std::clamp(p.flashOver, 0.0f, 1.0f);
            u.drops[0] = std::clamp(p.drops, 0, lens::Params::kMaxDrops);
            std::memcpy(u.dropA, p.dropA, sizeof(u.dropA));
            std::memcpy(u.dropB, p.dropB, sizeof(u.dropB));
            glBindBuffer(GL_UNIFORM_BUFFER, G.ubo);
            glBufferData(GL_UNIFORM_BUFFER, sizeof(u), &u, GL_STREAM_DRAW);
            glUniformBlockBinding(G.lens, glGetUniformBlockIndex(G.lens, "Lens"), 0);
            glBindBufferBase(GL_UNIFORM_BUFFER, 0, G.ubo);
            if (toHistory) {
                glDisable(GL_FRAMEBUFFER_SRGB);
                G.target(G.history[G.historyCur], w, h);
            } else {
                glEnable(GL_FRAMEBUFFER_SRGB);
                G.target(0, pw, ph);
            }
            glUseProgram(G.lens);
            glUniform1i(glGetUniformLocation(G.lens, "uSceneTopFirst"), 0);   // the lens frame is GL's, bottom row first
            G.bind(G.lens, 0, "texture0", G.sceneCopy, G.trilinear);
            G.bind(G.lens, 1, "uBright", G.brightTex, G.trilinear);
            G.bind(G.lens, 2, "uDirt", G.dirt, G.linear);
            G.bind(G.lens, 3, "uPrev", toHistory && G.historyValid ? G.history[1 - G.historyCur] : G.dirt, G.linear);
            G.full();
            if (toHistory) {
                glEnable(GL_FRAMEBUFFER_SRGB);
                G.target(0, pw, ph);
                glUseProgram(G.copy);
                G.bind(G.copy, 0, "uSrc", G.history[G.historyCur], G.linear);
                G.full();
                G.historyCur = 1 - G.historyCur;
                G.historyValid = true;
            } else {
                G.historyValid = false;
            }
        }
        // The Canvas over it.
        auto& m = *canvas_.metal_;
        Canvas::MetalState::current = &m;
        m.width = width_, m.height = height_, m.pixelsX = pw, m.pixelsY = ph;
        const float dpi = std::max(1.f, float(ph) / height_);
        if (canvas_.dpiScale_ != dpi) {
            m.fonts.clear();
            canvas_.dpiScale_ = dpi;
        }
        if (!m.white) {
            const uint32_t white = 0xffffffff;
            m.white = m.upload(&white, 1, 1);
        }
        canvas_.beginFrame();
        if (draw_) draw_(canvas_);
        if (!m.batches.empty()) {
            glEnable(GL_FRAMEBUFFER_SRGB);
            G.target(0, pw, ph);
            glEnable(GL_BLEND);
            glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            glEnable(GL_SCISSOR_TEST);
            glUseProgram(G.canvasProgram);
            glUniform2f(glGetUniformLocation(G.canvasProgram, "uSize"), float(width_), float(height_));
            glUniform1i(glGetUniformLocation(G.canvasProgram, "uTex"), 0);
            glBindVertexArray(G.vao);
            glBindBuffer(GL_ARRAY_BUFFER, G.vbo);
            const size_t bytes = m.vertices.size() * sizeof(Vertex);
            if (bytes > G.vboBytes) G.vboBytes = bytes * 2;
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(G.vboBytes), nullptr, GL_STREAM_DRAW);   // orphaned each frame
            glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(bytes), m.vertices.data());
            glActiveTexture(GL_TEXTURE0);
            for (const Batch& batch : m.batches) {
                glBindTexture(GL_TEXTURE_2D, batch.texture);
                glBindSampler(0, batch.smooth ? G.linear : G.nearest);
                // Canvas clips are top-left based; GL's scissor is bottom-left.
                glScissor(GLint(batch.clip.x), GLint(ph) - GLint(batch.clip.y + batch.clip.height), GLsizei(batch.clip.width),
                          GLsizei(batch.clip.height));
                glDrawArrays(GL_TRIANGLES, GLint(batch.start), GLsizei(batch.count));
            }
        }
        m.endFrame();
    } catch (...) {
        if (!pending_) pending_ = std::current_exception();
    }
}
} // namespace platform
