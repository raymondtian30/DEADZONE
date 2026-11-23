#import <Metal/Metal.h>
#include "MetalCanvas.h"

#include <utility>
#include "StbFonts.h"
#include "MetalLens.h"
#include "FirstPerson.h"
#include "Compositor/Pass/OgreCompositorPass.h"
#include "Compositor/Pass/PassScene/OgreCompositorPassSceneDef.h"
#include "Compositor/OgreCompositorWorkspace.h"
#include "OgreMetalDevice.h"
#include "OgreMetalTextureGpu.h"
#include "OgreRoot.h"
#include "OgreRenderSystem.h"
#include "OgreWindow.h"
#include <algorithm>
#include <atomic>
#include <deque>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace {
struct Vertex { float x, y; RGBA color; float u{}, v{}; };
struct Batch { size_t start, count; MTLScissorRect clip; id<MTLTexture> texture; bool smooth; };
NSString* const shader = @R"(
#include <metal_stdlib>
using namespace metal;
struct Vertex { packed_float2 pos; uchar4 rgba; packed_float2 uv; };
struct Pixel { float4 pos [[position]]; float4 color; float2 uv; };
vertex Pixel canvasVertex(uint i [[vertex_id]], device const Vertex* v [[buffer(0)]],
                          constant float2& size [[buffer(1)]]) {
    return {float4(v[i].pos / size * float2(2,-2) + float2(-1,1), 0, 1), float4(v[i].rgba)/255, v[i].uv};
}
fragment float4 canvasPixel(Pixel in [[stage_in]], texture2d<float> tex [[texture(0)]],
                            constant uint& smooth [[buffer(0)]]) {
    constexpr sampler nearest(filter::nearest, address::clamp_to_edge);
    constexpr sampler linear(filter::linear, address::clamp_to_edge);
    float4 rgba = in.color * (smooth ? tex.sample(linear, in.uv) : tex.sample(nearest, in.uv));
    float3 c = rgba.rgb;
    return float4(select(c/12.92, pow((c+.055)/1.055, float3(2.4)), c>.04045), rgba.a);
}
)";

id<MTLTexture> allocateTexture(id<MTLDevice> device, int w, int h) {
    auto desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
        width:w height:h mipmapped:NO];
    desc.storageMode = MTLStorageModeShared;
    auto texture = [device newTextureWithDescriptor:desc];
    if (!texture) throw std::runtime_error("Could not allocate Canvas texture");
    return texture;
}

void fill(id<MTLTexture> texture, const void* rgba, int w, int h) {
    [texture replaceRegion:MTLRegionMake2D(0, 0, w, h) mipmapLevel:0 withBytes:rgba bytesPerRow:size_t(w)*4];
}

uint64_t sizeKey(int w, int h) { return uint64_t(uint32_t(w)) << 32 | uint32_t(h); }

// Pooled sizes are rounded up so moving sprites with changing bounds share textures. The extra texel
// leaves room to repeat the last column and row, so linear filtering never reads stale pixels.
int bucket(int n) { return (n + 1 + 63) / 64 * 64; }

// Per-frame textures and vertices stay referenced until the command buffer that read them completes.
struct InFlight {
    std::vector<std::pair<uint64_t, id<MTLTexture>>> textures;
    id<MTLBuffer> vertices;
    std::shared_ptr<std::atomic<bool>> done;
};
constexpr size_t kSpareTexturesPerSize = 4, kSpareBuffers = 3, kSpareTextureBytes = 64u << 20;

id<MTLRenderPipelineState> pipeline(id<MTLDevice> device, MTLPixelFormat format) {
    NSError* error = nil;
    auto lib = [device newLibraryWithSource:shader options:nil error:&error];
    if (!lib) throw std::runtime_error(error.localizedDescription.UTF8String);
    auto desc = [MTLRenderPipelineDescriptor new];
    desc.vertexFunction = [lib newFunctionWithName:@"canvasVertex"];
    desc.fragmentFunction = [lib newFunctionWithName:@"canvasPixel"];
    auto color = desc.colorAttachments[0];
    color.pixelFormat = format;
    color.blendingEnabled = YES;
    color.sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
    color.sourceAlphaBlendFactor = MTLBlendFactorOne;
    color.destinationRGBBlendFactor = color.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
    auto result = [device newRenderPipelineStateWithDescriptor:desc error:&error];
    if (!result) throw std::runtime_error(error.localizedDescription.UTF8String);
    return result;
}
}

struct Canvas::FontSlot {
    struct Entry {
        float left, top, advance, width, height;
        float u0, v0, u1, v1;
    };
    std::array<Entry, 95> entries;
    std::unique_ptr<platform::Font> face;
    id<MTLTexture> atlas;
};

