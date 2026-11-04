#include "gfx/GltfLoader.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>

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

    void skip() {
        while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\n' || s_[i_] == '\r' || s_[i_] == '\t')) {
            i_++;
        }
    }
    bool value(Json& v) {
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
    static int8_t table[256];
    static bool init = false;
    if (!init) {
        std::memset(table, -1, sizeof table);
        const char* a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int k = 0; k < 64; k++) {
            table[static_cast<uint8_t>(a[k])] = static_cast<int8_t>(k);
        }
        init = true;
    }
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
    const size_t stride = view.numOr("byteStride", 0) > 0 ? static_cast<size_t>(view.numOr("byteStride", 0)) : csize * comps;
    const size_t off = static_cast<size_t>(view.numOr("byteOffset", 0) + acc.numOr("byteOffset", 0)) + i * stride;
    if (off + csize * comps > buf.size()) {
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
        RGBA col(230, 230, 230);
        const int mi = prim.intOr("material", -1);
        if (materials && mi >= 0 && static_cast<size_t>(mi) < materials->arr.size()) {
            const Json* pbr = materials->arr[static_cast<size_t>(mi)].get("pbrMetallicRoughness");
            const Json* bc = pbr ? pbr->get("baseColorFactor") : nullptr;
            if (bc && bc->arr.size() >= 3) {
                auto ch = [&](size_t k) { return static_cast<int>(std::lround(std::max(0.0, std::min(1.0, bc->arr[k].num)) * 255)); };
                col = RGBA(ch(0), ch(1), ch(2));
            }
        }
        const size_t count = static_cast<size_t>(posAcc.numOr("count", 0));
        std::vector<uint32_t> idx;
        const int ia = prim.intOr("indices", -1);
        if (ia >= 0 && static_cast<size_t>(ia) < accs->arr.size()) {
            const Json& ic = accs->arr[static_cast<size_t>(ia)];
            const size_t n = static_cast<size_t>(ic.numOr("count", 0));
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
        for (size_t k = 0; k < count; k++) {
            double v[3] = {0, 0, 0};
            readElement(d, posAcc, k, v, 3);
            pos[k] = world.point({v[0], v[1], v[2]});
            if (nrmAcc) {
                double nv[3] = {0, 0, 1};
                readElement(d, *nrmAcc, k, nv, 3);
                nrm[k] = m3::normalized(world.dir({nv[0], nv[1], nv[2]}));
            }
        }
        for (size_t k = 0; k + 2 < idx.size(); k += 3) {
            if (idx[k] >= count || idx[k + 1] >= count || idx[k + 2] >= count) {
                continue;
            }
            Tri t;
            t.color = col;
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

void walk(const Doc& d, int nodeIndex, const M4& parent, std::vector<Tri>& out, int depth) {
    const Json* nodes = d.j.get("nodes");
    if (!nodes || nodeIndex < 0 || static_cast<size_t>(nodeIndex) >= nodes->arr.size() || depth > 64) {
        return;
    }
    const Json& node = nodes->arr[static_cast<size_t>(nodeIndex)];
    const M4 world = parent * nodeMatrix(node);
    emitMesh(d, node.intOr("mesh", -1), world, out);
    if (const Json* kids = node.get("children")) {
        for (const Json& k : kids->arr) {
            walk(d, static_cast<int>(k.num), world, out, depth + 1);
        }
    }
}

} // namespace

bool load(const std::string& path, std::vector<Tri>& out, std::string* error) {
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
        for (const Json& n : scenes->arr[static_cast<size_t>(si)].get("nodes")->arr) {
            walk(d, static_cast<int>(n.num), M4{}, out, 0);
        }
    } else if (const Json* nodes = d.j.get("nodes")) {
        for (size_t k = 0; k < nodes->arr.size(); k++) {
            walk(d, static_cast<int>(k), M4{}, out, 0);   // no scene: every node as a root (children may repeat)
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

} // namespace gltf
