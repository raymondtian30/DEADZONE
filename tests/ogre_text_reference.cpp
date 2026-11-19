// Render the Metal text fixture through the original raylib Canvas at explicit DPI.
#include "platform/ogre/CanvasDiagnostics.h"
#include "raylib.h"

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    int dpi = std::stoi(argv[1]);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(350, 165, "Canvas reference");
    Canvas canvas;
    canvas.init("assets", dpi);
    auto target = LoadRenderTexture(350*dpi, 165*dpi);
    BeginTextureMode(target);
    canvas.beginFrame();
    canvas.scale(dpi, dpi);
    diagnostic::text(canvas);
    EndTextureMode();
    auto image = LoadImageFromTexture(target.texture);
    ImageFlipVertical(&image);
    bool ok = ExportImage(image, argv[2]);
    UnloadImage(image);
    UnloadRenderTexture(target);
    canvas.shutdown();
    CloseWindow();
    return ok ? 0 : 1;
}