struct Canvas::MetalState {
    std::map<int, FontSlot> fonts;
    std::vector<Vertex> vertices;
    std::vector<Batch> batches;
    id<MTLRenderPipelineState> pipeline;
    id<MTLDevice> device;
    id<MTLTexture> white;
    size_t start{};
    int width{}, height{}, pixelsX{}, pixelsY{};
    // Pools: drawPixels textures by size and vertex buffers, reused once the GPU has finished with them.
    std::map<uint64_t, std::vector<id<MTLTexture>>> spareTextures;
    std::vector<id<MTLBuffer>> spareBuffers;
    std::vector<std::pair<uint64_t, id<MTLTexture>>> frameTextures;
    std::deque<InFlight> inFlight;
    size_t allocations{}, spareBytes{};

    id<MTLTexture> upload(const void* rgba, int w, int h) {
        auto texture = allocateTexture(device, w, h);
        ++allocations;
        fill(texture, rgba, w, h);
        return texture;
    }
    id<MTLTexture> frameTexture(const uint32_t* rgba, int w, int h) {
        const int tw = bucket(w), th = bucket(h);
        const auto key = sizeKey(tw, th);
        auto& spare = spareTextures[key];
        id<MTLTexture> texture;
        if (spare.empty()) {
            texture = allocateTexture(device, tw, th);
            ++allocations;
        } else {
            texture = spare.back();
            spare.pop_back();
            spareBytes -= size_t(tw) * th * 4;
        }
        fill(texture, rgba, w, h);
        std::vector<uint32_t> edge(size_t(h) + 1);
        for (int y = 0; y < h; ++y) edge[y] = rgba[size_t(y) * w + w - 1];
        edge[h] = rgba[size_t(h) * w - 1];
        [texture replaceRegion:MTLRegionMake2D(w, 0, 1, h + 1) mipmapLevel:0 withBytes:edge.data() bytesPerRow:4];
        [texture replaceRegion:MTLRegionMake2D(0, h, w, 1) mipmapLevel:0
                     withBytes:rgba + size_t(h - 1) * w bytesPerRow:size_t(w) * 4];
        frameTextures.emplace_back(key, texture);
        return texture;
    }
    void spareTexture(uint64_t key, id<MTLTexture> texture) {
        const size_t bytes = size_t(texture.width) * texture.height * 4;
        auto& spare = spareTextures[key];
        if (spare.size() < kSpareTexturesPerSize && spareBytes + bytes <= kSpareTextureBytes) {
            spare.push_back(texture);
            spareBytes += bytes;
        }
    }
    // Textures that no command buffer has read go straight back to the pool.
    void recycleUnsubmitted() {
        for (auto& [key, texture] : frameTextures) spareTexture(key, texture);
        frameTextures.clear();
    }
    void reclaimCompleted() {
        while (!inFlight.empty() && inFlight.front().done->load(std::memory_order_acquire)) {
            auto& frame = inFlight.front();
            for (auto& [key, texture] : frame.textures) spareTexture(key, texture);
            if (frame.vertices && spareBuffers.size() < kSpareBuffers) spareBuffers.push_back(frame.vertices);
            inFlight.pop_front();
        }
    }
    id<MTLBuffer> vertexBuffer(const void* bytes, size_t length) {
        auto fits = std::find_if(spareBuffers.begin(), spareBuffers.end(),
                                 [&](id<MTLBuffer> b) { return b.length >= length; });
        id<MTLBuffer> buffer;
        if (fits != spareBuffers.end()) {
            buffer = *fits;
            spareBuffers.erase(fits);
        } else {
            size_t capacity = 64 * 1024;
            while (capacity < length) capacity *= 2;
            buffer = [device newBufferWithLength:capacity options:MTLResourceStorageModeShared];
            if (!buffer) throw std::runtime_error("Could not allocate Canvas vertices");
            ++allocations;
        }
        std::memcpy(buffer.contents, bytes, length);
        return buffer;
    }
};

Canvas::Canvas() : metal_(std::make_unique<MetalState>()) {}
Canvas::~Canvas() = default;
void Canvas::init(const std::string& assets, float dpi) {
    metal_->fonts.clear();
    assetsDir_ = assets;
    dpiScale_ = dpi;
}
void Canvas::shutdown() { metal_ = std::make_unique<MetalState>(); }
void Canvas::beginFrame() {
    xf_ = {};
    color_ = {255,255,255};
    setStroke(1);
    clearClip();
    metal_->vertices.clear();
    metal_->batches.clear();
}
void Canvas::setClip(double x, double y, double w, double h) {
    clipOn_ = true;
    clipX_ = int(x); clipY_ = int(y); clipW_ = int(w); clipH_ = int(h);
}
void Canvas::clearClip() { clipOn_ = false; }

