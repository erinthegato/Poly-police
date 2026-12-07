// RSX rendering with PSL1GHT. Based on the structure of the PSL1GHT "rsxtest" sample.
#include "Renderer.h"
#include "../../render/FontData.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <malloc.h>
#include <ppu-types.h>
#include <rsx/rsx.h>
#include <sysutil/video.h>

// Compiled shaders, embedded by the Makefile (see shaders/*.vcg / *.fcg)
#include "world_vpo.h"
#include "world_fpo.h"
#include "hud_vpo.h"
#include "hud_fpo.h"

#define CB_SIZE        0x100000      // 1 MB command buffer
#define HOST_SIZE      (32 * 1024 * 1024)
#define GCM_LABEL_INDEX 255
#define FRAME_BUFFERS  2

static gcmContextData* context = NULL;
static videoResolution res;
static u32 displayW, displayH;
static float displayAspect = 16.0f / 9.0f;
static u32 colorPitch, depthPitch;
static u32* colorBuffer[FRAME_BUFFERS];
static u32 colorOffset[FRAME_BUFFERS];
static u32* depthBuffer;
static u32 depthOffset;
static u32 currentFb = 0;
static bool firstFlip = true;
static u32 labelValue = 1;

// Shaders
static rsxVertexProgram* worldVp = (rsxVertexProgram*)world_vpo;
static rsxFragmentProgram* worldFp = (rsxFragmentProgram*)world_fpo;
static rsxVertexProgram* hudVp = (rsxVertexProgram*)hud_vpo;
static rsxFragmentProgram* hudFp = (rsxFragmentProgram*)hud_fpo;
static void* worldVpUcode;
static void* hudVpUcode;
static u32 worldFpOffset, hudFpOffset;
static rsxProgramConst *cMvp, *cModel, *cTint, *cFlash, *cDent, *cDentBox;
static rsxProgramConst *cSunDir, *cSunColor, *cSkyColor, *cHorizon, *cGround, *cFogColor, *cFogParams, *cEye, *cWeather;
static rsxProgramConst* cHudMvp;
static rsxProgramAttrib* fontTexUnit;

// Font texture
static u32* fontTexture;
static u32 fontTextureOffset;

// Meshes in RSX memory
struct GpuMesh { u32 vertexOffset; u32 indexOffset; u32 indexCount; void* vptr; void* iptr; };
static GpuMesh gpuMeshes[MeshLibrary::MESH_COUNT];
// Retired streamed meshes: the GPU may still read them for a frame or two, so free later.
struct Retired { void* vptr; void* iptr; u32 frame; };
static Retired retired[512];
static int retiredCount = 0;
static u32 frameNumber = 0;
int boundMeshId();
void resetBoundMesh();

// HUD vertices (double buffered so the CPU never writes what the GPU is reading)
static HudVertex* hudVerts[2];
static u32 hudVertOffset[2];
static u16* hudIndices;
static u32 hudIndexOffset;
static int hudBuffer = 0;

// -------------------------------------------------------------------- setup helpers
static void waitFinish() {
    rsxSetWriteBackendLabel(context, GCM_LABEL_INDEX, labelValue);
    rsxFlushBuffer(context);
    while (*(vu32*)gcmGetLabelAddress(GCM_LABEL_INDEX) != labelValue) usleep(30);
    ++labelValue;
}

static void waitIdle() {
    rsxSetWriteBackendLabel(context, GCM_LABEL_INDEX, labelValue);
    rsxSetWaitLabel(context, GCM_LABEL_INDEX, labelValue);
    ++labelValue;
    waitFinish();
}

static bool configureVideo() {
    // 720p is the sweet spot for the RSX; fall back to SD modes.
    static const u32 ids[] = {VIDEO_RESOLUTION_720, VIDEO_RESOLUTION_480, VIDEO_RESOLUTION_576};
    s32 rval = -1;
    u32 resId = 0;
    for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]); ++i) {
        if (videoGetResolutionAvailability(VIDEO_PRIMARY, ids[i], VIDEO_ASPECT_AUTO, 0) != 1) continue;
        resId = ids[i];
        rval = videoGetResolution(resId, &res);
        if (!rval) break;
    }
    if (rval) { printf("No usable video mode\n"); return false; }

    videoConfiguration config;
    memset(&config, 0, sizeof(config));
    config.resolution = (u8)resId;
    config.format = VIDEO_BUFFER_FORMAT_XRGB;
    config.aspect = VIDEO_ASPECT_AUTO;
    config.pitch = (u32)res.width * 4;
    if (videoConfigure(VIDEO_PRIMARY, &config, NULL, 0)) { printf("videoConfigure failed\n"); return false; }

    videoState state;
    videoGetState(VIDEO_PRIMARY, 0, &state);
    displayAspect = state.displayMode.aspect == VIDEO_ASPECT_4_3 ? 4.0f / 3.0f : 16.0f / 9.0f;
    displayW = res.width;
    displayH = res.height;
    return true;
}

