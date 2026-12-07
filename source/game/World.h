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
enum InteriorType { INT_DELI = 0, INT_DINER, INT_LOBBY, INT_PRECINCT, INT_PIZZA, INT_COURT, INT_HOSPITAL, INT_TYPE_COUNT };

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
    PROP_OVEN,          // pizzeria: stainless deck ovens against the back wall
    PROP_TABLE,         // pizzeria: small table with two chairs
    PROP_PARTITION,     // precinct: inside wall, floor to ceiling
    PROP_LOCKERS,       // precinct: row of steel lockers against a wall
    PROP_CELL_BARS,     // precinct: holding cell bars (the door is drawn separately, it moves)
    PROP_RANK_BOARD,    // precinct: the rank board on the lobby wall (flat)
    PROP_BOOKING,       // precinct: booking station (counter, camera, height chart)
    PROP_INTERVIEW,     // precinct: interview table with two chairs (and the one-way mirror)
    PROP_MUSTER,        // precinct: rows of roll-call chairs facing the podium
    PROP_PODIUM,        // precinct: lectern with the sector map board behind it
    PROP_EVIDENCE,      // precinct: the property & evidence window (a caged counter on the wall)
    PROP_JUDGE,         // court: the judge's raised bench
    PROP_WITNESS,       // court: the witness stand (a box with a rail, open at the side)
    PROP_JURY,          // court: jury box, two rows of chairs behind a panel
    PROP_COUNSEL,       // court: counsel table with chairs
    PROP_BAR,           // court: the wooden rail between the gallery and the well
    PROP_PEW,           // court: gallery pew
    PROP_BED,           // hospital: a curtained bay with a bed (the bed's head against the back wall)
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
    static const int MAX_PROPS = 30;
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

// A holding cell in the precinct, in room coordinates: the bars run along u = barsU, the door
// fills d0..d1 (hinged at d0) and the prisoner sits on the bench at (benchU, benchD).
struct HoldingCell { float barsU, d0, d1, benchU, benchD; };

// A subway station: a platform hall under an avenue between two streets, with a stair down
// from each sidewalk (west stair at the south end going north, east stair at the north end).
struct SubwayStation {
    char name[28];
    int a, s;              // the avenue, and the street at the hall's south end
    float x, z0, z1;       // avenue center line; the hall runs from z0 to z1
};

// Axis-aligned collision box (buildings are split into several around their rooms).
struct Solid { float minX, minZ, maxX, maxZ; bool low; };   // low = waist-high furniture (doesn't block sight)
struct LampPost { Vec2 pos; float heading; uint8_t style; };   // style 0 street (cobra head), 1 park (acorn globe)

// One intersection of an avenue and a street.
struct Node { int a, s; };  // avenue index, street index

// What fills the space between four intersections.
enum BlockType { BLOCK_CITY = 0, BLOCK_PARK, BLOCK_RIVER, BLOCK_WATER, BLOCK_BOROUGH };

class World {
public:
    // Manhattan: avenues 0-10 (12th Ave in the west .. 1st Ave by the East River).
    // The block column between avenues 10 and 11 is the East River; avenues 11-13 are
    // Brookfield, the borough across the Kingsbridge. Streets run 41st (s=0) .. 70th (s=29).
    static const int AVENUES = 14;
    static const int STREETS = 30;
    static const int RIVER_COL = 10;           // blocks (10, s) are river
    static const int BRIDGE_S = 12;            // the Kingsbridge carries this street over the river
    static const int PARK_A0 = 4, PARK_A1 = 7; // Central Park: blocks a in [4,7) ...
    static const int PARK_S0 = 18, PARK_S1 = 28;  // ... and s in [18,28) (59th to 69th St)
    static const int TRANSVERSE_S = 23;        // one street cuts across the park
    static const int BORO_S0 = 8, BORO_S1 = 16;   // Brookfield's streets
    static const int NORTH_S0 = 20, NORTH_S1 = 27;  // Northport's streets (the second borough)
    static const int BRIDGE2_S = 24;               // the Northport Bridge (steel truss)
    static int boroughOf(int s) { return (s >= BORO_S0 && s <= BORO_S1) ? 1 : ((s >= NORTH_S0 && s <= NORTH_S1) ? 2 : 0); }
    static bool isBridgeStreet(int s) { return s == BRIDGE_S || s == BRIDGE2_S; }
    int bridgeAt(const Vec2& p) const;        // 1 Kingsbridge, 2 Northport Bridge, 0 not on a bridge
    static const int MAX_BUILDINGS = 4096;
    static const int MAX_TREES = 3800;
    static const int MAX_VENTS = 64;
    static const int MAX_LAMPS = 4400;
    static const int MAX_INTERIORS = 48;
    static const int MAX_ROCKS = 48;
    static const int MAX_SOLIDS = MAX_BUILDINGS + MAX_INTERIORS * (8 + Interior::MAX_PROPS) + 600;

