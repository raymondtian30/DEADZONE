// The OGRE path's Canvas, independent of the GPU API (F06b): vertices, batches, clipping, fonts and sprite uploads.
// Included by each backend (MetalCanvas.mm, GlCanvas.mm) after it defines:
//   CanvasTex (its texture handle), struct CanvasClip, struct Batch {start, count, clip, texture, smooth},
//   Canvas::FontSlot {entries, face, atlas} and Canvas::MetalState with: fonts, vertices, batches, start, width,
//   height, pixelsX, pixelsY, white, upload(rgba, w, h), frameTexture(rgba, w, h), static handle(tex),
//   fromHandle(void*), texWidth(tex), texHeight(tex).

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
    CanvasClip clip{0, 0, uint32_t(m.pixelsX), uint32_t(m.pixelsY)};
    if (clipOn_) {
        auto edge = [](double v, int logical, int pixels) -> uint32_t {
            return uint32_t(std::lround(std::clamp(v/logical, 0.0, 1.0)*pixels));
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

bool Canvas::drawGlTexture(unsigned, int, int, bool) { return false; }   // (no GL here: drawPixels)
bool Canvas::canDrawGl() const { return false; }
bool Canvas::drawGlTextureMasked(unsigned, int, int, int, int, int, int, const uint8_t*, bool) { return false; }

void Canvas::drawPixelsRegion(const uint32_t* rgba, int x, int y, int w, int h, int fullW, int fullH,
                              bool smooth) {
    if (!rgba || x < 0 || y < 0 || w <= 0 || h <= 0 || x > fullW-w || y > fullH-h) return;
    auto texture = metal_->frameTexture(rgba, w, h);
    texturedQuad(MetalState::handle(texture), x, y, w, h, 0, 0, float(w) / MetalState::texWidth(texture),
                 float(h) / MetalState::texHeight(texture), {255,255,255}, smooth);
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
        batch.texture = MetalState::fromHandle(handle);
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
            texturedQuad(MetalState::handle(font.atlas), pen+glyph.left, baseline+glyph.top,
                         glyph.width, glyph.height, glyph.u0, glyph.v0, glyph.u1, glyph.v1, color_, true);
        pen += glyph.advance;
    }
}

