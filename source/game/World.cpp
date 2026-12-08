#include "World.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

World::World() : buildingCount(0), treeCount(0), lampCount(0), ventCount(0), interiorCount(0), precinctInterior(-1), courtInterior(-1), courtBuilding(-1), hospitalBuilding(-1), hospitalInterior(-1),
    solidCount(0), parkTreeCount(0), rockCount(0), lakeRx(0), lakeRz(0), cellsX(0), cellsZ(0),
    cellSolidStart(0), cellSolids(0), cellCircleStart(0), cellCircles(0), solidStamp(0), stampCounter(0),
    parkBlockA(3), parkBlockS(6), precinctBlockA(2), precinctBlockS(4), spawnHeading(0) {
    pathCount = benchCount = parkWallStart = parkWallEnd = 0;
    stationCount = 0;
}

// ---- Subway
Vec2 World::stairTop(int st, int i) const {
    const SubwayStation& s = stations[st];
    return i == 0 ? Vec2(s.x - STAIR_X, s.z0 + 3.0f) : Vec2(s.x + STAIR_X, s.z1 - 3.0f);
}
Vec2 World::stairDir(int st, int i) const { (void)st; return i == 0 ? Vec2(0, 1) : Vec2(0, -1); }

int World::stationAt(const Vec2& p, float margin) const {
    for (int i = 0; i < stationCount; ++i) {
        const SubwayStation& s = stations[i];
        if (absf(p.x - s.x) < HALL_HALF + margin && p.z > s.z0 - margin && p.z < s.z1 + margin) return i;
    }
    return -1;
}

bool World::inStair(const Vec2& p, float* height, int* station, int* stair) const {
    for (int st = 0; st < stationCount; ++st)
        for (int i = 0; i < 2; ++i) {
            Vec2 t = stairTop(st, i), d = stairDir(st, i);
            float along = (p - t).dot(d), side = absf(p.x - t.x);
            if (side > STAIR_HALF || along < -0.2f || along > STAIR_LEN) continue;
            float u = clampf(along / STAIR_LEN, 0.0f, 1.0f);
            if (height) *height = 0.15f + (SUB_FLOOR - 0.15f) * u;
            if (station) *station = st;
            if (stair) *stair = i;
            return true;
        }
    return false;
}

float World::undergroundHeight(const Vec2& p) const {
    float h;
    return inStair(p, &h) ? h : SUB_FLOOR;
}

bool World::nearStair(const Vec2& p, float margin) const {
    for (int st = 0; st < stationCount; ++st)
        for (int i = 0; i < 2; ++i) {
            Vec2 t = stairTop(st, i), d = stairDir(st, i);
            float along = (p - t).dot(d);
            if (absf(p.x - t.x) < STAIR_HALF + margin && along > -margin - 1.0f && along < STAIR_LEN + margin) return true;
        }
    return false;
}

// Underground there are no buildings or cars: the hall walls, the track pit and the stairways.
void World::collideUnderground(Vec2& pos, float r) const {
    int st = stationAt(pos, 2.0f);
    if (st < 0) {   // lost underground (shouldn't happen): back onto the nearest platform
        float best = 1e30f;
        for (int i = 0; i < stationCount; ++i) {
            Vec2 c(stations[i].x - 7.0f, (stations[i].z0 + stations[i].z1) * 0.5f);
            if ((c - pos).lenSq() < best) { best = (c - pos).lenSq(); st = i; }
        }
        if (st < 0) return;
        pos = Vec2(stations[st].x - 7.0f, (stations[st].z0 + stations[st].z1) * 0.5f);
        return;
    }
    const SubwayStation& s = stations[st];
    // Inside a stairway: stay between its walls (it opens onto the platform at the bottom)
    for (int i = 0; i < 2; ++i) {
        Vec2 t = stairTop(st, i), d = stairDir(st, i);
        float along = (pos - t).dot(d);
        if (absf(pos.x - t.x) < STAIR_HALF + 0.05f && along > -0.5f && along < STAIR_LEN - 0.6f) {
            pos.x = clampf(pos.x, t.x - STAIR_HALF + r * 0.6f, t.x + STAIR_HALF - r * 0.6f);
            return;
        }
    }
    // The hall box
    pos.x = clampf(pos.x, s.x - HALL_HALF + r, s.x + HALL_HALF - r);
    pos.z = clampf(pos.z, s.z0 + r, s.z1 - r);
    // The track pit between the platforms
    if (absf(pos.x - s.x) < PLATFORM_EDGE + r) pos.x = s.x + (pos.x < s.x ? -1.0f : 1.0f) * (PLATFORM_EDGE + r);
    // Beside a stairway (it rises over the platform): keep off it
    for (int i = 0; i < 2; ++i) {
        Vec2 t = stairTop(st, i), d = stairDir(st, i);
        float along = (pos - t).dot(d);
        float lo = -3.5f, hi = STAIR_LEN - 0.8f;     // also the dead end behind the top of the stairs
        if (along > lo && along < hi && absf(pos.x - t.x) < STAIR_HALF + r) {
            float push = STAIR_HALF + r;
            pos.x = t.x + (pos.x < t.x ? -push : push);
        }
    }
}

// Keep the courthouse steps clear of street furniture
bool World::nearHospitalFront(const Vec2& p) const {
    if (hospitalBuilding < 0) return false;
    Vec2 rel = p - hospitalDoor;
    return absf(rel.x) < 10.0f && rel.dot(hospitalOut) > -1.0f && rel.dot(hospitalOut) < 7.5f;
}

bool World::nearCourtFront(const Vec2& p) const {
    if (nearHospitalFront(p)) return true;
    // The impound yard's driveway and the sign posts by the gate
    if (yard.valid && p.x > yard.gate0 - 4.0f && p.x < yard.gate1 + 4.0f && p.z < yard.z0 + 0.5f && p.z > yard.z0 - SIDEWALK - 1.5f) return true;   // (the hospital's ER canopy needs the same clear sidewalk)
    if (courtInterior < 0) return false;
    const Interior& r = interiors[courtInterior];
    Vec2 rel = p - r.doorPos();
    return absf(rel.dot(r.across)) < 9.0f && rel.dot(r.inward) > -8.0f && rel.dot(r.inward) < 1.0f;
}

void World::addTree(const Vec2& p, float size) {
    if (treeCount >= MAX_TREES || nearCourtFront(p)) return;
    trees[treeCount].pos = p;
    trees[treeCount].size = size;
    treeCount++;
}

// ------------------------------------------------------------------ road network rules
bool World::validNode(const Node& n) const {
    if (n.a < 0 || n.a >= AVENUES || n.s < 0 || n.s >= STREETS) return false;
    if (n.a > RIVER_COL && boroughOf(n.s) == 0) return false;                               // in the water off the boroughs
    if (n.a > PARK_A0 && n.a < PARK_A1 && n.s > PARK_S0 && n.s < PARK_S1 && n.s != TRANSVERSE_S) return false;   // inside the park
    return true;
}

bool World::linkExists(const Node& p, const Node& q) const {
    if (!validNode(p) || !validNode(q)) return false;
    int da = q.a - p.a, ds = q.s - p.s;
    if (absf((float)da) + absf((float)ds) != 1.0f) return false;
    if (ds == 0) {   // along a street
        int lo = da > 0 ? p.a : q.a;
        if (lo == RIVER_COL) return isBridgeStreet(p.s);                                      // only the bridges cross
        if (lo >= PARK_A0 && lo < PARK_A1 && p.s > PARK_S0 && p.s < PARK_S1 && p.s != TRANSVERSE_S) return false;
        return true;
    }
    // along an avenue
    int lo = ds > 0 ? p.s : q.s;
    if (p.a > PARK_A0 && p.a < PARK_A1 && lo >= PARK_S0 && lo < PARK_S1) return false;
    return true;
}

bool World::nearPath(const Vec2& p, float r) const {
    for (int i = 0; i < pathCount; ++i) {
        Vec2 ab = paths[i].b - paths[i].a;
        float L = ab.dot(ab);
        if (L < 1e-4f) continue;
        float t = clampf((p - paths[i].a).dot(ab) / L, 0.0f, 1.0f);
        if ((paths[i].a + ab * t - p).len() < r) return true;
    }
    return false;
}

BlockType World::blockType(int a, int s) const {
    if (a == RIVER_COL) return BLOCK_RIVER;
    if (a > RIVER_COL) return ((s >= BORO_S0 && s < BORO_S1) || (s >= NORTH_S0 && s < NORTH_S1)) ? BLOCK_BOROUGH : BLOCK_WATER;
    if (a >= PARK_A0 && a < PARK_A1 && s >= PARK_S0 && s < PARK_S1) return BLOCK_PARK;
    return BLOCK_CITY;
}

bool World::walkableBlock(int a, int s) const {
    if (a < 0 || a >= AVENUES - 1 || s < 0 || s >= STREETS - 1) return false;
    BlockType t = blockType(a, s);
    return (t == BLOCK_CITY || t == BLOCK_BOROUGH) && !(a == parkBlockA && s == parkBlockS);
}

bool World::inPark(const Vec2& p) const {
    return p.x > avenueX(PARK_A0) + ROAD_HALF && p.x < avenueX(PARK_A1) - ROAD_HALF &&
           p.z > streetZ(PARK_S0) + ROAD_HALF && p.z < streetZ(PARK_S1) - ROAD_HALF &&
           absf(p.z - streetZ(TRANSVERSE_S)) > ROAD_HALF;
}

int World::bridgeAt(const Vec2& p) const {
    if (p.x <= avenueX(RIVER_COL) + ROAD_HALF || p.x >= avenueX(RIVER_COL + 1) - ROAD_HALF) return 0;
    if (absf(p.z - streetZ(BRIDGE_S)) < BRIDGE_HALF) return 1;
    if (absf(p.z - streetZ(BRIDGE2_S)) < BRIDGE_HALF) return 2;
    return 0;
}

bool World::onBridge(const Vec2& p) const { return bridgeAt(p) != 0; }

bool World::inWater(const Vec2& p) const {
    if (onBridge(p)) return false;
    float edge = ROAD_HALF + SIDEWALK + 2.0f;
    if (p.x > avenueX(RIVER_COL) + edge && p.x < avenueX(RIVER_COL + 1) - edge) return true;
    if (p.x > avenueX(RIVER_COL + 1) - edge) {
        bool brook = p.z > streetZ(BORO_S0) - edge && p.z < streetZ(BORO_S1) + edge;
        bool north = p.z > streetZ(NORTH_S0) - edge && p.z < streetZ(NORTH_S1) + edge;
        if (!brook && !north) return true;
    }
    return false;
}

