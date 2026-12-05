// PS3 RSX renderer: uploads the procedural meshes once, then draws a Scene each frame.
#pragma once
#include "../../render/Scene.h"

class Renderer {
public:
    bool init();                          // video mode, frame buffers, shaders, font texture
    void upload(const MeshLibrary& lib);  // copies every built mesh into RSX memory
    bool uploadMesh(const MeshLibrary& lib, int id);   // one streamed mesh
    void retireMesh(int id);              // stop drawing it; RSX memory is freed a few frames later
    void draw(const Scene& scene, bool cullFlip);
    void flip();
    void shutdown();
    float aspect() const;
    int width() const;
    int height() const;
};
