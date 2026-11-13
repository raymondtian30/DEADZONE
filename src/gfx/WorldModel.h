#pragma once

#include <string>
#include <vector>

namespace w3d { struct MeshData; }

namespace worldmodel {

// Append a converted .mdl inside this collision box. The source's z=0 stays on the ground.
// Returns false when the file cannot be read, so the built-in geometry can be used instead.
bool append(w3d::MeshData& dst, const std::string& path, float x0, float y0, float z0,
            float x1, float y1, float z1, bool lod = false, bool solidOnly = false);

// The stable texture-layer registry shared by level meshes, including cached upper floors.
const std::vector<std::string>& texturePaths();

} // namespace worldmodel