float World::groundHeight(const Vec2& p) const {
    if (!onBridge(p)) return 0.0f;
    float xa = avenueX(RIVER_COL) + ROAD_HALF + SIDEWALK, xb = avenueX(RIVER_COL + 1) - ROAD_HALF - SIDEWALK;
    const float ramp = 180.0f;
    float t1 = clampf((p.x - xa) / ramp, 0.0f, 1.0f), t2 = clampf((xb - p.x) / ramp, 0.0f, 1.0f);
    float t = minf(t1, t2);
    return DECK_HEIGHT * t * t * (3.0f - 2.0f * t);
}

float World::slopeAlong(const Vec2& p, const Vec2& dir) const {
    if (!onBridge(p)) return 0.0f;
    Vec2 d = dir.normalized();
    return (groundHeight(p + d * 1.0f) - groundHeight(p - d * 1.0f)) * 0.5f;
}

int World::avenueIndexAt(float x) const {
    float split = avenueX(RIVER_COL) + RIVER_WIDTH * 0.5f;
    int a;
    if (x < split) { a = (int)floorf(x / AVENUE_SPACING + 0.5f); if (a > RIVER_COL) a = RIVER_COL; }
    else a = RIVER_COL + 1 + (int)floorf((x - avenueX(RIVER_COL + 1)) / AVENUE_SPACING + 0.5f);
    if (a < 0) a = 0;
    if (a >= AVENUES) a = AVENUES - 1;
    return a;
}

bool World::randomNodeNear(Rng& rng, const Vec2& p, float minD, float maxD, Node* out, Node* neighbor) const {
    int ia = avenueIndexAt(p.x), is = (int)floorf(p.z / STREET_SPACING + 0.5f);
    int ka = (int)(maxD / AVENUE_SPACING) + 1, ks = (int)(maxD / STREET_SPACING) + 1;
    for (int tries = 0; tries < 40; ++tries) {
        Node n = {ia + rng.rangeInt(-ka, ka), is + rng.rangeInt(-ks, ks)};
        if (!validNode(n)) continue;
        float d = (nodePos(n) - p).len();
        if (d < minD || d > maxD) continue;
        int start = rng.rangeInt(0, 3);
        for (int k = 0; k < 4; ++k) {
            int dir = (start + k) % 4;
            Node m = n;
            if (dir == 0) m.a++; else if (dir == 1) m.a--; else if (dir == 2) m.s++; else m.s--;
            if (!linkExists(n, m)) continue;
            *out = n;
            if (neighbor) *neighbor = m;
            return true;
        }
    }
    return false;
}

void World::addBuilding(float x0, float z0, float x1, float z1, float h, int style, uint32_t seed) {
    if (buildingCount >= MAX_BUILDINGS) return;
    Building& b = buildings[buildingCount++];
    b.minX = x0; b.minZ = z0; b.maxX = x1; b.maxZ = z1;
    b.height = h; b.style = (uint8_t)style; b.seed = seed;
}

void World::addSolid(float x0, float z0, float x1, float z1, bool low) {
    if (solidCount >= MAX_SOLIDS || x1 - x0 < 0.01f || z1 - z0 < 0.01f) return;
    Solid& s = solids[solidCount++];
    s.minX = x0; s.minZ = z0; s.maxX = x1; s.maxZ = z1; s.low = low;
}

int World::streetSide(const Building& bd) const {
    // The lot's street side is whichever long side is closer to a street centerline.
    float dn = 1e9f, ds = 1e9f;
    for (int s = 0; s < STREETS; ++s) {
        dn = minf(dn, absf(bd.minZ - streetZ(s)));
        ds = minf(ds, absf(bd.maxZ - streetZ(s)));
    }
    return dn <= ds ? -1 : 1;
}

int World::interiorAt(const Vec2& p) const {
    for (int i = 0; i < interiorCount; ++i)
        if (interiors[i].contains(p)) return i;
    return -1;
}

// ---- Enterable rooms
static const char* DELI_NAMES[] = {"Lucky Star Deli", "Kim's Deli & Grocery", "Sunrise Bodega", "Hudson Market",
                                   "Ramirez Grocery", "Midtown Deli", "Golden Apple Deli", "24 Hr Deli & Grill"};
static const char* DINER_NAMES[] = {"Empire Diner", "Starlite Diner", "Lexy's Coffee Shop", "Hudson Diner", "Olympia Diner"};
static const char* PIZZA_NAMES[] = {"Brookfield Pizza", "Sal's Slice", "Kent Ave Pizzeria", "Joe & Vinny's", "Famous Original Ray's"};
static const char* LOBBY_NAMES[] = {"Calloway Building", "Hudson Trust Tower", "Meridian Plaza", "Atlas Building",
                                    "One Penn West", "Sterling Tower"};

bool World::makeInterior(int bi, int type, Rng& rng) {
    if (interiorCount >= MAX_INTERIORS) return false;
    const Building& bd = buildings[bi];
    float bw = bd.maxX - bd.minX, bdepth = bd.maxZ - bd.minZ;
    const float wall = 0.3f;
    float W, D, H;
    switch (type) {
    case INT_DELI: W = rng.range(8.0f, 10.5f); D = rng.range(8.0f, 10.0f); H = 3.6f; break;
    case INT_DINER: W = rng.range(10.0f, 13.0f); D = rng.range(9.5f, 11.5f); H = 3.6f; break;
    case INT_LOBBY: W = rng.range(11.0f, 15.0f); D = rng.range(10.0f, 12.5f); H = 5.2f; break;
    case INT_PIZZA: W = rng.range(7.5f, 9.5f); D = rng.range(8.5f, 10.5f); H = 3.4f; break;
    case INT_COURT: W = 20.0f; D = 15.0f; H = 5.6f; break;
    case INT_HOSPITAL: W = 18.0f; D = 13.0f; H = 3.6f; break;
    default: W = 26.0f; D = 18.0f; H = 4.0f; break;
    }
    W = minf(W, bw - 1.0f);
    D = minf(D, bdepth - wall - 0.6f);
    if (W < 7.0f || D < 7.0f) return false;
    if (type == INT_COURT && (W < 19.0f || D < 14.0f)) return false;
    if (type == INT_HOSPITAL && (W < 17.0f || D < 12.0f)) return false;

    Interior& r = interiors[interiorCount];
    r.building = bi;
    r.type = type;
    r.width = W; r.depth = D; r.height = H;
    // Lobbies and the precinct sit in the middle of the frontage (under the canopy / at the steps).
    float offset = (type == INT_LOBBY || type == INT_PRECINCT || type == INT_COURT || type == INT_HOSPITAL) ? (bw - W) * 0.5f : rng.range(0.5f, bw - W - 0.5f);
    int side = streetSide(bd);
    if (side < 0) { r.across = Vec2(1, 0); r.inward = Vec2(0, 1); r.corner = Vec2(bd.minX + offset, bd.minZ + wall); }
    else { r.across = Vec2(-1, 0); r.inward = Vec2(0, -1); r.corner = Vec2(bd.maxX - offset, bd.maxZ - wall); }
    Vec2 far = r.toWorld(W, D);
    r.x0 = minf(r.corner.x, far.x); r.x1 = maxf(r.corner.x, far.x);
    r.z0 = minf(r.corner.z, far.z); r.z1 = maxf(r.corner.z, far.z);
    switch (type) {
    case INT_DELI: r.doorU = 1.8f; r.doorHalf = 0.7f; break;
    case INT_DINER: r.doorU = W - 2.2f; r.doorHalf = 0.75f; break;
    case INT_PIZZA: r.doorU = 1.6f; r.doorHalf = 0.7f; break;
    default: r.doorU = W * 0.5f; r.doorHalf = (type == INT_PRECINCT || type == INT_COURT || type == INT_HOSPITAL) ? 1.0f : 0.9f; break;
    }
    const char* nm = "Hudson City";
    if (type == INT_DELI) nm = DELI_NAMES[rng.next() % 8];
    else if (type == INT_DINER) nm = DINER_NAMES[rng.next() % 5];
    else if (type == INT_LOBBY) nm = LOBBY_NAMES[rng.next() % 6];
    else if (type == INT_PIZZA) nm = PIZZA_NAMES[rng.next() % 5];
    else if (type == INT_COURT) nm = "Criminal Court";
    else if (type == INT_HOSPITAL) nm = "Hudson General ER";
    else nm = "27th Precinct";
    strncpy(r.name, nm, sizeof(r.name) - 1);
    r.name[sizeof(r.name) - 1] = 0;
    r.propCount = 0;
    r.staffCount = 0;
    furnish(r, rng);
    buildingInterior[bi] = interiorCount;
    interiorCount++;
    return true;
}

static void addProp(Interior& r, int kind, bool solid, float u0, float u1, float d0, float d1, float h) {
    if (r.propCount >= Interior::MAX_PROPS) return;
    Prop& p = r.props[r.propCount++];
    p.kind = (uint8_t)kind; p.solid = solid;
    p.u0 = u0; p.u1 = u1; p.d0 = d0; p.d1 = d1; p.h = h;
}

static void addStaff(Interior& r, float u, float d, float faceU, float faceD, int pose) {
    if (r.staffCount >= 3) return;
    r.staffPos[r.staffCount] = r.toWorld(u, d);
    r.staffHeading[r.staffCount] = dirHeading(r.across * faceU + r.inward * faceD);
    r.staffPose[r.staffCount] = (uint8_t)pose;
    r.staffCount++;
}

