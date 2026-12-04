// The city layout: a Manhattan-style grid of avenues (north-south) and streets (east-west).
// This first district is small on purpose; the full open world comes later.
#pragma once
#include "../core/Math.h"

enum BuildingStyle {
    STYLE_BRICK = 0,     // old brownstone / brick walk-up
    STYLE_OFFICE,        // glass and steel tower
    STYLE_CONCRETE,      // concrete mid-rise
    STYLE_PRECINCT,      // the police precinct
    STYLE_COUNT
};

struct Building {
    float minX, minZ, maxX, maxZ;
    float height;
    uint8_t style;
    uint32_t seed;
};

// Narrow brick lots are sometimes residential brownstones (raised stoop, no shop).
inline bool isBrownstone(const Building& b) {
    return b.style == STYLE_BRICK && (b.maxX - b.minX) < 24.0f && hash01(b.seed + 41) < 0.5f;
}

struct Tree { Vec2 pos; float size; };

// ---- Enterable ground-floor rooms (a deli, a diner, an office lobby, the precinct lobby)
enum InteriorType { INT_DELI = 0, INT_DINER, INT_LOBBY, INT_PRECINCT, INT_TYPE_COUNT };

// Furniture inside a room, in room coordinates: u across the room (0 = left as you walk in),
// d inward from the facade wall, h = height. Solid pieces also block movement.
enum PropKind {
    PROP_COUNTER = 0,   // shop counter with a register
    PROP_SHELF,         // shelving unit (gondola) full of groceries
    PROP_FRIDGE,        // glass-door drinks coolers along a wall
    PROP_WALL_RACK,     // cigarettes / lottery rack behind the counter
    PROP_COFFEE,        // coffee station
    PROP_BOOTH,         // diner booth (two benches and a table)
    PROP_DINER_COUNTER, // long diner counter (stools in front)
    PROP_BACK_BAR,      // pie case, coffee machines, grill pass
    PROP_DESK,          // lobby security desk / precinct front desk
    PROP_ELEVATORS,     // elevator bank on the back wall (flat, not solid)
    PROP_BENCH,         // waiting bench
    PROP_PLANTER,       // planter with a small tree
    PROP_FLAGS,         // flag poles
    PROP_BOARD,         // notice board / directory on a wall (flat)
    PROP_KIND_COUNT
};
struct Prop { uint8_t kind; bool solid; float u0, u1, d0, d1, h; };

struct Interior {
    int building;
    int type;
    float x0, z0, x1, z1;   // walkable floor inside the walls (world meters)
    float height;           // ceiling height above the sidewalk
    Vec2 corner;            // room origin: the inside corner at the facade on the room's left
    Vec2 across, inward;    // unit axes: across the room, and from the facade into the room
    float width, depth;     // room size along 'across' and 'inward'
    float doorU;            // door center (meters along 'across')
    float doorHalf;         // half the door opening width
    char name[28];
    static const int MAX_PROPS = 16;
    Prop props[MAX_PROPS];
    int propCount;
    Vec2 staffPos[3];       // where the people working here stand (or sit)
    float staffHeading[3];
    uint8_t staffPose[3];   // 0 standing, 1 seated
    int staffCount;

    Vec2 toWorld(float u, float d) const { return corner + across * u + inward * d; }
    Vec2 doorPos() const { return toWorld(doorU, 0.0f); }
    bool contains(const Vec2& p, float margin = 0.0f) const {
        return p.x > x0 - margin && p.x < x1 + margin && p.z > z0 - margin && p.z < z1 + margin;
    }
};

// Axis-aligned collision box (buildings are split into several around their rooms).
struct Solid { float minX, minZ, maxX, maxZ; bool low; };   // low = waist-high furniture (doesn't block sight)
struct LampPost { Vec2 pos; float heading; };

// One intersection of an avenue and a street.
struct Node { int a, s; };  // avenue index, street index

