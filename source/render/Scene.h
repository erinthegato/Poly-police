// Turns the game state into lists of things to draw: 3D objects, the car interior,
// the in-car screens (CAD laptop, gauges, radar, GPS, light controller) and a
// minimal 2D overlay. Platform independent: the PS3 renderer just walks these lists.
#pragma once
#include "../core/Math.h"
#include "Mesh.h"

class Game;
struct Ped;

enum DrawPass {
    PASS_SKY = 0,     // drawn first, no depth writes
    PASS_OPAQUE,      // the world
    PASS_BLEND,       // shadows, smoke (alpha blended, no depth writes)
    PASS_INTERIOR,    // car cabin: depth is cleared first, uses its own near plane
    PASS_INTERIOR_BLEND   // see-through things in the cabin (rain on the windshield), after the cabin
};

struct DrawItem {
    int mesh;
    int pass;
    Mat4 model;
    float tint[4];    // paint / clothing color, alpha for blended items
    float flash[4];   // x red bar, y blue bar, z headlights/lamps, w brake lights (people: skin color)
    float dent[4];    // cars: crumple of the front, rear, left, right (0..1)
    float dentBox[4]; // cars: half length, half width, roof crush, height (large for everything else)
};

// The same bend the world vertex shader applies (used by the CPU preview renderer)
inline Vec3 dentVertex(const DrawItem& it, const Vec3& p) {
    float fz = clampf((-p.z / it.dentBox[0] - 0.45f) * 1.8f, 0.0f, 1.0f), rz = clampf((p.z / it.dentBox[0] - 0.45f) * 1.8f, 0.0f, 1.0f);
    float lx = clampf((-p.x / it.dentBox[1] - 0.35f) * 1.55f, 0.0f, 1.0f), rx = clampf((p.x / it.dentBox[1] - 0.35f) * 1.55f, 0.0f, 1.0f);
    float crumple = it.dent[0] * fz + it.dent[1] * rz + it.dent[2] * lx + it.dent[3] * rx;
    float cz = clampf(1.0f - p.z * p.z / (it.dentBox[0] * it.dentBox[0]), 0.0f, 1.0f);
    float sidePush = 0.22f + 0.2f * cz;
    float hoodK = clampf((p.y - 0.55f) * 2.9f, 0.0f, 1.0f);
    float roofK = clampf((p.y - it.dentBox[3] * 0.62f) / maxf(it.dentBox[3] * 0.38f, 0.01f), 0.0f, 1.0f) * cz;
    return p + Vec3(it.dent[2] * lx * lx * sidePush - it.dent[3] * rx * rx * sidePush,
                    -crumple * 0.04f - (it.dent[0] * fz * fz * 0.14f + it.dent[1] * rz * rz * 0.1f) * hoodK - it.dentBox[2] * roofK * 0.42f,
                    it.dent[0] * fz * fz * 0.38f - it.dent[1] * rz * rz * 0.32f);
}

// The same crease darkening as the shader (softrender)
inline float dentShade(const DrawItem& it, const Vec3& p) {
    float fz = clampf((-p.z / it.dentBox[0] - 0.45f) * 1.8f, 0.0f, 1.0f), rz = clampf((p.z / it.dentBox[0] - 0.45f) * 1.8f, 0.0f, 1.0f);
    float lx = clampf((-p.x / it.dentBox[1] - 0.35f) * 1.55f, 0.0f, 1.0f), rx = clampf((p.x / it.dentBox[1] - 0.35f) * 1.55f, 0.0f, 1.0f);
    float crumple = clampf(it.dent[0] * fz + it.dent[1] * rz + it.dent[2] * lx + it.dent[3] * rx, 0.0f, 1.0f);
    return 1.0f - crumple * 0.22f;
}

struct HudVertex { float x, y, u, v; uint8_t r, g, b, a; };

// A group of 2D quads drawn with one transform: either the flat overlay, or one
// of the physical screens inside the car (projected into 3D, depth tested).
struct Canvas {
    Mat4 mvp;         // canvas pixels -> clip space
    int quadStart, quadCount;
    bool depthTest;
    bool interior;    // uses the interior depth range
};

struct Lighting {
    Vec3 sunDir;      // direction TOWARD the sun
    Vec3 sunColor, skyColor, horizonColor, groundColor, fogColor;
    float fogStart, fogRange, fogMax;
    float night;      // 0 = day, 1 = full night
    float wetness;    // 0 dry .. 1 soaked roads (rain)
    float puddles;    // 0 .. 1 how much standing water
    float rain;       // 0 .. 1 how hard it is raining (streaks)
};

