// Enterable rooms: a bodega, a diner, an office lobby and the precinct lobby.
// The layout (and collision) comes from World::furnish; this file dresses it up.
#include "Models.h"
#include "../game/Ranks.h"

namespace {

// Builds geometry in room coordinates: u across, d inward from the facade, y up from the floor.
struct RoomBuilder {
    MeshBuilder& b;
    const Interior& r;
    float floorY;
    Vec3 center;
    RoomBuilder(MeshBuilder& b_, const Interior& r_) : b(b_), r(r_), floorY(0.16f) {
        Vec2 c = r.toWorld(r.width * 0.5f, r.depth * 0.5f);
        center = Vec3(c.x, floorY + r.height * 0.5f, c.z);
    }
    Vec3 P(float u, float d, float y) const { Vec2 p = r.toWorld(u, d); return Vec3(p.x, floorY + y, p.z); }
    // Axis-aligned box in room coordinates (normals face out of the box).
    void box(float u0, float u1, float d0, float d1, float y0, float y1, bool top = true) {
        Vec3 a = P(u0, d0, y0), c = P(u1, d1, y1);
        b.box(Vec3(minf(a.x, c.x), a.y, minf(a.z, c.z)), Vec3(maxf(a.x, c.x), c.y, maxf(a.z, c.z)), top);
    }
    void rbox(float u0, float u1, float d0, float d1, float y0, float y1, float sq = 0.6f, int sides = 8) {
        Vec3 a = P(u0, d0, y0), c = P(u1, d1, y1);
        b.roundedBox(Vec3(minf(a.x, c.x), a.y, minf(a.z, c.z)), Vec3(maxf(a.x, c.x), c.y, maxf(a.z, c.z)), sq, sides);
    }
    // A flat panel whose normal points toward 'toward' (a point in room coordinates).
    void panel(const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3, const Vec3& toward, float u0 = 0, float v0 = 0, float u1 = 1, float v1 = 1) {
        Vec3 n = (p2 - p0).cross(p3 - p1);
        Vec3 mid = (p0 + p1 + p2 + p3) * 0.25f;
        if (n.dot(toward - mid) >= 0) b.quad(p0, p1, p2, p3, u0, v0, u1, v1);
        else b.quad(p3, p2, p1, p0, u0, v1, u1, v0);
    }
    // Wall rectangle on the plane u = const (side walls) or d = const, facing the room center.
    void wallU(float u, float d0, float d1, float y0, float y1) { panel(P(u, d0, y0), P(u, d1, y0), P(u, d1, y1), P(u, d0, y1), center); }
    void wallD(float d, float u0, float u1, float y0, float y1) { panel(P(u0, d, y0), P(u1, d, y0), P(u1, d, y1), P(u0, d, y1), center); }
    // A wall rectangle on d = const facing +d (dir 1) or -d (dir -1), whatever the room center says
    void wallDFacing(float d, float u0, float u1, float y0, float y1, float dir) {
        panel(P(u0, d, y0), P(u1, d, y0), P(u1, d, y1), P(u0, d, y1), P((u0 + u1) * 0.5f, d + dir, (y0 + y1) * 0.5f));
    }
    // Lettering on a wall, readable from the side 'facing' points to (a room direction).
    // centered: the text is centered on (u, d); otherwise it starts there.
    Vec3 readAlong(const Vec2& facing) const { return Vec3(0, 1, 0).cross(Vec3(facing.x, 0, facing.z)); }
    void text(float u, float d, float y, const Vec2& facing, float h, const char* t, bool centered) {
        Vec3 along = readAlong(facing);
        float tw = signTextWidth(t, h);
        Vec3 o = P(u, d, y) + Vec3(facing.x, 0, facing.z) * 0.004f;
        if (centered) o = o - along * (tw * 0.5f);
        signText(b, o, along, h, t);
    }
};

static float h01(uint32_t x) { return hash01(x); }

// Grocery packaging colors
static void productColor(MeshBuilder& b, uint32_t seed) {
    static const uint8_t C[10][3] = {{200, 40, 40}, {240, 200, 60}, {40, 90, 170}, {230, 230, 225}, {50, 140, 70},
                                     {240, 120, 40}, {120, 60, 140}, {200, 60, 120}, {90, 60, 40}, {30, 30, 34}};
    const uint8_t* c = C[seed % 10];
    float k = 0.85f + 0.3f * h01(seed * 7u + 1u);
    b.color((uint8_t)minf(c[0] * k, 255.0f), (uint8_t)minf(c[1] * k, 255.0f), (uint8_t)minf(c[2] * k, 255.0f), MAT_INDOOR);
}

static void ceilingLights(RoomBuilder& R, float spacing) {
    MeshBuilder& b = R.b;
    float H = R.r.height;
    for (float d = 1.6f; d < R.r.depth - 0.8f; d += spacing)
        for (float u = 1.4f; u < R.r.width - 0.8f; u += spacing) {
            b.color(200, 200, 205, MAT_INDOOR);
            R.box(u - 0.62f, u + 0.62f, d - 0.32f, d + 0.32f, H - 0.06f, H - 0.005f, false);
            b.color(250, 250, 245, MAT_GLOW);
            Vec3 p0 = R.P(u - 0.58f, d - 0.28f, H - 0.062f), p1 = R.P(u + 0.58f, d - 0.28f, H - 0.062f);
            Vec3 p2 = R.P(u + 0.58f, d + 0.28f, H - 0.062f), p3 = R.P(u - 0.58f, d + 0.28f, H - 0.062f);
            R.panel(p0, p1, p2, p3, R.P(u, d, 0.0f));
        }
}

// ---------------------------------------------------------------- furniture
static void counter(RoomBuilder& R, const Prop& p, bool deli) {
    MeshBuilder& b = R.b;
    b.color(120, 40, 30, MAT_INDOOR);                                  // front panel
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, p.h - 0.05f);
    b.color(215, 205, 185, MAT_INDOOR);                                 // laminate top
    R.box(p.u0 - 0.04f, p.u1 + 0.04f, p.d0 - 0.04f, p.d1 + 0.04f, p.h - 0.05f, p.h);
    b.color(30, 30, 32, MAT_INDOOR);                                    // kick plate
    R.box(p.u0 - 0.005f, p.u1 + 0.005f, p.d0 + 0.05f, p.d1 - 0.05f, 0.0f, 0.1f, false);
    float um = (p.u0 + p.u1) * 0.5f;
    // Register with a glowing display, card reader, lottery terminal
    b.color(28, 28, 30, MAT_INDOOR);
    R.box(um - 0.18f, um + 0.18f, p.d0 + 0.5f, p.d0 + 0.85f, p.h, p.h + 0.12f);
    R.box(um - 0.04f, um + 0.04f, p.d0 + 0.62f, p.d0 + 0.70f, p.h + 0.12f, p.h + 0.32f);
    b.color(90, 200, 120, MAT_GLOW);
    R.box(um - 0.13f, um + 0.13f, p.d0 + 0.60f, p.d0 + 0.72f, p.h + 0.32f, p.h + 0.47f);
    if (deli) {
        // Candy and gum rack on the customer side
        for (int row = 0; row < 3; ++row)
            for (int k = 0; k < 10; ++k) {
                float d0 = p.d0 + 1.1f + k * 0.22f;
                if (d0 + 0.18f > p.d1) break;
                productColor(b, (uint32_t)(row * 31 + k * 7 + 3));
                R.box(p.u0 - 0.16f, p.u0 - 0.02f, d0, d0 + 0.18f, 0.25f + row * 0.25f, 0.42f + row * 0.25f);
            }
        // Bodega cat sitting on the counter
        Vec3 cp = R.P(um, p.d1 - 0.5f, p.h);
        b.color(215, 140, 60, MAT_INDOOR);
        b.sphere(cp + Vec3(0, 0.13f, 0), 0.12f, 10, 7, 0.9f);
        b.sphere(cp + Vec3(0, 0.30f, 0) + Vec3(R.r.across.x, 0, R.r.across.z) * -0.04f, 0.075f, 10, 7);
        for (int s = -1; s <= 1; s += 2) {
            Vec3 e = cp + Vec3(0, 0.36f, 0) + Vec3(R.r.inward.x, 0, R.r.inward.z) * (s * 0.04f) + Vec3(R.r.across.x, 0, R.r.across.z) * -0.04f;
            b.cone(e, 0.025f, 0.05f, 6);
        }
        b.beam(cp + Vec3(0, 0.03f, 0), cp + Vec3(0, 0.04f, 0) + Vec3(R.r.inward.x, 0, R.r.inward.z) * 0.25f, 0.035f);
    }
}

static void gondola(RoomBuilder& R, const Prop& p, uint32_t seed) {
    MeshBuilder& b = R.b;
    float um = (p.u0 + p.u1) * 0.5f;
    b.color(225, 225, 222, MAT_INDOOR);
    R.box(um - 0.03f, um + 0.03f, p.d0, p.d1, 0.0f, p.h);                // spine
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, 0.12f);                           // base
    R.box(p.u0, p.u1, p.d0 - 0.03f, p.d0, 0.0f, p.h);                     // end caps
    R.box(p.u0, p.u1, p.d1, p.d1 + 0.03f, 0.0f, p.h);
    // Shelves with products facing both aisles
    for (int lvl = 0; lvl < 4; ++lvl) {
        float y = 0.14f + lvl * 0.36f;
        b.color(210, 210, 206, MAT_INDOOR);
        R.box(p.u0, p.u1, p.d0, p.d1, y, y + 0.025f);
        for (int side = 0; side < 2; ++side) {
            float a0 = side == 0 ? p.u0 + 0.01f : um + 0.04f, a1 = side == 0 ? um - 0.04f : p.u1 - 0.01f;
            int k = 0;
            for (float d = p.d0 + 0.03f; d + 0.2f < p.d1; d += 0.24f, ++k) {
                uint32_t s = seed * 131u + (uint32_t)(lvl * 17 + side * 7 + k);
                productColor(b, s);
                float hgt = 0.16f + 0.14f * h01(s);
                R.box(a0, a1, d, d + 0.2f, y + 0.025f, y + 0.025f + hgt);
            }
        }
    }
}