static void setRenderTarget(u32 index) {
    gcmSurface sf;
    memset(&sf, 0, sizeof(sf));
    sf.colorFormat = GCM_SURFACE_X8R8G8B8;
    sf.colorTarget = GCM_SURFACE_TARGET_0;
    sf.colorLocation[0] = GCM_LOCATION_RSX;
    sf.colorOffset[0] = colorOffset[index];
    sf.colorPitch[0] = colorPitch;
    for (int i = 1; i < 4; ++i) { sf.colorLocation[i] = GCM_LOCATION_RSX; sf.colorOffset[i] = 0; sf.colorPitch[i] = 64; }
    sf.depthFormat = GCM_SURFACE_ZETA_Z24S8;
    sf.depthLocation = GCM_LOCATION_RSX;
    sf.depthOffset = depthOffset;
    sf.depthPitch = depthPitch;
    sf.type = GCM_SURFACE_TYPE_LINEAR;
    sf.antiAlias = GCM_SURFACE_CENTER_1;
    sf.width = displayW;
    sf.height = displayH;
    sf.x = 0;
    sf.y = 0;
    rsxSetSurface(context, &sf);
}

static void* rsxCopy(const void* src, u32 bytes, u32* offset) {
    void* dst = rsxMemalign(128, bytes);
    if (!dst) return NULL;
    memcpy(dst, src, bytes);
    rsxAddressToOffset(dst, offset);
    return dst;
}

static u32 loadFragmentProgram(rsxFragmentProgram* fp) {
    void* ucode;
    u32 size;
    u32 offset = 0;
    rsxFragmentProgramGetUCode(fp, &ucode, &size);
    rsxCopy(ucode, size, &offset);
    return offset;
}

