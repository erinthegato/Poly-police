#include "Renderer.h"
#include "../../render/FontData.h"
#include <vitaGL.h>
#include <psp2/io/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void (*Renderer::log)(const char*) = 0;
static void initLog(const char* step) { if (Renderer::log) Renderer::log(step); }

namespace {

struct GpuMesh { GLuint vbo, ibo; GLsizei indexCount; };
GpuMesh gpu[MeshLibrary::MESH_COUNT];

GLuint worldProg, hudProg, fontTex;
GLint uMvp, uModel, uTint, uFlash, uDent, uDentBox;
GLint uSunDir, uSunColor, uSky, uHorizon, uGround, uFogColor, uFogParams, uEye, uWeather;
GLint uHudMvp, uFontTex;

char* readFile(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) { printf("missing %s\n", path); return 0; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char* s = (char*)malloc(n + 1);
    if (s && fread(s, 1, n, f) == (size_t)n) s[n] = 0;
    else { free(s); s = 0; }
    fclose(f);
    return s;
}

// Writes why a shader failed to ux0:data/PolyPolice/shader_log.txt (the Vita has no console)
void logShaderError(const char* path, GLuint sh) {
    sceIoMkdir("ux0:data/PolyPolice", 0777);
    FILE* f = fopen("ux0:data/PolyPolice/shader_log.txt", "a");
    if (!f) return;
    fprintf(f, "shader failed: %s\n", path);
    if (sh) {
        static char log[4096];
        GLsizei n = 0;
        log[0] = 0;
        glGetShaderInfoLog(sh, sizeof(log), &n, log);
        fprintf(f, "%s\n", log);
    }
    fclose(f);
}

GLuint compile(GLenum type, const char* path) {
    char* src = readFile(path);
    if (!src) { logShaderError(path, 0); return 0; }
    // Our shaders are Cg, not GLSL: say so, or vitaGL runs them through its GLSL translator
    // (which breaks them, and linking the broken program crashes the game).
    GLuint sh = glCreateShader(type == GL_VERTEX_SHADER ? GL_CG_VERTEX_SHADER_EXT : GL_CG_FRAGMENT_SHADER_EXT);
    GLint len = (GLint)strlen(src);
    glShaderSource(sh, 1, (const GLchar**)&src, &len);
    {
        char m[96];
        snprintf(m, sizeof(m), "  compiling %s", path);
        initLog(m);
    }
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    free(src);
    if (!ok) { printf("shader failed: %s\n", path); logShaderError(path, sh); glDeleteShader(sh); return 0; }
    return sh;
}

// Attribute slots: 0 position, 1 normal, 2 texcoord, 3 color
GLuint link(const char* vs, const char* fs, bool world) {
    GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) return 0;   // never link a shader that didn't compile: vitaGL crashes on it
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glBindAttribLocation(p, 0, "position");
    if (world) glBindAttribLocation(p, 1, "normal");
    glBindAttribLocation(p, 2, "texcoord");
    glBindAttribLocation(p, 3, "color");
    initLog("  linking");
    glLinkProgram(p);
    return p;
}

int boundMesh = -1;
int viewW = 960, viewH = 544;

void drawItem(const DrawItem& it, const Mat4& viewProj) {
    const GpuMesh& g = gpu[it.mesh];
    if (g.indexCount == 0) return;
    if (boundMesh != it.mesh) {
        glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ibo);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)12);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)24);
        glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), (void*)32);
        boundMesh = it.mesh;
    }
    // Matrices go up row by row, exactly like on the PS3 (the shaders use mul(M, v)).
    Mat4 mvp = viewProj * it.model;
    glUniformMatrix4fv(uMvp, 1, GL_FALSE, mvp.m);
    glUniformMatrix4fv(uModel, 1, GL_FALSE, it.model.m);
    glUniform4fv(uTint, 1, it.tint);
    glUniform4fv(uFlash, 1, it.flash);
    glUniform4fv(uDent, 1, it.dent);
    glUniform4fv(uDentBox, 1, it.dentBox);
    glDrawElements(GL_TRIANGLES, g.indexCount, GL_UNSIGNED_SHORT, (void*)0);
}