void World::furnish(Interior& r, Rng& rng) {
    float W = r.width, D = r.depth;
    switch (r.type) {
    case INT_DELI: {
        addProp(r, PROP_COUNTER, true, W - 2.7f, W - 2.1f, 0.9f, 4.2f, 1.05f);
        addProp(r, PROP_WALL_RACK, true, W - 0.45f, W, 0.6f, 4.4f, 2.3f);
        for (float c = 1.6f; c < W - 3.3f; c += 2.0f)
            addProp(r, PROP_SHELF, true, c - 0.4f, c + 0.4f, 2.6f, D - 2.0f, 1.55f);
        addProp(r, PROP_FRIDGE, true, 0.2f, W - 2.9f, D - 0.75f, D, 2.1f);
        addProp(r, PROP_COFFEE, true, 0.0f, 0.65f, 0.6f, 2.0f, 0.95f);
        addStaff(r, W - 1.25f, 2.5f, -1, 0, 0);                         // clerk behind the counter
        if (rng.chance(0.7f)) addStaff(r, 2.6f, D - 1.4f, 0, 1, 0);      // customer at the coolers
        break;
    }
    case INT_DINER: {
        addProp(r, PROP_BACK_BAR, true, 0.4f, W - 0.4f, D - 0.65f, D, 1.7f);
        addProp(r, PROP_DINER_COUNTER, true, 1.6f, W - 1.0f, D - 2.9f, D - 2.25f, 1.05f);
        int booths = 0;
        for (float d = 1.2f; d + 1.9f < D - 3.7f; d += 2.15f, ++booths)
            addProp(r, PROP_BOOTH, true, 0.1f, 1.7f, d, d + 1.9f, 1.1f);
        addStaff(r, W * 0.45f, D - 1.45f, 0, -1, 0);                    // waitress behind the counter
        if (booths > 0) addStaff(r, 0.9f, 1.2f + 0.42f, 0, 1, 1);        // regular in the first booth
        addStaff(r, W * 0.7f, D - 3.45f, 0, 1, 1);                       // customer on a stool
        break;
    }
    case INT_LOBBY: {
        float dd = D * 0.42f;
        addProp(r, PROP_DESK, true, W * 0.5f - 1.7f, W * 0.5f + 1.7f, dd, dd + 0.75f, 1.1f);
        addProp(r, PROP_ELEVATORS, false, W * 0.5f - 3.3f, W * 0.5f + 3.3f, D - 0.12f, D, 3.0f);
        addProp(r, PROP_PLANTER, true, 0.3f, 1.3f, 0.5f, 1.5f, 0.9f);
        addProp(r, PROP_PLANTER, true, W - 1.3f, W - 0.3f, 0.5f, 1.5f, 0.9f);
        addProp(r, PROP_BENCH, true, 0.2f, 0.75f, D * 0.5f, D * 0.5f + 2.0f, 0.5f);
        addProp(r, PROP_BOARD, false, W - 0.06f, W, D * 0.3f, D * 0.3f + 1.4f, 2.0f);
        addStaff(r, W * 0.5f, dd + 1.35f, 0, -1, 0);                     // security guard
        break;
    }
    case INT_COURT: {
        // The well at the back: judge's bench, witness stand, jury box, counsel tables; the gallery in front
        float c = W * 0.5f;
        addProp(r, PROP_JUDGE, true, c - 3.0f, c + 3.0f, D - 2.6f, D - 1.8f, 1.2f);
        addProp(r, PROP_WITNESS, true, c + 3.4f, c + 5.0f, D - 3.4f, D - 3.25f, 1.1f);   // only its front panel is solid
        addProp(r, PROP_JURY, true, W - 3.4f, W - 0.3f, D - 8.2f, D - 3.6f, 1.0f);
        addProp(r, PROP_COUNSEL, true, c - 4.6f, c - 1.4f, D - 6.4f, D - 5.6f, 0.78f);
        addProp(r, PROP_COUNSEL, true, c + 1.4f, c + 4.6f, D - 6.4f, D - 5.6f, 0.78f);
        addProp(r, PROP_BAR, true, 0.4f, c - 1.0f, D - 8.2f, D - 8.0f, 0.95f);
        addProp(r, PROP_BAR, true, c + 1.0f, W - 3.6f, D - 8.2f, D - 8.0f, 0.95f);
        for (int k = 0; k < 3; ++k) {
            float d = 1.8f + k * 1.6f;
            addProp(r, PROP_PEW, true, 0.8f, c - 1.2f, d, d + 0.6f, 0.95f);
            addProp(r, PROP_PEW, true, c + 1.2f, W - 0.8f, d, d + 0.6f, 0.95f);
        }
        addProp(r, PROP_FLAGS, true, c - 4.8f, c - 4.1f, D - 1.4f, D - 0.7f, 2.8f);
        addProp(r, PROP_BOARD, false, c - 2.0f, c + 2.0f, D - 0.06f, D, 4.3f);   // the city seal over the bench
        witnessU = c + 4.2f; witnessD = D - 2.6f;
        addStaff(r, c, D - 1.2f, 0, -1, 0);                   // the judge, standing at the bench
        addStaff(r, W - 1.2f, D - 1.6f, -1, 0, 0);            // the court officer
        addStaff(r, c + 3.0f, D - 6.95f, 0, 1, 0);            // the defense attorney
        break;
    }
    case INT_HOSPITAL: {
        // Waiting chairs in front, the nurses' station in the middle, three curtained bays at the back
        float c = W * 0.5f;
        addProp(r, PROP_MUSTER, true, 0.8f, 4.6f, 1.6f, 3.2f, 0.9f);
        addProp(r, PROP_MUSTER, true, W - 4.6f, W - 0.8f, 1.6f, 3.2f, 0.9f);
        addProp(r, PROP_DESK, true, c - 2.2f, c + 2.2f, 5.0f, 5.8f, 1.1f);
        addProp(r, PROP_FRIDGE, true, 0.1f, 1.5f, 4.2f, 4.9f, 1.9f);          // vending machines
        addProp(r, PROP_BOARD, false, W - 0.06f, W, 4.0f, 6.0f, 1.9f);         // the triage board
        addProp(r, PROP_PLANTER, true, 0.3f, 1.2f, 0.4f, 1.3f, 0.9f);
        for (int k = 0; k < 3; ++k) {
            float u0 = 1.0f + k * (W - 2.0f) / 3.0f, u1 = u0 + (W - 2.0f) / 3.0f - 0.4f;
            addProp(r, PROP_BED, false, u0, u1, D - 3.4f, D - 0.1f, 2.3f);
            bedU[k] = (u0 + u1) * 0.5f; bedD[k] = D - 2.2f;
        }
        addStaff(r, c, 6.45f, 0, -1, 0);           // the triage nurse behind the station
        addStaff(r, c + 3.5f, D - 4.0f, -1, 0, 0); // the ER doctor, between the bays
        addStaff(r, 0.8f + 0.25f + 0.5f * 2, 1.6f + 0.35f, 0, 1, 1);   // somebody waiting with an ice pack (on a seat)
        break;
    }
    case INT_PIZZA: {
        addProp(r, PROP_COUNTER, true, W - 3.2f, W - 2.6f, 0.9f, D - 3.2f, 1.1f);   // slice counter with the glass case
        addProp(r, PROP_OVEN, true, W - 1.9f, W - 0.1f, 1.0f, D - 3.6f, 1.6f);
        int tables = 0;
        for (float d = 2.6f; d + 1.4f < D - 1.0f && tables < 3; d += 2.2f, ++tables)
            addProp(r, PROP_TABLE, true, 0.4f, 1.6f, d, d + 1.2f, 0.75f);
        addStaff(r, W - 2.05f, D * 0.45f, -1, 0, 0);                    // pizza man behind the counter
        if (tables > 0 && rng.chance(0.8f)) addStaff(r, 1.0f, 2.6f + 0.6f, 0, 1, 1);   // customer at a table
        break;
    }
    default: {   // the precinct: lobby in front, locker room, back corridor and holding cells behind
        // Lobby: waiting benches, the raised sergeant's desk, flags, the rank board.
        addProp(r, PROP_BENCH, true, 0.2f, 0.75f, 1.5f, 4.5f, 0.5f);
        addProp(r, PROP_BENCH, true, W - 0.75f, W - 0.2f, 1.5f, 4.5f, 0.5f);
        float dc = W * 0.5f;
        addProp(r, PROP_DESK, true, dc - 4.5f, dc + 4.5f, 6.0f, 7.2f, 1.3f);
        addProp(r, PROP_FLAGS, true, W - 2.0f, W - 1.3f, 7.8f, 8.5f, 2.6f);
        addProp(r, PROP_RANK_BOARD, false, 0.0f, 0.06f, 5.0f, 8.6f, 2.3f);
        // Back wall of the lobby, with a way through at each end of the desk
        const float bw0 = 9.2f, bw1 = 9.4f;
        addProp(r, PROP_PARTITION, true, 0.0f, dc - 5.0f, bw0, bw1, r.height);
        addProp(r, PROP_PARTITION, true, dc - 3.4f, dc + 3.4f, bw0, bw1, r.height);
        addProp(r, PROP_PARTITION, true, dc + 5.0f, W, bw0, bw1, r.height);
        addProp(r, PROP_BOARD, false, dc - 2.5f, dc + 2.5f, bw0, bw0 + 0.06f, 2.6f);   // city seal over the desk
        // Locker room on the left (door from the back corridor)
        float lw = dc - 5.0f;
        addProp(r, PROP_PARTITION, true, lw - 0.2f, lw, bw1, bw1 + 0.8f, r.height);
        addProp(r, PROP_PARTITION, true, lw - 0.2f, lw, bw1 + 2.2f, D, r.height);
        addProp(r, PROP_LOCKERS, true, 0.0f, 0.55f, bw1 + 0.6f, D - 0.6f, 2.0f);
        addProp(r, PROP_LOCKERS, true, 1.0f, lw - 0.8f, D - 0.55f, D, 2.0f);
        addProp(r, PROP_BENCH, true, 2.8f, 3.35f, bw1 + 2.6f, bw1 + 6.0f, 0.5f);
        // Two holding cells along the right wall, bars facing the corridor
        float bu = W - 4.4f, mid = (bw1 + D) * 0.5f;
        float cd[2][2] = {{bw1, mid - 0.1f}, {mid + 0.1f, D}};
        for (int c = 0; c < CELLS; ++c) {
            float a = cd[c][0], b = cd[c][1];
            HoldingCell& h = cells[c];
            h.barsU = bu; h.d0 = a + 0.6f; h.d1 = a + 1.8f;
            h.benchU = W - 0.55f; h.benchD = (a + b) * 0.5f + 0.6f;
            addProp(r, PROP_CELL_BARS, true, bu - 0.1f, bu + 0.1f, a, h.d0, r.height);
            addProp(r, PROP_CELL_BARS, true, bu - 0.1f, bu + 0.1f, h.d1, b, r.height);
        }
        addProp(r, PROP_PARTITION, true, bu + 0.1f, W, mid - 0.1f, mid + 0.1f, r.height);
        addProp(r, PROP_BOOKING, true, bu - 3.6f, bu - 2.8f, D - 2.6f, D, 1.0f);
        // Interview room at the back of the corridor (door in the middle of its front wall)
        float i0 = dc - 2.5f, i1 = dc + 2.5f, id0 = D - 4.6f;
        addProp(r, PROP_PARTITION, true, i0 - 0.2f, i0, id0, D, r.height);
        addProp(r, PROP_PARTITION, true, i1, i1 + 0.2f, id0, D, r.height);
        addProp(r, PROP_PARTITION, true, i0 - 0.2f, dc - 0.6f, id0 - 0.2f, id0, r.height);
        addProp(r, PROP_PARTITION, true, dc + 0.6f, i1 + 0.2f, id0 - 0.2f, id0, r.height);
        addProp(r, PROP_INTERVIEW, true, dc - 0.7f, dc + 0.7f, D - 2.6f, D - 1.8f, 0.76f);
        interviewU = dc; interviewD = D - 3.2f;
        // Property & evidence: a caged window on the outside of the interview room's right wall
        addProp(r, PROP_EVIDENCE, true, i1 + 0.2f, i1 + 0.45f, id0 + 0.6f, D - 0.8f, 2.4f);
        evidenceU = i1 + 1.1f; evidenceD = (id0 + D) * 0.5f - 0.1f;
        // Roll call: chairs in two blocks with an aisle, the podium against the lobby's back wall
        addProp(r, PROP_PODIUM, true, dc - 0.4f, dc + 0.4f, bw1 + 0.95f, bw1 + 1.45f, 1.15f);   // the lieutenant stands behind it
        addProp(r, PROP_MUSTER, true, dc - 3.6f, dc - 0.8f, bw1 + 2.2f, bw1 + 3.6f, 0.9f);
        addProp(r, PROP_MUSTER, true, dc + 0.8f, dc + 3.6f, bw1 + 2.2f, bw1 + 3.6f, 0.9f);
        podiumU = dc; podiumD = bw1 + 0.45f;
        deskU = dc; deskD = 5.2f;
        rankBoardU = 0.9f; rankBoardD = 6.8f;
        lockerU = 1.1f; lockerD = bw1 + 4.3f;
        addStaff(r, dc, 8.2f, 0, -1, 0);                                 // desk sergeant, up on the platform
        addStaff(r, bu - 2.2f, D - 1.3f, -1, 0, 0);                      // officer at the booking station
        addStaff(r, 3.4f, bw1 + 4.0f, 1, 0, 1);                          // officer on the locker room bench
        break;
    }
    }
}