    static constexpr float AVENUE_SPACING = 160.0f;  // meters between avenues (x)
    static constexpr float STREET_SPACING = 80.0f;   // meters between streets (z)
    static constexpr float RIVER_WIDTH = 480.0f;   // avenue 10 to 11 across the river; keeps Brookfield on the 160 m avenue rhythm
    static constexpr float ROAD_HALF = 7.0f;         // half width of asphalt
    static constexpr float SIDEWALK = 4.0f;          // sidewalk width
    static constexpr float LANE_OFFSET = 2.6f;       // center of driving lane from road center
    static constexpr float CURB_OFFSET = 5.4f;       // where pulled-over cars stop
    static constexpr float DECK_HEIGHT = 18.0f;      // Kingsbridge roadway above the water line
    static constexpr float BRIDGE_HALF = 10.5f;      // half width of the bridge deck (road + walkways)

    World();
    void generate(uint32_t seed);

    float avenueX(int a) const {
        return a <= RIVER_COL ? a * AVENUE_SPACING : RIVER_COL * AVENUE_SPACING + RIVER_WIDTH + (a - RIVER_COL - 1) * AVENUE_SPACING;
    }
    float streetZ(int s) const { return s * STREET_SPACING; }
    Vec2 nodePos(const Node& n) const { return Vec2(avenueX(n.a), streetZ(n.s)); }
    // Intersections that exist (none inside the park, the river, or off the borough's edges).
    bool validNode(const Node& n) const;
    // Whether a road runs between two neighboring intersections.
    bool linkExists(const Node& a, const Node& b) const;
    BlockType blockType(int a, int s) const;
    bool inPark(const Vec2& p) const;
    bool inWater(const Vec2& p) const;   // river or bay (not the bridge)
    bool onBridge(const Vec2& p) const;
    // Height of the ground or road surface under a point (the bridge deck rises over the river).
    float groundHeight(const Vec2& p) const;
    // Slope of the ground along a direction (rise per meter), for cars climbing the bridge.
    float slopeAlong(const Vec2& p, const Vec2& dir) const;
    // A random intersection with a road leaving it, minD..maxD from a point (false if none found).
    bool randomNodeNear(Rng& rng, const Vec2& p, float minD, float maxD, Node* out, Node* neighbor) const;
    // A block where people walk (city or borough), for ambient pedestrians.
    bool walkableBlock(int a, int s) const;

    float minX() const { return -ROAD_HALF - SIDEWALK; }
    float maxX() const { return avenueX(AVENUES - 1) + ROAD_HALF + SIDEWALK; }
    float minZ() const { return -ROAD_HALF - SIDEWALK; }
    float maxZ() const { return streetZ(STREETS - 1) + ROAD_HALF + SIDEWALK; }

    // True if the point is on asphalt (not sidewalk or inside a block).
    bool onRoad(const Vec2& p) const;
    // Finds the closest existing intersection to a point.
    Node nearestNode(const Vec2& p) const;
    // Which avenue / street index a coordinate is closest to (no validity check).
    int avenueIndexAt(float x) const;
    // Name of the closest cross streets, e.g. "5th Ave & W 34th St".
    void describeLocation(const Vec2& p, char* out, int outSize) const;
    const char* avenueName(int a) const;
    const char* avenueName(int a, int s) const;   // "Central Park W" along the park
    void streetName(int s, char* out, int outSize) const;

    // Pushes a circle out of buildings and the map edge.
    // Returns true if there was a hit; 'normal' receives the push direction.
    bool collideCircle(Vec2& pos, float radius, Vec2* normal) const;
    // Returns true if the straight line from a to b is blocked by a building.
    bool lineBlocked(const Vec2& a, const Vec2& b, bool low = false) const;   // low: count furniture too
    bool walkBlocked(const Vec2& a, const Vec2& b, float pad) const;

