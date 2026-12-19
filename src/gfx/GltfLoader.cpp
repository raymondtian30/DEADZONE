#include "gfx/GltfLoader.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <unordered_map>

namespace gltf {
namespace {

// ---- a minimal JSON reader (objects, arrays, strings, numbers, true / false / null) ----

struct Json {
    enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
    double num = 0;
    bool b = false;
    std::string str;
    std::vector<Json> arr;
    std::map<std::string, Json> obj;

    const Json* get(const std::string& k) const {
        if (type != Obj) {
            return nullptr;
        }
        auto it = obj.find(k);
        return it == obj.end() ? nullptr : &it->second;
    }
    double numOr(const std::string& k, double d) const {
        const Json* j = get(k);
        return j && j->type == Num ? j->num : d;
    }
    int intOr(const std::string& k, int d) const { return static_cast<int>(numOr(k, d)); }
};

class Parser {
public:
    explicit Parser(const std::string& s) : s_(s) {}
    bool parse(Json& out) {
        skip();
        if (!value(out)) {
            return false;
        }
        skip();
        return true;
    }

private:
    const std::string& s_;
    size_t i_ = 0;
    // #788: how deep in arrays and objects the parser is. Each level is a recursive call, so a corrupt or hostile
    // file of thousands of '[' overflowed the stack; past kMaxDepth the parse fails instead. (Real glTF files nest
    // a handful of levels.)
    static constexpr int kMaxDepth = 64;
    int depth_ = 0;

    void skip() {
        while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\n' || s_[i_] == '\r' || s_[i_] == '\t')) {
            i_++;
        }
    }
    bool value(Json& v) {
        if (i_ < s_.size() && (s_[i_] == '{' || s_[i_] == '[')) {
            if (depth_ >= kMaxDepth) {
                return false;
            }
            depth_++;
            const bool ok = valueAt(v);
            depth_--;
            return ok;
        }
        return valueAt(v);
    }
    bool valueAt(Json& v) {
        if (i_ >= s_.size()) {
            return false;
        }
        const char c = s_[i_];
        if (c == '{') {
            v.type = Json::Obj;
            i_++;
            skip();
            if (i_ < s_.size() && s_[i_] == '}') {
                i_++;
                return true;
            }
            while (true) {
                skip();
                Json key;
                if (!string(key)) {
                    return false;
                }
                skip();
                if (i_ >= s_.size() || s_[i_] != ':') {
                    return false;
                }
                i_++;
                skip();
                Json item;
                if (!value(item)) {
                    return false;
                }
                v.obj[key.str] = std::move(item);
                skip();
                if (i_ < s_.size() && s_[i_] == ',') {
                    i_++;
                    continue;
                }
                if (i_ < s_.size() && s_[i_] == '}') {
                    i_++;
                    return true;
                }
                return false;
            }
        }
        if (c == '[') {
            v.type = Json::Arr;
            i_++;
            skip();
            if (i_ < s_.size() && s_[i_] == ']') {
                i_++;
                return true;
            }
            while (true) {
                skip();
                Json item;
                if (!value(item)) {
                    return false;
                }
                v.arr.push_back(std::move(item));
                skip();
                if (i_ < s_.size() && s_[i_] == ',') {
                    i_++;
                    continue;
                }
                if (i_ < s_.size() && s_[i_] == ']') {
                    i_++;
                    return true;
                }
                return false;
            }
        }
        if (c == '"') {
            return string(v);
        }
        if (s_.compare(i_, 4, "true") == 0) {
            v.type = Json::Bool;
            v.b = true;
            i_ += 4;
            return true;
        }
        if (s_.compare(i_, 5, "false") == 0) {
            v.type = Json::Bool;
            i_ += 5;
            return true;
        }
        if (s_.compare(i_, 4, "null") == 0) {
            i_ += 4;
            return true;
        }
        const char* start = s_.c_str() + i_;
        char* end = nullptr;
        v.num = std::strtod(start, &end);
        if (end == start) {
            return false;
        }
        v.type = Json::Num;
        i_ += static_cast<size_t>(end - start);
        return true;
    }
    bool string(Json& v) {
        if (i_ >= s_.size() || s_[i_] != '"') {
            return false;
        }
        i_++;
        v.type = Json::Str;
        while (i_ < s_.size() && s_[i_] != '"') {
            if (s_[i_] == '\\' && i_ + 1 < s_.size()) {
                const char e = s_[i_ + 1];
                if (e == 'u') {
                    v.str += '?';   // names only: non-ASCII escapes do not matter here
                    i_ += 6;
                    continue;
                }
                v.str += e == 'n' ? '\n' : e == 't' ? '\t' : e;
                i_ += 2;
                continue;
            }
            v.str += s_[i_++];
        }
        if (i_ >= s_.size()) {
            return false;
        }
        i_++;
        return true;
    }
};

std::vector<uint8_t> base64(const std::string& s) {
    // Built once, thread-safely (models are read on the preload thread and the main thread at the same time).
    struct Table {
        int8_t v[256];
        Table() {
            std::memset(v, -1, sizeof v);
            const char* a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
            for (int k = 0; k < 64; k++) {
                v[static_cast<uint8_t>(a[k])] = static_cast<int8_t>(k);
            }
        }
    };
    static const Table kTable;
    const int8_t* table = kTable.v;
    std::vector<uint8_t> out;
    out.reserve(s.size() * 3 / 4);
    uint32_t acc = 0;
    int bits = 0;
    for (char c : s) {
        const int v = table[static_cast<uint8_t>(c)];
        if (v < 0) {
            continue;   // padding, line breaks
        }
        acc = (acc << 6) | static_cast<uint32_t>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<uint8_t>((acc >> bits) & 0xFF));
        }
    }
    return out;
}