// -------------------------------------------------------------------- public
bool Renderer::init() {
    void* host = memalign(1024 * 1024, HOST_SIZE);
    if (!host) return false;
    rsxInit(&context, CB_SIZE, HOST_SIZE, host);
    if (!configureVideo()) return false;
    waitIdle();
    gcmSetFlipMode(GCM_FLIP_VSYNC);

    colorPitch = displayW * 4;
    depthPitch = displayW * 4;
    for (int i = 0; i < FRAME_BUFFERS; ++i) {
        colorBuffer[i] = (u32*)rsxMemalign(64, displayH * colorPitch);
        rsxAddressToOffset(colorBuffer[i], &colorOffset[i]);
        gcmSetDisplayBuffer(i, colorOffset[i], colorPitch, displayW, displayH);
    }
    depthBuffer = (u32*)rsxMemalign(64, displayH * depthPitch);
    rsxAddressToOffset(depthBuffer, &depthOffset);

    // Shaders
    u32 size;
    rsxVertexProgramGetUCode(worldVp, &worldVpUcode, &size);
    rsxVertexProgramGetUCode(hudVp, &hudVpUcode, &size);
    worldFpOffset = loadFragmentProgram(worldFp);
    hudFpOffset = loadFragmentProgram(hudFp);
    cMvp = rsxVertexProgramGetConst(worldVp, "mvp");
    cModel = rsxVertexProgramGetConst(worldVp, "model");
    cTint = rsxVertexProgramGetConst(worldVp, "tint");
    cFlash = rsxVertexProgramGetConst(worldVp, "flash");
    cDent = rsxVertexProgramGetConst(worldVp, "dent");
    cDentBox = rsxVertexProgramGetConst(worldVp, "dentBox");
    cSunDir = rsxFragmentProgramGetConst(worldFp, "sunDir");
    cSunColor = rsxFragmentProgramGetConst(worldFp, "sunColor");
    cSkyColor = rsxFragmentProgramGetConst(worldFp, "skyColor");
    cHorizon = rsxFragmentProgramGetConst(worldFp, "horizonColor");
    cGround = rsxFragmentProgramGetConst(worldFp, "groundColor");
    cFogColor = rsxFragmentProgramGetConst(worldFp, "fogColor");
    cFogParams = rsxFragmentProgramGetConst(worldFp, "fogParams");
    cEye = rsxFragmentProgramGetConst(worldFp, "eyePos");
    cWeather = rsxFragmentProgramGetConst(worldFp, "weather");
    cHudMvp = rsxVertexProgramGetConst(hudVp, "mvp");
    fontTexUnit = rsxFragmentProgramGetAttrib(hudFp, "fontTex");

    // Font texture: white with the font's alpha (A8R8G8B8 = bytes A, R, G, B)
    fontTexture = (u32*)rsxMemalign(128, font::ATLAS * font::ATLAS * 4);
    rsxAddressToOffset(fontTexture, &fontTextureOffset);
    u8* t = (u8*)fontTexture;
    for (int i = 0; i < font::ATLAS * font::ATLAS; ++i) {
        t[i * 4 + 0] = font::alpha[i];
        t[i * 4 + 1] = 255; t[i * 4 + 2] = 255; t[i * 4 + 3] = 255;
    }

    // HUD buffers: quads share one index buffer (0,1,2, 0,2,3 per quad)
    for (int b = 0; b < 2; ++b) {
        hudVerts[b] = (HudVertex*)rsxMemalign(128, sizeof(HudVertex) * Scene::MAX_HUD_QUADS * 4);
        rsxAddressToOffset(hudVerts[b], &hudVertOffset[b]);
    }
    hudIndices = (u16*)rsxMemalign(128, sizeof(u16) * Scene::MAX_HUD_QUADS * 6);
    for (int q = 0; q < Scene::MAX_HUD_QUADS; ++q) {
        u16 v = (u16)(q * 4);
        u16* I = hudIndices + q * 6;
        I[0] = v; I[1] = v + 1; I[2] = v + 2; I[3] = v; I[4] = v + 2; I[5] = v + 3;
    }
    rsxAddressToOffset(hudIndices, &hudIndexOffset);

    setRenderTarget(currentFb);
    return true;
}

bool Renderer::uploadMesh(const MeshLibrary& lib, int i) {
    const MeshData& m = lib.get(i);
    GpuMesh& g = gpuMeshes[i];
    g.indexCount = 0;
    g.vptr = g.iptr = NULL;
    if (m.vertexCount == 0 || m.indexCount == 0 || !m.vertices) return true;
    g.vptr = rsxCopy(m.vertices, sizeof(Vertex) * m.vertexCount, &g.vertexOffset);
    if (!g.vptr) { printf("out of RSX memory\n"); return false; }
    g.iptr = rsxCopy(m.indices, sizeof(uint16_t) * m.indexCount, &g.indexOffset);
    if (!g.iptr) { rsxFree(g.vptr); g.vptr = NULL; printf("out of RSX memory\n"); return false; }
    g.indexCount = m.indexCount;
    if (boundMeshId() == i) resetBoundMesh();
    return true;
}

void Renderer::retireMesh(int i) {
    GpuMesh& g = gpuMeshes[i];
    if (g.vptr || g.iptr) {
        if (retiredCount < 512) {
            retired[retiredCount].vptr = g.vptr;
            retired[retiredCount].iptr = g.iptr;
            retired[retiredCount].frame = frameNumber;
            retiredCount++;
        }   // (a full list leaks rather than risk freeing memory the GPU is reading)
    }
    g.vptr = g.iptr = NULL;
    g.indexCount = 0;
    if (boundMeshId() == i) resetBoundMesh();
}

void Renderer::upload(const MeshLibrary& lib) {
    for (int i = 0; i < MeshLibrary::MESH_COUNT; ++i) uploadMesh(lib, i);
}

float Renderer::aspect() const { return displayAspect; }
int Renderer::width() const { return (int)displayW; }
int Renderer::height() const { return (int)displayH; }

