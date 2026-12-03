// PS3 RSX renderer: uploads the procedural meshes once, then draws a Scene each frame.
#pragma once
#include "../../render/Scene.h"

class Renderer {
public:
    bool init();                          // video mode, frame buffers, shaders, font texture
    void upload(const MeshLibrary& lib);  // copies every mesh into RSX memory
    void draw(const Scene& scene, bool cullFlip);
    void flip();
    void shutdown();
    float aspect() const;
    int width() const;
    int height() const;
};
