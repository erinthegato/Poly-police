// Enterable rooms: a bodega, a diner, an office lobby and the precinct lobby.
// The layout (and collision) comes from World::furnish; this file dresses it up.
#include "Models.h"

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
    if (precinct) b.color(110, 72, 42, MAT_INDOOR); else b.color(36, 36, 40, MAT_INDOOR);
    R.box(p.u0, p.u1, p.d0, p.d1, 0.0f, p.h - 0.04f);
    if (precinct) b.color(140, 95, 58, MAT_INDOOR); else b.color(190, 185, 175, MAT_INDOOR);
    R.box(p.u0 - 0.05f, p.u1 + 0.05f, p.d0 - 0.06f, p.d1 + 0.04f, p.h - 0.04f, p.h);
    // Raised panels on the front
    if (precinct) b.color(95, 60, 35, MAT_INDOOR); else b.color(60, 60, 66, MAT_INDOOR);
    for (float u = p.u0 + 0.15f; u + 0.6f < p.u1; u += 0.8f) R.box(u, u + 0.6f, p.d0 - 0.015f, p.d0, 0.2f, p.h - 0.2f, false);
    // Monitors near the front edge, screens facing the people working behind the desk
    for (float u = p.u0 + 0.6f; u < p.u1 - 0.3f; u += 1.6f) {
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
    }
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
    else if (precinct) b.color(150, 110, 75, MAT_INDOOR_WOOD);
    else b.color(205, 200, 190, MAT_INDOOR);   // polished stone
    R.panel(R.P(0, 0, 0), R.P(W, 0, 0), R.P(W, D, 0), R.P(0, D, 0), R.P(W * 0.5f, D * 0.5f, 1.0f));
    b.color(225, 225, 220, MAT_INDOOR);
    R.panel(R.P(0, 0, H), R.P(W, 0, H), R.P(W, D, H), R.P(0, D, H), R.P(W * 0.5f, D * 0.5f, 0.0f));
    uint8_t wr = 200, wg = 195, wb = 180;
    if (r.type == INT_DINER) { wr = 215; wg = 200; wb = 160; }
    if (r.type == INT_PIZZA) { wr = 225; wg = 205; wb = 170; }
    if (lobby) { wr = 185; wg = 175; wb = 160; }
    if (precinct) { wr = 190; wg = 196; wb = 184; }
    b.color(wr, wg, wb, MAT_INDOOR);
    R.wallU(0.0f, 0.0f, D, 0.0f, H);
    R.wallU(W, 0.0f, D, 0.0f, H);
    R.wallD(D, 0.0f, W, 0.0f, H);
    // Lower wall: wood wainscot (diner, precinct) or stone (lobby), and baseboards everywhere
    if (r.type == INT_DINER || precinct || lobby) {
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

    ceilingLights(R, lobby ? 3.0f : 2.4f);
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
            case PROP_BOARD: board(R, p, precinct); break;
            case PROP_OVEN: oven(R, p); break;
            case PROP_TABLE: cafeTable(R, p); break;
            default: break;
        }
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
    b.color(30, 40, 48, MAT_GLASS);
    b.quad(Vec3(0.07f, 0.25f, -0.01f), Vec3(w - 0.07f, 0.25f, -0.01f), Vec3(w - 0.07f, h - 0.1f, -0.01f), Vec3(0.07f, h - 0.1f, -0.01f));
    b.quad(Vec3(w - 0.07f, 0.25f, 0.01f), Vec3(0.07f, 0.25f, 0.01f), Vec3(0.07f, h - 0.1f, 0.01f), Vec3(w - 0.07f, h - 0.1f, 0.01f));
    b.color(190, 192, 198, MAT_CHROME);
    b.beam(Vec3(0.15f, 1.0f, -0.09f), Vec3(w - 0.12f, 1.0f, -0.09f), 0.035f);   // push bar
    b.beam(Vec3(0.15f, 1.0f, -0.09f), Vec3(0.15f, 1.0f, -t), 0.03f);
    b.beam(Vec3(w - 0.12f, 1.0f, -0.09f), Vec3(w - 0.12f, 1.0f, -t), 0.03f);
    b.color(220, 200, 60);                                     // "OPEN" sticker
    b.quad(Vec3(0.35f, 1.5f, -0.012f), Vec3(0.65f, 1.5f, -0.012f), Vec3(0.65f, 1.62f, -0.012f), Vec3(0.35f, 1.62f, -0.012f));
    b.finish();
}
