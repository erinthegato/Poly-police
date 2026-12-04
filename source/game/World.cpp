#include "World.h"
#include <stdio.h>
#include <string.h>

World::World() : buildingCount(0), treeCount(0), lampCount(0), ventCount(0), interiorCount(0), precinctInterior(-1),
    solidCount(0), parkTreeCount(0),
    parkBlockA(3), parkBlockS(6), precinctBlockA(2), precinctBlockS(4), spawnHeading(0) {}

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
    default: W = 16.0f; D = 11.0f; H = 4.0f; break;
    }
    W = minf(W, bw - 1.0f);
    D = minf(D, bdepth - wall - 0.6f);
    if (W < 7.0f || D < 7.0f) return false;

    Interior& r = interiors[interiorCount];
    r.building = bi;
    r.type = type;
    r.width = W; r.depth = D; r.height = H;
    // Lobbies and the precinct sit in the middle of the frontage (under the canopy / at the steps).
    float offset = (type == INT_LOBBY || type == INT_PRECINCT) ? (bw - W) * 0.5f : rng.range(0.5f, bw - W - 0.5f);
    int side = streetSide(bd);
    if (side < 0) { r.across = Vec2(1, 0); r.inward = Vec2(0, 1); r.corner = Vec2(bd.minX + offset, bd.minZ + wall); }
    else { r.across = Vec2(-1, 0); r.inward = Vec2(0, -1); r.corner = Vec2(bd.maxX - offset, bd.maxZ - wall); }
    Vec2 far = r.toWorld(W, D);
    r.x0 = minf(r.corner.x, far.x); r.x1 = maxf(r.corner.x, far.x);
    r.z0 = minf(r.corner.z, far.z); r.z1 = maxf(r.corner.z, far.z);
    switch (type) {
    case INT_DELI: r.doorU = 1.8f; r.doorHalf = 0.7f; break;
    case INT_DINER: r.doorU = W - 2.2f; r.doorHalf = 0.75f; break;
    default: r.doorU = W * 0.5f; r.doorHalf = type == INT_PRECINCT ? 1.0f : 0.9f; break;
    }
    const char* nm = "Hudson City";
    if (type == INT_DELI) nm = DELI_NAMES[rng.next() % 8];
    else if (type == INT_DINER) nm = DINER_NAMES[rng.next() % 5];
    else if (type == INT_LOBBY) nm = LOBBY_NAMES[rng.next() % 6];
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
    default: {   // precinct lobby
        addProp(r, PROP_DESK, true, 3.5f, W - 3.5f, D - 4.2f, D - 3.2f, 1.3f);
        addProp(r, PROP_BENCH, true, 0.2f, 0.75f, 1.5f, 4.5f, 0.5f);
        addProp(r, PROP_BENCH, true, W - 0.75f, W - 0.2f, 1.5f, 4.5f, 0.5f);
        addProp(r, PROP_FLAGS, true, W - 1.3f, W - 0.6f, D - 1.4f, D - 0.7f, 2.6f);
        addProp(r, PROP_BOARD, false, 0.0f, 0.06f, 5.4f, 8.2f, 2.1f);
        addProp(r, PROP_BOARD, false, W * 0.5f - 1.5f, W * 0.5f + 1.5f, D - 0.06f, D, 2.6f);
        addStaff(r, W * 0.5f, D - 2.4f, 0, -1, 0);                       // desk sergeant
        addStaff(r, W * 0.5f + 2.6f, D - 2.6f, -0.4f, -1, 0);           // officer doing paperwork
        break;
    }
    }
}