static void fridges(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    b.color(60, 62, 66, MAT_INDOOR);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, p.h);
    // Lit interiors behind glass doors, with rows of bottles
    float doorW = 0.75f;
    for (float u = p.u0 + 0.05f; u + doorW <= p.u1 - 0.04f; u += doorW + 0.04f) {
        b.color(235, 245, 255, MAT_GLOW);
        R.wallD(p.d0 - 0.002f, u, u + doorW, 0.18f, p.h - 0.12f);
        for (int lvl = 0; lvl < 4; ++lvl) {
            float y = 0.22f + lvl * 0.45f;
            for (float x = u + 0.06f; x + 0.06f < u + doorW; x += 0.11f) {
                uint32_t s = (uint32_t)(x * 97.0f) + (uint32_t)lvl * 13u;
                productColor(b, s);
                R.box(x - 0.035f, x + 0.035f, p.d0 - 0.06f, p.d0 - 0.005f, y, y + 0.24f);
            }
        }
        b.color(190, 192, 198, MAT_CHROME);
        R.box(u - 0.02f, u + 0.02f, p.d0 - 0.08f, p.d0, 0.15f, p.h - 0.1f);     // frame
        R.box(u + doorW - 0.08f, u + doorW - 0.06f, p.d0 - 0.11f, p.d0 - 0.07f, 0.7f, 1.4f);   // handle
        b.color(160, 185, 200, MAT_GLASS);
        R.wallD(p.d0 - 0.075f, u, u + doorW, 0.18f, p.h - 0.12f);
    }
    b.color(30, 60, 140, MAT_GLOW);                                        // brand header
    R.wallD(p.d0 - 0.003f, p.u0 + 0.05f, p.u1 - 0.05f, p.h - 0.11f, p.h - 0.02f);
}

static void wallRack(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    b.color(70, 50, 40, MAT_INDOOR);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, p.h);
    for (int row = 0; row < 8; ++row)
        for (int k = 0; k < 14; ++k) {
            float d = p.d0 + 0.08f + k * 0.26f;
            if (d + 0.22f > p.d1) break;
            productColor(b, (uint32_t)(row * 53 + k * 11));
            R.box(p.u0 - 0.06f, p.u0, d, d + 0.22f, 1.0f + row * 0.15f, 1.12f + row * 0.15f);
        }
    b.color(240, 200, 40, MAT_GLOW);                                       // LOTTO sign
    R.wallU(p.u0 - 0.065f, p.d0 + 0.6f, p.d1 - 0.6f, 2.32f, 2.6f);
}

static void coffeeStation(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    b.color(90, 60, 40, MAT_INDOOR);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, p.h);
    for (int i = 0; i < 3; ++i) {
        Vec3 c = R.P((p.u0 + p.u1) * 0.5f, p.d0 + 0.25f + i * 0.45f, p.h);
        b.color(190, 192, 198, MAT_CHROME);
        b.cylinder(c, 0.11f, 0.42f, 10);
        b.color(20, 20, 22, MAT_INDOOR);
        b.cylinder(c + Vec3(0, 0.42f, 0), 0.09f, 0.03f, 10);
    }
    b.color(235, 235, 230, MAT_INDOOR);
    b.cylinder(R.P((p.u0 + p.u1) * 0.5f, p.d1 - 0.12f, p.h), 0.045f, 0.35f, 8);   // cup stack
}

static void booth(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    float dm = (p.d0 + p.d1) * 0.5f;
    for (int s = 0; s < 2; ++s) {
        float d0 = s == 0 ? p.d0 : p.d1 - 0.5f, d1 = d0 + 0.5f;
        b.color(150, 25, 30, MAT_INDOOR);                                  // red vinyl seat
        R.rbox(p.u0, p.u1, d0, d1, 0.0f, 0.46f, 0.6f, 8);
        float bk0 = s == 0 ? p.d0 : p.d1 - 0.14f;
        R.rbox(p.u0, p.u1, bk0, bk0 + 0.14f, 0.40f, p.h, 0.6f, 8);
        b.color(190, 192, 198, MAT_CHROME);
        R.box(p.u0, p.u1, bk0 + 0.04f, bk0 + 0.10f, p.h - 0.01f, p.h + 0.02f);
    }
    // Table with chrome edge, napkins, ketchup and mustard
    b.color(190, 192, 198, MAT_CHROME);
    b.cylinder(R.P(p.u1 - 0.55f, dm, 0.0f), 0.04f, 0.72f, 8);
    R.box(p.u0 + 0.12f, p.u1 - 0.05f, dm - 0.38f, dm + 0.38f, 0.72f, 0.75f);
    b.color(225, 215, 190, MAT_INDOOR);
    R.box(p.u0 + 0.13f, p.u1 - 0.06f, dm - 0.37f, dm + 0.37f, 0.75f, 0.765f);
    b.color(200, 30, 30, MAT_INDOOR);
    b.cylinder(R.P(p.u0 + 0.3f, dm - 0.05f, 0.765f), 0.025f, 0.18f, 8);
    b.color(230, 190, 40, MAT_INDOOR);
    b.cylinder(R.P(p.u0 + 0.3f, dm + 0.06f, 0.765f), 0.025f, 0.18f, 8);
    b.color(190, 192, 198, MAT_CHROME);
    R.box(p.u0 + 0.22f, p.u0 + 0.36f, dm + 0.15f, dm + 0.25f, 0.765f, 0.9f);
}

static void dinerCounter(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    b.color(170, 30, 36, MAT_INDOOR);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, p.h - 0.06f);
    b.color(190, 192, 198, MAT_CHROME);
    R.box(p.u0 - 0.03f, p.u1 + 0.03f, p.d0 - 0.03f, p.d1 + 0.03f, p.h - 0.06f, p.h - 0.03f);
    R.box(p.u0 + 0.01f, p.u1 - 0.01f, p.d0 - 0.006f, p.d0, 0.3f, 0.36f, false);
    b.color(230, 225, 210, MAT_INDOOR);
    R.box(p.u0 - 0.04f, p.u1 + 0.04f, p.d0 - 0.06f, p.d1 + 0.04f, p.h - 0.03f, p.h);
    // Stools in front of the counter
    for (float u = p.u0 + 0.4f; u < p.u1 - 0.2f; u += 0.75f) {
        Vec3 base = R.P(u, p.d0 - 0.45f, 0.0f);
        b.color(190, 192, 198, MAT_CHROME);
        b.cylinder(base, 0.18f, 0.03f, 10);
        b.cylinder(base, 0.035f, 0.68f, 8);
        b.color(170, 30, 36, MAT_INDOOR);
        b.cylinder(base + Vec3(0, 0.68f, 0), 0.19f, 0.09f, 12);
    }
    // Cake stand and coffee pots on the counter
    b.color(190, 192, 198, MAT_CHROME);
    b.cylinder(R.P(p.u0 + 0.8f, (p.d0 + p.d1) * 0.5f, p.h), 0.15f, 0.02f, 12);
    b.color(220, 225, 230, MAT_GLASS);
    b.sphere(R.P(p.u0 + 0.8f, (p.d0 + p.d1) * 0.5f, p.h + 0.12f), 0.15f, 10, 6, 0.8f);
}

static void backBar(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    b.color(150, 150, 152, MAT_INDOOR);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, 0.95f);
    b.color(190, 192, 198, MAT_CHROME);
    R.box(p.u0, p.u1, p.d0 - 0.02f, p.d1, 0.95f, 0.98f);
    // Pie case (lit glass box), coffee machines, milkshake mixers
    float um = (p.u0 + p.u1) * 0.5f;
    b.color(255, 240, 210, MAT_GLOW);
    R.box(um - 0.6f, um + 0.6f, p.d0 + 0.05f, p.d1, 0.98f, 1.55f);
    for (int k = 0; k < 4; ++k) {
        b.color(200, 120, 60, MAT_INDOOR);
        b.cylinder(R.P(um - 0.42f + k * 0.28f, p.d0 + 0.3f, 1.02f + (k % 2) * 0.26f), 0.11f, 0.06f, 10);
    }
    for (int k = 0; k < 3; ++k) {
        float u = p.u0 + 0.5f + k * 0.6f;
        b.color(30, 30, 32, MAT_INDOOR);
        R.box(u - 0.2f, u + 0.2f, p.d0 + 0.1f, p.d1, 0.98f, 1.6f);
        b.color(60, 40, 25, MAT_GLASS);
        b.cylinder(R.P(u, p.d0 + 0.2f, 1.0f), 0.07f, 0.18f, 8);
    }
    // Menu board over the back wall
    b.color(25, 25, 28, MAT_INDOOR);
    R.wallD(R.r.depth - 0.03f, p.u0 + 0.5f, p.u1 - 0.5f, 2.0f, 3.2f);
    b.color(245, 230, 190, MAT_GLOW);
    for (int line = 0; line < 6; ++line)
        for (int col = 0; col < 3; ++col) {
            float u0 = p.u0 + 0.8f + col * (p.u1 - p.u0 - 1.6f) / 3.0f;
            float w = (p.u1 - p.u0 - 1.6f) / 3.0f * (0.45f + 0.4f * h01((uint32_t)(line * 7 + col)));
            R.wallD(R.r.depth - 0.035f, u0, u0 + w, 2.95f - line * 0.16f, 3.0f - line * 0.16f);
        }
}

