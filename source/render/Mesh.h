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
    MAT_INDOOR     = 176,  // room surfaces, lit by the room's ceiling lights (not the sun)
    MAT_INDOOR_TILE = 178, // checkerboard tile floor (deli, diner)
    MAT_INDOOR_WOOD = 180, // wood plank floor / paneling
    MAT_GLASS      = 200,  // car glass
    MAT_WATER      = 210,
    MAT_CHROME     = 220,  // bright reflective metal (trim, rims, bezels)
    MAT_SKIN       = 230,  // multiplied by the per-object 'flash' color (people's skin)
    MAT_PAINT      = 240,  // multiplied by the per-object tint color (glossy car paint)
    MAT_CLOTH      = 244,  // multiplied by the tint color, matte (clothes)
    MAT_HAIR       = 248,  // multiplied by the tint color, soft sheen (hair)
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
    void flipFrom(int start);   // turn everything added since mark() 'start' to face the other way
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
    MESH_CAR_COMPACT, MESH_CAR_PICKUP, MESH_CAR_COUPE, MESH_CAR_POLICE_SUV, MESH_CAR_BOX_TRUCK, MESH_CAR_BUS,
    MESH_CAR_AMBULANCE, MESH_CAR_FIRETRUCK, MESH_CAR_TOW,
    MESH_WHEEL,         // alloy wheel (civilian)
    MESH_WHEEL_STEEL,   // black steel wheel with chrome cap (police, taxi)
    MESH_INTERIOR,      // police car cabin seen from the driver's seat
    MESH_STEERING,      // steering wheel with the officer's hands
    MESH_SHADOW_BLOB,
    MESH_SKY,
    MESH_BEAM,          // waypoint light beam
    MESH_ARROW,         // marker arrow over a suspect
    MESH_SMOKE,         // puff for wrecked cars
    MESH_FLAME,         // flame tongue for burning wrecks (blended, tinted)
    MESH_GLOW_BALL,     // soft unlit sphere: a pool of lamp light (blended, tinted)
    MESH_TOW_BED,       // the tow truck's flatbed: drawn separately so it can tilt into a ramp
    MESH_SIDEARM,       // the officer's hands and pistol, first person (camera space: -Z forward, +Y up)
    MESH_TASER,         // the same hands holding the yellow taser
    MESH_WIRE,          // a unit-length thin wire along -Z (taser probes), unlit
    MESH_SEATBELT,      // the partner's shoulder and lap belt (cabin space, drawn with a rider)
    MESH_WINDSHIELD_CRACK,  // spider-web crack on the inside of the windshield (blended)
    MESH_DOOR,          // shop door (glass in a metal frame), hinge at the origin, 1 m wide
    MESH_RAIN,          // rain streaks in a 24 x 12 x 24 m box (drawn around the camera)
    MESH_WIPER,         // wiper arm + blade, pivot at the origin, lying along +X
    MESH_DROPS0,        // raindrops on the windshield, one mesh per wiper sector (8)
    MESH_DROPS_LAST = MESH_DROPS0 + 7,
    MESH_DOG_BODY,      // police dog: torso + neck, faces -Z, feet on y = 0; legs hang from y = 0.42
    MESH_DOG_HEAD,      // pivot at the top of the neck
    MESH_DOG_LEG,       // pivot at the shoulder / hip, paw at y = -0.42
    MESH_DOG_TAIL,      // pivot at the tail base
    MESH_HELI,          // Air 3 fuselage, nose toward -Z, rotor mast top at y = 0
    MESH_HELI_FAR,      // Air 3 seen from far away: a few hundred triangles, lights kept big enough to read
    MESH_HELI_ROTOR,    // four main blades around the origin
    MESH_HELI_DISC,     // blurred rotor disc (blended)
    MESH_HELI_TAIL_ROTOR,
    MESH_SPOT_POOL,     // searchlight pool on the ground (unit disc, blended)
    MESH_SPOT_CONE,     // searchlight beam: apex at the origin, unit disc at y = -1 (blended)
    MESH_SUBWAY_CAR,    // one stainless subway car, 15.5 m, origin at rail top (floor 1.1 m up), along Z
    MESH_SUBWAY_DOOR,   // one sliding door leaf, 0.65 x 1.95 m, origin at its bottom center
    MESH_GUITAR,        // acoustic guitar held across the chest: body at the origin, neck toward -X
    MESH_GUITAR_CASE,   // open guitar case on the floor (busker's tips)
    MESH_TUBE_LIGHT,    // one fluorescent tube fixture, 2.4 m along Z (tinted: flickers)
    MESH_CELL_DOOR,     // holding cell door (bars), hinge at the origin, 1.2 m along +X
    MESH_RANK_MARK,     // small glowing star for the rank board (faces +X)
    MESH_DOOR_GLASS,    // the shop door's glass pane (blended, tinted)
    MESH_FIXED_COUNT
};