// Buildings for one block. Neighborhoods: Midtown towers, pre-war apartments around the
// park, warehouses by the Hudson, low brick walk-ups and rowhouses in Brookfield.
void World::buildBlock(Rng& rng, int a, int s, const Vec2& center) {
    const float inset = ROAD_HALF + SIDEWALK;
    float bx0 = avenueX(a) + inset, bx1 = avenueX(a + 1) - inset;
    float bz0 = streetZ(s) + inset, bz1 = streetZ(s + 1) - inset;
    bool borough = blockType(a, s) == BLOCK_BOROUGH;
    bool northport = borough && boroughOf(s) == 2;

    if (a == parkBlockA && s == parkBlockS) {
        // Small park: trees, no buildings.
        for (int i = 0; i < 26; ++i) addTree(Vec2(rng.range(bx0 + 4, bx1 - 4), rng.range(bz0 + 4, bz1 - 4)), rng.range(0.8f, 1.3f));
        return;
    }
    float midZ = (bz0 + bz1) * 0.5f;
    if (a == precinctBlockA && s == precinctBlockS) {
        // Precinct: a wide, low building on the north half facing the street.
        float px0 = bx0 + 30.0f, px1 = bx0 + 90.0f;
        addBuilding(px0, bz0, px1, midZ - 2.0f, 16.0f, STYLE_PRECINCT, rng.next());
        // The precinct lot where the brick building would be: two bays for cruisers and a paint bay
        lot.x0 = bx0; lot.x1 = px0 - 1.0f; lot.z0 = bz0; lot.z1 = midZ;
        lot.gate0 = lot.x0 + 9.0f; lot.gate1 = lot.x0 + 17.0f;
        lot.heading = 0.0f;   // facing north, toward the gate
        lot.bay[0] = Vec2(lot.x0 + 4.5f, lot.z1 - 6.0f);
        lot.bay[1] = Vec2(lot.x0 + 9.0f, lot.z1 - 6.0f);
        lot.bay[2] = Vec2(lot.x0 + 13.5f, lot.z1 - 6.0f);
        lot.paint = Vec2(lot.x1 - 6.0f, lot.z1 - 7.0f);
        // The street in front: the eastbound lane runs along this side
        lot.laneFrom = Node{a, s}; lot.laneTo = Node{a + 1, s};
        lot.laneZ = streetZ(s) + LANE_OFFSET;
        lot.valid = true;
        addBuilding(px1 + 1.0f, bz0, bx1, midZ, 34.0f, STYLE_CONCRETE, rng.next());
        addBuilding(bx0, midZ + 1.0f, bx1, bz1, 45.0f, STYLE_OFFICE, rng.next());
        precinctDrop = Vec2((px0 + px1) * 0.5f, streetZ(s) + CURB_OFFSET);
        spawnPos = Vec2(px0 - 6.0f, streetZ(s) + LANE_OFFSET);
        spawnHeading = PI * 0.5f;  // facing east
        return;
    }
    // Northport, one block in from the river: the impound yard takes the west end of the north row
    bool yardHere = northport && !yard.valid && a == RIVER_COL + 2 && s == NORTH_S0 + 1;
    if (yardHere) {
        Yard& y = yard;
        y.x0 = bx0; y.x1 = bx0 + 46.0f; y.z0 = bz0; y.z1 = midZ - 0.5f;
        y.gate0 = y.x0 + 8.0f; y.gate1 = y.x0 + 16.0f;
        for (int k = 0; k < 8; ++k)   // two rows of four, noses toward the middle aisle
            y.slot[k] = Vec2(y.x0 + 22.0f + (k % 4) * 5.5f, k < 4 ? y.z0 + 6.0f : y.z1 - 5.0f);
        y.office = Vec2(y.x0 + 4.5f, y.z1 - 4.5f);
        y.clerk = Vec2(y.x0 + 4.5f, y.z1 - 8.2f);
        y.valid = true;
        addSolid(y.x0 + 1.5f, y.z1 - 7.0f, y.x0 + 7.5f, y.z1 - 1.0f);   // the office trailer
    }
    bool byPark = s >= PARK_S0 - 1 && s <= PARK_S1 && a >= PARK_A0 - 2 && a <= PARK_A1 + 1;
    bool waterfront = a == 0;
    // Two rows of lots (north half and south half), random widths.
    for (int row = 0; row < 2; ++row) {
        float z0 = row == 0 ? bz0 : midZ + 0.5f;
        float z1 = row == 0 ? midZ - 0.5f : bz1;
        float x = (yardHere && row == 0) ? yard.x1 + 1.0f : bx0;
        while (x < bx1 - 6.0f) {
            float w = northport ? rng.range(18.0f, 36.0f) : (borough ? rng.range(10.0f, 22.0f) : rng.range(16.0f, 34.0f));
            if (bx1 - (x + w) < (borough ? 9.0f : 14.0f)) w = bx1 - x;   // absorb a too-small leftover
            Vec2 c((x + x + w) * 0.5f, (z0 + z1) * 0.5f);
            float dist = (c - center).len();
            float tall = clampf(1.0f - dist / 620.0f, 0.0f, 1.0f);
            int style;
            float h;
            float r = rng.unit();
            if (northport) {
                // Old warehouses and factories, with new glass towers along the waterfront
                bool front = a == RIVER_COL + 1;
                if (front && r < 0.45f) { style = STYLE_OFFICE; h = rng.range(55.0f, 120.0f); }
                else if (r < 0.6f) { style = STYLE_CONCRETE; h = rng.range(9.0f, 20.0f); }
                else { style = STYLE_BRICK; h = rng.range(10.0f, 22.0f); }
            } else if (borough) {
                style = r < 0.75f ? STYLE_BRICK : STYLE_CONCRETE;
                h = style == STYLE_BRICK ? rng.range(9.0f, 16.0f) : rng.range(8.0f, 14.0f);
            } else if (waterfront) {
                style = r < 0.55f ? STYLE_CONCRETE : STYLE_BRICK;
                h = rng.range(10.0f, 24.0f);
            } else if (byPark) {
                // Pre-war apartment houses facing the park
                style = r < 0.5f ? STYLE_CONCRETE : (r < 0.85f ? STYLE_BRICK : STYLE_OFFICE);
                h = style == STYLE_CONCRETE ? rng.range(38.0f, 58.0f) : (style == STYLE_BRICK ? rng.range(18.0f, 30.0f) : rng.range(60.0f, 110.0f));
            } else {
                if (r < 0.25f + tall * 0.5f) style = STYLE_OFFICE;
                else if (r < 0.7f) style = STYLE_BRICK;
                else style = STYLE_CONCRETE;
                if (style == STYLE_OFFICE) h = rng.range(40.0f, 70.0f) + tall * rng.range(30.0f, 110.0f);
                else if (style == STYLE_BRICK) h = rng.range(14.0f, 26.0f);
                else h = rng.range(22.0f, 48.0f);
            }
            // Slight setback from the sidewalk on some lots for variety.
            float setback = rng.chance(0.2f) ? 1.5f : 0.0f;
            float zz0 = row == 0 ? z0 + setback : z0;
            float zz1 = row == 1 ? z1 - setback : z1;
            addBuilding(x, zz0, x + w - 0.4f, zz1, h, style, rng.next());
            x += w;
        }
    }
}