static void desk(RoomBuilder& R, const Prop& p, bool precinct) {
    MeshBuilder& b = R.b;
    bool er = R.r.type == INT_HOSPITAL;   // the nurses' station: white laminate with a blue kick panel
    if (precinct) b.color(110, 72, 42, MAT_INDOOR); else if (er) b.color(225, 228, 226, MAT_INDOOR); else b.color(36, 36, 40, MAT_INDOOR);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, p.h - 0.04f);
    if (er) { b.color(60, 110, 170, MAT_INDOOR); R.box(p.u0 - 0.01f, p.u1 + 0.01f, p.d0 - 0.01f, p.d0, 0.0f, 0.25f); }
    if (precinct) b.color(140, 95, 58, MAT_INDOOR); else if (er) b.color(205, 200, 190, MAT_INDOOR); else b.color(190, 185, 175, MAT_INDOOR);
    R.box(p.u0 - 0.05f, p.u1 + 0.05f, p.d0 - 0.06f, p.d1 + 0.04f, p.h - 0.04f, p.h);
    // Raised panels on the front
    if (precinct) b.color(95, 60, 35, MAT_INDOOR); else if (er) b.color(205, 210, 208, MAT_INDOOR); else b.color(60, 60, 66, MAT_INDOOR);
    for (float u = p.u0 + 0.15f; u + 0.6f < p.u1; u += 0.8f) R.box(u, u + 0.6f, p.d0 - 0.015f, p.d0, 0.2f, p.h - 0.2f, false);
    // Monitors near the front edge, screens facing the people working behind the desk
    for (float u = p.u0 + 0.6f; u < p.u1 - 0.3f; u += precinct ? p.u1 - p.u0 - 1.2f : 1.6f) {
        b.color(20, 20, 22, MAT_INDOOR);
        R.box(u - 0.25f, u + 0.25f, p.d0 + 0.10f, p.d0 + 0.15f, p.h + 0.05f, p.h + 0.38f);
        R.box(u - 0.05f, u + 0.05f, p.d0 + 0.15f, p.d0 + 0.25f, p.h, p.h + 0.05f);   // stand
        b.color(120, 160, 220, MAT_GLOW);
        R.panel(R.P(u - 0.22f, p.d0 + 0.155f, p.h + 0.08f), R.P(u + 0.22f, p.d0 + 0.155f, p.h + 0.08f),
                R.P(u + 0.22f, p.d0 + 0.155f, p.h + 0.35f), R.P(u - 0.22f, p.d0 + 0.155f, p.h + 0.35f),
                R.P(u, p.d1 + 2.0f, p.h + 0.2f));
        b.color(30, 30, 32, MAT_INDOOR);   // keyboard
        R.box(u - 0.2f, u + 0.2f, p.d0 + 0.35f, p.d0 + 0.5f, p.h, p.h + 0.015f);
    }
    if (precinct) {
        // Brass "27" plaque
        b.color(225, 190, 90, MAT_CHROME);
        float um = (p.u0 + p.u1) * 0.5f;
        R.box(um - 0.35f, um + 0.35f, p.d0 - 0.03f, p.d0, p.h - 0.35f, p.h - 0.12f);
        // Brass rail along the front edge of the raised desk
        b.color(200, 165, 80, MAT_CHROME);
        R.box(p.u0, p.u1, p.d0 - 0.02f, p.d0 + 0.02f, p.h + 0.22f, p.h + 0.26f);
        for (float u = p.u0 + 0.05f; u < p.u1; u += 1.5f) R.box(u - 0.015f, u + 0.015f, p.d0 - 0.015f, p.d0 + 0.015f, p.h, p.h + 0.22f);
        // The blotter (arrest log) open on the desk and a green banker's lamp
        b.color(30, 60, 40, MAT_INDOOR);
        R.box(um - 0.5f, um + 0.5f, p.d0 + 0.55f, p.d1 - 0.1f, p.h, p.h + 0.02f);
        b.color(235, 230, 210, MAT_INDOOR);
        R.box(um - 0.42f, um + 0.42f, p.d0 + 0.6f, p.d1 - 0.15f, p.h + 0.02f, p.h + 0.05f);
        b.color(40, 120, 70, MAT_INDOOR);
        R.box(um + 0.65f, um + 0.95f, p.d0 + 0.75f, p.d0 + 0.9f, p.h + 0.32f, p.h + 0.4f);
        b.color(200, 165, 80, MAT_CHROME);
        b.cylinder(R.P(um + 0.8f, p.d0 + 0.85f, p.h), 0.01f, 0.33f, 5);
        b.color(255, 230, 160, MAT_GLOW);
        R.box(um + 0.67f, um + 0.93f, p.d0 + 0.76f, p.d0 + 0.89f, p.h + 0.31f, p.h + 0.32f, false);
        // "DESK OFFICER" sign hanging over it
        b.color(20, 24, 40, MAT_INDOOR);
        R.box(um - 0.9f, um + 0.9f, p.d0 - 0.02f, p.d0 + 0.02f, 2.55f, 2.9f);
        b.color(240, 236, 220, MAT_INDOOR);
        R.text(um, p.d0 - 0.025f, 2.63f, R.r.inward * -1.0f, 0.2f, "DESK OFFICER", true);
        b.color(30, 30, 32, MAT_INDOOR);
        b.cylinder(R.P(um - 0.7f, p.d0, 2.9f), 0.01f, R.r.height - 2.9f, 4);
        b.cylinder(R.P(um + 0.7f, p.d0, 2.9f), 0.01f, R.r.height - 2.9f, 4);
    }
}


// ---------------------------------------------------------------- courtroom and evidence
// Property & evidence: a steel cage window with a pass-through counter, shelves of boxes behind
static void evidenceWindow(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    float u = p.u1;   // the face toward the corridor (+u)
    b.color(60, 64, 70, MAT_PAINT);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, 0.95f);
    b.color(150, 154, 158, MAT_CHROME);
    R.box(p.u0, u + 0.25f, p.d0 + 0.2f, p.d1 - 0.2f, 0.95f, 1.0f);   // counter
    // Boxes on shelves seen through the mesh
    static const uint8_t BX[4][3] = {{170, 140, 95}, {150, 120, 80}, {190, 165, 120}, {120, 95, 60}};
    for (int row = 0; row < 3; ++row) {
        float y = 1.1f + row * 0.42f;
        b.color(90, 94, 100, MAT_INDOOR);
        R.box(p.u0, p.u0 + 0.2f, p.d0 + 0.1f, p.d1 - 0.1f, y - 0.03f, y);
        for (float d = p.d0 + 0.15f; d < p.d1 - 0.4f; d += 0.42f) {
            const uint8_t* c = BX[(int)(d * 7 + row) % 4];
            b.color(c[0], c[1], c[2], MAT_INDOOR);
            R.box(p.u0 + 0.02f, p.u0 + 0.19f, d, d + 0.34f, y, y + 0.28f);
        }
    }
    // Wire mesh: thin bars both ways
    b.color(110, 114, 118, MAT_CHROME);
    for (float d = p.d0; d <= p.d1; d += 0.12f) R.box(u - 0.01f, u, d, d + 0.012f, 1.0f, p.h);
    for (float y = 1.0f; y <= p.h; y += 0.12f) R.box(u - 0.01f, u, p.d0, p.d1, y, y + 0.012f);
    // Sign
    b.color(30, 40, 90, MAT_INDOOR);
    R.box(u, u + 0.02f, p.d0 + 0.3f, p.d1 - 0.3f, p.h + 0.05f, p.h + 0.45f);
    b.color(240, 236, 220, MAT_INDOOR);
    R.text(u + 0.021f, (p.d0 + p.d1) * 0.5f, p.h + 0.15f, R.r.across, 0.17f, "PROPERTY & EVIDENCE", true);
}

static void judgeBench(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    b.color(95, 58, 32, MAT_INDOOR_WOOD);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, p.h);
    b.color(120, 76, 44, MAT_INDOOR);
    R.box(p.u0 - 0.08f, p.u1 + 0.08f, p.d0 - 0.08f, p.d1, p.h, p.h + 0.06f);
    b.color(80, 48, 26, MAT_INDOOR);
    for (float u = p.u0 + 0.2f; u + 0.8f < p.u1; u += 1.0f) R.box(u, u + 0.8f, p.d0 - 0.015f, p.d0, 0.2f, p.h - 0.2f, false);
    // Raised platform behind it, the judge's high-backed chair, a gavel and nameplate
    b.color(110, 70, 40, MAT_INDOOR_WOOD);
    R.box(p.u0, p.u1, p.d1, R.r.depth, 0.0f, 0.03f);
    float um = (p.u0 + p.u1) * 0.5f;
    b.color(40, 20, 16, MAT_INDOOR);
    R.box(um - 0.4f, um + 0.4f, R.r.depth - 0.35f, R.r.depth - 0.25f, 0.45f, 2.3f);   // high-backed chair behind the judge
    R.box(um - 0.35f, um + 0.35f, R.r.depth - 0.9f, R.r.depth - 0.3f, 0.45f, 0.52f);
    b.color(225, 190, 90, MAT_CHROME);
    R.box(um - 0.5f, um + 0.5f, p.d0 - 0.03f, p.d0, p.h - 0.35f, p.h - 0.12f);
    b.color(70, 40, 20, MAT_INDOOR);
    R.box(um + 0.8f, um + 1.1f, p.d0 + 0.3f, p.d0 + 0.4f, p.h + 0.06f, p.h + 0.1f);
}

static void witnessStand(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    float d1 = p.d0 + 1.3f;   // the box reaches back toward the bench
    b.color(95, 58, 32, MAT_INDOOR_WOOD);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, p.h);                 // front panel
    R.box(p.u1 - 0.12f, p.u1, p.d0, d1, 0.0f, p.h);           // far side (open toward the bench side)
    b.color(120, 76, 44, MAT_INDOOR);
    R.box(p.u0 - 0.04f, p.u1 + 0.04f, p.d0 - 0.04f, p.d1 + 0.04f, p.h, p.h + 0.05f);
    b.color(110, 70, 40, MAT_INDOOR_WOOD);
    R.box(p.u0, p.u1, p.d1, d1, 0.0f, 0.2f);                  // step up
    b.color(30, 30, 32, MAT_INDOOR);                          // microphone
    b.cylinder(R.P((p.u0 + p.u1) * 0.5f, p.d0 + 0.05f, p.h + 0.05f), 0.01f, 0.3f, 4);
}

static void juryBox(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    b.color(95, 58, 32, MAT_INDOOR_WOOD);
    R.box(p.u0, p.u0 + 0.12f, p.d0, p.d1, 0.0f, p.h);         // front panel facing the well
    b.color(120, 76, 44, MAT_INDOOR);
    R.box(p.u0 - 0.04f, p.u0 + 0.16f, p.d0, p.d1, p.h, p.h + 0.05f);
    for (int row = 0; row < 2; ++row) {
        float u = p.u0 + 0.7f + row * 1.3f, y0 = row * 0.25f;
        b.color(110, 70, 40, MAT_INDOOR_WOOD);
        R.box(u - 0.4f, u + 0.9f, p.d0, p.d1, 0.0f, y0);
        for (float d = p.d0 + 0.4f; d < p.d1 - 0.3f; d += 0.75f) {
            b.color(60, 30, 26, MAT_INDOOR);
            R.box(u - 0.2f, u + 0.2f, d - 0.22f, d + 0.22f, y0 + 0.42f, y0 + 0.48f);
            R.box(u + 0.18f, u + 0.22f, d - 0.22f, d + 0.22f, y0 + 0.48f, y0 + 0.95f);
        }
    }
}