bool readFile(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

// Column-major 4x4, as glTF stores it.
struct M4 {
    double m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    M4 operator*(const M4& o) const {
        M4 r;
        for (int c = 0; c < 4; c++) {
            for (int rr = 0; rr < 4; rr++) {
                double s = 0;
                for (int k = 0; k < 4; k++) {
                    s += m[k * 4 + rr] * o.m[c * 4 + k];
                }
                r.m[c * 4 + rr] = s;
            }
        }
        return r;
    }
    m3::V3 point(m3::V3 p) const {
        return {m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12], m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
                m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]};
    }
    m3::V3 dir(m3::V3 p) const {   // fine for rotations and uniform scale (normals are renormalised)
        return {m[0] * p.x + m[4] * p.y + m[8] * p.z, m[1] * p.x + m[5] * p.y + m[9] * p.z, m[2] * p.x + m[6] * p.y + m[10] * p.z};
    }
};

M4 nodeMatrix(const Json& node) {
    M4 out;
    if (const Json* mat = node.get("matrix"); mat && mat->type == Json::Arr && mat->arr.size() == 16) {
        for (int k = 0; k < 16; k++) {
            out.m[k] = mat->arr[static_cast<size_t>(k)].num;
        }
        return out;
    }
    double t[3] = {0, 0, 0}, q[4] = {0, 0, 0, 1}, s[3] = {1, 1, 1};
    if (const Json* a = node.get("translation"); a && a->arr.size() == 3) {
        for (int k = 0; k < 3; k++) t[k] = a->arr[static_cast<size_t>(k)].num;
    }
    if (const Json* a = node.get("rotation"); a && a->arr.size() == 4) {
        for (int k = 0; k < 4; k++) q[k] = a->arr[static_cast<size_t>(k)].num;
    }
    if (const Json* a = node.get("scale"); a && a->arr.size() == 3) {
        for (int k = 0; k < 3; k++) s[k] = a->arr[static_cast<size_t>(k)].num;
    }
    const double x = q[0], y = q[1], z = q[2], w = q[3];
    const double r[9] = {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w),
                         2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w),
                         2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)};   // columns
    for (int c = 0; c < 3; c++) {
        for (int rr = 0; rr < 3; rr++) {
            out.m[c * 4 + rr] = r[c * 3 + rr] * s[c];
        }
    }
    out.m[12] = t[0];
    out.m[13] = t[1];
    out.m[14] = t[2];
    return out;
}