// Central Park: a stone wall with entrances, a loop drive, the lake, rock outcrops,
// meadows and about a thousand trees.
void World::buildCentralPark(Rng& rng) {
    const float inset = ROAD_HALF + SIDEWALK;
    float x0 = avenueX(PARK_A0) + inset, x1 = avenueX(PARK_A1) - inset;
    float z0 = streetZ(PARK_S0) + inset, z1 = streetZ(PARK_S1) - inset;
    float tz = streetZ(TRANSVERSE_S);
    float tz0 = tz - inset, tz1 = tz + inset;   // the transverse road with its sidewalks
    // The loop drive: a rounded rectangle with a gentle wiggle, south half and north half joined across the transverse
    float mx = (x0 + x1) * 0.5f, mz = (z0 + z1) * 0.5f;
    float rx = (x1 - x0) * 0.5f - 42.0f, rz = (z1 - z0) * 0.5f - 40.0f;
    for (int i = 0; i < DRIVE_POINTS; ++i) {
        float t = TWO_PI * i / DRIVE_POINTS;
        float c = cosf(t), sn = sinf(t);
        // superellipse (squarish) plus wiggle
        float k = 0.25f;
        float px = (c >= 0 ? 1.0f : -1.0f) * powf(absf(c), k * 2.0f) * rx;
        float pz = (sn >= 0 ? 1.0f : -1.0f) * powf(absf(sn), k * 2.0f) * rz;
        px += sinf(t * 5.0f + 1.3f) * 9.0f;
        pz += cosf(t * 4.0f + 0.4f) * 7.0f;
        parkDrive[i] = Vec2(mx + px, mz + pz);
    }
    // The lake, in the north part
    lakeCenter = Vec2(mx - 30.0f, (tz1 + z1) * 0.5f + 10.0f);
    lakeRx = 95.0f; lakeRz = 62.0f;
    // Rock outcrops
    for (int i = 0; i < 400 && rockCount < 30; ++i) {
        Vec2 p(rng.range(x0 + 20, x1 - 20), rng.range(z0 + 20, z1 - 20));
        if (absf(p.z - tz) < inset + 12.0f) continue;
        Vec2 dl((p.x - lakeCenter.x) / (lakeRx + 15.0f), (p.z - lakeCenter.z) / (lakeRz + 15.0f));
        if (dl.len() < 1.0f) continue;
        bool nearDrive = false;
        for (int k = 0; k < DRIVE_POINTS && !nearDrive; ++k) if ((parkDrive[k] - p).len() < 22.0f) nearDrive = true;
        if (nearDrive) continue;
        Rock& r = rocks[rockCount++];
        r.pos = p; r.radius = rng.range(3.0f, 8.0f); r.height = rng.range(1.2f, 3.5f); r.seed = rng.next();
    }
    // Footpaths: from every gate in the wall to the nearest point of the loop drive, with a bend
    pathCount = 0;
    benchCount = 0;
    const float gapW = 6.0f;
    {
        Vec2 gates[48];
        int gateCount = 0;
        for (int a = PARK_A0 + 1; a < PARK_A1; ++a) {
            gates[gateCount++] = Vec2(avenueX(a), z0 + 2.0f);
            gates[gateCount++] = Vec2(avenueX(a), z1 - 2.0f);
            gates[gateCount++] = Vec2(avenueX(a), tz0 - 2.0f);
            gates[gateCount++] = Vec2(avenueX(a), tz1 + 2.0f);
        }
        for (int st = PARK_S0 + 1; st < PARK_S1 && gateCount < 46; st += 2) {
            if (absf(streetZ(st) - tz) < inset + 8.0f) continue;
            gates[gateCount++] = Vec2(x0 + 2.0f, streetZ(st));
            gates[gateCount++] = Vec2(x1 - 2.0f, streetZ(st));
        }
        for (int g = 0; g < gateCount && pathCount + 2 <= MAX_PATH_SEGS; ++g) {
            Vec2 best = parkDrive[0];
            float bd = 1e30f;
            for (int k = 0; k < DRIVE_POINTS; ++k) {
                // stay on the same side of the transverse road
                if ((parkDrive[k].z < tz) != (gates[g].z < tz)) continue;
                float d = (parkDrive[k] - gates[g]).len();
                if (d < bd) { bd = d; best = parkDrive[k]; }
            }
            if (bd > 1e29f) continue;
            Vec2 mid = (gates[g] + best) * 0.5f + (best - gates[g]).normalized().right() * rng.range(-14.0f, 14.0f);
            paths[pathCount].a = gates[g]; paths[pathCount].b = mid; pathCount++;
            paths[pathCount].a = mid; paths[pathCount].b = best; pathCount++;
        }
    }
    (void)gapW;

    // Trees everywhere except the drive, the paths, the lake, the meadow and the rocks
    float lawnX0 = mx + 10.0f, lawnX1 = x1 - 60.0f, lawnZ0 = z0 + 70.0f, lawnZ1 = tz0 - 50.0f;   // the Great Lawn
    for (int i = 0; i < 9000 && treeCount < 1300; ++i) {
        Vec2 p(rng.range(x0 + 6, x1 - 6), rng.range(z0 + 6, z1 - 6));
        if (p.z > tz0 - 4.0f && p.z < tz1 + 4.0f) continue;
        if (p.x > lawnX0 && p.x < lawnX1 && p.z > lawnZ0 && p.z < lawnZ1) continue;
        Vec2 dl((p.x - lakeCenter.x) / (lakeRx + 6.0f), (p.z - lakeCenter.z) / (lakeRz + 6.0f));
        if (dl.len() < 1.0f) continue;
        bool blocked = false;
        for (int k = 0; k < DRIVE_POINTS && !blocked; ++k) {
            Vec2 a = parkDrive[k], b = parkDrive[(k + 1) % DRIVE_POINTS];
            Vec2 ab = b - a;
            float t = clampf((p - a).dot(ab) / ab.dot(ab), 0.0f, 1.0f);
            if ((a + ab * t - p).len() < 9.0f) blocked = true;
        }
        for (int k = 0; k < rockCount && !blocked; ++k) if ((rocks[k].pos - p).len() < rocks[k].radius + 3.0f) blocked = true;
        if (!blocked && nearPath(p, 5.0f)) blocked = true;
        // keep the drive's gates and the paths into the park clear
        if (absf(p.x - avenueX(5)) < 8.0f && p.z < z0 + 45.0f) blocked = true;
        if (absf(p.x - avenueX(6)) < 8.0f && p.z > z1 - 45.0f) blocked = true;
        if (blocked) continue;
        // clumps: accept more often near other trees
        if (rng.chance(0.35f)) continue;
        addTree(p, rng.range(0.9f, 1.5f));
    }
    // Low stone wall around the park and along the transverse, with gaps for entrances
    const float t = 0.5f, gap = 6.0f;
    auto wallX = [&](float xa, float xb, float z) {   // wall along x at z, gaps at the avenue lines inside
        float x = xa;
        while (x < xb) {
            float next = xb;
            for (int a = PARK_A0 + 1; a < PARK_A1; ++a) { float g = avenueX(a); if (g - gap > x + 1.0f && g - gap < next) next = g - gap; }
            addSolid(x, z - t * 0.5f, next, z + t * 0.5f, true);
            x = next + gap * 2.0f;
        }
    };
    auto wallZ = [&](float za, float zb, float x) {   // wall along z at x, a gap at every other street end
        float z = za;
        while (z < zb) {
            float next = zb;
            for (int s = PARK_S0 + 1; s < PARK_S1; s += 2) { float g = streetZ(s); if (g - gap > z + 1.0f && g - gap < next) next = g - gap; }
            addSolid(x - t * 0.5f, z, x + t * 0.5f, next, true);
            z = next + gap * 2.0f;
        }
    };
    parkWallStart = solidCount;
    wallX(x0, x1, z0); wallX(x0, x1, z1);
    wallX(x0, x1, tz0); wallX(x0, x1, tz1);
    wallZ(z0, tz0, x0); wallZ(tz1, z1, x0); wallZ(z0, tz0, x1); wallZ(tz1, z1, x1);
    parkWallEnd = solidCount;
    // Benches along the paths and the drive (low obstacles), lamps along the paths
    for (int i = 0; i < pathCount; ++i) {
        Vec2 a = paths[i].a, b = paths[i].b;
        Vec2 d = (b - a).normalized(), side = d.right();
        float len = (b - a).len();
        for (float u = 14.0f; u < len - 8.0f && benchCount < MAX_BENCHES; u += 28.0f) {
            float sgn = ((int)(u / 28.0f) + i) % 2 ? 1.0f : -1.0f;
            Vec2 p = a + d * u + side * (sgn * 2.6f);
            benches[benchCount].pos = p;
            benches[benchCount].heading = dirHeading(side * -sgn);
            benchCount++;
            if (lampCount < MAX_LAMPS && rng.chance(0.5f)) {
                LampPost& l = lamps[lampCount++];
                l.pos = a + d * (u + 9.0f) - side * (sgn * 2.2f);
                l.heading = dirHeading(side * sgn);
            }
        }
    }
    for (int k = 1; k < DRIVE_POINTS && benchCount < MAX_BENCHES; k += 3) {
        Vec2 a = parkDrive[k], b = parkDrive[(k + 1) % DRIVE_POINTS];
        Vec2 side = (b - a).normalized().right();
        benches[benchCount].pos = (a + b) * 0.5f - side * 6.0f;
        benches[benchCount].heading = dirHeading(side);
        benchCount++;
    }
    for (int i = 0; i < benchCount; ++i) {
        Vec2 f = headingDir(benches[i].heading), r = f.right();
        Vec2 c0 = benches[i].pos - r * 0.9f - f * 0.3f, c1 = benches[i].pos + r * 0.9f + f * 0.3f;
        addSolid(minf(c0.x, c1.x), minf(c0.z, c1.z), maxf(c0.x, c1.x), maxf(c0.z, c1.z), true);
    }
    // Lamps along the drive
    for (int k = 0; k < DRIVE_POINTS; k += 2) {
        if (lampCount >= MAX_LAMPS) break;
        Vec2 a = parkDrive[k], b = parkDrive[(k + 1) % DRIVE_POINTS];
        Vec2 side = (b - a).normalized().right();
        LampPost& l = lamps[lampCount++];
        l.pos = a + side * 5.5f;
        l.heading = dirHeading(side * -1.0f);
    }
}

// Collision along the rivers: the water is a no-go zone (low, so you can see across it).
void World::buildWaterEdges() {
    float edge = ROAD_HALF + SIDEWALK + 2.0f;
    float rx0 = avenueX(RIVER_COL) + edge, rx1 = avenueX(RIVER_COL + 1) - edge;
    float b1 = streetZ(BRIDGE_S), b2 = streetZ(BRIDGE2_S);
    addSolid(rx0, minZ() - 60.0f, rx1, b1 - BRIDGE_HALF, true);
    addSolid(rx0, b1 + BRIDGE_HALF, rx1, b2 - BRIDGE_HALF, true);
    addSolid(rx0, b2 + BRIDGE_HALF, rx1, maxZ() + 60.0f, true);
    // The bay around the two boroughs
    float rb0 = avenueX(RIVER_COL + 1) - edge;
    addSolid(rb0, minZ() - 60.0f, maxX() + 60.0f, streetZ(BORO_S0) - edge, true);
    addSolid(rb0, streetZ(BORO_S1) + edge, maxX() + 60.0f, streetZ(NORTH_S0) - edge, true);
    addSolid(rb0, streetZ(NORTH_S1) + edge, maxX() + 60.0f, maxZ() + 60.0f, true);
}