static void counselTable(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    b.color(110, 70, 40, MAT_INDOOR_WOOD);
    R.box(p.u0, p.u1, p.d0, p.d1, p.h - 0.04f, p.h);
    b.color(80, 50, 28, MAT_INDOOR);
    R.box(p.u0 + 0.05f, p.u0 + 0.12f, p.d0 + 0.05f, p.d1 - 0.05f, 0.0f, p.h - 0.04f);
    R.box(p.u1 - 0.12f, p.u1 - 0.05f, p.d0 + 0.05f, p.d1 - 0.05f, 0.0f, p.h - 0.04f);
    b.color(235, 232, 220, MAT_INDOOR);   // papers
    R.box(p.u0 + 0.5f, p.u0 + 0.8f, p.d0 + 0.2f, p.d0 + 0.6f, p.h, p.h + 0.01f);
    for (float u = p.u0 + 0.6f; u < p.u1 - 0.4f; u += 1.0f) {   // chairs on the gallery side
        b.color(40, 22, 18, MAT_INDOOR);
        R.box(u - 0.22f, u + 0.22f, p.d0 - 0.65f, p.d0 - 0.2f, 0.44f, 0.5f);
        R.box(u - 0.22f, u + 0.22f, p.d0 - 0.68f, p.d0 - 0.62f, 0.5f, 1.0f);
    }
}

static void barRail(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    b.color(120, 76, 44, MAT_INDOOR);
    R.box(p.u0, p.u1, p.d0 - 0.02f, p.d1 + 0.02f, p.h - 0.08f, p.h);
    b.color(95, 58, 32, MAT_INDOOR_WOOD);
    for (float u = p.u0 + 0.05f; u < p.u1; u += 0.18f) R.box(u, u + 0.05f, p.d0, p.d1, 0.08f, p.h - 0.08f);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, 0.08f);
}

static void pew(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    b.color(110, 70, 40, MAT_INDOOR_WOOD);
    R.box(p.u0, p.u1, p.d0, p.d1 - 0.1f, 0.42f, 0.47f);                  // seat
    R.box(p.u0, p.u1, p.d0 - 0.05f, p.d0, 0.47f, p.h);                    // back (people face the bench, +d)
    b.color(85, 52, 28, MAT_INDOOR);
    R.box(p.u0, p.u0 + 0.06f, p.d0 - 0.05f, p.d1 - 0.1f, 0.0f, p.h - 0.1f);   // end panels
    R.box(p.u1 - 0.06f, p.u1, p.d0 - 0.05f, p.d1 - 0.1f, 0.0f, p.h - 0.1f);
}

// ---------------------------------------------------------------- precinct

// Interview room: steel table bolted down, two chairs, a ring on the table, the one-way mirror
static void interviewTable(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    float um = (p.u0 + p.u1) * 0.5f;
    b.color(150, 154, 158, MAT_CHROME);
    R.box(p.u0, p.u1, p.d0, p.d1, p.h - 0.04f, p.h);
    b.color(60, 62, 66, MAT_INDOOR);
    R.box(um - 0.06f, um + 0.06f, (p.d0 + p.d1) * 0.5f - 0.06f, (p.d0 + p.d1) * 0.5f + 0.06f, 0.0f, p.h - 0.04f);
    R.box(um - 0.3f, um + 0.3f, (p.d0 + p.d1) * 0.5f - 0.3f, (p.d0 + p.d1) * 0.5f + 0.3f, 0.0f, 0.03f);
    b.color(170, 172, 176, MAT_CHROME);   // cuff ring
    R.box(um - 0.05f, um + 0.05f, p.d1 - 0.2f, p.d1 - 0.12f, p.h, p.h + 0.04f);
    // Chairs: the officer's (front) and the prisoner's (back)
    for (int k = 0; k < 2; ++k) {
        float cd = k == 0 ? p.d0 - 0.45f : p.d1 + 0.45f, bk = k == 0 ? cd - 0.22f : cd + 0.22f;
        b.color(40, 42, 46, MAT_INDOOR);
        R.box(um - 0.22f, um + 0.22f, cd - 0.22f, cd + 0.22f, 0.42f, 0.47f);
        R.box(um - 0.22f, um + 0.22f, bk - 0.02f, bk + 0.02f, 0.47f, 0.92f);
        b.color(120, 124, 128, MAT_CHROME);
        R.box(um - 0.2f, um - 0.17f, cd - 0.2f, cd + 0.2f, 0.0f, 0.42f);
        R.box(um + 0.17f, um + 0.2f, cd - 0.2f, cd + 0.2f, 0.0f, 0.42f);
    }
    // One-way mirror on the left wall of the room, and a camera up in the corner
    float wu = p.u0 - 1.79f;
    b.color(28, 32, 40, MAT_CHROME);
    R.box(wu, wu + 0.02f, p.d0 - 1.2f, p.d1 + 0.2f, 1.0f, 2.2f);
    b.color(70, 72, 76, MAT_INDOOR);
    R.box(wu, wu + 0.04f, p.d0 - 1.25f, p.d1 + 0.25f, 0.96f, 1.0f);
    R.box(wu, wu + 0.04f, p.d0 - 1.25f, p.d1 + 0.25f, 2.2f, 2.24f);
    b.color(30, 30, 32, MAT_INDOOR);
    R.box(p.u1 + 1.5f, p.u1 + 1.75f, R.r.depth - 0.3f, R.r.depth - 0.05f, R.r.height - 0.35f, R.r.height - 0.15f);
    b.color(220, 40, 40, MAT_GLOW);
    R.box(p.u1 + 1.52f, p.u1 + 1.56f, R.r.depth - 0.32f, R.r.depth - 0.29f, R.r.height - 0.22f, R.r.height - 0.19f);
}

// Roll call: a block of plastic chairs on steel legs, two rows, facing the podium (-d)
static void musterChairs(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    for (float d = p.d0 + 0.3f; d < p.d1; d += 0.75f)
        for (float u = p.u0 + 0.3f; u < p.u1; u += 0.6f) {
            b.color(30, 50, 100, MAT_INDOOR);
            R.box(u - 0.22f, u + 0.22f, d - 0.2f, d + 0.2f, 0.44f, 0.49f);
            R.box(u - 0.22f, u + 0.22f, d + 0.18f, d + 0.22f, 0.49f, 0.88f);
            b.color(110, 112, 116, MAT_CHROME);
            R.box(u - 0.2f, u - 0.18f, d - 0.18f, d + 0.2f, 0.0f, 0.44f);
            R.box(u + 0.18f, u + 0.2f, d - 0.18f, d + 0.2f, 0.0f, 0.44f);
        }
}

// ER waiting chairs: rows of linked seats on a steel beam, facing the nurses' station (+d).
// Seat centers: u = u0 + 0.25 + 0.5 i, d = d0 + 0.35 + 0.8 j (people sit there).
static void waitingChairs(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    for (float d = p.d0 + 0.35f; d < p.d1; d += 0.8f) {
        b.color(110, 112, 116, MAT_CHROME);
        R.box(p.u0 + 0.05f, p.u1 - 0.05f, d - 0.03f, d + 0.03f, 0.3f, 0.34f);   // the beam
        for (float u = p.u0 + 0.25f; u < p.u1 - 0.1f; u += 0.5f) {
            b.color(40, 70, 120, MAT_INDOOR);
            R.box(u - 0.2f, u + 0.2f, d - 0.18f, d + 0.18f, 0.40f, 0.45f);                 // seat
            R.box(u - 0.2f, u + 0.2f, d - 0.22f, d - 0.18f, 0.45f, 0.82f);                 // back (toward the door)
            b.color(110, 112, 116, MAT_CHROME);
            R.box(u - 0.02f, u + 0.02f, d - 0.02f, d + 0.02f, 0.0f, 0.3f);                  // leg
        }
    }
}

// Podium with the sector map and the BOLO board on the wall behind it
static void podium(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    b.color(110, 72, 42, MAT_INDOOR_WOOD);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, p.h - 0.1f);
    b.color(140, 95, 58, MAT_INDOOR);
    R.box(p.u0 - 0.05f, p.u1 + 0.05f, p.d0 - 0.05f, p.d1 + 0.12f, p.h - 0.1f, p.h);
    b.color(225, 190, 90, MAT_CHROME);   // seal on the front
    R.box((p.u0 + p.u1) * 0.5f - 0.13f, (p.u0 + p.u1) * 0.5f + 0.13f, p.d1 + 0.001f, p.d1 + 0.01f, 0.6f, 0.86f);
    // Map of the precinct's sectors and the BOLO board, on the back of the lobby wall (facing +d)
    float d = 9.42f, um = (p.u0 + p.u1) * 0.5f;   // on the back face of the lobby wall
    b.color(235, 232, 220, MAT_INDOOR);
    R.wallDFacing(d, um - 3.2f, um - 1.0f, 1.2f, 2.6f, 1.0f);
    static const uint8_t SC[4][3] = {{220, 120, 110}, {120, 170, 220}, {130, 200, 130}, {230, 200, 110}};
    for (int k = 0; k < 4; ++k) {
        b.color(SC[k][0], SC[k][1], SC[k][2], MAT_INDOOR);
        float u0 = um - 3.1f + (k % 2) * 1.0f, y0 = 1.3f + (k / 2) * 0.62f;
        R.wallDFacing(d + 0.002f, u0, u0 + 0.95f, y0, y0 + 0.58f, 1.0f);
    }
    b.color(60, 60, 64, MAT_INDOOR);
    for (int k = 0; k < 5; ++k) R.wallDFacing(d + 0.004f, um - 3.1f + k * 0.48f, um - 3.08f + k * 0.48f, 1.3f, 2.5f, 1.0f);
    b.color(150, 110, 70, MAT_INDOOR);
    R.wallDFacing(d, um + 1.0f, um + 3.2f, 1.2f, 2.6f, 1.0f);
    for (int k = 0; k < 4; ++k) {
        float u0 = um + 1.15f + (k % 2) * 1.05f, y0 = 1.3f + (k / 2) * 0.62f;
        b.color(240, 238, 228, MAT_INDOOR);
        R.wallDFacing(d + 0.002f, u0, u0 + 0.85f, y0, y0 + 0.55f, 1.0f);
        b.color(90, 80, 70, MAT_INDOOR);
        R.wallDFacing(d + 0.004f, u0 + 0.1f, u0 + 0.4f, y0 + 0.12f, y0 + 0.45f, 1.0f);
        b.color(30, 30, 34, MAT_INDOOR);
        R.wallDFacing(d + 0.004f, u0 + 0.47f, u0 + 0.78f, y0 + 0.36f, y0 + 0.4f, 1.0f);
        R.wallDFacing(d + 0.004f, u0 + 0.47f, u0 + 0.72f, y0 + 0.26f, y0 + 0.29f, 1.0f);
    }
    b.color(20, 20, 24, MAT_INDOOR);
    R.text(um - 2.1f, d + 0.006f, 2.65f, R.r.inward, 0.16f, "SECTORS", true);
    b.color(190, 30, 30, MAT_INDOOR);
    R.text(um + 2.1f, d + 0.006f, 2.65f, R.r.inward, 0.16f, "BOLO", true);
}
// Inside wall, floor to ceiling, with a wood wainscot and baseboards on both faces
static void partition(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    b.color(190, 196, 184, MAT_INDOOR);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, p.h - 0.01f, false);
    b.color(120, 80, 50, MAT_INDOOR_WOOD);
    R.box(p.u0 - 0.03f, p.u1 + 0.03f, p.d0 - 0.03f, p.d1 + 0.03f, 0.0f, 1.05f);
    b.color(40, 38, 36, MAT_INDOOR);
    R.box(p.u0 - 0.04f, p.u1 + 0.04f, p.d0 - 0.04f, p.d1 + 0.04f, 0.0f, 0.12f, false);
}

