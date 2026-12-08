#pragma once

#include <string>

#include "gfx/Model3D.h"

// Attachment models read from assets/models/attachments/<folder>/ (one .gltf or .glb per folder, any name). Each is
// read once, cut down to a triangle budget, turned into the game's axes (+x right, +y up, +z toward the muzzle),
// scaled to centimetres and moved so its origin is where its group wants it:
//   optics          bottom of the mount at y = 0, centred on x, the middle of the model at z = 0
//   muzzle devices  on the bore axis (x = y = 0), the back end at z = 0
//   lasers, lights  clamp bottom at y = 0 as if on top of a rail, centred on x, the back at z = 0
//   grips, bipod    top of the clamp at y = 0, centred on x, the middle at z = 0
// An `align.txt` next to the file may hold `rotate_x`, `rotate_y`, `rotate_z` (degrees, applied in that order to the
// file's own axes, to turn it so +Y is up and +Z is forward), `scale_cm` (centimetres per file unit) and `sight_y`
// (file units above the mount bottom). No raylib: the tests read the same models.
namespace attachmodel {

struct Part {
    m3::Model model;         // metres, game axes, origin as above
    double length = 0;       // cm along z
    double sightY = 0;       // optics: the sight line above the mount bottom, cm
    m3::V3 lens{0, 0, 0};    // lasers and lights: where the beam leaves (front-most point, centre of the front face), metres
    size_t fileTriangles = 0;   // how many the file had before it was cut down
};

// The folder name under assets/models/attachments for an attachment id ("" when it has none).
const char* folder(int id);
// Resolves the folder for an attachment. Empty when disabled or the id has no folder.
std::string modelDir(int id);
// The model for an attachment, or nullptr when its folder has no file (the built-in model is drawn). Read on first
// use. FPS_MODELS=off disables file models. FPS_MODELS=<dir> uses <dir>/attachments/<name>/ when that folder
// exists and falls back to assets/models/attachments/<name>/ otherwise. This also applies to micro().
const Part* get(int id);
// The handgun's own red dot (folder micro_dot): small enough for a slide, which the rifle-sized red_dot is not. Read
// on first use; nullptr when there is no file.
const Part* micro();
// Starts reading every attachment model on a background thread, so the first gunsmith visit does not stall.
void preload();
// Reads one attachment model from a folder (for get() and the tests). False when there is no readable file.
bool loadFrom(const std::string& dir, int id, Part& out);

} // namespace attachmodel