struct Doc {
    Json j;
    std::vector<std::vector<uint8_t>> buffers;
};

// Element `i` of an accessor as up to 4 doubles. False when it cannot be read.
bool readElement(const Doc& d, const Json& acc, size_t i, double* out, int comps) {
    const Json* views = d.j.get("bufferViews");
    const int vi = acc.intOr("bufferView", -1);
    if (!views || vi < 0 || static_cast<size_t>(vi) >= views->arr.size()) {
        return false;
    }
    const Json& view = views->arr[static_cast<size_t>(vi)];
    const int bi = view.intOr("buffer", 0);
    if (bi < 0 || static_cast<size_t>(bi) >= d.buffers.size()) {
        return false;
    }
    const std::vector<uint8_t>& buf = d.buffers[static_cast<size_t>(bi)];
    const int ct = acc.intOr("componentType", 5126);
    const size_t csize = ct == 5126 || ct == 5125 ? 4 : ct == 5123 || ct == 5122 ? 2 : 1;
    // #785: the offsets and stride come from the file as doubles. A negative, NaN or huge one made an undefined cast,
    // and i * stride or off + size could wrap below buf.size(), so a crafted file read outside the buffer. Checked
    // here without any arithmetic that can overflow.
    const double viewOff = view.numOr("byteOffset", 0), accOff = acc.numOr("byteOffset", 0);
    const double rawStride = view.numOr("byteStride", 0);
    if (!(viewOff >= 0) || !(accOff >= 0) || !(rawStride >= 0) || !std::isfinite(viewOff + accOff + rawStride)) {
        return false;
    }
    const size_t elem = csize * static_cast<size_t>(comps);
    if (viewOff + accOff > static_cast<double>(buf.size()) || rawStride > static_cast<double>(buf.size())) {
        return false;
    }
    const size_t start = static_cast<size_t>(viewOff + accOff);
    const size_t stride = rawStride > 0 ? static_cast<size_t>(rawStride) : elem;
    if (stride > 0 && i > (buf.size() - start) / stride) {
        return false;
    }
    const size_t off = start + i * stride;
    if (off > buf.size() || elem > buf.size() - off) {
        return false;
    }
    for (int c = 0; c < comps; c++) {
        const uint8_t* p = buf.data() + off + c * csize;
        switch (ct) {
            case 5126: { float f; std::memcpy(&f, p, 4); out[c] = f; break; }
            case 5125: { uint32_t u; std::memcpy(&u, p, 4); out[c] = u; break; }
            case 5123: { uint16_t u; std::memcpy(&u, p, 2); out[c] = u; break; }
            case 5122: { int16_t u; std::memcpy(&u, p, 2); out[c] = u; break; }
            case 5121: out[c] = *p; break;
            default: out[c] = static_cast<int8_t>(*p); break;
        }
    }
    return true;
}