static void setViewportAndState() {
    float scale[4], offset[4];
    u16 w = (u16)displayW, h = (u16)displayH;
    scale[0] = w * 0.5f; scale[1] = h * -0.5f; scale[2] = 0.5f; scale[3] = 0.0f;
    offset[0] = w * 0.5f; offset[1] = h * 0.5f; offset[2] = 0.5f; offset[3] = 0.0f;
    rsxSetViewport(context, 0, 0, w, h, 0.0f, 1.0f, scale, offset);
    rsxSetScissor(context, 0, 0, w, h);
    for (int i = 0; i < 8; ++i) rsxSetViewportClip(context, i, w, h);
    rsxSetColorMask(context, GCM_COLOR_MASK_B | GCM_COLOR_MASK_G | GCM_COLOR_MASK_R | GCM_COLOR_MASK_A);
    rsxSetColorMaskMrt(context, 0);
    rsxSetShadeModel(context, GCM_SHADE_MODEL_SMOOTH);
    rsxSetZMinMaxControl(context, GCM_FALSE, GCM_TRUE, GCM_FALSE);
    rsxSetUserClipPlaneControl(context, GCM_USER_CLIP_PLANE_DISABLE, GCM_USER_CLIP_PLANE_DISABLE, GCM_USER_CLIP_PLANE_DISABLE,
                               GCM_USER_CLIP_PLANE_DISABLE, GCM_USER_CLIP_PLANE_DISABLE, GCM_USER_CLIP_PLANE_DISABLE);
    rsxSetBlendFunc(context, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA);
    rsxSetBlendEquation(context, GCM_FUNC_ADD, GCM_FUNC_ADD);
}

static void setWorldPrograms(const Scene& s) {
    rsxLoadVertexProgram(context, worldVp, worldVpUcode);
    const Lighting& L = s.light;
    float sunDir[3] = {L.sunDir.x, L.sunDir.y, L.sunDir.z};
    float sunColor[3] = {L.sunColor.x, L.sunColor.y, L.sunColor.z};
    float sky[3] = {L.skyColor.x, L.skyColor.y, L.skyColor.z};
    float hor[3] = {L.horizonColor.x, L.horizonColor.y, L.horizonColor.z};
    float gnd[3] = {L.groundColor.x, L.groundColor.y, L.groundColor.z};
    float fog[3] = {L.fogColor.x, L.fogColor.y, L.fogColor.z};
    float fogP[4] = {L.fogStart, 1.0f / L.fogRange, L.fogMax, L.night};
    float eye[3] = {s.eye.x, s.eye.y, s.eye.z};
    float wet[4] = {L.wetness, L.puddles, L.rain, 0.0f};
    rsxSetFragmentProgramParameter(context, worldFp, cSunDir, sunDir, worldFpOffset, GCM_LOCATION_RSX);
    rsxSetFragmentProgramParameter(context, worldFp, cSunColor, sunColor, worldFpOffset, GCM_LOCATION_RSX);
    rsxSetFragmentProgramParameter(context, worldFp, cSkyColor, sky, worldFpOffset, GCM_LOCATION_RSX);
    rsxSetFragmentProgramParameter(context, worldFp, cHorizon, hor, worldFpOffset, GCM_LOCATION_RSX);
    rsxSetFragmentProgramParameter(context, worldFp, cGround, gnd, worldFpOffset, GCM_LOCATION_RSX);
    rsxSetFragmentProgramParameter(context, worldFp, cFogColor, fog, worldFpOffset, GCM_LOCATION_RSX);
    rsxSetFragmentProgramParameter(context, worldFp, cFogParams, fogP, worldFpOffset, GCM_LOCATION_RSX);
    rsxSetFragmentProgramParameter(context, worldFp, cEye, eye, worldFpOffset, GCM_LOCATION_RSX);
    if (cWeather) rsxSetFragmentProgramParameter(context, worldFp, cWeather, wet, worldFpOffset, GCM_LOCATION_RSX);
    rsxLoadFragmentProgramLocation(context, worldFp, worldFpOffset, GCM_LOCATION_RSX);
}

static int boundMesh = -1;
int boundMeshId() { return boundMesh; }
void resetBoundMesh() { boundMesh = -1; }

