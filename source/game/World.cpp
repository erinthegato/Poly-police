#include "World.h"
#include <stdio.h>
#include <string.h>

World::World() : buildingCount(0), treeCount(0), lampCount(0), ventCount(0), parkTreeCount(0),
    parkBlockA(3), parkBlockS(6), precinctBlockA(2), precinctBlockS(4), spawnHeading(0) {}

void World::addBuilding(float x0, float z0, float x1, float z1, float h, int style, uint32_t seed) {
    if (buildingCount >= MAX_BUILDINGS) return;
    Building& b = buildings[buildingCount++];
    b.minX = x0; b.minZ = z0; b.maxX = x1; b.maxZ = z1;
    b.height = h; b.style = (uint8_t)style; b.seed = seed;
}

void World::generate(uint32_t seed) {
    Rng rng(seed);
    buildingCount = 0; treeCount = 0; lampCount = 0; ventCount = 0;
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

    for (int i = 0; i < buildingCount; ++i) {
        const Building& b = buildings[i];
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
    for (int i = 0; i < buildingCount; ++i) {
        const Building& bd = buildings[i];
        if (segmentHitsBox(a, b, bd.minX, bd.minZ, bd.maxX, bd.maxZ)) return true;
    }
    return false;
}