// #786: how many elements of an accessor to read: its "count", but never more than its buffer view can hold (from
// the view's start, with its stride), and 0 for a negative, NaN or absurd count. The count from the file used to size
// allocations as given, so a corrupt "count": 4e9 threw std::bad_alloc (or ran for minutes) and a NaN was undefined.
size_t accessorCount(const Doc& d, const Json& acc, int comps) {
    const double raw = acc.numOr("count", 0);
    if (!(raw > 0)) {
        return 0;
    }
    const Json* views = d.j.get("bufferViews");
    const int vi = acc.intOr("bufferView", -1);
    if (!views || vi < 0 || static_cast<size_t>(vi) >= views->arr.size()) {
        return 0;
    }
    const Json& view = views->arr[static_cast<size_t>(vi)];
    const int bi = view.intOr("buffer", 0);
    if (bi < 0 || static_cast<size_t>(bi) >= d.buffers.size()) {
        return 0;
    }
    const size_t size = d.buffers[static_cast<size_t>(bi)].size();
    const double start = view.numOr("byteOffset", 0) + acc.numOr("byteOffset", 0);
    const int ct = acc.intOr("componentType", 5126);
    const size_t csize = ct == 5126 || ct == 5125 ? 4 : ct == 5123 || ct == 5122 ? 2 : 1;
    const size_t elem = csize * static_cast<size_t>(std::max(1, comps));
    const double strideRaw = view.numOr("byteStride", 0);
    const size_t stride = strideRaw > 0 && strideRaw < 1e6 ? static_cast<size_t>(strideRaw) : elem;
    if (!(start >= 0) || start + elem > static_cast<double>(size)) {
        return 0;
    }
    const size_t fits = (size - static_cast<size_t>(start) - elem) / std::max<size_t>(1, stride) + 1;
    return raw >= static_cast<double>(fits) ? fits : static_cast<size_t>(raw);
}