// Row of grey steel lockers with vents, handles and a name card
static void lockers(RoomBuilder& R, const Prop& p, uint32_t seed) {
    MeshBuilder& b = R.b;
    bool alongD = (p.d1 - p.d0) > (p.u1 - p.u0);
    float len = alongD ? p.d1 - p.d0 : p.u1 - p.u0;
    int n = (int)(len / 0.45f);
    float w = len / n;
    b.color(92, 100, 108, MAT_PAINT);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, p.h);
    b.color(40, 40, 42, MAT_INDOOR);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, 0.1f, false);
    for (int k = 0; k < n; ++k) {
        float a = (alongD ? p.d0 : p.u0) + k * w;
        // The front face: the side away from the wall
        float f = alongD ? p.u1 + 0.005f : p.d0 - 0.005f;
        bool open = h01(seed + k * 31u) > 0.92f;
        b.color(70, 76, 84, MAT_PAINT);   // door seams
        if (alongD) R.box(p.u1 - 0.01f, f, a, a + 0.015f, 0.12f, p.h - 0.04f, false);
        else R.box(a, a + 0.015f, f, p.d0 + 0.01f, 0.12f, p.h - 0.04f, false);
        b.color(45, 48, 52, MAT_INDOOR);  // vents near the top
        for (int v = 0; v < 4; ++v) {
            float y = p.h - 0.3f - v * 0.05f;
            if (alongD) R.box(p.u1, f + 0.002f, a + 0.1f, a + w - 0.1f, y, y + 0.02f, false);
            else R.box(a + 0.1f, a + w - 0.1f, f - 0.002f, p.d0, y, y + 0.02f, false);
        }
        b.color(170, 172, 176, MAT_CHROME);   // handle
        if (alongD) R.box(p.u1, f + 0.03f, a + w - 0.1f, a + w - 0.07f, 1.0f, 1.2f);
        else R.box(a + w - 0.1f, a + w - 0.07f, f - 0.03f, p.d0, 1.0f, 1.2f);
        b.color(235, 232, 220, MAT_INDOOR);   // name card
        if (alongD) R.box(p.u1, f + 0.002f, a + 0.12f, a + 0.28f, 1.5f, 1.58f, false);
        else R.box(a + 0.12f, a + 0.28f, f - 0.002f, p.d0, 1.5f, 1.58f, false);
        if (open) {   // one door left ajar, a jacket inside
            b.color(92, 100, 108, MAT_PAINT);
            if (alongD) R.box(p.u1, p.u1 + 0.3f, a + 0.02f, a + 0.04f, 0.12f, p.h - 0.05f);
            else R.box(a + 0.02f, a + 0.04f, p.d0 - 0.3f, p.d0, 0.12f, p.h - 0.05f);
            b.color(25, 30, 55, MAT_INDOOR);
            if (alongD) R.box(p.u1 - 0.05f, p.u1 + 0.004f, a + 0.08f, a + w - 0.08f, 0.9f, 1.75f, false);
            else R.box(a + 0.08f, a + w - 0.08f, p.d0 - 0.004f, p.d0 + 0.05f, 0.9f, 1.75f, false);
        }
    }
}

// Holding cell bars: flat steel bands top, middle and bottom, round bars between
static void cellBars(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    float um = (p.u0 + p.u1) * 0.5f;
    b.color(70, 78, 86, MAT_PAINT);
    const float bands[3] = {0.05f, 1.1f, 2.35f};
    for (int k = 0; k < 3; ++k) R.box(um - 0.04f, um + 0.04f, p.d0, p.d1, bands[k], bands[k] + 0.07f);
    R.box(um - 0.05f, um + 0.05f, p.d0, p.d1, 2.42f, p.h);   // steel panel up to the ceiling
    for (float d = p.d0 + 0.06f; d < p.d1 - 0.03f; d += 0.14f)
        b.cylinder(R.P(um, d, 0.0f), 0.016f, 2.42f, 5, false);
    R.box(um - 0.05f, um + 0.05f, p.d0, p.d0 + 0.06f, 0.0f, 2.42f);
    R.box(um - 0.05f, um + 0.05f, p.d1 - 0.06f, p.d1, 0.0f, 2.42f);
}

// Cell furniture: a steel bench along the back wall and a steel toilet in the corner
static void cellInside(RoomBuilder& R, const HoldingCell& c, int idx, float d0, float d1) {
    MeshBuilder& b = R.b;
    float W = R.r.width;
    b.color(150, 154, 158, MAT_CHROME);
    R.box(W - 0.6f, W, d0 + 0.3f, d1 - 1.2f, 0.42f, 0.47f);
    b.color(60, 62, 66, MAT_INDOOR);
    R.box(W - 0.55f, W - 0.05f, d0 + 0.4f, d0 + 0.5f, 0.0f, 0.42f);
    R.box(W - 0.55f, W - 0.05f, d1 - 1.4f, d1 - 1.3f, 0.0f, 0.42f);
    b.color(170, 174, 178, MAT_CHROME);
    R.box(W - 0.55f, W - 0.05f, d1 - 0.75f, d1 - 0.1f, 0.0f, 0.42f);
    R.box(W - 0.2f, W - 0.02f, d1 - 0.7f, d1 - 0.15f, 0.42f, 0.9f);
    // Cell letter over the door, on the corridor side
    b.color(20, 20, 24, MAT_INDOOR);
    R.box(c.barsU - 0.08f, c.barsU - 0.06f, c.d0 - 0.2f, c.d1 + 0.2f, 2.55f, 2.88f);
    b.color(240, 220, 80, MAT_INDOOR);
    char t[8] = {'C', 'E', 'L', 'L', ' ', (char)('A' + idx), 0, 0};   // (no stdio here: it defines 'quad' on PS3/Vita)
    R.text(c.barsU - 0.085f, (c.d0 + c.d1) * 0.5f, 2.62f, R.r.across * -1.0f, 0.2f, t, true);
}

// The rank board: five brass plates, each with the rank's insignia and name
static void rankBoard(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    float u = 0.01f;
    b.color(70, 45, 28, MAT_INDOOR_WOOD);
    R.box(0.0f, 0.06f, p.d0, p.d1, p.h - 2.0f + 0.4f, p.h + 0.05f);
    b.color(20, 30, 70, MAT_INDOOR);
    R.box(0.0f, 0.065f, p.d0 + 0.08f, p.d1 - 0.08f, p.h - 1.6f + 0.05f, p.h - 0.03f);
    // Rows read from 'start' toward the other end (whichever way is left-to-right for the reader)
    Vec2 facing = R.r.across;
    Vec3 along = R.readAlong(facing);
    float sg = along.dot(Vec3(R.r.inward.x, 0, R.r.inward.z)) > 0 ? 1.0f : -1.0f;
    float start = sg > 0 ? p.d0 : p.d1;
    b.color(225, 200, 120, MAT_INDOOR);
    R.text(0.066f, (p.d0 + p.d1) * 0.5f, p.h - 0.22f, facing, 0.11f, "HUDSON CITY POLICE - RANKS", true);
    for (int k = 0; k < RANK_COUNT; ++k) {
        float y = p.h - 0.45f - k * 0.24f;
        b.color(200, 165, 80, MAT_CHROME);
        R.box(u, 0.075f, p.d0 + 0.2f, p.d1 - 0.2f, y - 0.1f, y + 0.1f);
        // Insignia: chevrons up to sergeant, then bars
        b.color(30, 40, 90, MAT_INDOOR);
        float ic = start + sg * 0.42f;
        if (k == 0) R.box(0.076f, 0.08f, ic - 0.09f, ic + 0.09f, y - 0.06f, y + 0.06f);
        else if (k <= 2) for (int c = 0; c < k + 1; ++c) R.box(0.076f, 0.08f, ic - 0.09f, ic + 0.09f, y - 0.07f + c * 0.05f, y - 0.045f + c * 0.05f);
        else for (int c = 0; c < k - 2; ++c) R.box(0.076f, 0.08f, ic - 0.1f + c * 0.12f, ic - 0.03f + c * 0.12f, y - 0.07f, y + 0.07f);
        b.color(20, 20, 24, MAT_INDOOR);
        R.text(0.077f, start + sg * 0.65f, y - 0.06f, facing, 0.12f, RANK_NAMES[k], false);
    }
}