static void drawItem(const DrawItem& it, const Mat4& viewProj) {
    const GpuMesh& g = gpuMeshes[it.mesh];
    if (g.indexCount == 0) return;
    if (boundMesh != it.mesh) {
        u32 o = g.vertexOffset;
        rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_POS, 0, o + 0, sizeof(Vertex), 3, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
        rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_NORMAL, 0, o + 12, sizeof(Vertex), 3, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
        rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_TEX0, 0, o + 24, sizeof(Vertex), 2, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
        rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_COLOR0, 0, o + 32, sizeof(Vertex), 4, GCM_VERTEX_DATA_TYPE_U8, GCM_LOCATION_RSX);
        boundMesh = it.mesh;
    }
    Mat4 mvp = viewProj * it.model;
    rsxSetVertexProgramParameter(context, worldVp, cMvp, mvp.m);
    rsxSetVertexProgramParameter(context, worldVp, cModel, it.model.m);
    rsxSetVertexProgramParameter(context, worldVp, cTint, it.tint);
    rsxSetVertexProgramParameter(context, worldVp, cFlash, it.flash);
    rsxSetVertexProgramParameter(context, worldVp, cDent, it.dent);
    rsxSetVertexProgramParameter(context, worldVp, cDentBox, it.dentBox);
    rsxDrawIndexArray(context, GCM_TYPE_TRIANGLES, g.indexOffset, g.indexCount, GCM_INDEX_TYPE_16B, GCM_LOCATION_RSX);
}

static void drawPass(const Scene& s, int pass, const Mat4& viewProj) {
    for (int i = 0; i < s.itemCount; ++i)
        if (s.items[i].pass == pass) drawItem(s.items[i], viewProj);
}

static void setFontTexture() {
    gcmTexture tex;
    memset(&tex, 0, sizeof(tex));
    tex.format = GCM_TEXTURE_FORMAT_A8R8G8B8 | GCM_TEXTURE_FORMAT_LIN;
    tex.mipmap = 1;
    tex.dimension = GCM_TEXTURE_DIMS_2D;
    tex.cubemap = GCM_FALSE;
    tex.remap = ((GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_B_SHIFT) |
                 (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_G_SHIFT) |
                 (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_R_SHIFT) |
                 (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_A_SHIFT) |
                 (GCM_TEXTURE_REMAP_COLOR_B << GCM_TEXTURE_REMAP_COLOR_B_SHIFT) |
                 (GCM_TEXTURE_REMAP_COLOR_G << GCM_TEXTURE_REMAP_COLOR_G_SHIFT) |
                 (GCM_TEXTURE_REMAP_COLOR_R << GCM_TEXTURE_REMAP_COLOR_R_SHIFT) |
                 (GCM_TEXTURE_REMAP_COLOR_A << GCM_TEXTURE_REMAP_COLOR_A_SHIFT));
    tex.width = font::ATLAS;
    tex.height = font::ATLAS;
    tex.depth = 1;
    tex.location = GCM_LOCATION_RSX;
    tex.pitch = font::ATLAS * 4;
    tex.offset = fontTextureOffset;
    u8 unit = (u8)fontTexUnit->index;
    rsxInvalidateTextureCache(context, GCM_INVALIDATE_TEXTURE);
    rsxLoadTexture(context, unit, &tex);
    rsxTextureControl(context, unit, GCM_TRUE, 0 << 8, 12 << 8, GCM_TEXTURE_MAX_ANISO_1);
    rsxTextureFilter(context, unit, 0, GCM_TEXTURE_LINEAR, GCM_TEXTURE_LINEAR, GCM_TEXTURE_CONVOLUTION_QUINCUNX);
    rsxTextureWrapMode(context, unit, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE, 0,
                       GCM_TEXTURE_ZFUNC_LESS, 0);
}

static void drawCanvases(const Scene& s) {
    if (s.hudQuadCount == 0) return;
    HudVertex* verts = hudVerts[hudBuffer];
    memcpy(verts, s.hud, sizeof(HudVertex) * s.hudQuadCount * 4);
    u32 o = hudVertOffset[hudBuffer];
    hudBuffer ^= 1;

    rsxLoadVertexProgram(context, hudVp, hudVpUcode);
    rsxLoadFragmentProgramLocation(context, hudFp, hudFpOffset, GCM_LOCATION_RSX);
    setFontTexture();
    rsxInvalidateVertexCache(context);
    rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_POS, 0, o + 0, sizeof(HudVertex), 2, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
    rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_TEX0, 0, o + 8, sizeof(HudVertex), 2, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
    rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_COLOR0, 0, o + 16, sizeof(HudVertex), 4, GCM_VERTEX_DATA_TYPE_U8, GCM_LOCATION_RSX);
    boundMesh = -1;
    rsxSetCullFaceEnable(context, GCM_FALSE);
    rsxSetBlendEnable(context, GCM_TRUE);
    rsxSetDepthWriteEnable(context, GCM_FALSE);
    for (int c = 0; c < s.canvasCount; ++c) {
        const Canvas& cv = s.canvases[c];
        if (cv.quadCount == 0) continue;
        rsxSetDepthTestEnable(context, cv.depthTest ? GCM_TRUE : GCM_FALSE);
        rsxSetDepthFunc(context, GCM_LEQUAL);
        rsxSetVertexProgramParameter(context, hudVp, cHudMvp, cv.mvp.m);
        rsxDrawIndexArray(context, GCM_TYPE_TRIANGLES, hudIndexOffset + cv.quadStart * 6 * sizeof(u16), cv.quadCount * 6,
                          GCM_INDEX_TYPE_16B, GCM_LOCATION_RSX);
    }
}

