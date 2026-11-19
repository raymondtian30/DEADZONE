#import <Metal/Metal.h>
#include "MetalCanvas.h"
#include "Compositor/OgreCompositorWorkspace.h"
#include "OgreMetalDevice.h"
#include "OgreMetalTextureGpu.h"
#include "OgreRoot.h"
#include "OgreRenderSystem.h"
#include "OgreWindow.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace {
struct Vertex { float x, y; RGBA color; };
struct Batch { size_t start, count; MTLScissorRect clip; };
NSString* const shader = @R"(
#include <metal_stdlib>
using namespace metal;
struct Vertex { packed_float2 pos; uchar4 rgba; };
struct Pixel { float4 pos [[position]]; float4 color; };
vertex Pixel canvasVertex(uint i [[vertex_id]], device const Vertex* v [[buffer(0)]],
                          constant float2& size [[buffer(1)]]) {
    return {float4(v[i].pos / size * float2(2,-2) + float2(-1,1), 0, 1), float4(v[i].rgba)/255};
}
fragment float4 canvasPixel(Pixel in [[stage_in]]) {
    float3 c = in.color.rgb;
    return float4(select(c/12.92, pow((c+.055)/1.055, float3(2.4)), c>.04045), in.color.a);
}
)";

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

struct Canvas::MetalState {
    std::vector<Vertex> vertices;
    std::vector<Batch> batches;
    id<MTLRenderPipelineState> pipeline;
    size_t start{};
    int width{}, height{}, pixelsX{}, pixelsY{};
};

Canvas::Canvas() : metal_(std::make_unique<MetalState>()) {}
Canvas::~Canvas() = default;
void Canvas::init(const std::string& assets, float dpi) { assetsDir_ = assets; dpiScale_ = dpi; }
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
    if (clip.width && clip.height && count) m.batches.push_back({m.start, count, clip});
}

MetalCanvasPass::MetalCanvasPass(Ogre::CompositorWorkspace& workspace, Ogre::Window& window, Draw draw)
    : workspace_(workspace), window_(window), draw_(std::move(draw)) {
    canvas_.init("assets", 1);
    workspace_.addListener(this);
}
MetalCanvasPass::~MetalCanvasPass() { workspace_.removeListener(this); }
void MetalCanvasPass::setLogicalSize(int width, int height) { width_ = width; height_ = height; }

void MetalCanvasPass::workspacePosUpdate(Ogre::CompositorWorkspace*) {
    if (!draw_ || width_ <= 0 || height_ <= 0) return;
    auto target = static_cast<Ogre::MetalTextureGpu*>(window_.getTexture())->getFinalTextureName();
    if (!target) return;
    auto& m = *canvas_.metal_;
    m.width = width_; m.height = height_;
    m.pixelsX = int(target.width); m.pixelsY = int(target.height);
    canvas_.dpiScale_ = float(m.pixelsY)/height_;
    canvas_.beginFrame();
    draw_(canvas_);
    if (m.batches.empty()) return;
    Ogre::MetalDevice* device = nullptr;
    window_.getCustomAttribute("MetalDevice", &device);
    if (!m.pipeline) m.pipeline = pipeline(device->mDevice, target.pixelFormat);
    Ogre::Root::getSingleton().getRenderSystem()->endRenderPassDescriptor();
    auto pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = target;
    pass.colorAttachments[0].loadAction = MTLLoadActionLoad;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    auto buffer = [device->mDevice newBufferWithBytes:m.vertices.data() length:m.vertices.size()*sizeof(Vertex)
                                               options:MTLResourceStorageModeShared];
    if (!buffer) throw std::runtime_error("Could not allocate Canvas vertices");
    auto encoder = [device->mCurrentCommandBuffer renderCommandEncoderWithDescriptor:pass];
    [encoder setRenderPipelineState:m.pipeline];
    [encoder setVertexBuffer:buffer offset:0 atIndex:0];
    float size[] = {float(width_), float(height_)};
    [encoder setVertexBytes:size length:sizeof(size) atIndex:1];
    for (const auto& batch : m.batches) {
        [encoder setScissorRect:batch.clip];
        [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:batch.start vertexCount:batch.count];
    }
    [encoder endEncoding];
}