// Booking station: counter with a fingerprint scanner, a camera on a tripod and a height chart
static void bookingStation(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    b.color(60, 62, 68, MAT_INDOOR);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, p.h - 0.04f);
    b.color(190, 186, 176, MAT_INDOOR);
    R.box(p.u0 - 0.03f, p.u1 + 0.03f, p.d0 - 0.03f, p.d1, p.h - 0.04f, p.h);
    float dm = p.d0 + 0.6f;
    b.color(25, 25, 28, MAT_INDOOR);
    R.box(p.u0 + 0.15f, p.u0 + 0.5f, dm - 0.15f, dm + 0.15f, p.h, p.h + 0.08f);
    b.color(80, 220, 120, MAT_GLOW);
    R.box(p.u0 + 0.2f, p.u0 + 0.45f, dm - 0.1f, dm + 0.1f, p.h + 0.08f, p.h + 0.085f, true);
    b.color(20, 20, 22, MAT_INDOOR);   // monitor
    R.box(p.u0 + 0.1f, p.u0 + 0.14f, p.d0 + 1.2f, p.d0 + 1.75f, p.h + 0.05f, p.h + 0.42f);
    b.color(120, 160, 220, MAT_GLOW);
    R.box(p.u0 + 0.14f, p.u0 + 0.145f, p.d0 + 1.23f, p.d0 + 1.72f, p.h + 0.08f, p.h + 0.39f, false);
    // Height chart on the back wall beside the counter, the mugshot camera hung from the ceiling facing it
    float D = R.r.depth, H = R.r.height, c0 = p.u1 + 0.3f, c1 = p.u1 + 1.5f, cm = (c0 + c1) * 0.5f;
    b.color(235, 235, 228, MAT_INDOOR);
    R.wallD(D - 0.006f, c0, c1, 0.9f, 2.2f);
    b.color(30, 30, 34, MAT_INDOOR);
    for (int k = 0; k < 14; ++k) R.wallD(D - 0.008f, c0, c0 + (k % 2 ? 0.3f : 0.45f), 0.9f + k * 0.1f, 0.91f + k * 0.1f);
    b.color(25, 25, 28, MAT_INDOOR);
    R.box(cm - 0.02f, cm + 0.02f, D - 2.62f, D - 2.58f, 1.6f, H);         // drop rod
    R.box(cm - 0.12f, cm + 0.12f, D - 2.72f, D - 2.48f, 1.42f, 1.6f);      // camera body
    b.color(60, 60, 66, MAT_CHROME);
    R.box(cm - 0.05f, cm + 0.05f, D - 2.48f, D - 2.38f, 1.46f, 1.56f);     // lens toward the chart
}

static void elevators(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    float D = R.r.depth;
    int n = 3;
    float w = (p.u1 - p.u0) / n;
    for (int i = 0; i < n; ++i) {
        float u0 = p.u0 + i * w + 0.25f, u1 = p.u0 + (i + 1) * w - 0.25f;
        b.color(120, 110, 95, MAT_INDOOR);                                 // stone surround
        R.box(u0 - 0.12f, u1 + 0.12f, D - 0.1f, D, 0.0f, 2.55f, false);
        b.color(200, 202, 206, MAT_CHROME);                                 // brushed steel doors
        R.wallD(D - 0.105f, u0, (u0 + u1) * 0.5f - 0.005f, 0.0f, 2.35f);
        R.wallD(D - 0.105f, (u0 + u1) * 0.5f + 0.005f, u1, 0.0f, 2.35f);
        b.color(255, 170, 60, MAT_GLOW);                                    // floor indicator
        R.wallD(D - 0.106f, (u0 + u1) * 0.5f - 0.15f, (u0 + u1) * 0.5f + 0.15f, 2.40f, 2.50f);
        b.color(230, 230, 240, MAT_GLOW);                                   // call button
        R.wallD(D - 0.103f, u1 + 0.25f, u1 + 0.31f, 1.1f, 1.2f);
    }
}

// Two stacked stainless deck ovens with dials and a glowing slot
static void oven(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    b.color(170, 172, 176, MAT_CHROME);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, 0.25f);                       // legs / base
    for (int k = 0; k < 2; ++k) {
        float y0 = 0.3f + k * 0.62f;
        b.color(185, 187, 190, MAT_CHROME);
        R.box(p.u0, p.u1, p.d0, p.d1, y0, y0 + 0.55f);
        b.color(255, 140, 60, MAT_GLOW);                               // hot slot of the deck door
        R.box(p.u0 - 0.01f, p.u0 + 0.005f, p.d0 + 0.3f, p.d1 - 0.3f, y0 + 0.22f, y0 + 0.27f, false);
        b.color(30, 30, 32, MAT_INDOOR);                               // door handle
        R.box(p.u0 - 0.06f, p.u0, p.d0 + 0.4f, p.d1 - 0.4f, y0 + 0.4f, y0 + 0.43f);
    }
    b.color(120, 122, 126, MAT_INDOOR);                                // hood above
    R.box(p.u0 - 0.2f, p.u1, p.d0 - 0.1f, p.d1 + 0.1f, 2.3f, 2.7f);
}

// Small table with a red-checked cloth and two chairs
static void cafeTable(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    float um = (p.u0 + p.u1) * 0.5f, dm = (p.d0 + p.d1) * 0.5f;
    b.color(30, 30, 32, MAT_INDOOR);
    b.cylinder(R.P(um, dm, 0.0f), 0.04f, p.h, 6);
    b.color(200, 40, 40, MAT_INDOOR);
    R.box(um - 0.4f, um + 0.4f, dm - 0.4f, dm + 0.4f, p.h - 0.03f, p.h);
    b.color(240, 236, 228, MAT_INDOOR);                                // checks
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            if ((i + j) % 2 == 0) R.box(um - 0.4f + i * 0.2f, um - 0.2f + i * 0.2f, dm - 0.4f + j * 0.2f, dm - 0.2f + j * 0.2f, p.h, p.h + 0.003f);
    b.color(120, 80, 48, MAT_INDOOR);
    for (int s = -1; s <= 1; s += 2) {
        float cd = dm + s * 0.62f;
        R.box(um - 0.2f, um + 0.2f, cd - 0.2f, cd + 0.2f, 0.42f, 0.46f);
        float bk = cd + s * 0.18f;
        R.box(um - 0.2f, um + 0.2f, bk - 0.02f, bk + 0.02f, 0.46f, 0.9f);
        b.color(30, 30, 32, MAT_INDOOR);
        R.box(um - 0.18f, um - 0.15f, cd - 0.18f, cd + 0.18f, 0.0f, 0.42f);
        R.box(um + 0.15f, um + 0.18f, cd - 0.18f, cd + 0.18f, 0.0f, 0.42f);
        b.color(120, 80, 48, MAT_INDOOR);
    }
}

static void bench(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    b.color(120, 80, 48, MAT_INDOOR);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.42f, p.h);
    R.box(p.u0, p.u0 + 0.06f, p.d0, p.d1, p.h, p.h + 0.45f);
    b.color(30, 30, 32, MAT_INDOOR);
    for (int k = 0; k < 2; ++k) {
        float d = k == 0 ? p.d0 + 0.1f : p.d1 - 0.16f;
        R.box(p.u0 + 0.05f, p.u1 - 0.05f, d, d + 0.06f, 0.0f, 0.42f);
    }
}

// ER bay: a hospital bed (head to the back wall) with rails, a monitor on a pole, and a curtain on a
// ceiling track down both sides (pleated: alternating light and shade), pulled back at the front.
static void erBay(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    float cu = (p.u0 + p.u1) * 0.5f;
    float bu0 = cu - 0.5f, bu1 = cu + 0.5f, bd0 = p.d1 - 2.25f, bd1 = p.d1 - 0.15f;
    b.color(185, 188, 194, MAT_CHROME);   // frame and legs on casters
    R.box(bu0, bu1, bd0, bd1, 0.42f, 0.5f);
    for (int k = 0; k < 4; ++k) {
        float u = (k & 1) ? bu1 - 0.05f : bu0, d = (k & 2) ? bd1 - 0.05f : bd0;
        R.box(u, u + 0.05f, d, d + 0.05f, 0.05f, 0.42f);
    }
    b.color(235, 236, 238, MAT_INDOOR);   // mattress and sheet
    R.box(bu0 + 0.03f, bu1 - 0.03f, bd0 + 0.03f, bd1 - 0.03f, 0.5f, 0.64f);
    b.color(150, 185, 215, MAT_INDOOR);   // blanket over the lower half
    R.box(bu0 + 0.02f, bu1 - 0.02f, bd0 + 0.02f, bd0 + 1.15f, 0.64f, 0.67f);
    b.color(250, 250, 250, MAT_INDOOR);   // pillow
    R.box(cu - 0.32f, cu + 0.32f, bd1 - 0.5f, bd1 - 0.12f, 0.64f, 0.74f);
    b.color(170, 172, 178, MAT_CHROME);   // side rails and the raised head
    for (int sd = 0; sd < 2; ++sd) {
        float u = sd ? bu1 - 0.02f : bu0 - 0.01f;
        R.box(u, u + 0.03f, bd0 + 0.5f, bd1 - 0.5f, 0.7f, 0.74f);
    }
    R.box(bu0, bu1, bd1 - 0.06f, bd1, 0.5f, 1.05f);
    // Monitor on a pole by the head, glowing green trace
    float mu = bu1 + 0.35f;
    b.color(60, 62, 66, MAT_CHROME);
    R.box(mu - 0.02f, mu + 0.02f, bd1 - 0.3f, bd1 - 0.26f, 0.0f, 1.65f);
    b.color(28, 28, 30, MAT_INDOOR);
    R.box(mu - 0.18f, mu + 0.18f, bd1 - 0.34f, bd1 - 0.2f, 1.45f, 1.75f);
    b.color(80, 230, 120, MAT_GLOW);
    R.box(mu - 0.15f, mu + 0.15f, bd1 - 0.345f, bd1 - 0.34f, 1.52f, 1.68f, false);
    // Curtain track and the pleated curtains down both sides (open at the front)
    float top = p.h, cz0 = p.d0 + 0.6f;
    b.color(200, 202, 206, MAT_CHROME);
    R.box(p.u0, p.u0 + 0.04f, cz0, p.d1, top - 0.04f, top);
    R.box(p.u1 - 0.04f, p.u1, cz0, p.d1, top - 0.04f, top);
    R.box(p.u0, p.u1, cz0, cz0 + 0.04f, top - 0.04f, top);
    for (int sd = 0; sd < 2; ++sd) {
        float u = sd ? p.u1 - 0.03f : p.u0 + 0.01f;
        int k = 0;
        for (float d = cz0; d < p.d1 - 0.05f; d += 0.18f, ++k) {
            if (k % 2) b.color(150, 200, 185, MAT_INDOOR); else b.color(175, 220, 205, MAT_INDOOR);
            R.box(u + (k % 2 ? 0.0f : 0.02f), u + (k % 2 ? 0.02f : 0.04f), d, minf(d + 0.18f, p.d1), 0.35f, top - 0.06f);
        }
    }
    // The front curtain bunched up against one side
    b.color(160, 210, 195, MAT_INDOOR);
    R.box(p.u0 + 0.02f, p.u0 + 0.35f, cz0 + 0.02f, cz0 + 0.12f, 0.35f, top - 0.06f);
}