void Canvas::beginTriangles() { metal_->start = metal_->vertices.size(); }
void Canvas::vertex(double x, double y, RGBA color) {
    metal_->vertices.push_back({float(xf_.a*x + xf_.c*y + xf_.e), float(xf_.b*x + xf_.d*y + xf_.f), color});
}
void Canvas::endTriangles() {
    auto& m = *metal_;
    MTLScissorRect clip{0, 0, NSUInteger(m.pixelsX), NSUInteger(m.pixelsY)};
    if (clipOn_) {
        auto edge = [](double v, int logical, int pixels) -> NSUInteger {
            return std::lround(std::clamp(v/logical, 0.0, 1.0)*pixels);
        };
        clip.x = edge(clipX_, m.width, m.pixelsX);
        clip.y = edge(clipY_, m.height, m.pixelsY);
        clip.width = edge(double(clipX_)+std::max(0,clipW_), m.width, m.pixelsX)-clip.x;
        clip.height = edge(double(clipY_)+std::max(0,clipH_), m.height, m.pixelsY)-clip.y;
    }
    size_t count = m.vertices.size() - m.start;
    if (clip.width && clip.height && count) m.batches.push_back({m.start, count, clip, m.white, false});
}

void Canvas::drawPixels(const uint32_t* rgba, int w, int h, bool smooth) {
    drawPixelsRegion(rgba, 0, 0, w, h, w, h, smooth);
}

void Canvas::drawPixelsRegion(const uint32_t* rgba, int x, int y, int w, int h, int fullW, int fullH,
                              bool smooth) {
    if (!rgba || x < 0 || y < 0 || w <= 0 || h <= 0 || x > fullW-w || y > fullH-h) return;
    auto texture = metal_->frameTexture(rgba, w, h);
    texturedQuad((__bridge void*)texture, x, y, w, h, 0, 0, float(w) / texture.width, float(h) / texture.height,
                 {255,255,255}, smooth);
}

void Canvas::texturedQuad(void* handle, double x, double y, double w, double h,
                          float u0, float v0, float u1, float v1, RGBA tint, bool smooth) {
    size_t previous = metal_->batches.size();
    beginTriangles();
    auto corner = [&](double px, double py, float u, float v) {
        vertex(px, py, tint);
        metal_->vertices.back().u = u;
        metal_->vertices.back().v = v;
    };
    corner(x,y,u0,v0); corner(x+w,y,u1,v0); corner(x+w,y+h,u1,v1);
    corner(x,y,u0,v0); corner(x+w,y+h,u1,v1); corner(x,y+h,u0,v1);
    endTriangles();
    if (metal_->batches.size() > previous) {
        auto& batch = metal_->batches.back();
        batch.texture = (__bridge id<MTLTexture>)handle;
        batch.smooth = smooth;
    }
}

void Canvas::setFont(int size, bool bold) { fontKey_ = std::max(1, size)*2 + int(bold); }

Canvas::FontSlot& Canvas::currentFont() {
    auto& fonts = metal_->fonts;
    auto it = fonts.find(fontKey_);
    if (it != fonts.end()) return it->second;

    FontSlot slot{};
    int size = std::max(1, fontKey_/2);
    slot.face = platform::StbFonts(assetsDir_).load(fontKey_ & 1, size, dpiScale_);
    if (!slot.face) throw std::runtime_error("Could not load Canvas font");
    std::array<platform::Glyph, 95> glyphs;
    int cellW = 0, cellH = 0;
    for (size_t i = 0; i < glyphs.size(); ++i) {
        glyphs[i] = slot.face->glyph(char32_t(i + 32));
        cellW = std::max(cellW, glyphs[i].mask.width + 2);
        cellH = std::max(cellH, glyphs[i].mask.height + 2);
    }
    // Transparent white gutters preserve glyph color under bilinear filtering.
    int width = cellW*16, height = cellH*6;
    std::vector<RGBA> pixels(size_t(width)*height, RGBA(255,255,255,0));
    float logical = float(size)/std::lround(size*dpiScale_);
    for (size_t i = 0; i < glyphs.size(); ++i) {
        const auto& glyph = glyphs[i];
        int x = int(i%16)*cellW + 1, y = int(i/16)*cellH + 1;
        int w = glyph.mask.width, h = glyph.mask.height;
        for (int row = 0; row < h; ++row)
            std::memcpy(&pixels[(y+row)*width+x], &glyph.mask.pixels[size_t(row)*w*4], size_t(w)*4);
        slot.entries[i] = {glyph.left, glyph.top, glyph.advance, w*logical, h*logical,
                           float(x)/width, float(y)/height, float(x+w)/width, float(y+h)/height};
    }
    slot.atlas = metal_->upload(pixels.data(), width, height);
    return fonts.emplace(fontKey_, std::move(slot)).first->second;
}