void World::generate(uint32_t seed) {
    Rng rng(seed);
    buildingCount = 0; treeCount = 0; lampCount = 0; ventCount = 0;
    interiorCount = 0; precinctInterior = -1; courtInterior = -1; courtBuilding = -1; hospitalBuilding = -1; hospitalInterior = -1; yard.valid = false; solidCount = 0; lot.valid = false;
    const float inset = ROAD_HALF + SIDEWALK;

    // Midtown center: buildings get taller near here (around Times Square / 6th Ave).
    Vec2 center(avenueX(5), streetZ(8));
    rockCount = 0;
    for (int a = 0; a < AVENUES - 1; ++a)
        for (int s = 0; s < STREETS - 1; ++s) {
            BlockType t = blockType(a, s);
            if (t == BLOCK_CITY || t == BLOCK_BOROUGH) buildBlock(rng, a, s, center);
        }
    buildCentralPark(rng);

    // ---- Enterable rooms: the precinct lobby, then about every other block gets a shop or a lobby.
    for (int i = 0; i < MAX_BUILDINGS; ++i) buildingInterior[i] = -1;
    for (int i = 0; i < buildingCount; ++i)
        if (buildings[i].style == STYLE_PRECINCT && makeInterior(i, INT_PRECINCT, rng)) { precinctInterior = interiorCount - 1; break; }
    // The courthouse: a wide Manhattan building a few blocks from the precinct
    if (precinctInterior >= 0) {
        Vec2 pc = interiors[precinctInterior].doorPos();
        int best = -1;
        float bestD = 1e9f;
        for (int i = 0; i < buildingCount; ++i) {
            const Building& b = buildings[i];
            if (b.style != STYLE_OFFICE && b.style != STYLE_CONCRETE) continue;
            if (b.maxX - b.minX < 23.0f || b.maxZ - b.minZ < 17.5f || buildingInterior[i] >= 0) continue;
            Vec2 c((b.minX + b.maxX) * 0.5f, (b.minZ + b.maxZ) * 0.5f);
            float d = (c - pc).len();
            if (d < 250.0f || c.x > avenueX(RIVER_COL)) continue;
            if (absf(d - 450.0f) < bestD) { bestD = absf(d - 450.0f); best = i; }
        }
        if (best >= 0 && makeInterior(best, INT_COURT, rng)) { courtInterior = interiorCount - 1; courtBuilding = best; }
        // Hudson General: a big building ~700 m away, fronting a cross street
        best = -1;
        bestD = 1e9f;
        Vec2 bestDoor, bestOut;
        for (int i = 0; i < buildingCount; ++i) {
            const Building& b = buildings[i];
            if (b.style != STYLE_OFFICE && b.style != STYLE_CONCRETE) continue;
            if (i == courtBuilding || buildingInterior[i] >= 0 || b.maxX - b.minX < 22.0f) continue;
            Vec2 c((b.minX + b.maxX) * 0.5f, (b.minZ + b.maxZ) * 0.5f);
            float d = (c - pc).len();
            if (d < 400.0f || c.x > avenueX(RIVER_COL)) continue;
            // The face the room would open on (the street side), if it sits right on the sidewalk
            if (b.maxZ - b.minZ < 13.4f) continue;
            int s0 = (int)floorf(c.z / STREET_SPACING);
            if (s0 < 0 || s0 + 1 >= STREETS) continue;
            bool north = streetSide(b) < 0;
            float gap = north ? b.minZ - (streetZ(s0) + ROAD_HALF) : (streetZ(s0 + 1) - ROAD_HALF) - b.maxZ;
            if (gap > SIDEWALK + 1.0f || gap < 0.0f) continue;
            Vec2 out = north ? Vec2(0.0f, -1.0f) : Vec2(0.0f, 1.0f);
            Vec2 door(c.x, north ? b.minZ : b.maxZ);
            if ((door - interiors[courtInterior >= 0 ? courtInterior : precinctInterior].doorPos()).len() < 60.0f) continue;
            if (absf(d - 700.0f) < bestD) { bestD = absf(d - 700.0f); best = i; bestDoor = door; bestOut = out; }
        }
        if (best >= 0 && makeInterior(best, INT_HOSPITAL, rng)) {
            hospitalInterior = interiorCount - 1;
            const Interior& er = interiors[hospitalInterior];
            hospitalBuilding = best;
            hospitalDoor = er.doorPos() + er.inward * -0.3f;   // on the building face
            hospitalOut = er.inward * -1.0f;
            bestDoor = hospitalDoor; bestOut = hospitalOut;
            int s = (int)floorf((bestDoor.z + bestOut.z * 5.0f) / STREET_SPACING + 0.5f);   // the street it faces
            hospitalCurb = Vec2(bestDoor.x + 9.0f, streetZ(s) - bestOut.z * CURB_OFFSET);
        }
    }
    // Visit the blocks in a shuffled order so the rooms spread over the whole map
    static int order[(AVENUES - 1) * (STREETS - 1)];
    int blocks = 0;
    for (int a = 0; a < AVENUES - 1; ++a)
        for (int s = 0; s < STREETS - 1; ++s)
            if (walkableBlock(a, s)) order[blocks++] = a * STREETS + s;
    for (int i = blocks - 1; i > 0; --i) { int j = (int)(rng.next() % (uint32_t)(i + 1)); int t = order[i]; order[i] = order[j]; order[j] = t; }
    for (int k = 0; k < blocks && interiorCount < MAX_INTERIORS; ++k) {
        int a = order[k] / STREETS, s = order[k] % STREETS;
        bool borough = blockType(a, s) == BLOCK_BOROUGH;
        if (!rng.chance(borough ? 0.8f : 0.45f)) continue;
        float bx0 = avenueX(a), bx1 = avenueX(a + 1), bz0 = streetZ(s), bz1 = streetZ(s + 1);
        int cand[32], n = 0;
        for (int i = 0; i < buildingCount && n < 32; ++i) {
            const Building& b = buildings[i];
            if (b.minX < bx0 || b.maxX > bx1 || b.minZ < bz0 || b.maxZ > bz1) continue;
            if (b.style == STYLE_PRECINCT || isBrownstone(b) || buildingInterior[i] >= 0) continue;
            if (b.maxX - b.minX < (borough ? 9.0f : 12.0f) || b.maxZ - b.minZ < 11.0f) continue;
            cand[n++] = i;
        }
        if (n == 0) continue;
        int bi = cand[rng.next() % n];
        int type;
        if (borough) type = rng.chance(0.6f) ? INT_PIZZA : INT_DELI;
        else if (buildings[bi].style == STYLE_OFFICE) type = INT_LOBBY;
        else { float r = rng.unit(); type = r < 0.5f ? INT_DELI : (r < 0.8f ? INT_DINER : INT_PIZZA); }
        makeInterior(bi, type, rng);
    }

    // ---- Collision: plain buildings are one box; buildings with a room are split around it.
    const float wall = 0.3f;
    for (int i = 0; i < buildingCount; ++i) {
        const Building& b = buildings[i];
        int ri = buildingInterior[i];
        if (ri < 0) { addSolid(b.minX, b.minZ, b.maxX, b.maxZ); continue; }
        const Interior& r = interiors[ri];
        addSolid(b.minX, b.minZ, r.x0, b.maxZ);              // left of the room
        addSolid(r.x1, b.minZ, b.maxX, b.maxZ);              // right of the room
        Vec2 door = r.doorPos();
        float g0 = door.x - r.doorHalf, g1 = door.x + r.doorHalf;
        if (r.inward.z > 0) {
            addSolid(r.x0, r.z1, r.x1, b.maxZ);              // behind the room
            addSolid(r.x0, b.minZ, g0, r.z0);                // facade wall, left and right of the door
            addSolid(g1, b.minZ, r.x1, r.z0);
        } else {
            addSolid(r.x0, b.minZ, r.x1, r.z0);
            addSolid(r.x0, r.z1, g0, b.maxZ);
            addSolid(g1, r.z1, r.x1, b.maxZ);
        }
        (void)wall;
        for (int k = 0; k < r.propCount; ++k) {
            const Prop& p = r.props[k];
            if (!p.solid) continue;
            Vec2 a = r.toWorld(p.u0, p.d0), c = r.toWorld(p.u1, p.d1);
            addSolid(minf(a.x, c.x), minf(a.z, c.z), maxf(a.x, c.x), maxf(a.z, c.z), p.h < 1.6f);
        }
    }

    // The precinct lot's chain-link fence, open at the gate
    if (lot.valid) {
        const float t = 0.08f;
        addSolid(lot.x0, lot.z0, lot.gate0, lot.z0 + t);
        addSolid(lot.gate1, lot.z0, lot.x1, lot.z0 + t);
        addSolid(lot.x0, lot.z1 - t, lot.x1, lot.z1);
        addSolid(lot.x0, lot.z0, lot.x0 + t, lot.z1);
        addSolid(lot.x1 - t, lot.z0, lot.x1, lot.z1);
    }
    parkTreeCount = treeCount;
    // Street trees along the cross streets (not on the bridge, not in front of the precinct)
    for (int st = 0; st < STREETS; ++st)
        for (int a = 0; a < AVENUES - 1; ++a) {
            Node n0 = {a, st}, n1 = {a + 1, st};
            if (!linkExists(n0, n1) || a == RIVER_COL) continue;
            for (int side = -1; side <= 1; side += 2) {
                if (st == precinctBlockS && side > 0 && a == precinctBlockA) continue;
                for (float x = avenueX(a) + inset + 6.0f; x < avenueX(a + 1) - inset - 6.0f; x += 26.0f) {
                    if (treeCount >= MAX_TREES) break;
                    if (rng.chance(0.3f)) continue;
                    addTree(Vec2(x + rng.range(-3.0f, 3.0f), streetZ(st) + side * (ROAD_HALF + 1.3f)), rng.range(0.85f, 1.15f));
                }
            }
        }
    // Steam stacks over manholes near some Manhattan intersections
    for (int a = 0; a <= RIVER_COL && ventCount < MAX_VENTS; ++a)
        for (int st = 0; st < STREETS && ventCount < MAX_VENTS; ++st) {
            Node n = {a, st};
            if (!validNode(n) || !rng.chance(0.12f)) continue;
            bool onAvenue = rng.chance(0.5f);
            float d = rng.range(ROAD_HALF + 10.0f, ROAD_HALF + 25.0f) * (rng.chance(0.5f) ? 1.0f : -1.0f);
            Vec2 p = onAvenue ? Vec2(avenueX(a), streetZ(st) + d) : Vec2(avenueX(a) + d * 2.0f, streetZ(st));   // on the center line, between the lanes
            if (p.x < minX() + 3 || p.x > maxX() - 3 || p.z < minZ() + 3 || p.z > maxZ() - 3) continue;
            if (!onRoad(p) || onBridge(p) || inPark(p)) continue;
            steamVents[ventCount++] = p;
        }

    // ---- Subway stations under four avenues
    {
        struct Want { const char* name; int a, s; } want[MAX_STATIONS] = {
            {"49 St - 7 Av", 5, 8}, {"45 St - 10 Av", 2, 4}, {"Lexington Av - 59 St", 9, 18}, {"Kent Av - N 4 St", RIVER_COL + 2, BORO_S0 + 3}};
        stationCount = 0;
        for (int i = 0; i < MAX_STATIONS; ++i) {
            const Want& w = want[i];
            Node n0 = {w.a, w.s}, n1 = {w.a, w.s + 1};
            if (!linkExists(n0, n1) || !walkableBlock(w.a - 1, w.s) || !walkableBlock(w.a, w.s)) continue;
            SubwayStation& st = stations[stationCount++];
            snprintf(st.name, sizeof(st.name), "%s", w.name);
            st.a = w.a; st.s = w.s;
            st.x = avenueX(w.a);
            st.z0 = streetZ(w.s) + ROAD_HALF + SIDEWALK;
            st.z1 = streetZ(w.s + 1) - ROAD_HALF - SIDEWALK;
        }
        // Railings around each stairway on the sidewalk (open at the top end)
        for (int st = 0; st < stationCount; ++st)
            for (int i = 0; i < 2; ++i) {
                Vec2 t = stairTop(st, i), d = stairDir(st, i);
                float za = t.z, zb = t.z + d.z * STAIR_LEN;
                float lo = minf(za, zb), hi = maxf(za, zb);
                addSolid(t.x - STAIR_HALF - 0.08f, lo, t.x - STAIR_HALF, hi, true);
                addSolid(t.x + STAIR_HALF, lo, t.x + STAIR_HALF + 0.08f, hi, true);
                float zbk = d.z > 0 ? hi : lo;
                addSolid(t.x - STAIR_HALF - 0.08f, zbk - 0.04f, t.x + STAIR_HALF + 0.08f, zbk + 0.04f, true);
            }
    }

    // Lamp posts along every existing road link, both sides, skipping the intersections.
    for (int a = 0; a < AVENUES; ++a)
        for (int st = 0; st < STREETS - 1; ++st) {
            Node n0 = {a, st}, n1 = {a, st + 1};
            if (!linkExists(n0, n1)) continue;
            for (float z = streetZ(st) + inset + 4.0f; z < streetZ(st + 1) - inset - 2.0f; z += 32.0f)
                for (int side = -1; side <= 1; side += 2) {
                    if (lampCount >= MAX_LAMPS) break;
                    if (nearStair(Vec2(avenueX(a) + side * (ROAD_HALF + 0.8f), z), 0.8f)) continue;   // not in a stairway
                    if (nearCourtFront(Vec2(avenueX(a) + side * (ROAD_HALF + 0.8f), z))) continue;
                    LampPost& l = lamps[lampCount++];
                    l.pos = Vec2(avenueX(a) + side * (ROAD_HALF + 0.8f), z);
                    l.heading = side > 0 ? -PI * 0.5f : PI * 0.5f;  // arm reaches over the road
                }
        }
    for (int st = 0; st < STREETS; ++st)
        for (int a = 0; a < AVENUES - 1; ++a) {
            Node n0 = {a, st}, n1 = {a + 1, st};
            if (!linkExists(n0, n1) || a == RIVER_COL) continue;   // the bridge carries its own lights
            for (float x = avenueX(a) + inset + 10.0f; x < avenueX(a + 1) - inset - 2.0f; x += 40.0f)
                for (int side = -1; side <= 1; side += 2) {
                    if (lampCount >= MAX_LAMPS) break;
                    if (nearCourtFront(Vec2(x, streetZ(st) + side * (ROAD_HALF + 0.8f)))) continue;
                    LampPost& l = lamps[lampCount++];
                    l.pos = Vec2(x, streetZ(st) + side * (ROAD_HALF + 0.8f));
                    l.heading = side > 0 ? 0.0f : PI;
                }
        }
    // Lamps inside the park are the classic acorn kind
    for (int i = 0; i < lampCount; ++i) lamps[i].style = inPark(lamps[i].pos) ? 1 : 0;
    buildWaterEdges();
    buildCells();
}