static void planter(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    b.color(60, 58, 56, MAT_INDOOR);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, p.h);
    Vec3 c = R.P((p.u0 + p.u1) * 0.5f, (p.d0 + p.d1) * 0.5f, p.h);
    b.color(70, 50, 35, MAT_INDOOR);
    b.cylinder(c, 0.05f, 1.0f, 6);
    b.color(60, 120, 55, MAT_INDOOR);
    for (int k = 0; k < 5; ++k) {
        float a = k * 1.3f;
        b.sphere(c + Vec3(cosf(a) * 0.22f, 1.0f + (k % 3) * 0.22f, sinf(a) * 0.22f), 0.3f, 8, 6);
    }
}

static void flags(RoomBuilder& R, const Prop& p) {
    MeshBuilder& b = R.b;
    for (int k = 0; k < 2; ++k) {
        Vec3 base = R.P(p.u0 + 0.15f + k * 0.4f, (p.d0 + p.d1) * 0.5f, 0.0f);
        b.color(190, 160, 80, MAT_CHROME);
        b.cylinder(base, 0.15f, 0.05f, 10);
        b.cylinder(base, 0.02f, p.h, 6);
        b.sphere(base + Vec3(0, p.h + 0.04f, 0), 0.04f, 6, 4);
        // Hanging flag: stripes (US) or blue field (city)
        Vec3 side = Vec3(R.r.inward.x, 0, R.r.inward.z) * -1.0f;
        for (int st = 0; st < 7; ++st) {
            if (k == 0) { if (st % 2) b.color(235, 235, 230, MAT_INDOOR); else b.color(170, 30, 40, MAT_INDOOR); }
            else b.color(30, 60, 150, MAT_INDOOR);
            float y1 = p.h - 0.05f - st * 0.14f, y0 = y1 - 0.14f;
            Vec3 a = base + Vec3(0, y0, 0) + side * 0.03f, c = base + Vec3(0, y1, 0) + side * 0.03f;
            Vec3 d = a + side * 0.55f + Vec3(0, -0.05f, 0), e = c + side * 0.55f + Vec3(0, -0.05f, 0);
            b.quad(a, d, e, c); b.quad(c, e, d, a);
        }
    }
}

static void board(RoomBuilder& R, const Prop& p, bool precinct) {
    MeshBuilder& b = R.b;
    bool onSide = (p.u1 - p.u0) < (p.d1 - p.d0);
    float y0 = p.h - 1.2f, y1 = p.h;
    if (precinct && !onSide) {
        // City seal on the wall behind the desk
        b.color(30, 50, 120, MAT_INDOOR);
        R.wallD(p.d0 - 0.002f, p.u0, p.u1, y0 + 0.3f, y1 + 0.5f);
        b.color(225, 190, 90, MAT_CHROME);
        R.wallD(p.d0 - 0.004f, (p.u0 + p.u1) * 0.5f - 0.45f, (p.u0 + p.u1) * 0.5f + 0.45f, y0 + 0.5f, y1 + 0.3f);
        return;
    }
    if (precinct) b.color(150, 110, 70, MAT_INDOOR); else b.color(20, 20, 24, MAT_INDOOR);
    if (onSide) R.wallU(p.u0 < 0.5f ? 0.004f : R.r.width - 0.004f, p.d0, p.d1, y0, y1);
    else R.wallD(R.r.depth - 0.004f, p.u0, p.u1, y0, y1);
    // Notices / directory lines
    for (int k = 0; k < 7; ++k) {
        float t = h01((uint32_t)(k * 19 + (int)(p.d0 * 10)));
        if (precinct) b.color(240, 238, 225, MAT_INDOOR); else b.color(220, 220, 225, MAT_GLOW);
        float a0 = lerpf(onSide ? p.d0 : p.u0, onSide ? p.d1 : p.u1, 0.08f + (k % 3) * 0.3f);
        float a1 = a0 + (precinct ? 0.22f + t * 0.1f : 0.6f);
        float yy0 = y0 + 0.15f + (k / 3) * 0.33f, yy1 = yy0 + (precinct ? 0.28f : 0.05f);
        if (onSide) R.wallU(p.u0 < 0.5f ? 0.008f : R.r.width - 0.008f, a0, a1, yy0, yy1);
        else R.wallD(R.r.depth - 0.008f, a0, a1, yy0, yy1);
    }
}

} // namespace

void buildRoom(MeshBuilder& b, const World& w, int index) {
    const Interior& r = w.interiors[index];
    RoomBuilder R(b, r);
    float W = r.width, D = r.depth, H = r.height;
    bool precinct = r.type == INT_PRECINCT, lobby = r.type == INT_LOBBY;

    // Floor, ceiling, walls
    if (r.type == INT_DELI || r.type == INT_DINER || r.type == INT_PIZZA) b.color(235, 232, 225, MAT_INDOOR_TILE);
    else if (precinct || r.type == INT_COURT) b.color(150, 110, 75, MAT_INDOOR_WOOD);
    else if (r.type == INT_HOSPITAL) b.color(214, 216, 210, MAT_INDOOR);   // speckled vinyl
    else b.color(205, 200, 190, MAT_INDOOR);   // polished stone
    R.panel(R.P(0, 0, 0), R.P(W, 0, 0), R.P(W, D, 0), R.P(0, D, 0), R.P(W * 0.5f, D * 0.5f, 1.0f));
    b.color(225, 225, 220, MAT_INDOOR);
    R.panel(R.P(0, 0, H), R.P(W, 0, H), R.P(W, D, H), R.P(0, D, H), R.P(W * 0.5f, D * 0.5f, 0.0f));
    uint8_t wr = 200, wg = 195, wb = 180;
    if (r.type == INT_DINER) { wr = 215; wg = 200; wb = 160; }
    if (r.type == INT_PIZZA) { wr = 225; wg = 205; wb = 170; }
    if (lobby) { wr = 185; wg = 175; wb = 160; }
    if (precinct) { wr = 190; wg = 196; wb = 184; }
    if (r.type == INT_COURT) { wr = 214; wg = 206; wb = 186; }
    if (r.type == INT_HOSPITAL) { wr = 205; wg = 222; wb = 214; }   // pale institutional green
    b.color(wr, wg, wb, MAT_INDOOR);
    R.wallU(0.0f, 0.0f, D, 0.0f, H);
    R.wallU(W, 0.0f, D, 0.0f, H);
    R.wallD(D, 0.0f, W, 0.0f, H);
    // Lower wall: wood wainscot (diner, precinct) or stone (lobby), and baseboards everywhere
    if (r.type == INT_DINER || precinct || lobby || r.type == INT_COURT) {
        if (lobby) b.color(150, 140, 125, MAT_INDOOR); else b.color(120, 80, 50, MAT_INDOOR_WOOD);
        float top = lobby ? 1.3f : 1.05f;
        R.box(0.0f, 0.03f, 0.0f, D, 0.0f, top, true);
        R.box(W - 0.03f, W, 0.0f, D, 0.0f, top, true);
        R.box(0.0f, W, D - 0.03f, D, 0.0f, top, true);
    }
    b.color(40, 38, 36, MAT_INDOOR);
    R.box(0.0f, 0.02f, 0.0f, D, 0.0f, 0.12f, true);
    R.box(W - 0.02f, W, 0.0f, D, 0.0f, 0.12f, true);
    R.box(0.0f, W, D - 0.02f, D, 0.0f, 0.12f, true);
    // Inside of the front wall (with a doorway), the door jambs and the lintel
    b.color(wr, wg, wb, MAT_INDOOR);
    float g0 = r.doorU - r.doorHalf, g1 = r.doorU + r.doorHalf, dh = 2.4f;
    R.wallD(0.0f, 0.0f, g0, 0.0f, H);
    R.wallD(0.0f, g1, W, 0.0f, H);
    R.wallD(0.0f, g0, g1, dh, H);
    b.color(150, 152, 156, MAT_CHROME);
    R.box(g0 - 0.06f, g0, -0.31f, 0.0f, 0.0f, dh, true);
    R.box(g1, g1 + 0.06f, -0.31f, 0.0f, 0.0f, dh, true);
    R.box(g0 - 0.06f, g1 + 0.06f, -0.31f, 0.0f, dh, dh + 0.08f, true);
    // Threshold
    b.color(120, 120, 124, MAT_INDOOR);
    R.box(g0, g1, -0.31f, 0.0f, -0.01f, 0.012f, true);
    // Exit sign over the door, inside
    b.color(230, 40, 40, MAT_GLOW);
    R.box(r.doorU - 0.2f, r.doorU + 0.2f, 0.0f, 0.06f, dh + 0.2f, dh + 0.38f, true);

    ceilingLights(R, lobby || r.type == INT_COURT ? 3.0f : 2.4f);
    if (r.type == INT_COURT) {
        b.color(60, 45, 30, MAT_INDOOR);
        R.text(W * 0.5f, D - 0.01f, 4.75f, r.inward * -1.0f, 0.24f, "IN GOD WE TRUST", true);
    }
    if (lobby) {
        // Big pendant lights and a stone reception backdrop
        for (float u = W * 0.25f; u < W; u += W * 0.5f) {
            Vec3 c = R.P(u, D * 0.5f, H - 1.2f);
            b.color(30, 30, 32, MAT_INDOOR);
            b.cylinder(c + Vec3(0, 0.3f, 0), 0.01f, 0.9f, 4);
            b.color(255, 235, 200, MAT_GLOW);
            b.sphere(c, 0.28f, 12, 8);
        }
    }
    if (r.type == INT_DELI) {
        // Hand-painted posters and a sale banner
        static const uint8_t pc[4][3] = {{240, 200, 40}, {220, 40, 40}, {40, 150, 220}, {80, 190, 80}};
        for (int k = 0; k < 4; ++k) {
            b.color(pc[k][0], pc[k][1], pc[k][2], MAT_INDOOR);
            float d0 = 1.0f + k * 1.4f;
            if (d0 + 0.8f > D - 1.0f) break;
            R.wallU(0.006f, d0, d0 + 0.8f, 1.7f, 2.4f);
        }
    }
    if (r.type == INT_PIZZA) {
        // Menu board over the counter and green-white-red stripe around the room
        b.color(25, 25, 28, MAT_INDOOR);
        R.wallD(D - 0.005f, W - 3.4f, W - 0.2f, 2.0f, 2.9f);
        b.color(235, 230, 215, MAT_GLOW);
        for (int k = 0; k < 5; ++k) R.wallD(D - 0.01f, W - 3.2f, W - 1.6f + (k % 2) * 0.8f, 2.2f + k * 0.13f, 2.24f + k * 0.13f);
        static const uint8_t st[3][3] = {{40, 140, 70}, {240, 240, 235}, {200, 40, 40}};
        for (int k = 0; k < 3; ++k) {
            b.color(st[k][0], st[k][1], st[k][2], MAT_INDOOR);
            R.wallU(0.006f, 0.0f, D, 1.3f + k * 0.08f, 1.38f + k * 0.08f);
        }
    }
    if (r.type == INT_HOSPITAL) {
        // Corner guards, a blue stripe at hand height, EMERGENCY over the bays and a red line on the floor
        b.color(60, 110, 170, MAT_INDOOR);
        R.wallU(0.006f, 0.0f, D, 0.95f, 1.05f);
        R.wallU(W - 0.006f, 0.0f, D, 0.95f, 1.05f);
        b.color(200, 30, 36, MAT_INDOOR);
        R.box(W * 0.5f - 0.06f, W * 0.5f + 0.06f, 0.4f, D - 3.6f, 0.0f, 0.004f, true);
        b.color(30, 70, 140, MAT_INDOOR);
        R.text(W * 0.5f, D - 0.01f, 2.75f, r.inward * -1.0f, 0.22f, "EMERGENCY - TREATMENT", true);
    }
    if (r.type == INT_DINER) {
        b.color(190, 192, 198, MAT_CHROME);   // chrome trim band around the room
        R.box(0.0f, 0.035f, 0.0f, D, 1.05f, 1.1f, true);
        R.box(W - 0.035f, W, 0.0f, D, 1.05f, 1.1f, true);
        // Framed photos
        for (float d = 1.4f; d < D - 4.0f; d += 2.15f) {
            b.color(30, 24, 20, MAT_INDOOR);
            R.wallU(0.005f, d + 0.4f, d + 1.2f, 1.6f, 2.2f);
            b.color(140, 130, 115, MAT_INDOOR);
            R.wallU(0.008f, d + 0.48f, d + 1.12f, 1.68f, 2.12f);
        }
    }

    for (int k = 0; k < r.propCount; ++k) {
        const Prop& p = r.props[k];
        switch (p.kind) {
            case PROP_COUNTER: counter(R, p, r.type == INT_DELI); break;
            case PROP_SHELF: gondola(R, p, (uint32_t)(index * 7 + k)); break;
            case PROP_FRIDGE: fridges(R, p); break;
            case PROP_WALL_RACK: wallRack(R, p); break;
            case PROP_COFFEE: coffeeStation(R, p); break;
            case PROP_BOOTH: booth(R, p); break;
            case PROP_DINER_COUNTER: dinerCounter(R, p); break;
            case PROP_BACK_BAR: backBar(R, p); break;
            case PROP_DESK: desk(R, p, precinct); break;
            case PROP_ELEVATORS: elevators(R, p); break;
            case PROP_BENCH: bench(R, p); break;
            case PROP_PLANTER: planter(R, p); break;
            case PROP_FLAGS: flags(R, p); break;
            case PROP_BOARD: board(R, p, precinct || r.type == INT_COURT); break;
            case PROP_OVEN: oven(R, p); break;
            case PROP_TABLE: cafeTable(R, p); break;
            case PROP_PARTITION: partition(R, p); break;
            case PROP_LOCKERS: lockers(R, p, (uint32_t)(k * 97)); break;
            case PROP_CELL_BARS: cellBars(R, p); break;
            case PROP_RANK_BOARD: rankBoard(R, p); break;
            case PROP_BOOKING: bookingStation(R, p); break;
            case PROP_INTERVIEW: interviewTable(R, p); break;
            case PROP_MUSTER: if (r.type == INT_HOSPITAL) waitingChairs(R, p); else musterChairs(R, p); break;
            case PROP_PODIUM: podium(R, p); break;
            case PROP_EVIDENCE: evidenceWindow(R, p); break;
            case PROP_JUDGE: judgeBench(R, p); break;
            case PROP_WITNESS: witnessStand(R, p); break;
            case PROP_JURY: juryBox(R, p); break;
            case PROP_COUNSEL: counselTable(R, p); break;
            case PROP_BAR: barRail(R, p); break;
            case PROP_PEW: pew(R, p); break;
            case PROP_BED: erBay(R, p); break;
            default: break;
        }
    }
    if (precinct) {
        // Lobby windows from the inside: frames and blinds with daylight / street light coming through
        for (int sd = -1; sd <= 1; sd += 2)
            for (int k = 0; k < 4; ++k) {
                float wu = r.doorU + sd * (4.0f + k * 2.4f);
                if (wu - 0.9f < 0.0f || wu + 0.9f > W) continue;
                b.color(235, 228, 205, MAT_GLOW);
                R.wallD(0.004f, wu - 0.7f, wu + 0.7f, 0.75f, 2.95f);
                b.color(160, 150, 130, MAT_INDOOR);
                for (float yy = 0.82f; yy < 2.9f; yy += 0.12f) R.box(wu - 0.7f, wu + 0.7f, 0.006f, 0.03f, yy, yy + 0.03f, true);
                b.color(110, 72, 42, MAT_INDOOR_WOOD);
                R.box(wu - 0.82f, wu + 0.82f, 0.0f, 0.12f, 0.68f, 0.75f);
                R.box(wu - 0.82f, wu - 0.7f, 0.0f, 0.06f, 0.75f, 2.95f);
                R.box(wu + 0.7f, wu + 0.82f, 0.0f, 0.06f, 0.75f, 2.95f);
                R.box(wu - 0.82f, wu + 0.82f, 0.0f, 0.06f, 2.95f, 3.05f);
            }
        float bw1 = 9.4f, mid = (bw1 + D) * 0.5f;
        cellInside(R, w.cells[0], 0, bw1, mid - 0.1f);
        cellInside(R, w.cells[1], 1, mid + 0.1f, D);
    }
}