int Canvas::stringWidth(const std::string& text) {
    return int(std::lround(currentFont().face->measure(text)));
}

void Canvas::drawString(const std::string& text, double x, double baseline) {
    auto& font = currentFont();
    double pen = x;
    for (size_t i = 0; i < text.size();) {
        auto c = platform::nextCanvasCharacter(text, i);
        if (c == '\n') {
            pen = x;
            baseline += std::max(1, fontKey_/2) + 2;
            continue;
        }
        auto& glyph = font.entries[(c >= 32 && c <= 126 ? c : '?') - 32];
        if (c != '\t' && glyph.width && glyph.height)
            texturedQuad((__bridge void*)font.atlas, pen+glyph.left, baseline+glyph.top,
                         glyph.width, glyph.height, glyph.u0, glyph.v0, glyph.u1, glyph.v1, color_, true);
        pen += glyph.advance;
    }
}

MetalCanvasPass::MetalCanvasPass(Ogre::CompositorWorkspace& workspace, Ogre::Window& window, Draw draw)
    : workspace_(workspace), window_(window), draw_(std::move(draw)) {
    canvas_.init("assets", 1);
    workspace_.addListener(this);
}
MetalCanvasPass::~MetalCanvasPass() { workspace_.removeListener(this); }
void MetalCanvasPass::setLogicalSize(int width, int height) { width_ = width; height_ = height; }

std::size_t MetalCanvasPass::allocations() const { return canvas_.metal_->allocations; }

void MetalCanvasPass::rethrowPending() {
    if (auto error = std::exchange(pending_, nullptr)) std::rethrow_exception(error);
}

std::vector<double> MetalCanvasPass::takeGpuFrameMs() {
    std::lock_guard<std::mutex> guard(gpuTimes_->lock);
    return std::exchange(gpuTimes_->ms, {});
}

void MetalCanvasPass::workspacePosUpdate(Ogre::CompositorWorkspace*) {
    Ogre::MetalDevice* device = nullptr;
    window_.getCustomAttribute("MetalDevice", &device);
    if (device && device->mCurrentCommandBuffer) {
        std::shared_ptr<GpuTimes> times = gpuTimes_;
        [device->mCurrentCommandBuffer addCompletedHandler:^(id<MTLCommandBuffer> buffer) {
            const double ms = (buffer.GPUEndTime - buffer.GPUStartTime) * 1000.0;
            std::lock_guard<std::mutex> guard(times->lock);
            if (times->ms.size() < 100000) times->ms.push_back(ms);
        }];
    }
    try {
        drawLens();
        drawFrame();
    } catch (...) {
        // Draw nothing more this frame and let OGRE finish it; main rethrows after renderOneFrame.
        canvas_.metal_->recycleUnsubmitted();
        if (!pending_) pending_ = std::current_exception();
    }
}

void MetalCanvasPass::setLens(LensFrame frame, LensParams params) {
    lensFrame_ = std::move(frame);
    lensParams_ = std::move(params);
    if (!lens_) lens_ = std::make_shared<platform::MetalLens>();
}

std::size_t MetalCanvasPass::lensAllocations() const {
    return lens_ ? static_cast<platform::MetalLens*>(lens_.get())->allocations() : 0;
}

void MetalCanvasPass::passPreExecute(Ogre::CompositorPass* pass) {
    if (pending_ || !focus_ || !lensFrame_ || width_ <= 0 || height_ <= 0) return;
    if (pass->getType() != Ogre::PASS_SCENE) return;
    const auto* def = static_cast<const Ogre::CompositorPassSceneDef*>(pass->getDefinition());
    if (def->mFirstRQ != firstperson::kQueue) return;   // the first-person pass, over the world frame
    try {
        const float strength = focus_();
        if (strength <= 0) return;
        Ogre::TextureGpu* frame = lensFrame_();
        id<MTLTexture> target = frame ? static_cast<Ogre::MetalTextureGpu*>(frame)->getFinalTextureName() : nil;
        if (!target) return;
        Ogre::MetalDevice* device = nullptr;
        window_.getCustomAttribute("MetalDevice", &device);
        Ogre::Root::getSingleton().getRenderSystem()->endRenderPassDescriptor();
        if (!lens_) lens_ = std::make_shared<platform::MetalLens>();
        static_cast<platform::MetalLens*>(lens_.get())->focus((__bridge void*)device->mDevice,
            (__bridge void*)device->mCurrentCommandBuffer, (__bridge void*)target, strength, width_, height_);
    } catch (...) {
        if (!pending_) pending_ = std::current_exception();
    }
}