void emitMesh(const Doc& d, int meshIndex, const M4& world, std::vector<Tri>& out) {
    const Json* meshes = d.j.get("meshes");
    const Json* accs = d.j.get("accessors");
    if (!meshes || !accs || meshIndex < 0 || static_cast<size_t>(meshIndex) >= meshes->arr.size()) {
        return;
    }
    const Json* materials = d.j.get("materials");
    const Json* prims = meshes->arr[static_cast<size_t>(meshIndex)].get("primitives");
    if (!prims) {
        return;
    }
    for (const Json& prim : prims->arr) {
        if (prim.intOr("mode", 4) != 4) {
            continue;   // triangles only
        }
        const Json* attrs = prim.get("attributes");
        const int pa = attrs ? attrs->intOr("POSITION", -1) : -1;
        if (pa < 0 || static_cast<size_t>(pa) >= accs->arr.size()) {
            continue;
        }
        const Json& posAcc = accs->arr[static_cast<size_t>(pa)];
        const int na = attrs->intOr("NORMAL", -1);
        const Json* nrmAcc = na >= 0 && static_cast<size_t>(na) < accs->arr.size() ? &accs->arr[static_cast<size_t>(na)] : nullptr;
        const int ca = attrs->intOr("COLOR_0", -1);
        const Json* colorAcc = ca >= 0 && static_cast<size_t>(ca) < accs->arr.size() ? &accs->arr[static_cast<size_t>(ca)] : nullptr;
        RGBA col(230, 230, 230);
        float gloss = 0;
        uint8_t surface = 0;
        const int mi = prim.intOr("material", -1);
        if (materials && mi >= 0 && static_cast<size_t>(mi) < materials->arr.size()) {
            const Json& mat = materials->arr[static_cast<size_t>(mi)];
            const Json* pbr = mat.get("pbrMetallicRoughness");
            // The surface texture from the material's name (the model generator names materials by what they are).
            if (const Json* nm = mat.get("name")) {
                const std::string n = nm->str;
                auto has = [&](const char* w) { return n.find(w) != std::string::npos; };
                surface = has("wood") ? 3
                        : has("alu") || has("grey_paint") ? 4
                        : has("steel") || has("stainless") || has("brass") || has("copper") ? 1
                        : has("polymer") || has("rubber") || has("plum") || has("bakelite") || has("od_paint") ? 2 : 0;
            }
            const Json* bc = pbr ? pbr->get("baseColorFactor") : nullptr;
            if (bc && bc->arr.size() >= 3) {
                auto ch = [&](size_t k) { return static_cast<int>(std::lround(std::max(0.0, std::min(1.0, bc->arr[k].num)) * 255)); };
                col = RGBA(ch(0), ch(1), ch(2));
            }
            // How shiny: smooth metal catches a sharp highlight, rough polymer or rubber hardly any.
            if (pbr && (pbr->get("metallicFactor") || pbr->get("roughnessFactor"))) {
                const double metal = std::max(0.0, std::min(1.0, pbr->numOr("metallicFactor", 1.0)));
                const double rough = std::max(0.0, std::min(1.0, pbr->numOr("roughnessFactor", 1.0)));
                gloss = static_cast<float>(std::max(0.02, std::min(1.0, std::pow(1.0 - rough, 1.5) * (0.35 + 0.65 * metal) * 1.25)));
            }
        }
        const size_t count = accessorCount(d, posAcc, 3);
        std::vector<uint32_t> idx;
        const int ia = prim.intOr("indices", -1);
        if (ia >= 0 && static_cast<size_t>(ia) < accs->arr.size()) {
            const Json& ic = accs->arr[static_cast<size_t>(ia)];
            const size_t n = accessorCount(d, ic, 1);
            idx.reserve(n);
            for (size_t k = 0; k < n; k++) {
                double v = 0;
                if (!readElement(d, ic, k, &v, 1)) {
                    break;
                }
                idx.push_back(static_cast<uint32_t>(v));
            }
        } else {
            for (size_t k = 0; k < count; k++) {
                idx.push_back(static_cast<uint32_t>(k));
            }
        }
        std::vector<m3::V3> pos(count), nrm(nrmAcc ? count : 0);
        std::vector<RGBA> vertexColor(colorAcc ? count : 0);
        bool readable = true;
        for (size_t k = 0; k < count && readable; k++) {
            double v[3] = {0, 0, 0};
            readable = readElement(d, posAcc, k, v, 3);   // (a position outside its buffer: the primitive is dropped)
            pos[k] = world.point({v[0], v[1], v[2]});
            if (nrmAcc) {
                double nv[3] = {0, 0, 1};
                readElement(d, *nrmAcc, k, nv, 3);
                nrm[k] = m3::normalized(world.dir({nv[0], nv[1], nv[2]}));
            }
            if (colorAcc) {
                double cv[4] = {1, 1, 1, 1};
                const int ncomp = colorAcc->get("type") && colorAcc->get("type")->str == "VEC3" ? 3 : 4;
                if (readElement(d, *colorAcc, k, cv, ncomp)) {
                    const int ct = colorAcc->intOr("componentType", 5126);
                    const double scale = ct == 5121 ? 1.0 / 255.0 : ct == 5123 ? 1.0 / 65535.0 : 1.0;
                    auto channel = [&](int c) { return static_cast<int>(std::lround(std::clamp(cv[c] * scale, 0.0, 1.0) * 255.0)); };
                    vertexColor[k] = RGBA(channel(0), channel(1), channel(2));
                }
            }
        }
        if (!readable) {
            continue;
        }
        for (size_t k = 0; k + 2 < idx.size(); k += 3) {
            if (idx[k] >= count || idx[k + 1] >= count || idx[k + 2] >= count) {
                continue;
            }
            Tri t;
            t.color = col;
            if (colorAcc) {
                const RGBA a = vertexColor[idx[k]], b = vertexColor[idx[k + 1]], c = vertexColor[idx[k + 2]];
                t.color = RGBA((a.r + b.r + c.r) / 3, (a.g + b.g + c.g) / 3, (a.b + b.b + c.b) / 3);
                t.painted = true;
            }
            t.gloss = gloss;
            t.surface = surface;
            t.hasNormals = nrmAcc != nullptr;
            for (int c = 0; c < 3; c++) {
                t.p[c] = pos[idx[k + c]];
                if (t.hasNormals) {
                    t.n[c] = nrm[idx[k + c]];
                }
            }
            out.push_back(t);
        }
    }
}