class Scene {
public:
    static const int MAX_ITEMS = 1600;
    static const int MAX_HUD_QUADS = 4000;
    static const int MAX_CANVASES = 8;
    static constexpr float HUD_W = 1280.0f, HUD_H = 720.0f;
    static float fogScale;   // < 1 brings the haze closer (Vita edition)
    float barsAlpha = 0.0f, barsClock = 0.0f;   // the on-foot HP / vest bars fade when you're unhurt
    static bool instantFade; // previews: swap far / detailed blocks without the cross-fade
    static float touchHint;  // Vita: 0..1, outlines the screens you can tap (the first few times)
    float chunkFade[MeshLibrary::CHUNK_COUNT];   // 0 = far version .. 1 = detailed version
    float glassWet[8];       // rain on the windshield, per wiper sector (0 dry .. 1 covered)
    float lastClock;

    Scene();
    void build(const Game& game, const MeshLibrary& lib, float aspect);
    // A plain loading screen (title, what's loading, a progress bar): nothing 3D, just the overlay
    void buildLoading(const char* step, float progress);

    DrawItem items[MAX_ITEMS];
    int itemCount;
    HudVertex hud[MAX_HUD_QUADS * 4];
    int hudQuadCount;
    Canvas canvases[MAX_CANVASES];
    int canvasCount;
    Mat4 view, proj, viewProj;
    Mat4 projInterior, viewProjInterior;
    bool interiorVisible;
    Vec3 eye;
    Lighting light;
    int culledChunks, drawnChunks;
    // Which canvas shows each cabin screen this frame (-1 = not drawn), and the flat overlay
    int screenCanvas[cabin::SCREEN_COUNT];
    int overlayCanvas;
    // Touch layout helpers (same numbers the drawing code uses)
    int menuItemAt(const Game& g, float hudX, float hudY) const;      // -1 = none
    static int consoleButtonAt(float w, float h, float x, float y);   // 0..5 or -1
    // Canvas pixel under a screen point (sx, sy in 0..1, y down). False if the canvas faces away.
    bool canvasPoint(int canvas, float sx, float sy, float* u, float* v) const;

    // 2D drawing into the current canvas (pixels; y goes down).
    void rect(float x, float y, float w, float h, uint32_t rgba);
    void quad4(const float xs[4], const float ys[4], uint32_t rgba);
    float text(float x, float y, const char* s, float scale, uint32_t rgba);
    float textWidth(const char* s, float scale) const;
    void textShadow(float x, float y, const char* s, float scale, uint32_t rgba);
    int textWrapped(float x, float y, const char* s, float scale, float maxW, float lineH, uint32_t rgba, int maxLines);

private:
    DrawItem* add(int mesh, int pass, const Mat4& m);
    bool visible(const Vec3& center, float radius) const;
    void computeLighting(const Game& g);
    void addVehicles(const Game& g);
    void addPeds(const Game& g);
    void addDog(const Ped& p, float ground, float t);
    void addSupportUnits(const Game& g);   // Air 3 and its searchlight
    void addSuspectMarkers(const Game& g);   // the arrow over a case / callout suspect nearby
    void addInterior(const Game& g);
    void beginCanvas(const Mat4& mvp, bool depthTest, bool interior);
    void endCanvas();
    void setClip(float x, float y, float w, float h) { clipOn = true; clipX = x; clipY = y; clipW = w; clipH = h; }
    void clearClip() { clipOn = false; }

    // In-car screens
    void drawCad(const Game& g, float w, float h);
    float precinctDim(const Game& g) const { (void)g; return 1.0f - 0.42f * clampf((light.night - 0.2f) / 0.6f, 0.0f, 1.0f); }
    void drawCluster(const Game& g, float w, float h);
    void drawRadar(const Game& g, float w, float h);
    void drawGps(const Game& g, float w, float h);
    void drawConsole(const Game& g, float w, float h);
    // Flat overlay (kept to the minimum)
    void drawOverlay(const Game& g);
    void drawMenu(const Game& g);
    void hintOutline(const Game& g, float x, float y, float w, float h);

    float planes[6][4];
    Mat4 carBody;   // the player's car body transform (for the cabin)
    bool clipOn;
    float clipX, clipY, clipW, clipH;
};

inline uint32_t RGBA(int r, int g, int b, int a = 255) {
    return ((uint32_t)r << 24) | ((uint32_t)g << 16) | ((uint32_t)b << 8) | (uint32_t)a;
}