class World {
public:
    static const int AVENUES = 6;
    static const int STREETS = 10;
    static const int MAX_BUILDINGS = 512;
    static const int MAX_TREES = 320;
    static const int MAX_VENTS = 24;
    static const int MAX_LAMPS = 256;
    static const int MAX_INTERIORS = 20;
    static const int MAX_SOLIDS = MAX_BUILDINGS + MAX_INTERIORS * (8 + Interior::MAX_PROPS);

    static constexpr float AVENUE_SPACING = 160.0f;  // meters between avenues (x)
    static constexpr float STREET_SPACING = 80.0f;   // meters between streets (z)
    static constexpr float ROAD_HALF = 7.0f;         // half width of asphalt
    static constexpr float SIDEWALK = 4.0f;          // sidewalk width
    static constexpr float LANE_OFFSET = 2.6f;       // center of driving lane from road center
    static constexpr float CURB_OFFSET = 5.4f;       // where pulled-over cars stop

    World();
    void generate(uint32_t seed);

    float avenueX(int a) const { return a * AVENUE_SPACING; }
    float streetZ(int s) const { return s * STREET_SPACING; }
    Vec2 nodePos(const Node& n) const { return Vec2(avenueX(n.a), streetZ(n.s)); }
    bool validNode(const Node& n) const { return n.a >= 0 && n.a < AVENUES && n.s >= 0 && n.s < STREETS; }

    float minX() const { return -ROAD_HALF - SIDEWALK; }
    float maxX() const { return avenueX(AVENUES - 1) + ROAD_HALF + SIDEWALK; }
    float minZ() const { return -ROAD_HALF - SIDEWALK; }
    float maxZ() const { return streetZ(STREETS - 1) + ROAD_HALF + SIDEWALK; }

    // True if the point is on asphalt (not sidewalk or inside a block).
    bool onRoad(const Vec2& p) const;
    // Finds the closest intersection to a point.
    Node nearestNode(const Vec2& p) const;
    // Name of the closest cross streets, e.g. "5th Ave & W 34th St".
    void describeLocation(const Vec2& p, char* out, int outSize) const;
    const char* avenueName(int a) const;
    void streetName(int s, char* out, int outSize) const;

    // Pushes a circle out of buildings and the map edge.
    // Returns true if there was a hit; 'normal' receives the push direction.
    bool collideCircle(Vec2& pos, float radius, Vec2* normal) const;
    // Returns true if the straight line from a to b is blocked by a building.
    bool lineBlocked(const Vec2& a, const Vec2& b) const;

    // The room a point is in (-1 = outdoors or inside a solid building).
    int interiorAt(const Vec2& p) const;
    // Which side of a building faces its street: -1 = the minZ face, +1 = the maxZ face.
    int streetSide(const Building& b) const;

    // Precinct: where arrested suspects are dropped off.
    Vec2 precinctDropoff() const { return precinctDrop; }
    float precinctRadius() const { return 9.0f; }
    Vec2 playerSpawn() const { return spawnPos; }
    float playerSpawnHeading() const { return spawnHeading; }

    Building buildings[MAX_BUILDINGS];
    int buildingCount;
    Tree trees[MAX_TREES];
    int treeCount;
    LampPost lamps[MAX_LAMPS];
    int lampCount;
    Vec2 steamVents[MAX_VENTS];   // orange-and-white steam stacks in the road
    int ventCount;
    Interior interiors[MAX_INTERIORS];
    int interiorCount;
    int precinctInterior;        // index of the precinct lobby
    Solid solids[MAX_SOLIDS];    // everything that blocks movement and sight
    int solidCount;
    int buildingInterior[MAX_BUILDINGS];   // room inside each building, or -1
    int parkTreeCount;            // trees [0, parkTreeCount) are in the park; the rest line the streets
    int parkBlockA, parkBlockS;      // the block that is a small park
    int precinctBlockA, precinctBlockS;

private:
    void addBuilding(float x0, float z0, float x1, float z1, float h, int style, uint32_t seed);
    void addSolid(float x0, float z0, float x1, float z1, bool low = false);
    bool makeInterior(int building, int type, Rng& rng);
    void furnish(Interior& r, Rng& rng);
    Vec2 precinctDrop;
    Vec2 spawnPos;
    float spawnHeading;
};
