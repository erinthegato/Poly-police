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

struct Tree { Vec2 pos; float size; };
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
    int parkTreeCount;            // trees [0, parkTreeCount) are in the park; the rest line the streets
    int parkBlockA, parkBlockS;      // the block that is a small park
    int precinctBlockA, precinctBlockS;

private:
    void addBuilding(float x0, float z0, float x1, float z1, float h, int style, uint32_t seed);
    Vec2 precinctDrop;
    Vec2 spawnPos;
    float spawnHeading;
};