// A node is drawn at most once (#787). glTF gives each node one parent at most, so a node reached a second time is a
// broken (or hostile) file: children [B, B] under A and [A, A] under B used to fan out 2^64 visits.
void walk(const Doc& d, int nodeIndex, const M4& parent, std::vector<Tri>& out, int depth, std::vector<char>& seen) {
    const Json* nodes = d.j.get("nodes");
    if (!nodes || nodeIndex < 0 || static_cast<size_t>(nodeIndex) >= nodes->arr.size() || depth > 64) {
        return;
    }
    if (seen.size() < nodes->arr.size()) {
        seen.resize(nodes->arr.size(), 0);
    }
    if (seen[static_cast<size_t>(nodeIndex)]) {
        return;
    }
    seen[static_cast<size_t>(nodeIndex)] = 1;
    const Json& node = nodes->arr[static_cast<size_t>(nodeIndex)];
    const M4 world = parent * nodeMatrix(node);
    emitMesh(d, node.intOr("mesh", -1), world, out);
    if (const Json* kids = node.get("children")) {
        for (const Json& k : kids->arr) {
            walk(d, static_cast<int>(k.num), world, out, depth + 1, seen);
        }
    }
}

} // namespace

static bool loadUnguarded(const std::string& path, std::vector<Tri>& out, std::string* error) {
    auto fail = [&](const char* why) {
        if (error) {
            *error = why;
        }
        return false;
    };
    std::string raw;
    if (!readFile(path, raw)) {
        return fail("cannot read the file");
    }
    Doc d;
    std::string json;
    std::vector<uint8_t> glbBin;
    if (raw.size() >= 12 && raw.compare(0, 4, "glTF") == 0) {
        // Binary container: a JSON chunk, then (usually) one binary chunk that is buffer 0.
        size_t off = 12;
        while (off + 8 <= raw.size()) {
            uint32_t len, type;
            std::memcpy(&len, raw.data() + off, 4);
            std::memcpy(&type, raw.data() + off + 4, 4);
            off += 8;
            if (off + len > raw.size()) {
                return fail("truncated .glb");
            }
            if (type == 0x4E4F534Au) {
                json.assign(raw.data() + off, len);
            } else if (type == 0x004E4942u) {
                glbBin.assign(raw.begin() + static_cast<std::ptrdiff_t>(off), raw.begin() + static_cast<std::ptrdiff_t>(off + len));
            }
            off += (len + 3) & ~3u;
        }
    } else {
        json = raw;
    }
    if (!Parser(json).parse(d.j) || d.j.type != Json::Obj) {
        return fail("the JSON could not be read");
    }
    const std::string dir = path.find('/') == std::string::npos ? std::string() : path.substr(0, path.rfind('/') + 1);
    if (const Json* bufs = d.j.get("buffers")) {
        for (const Json& b : bufs->arr) {
            const Json* uri = b.get("uri");
            if (!uri) {
                d.buffers.push_back(glbBin);
            } else if (uri->str.rfind("data:", 0) == 0) {
                const size_t comma = uri->str.find(',');
                d.buffers.push_back(base64(comma == std::string::npos ? std::string() : uri->str.substr(comma + 1)));
            } else {
                std::string bin;
                if (!readFile(dir + uri->str, bin)) {
                    return fail("a buffer file next to the model is missing");
                }
                d.buffers.emplace_back(bin.begin(), bin.end());
            }
        }
    }
    const size_t before = out.size();
    const Json* scenes = d.j.get("scenes");
    const int si = d.j.intOr("scene", 0);
    if (scenes && si >= 0 && static_cast<size_t>(si) < scenes->arr.size() && scenes->arr[static_cast<size_t>(si)].get("nodes")) {
        std::vector<char> seen;
        for (const Json& n : scenes->arr[static_cast<size_t>(si)].get("nodes")->arr) {
            walk(d, static_cast<int>(n.num), M4{}, out, 0, seen);
        }
    } else if (const Json* nodes = d.j.get("nodes")) {
        // No scene: the roots are the nodes no other node lists as a child (each child under its parent once, #787).
        std::vector<char> child(nodes->arr.size(), 0), seen;
        for (const Json& n : nodes->arr) {
            if (const Json* kids = n.get("children")) {
                for (const Json& k : kids->arr) {
                    const int c = static_cast<int>(k.num);
                    if (c >= 0 && static_cast<size_t>(c) < child.size()) child[static_cast<size_t>(c)] = 1;
                }
            }
        }
        for (size_t k = 0; k < nodes->arr.size(); k++) {
            if (!child[k]) walk(d, static_cast<int>(k), M4{}, out, 0, seen);
        }
    } else if (const Json* meshes = d.j.get("meshes")) {
        for (size_t k = 0; k < meshes->arr.size(); k++) {
            emitMesh(d, static_cast<int>(k), M4{}, out);
        }
    }
    if (out.size() == before) {
        return fail("no triangles found");
    }
    return true;
}