void MetalCanvasPass::drawLens() {
    if (pending_ || !lensFrame_ || width_ <= 0 || height_ <= 0) return;
    Ogre::TextureGpu* frame = lensFrame_();
    auto target = static_cast<Ogre::MetalTextureGpu*>(window_.getTexture())->getFinalTextureName();
    if (!frame || !target) return;
    id<MTLTexture> source = static_cast<Ogre::MetalTextureGpu*>(frame)->getFinalTextureName();
    if (!source) return;
    Ogre::MetalDevice* device = nullptr;
    window_.getCustomAttribute("MetalDevice", &device);
    Ogre::Root::getSingleton().getRenderSystem()->endRenderPassDescriptor();
    const lens::Params params = lensParams_ ? lensParams_() : lens::Params{};
    static_cast<platform::MetalLens*>(lens_.get())->draw((__bridge void*)device->mDevice,
        (__bridge void*)device->mCurrentCommandBuffer, (__bridge void*)source, (__bridge void*)target, params, width_,
        height_);
}

void MetalCanvasPass::drawFrame() {
    if (pending_ || !draw_ || width_ <= 0 || height_ <= 0) return;
    auto target = static_cast<Ogre::MetalTextureGpu*>(window_.getTexture())->getFinalTextureName();
    if (!target) return;
    auto& m = *canvas_.metal_;
    m.width = width_; m.height = height_;
    m.pixelsX = int(target.width); m.pixelsY = int(target.height);
    float dpi = std::max(1.f, float(m.pixelsY)/height_);
    if (canvas_.dpiScale_ != dpi) {
        m.fonts.clear();
        canvas_.dpiScale_ = dpi;
    }
    Ogre::MetalDevice* device = nullptr;
    window_.getCustomAttribute("MetalDevice", &device);
    m.device = device->mDevice;
    m.reclaimCompleted();
    if (!m.white) {
        const uint32_t white = 0xffffffff;
        m.white = m.upload(&white, 1, 1);
    }
    canvas_.beginFrame();
    draw_(canvas_);
    if (m.batches.empty()) {
        m.recycleUnsubmitted();
        return;
    }
    if (!m.pipeline) m.pipeline = pipeline(device->mDevice, target.pixelFormat);
    auto buffer = m.vertexBuffer(m.vertices.data(), m.vertices.size()*sizeof(Vertex));
    // Allocate the completion record before encoding: once commands are encoded nothing may throw, or
    // the catch would return textures the GPU still reads to the pool.
    auto done = std::make_shared<std::atomic<bool>>(false);
    m.inFlight.push_back({{}, buffer, done});
    Ogre::Root::getSingleton().getRenderSystem()->endRenderPassDescriptor();
    auto pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = target;
    pass.colorAttachments[0].loadAction = MTLLoadActionLoad;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    auto encoder = [device->mCurrentCommandBuffer renderCommandEncoderWithDescriptor:pass];
    [encoder setRenderPipelineState:m.pipeline];
    [encoder setVertexBuffer:buffer offset:0 atIndex:0];
    float size[] = {float(width_), float(height_)};
    [encoder setVertexBytes:size length:sizeof(size) atIndex:1];
    for (size_t i = 0; i < m.batches.size();) {
        const auto& batch = m.batches[i++];
        size_t count = batch.count;
        // Consecutive glyphs share an atlas, filter and scissor.
        while (i < m.batches.size()) {
            const auto& next = m.batches[i];
            if (next.texture != batch.texture || next.smooth != batch.smooth ||
                next.start != batch.start+count || std::memcmp(&next.clip, &batch.clip, sizeof(batch.clip))) break;
            count += next.count;
            ++i;
        }
        uint32_t smooth = batch.smooth;
        [encoder setFragmentBytes:&smooth length:sizeof(smooth) atIndex:0];
        [encoder setFragmentTexture:batch.texture atIndex:0];
        [encoder setScissorRect:batch.clip];
        [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:batch.start vertexCount:count];
    }
    [encoder endEncoding];
    [device->mCurrentCommandBuffer addCompletedHandler:^(id<MTLCommandBuffer>) {
        done->store(true, std::memory_order_release);
    }];
    m.inFlight.back().textures.swap(m.frameTextures);
}