    // The room a point is in (-1 = outdoors or inside a solid building).
    int interiorAt(const Vec2& p) const;
    // Which side of a building faces its street: -1 = the minZ face, +1 = the maxZ face.
    int streetSide(const Building& b) const;
    bool nearCourtFront(const Vec2& p) const;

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
    // ---- The subway
    static const int MAX_STATIONS = 4;
    static constexpr float SUB_FLOOR = -6.0f;      // platform level
    static constexpr float SUB_TRACK = -7.1f;      // rails
    static constexpr float SUB_CEIL = -2.2f;       // hall ceiling (the street is above it)
    static constexpr float STAIR_LEN = 9.5f;       // street to platform
    static constexpr float STAIR_HALF = 0.65f;     // half width of a stairway
    static constexpr float STAIR_X = 7.95f;        // stairway center from the avenue center (next to the curb)
    static constexpr float PLATFORM_EDGE = 4.4f;   // the tracks lie between the two platforms
    static constexpr float HALL_HALF = 11.0f;      // the hall reaches under both sidewalks
    SubwayStation stations[MAX_STATIONS];
    int stationCount;
    Vec2 stairTop(int st, int i) const;            // where the stairway opens on the sidewalk
    Vec2 stairDir(int st, int i) const;            // downhill direction
    int stationAt(const Vec2& p, float margin = 0.0f) const;   // hall footprint
    bool inStair(const Vec2& p, float* height, int* station = 0, int* stair = 0) const;
    float undergroundHeight(const Vec2& p) const;  // stair or platform height
    void collideUnderground(Vec2& pos, float radius) const;
    bool nearStair(const Vec2& p, float margin) const;
    Vec2 steamVents[MAX_VENTS];   // orange-and-white steam stacks in the road
    int ventCount;
    Interior interiors[MAX_INTERIORS];
    int interiorCount;
    int precinctInterior;        // index of the precinct lobby
    int courtInterior;           // Hudson City Criminal Court (-1 if it didn't fit)
    int courtBuilding;
    // Hudson General Hospital: an office/concrete building with an emergency entrance on the street side
    int hospitalBuilding;          // -1 = none
    Vec2 hospitalDoor, hospitalOut;   // ER doors on the building face, and the outward direction (toward the street)
    Vec2 hospitalCurb;             // a parking spot at the curb in front (cars face +X)
    bool nearHospitalFront(const Vec2& p) const;
    // The impound yard in Northport (Hudson Towing): fenced lot, gate on the street, an office trailer
    struct Yard { float x0, z0, x1, z1, gate0, gate1; Vec2 slot[8]; Vec2 office, clerk; bool valid; } yard;
    int hospitalInterior;          // the emergency room (-1 = none)
    float bedU[3], bedD[3];        // where a patient sits on each ER bed
    float witnessU, witnessD;    // court: where the officer stands to testify
    float evidenceU, evidenceD;  // precinct: in front of the property & evidence window
    // Precinct layout (room coordinates of the precinct interior)
    static const int CELLS = 2;
    HoldingCell cells[CELLS];
    float deskU, deskD;          // where the officer stands to talk to the desk sergeant
    float rankBoardU, rankBoardD, lockerU, lockerD;
    float interviewU, interviewD;   // the officer's chair at the interview table (prisoner sits across, +d)
    float podiumU, podiumD;         // roll call: the lieutenant at the podium faces +d
    // The precinct lot beside the station house: fenced, gate on the street, two cruiser bays
    // and a paint bay. Cars face the gate (north, -z).
    struct Lot { float x0, z0, x1, z1, gate0, gate1; Vec2 bay[3]; Vec2 paint; float heading; float laneZ; Node laneFrom, laneTo; bool valid; } lot;   // bay[2]: the cars that come and go
    Solid solids[MAX_SOLIDS];    // everything that blocks movement and sight
    int solidCount;
    int buildingInterior[MAX_BUILDINGS];   // room inside each building, or -1
    int parkTreeCount;            // trees [0, parkTreeCount) are in parks; the rest line the streets
    struct Rock { Vec2 pos; float radius, height; uint32_t seed; };
    Rock rocks[MAX_ROCKS];        // Central Park's rock outcrops
    int rockCount;
    // Central Park layout: the lake and the loop drive (a closed path of points)
    Vec2 lakeCenter; float lakeRx, lakeRz;
    static const int DRIVE_POINTS = 40;
    Vec2 parkDrive[DRIVE_POINTS];
    // Footpaths from the gates to the drive, benches, and which solids are the park wall
    struct PathSeg { Vec2 a, b; };
    static const int MAX_PATH_SEGS = 64;
    PathSeg paths[MAX_PATH_SEGS];
    int pathCount;
    struct Bench { Vec2 pos; float heading; };   // heading = the way a sitter faces
    static const int MAX_BENCHES = 140;
    Bench benches[MAX_BENCHES];
    int benchCount;
    int parkWallStart, parkWallEnd;              // solids [start, end) are the stone wall
    bool nearPath(const Vec2& p, float r) const;

    // Spatial lookup: 40 m cells listing the solids and round obstacles (trees, steam stacks) in them
    static constexpr float CELL = 40.0f;
    int cellsX, cellsZ;
    int* cellSolidStart; int* cellSolids;     // CSR lists
    int* cellCircleStart; int* cellCircles;   // circle index: < treeCount = tree, else steam vent
    mutable uint32_t* solidStamp; mutable uint32_t stampCounter;
    void buildCells();
    int cellOf(float x, float z, int* cx, int* cz) const;
    int parkBlockA, parkBlockS;      // the block that is a small park
    int precinctBlockA, precinctBlockS;

private:
    void addBuilding(float x0, float z0, float x1, float z1, float h, int style, uint32_t seed);
    void addSolid(float x0, float z0, float x1, float z1, bool low = false);
    void addTree(const Vec2& p, float size);
    void buildBlock(Rng& rng, int a, int s, const Vec2& center);
    void buildCentralPark(Rng& rng);
    void buildWaterEdges();
    bool makeInterior(int building, int type, Rng& rng);
    void furnish(Interior& r, Rng& rng);
    Vec2 precinctDrop;
    Vec2 spawnPos;
    float spawnHeading;
};