void Renderer::draw(const Scene& s, bool cullFlip) {
    setViewportAndState();
    // Clear to the fog color so the horizon blends in.
    const Vec3& f = s.light.fogColor;
    u32 clear = ((u32)(clampf(f.x, 0, 1) * 255) << 16) | ((u32)(clampf(f.y, 0, 1) * 255) << 8) | (u32)(clampf(f.z, 0, 1) * 255);
    rsxSetClearColor(context, clear);
    rsxSetClearDepthStencil(context, 0xffffff00);
    rsxClearSurface(context, GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A | GCM_CLEAR_S | GCM_CLEAR_Z);

    boundMesh = -1;
    setWorldPrograms(s);
    rsxSetFrontFace(context, cullFlip ? GCM_FRONTFACE_CW : GCM_FRONTFACE_CCW);
    rsxSetCullFace(context, GCM_CULL_BACK);
    rsxSetCullFaceEnable(context, GCM_TRUE);
    rsxSetBlendEnable(context, GCM_FALSE);

    // Sky: no depth at all
    rsxSetDepthTestEnable(context, GCM_FALSE);
    rsxSetDepthWriteEnable(context, GCM_FALSE);
    drawPass(s, PASS_SKY, s.viewProj);
    // Opaque world
    rsxSetDepthTestEnable(context, GCM_TRUE);
    rsxSetDepthFunc(context, GCM_LESS);
    rsxSetDepthWriteEnable(context, GCM_TRUE);
    drawPass(s, PASS_OPAQUE, s.viewProj);
    // Shadows and smoke
    rsxSetBlendEnable(context, GCM_TRUE);
    rsxSetDepthWriteEnable(context, GCM_FALSE);
    rsxSetDepthFunc(context, GCM_LEQUAL);
    drawPass(s, PASS_BLEND, s.viewProj);
    rsxSetBlendEnable(context, GCM_FALSE);
    // Car cabin: fresh depth so the close-up interior never fights with the world
    if (s.interiorVisible) {
        rsxClearSurface(context, GCM_CLEAR_Z | GCM_CLEAR_S);
        rsxSetDepthWriteEnable(context, GCM_TRUE);
        rsxSetDepthFunc(context, GCM_LESS);
        drawPass(s, PASS_INTERIOR, s.viewProjInterior);
        // Rain on the windshield: see-through, depth tested against the cabin
        rsxSetBlendEnable(context, GCM_TRUE);
        rsxSetDepthWriteEnable(context, GCM_FALSE);
        rsxSetDepthFunc(context, GCM_LEQUAL);
        drawPass(s, PASS_INTERIOR_BLEND, s.viewProjInterior);
        rsxSetBlendEnable(context, GCM_FALSE);
    }
    // Screens in the cabin and the flat overlay
    drawCanvases(s);
}

void Renderer::flip() {
    if (!firstFlip) {
        while (gcmGetFlipStatus() != 0) usleep(200);
    }
    gcmResetFlipStatus();
    gcmSetFlip(context, currentFb);
    rsxFlushBuffer(context);
    gcmSetWaitFlip(context);
    currentFb ^= 1;
    setRenderTarget(currentFb);
    firstFlip = false;
    // Free streamed meshes the GPU finished with (each flip waits for the one before it).
    frameNumber++;
    int keep = 0;
    for (int i = 0; i < retiredCount; ++i) {
        if (frameNumber - retired[i].frame >= 3) {
            if (retired[i].vptr) rsxFree(retired[i].vptr);
            if (retired[i].iptr) rsxFree(retired[i].iptr);
        } else retired[keep++] = retired[i];
    }
    retiredCount = keep;
}

void Renderer::shutdown() {
    gcmSetWaitFlip(context);
    rsxFinish(context, 1);
}