// People are assembled from body parts. Each part exists in two levels of detail:
// mesh = MeshLibrary::MESH_PED0 + part * 2 + lod (lod 0 = close-up, ~10k triangles per person).
// Pivots (all parts face -Z, y up):
//   torso: waist at y=0 up to the neck (0.64); hips/skirt: hip joint height at y=0
//   head: neck base at y=0; upper arm: shoulder at 0, elbow at -0.30
//   forearm: elbow at 0, wrist -0.235, fingertips about -0.41; thigh: hip 0, knee -0.46; shin: knee 0, sole -0.47
enum PedPart {
    PP_HEAD_M = 0, PP_HEAD_F,
    PP_HAIR_SHORT, PP_HAIR_LONG, PP_HAIR_CAP, PP_HAIR_BUZZ, PP_HAIR_BUN, PP_HAIR_CURLY, PP_COP_CAP,
    PP_TORSO_SHIRT, PP_TORSO_JACKET, PP_TORSO_HOODIE, PP_TORSO_TEE, PP_TORSO_SUIT, PP_TORSO_COP,
    PP_TORSO_F_TOP, PP_TORSO_F_COAT,
    PP_HIPS, PP_SKIRT,
    PP_UPPER_SLEEVE, PP_UPPER_JACKET, PP_UPPER_SHORT,
    PP_FORE_SLEEVE_R, PP_FORE_SLEEVE_L, PP_FORE_BARE_R, PP_FORE_BARE_L,
    PP_THIGH_PANTS, PP_THIGH_BARE,
    PP_SHIN_DRESS, PP_SHIN_SNEAKER, PP_SHIN_BOOT, PP_SHIN_FLAT, PP_SHIN_BARE_FLAT,
    PP_COUNT
};

// All meshes the game draws. The city is split into chunks (one per grid cell)
// so the renderer can skip chunks that are off-screen.
class MeshLibrary {
public:
    static const int CHUNKS_X = World::AVENUES;
    static const int CHUNKS_Z = World::STREETS;
    static const int CHUNK_COUNT = CHUNKS_X * CHUNKS_Z;
    static const int MESH_PED0 = MESH_FIXED_COUNT;
    static const int MESH_ROOM0 = MESH_PED0 + PP_COUNT * 2;          // one mesh per enterable room
    static const int MESH_CHUNK0 = MESH_ROOM0 + World::MAX_INTERIORS;
    static const int MESH_LOD0 = MESH_CHUNK0 + CHUNK_COUNT;          // far version of every chunk (always loaded)
    static const int MESH_OUTSKIRTS = MESH_LOD0 + CHUNK_COUNT;
    static const int MESH_COUNT = MESH_OUTSKIRTS + 1;

    MeshLibrary();
    ~MeshLibrary();
    // Builds every mesh on the CPU (call once at startup). Detailed chunks are not built
    // here: they stream in around the player (see below).
    void build(const World& world);

    // ---- Streaming. Detailed chunks exist only near the player; far away the LOD mesh is drawn.
    enum ChunkState { CH_EMPTY = 0, CH_BUILDING, CH_READY, CH_ON_GPU };
    // Distances (PS3 values; the Vita edition shortens them at startup)
    static float BUILD_RADIUS;   // build detail for chunks closer than this
    static float EVICT_RADIUS;   // and free it beyond this
    static float DETAIL_DRAW;    // draw detail inside this, the LOD outside
    static float FAR_DRAW;       // nothing beyond this (fog)
    volatile int chunkState[CHUNK_COUNT];
    bool gpuManaged;                                // PS3: chunks are drawable only once uploaded
    bool ps1People;                                 // Vita edition: low-poly PS1-style people (set before build)
    static float chunkDistance(const World& w, int c, const Vec2& p);
    void buildChunk(const World& world, int c);     // CPU build (safe on a worker thread)
    // The closest missing chunk, measured from 'look' (a point ahead of the player) so the
    // road in front is built first.
    int nextChunkToBuild(const World& world, const Vec2& p, const Vec2& look) const;
    int nextChunkToBuild(const World& world, const Vec2& p) const { return nextChunkToBuild(world, p, p); }
    int chunksToEvict(const World& world, const Vec2& p, int* out, int maxOut) const;
    void dropChunk(int c);                          // frees the CPU copy and marks it empty
    void releaseChunkCpu(int c);                    // after upload: keep counts and bounds only
    int streamSync(const World& world, const Vec2& p, int maxBuilds);   // PC / loading screen
    bool detailDrawable(int c) const;
    int residentChunkBytes() const;
    static bool isChunkMesh(int id) { return id >= MESH_CHUNK0 && id < MESH_LOD0; }
    const MeshData& get(int id) const { return meshes[id]; }
    MeshData& edit(int id) { return meshes[id]; }
    int chunkMesh(int cx, int cz) const { return MESH_CHUNK0 + cz * CHUNKS_X + cx; }
    static int pedMesh(int part, int lod) { return MESH_PED0 + part * 2 + lod; }
    // Allocates a big temporary buffer, builds into it, then welds and trims it (keeps peak memory low).
    void allocLarge(int id, int maxVerts, int maxIndices) { alloc(id, maxVerts, maxIndices); }
    static void weldAndTrim(MeshData& m);
    int totalVertices() const;
    int totalTriangles() const;
    int memoryBytes() const;
    // Frees the CPU copies after they have been uploaded to the GPU (keeps bounds for culling).
    void releaseGeometry();
    void releaseMeshCpu(int i);   // drop one mesh's CPU copy (it's on the GPU now)

private:
    MeshData meshes[MESH_COUNT];
    void alloc(int id, int maxVerts, int maxIndices);
    static void weld(MeshData& m);
};

// Area covered by chunk (a, s) (intersection-centered; the edge chunks reach out over the outskirts).
void chunkRect(const World& w, int a, int s, float* x0, float* z0, float* x1, float* z1);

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
    // The windshield's inside surface: u -1 (left) .. 1 (right), v 0 (bottom) .. 1 (top).
    Vec3 windshieldPoint(float u, float v);
    Vec3 windshieldNormal();                 // pointing into the cabin
    static const Vec3 WIPER_PIVOT(-0.52f, 0.95f, -1.07f);
    static const float WIPER_MIN = 0.06f, WIPER_MAX = 2.05f;   // sweep angles (radians, in the glass plane)
    void wiperBasis(Vec3* across, Vec3* up);  // unit axes in the glass plane
}