// Glass shop door in an aluminum frame with a push bar. Hinge at the origin, opens along +X, 1 m wide.
void buildShopDoor(MeshData* m) {
    MeshBuilder b(m);
    const float w = 1.0f, h = 2.3f, t = 0.05f;
    b.color(150, 152, 156, MAT_CHROME);
    b.box(Vec3(0.0f, 0.0f, -t), Vec3(0.07f, h, t));            // hinge stile
    b.box(Vec3(w - 0.07f, 0.0f, -t), Vec3(w, h, t));           // lock stile
    b.box(Vec3(0.07f, h - 0.1f, -t), Vec3(w - 0.07f, h, t));   // top rail
    b.box(Vec3(0.07f, 0.0f, -t), Vec3(w - 0.07f, 0.25f, t));   // kick plate
    // (the glass itself is MESH_DOOR_GLASS, drawn see-through)
    b.color(190, 192, 198, MAT_CHROME);
    b.beam(Vec3(0.15f, 1.0f, -0.09f), Vec3(w - 0.12f, 1.0f, -0.09f), 0.035f);   // push bar
    b.beam(Vec3(0.15f, 1.0f, -0.09f), Vec3(0.15f, 1.0f, -t), 0.03f);
    b.beam(Vec3(w - 0.12f, 1.0f, -0.09f), Vec3(w - 0.12f, 1.0f, -t), 0.03f);
    b.color(220, 200, 60);                                     // "OPEN" sticker
    b.quad(Vec3(0.35f, 1.5f, -0.012f), Vec3(0.65f, 1.5f, -0.012f), Vec3(0.65f, 1.62f, -0.012f), Vec3(0.35f, 1.62f, -0.012f));
    b.finish();
}

// The shop door's glass pane, drawn blended (tinted, mostly see-through). Same frame of reference as the door.
void buildShopDoorGlass(MeshData* m) {
    MeshBuilder b(m);
    const float w = 1.0f, h = 2.3f;
    b.color(170, 195, 210, MAT_GLOW);
    b.quad(Vec3(0.07f, 0.25f, -0.01f), Vec3(w - 0.07f, 0.25f, -0.01f), Vec3(w - 0.07f, h - 0.1f, -0.01f), Vec3(0.07f, h - 0.1f, -0.01f));
    b.quad(Vec3(w - 0.07f, 0.25f, 0.01f), Vec3(0.07f, 0.25f, 0.01f), Vec3(0.07f, h - 0.1f, 0.01f), Vec3(w - 0.07f, h - 0.1f, 0.01f));
    b.finish();
}

// Holding cell door: bars in a steel frame. Hinge at the origin, the door runs along +X (1.2 m).
void buildCellDoor(MeshData* m) {
    MeshBuilder b(m);
    const float w = 1.2f, h = 2.4f;
    b.color(70, 78, 86, MAT_PAINT);
    b.box(Vec3(0.0f, 0.0f, -0.04f), Vec3(0.06f, h, 0.04f));
    b.box(Vec3(w - 0.06f, 0.0f, -0.04f), Vec3(w, h, 0.04f));
    const float bands[3] = {0.05f, 1.1f, 2.3f};
    for (int k = 0; k < 3; ++k) b.box(Vec3(0.0f, bands[k], -0.035f), Vec3(w, bands[k] + 0.07f, 0.035f));
    for (float x = 0.13f; x < w - 0.08f; x += 0.14f) b.cylinder(Vec3(x, 0.0f, 0.0f), 0.016f, h, 5, false);
    b.color(40, 40, 44, MAT_INDOOR);   // lock box and the food slot
    b.box(Vec3(w - 0.22f, 1.0f, -0.07f), Vec3(w - 0.06f, 1.25f, 0.07f));
    b.box(Vec3(0.4f, 1.0f, -0.045f), Vec3(0.8f, 1.17f, 0.045f));
    b.finish();
}

// Glowing star pinned next to the officer's current rank on the board (faces +X)
void buildRankMark(MeshData* m) {
    MeshBuilder b(m);
    b.color(255, 215, 90, MAT_GLOW);
    for (int k = 0; k < 5; ++k) {
        float a0 = k * 2.0f * PI / 5.0f, a1 = a0 + PI / 5.0f, a2 = a0 + 2.0f * PI / 5.0f;
        Vec3 c(0, 0, 0), p0(0, sinf(a0) * 0.08f, cosf(a0) * 0.08f), p1(0, sinf(a1) * 0.035f, cosf(a1) * 0.035f), p2(0, sinf(a2) * 0.08f, cosf(a2) * 0.08f);
        b.tri(c, p0, p1); b.tri(c, p1, p0);
        b.tri(c, p1, p2); b.tri(c, p2, p1);
    }
    b.finish();
}