void drawPass(const Scene& s, int pass, const Mat4& viewProj) {
    for (int i = 0; i < s.itemCount; ++i)
        if (s.items[i].pass == pass) drawItem(s.items[i], viewProj);
}

uint16_t* hudIndices;

void drawCanvases(const Scene& s) {
    if (s.hudQuadCount == 0) return;
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    boundMesh = -1;
    glUseProgram(hudProg);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fontTex);
    glUniform1i(uFontTex, 0);
    glDisableVertexAttribArray(1);
    // Client-side arrays: vitaGL copies them into GPU memory for this frame
    const uint8_t* base = (const uint8_t*)s.hud;
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(HudVertex), base + 0);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(HudVertex), base + 8);
    glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(HudVertex), base + 16);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    for (int c = 0; c < s.canvasCount; ++c) {
        const Canvas& cv = s.canvases[c];
        if (cv.quadCount == 0) continue;
        if (cv.depthTest) { glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); } else glDisable(GL_DEPTH_TEST);
        glUniformMatrix4fv(uHudMvp, 1, GL_FALSE, cv.mvp.m);
        glDrawElements(GL_TRIANGLES, cv.quadCount * 6, GL_UNSIGNED_SHORT, hudIndices + cv.quadStart * 6);
    }
    glEnableVertexAttribArray(1);
    glDepthMask(GL_TRUE);
}

}   // namespace

bool Renderer::initGL() {
    // 2x MSAA keeps the PS3 look without costing too much fill rate
    initLog("vitaGL: starting");
    vglInitExtended(0, 960, 544, 16 * 1024 * 1024, SCE_GXM_MULTISAMPLE_2X);
    glViewport(0, 0, 960, 544);
    initLog("vitaGL: started, compiling the HUD shaders");
    hudProg = link("app0:shaders/hud_v.cg", "app0:shaders/hud_f.cg", false);
    if (!hudProg) return false;   // the reason is in ux0:data/PolyPolice/shader_log.txt
    initLog("HUD shaders ready");
    uHudMvp = glGetUniformLocation(hudProg, "mvp");
    uFontTex = glGetUniformLocation(hudProg, "fontTex");

    // Font atlas: white, with the font's coverage in alpha
    uint8_t* t = (uint8_t*)malloc(font::ATLAS * font::ATLAS * 4);
    for (int i = 0; i < font::ATLAS * font::ATLAS; ++i) {
        t[i * 4 + 0] = t[i * 4 + 1] = t[i * 4 + 2] = 255;
        t[i * 4 + 3] = font::alpha[i];
    }
    glGenTextures(1, &fontTex);
    glBindTexture(GL_TEXTURE_2D, fontTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, font::ATLAS, font::ATLAS, 0, GL_RGBA, GL_UNSIGNED_BYTE, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    free(t);

    hudIndices = (uint16_t*)malloc(sizeof(uint16_t) * Scene::MAX_HUD_QUADS * 6);
    for (int q = 0; q < Scene::MAX_HUD_QUADS; ++q) {
        uint16_t v = (uint16_t)(q * 4);
        uint16_t* I = hudIndices + q * 6;
        I[0] = v; I[1] = v + 1; I[2] = v + 2; I[3] = v; I[4] = v + 2; I[5] = v + 3;
    }
    for (int a = 0; a < 4; ++a) glEnableVertexAttribArray(a);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    return true;
}

bool Renderer::initWorld() {
    initLog("compiling the world shader");
    worldProg = link("app0:shaders/world_v.cg", "app0:shaders/world_f.cg", true);
    if (!worldProg) return false;
    initLog("world shader ready");
    uMvp = glGetUniformLocation(worldProg, "mvp");
    uModel = glGetUniformLocation(worldProg, "model");
    uTint = glGetUniformLocation(worldProg, "tint");
    uFlash = glGetUniformLocation(worldProg, "flash");
    uDent = glGetUniformLocation(worldProg, "dent");
    uDentBox = glGetUniformLocation(worldProg, "dentBox");
    uSunDir = glGetUniformLocation(worldProg, "sunDir");
    uSunColor = glGetUniformLocation(worldProg, "sunColor");
    uSky = glGetUniformLocation(worldProg, "skyColor");
    uHorizon = glGetUniformLocation(worldProg, "horizonColor");
    uGround = glGetUniformLocation(worldProg, "groundColor");
    uFogColor = glGetUniformLocation(worldProg, "fogColor");
    uFogParams = glGetUniformLocation(worldProg, "fogParams");
    uEye = glGetUniformLocation(worldProg, "eyePos");
    uWeather = glGetUniformLocation(worldProg, "weather");
    return true;
}

bool Renderer::uploadMesh(const MeshLibrary& lib, int i) {
    const MeshData& m = lib.get(i);
    GpuMesh& g = gpu[i];
    if (g.vbo) retireMesh(i);
    g.indexCount = 0;
    if (m.vertexCount == 0 || m.indexCount == 0 || !m.vertices) return true;
    glGenBuffers(1, &g.vbo);
    glGenBuffers(1, &g.ibo);
    glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(Vertex) * m.vertexCount, m.vertices, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(uint16_t) * m.indexCount, m.indices, GL_STATIC_DRAW);
    g.indexCount = m.indexCount;
    boundMesh = -1;
    return true;
}

