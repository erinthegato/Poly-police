// PS Vita renderer (vitaGL): the same Scene as the PS3, drawn with the same Cg shaders
// (shaders/vita/, compiled on the Vita at startup).
#pragma once
#include "../../render/Scene.h"

class Renderer {
public:
    bool init();                          // GPU, shaders, font texture
    void upload(const MeshLibrary& lib);  // every built mesh into GPU memory
    bool uploadMesh(const MeshLibrary& lib, int id);
    void retireMesh(int id);              // vitaGL frees it once the GPU is done with it
    void draw(const Scene& scene, bool cullFlip);
    void flip();
    void setPerformance(bool fast);       // fast: 720 x 408, scaled up by the display
    float aspect() const { return 960.0f / 544.0f; }
    int width() const { return 960; }
    int height() const { return 544; }
};
