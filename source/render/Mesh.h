// Procedural 3D models: cars, people, buildings, roads and props are all generated
// in code (no model files needed). The same vertex format is used everywhere.
#pragma once
#include "../core/Math.h"
#include "../game/World.h"

// Material codes are stored in the vertex alpha; the pixel shader reads them.
enum Material {
    MAT_SHADOW     = 10,   // soft blob shadow (blended)
    MAT_SKY        = 20,   // unlit sky gradient
    MAT_ASPHALT    = 40,   // road surface (tire wear and patches in the shader)
    MAT_SIDEWALK   = 48,   // concrete slabs (joint lines in the shader)
    MAT_LIGHT_BLUE = 60,   // police lightbar, blue side
    MAT_LIGHT_RED  = 80,   // police lightbar, red side
    MAT_TAILLIGHT  = 110,
    MAT_HEADLIGHT  = 120,
    MAT_GLOW       = 130,  // always-on emissive (signs, markers)
    MAT_SIGNAL_AVE = 136,  // avenue signal lenses: +0 red, +2 yellow, +4 green (lit by the live phase)
    MAT_SIGNAL_ST  = 142,  // cross-street signal lenses: +0 red, +2 yellow, +4 green
    MAT_WALK_AVE   = 148,  // pedestrian signal for crossing the avenue
    MAT_WALK_ST    = 150,  // pedestrian signal for crossing the street
    MAT_BRICK      = 158,  // brick wall with mortar lines and punched windows
    MAT_WINDOWS    = 160,  // stone/concrete wall with punched windows
    MAT_STOREFRONT = 165,  // ground floor shop windows
    MAT_CURTAIN    = 170,  // glass office tower
    MAT_GLASS      = 200,  // car glass
    MAT_WATER      = 210,
    MAT_CHROME     = 220,  // bright reflective metal (trim, rims, bezels)
    MAT_SKIN       = 230,  // multiplied by the per-object 'flash' color (people's skin)
    MAT_PAINT      = 240,  // multiplied by the per-object tint color (car paint, clothes)
    MAT_PLAIN      = 255
};

struct Vertex {
    float x, y, z;
    float nx, ny, nz;
    float u, v;
    uint8_t r, g, b, a;
};

struct MeshData {
    Vertex* vertices;
    uint16_t* indices;
    int vertexCount, indexCount;
    int vertexCap, indexCap;
    Vec3 center;
    float radius;
};

// Collects triangles into a MeshData. Each "add" function writes flat-shaded geometry.
class MeshBuilder {
public:
    explicit MeshBuilder(MeshData* target);
    void color(uint8_t r, uint8_t g, uint8_t b, uint8_t mat = MAT_PLAIN) { cr = r; cg = g; cb = b; ca = mat; }
    void colorf(float r, float g, float b, uint8_t mat = MAT_PLAIN);

    // A quad from 4 corners in counter-clockwise order (seen from the front).
    void quad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
              float u0 = 0, float v0 = 0, float u1 = 1, float v1 = 1);
    void tri(const Vec3& a, const Vec3& b, const Vec3& c);
    // Axis-aligned box. 'uvMeters' makes UVs equal to world meters (for window patterns).
    void box(const Vec3& mn, const Vec3& mx, bool top = true, bool bottom = false, bool uvMeters = false);
    // Box with each side face colored differently is not needed; use box() per part.
    void cylinder(const Vec3& base, float radius, float height, int sides, bool caps = true);
    // Cylinder lying along the X axis (wheels).
    void cylinderX(const Vec3& center, float radius, float width, int sides);
    void cone(const Vec3& base, float radius, float height, int sides);
    void sphere(const Vec3& c, float radius, int slices, int stacks, float squashY = 1.0f);
    // A square beam from a to b (pillars, bars, steering wheel rim).
    void beam(const Vec3& a, const Vec3& b, float thickness);
    // Smooth tube through rings. axis: 0 = X, 1 = Y, 2 = Z (the rings lie across that axis).
    // Each ring has a center and two radii; 'square' > 0 makes the cross-section boxier (0..0.8).
    void tube(int axis, const Vec3* centers, const float* r1, const float* r2, int count, int sides,
              bool capStart, bool capEnd, float square = 0.0f);
    // Rounded box (a 'tube' along the longest axis with a squarish section).
    void roundedBox(const Vec3& mn, const Vec3& mx, float square = 0.55f, int sides = 8);
    // Revolve a profile of (radius, x) points around the X axis (tires, rims).
    void latheX(const float* radius, const float* x, int count, int sides);
    // Average normals of shared corners between vertex 'start' and the end (smooth shading).
    // Edges sharper than 'maxAngleDeg' or between different materials stay crisp.
    void smoothFrom(int start, float maxAngleDeg = 50.0f);
    int mark() const { return m->vertexCount; }
    bool full() const;
    void finish();  // computes bounds

    MeshData* m;