void World::generate(uint32_t seed) {
    Rng rng(seed);
    buildingCount = 0; treeCount = 0; lampCount = 0; ventCount = 0;
    interiorCount = 0; precinctInterior = -1; solidCount = 0;
    const float inset = ROAD_HALF + SIDEWALK;

    // Midtown center: buildings get taller near here.
    Vec2 center(avenueX(AVENUES - 1) * 0.5f, streetZ(STREETS - 1) * 0.4f);

    for (int a = 0; a < AVENUES - 1; ++a) {
        for (int s = 0; s < STREETS - 1; ++s) {
            float bx0 = avenueX(a) + inset, bx1 = avenueX(a + 1) - inset;
            float bz0 = streetZ(s) + inset, bz1 = streetZ(s + 1) - inset;

            if (a == parkBlockA && s == parkBlockS) {
                // Small park: trees, no buildings.
                for (int i = 0; i < 26 && treeCount < MAX_TREES; ++i) {
                    Tree& t = trees[treeCount++];
                    t.pos = Vec2(rng.range(bx0 + 4, bx1 - 4), rng.range(bz0 + 4, bz1 - 4));
                    t.size = rng.range(0.8f, 1.3f);
                }
                continue;
            }

            float midZ = (bz0 + bz1) * 0.5f;
            if (a == precinctBlockA && s == precinctBlockS) {
                // Precinct: a wide, low building on the north half facing the street.
                float px0 = bx0 + 30.0f, px1 = bx0 + 90.0f;
                addBuilding(px0, bz0, px1, midZ - 2.0f, 16.0f, STYLE_PRECINCT, rng.next());
                // Neighbours fill the rest of the block.
                addBuilding(bx0, bz0, px0 - 1.0f, midZ, 28.0f, STYLE_BRICK, rng.next());
                addBuilding(px1 + 1.0f, bz0, bx1, midZ, 34.0f, STYLE_CONCRETE, rng.next());
                addBuilding(bx0, midZ + 1.0f, bx1, bz1, 45.0f, STYLE_OFFICE, rng.next());
                precinctDrop = Vec2((px0 + px1) * 0.5f, streetZ(s) + CURB_OFFSET);
                spawnPos = Vec2(px0 - 6.0f, streetZ(s) + LANE_OFFSET);
                spawnHeading = PI * 0.5f;  // facing east
                continue;
            }

            // Two rows of lots (north half and south half), random widths.
            for (int row = 0; row < 2; ++row) {
                float z0 = row == 0 ? bz0 : midZ + 0.5f;
                float z1 = row == 0 ? midZ - 0.5f : bz1;
                float x = bx0;
                while (x < bx1 - 6.0f) {
                    float w = rng.range(16.0f, 34.0f);
                    if (bx1 - (x + w) < 14.0f) w = bx1 - x;  // absorb a too-small leftover
                    Vec2 c((x + x + w) * 0.5f, (z0 + z1) * 0.5f);
                    float dist = (c - center).len();
                    float tall = clampf(1.0f - dist / 520.0f, 0.0f, 1.0f);
                    int style;
                    float r = rng.unit();
                    if (r < 0.25f + tall * 0.5f) style = STYLE_OFFICE;
                    else if (r < 0.7f) style = STYLE_BRICK;
                    else style = STYLE_CONCRETE;
                    float h;
                    if (style == STYLE_OFFICE) h = rng.range(40.0f, 70.0f) + tall * rng.range(30.0f, 110.0f);
                    else if (style == STYLE_BRICK) h = rng.range(14.0f, 26.0f);
                    else h = rng.range(22.0f, 48.0f);
                    // Slight setback from the sidewalk on some lots for variety.
                    float setback = rng.chance(0.2f) ? 1.5f : 0.0f;
                    float zz0 = row == 0 ? z0 + setback : z0;
                    float zz1 = row == 1 ? z1 - setback : z1;
                    addBuilding(x, zz0, x + w - 0.4f, zz1, h, style, rng.next());
                    x += w;
                }
            }
        }
    }

    // ---- Enterable rooms: the precinct lobby, then about every other block gets a shop or a lobby.
    for (int i = 0; i < MAX_BUILDINGS; ++i) buildingInterior[i] = -1;
    for (int i = 0; i < buildingCount; ++i)
        if (buildings[i].style == STYLE_PRECINCT && makeInterior(i, INT_PRECINCT, rng)) { precinctInterior = interiorCount - 1; break; }
    for (int a = 0; a < AVENUES - 1; ++a)
        for (int s = 0; s < STREETS - 1; ++s) {
            if (!rng.chance(0.5f)) continue;
            float bx0 = avenueX(a), bx1 = avenueX(a + 1), bz0 = streetZ(s), bz1 = streetZ(s + 1);
            int cand[32], n = 0;
            for (int i = 0; i < buildingCount && n < 32; ++i) {
                const Building& b = buildings[i];
                if (b.minX < bx0 || b.maxX > bx1 || b.minZ < bz0 || b.maxZ > bz1) continue;
                if (b.style == STYLE_PRECINCT || isBrownstone(b) || buildingInterior[i] >= 0) continue;
                if (b.maxX - b.minX < 12.0f || b.maxZ - b.minZ < 11.0f) continue;
                cand[n++] = i;
            }
            if (n == 0) continue;
            int bi = cand[rng.next() % n];
            int type = buildings[bi].style == STYLE_OFFICE ? INT_LOBBY : (rng.chance(0.6f) ? INT_DELI : INT_DINER);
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

    parkTreeCount = treeCount;
    // Street trees along the cross streets (not in front of the precinct)
    for (int st = 0; st < STREETS; ++st) {
        for (int side = -1; side <= 1; side += 2) {
            for (float x = minX() + 30.0f; x < maxX() - 20.0f; x += 26.0f) {
                if (treeCount >= MAX_TREES) break;
                float xx = fmodf(x, AVENUE_SPACING);
                if (xx < inset + 6.0f || xx > AVENUE_SPACING - inset - 6.0f) continue;
                if (st == precinctBlockS && side > 0 && x > avenueX(precinctBlockA) && x < avenueX(precinctBlockA + 1)) continue;
                if (rng.chance(0.3f)) continue;
                Tree& t = trees[treeCount++];
                t.pos = Vec2(x + rng.range(-3.0f, 3.0f), streetZ(st) + side * (ROAD_HALF + 1.3f));
                t.size = rng.range(0.85f, 1.15f);
            }
        }
    }
    // Steam stacks over manholes near some intersections
    for (int a = 0; a < AVENUES && ventCount < MAX_VENTS; ++a)
        for (int st = 0; st < STREETS && ventCount < MAX_VENTS; ++st) {
            if (!rng.chance(0.28f)) continue;
            bool onAvenue = rng.chance(0.5f);
            float d = rng.range(ROAD_HALF + 10.0f, ROAD_HALF + 25.0f) * (rng.chance(0.5f) ? 1.0f : -1.0f);
            Vec2 p = onAvenue ? Vec2(avenueX(a) + rng.range(-0.6f, 0.6f), streetZ(st) + d) : Vec2(avenueX(a) + d * 2.0f, streetZ(st) + rng.range(-0.6f, 0.6f));
            if (p.x < minX() + 3 || p.x > maxX() - 3 || p.z < minZ() + 3 || p.z > maxZ() - 3) continue;
            if (!onRoad(p)) continue;
            steamVents[ventCount++] = p;
        }

    // Lamp posts along every sidewalk, every ~30 m, on both sides of each road.
    for (int a = 0; a < AVENUES; ++a) {
        for (float z = minZ() + 20.0f; z < maxZ() - 10.0f; z += 32.0f) {
            for (int side = -1; side <= 1; side += 2) {
                if (lampCount >= MAX_LAMPS) break;
                // Skip lamps standing in an intersection.
                float zz = fmodf(z, STREET_SPACING);
                if (zz < inset + 2.0f || zz > STREET_SPACING - inset - 2.0f) continue;
                LampPost& l = lamps[lampCount++];
                l.pos = Vec2(avenueX(a) + side * (ROAD_HALF + 0.8f), z);
                l.heading = side > 0 ? -PI * 0.5f : PI * 0.5f;  // arm reaches over the road
            }
        }
    }
    for (int s = 0; s < STREETS; ++s) {
        for (float x = minX() + 20.0f; x < maxX() - 10.0f; x += 40.0f) {
            for (int side = -1; side <= 1; side += 2) {
                if (lampCount >= MAX_LAMPS) break;
                float xx = fmodf(x, AVENUE_SPACING);
                if (xx < inset + 2.0f || xx > AVENUE_SPACING - inset - 2.0f) continue;
                LampPost& l = lamps[lampCount++];
                l.pos = Vec2(x, streetZ(s) + side * (ROAD_HALF + 0.8f));
                l.heading = side > 0 ? 0.0f : PI;
            }
        }
    }
}

bool World::onRoad(const Vec2& p) const {
    if (p.x < -ROAD_HALF || p.x > avenueX(AVENUES - 1) + ROAD_HALF) return false;
    if (p.z < -ROAD_HALF || p.z > streetZ(STREETS - 1) + ROAD_HALF) return false;
    float ax = fmodf(p.x + ROAD_HALF, AVENUE_SPACING);
    float sz = fmodf(p.z + ROAD_HALF, STREET_SPACING);
    return ax <= ROAD_HALF * 2.0f || sz <= ROAD_HALF * 2.0f;
}

Node World::nearestNode(const Vec2& p) const {
    Node n;
    n.a = (int)floorf(p.x / AVENUE_SPACING + 0.5f);
    n.s = (int)floorf(p.z / STREET_SPACING + 0.5f);
    if (n.a < 0) n.a = 0;
    if (n.a >= AVENUES) n.a = AVENUES - 1;
    if (n.s < 0) n.s = 0;
    if (n.s >= STREETS) n.s = STREETS - 1;
    return n;
}

const char* World::avenueName(int a) const {
    static const char* names[AVENUES] = {"Hudson Ave", "10th Ave", "9th Ave", "8th Ave", "7th Ave", "Broadway"};
    if (a < 0 || a >= AVENUES) return "?";
    return names[a];
}

void World::streetName(int s, char* out, int outSize) const {
    int num = 42 - s;
    const char* suffix = "th";
    if (num % 100 < 11 || num % 100 > 13) {
        if (num % 10 == 1) suffix = "st";
        else if (num % 10 == 2) suffix = "nd";
        else if (num % 10 == 3) suffix = "rd";
    }
    snprintf(out, outSize, "W %d%s St", num, suffix);
}

void World::describeLocation(const Vec2& p, char* out, int outSize) const {
    Node n = nearestNode(p);
    char st[32];
    streetName(n.s, st, sizeof(st));
    snprintf(out, outSize, "%s & %s", avenueName(n.a), st);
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

    for (int i = 0; i < solidCount; ++i) {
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
    // Trees in the park are solid too.
    for (int i = 0; i < treeCount; ++i) {
        Vec2 d = pos - trees[i].pos;
        float r = radius + 0.4f;
        float dl = d.len();
        if (dl < r && dl > 1e-4f) {
            Vec2 n = d * (1.0f / dl);
            pos += n * (r - dl);
            accumulated += n;
            hit = true;
        }
    }
    // Steam stacks in the road
    for (int i = 0; i < ventCount; ++i) {
        Vec2 d = pos - steamVents[i];
        float r = radius + 0.45f;
        float dl = d.len();
        if (dl < r && dl > 1e-4f) {
            Vec2 n = d * (1.0f / dl);
            pos += n * (r - dl);
            accumulated += n;
            hit = true;
        }
    }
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

bool World::lineBlocked(const Vec2& a, const Vec2& b) const {
    for (int i = 0; i < solidCount; ++i) {
        const Solid& bd = solids[i];
        if (bd.low) continue;   // waist-high furniture doesn't block sight
        if (segmentHitsBox(a, b, bd.minX, bd.minZ, bd.maxX, bd.maxZ)) return true;
    }
    return false;
}