// Which avenue gap x lies in: avenueX(a) <= x < avenueX(a+1). -1 / AVENUES-1 outside.
static int avenueBelow(const World& w, float x) {
    int a = w.avenueIndexAt(x);
    if (w.avenueX(a) > x) a--;
    return a;
}

bool World::onRoad(const Vec2& p) const {
    if (p.x < -ROAD_HALF || p.x > avenueX(AVENUES - 1) + ROAD_HALF) return false;
    if (p.z < -ROAD_HALF || p.z > streetZ(STREETS - 1) + ROAD_HALF) return false;
    int a = avenueIndexAt(p.x);
    int s = (int)floorf(p.z / STREET_SPACING + 0.5f);
    if (s < 0) s = 0;
    if (s >= STREETS) s = STREETS - 1;
    bool nearAve = absf(p.x - avenueX(a)) <= ROAD_HALF;
    bool nearSt = absf(p.z - streetZ(s)) <= ROAD_HALF;
    if (nearAve && nearSt) { Node n = {a, s}; return validNode(n); }
    if (nearAve) {
        int s0 = (int)floorf(p.z / STREET_SPACING);
        Node n0 = {a, s0}, n1 = {a, s0 + 1};
        return linkExists(n0, n1);
    }
    if (nearSt) {
        int a0 = avenueBelow(*this, p.x);
        Node n0 = {a0, s}, n1 = {a0 + 1, s};
        return linkExists(n0, n1);
    }
    return false;
}

Node World::nearestNode(const Vec2& p) const {
    Node n;
    n.a = avenueIndexAt(p.x);
    n.s = (int)floorf(p.z / STREET_SPACING + 0.5f);
    if (n.s < 0) n.s = 0;
    if (n.s >= STREETS) n.s = STREETS - 1;
    if (validNode(n)) return n;
    Node best = n;
    float bestD = 1e30f;
    for (int da = -3; da <= 3; ++da)
        for (int ds = -6; ds <= 6; ++ds) {
            Node m = {n.a + da, n.s + ds};
            if (!validNode(m)) continue;
            float d = (nodePos(m) - p).len();
            if (d < bestD) { bestD = d; best = m; }
        }
    return best;
}

const char* World::avenueName(int a) const {
    static const char* names[AVENUES] = {"12th Ave", "11th Ave", "10th Ave", "9th Ave", "8th Ave", "7th Ave", "6th Ave",
                                         "5th Ave", "Madison Ave", "Lexington Ave", "1st Ave",
                                         "Front St", "Kent Ave", "Bedford Ave"};
    if (a < 0 || a >= AVENUES) return "?";
    return names[a];
}

const char* World::avenueName(int a, int s) const {
    if (a == PARK_A0 && s >= PARK_S0 && s <= PARK_S1) return "Central Park W";
    if (a > RIVER_COL && boroughOf(s) == 2) {
        static const char* N[3] = {"Vernon Blvd", "Crescent Ave", "Steinway Ave"};
        return N[a - RIVER_COL - 1];
    }
    return avenueName(a);
}

void World::streetName(int s, char* out, int outSize) const {
    int num = 41 + s;
    const char* suffix = "th";
    if (num % 100 < 11 || num % 100 > 13) {
        if (num % 10 == 1) suffix = "st";
        else if (num % 10 == 2) suffix = "nd";
        else if (num % 10 == 3) suffix = "rd";
    }
    snprintf(out, outSize, "W %d%s St", num, suffix);
}

void World::describeLocation(const Vec2& p, char* out, int outSize) const {
    if (onBridge(p)) { snprintf(out, outSize, bridgeAt(p) == 1 ? "Kingsbridge" : "Northport Bridge"); return; }
    if (inPark(p)) { snprintf(out, outSize, "Central Park"); return; }
    Node n = nearestNode(p);
    char st[32];
    if (n.a > RIVER_COL && boroughOf(n.s) == 2) {
        int num = 30 + n.s - NORTH_S0;   // Northport: numbered roads
        const char* suf = num % 10 == 1 ? "st" : num % 10 == 2 ? "nd" : num % 10 == 3 ? "rd" : "th";
        snprintf(st, sizeof(st), "%d%s Rd", num, suf);
    } else if (n.a > RIVER_COL) {
        int num = n.s - BORO_S0 + 1;
        const char* suf = num == 1 ? "st" : num == 2 ? "nd" : num == 3 ? "rd" : "th";
        snprintf(st, sizeof(st), "N %d%s St", num, suf);
    } else streetName(n.s, st, sizeof(st));
    snprintf(out, outSize, "%s & %s", avenueName(n.a, n.s), st);
}

// ------------------------------------------------------------------ spatial cells
static const float CELL_ORIGIN_PAD = 80.0f;

int World::cellOf(float x, float z, int* cx, int* cz) const {
    int ix = (int)floorf((x - (minX() - CELL_ORIGIN_PAD)) / CELL);
    int iz = (int)floorf((z - (minZ() - CELL_ORIGIN_PAD)) / CELL);
    if (ix < 0) ix = 0;
    if (ix >= cellsX) ix = cellsX - 1;
    if (iz < 0) iz = 0;
    if (iz >= cellsZ) iz = cellsZ - 1;
    if (cx) *cx = ix;
    if (cz) *cz = iz;
    return iz * cellsX + ix;
}