// #786: a corrupt or hostile model file fails to load instead of ending the game (an allocation it asks for that
// cannot be had throws, and nothing above caught it).
bool load(const std::string& path, std::vector<Tri>& out, std::string* error) {
    try {
        return loadUnguarded(path, out, error);
    } catch (const std::exception& e) {
        out.clear();
        if (error) {
            *error = std::string("bad model file: ") + e.what();
        }
        return false;
    }
}

size_t simplify(std::vector<Tri>& tris, size_t budget) {
    if (tris.size() <= budget || tris.empty()) {
        return tris.size();
    }
    // Wind every face the way its stored normals look, so the merged faces keep pointing out.
    bool anyNormals = false;
    for (Tri& t : tris) {
        anyNormals = anyNormals || t.hasNormals;
        if (t.hasNormals) {
            const m3::V3 face = m3::cross(t.p[1] - t.p[0], t.p[2] - t.p[0]);
            if (m3::dot(face, t.n[0] + t.n[1] + t.n[2]) < 0) {
                std::swap(t.p[1], t.p[2]);
                std::swap(t.n[1], t.n[2]);
            }
        }
    }
    m3::V3 lo = tris[0].p[0], hi = lo;
    for (const Tri& t : tris) {
        for (const m3::V3& q : t.p) {
            lo = {std::min(lo.x, q.x), std::min(lo.y, q.y), std::min(lo.z, q.z)};
            hi = {std::max(hi.x, q.x), std::max(hi.y, q.y), std::max(hi.z, q.z)};
        }
    }
    const double ext = std::max({hi.x - lo.x, hi.y - lo.y, hi.z - lo.z, 1e-12});
    struct Face {
        uint32_t c[3];
        RGBA color;
        float gloss;
        uint8_t surface;
        bool painted;
    };
    std::vector<m3::V3> pos;
    std::vector<Face> faces;
    // Each axis uses seven bits, leaving room for the material in the cell key.
    for (int g = 128; g >= 4; g = g * 4 / 5) {
        std::unordered_map<uint64_t, uint32_t> cell;
        std::vector<m3::V3> sum;
        std::vector<int> count;
        auto clusterOf = [&](const m3::V3& q, uint64_t material) {
            auto ix = [&](double v, double l) {
                return static_cast<uint64_t>(std::min<double>(g - 1, std::max(0.0, std::floor((v - l) / ext * g))));
            };
            const uint64_t key = (material << 21) | (ix(q.x, lo.x) << 14) | (ix(q.y, lo.y) << 7) | ix(q.z, lo.z);
            auto it = cell.emplace(key, static_cast<uint32_t>(sum.size()));
            if (it.second) {
                sum.push_back({0, 0, 0});
                count.push_back(0);
            }
            sum[it.first->second] = sum[it.first->second] + q;
            count[it.first->second]++;
            return it.first->second;
        };
        faces.clear();
        // Material boundaries can split each spatial cell into several clusters.
        std::set<std::array<uint32_t, 3>> seen;
        for (const Tri& t : tris) {
            uint32_t glossBits;
            static_assert(sizeof(glossBits) == sizeof(t.gloss));
            std::memcpy(&glossBits, &t.gloss, sizeof(glossBits));
            const uint64_t material = (uint64_t{glossBits} << 9) | (uint64_t{t.surface} << 1) | t.painted;
            Face f{{clusterOf(t.p[0], material), clusterOf(t.p[1], material), clusterOf(t.p[2], material)},
                   t.color, t.gloss, t.surface, t.painted};
            if (f.c[0] == f.c[1] || f.c[1] == f.c[2] || f.c[0] == f.c[2]) {
                continue;
            }
            // The same three clusters in the same turning order is one face (the reverse order is its back).
            int r = 0;
            if (f.c[1] < f.c[r]) r = 1;
            if (f.c[2] < f.c[r]) r = 2;
            const std::array<uint32_t, 3> key{f.c[r], f.c[(r + 1) % 3], f.c[(r + 2) % 3]};
            if (seen.insert(key).second) {
                faces.push_back(f);
            }
        }
        pos.resize(sum.size());
        for (size_t i = 0; i < sum.size(); i++) {
            pos[i] = sum[i] * (1.0 / count[i]);
        }
        if (faces.size() <= budget) {
            break;
        }
    }
    // Smooth normals per merged corner, from the area-weighted faces round it.
    std::vector<m3::V3> vn(pos.size(), m3::V3{0, 0, 0});
    std::vector<m3::V3> fn(faces.size());
    for (size_t i = 0; i < faces.size(); i++) {
        const Face& f = faces[i];
        fn[i] = m3::cross(pos[f.c[1]] - pos[f.c[0]], pos[f.c[2]] - pos[f.c[0]]);
        for (uint32_t c : f.c) {
            vn[c] = vn[c] + fn[i];
        }
    }
    std::vector<Tri> out;
    out.reserve(faces.size());
    for (size_t i = 0; i < faces.size(); i++) {
        const double len = m3::length(fn[i]);
        if (len < 1e-30) {
            continue;
        }
        const m3::V3 n = fn[i] * (1.0 / len);
        Tri t;
        t.color = faces[i].color;
        t.gloss = faces[i].gloss;
        t.surface = faces[i].surface;
        t.painted = faces[i].painted;
        t.hasNormals = anyNormals;   // without normals the winding is a guess: the faces stay two-sided
        for (int k = 0; k < 3; k++) {
            const uint32_t c = faces[i].c[k];
            t.p[k] = pos[c];
            const double l = m3::length(vn[c]);
            const m3::V3 s = l > 1e-30 ? vn[c] * (1.0 / l) : n;
            t.n[k] = m3::dot(s, n) > 0.7 ? s : n;
        }
        out.push_back(t);
    }
    tris.swap(out);
    return tris.size();
}

bool loadFirstInFolder(const std::string& dir, std::vector<Tri>& out) {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<std::string> files;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        std::string ext = entry.path().extension().string();
        for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (ext == ".gltf" || ext == ".glb") {
            files.push_back(entry.path().string());
        }
    }
    std::sort(files.begin(), files.end());
    for (const std::string& f : files) {
        if (load(f, out)) {
            return true;
        }
        out.clear();
    }
    return false;
}

std::map<std::string, double> readAlign(const std::string& path) {
    std::map<std::string, double> values;
    std::ifstream in(path);
    std::string key;
    double v;
    while (in >> key >> v) {
        values[key] = v;
    }
    return values;
}

} // namespace gltf