void Renderer::retireMesh(int i) {
    GpuMesh& g = gpu[i];
    if (g.vbo) glDeleteBuffers(1, &g.vbo);   // vitaGL keeps the memory until the GPU is done with it
    if (g.ibo) glDeleteBuffers(1, &g.ibo);
    g.vbo = g.ibo = 0;
    g.indexCount = 0;
    boundMesh = -1;
}

void Renderer::upload(const MeshLibrary& lib) {
    for (int i = 0; i < MeshLibrary::MESH_COUNT; ++i) uploadMesh(lib, i);
}

void Renderer::draw(const Scene& s, bool cullFlip) {
    const Lighting& L = s.light;
    glViewport(0, 0, viewW, viewH);
    glClearColor(clampf(L.fogColor.x, 0, 1), clampf(L.fogColor.y, 0, 1), clampf(L.fogColor.z, 0, 1), 1.0f);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (!worldProg) { drawCanvases(s); return; }   // loading screen while the world shader compiles

    glUseProgram(worldProg);
    glUniform3f(uSunDir, L.sunDir.x, L.sunDir.y, L.sunDir.z);
    glUniform3f(uSunColor, L.sunColor.x, L.sunColor.y, L.sunColor.z);
    glUniform3f(uSky, L.skyColor.x, L.skyColor.y, L.skyColor.z);
    glUniform3f(uHorizon, L.horizonColor.x, L.horizonColor.y, L.horizonColor.z);
    glUniform3f(uGround, L.groundColor.x, L.groundColor.y, L.groundColor.z);
    glUniform3f(uFogColor, L.fogColor.x, L.fogColor.y, L.fogColor.z);
    glUniform4f(uFogParams, L.fogStart, 1.0f / L.fogRange, L.fogMax, L.night);
    glUniform3f(uEye, s.eye.x, s.eye.y, s.eye.z);
    glUniform4f(uWeather, L.wetness, L.puddles, L.rain, 0.0f);
    boundMesh = -1;

    glFrontFace(cullFlip ? GL_CW : GL_CCW);
    glCullFace(GL_BACK);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    // Sky without depth
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    drawPass(s, PASS_SKY, s.viewProj);
    // Opaque world
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    drawPass(s, PASS_OPAQUE, s.viewProj);
    // Shadows and smoke
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_LEQUAL);
    drawPass(s, PASS_BLEND, s.viewProj);
    glDisable(GL_BLEND);
    // Car cabin with fresh depth
    if (s.interiorVisible) {
        glDepthMask(GL_TRUE);
        glClear(GL_DEPTH_BUFFER_BIT);
        glDepthFunc(GL_LESS);
        drawPass(s, PASS_INTERIOR, s.viewProjInterior);
        glEnable(GL_BLEND);
        glDepthMask(GL_FALSE);
        glDepthFunc(GL_LEQUAL);
        drawPass(s, PASS_INTERIOR_BLEND, s.viewProjInterior);
        glDisable(GL_BLEND);
    }
    drawCanvases(s);
}

void Renderer::flip() {
    vglSwapBuffers(GL_FALSE);
}

void Renderer::setPerformance(bool fast) {
    viewW = fast ? 720 : 960;
    viewH = fast ? 408 : 544;
    vglSwapResolution(viewW, viewH);
}