void World::buildCells() {
    free(cellSolidStart); free(cellSolids); free(cellCircleStart); free(cellCircles); free(solidStamp);
    cellsX = (int)ceilf((maxX() - minX() + CELL_ORIGIN_PAD * 2.0f) / CELL) + 1;
    cellsZ = (int)ceilf((maxZ() - minZ() + CELL_ORIGIN_PAD * 2.0f) / CELL) + 1;
    int cells = cellsX * cellsZ;
    cellSolidStart = (int*)calloc(cells + 1, sizeof(int));
    cellCircleStart = (int*)calloc(cells + 1, sizeof(int));
    solidStamp = (uint32_t*)calloc(MAX_SOLIDS, sizeof(uint32_t));
    stampCounter = 0;
    // Two passes each: count, then fill (CSR layout).
    for (int pass = 0; pass < 2; ++pass) {
        int* cursor = 0;
        if (pass == 1) {
            for (int c = 0; c < cells; ++c) cellSolidStart[c + 1] += cellSolidStart[c];
            cellSolids = (int*)malloc(sizeof(int) * (cellSolidStart[cells] + 1));
            cursor = (int*)malloc(sizeof(int) * cells);
            for (int c = 0; c < cells; ++c) cursor[c] = cellSolidStart[c];
        }
        for (int i = 0; i < solidCount; ++i) {
            const Solid& b = solids[i];
            int x0, z0, x1, z1;
            cellOf(b.minX, b.minZ, &x0, &z0);
            cellOf(b.maxX, b.maxZ, &x1, &z1);
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x) {
                    int c = z * cellsX + x;
                    if (pass == 0) cellSolidStart[c + 1]++;
                    else cellSolids[cursor[c]++] = i;
                }
        }
        free(cursor);
    }
    int circles = treeCount + ventCount;
    for (int pass = 0; pass < 2; ++pass) {
        int* cursor = 0;
        if (pass == 1) {
            for (int c = 0; c < cells; ++c) cellCircleStart[c + 1] += cellCircleStart[c];
            cellCircles = (int*)malloc(sizeof(int) * (cellCircleStart[cells] + 1));
            cursor = (int*)malloc(sizeof(int) * cells);
            for (int c = 0; c < cells; ++c) cursor[c] = cellCircleStart[c];
        }
        for (int i = 0; i < circles; ++i) {
            Vec2 p = i < treeCount ? trees[i].pos : steamVents[i - treeCount];
            int c = cellOf(p.x, p.z, 0, 0);   // circles are tiny: queries pad by one meter, see collideCircle
            if (pass == 0) cellCircleStart[c + 1]++;
            else cellCircles[cursor[c]++] = i;
        }
        free(cursor);
    }
}

static void pushOutOfCircle(Vec2& pos, const Vec2& c, float r, Vec2& acc, bool& hit) {
    Vec2 d = pos - c;
    float dl = d.len();
    if (dl < r && dl > 1e-4f) {
        Vec2 n = d * (1.0f / dl);
        pos += n * (r - dl);
        acc += n;
        hit = true;
    }
}

bool World::collideCircle(Vec2& pos, float radius, Vec2* normal) const {
    bool hit = false;
    Vec2 accumulated(0, 0);
    // Map edge acts like a river wall / barrier.
    float edge = 1.0f;
    if (pos.x < minX() + radius - edge) { pos.x = minX() + radius - edge; accumulated += Vec2(1, 0); hit = true; }
    if (pos.x > maxX() - radius + edge) { pos.x = maxX() - radius + edge; accumulated += Vec2(-1, 0); hit = true; }
    if (pos.z < minZ() + radius - edge) { pos.z = minZ() + radius - edge; accumulated += Vec2(0, 1); hit = true; }
    if (pos.z > maxZ() - radius + edge) { pos.z = maxZ() - radius + edge; accumulated += Vec2(0, -1); hit = true; }
    if (!cellSolidStart) return hit;

    int x0, z0, x1, z1;
    cellOf(pos.x - radius - 1.0f, pos.z - radius - 1.0f, &x0, &z0);
    cellOf(pos.x + radius + 1.0f, pos.z + radius + 1.0f, &x1, &z1);
    if (++stampCounter == 0) { for (int i = 0; i < MAX_SOLIDS; ++i) solidStamp[i] = 0; stampCounter = 1; }
    for (int cz = z0; cz <= z1; ++cz)
        for (int cx = x0; cx <= x1; ++cx) {
            int c = cz * cellsX + cx;
            for (int k = cellSolidStart[c]; k < cellSolidStart[c + 1]; ++k) {
                int i = cellSolids[k];
                if (solidStamp[i] == stampCounter) continue;
                solidStamp[i] = stampCounter;
                const Solid& b = solids[i];
                if (pos.x < b.minX - radius || pos.x > b.maxX + radius) continue;
                if (pos.z < b.minZ - radius || pos.z > b.maxZ + radius) continue;
                Vec2 closest(clampf(pos.x, b.minX, b.maxX), clampf(pos.z, b.minZ, b.maxZ));
                Vec2 d = pos - closest;
                float dl = d.len();
                if (dl > 1e-4f) {
                    if (dl < radius) {
                        Vec2 n = d * (1.0f / dl);
                        pos += n * (radius - dl);
                        accumulated += n;
                        hit = true;
                    }
                } else {
                    // Center is inside the box: push out along the shallowest axis.
                    float dxl = pos.x - b.minX, dxr = b.maxX - pos.x;
                    float dzt = pos.z - b.minZ, dzb = b.maxZ - pos.z;
                    float m = minf(minf(dxl, dxr), minf(dzt, dzb));
                    Vec2 n;
                    if (m == dxl) { pos.x = b.minX - radius; n = Vec2(-1, 0); }
                    else if (m == dxr) { pos.x = b.maxX + radius; n = Vec2(1, 0); }
                    else if (m == dzt) { pos.z = b.minZ - radius; n = Vec2(0, -1); }
                    else { pos.z = b.maxZ + radius; n = Vec2(0, 1); }
                    accumulated += n;
                    hit = true;
                }
            }
            // Trees and steam stacks (each is listed in exactly one cell)
            for (int k = cellCircleStart[c]; k < cellCircleStart[c + 1]; ++k) {
                int i = cellCircles[k];
                if (i < treeCount) pushOutOfCircle(pos, trees[i].pos, radius + 0.4f, accumulated, hit);
                else pushOutOfCircle(pos, steamVents[i - treeCount], radius + 0.45f, accumulated, hit);
            }
        }
    // Rock outcrops in the park
    if (inPark(pos))
        for (int i = 0; i < rockCount; ++i) pushOutOfCircle(pos, rocks[i].pos, radius + rocks[i].radius * 0.8f, accumulated, hit);
    if (hit && normal) *normal = accumulated.normalized();
    return hit;
}

static bool segmentHitsBox(const Vec2& a, const Vec2& b, float x0, float z0, float x1, float z1) {
    // Slab test.
    float tmin = 0.0f, tmax = 1.0f;
    Vec2 d = b - a;
    const float ax[2] = {a.x, a.z}, dd[2] = {d.x, d.z}, lo[2] = {x0, z0}, hi[2] = {x1, z1};
    for (int i = 0; i < 2; ++i) {
        if (absf(dd[i]) < 1e-6f) {
            if (ax[i] < lo[i] || ax[i] > hi[i]) return false;
        } else {
            float t1 = (lo[i] - ax[i]) / dd[i], t2 = (hi[i] - ax[i]) / dd[i];
            if (t1 > t2) { float t = t1; t1 = t2; t2 = t; }
            tmin = maxf(tmin, t1);
            tmax = minf(tmax, t2);
            if (tmin > tmax) return false;
        }
    }
    return true;
}

bool World::lineBlocked(const Vec2& a, const Vec2& b, bool low) const {
    if (!cellSolidStart) return false;
    // Walk the cells the segment passes through (grid traversal).
    int cx, cz, ex, ez;
    cellOf(a.x, a.z, &cx, &cz);
    cellOf(b.x, b.z, &ex, &ez);
    Vec2 d = b - a;
    int stepX = d.x > 0 ? 1 : -1, stepZ = d.z > 0 ? 1 : -1;
    float ox = minX() - CELL_ORIGIN_PAD, oz = minZ() - CELL_ORIGIN_PAD;
    float tMaxX = absf(d.x) < 1e-6f ? 1e30f : ((ox + (cx + (stepX > 0 ? 1 : 0)) * CELL) - a.x) / d.x;
    float tMaxZ = absf(d.z) < 1e-6f ? 1e30f : ((oz + (cz + (stepZ > 0 ? 1 : 0)) * CELL) - a.z) / d.z;
    float tDX = absf(d.x) < 1e-6f ? 1e30f : CELL / absf(d.x);
    float tDZ = absf(d.z) < 1e-6f ? 1e30f : CELL / absf(d.z);
    if (++stampCounter == 0) { for (int i = 0; i < MAX_SOLIDS; ++i) solidStamp[i] = 0; stampCounter = 1; }
    for (int guard = 0; guard < 4096; ++guard) {
        int c = cz * cellsX + cx;
        for (int k = cellSolidStart[c]; k < cellSolidStart[c + 1]; ++k) {
            int i = cellSolids[k];
            if (solidStamp[i] == stampCounter) continue;
            solidStamp[i] = stampCounter;
            const Solid& bd = solids[i];
            if (bd.low && !low) continue;   // waist-high furniture, walls and water don't block sight
            if (segmentHitsBox(a, b, bd.minX, bd.minZ, bd.maxX, bd.maxZ)) return true;
        }
        if (cx == ex && cz == ez) break;
        if (tMaxX < tMaxZ) { if (tMaxX > 1.0f) break; cx += stepX; tMaxX += tDX; }
        else { if (tMaxZ > 1.0f) break; cz += stepZ; tMaxZ += tDZ; }
        if (cx < 0 || cz < 0 || cx >= cellsX || cz >= cellsZ) break;
    }
    return false;
}

// Can a person walk straight from a to b? Checks a corridor 'pad' wide either side, furniture included.
bool World::walkBlocked(const Vec2& a, const Vec2& b, float pad) const {
    Vec2 d = b - a;
    if (d.len() < 0.01f) return false;
    Vec2 n = d.normalized().right() * pad;
    return lineBlocked(a, b, true) || lineBlocked(a + n, b + n, true) || lineBlocked(a - n, b - n, true);
}
