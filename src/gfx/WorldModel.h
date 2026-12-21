#pragma once

#include <string>
#include <vector>

#include "gfx/World3D.h"

namespace worldmodel {

// Append a converted .mdl inside this collision box. The source's z=0 stays on the ground.
// Returns false when the file cannot be read, so the built-in geometry can be used instead.
bool append(w3d::MeshData& dst, const std::string& path, float x0, float y0, float z0,
            float x1, float y1, float z1, bool lod = false, bool solidOnly = false, int turns = 0);

// The stable texture-layer registry shared by level meshes, including cached upper floors.
const std::vector<std::string>& texturePaths();
bool hasPackedSurface(size_t layer);

// W10: a model's own size (x, y, z, in its file's units), loading it if needed. False if it cannot be read.
bool modelSize(const std::string& file, float out[3]);

// W10: while a Recorder lives (on this thread), append() records each placement it would bake (when the model
// loads) into `out` and adds no triangles. Passing nullptr bakes the same full-detail sources for comparison. Recorders do not nest.
class Recorder {
public:
    explicit Recorder(std::vector<w3d::ModelPlacement>* out);
    ~Recorder();
    Recorder(const Recorder&) = delete;
    Recorder& operator=(const Recorder&) = delete;
};
// Select stable source assets while a Recorder is live, including the baked reference mode.
bool recordingPlacements();

} // namespace worldmodel