private:
    uint8_t cr, cg, cb, ca;
    int addVertex(const Vec3& p, const Vec3& n, float u, float v);
};

enum MeshId {
    MESH_CAR_POLICE = 0, MESH_CAR_SEDAN, MESH_CAR_TAXI, MESH_CAR_SUV, MESH_CAR_VAN,
    MESH_WHEEL,         // alloy wheel (civilian)
    MESH_WHEEL_STEEL,   // black steel wheel with chrome cap (police, taxi)
    MESH_PED_HEAD, MESH_PED_TORSO, MESH_PED_UPPERARM, MESH_PED_FOREARM, MESH_PED_THIGH, MESH_PED_SHIN,
    MESH_PED_HAT, MESH_PED_HAIR,
    MESH_PED_TORSO_COP, // uniform shirt with badge, duty belt, shoulder radio
    MESH_PED_HAIR_LONG, MESH_PED_CAP,
    MESH_INTERIOR,      // police car cabin seen from the driver's seat
    MESH_STEERING,      // steering wheel with the officer's hands
    MESH_SHADOW_BLOB,
    MESH_SKY,
    MESH_BEAM,          // waypoint light beam
    MESH_ARROW,         // marker arrow over a suspect
    MESH_SMOKE,         // puff for wrecked cars
    MESH_FIXED_COUNT
};

// All meshes the game draws. The city is split into chunks (one per grid cell)
// so the renderer can skip chunks that are off-screen.
class MeshLibrary {
public:
    static const int CHUNKS_X = World::AVENUES;
    static const int CHUNKS_Z = World::STREETS;
    static const int CHUNK_COUNT = CHUNKS_X * CHUNKS_Z;
    static const int MESH_CHUNK0 = MESH_FIXED_COUNT;
    static const int MESH_OUTSKIRTS = MESH_CHUNK0 + CHUNK_COUNT;
    static const int MESH_COUNT = MESH_OUTSKIRTS + 1;

    MeshLibrary();
    ~MeshLibrary();
    // Builds every mesh on the CPU (call once at startup).
    void build(const World& world);
    const MeshData& get(int id) const { return meshes[id]; }
    MeshData& edit(int id) { return meshes[id]; }
    int chunkMesh(int cx, int cz) const { return MESH_CHUNK0 + cz * CHUNKS_X + cx; }
    int totalVertices() const;
    int totalTriangles() const;
    int memoryBytes() const;
    // Frees the CPU copies after they have been uploaded to the GPU (keeps bounds for culling).
    void releaseGeometry();

private:
    MeshData meshes[MESH_COUNT];
    void alloc(int id, int maxVerts, int maxIndices);
    static void weld(MeshData& m);
};

// Car proportions shared with the renderer (wheel placement).
struct CarShape {
    float wheelRadius, wheelWidth, wheelX, wheelFrontZ, wheelRearZ;
};
const CarShape& carShape(int model);

// Layout of the police car cabin (car-local meters: x right, y up, z toward the back).
// The in-car screens are real objects in the cabin; the HUD code draws onto them.
namespace cabin {
    static const Vec3 EYE(-0.38f, 1.13f, 0.12f);   // driver's eye (keep in sync with Game.cpp)
    static const Vec3 WHEEL_CENTER(-0.38f, 0.86f, -0.40f);
    static const float WHEEL_TILT = -0.35f;
    static const float WHEEL_RADIUS = 0.19f;
    enum { LAPTOP = 0, CLUSTER, RADAR, GPS, CONSOLE, SCREEN_COUNT };
    struct Screen { Vec3 center; float w, h; int canvasW, canvasH; };
    const Screen& screen(int i);
    // Top-left corner and unit axes of a screen turned to face the driver.
    void screenBasis(int i, Vec3* origin, Vec3* right, Vec3* down, Vec3* normal);
}
