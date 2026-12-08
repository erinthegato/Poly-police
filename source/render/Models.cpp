// GTA IV-style procedural models: smooth-shaded cars with real trim and lights,
// rounded people with shaped heads and hands, and New York street furniture.
#include "Models.h"
#include "../game/Vehicle.h"

static Vec3 mirrorX(const Vec3& v) { return Vec3(-v.x, v.y, v.z); }

// ============================================================================ cars
// A car body is lofted through cross-sections ("stations") along its length.
struct Station {
    float z;       // along the car (negative = front)
    float hw;      // half width at the door
    float yb;      // bottom of the body (rocker)
    float belt;    // window line / hood height
    float roof;    // roof height (== belt on hood and trunk)
    float rhw;     // roof half width
    bool high;     // cabin (roof above belt)
    bool glass;    // side windows here
    bool pillar;   // the side window segment starting here is a black pillar
};

// 9 profile points from the bottom of the side up to the roof center (right side).
// Late-80s boxy: slab sides, a tight radius at the rocker, a crisp edge at the belt, flat hood
// and roof, and fairly upright glass (the Vice City look rather than modern rounded panels).
static void profile(const Station& s, Vec3 P[9]) {
    float hw = s.hw;
    P[0] = Vec3(hw * 0.94f, s.yb, s.z);
    P[1] = Vec3(hw * 0.99f, s.yb + 0.05f, s.z);
    P[2] = Vec3(hw, s.yb + 0.2f, s.z);
    // Keep the profile rising monotonically (short nose/tail stations would otherwise fold back).
    float y3 = maxf(lerpf(s.yb, s.belt, 0.8f), s.yb + 0.26f);
    float belt = maxf(s.belt, y3 + 0.03f);
    P[3] = Vec3(hw, y3, s.z);
    P[4] = Vec3(hw * 0.985f, belt, s.z);
    if (s.high) {
        P[5] = Vec3(lerpf(hw * 0.985f, s.rhw, 0.82f), lerpf(belt, s.roof, 0.82f), s.z);
        P[6] = Vec3(s.rhw, s.roof - 0.02f, s.z);
        P[7] = Vec3(s.rhw * 0.55f, s.roof, s.z);
        P[8] = Vec3(0.0f, s.roof + 0.005f, s.z);
    } else {
        P[5] = Vec3(hw * 0.93f, belt + 0.025f, s.z);
        P[6] = Vec3(hw * 0.62f, belt + 0.03f, s.z);
        P[7] = Vec3(hw * 0.31f, belt + 0.032f, s.z);
        P[8] = Vec3(0.0f, belt + 0.033f, s.z);
    }
}

// Squares up a body's stations: nearly constant width end to end, flat hood and trunk lids
// that end in an upright nose and tail, and a wider, flatter roof.
static int boxify(const Station* in, int n, Station* out) {
    float maxHw = 0.0f, midYb = 1e9f, hoodTop = 0.0f, deckTop = 0.0f;
    int firstHigh = n, lastHigh = -1;
    for (int i = 0; i < n; ++i) {
        maxHw = maxf(maxHw, in[i].hw);
        midYb = minf(midYb, in[i].yb);
        if (in[i].high) { if (i < firstHigh) firstHigh = i; lastHigh = i; }
    }
    for (int i = 0; i < n; ++i) {
        if (i < firstHigh) hoodTop = maxf(hoodTop, in[i].belt);
        if (i > lastHigh) deckTop = maxf(deckTop, in[i].belt);
    }
    for (int i = 0; i < n; ++i) {
        Station s = in[i];
        bool end = i == 0 || i == n - 1;
        s.hw = maxHw * (end ? 0.965f : 1.0f);
        s.yb = midYb + (end ? 0.05f : 0.0f);
        if (i < firstHigh) s.belt = maxf(s.belt, hoodTop - (i == 0 ? 0.09f : 0.04f));   // flat hood, upright nose
        if (i > lastHigh && lastHigh >= 0) s.belt = maxf(s.belt, deckTop - (i == n - 1 ? 0.07f : 0.03f));
        if (!s.high) s.roof = s.belt;
        else s.rhw = maxf(s.rhw, maxHw * 0.86f);
        out[i] = s;
    }
    // More upright windshield and rear glass: pull the roof's first station forward and the
    // trunk's first station back toward the cabin (not on vans and trucks, already upright)
    if (firstHigh > 0 && firstHigh < n && lastHigh >= firstHigh) {
        float rake = out[firstHigh].z - out[firstHigh - 1].z;
        if (rake > 0.35f) out[firstHigh].z = out[firstHigh - 1].z + rake * 0.62f;
        if (lastHigh + 1 < n) {
            float back = out[lastHigh + 1].z - out[lastHigh].z;
            if (back > 0.35f) out[lastHigh + 1].z = out[lastHigh].z + back * 0.6f;
        }
    }
    return n;
}

static uint8_t glassShade = 20;   // the side and windshield glass (the tow truck's cab is lighter)
static void loftCar(MeshBuilder& b, const Station* st, int n) {
    int start = b.mark();
    for (int i = 0; i + 1 < n; ++i) {
        Vec3 P[9], Q[9];
        profile(st[i], P);
        profile(st[i + 1], Q);
        for (int k = 0; k < 8; ++k) {
            bool glass = false, trim = false;
            if (k == 4 || k == 5) {
                if (st[i].glass && st[i + 1].glass) { if (st[i].pillar) trim = true; else glass = true; }
            }
            if (k >= 6 && st[i].high != st[i + 1].high) glass = st[i].glass || st[i + 1].glass;
            if (glass) b.color(glassShade, (uint8_t)(glassShade + 5 + glassShade / 4), (uint8_t)(glassShade + 12 + glassShade / 3), MAT_GLASS);
            else if (trim) b.color(14, 14, 16);
            else b.color(255, 255, 255, MAT_PAINT);
            b.quad(P[k], P[k + 1], Q[k + 1], Q[k]);
            b.quad(mirrorX(Q[k]), mirrorX(Q[k + 1]), mirrorX(P[k + 1]), mirrorX(P[k]));
        }
        b.color(22, 22, 24);
        b.quad(P[0], Q[0], mirrorX(Q[0]), mirrorX(P[0]));
    }
    // Nose and tail caps
    b.color(255, 255, 255, MAT_PAINT);
    for (int end = 0; end < 2; ++end) {
        const Station& s = st[end == 0 ? 0 : n - 1];
        Vec3 P[9];
        profile(s, P);
        Vec3 c(0, (s.yb + s.belt) * 0.5f, s.z);
        for (int k = 0; k < 8; ++k) {
            if (end == 0) { b.tri(c, P[k + 1], P[k]); b.tri(c, mirrorX(P[k]), mirrorX(P[k + 1])); }
            else { b.tri(c, P[k], P[k + 1]); b.tri(c, mirrorX(P[k + 1]), mirrorX(P[k])); }
        }
        if (end == 0) b.tri(c, P[0], mirrorX(P[0]));
        else b.tri(c, mirrorX(P[0]), P[0]);
    }
    b.smoothFrom(start, 24.0f);   // flat panels with crisp edges at the belt, hood and roof
}

// Width of the body at a given z (for placing trim on the surface).
static float halfWidthAt(const Station* st, int n, float z) {
    for (int i = 0; i + 1 < n; ++i)
        if (z >= st[i].z && z <= st[i + 1].z) {
            float t = (z - st[i].z) / maxf(st[i + 1].z - st[i].z, 1e-4f);
            return lerpf(st[i].hw, st[i + 1].hw, t);
        }
    return st[0].hw;
}

// Black arch band around each wheel opening.
static void wheelArch(MeshBuilder& b, float hw, float z, float r) {
    const int SEG = 12;
    float r0 = r + 0.025f, r1 = r + 0.085f, cy = r - 0.02f;
    b.color(12, 12, 14);
    for (int s = -1; s <= 1; s += 2) {
        float x = s * (hw + 0.004f);
        for (int i = 0; i < SEG; ++i) {
            // A squared-off arch (superellipse): straight sides and a flat top, like the boxy bodies
            float a0 = PI * i / SEG, a1 = PI * (i + 1) / SEG;
            float c0 = cosf(a0), c1 = cosf(a1), s0 = sqrtf(maxf(sinf(a0), 0.0f)), s1 = sqrtf(maxf(sinf(a1), 0.0f));
            c0 = c0 < 0.0f ? -sqrtf(-c0) : sqrtf(c0);
            c1 = c1 < 0.0f ? -sqrtf(-c1) : sqrtf(c1);
            Vec3 p0(x, cy + s0 * r0, z - c0 * r0), p1(x, cy + s1 * r0, z - c1 * r0);
            Vec3 q0(x, cy + s0 * r1, z - c0 * r1), q1(x, cy + s1 * r1, z - c1 * r1);
            if (s > 0) b.quad(p0, p1, q1, q0); else b.quad(q0, q1, p1, p0);
        }
    }
}

// Thin vertical door seam on both sides.
static void doorSeam(MeshBuilder& b, float hw, float z, float y0, float y1) {
    b.color(16, 16, 18);
    b.box(Vec3(hw - 0.001f, y0, z - 0.004f), Vec3(hw + 0.004f, y1, z + 0.004f), false);
    b.box(Vec3(-hw - 0.004f, y0, z - 0.004f), Vec3(-hw + 0.001f, y1, z + 0.004f), false);
}

static void doorHandle(MeshBuilder& b, float hw, float z, float y) {
    b.color(200, 202, 206, MAT_CHROME);
    b.roundedBox(Vec3(hw - 0.005f, y - 0.018f, z - 0.07f), Vec3(hw + 0.02f, y + 0.018f, z + 0.07f), 0.5f, 6);
    b.roundedBox(Vec3(-hw - 0.02f, y - 0.018f, z - 0.07f), Vec3(-hw + 0.005f, y + 0.018f, z + 0.07f), 0.5f, 6);
}

static void headlightCluster(MeshBuilder& b, float x0, float x1, float y0, float y1, float z) {
    for (int s = -1; s <= 1; s += 2) {
        // Square 80s units: a chrome bezel around two rectangular sealed beams
        b.color(190, 192, 196, MAT_CHROME);
        b.box(Vec3(s > 0 ? x0 : -x1, y0, z - 0.03f), Vec3(s > 0 ? x1 : -x0, y1, z + 0.06f));
        b.color(255, 248, 225, MAT_HEADLIGHT);
        float ix0 = s > 0 ? x0 + 0.03f : -x1 + 0.03f, ix1 = s > 0 ? x1 - 0.03f : -x0 - 0.03f;
        if (ix1 - ix0 > 0.26f) {   // wide enough: quad lamps
            float mid = (ix0 + ix1) * 0.5f;
            b.box(Vec3(ix0, y0 + 0.025f, z - 0.045f), Vec3(mid - 0.012f, y1 - 0.025f, z - 0.02f));
            b.box(Vec3(mid + 0.012f, y0 + 0.025f, z - 0.045f), Vec3(ix1, y1 - 0.025f, z - 0.02f));
        } else {
            b.box(Vec3(ix0, y0 + 0.025f, z - 0.045f), Vec3(ix1, y1 - 0.025f, z - 0.02f));
        }
        // Amber corner marker
        b.color(255, 150, 30, MAT_TAILLIGHT);
        float mx = s > 0 ? x1 : -x1;
        b.box(Vec3(mx - 0.02f, y0 + 0.02f, z + 0.03f), Vec3(mx + 0.02f, y1 - 0.03f, z + 0.16f));
    }
}

static void taillightCluster(MeshBuilder& b, float x0, float x1, float y0, float y1, float z) {
    for (int s = -1; s <= 1; s += 2) {
        float a = s > 0 ? x0 : -x1, c = s > 0 ? x1 : -x0;
        b.color(40, 40, 44);
        b.box(Vec3(a, y0, z - 0.05f), Vec3(c, y1, z + 0.02f));
        b.color(210, 18, 18, MAT_TAILLIGHT);
        b.box(Vec3(a + 0.02f, y0 + 0.02f, z + 0.015f), Vec3(c - 0.02f, y1 - 0.02f, z + 0.03f));
        b.color(235, 235, 235, MAT_TAILLIGHT);   // reverse lamp
        float m0 = s > 0 ? a + 0.03f : c - 0.12f;
        b.box(Vec3(m0, y0 + 0.025f, z + 0.031f), Vec3(m0 + 0.09f, y0 + 0.06f, z + 0.035f));
    }
}

static void grille(MeshBuilder& b, float w, float y0, float y1, float z, bool chrome) {
    b.color(chrome ? 195 : 30, chrome ? 197 : 30, chrome ? 202 : 32, chrome ? MAT_CHROME : MAT_PLAIN);
    b.box(Vec3(-w, y0, z - 0.04f), Vec3(w, y1, z + 0.03f));
    b.color(10, 10, 12);
    b.box(Vec3(-w + 0.03f, y0 + 0.025f, z - 0.05f), Vec3(w - 0.03f, y1 - 0.025f, z - 0.035f));
    b.color(chrome ? 185 : 45, chrome ? 187 : 45, chrome ? 192 : 48, chrome ? MAT_CHROME : MAT_PLAIN);
    for (int i = 1; i < 4; ++i) {
        float y = y0 + (y1 - y0) * i / 4.0f;
        b.box(Vec3(-w + 0.03f, y - 0.008f, z - 0.055f), Vec3(w - 0.03f, y + 0.008f, z - 0.04f));
    }
}

static void bumper(MeshBuilder& b, float hw, float y0, float y1, float z0, float z1, bool chrome) {
    // Square 80s bumper: a straight bar, chrome on the civilian cars, black on the work vehicles.
    // Built from short pieces so a crash bends it with the body (the dent shader moves vertices)
    // instead of a rigid bar poking out of a crushed corner; it barely overhangs the body.
    if (chrome) b.color(200, 202, 208, MAT_CHROME); else b.color(28, 28, 30);
    hw -= 0.05f;
    const int PIECES = 8;
    for (int i = 0; i < PIECES; ++i) {
        float xa = -hw + 2.0f * hw * i / PIECES, xb = -hw + 2.0f * hw * (i + 1) / PIECES;
        b.box(Vec3(xa, y0, z0), Vec3(xb, y1, z1));
    }
    b.color(18, 18, 20);   // rubbing strip
    float zz = z0 < -1.0f ? z0 - 0.005f : z1 - 0.01f;
    for (int i = 0; i < PIECES; ++i) {
        float xa = -hw * 0.9f + 1.8f * hw * i / PIECES, xb = -hw * 0.9f + 1.8f * hw * (i + 1) / PIECES;
        b.box(Vec3(xa, (y0 + y1) * 0.5f - 0.02f, minf(zz, zz + 0.015f)), Vec3(xb, (y0 + y1) * 0.5f + 0.02f, maxf(zz, zz + 0.015f)));
    }
}

static void sideMirrors(MeshBuilder& b, float hw, float y, float z, bool paint) {
    for (int s = -1; s <= 1; s += 2) {
        if (paint) b.color(255, 255, 255, MAT_PAINT); else b.color(24, 24, 26);
        float x0 = s > 0 ? hw + 0.03f : -hw - 0.2f, x1 = s > 0 ? hw + 0.2f : -hw - 0.03f;
        b.roundedBox(Vec3(x0, y, z), Vec3(x1, y + 0.12f, z + 0.1f), 0.5f, 8);
        b.color(24, 24, 26);
        b.beam(Vec3(s * (hw - 0.02f), y + 0.05f, z + 0.06f), Vec3(s * (hw + 0.06f), y + 0.05f, z + 0.06f), 0.03f);
        b.color(150, 170, 190, MAT_GLASS);
        float gx = s > 0 ? x0 + 0.02f : x0 + 0.02f;
        b.quad(Vec3(gx, y + 0.015f, z + 0.101f), Vec3(gx + 0.13f, y + 0.015f, z + 0.101f),
               Vec3(gx + 0.13f, y + 0.105f, z + 0.101f), Vec3(gx, y + 0.105f, z + 0.101f));
    }
}

static void plates(MeshBuilder& b, float frontZ, float frontY, float rearZ, float rearY, bool police) {
    b.color(police ? 235 : 240, 240, police ? 245 : 215);
    b.box(Vec3(-0.26f, frontY, frontZ - 0.02f), Vec3(0.26f, frontY + 0.13f, frontZ + 0.01f));
    b.box(Vec3(-0.26f, rearY, rearZ - 0.01f), Vec3(0.26f, rearY + 0.13f, rearZ + 0.02f));
    b.color(30, 40, 90);
    b.box(Vec3(-0.2f, frontY + 0.04f, frontZ - 0.025f), Vec3(0.2f, frontY + 0.09f, frontZ - 0.02f));
    b.box(Vec3(-0.2f, rearY + 0.04f, rearZ + 0.02f), Vec3(0.2f, rearY + 0.09f, rearZ + 0.025f));
}

static void exhaust(MeshBuilder& b, float x, float y, float z) {
    Vec3 C[2] = {Vec3(x, y, z - 0.2f), Vec3(x, y, z + 0.04f)};
    float R[2] = {0.035f, 0.035f};
    b.color(170, 172, 175, MAT_CHROME);
    b.tube(2, C, R, R, 2, 8, false, false);
    b.color(10, 10, 10);
    Vec3 D[2] = {Vec3(x, y, z + 0.03f), Vec3(x, y, z + 0.041f)};
    float r[2] = {0.026f, 0.026f};
    b.tube(2, D, r, r, 2, 8, false, true);
}

// The classic full-size American sedan (police interceptor and taxi).
static const Station FULLSIZE[] = {
    {-2.58f, 0.80f, 0.34f, 0.66f, 0.66f, 0.00f, false, false, false},
    {-2.50f, 0.90f, 0.30f, 0.74f, 0.74f, 0.00f, false, false, false},
    {-2.25f, 0.94f, 0.27f, 0.80f, 0.80f, 0.00f, false, false, false},
    {-1.70f, 0.97f, 0.26f, 0.86f, 0.86f, 0.00f, false, false, false},
    {-1.05f, 0.96f, 0.26f, 0.90f, 0.90f, 0.00f, false, false, false},
    {-0.45f, 0.96f, 0.26f, 0.93f, 1.43f, 0.74f, true, true, false},
    {0.25f, 0.96f, 0.26f, 0.94f, 1.47f, 0.76f, true, true, true},
    {0.37f, 0.96f, 0.26f, 0.94f, 1.47f, 0.76f, true, true, false},
    {0.95f, 0.96f, 0.26f, 0.95f, 1.45f, 0.76f, true, true, false},
    {1.62f, 0.96f, 0.27f, 0.96f, 1.04f, 0.80f, false, false, false},
    {2.15f, 0.95f, 0.28f, 0.99f, 0.99f, 0.00f, false, false, false},
    {2.45f, 0.91f, 0.31f, 0.96f, 0.96f, 0.00f, false, false, false},
    {2.58f, 0.83f, 0.36f, 0.88f, 0.88f, 0.00f, false, false, false},
};
// A shorter, rakier mid-size sedan.
static const Station MIDSIZE[] = {
    {-2.42f, 0.78f, 0.34f, 0.62f, 0.62f, 0.00f, false, false, false},
    {-2.34f, 0.86f, 0.30f, 0.70f, 0.70f, 0.00f, false, false, false},
    {-2.10f, 0.90f, 0.27f, 0.76f, 0.76f, 0.00f, false, false, false},
    {-1.55f, 0.92f, 0.26f, 0.83f, 0.83f, 0.00f, false, false, false},
    {-1.00f, 0.92f, 0.26f, 0.88f, 0.88f, 0.00f, false, false, false},
    {-0.25f, 0.92f, 0.26f, 0.92f, 1.40f, 0.70f, true, true, false},
    {0.30f, 0.92f, 0.26f, 0.93f, 1.44f, 0.72f, true, true, true},
    {0.40f, 0.92f, 0.26f, 0.93f, 1.44f, 0.72f, true, true, false},
    {0.95f, 0.92f, 0.26f, 0.94f, 1.38f, 0.72f, true, true, false},
    {1.70f, 0.91f, 0.28f, 0.97f, 1.00f, 0.76f, false, false, false},
    {2.18f, 0.89f, 0.30f, 0.98f, 0.98f, 0.00f, false, false, false},
    {2.40f, 0.80f, 0.34f, 0.90f, 0.90f, 0.00f, false, false, false},
};
static const Station SUVBODY[] = {
    {-2.50f, 0.88f, 0.44f, 0.92f, 0.92f, 0.00f, false, false, false},
    {-2.40f, 0.98f, 0.40f, 1.04f, 1.04f, 0.00f, false, false, false},
    {-1.95f, 1.01f, 0.38f, 1.10f, 1.10f, 0.00f, false, false, false},
    {-1.30f, 1.02f, 0.38f, 1.16f, 1.16f, 0.00f, false, false, false},
    {-0.70f, 1.02f, 0.38f, 1.18f, 1.78f, 0.86f, true, true, false},
    {0.15f, 1.02f, 0.38f, 1.19f, 1.82f, 0.88f, true, true, true},
    {0.26f, 1.02f, 0.38f, 1.19f, 1.82f, 0.88f, true, true, false},
    {1.20f, 1.02f, 0.38f, 1.19f, 1.82f, 0.88f, true, true, true},
    {1.32f, 1.02f, 0.38f, 1.19f, 1.82f, 0.88f, true, true, false},
    {2.30f, 1.01f, 0.40f, 1.17f, 1.76f, 0.88f, true, true, false},
    {2.45f, 0.98f, 0.44f, 1.12f, 1.12f, 0.00f, false, false, false},
    {2.52f, 0.92f, 0.48f, 1.06f, 1.06f, 0.00f, false, false, false},
};
static const Station VANBODY[] = {
    {-3.02f, 0.92f, 0.46f, 0.92f, 0.92f, 0.00f, false, false, false},
    {-2.92f, 1.04f, 0.42f, 1.06f, 1.06f, 0.00f, false, false, false},
    {-2.50f, 1.08f, 0.40f, 1.18f, 1.18f, 0.00f, false, false, false},
    {-1.85f, 1.09f, 0.40f, 1.26f, 2.20f, 1.00f, true, true, false},
    {-1.05f, 1.09f, 0.40f, 1.27f, 2.30f, 1.02f, true, true, true},
    {-0.95f, 1.10f, 0.40f, 1.27f, 2.32f, 1.04f, true, false, false},
    {2.90f, 1.10f, 0.40f, 1.27f, 2.32f, 1.04f, true, false, false},
    {3.00f, 1.08f, 0.44f, 1.25f, 2.28f, 1.02f, true, false, false},
};

// A small European-style hatchback.
static const Station COMPACT[] = {
    {-2.05f, 0.76f, 0.32f, 0.62f, 0.62f, 0.00f, false, false, false},
    {-1.98f, 0.83f, 0.29f, 0.69f, 0.69f, 0.00f, false, false, false},
    {-1.75f, 0.86f, 0.27f, 0.76f, 0.76f, 0.00f, false, false, false},
    {-1.25f, 0.87f, 0.27f, 0.84f, 0.84f, 0.00f, false, false, false},
    {-0.80f, 0.87f, 0.27f, 0.88f, 0.88f, 0.00f, false, false, false},
    {-0.20f, 0.87f, 0.27f, 0.90f, 1.42f, 0.70f, true, true, false},
    {0.35f, 0.87f, 0.27f, 0.91f, 1.46f, 0.72f, true, true, true},
    {0.45f, 0.87f, 0.27f, 0.91f, 1.46f, 0.72f, true, true, false},
    {1.35f, 0.87f, 0.28f, 0.92f, 1.44f, 0.72f, true, true, false},
    {1.92f, 0.85f, 0.30f, 0.92f, 1.36f, 0.70f, true, true, false},
    {2.05f, 0.80f, 0.34f, 0.88f, 0.88f, 0.00f, false, false, false},
};
// Long-hood, fastback muscle coupe.
static const Station COUPE[] = {
    {-2.38f, 0.80f, 0.32f, 0.62f, 0.62f, 0.00f, false, false, false},
    {-2.30f, 0.90f, 0.28f, 0.70f, 0.70f, 0.00f, false, false, false},
    {-2.05f, 0.94f, 0.26f, 0.75f, 0.75f, 0.00f, false, false, false},
    {-1.40f, 0.95f, 0.26f, 0.80f, 0.80f, 0.00f, false, false, false},
    {-0.55f, 0.95f, 0.26f, 0.84f, 0.84f, 0.00f, false, false, false},
    {0.05f, 0.95f, 0.26f, 0.86f, 1.28f, 0.70f, true, true, false},
    {0.78f, 0.95f, 0.26f, 0.87f, 1.30f, 0.70f, true, true, true},
    {0.88f, 0.95f, 0.26f, 0.87f, 1.27f, 0.68f, true, true, false},
    {1.30f, 0.95f, 0.27f, 0.88f, 1.15f, 0.62f, true, true, false},
    {1.80f, 0.94f, 0.28f, 0.90f, 0.98f, 0.55f, true, true, false},
    {2.15f, 0.93f, 0.30f, 0.92f, 0.92f, 0.00f, false, false, false},
    {2.38f, 0.86f, 0.34f, 0.86f, 0.86f, 0.00f, false, false, false},
};
// Pickup: front end and crew cab (the bed is built separately).
static const Station PICKUP_CAB[] = {
    {-2.80f, 0.90f, 0.48f, 0.94f, 0.94f, 0.00f, false, false, false},
    {-2.70f, 1.00f, 0.44f, 1.06f, 1.06f, 0.00f, false, false, false},
    {-2.30f, 1.02f, 0.42f, 1.12f, 1.12f, 0.00f, false, false, false},
    {-1.60f, 1.02f, 0.42f, 1.18f, 1.18f, 0.00f, false, false, false},
    {-0.95f, 1.02f, 0.42f, 1.20f, 1.20f, 0.00f, false, false, false},
    {-0.35f, 1.02f, 0.42f, 1.22f, 1.80f, 0.86f, true, true, false},
    {0.15f, 1.02f, 0.42f, 1.22f, 1.84f, 0.88f, true, true, true},
    {0.25f, 1.02f, 0.42f, 1.22f, 1.84f, 0.88f, true, true, false},
    {0.70f, 1.02f, 0.42f, 1.22f, 1.82f, 0.88f, true, true, false},
    {0.78f, 1.00f, 0.44f, 1.20f, 1.20f, 0.00f, false, false, false},
};
// Box truck cab (the cargo box is built separately).
static const Station TRUCK_CAB[] = {
    {-3.80f, 1.00f, 0.62f, 1.10f, 1.10f, 0.00f, false, false, false},
    {-3.70f, 1.10f, 0.58f, 1.22f, 1.22f, 0.00f, false, false, false},
    {-3.30f, 1.14f, 0.55f, 1.38f, 1.38f, 0.00f, false, false, false},
    {-2.90f, 1.15f, 0.55f, 1.44f, 2.40f, 1.05f, true, true, false},
    {-2.10f, 1.15f, 0.55f, 1.44f, 2.55f, 1.08f, true, true, false},
    {-1.62f, 1.15f, 0.55f, 1.44f, 2.55f, 1.08f, true, false, false},
    {-1.55f, 1.12f, 0.58f, 1.40f, 1.40f, 0.00f, false, false, false},
};

// Fire engine crew cab: flat nose, tall, long (the body behind it is built separately).
static const Station FIRE_CAB[] = {
    {-5.20f, 1.08f, 0.60f, 1.15f, 1.15f, 0.00f, false, false, false},
    {-5.12f, 1.20f, 0.56f, 1.30f, 1.30f, 0.00f, false, false, false},
    {-5.00f, 1.24f, 0.55f, 1.45f, 2.60f, 1.14f, true, true, false},
    {-4.10f, 1.24f, 0.55f, 1.45f, 2.75f, 1.16f, true, true, true},
    {-3.40f, 1.24f, 0.55f, 1.45f, 2.75f, 1.16f, true, true, false},
    {-2.62f, 1.24f, 0.55f, 1.45f, 2.75f, 1.16f, true, false, false},
    {-2.55f, 1.20f, 0.58f, 1.40f, 1.40f, 0.00f, false, false, false},
};

// Flat panel on the right (s = +1) or left (s = -1) side, facing outward.
static void sidePanel(MeshBuilder& b, int s, float x, float z0, float z1, float y0, float y1) {
    if (s > 0) b.quad(Vec3(x, y0, z1), Vec3(x, y0, z0), Vec3(x, y1, z0), Vec3(x, y1, z1));
    else b.quad(Vec3(-x, y0, z0), Vec3(-x, y0, z1), Vec3(-x, y1, z1), Vec3(-x, y1, z0));
}
// Flat panel facing the front (f = -1, toward -Z) or the back (f = +1).
static void endPanel(MeshBuilder& b, int f, float z, float x0, float x1, float y0, float y1) {
    if (f < 0) b.quad(Vec3(x1, y0, z), Vec3(x0, y0, z), Vec3(x0, y1, z), Vec3(x1, y1, z));
    else b.quad(Vec3(x0, y0, z), Vec3(x1, y0, z), Vec3(x1, y1, z), Vec3(x0, y1, z));
}

// Lightbar, push bumper, livery, spotlight and antennas, fitted to any body.
static void policeKit(MeshBuilder& b, const Station* st, int n) {
    int firstHigh = -1, lastHigh = -1;
    float roof = 0.0f;
    for (int i = 0; i < n; ++i) if (st[i].high) { if (firstHigh < 0) firstHigh = i; lastHigh = i; roof = maxf(roof, st[i].roof); }
    const Station& F = st[0];
    const Station& R = st[n - 1];
    float zc = st[firstHigh].z + 0.64f;
    float ry = roof - 0.005f;
    // Lightbar: low-profile with alternating red/blue modules and white takedown lights
    b.color(30, 30, 33);
    b.roundedBox(Vec3(-0.70f, ry, zc - 0.17f), Vec3(0.70f, ry + 0.06f, zc + 0.17f), 0.7f, 10);
    for (int i = 0; i < 6; ++i) {
        float x0 = -0.68f + i * 0.227f, x1 = x0 + 0.21f;
        bool takedown = i == 2 || i == 3;
        if (takedown) b.color(240, 240, 245, MAT_HEADLIGHT);
        else if (i < 3) b.color(255, 30, 30, MAT_LIGHT_RED);
        else b.color(40, 80, 255, MAT_LIGHT_BLUE);
        b.roundedBox(Vec3(x0, ry + 0.06f, zc - 0.15f), Vec3(x1, ry + 0.16f, zc + 0.15f), 0.55f, 8);
    }
    b.color(190, 192, 196, MAT_CHROME);
    b.beam(Vec3(-0.6f, ry, zc), Vec3(-0.75f, ry - 0.05f, zc), 0.03f);
    b.beam(Vec3(0.6f, ry, zc), Vec3(0.75f, ry - 0.05f, zc), 0.03f);
    // Push bumper
    float zf = F.z - 0.2f, y0 = F.yb + 0.08f;
    b.color(16, 16, 18);
    b.roundedBox(Vec3(-0.58f, y0, zf - 0.04f), Vec3(0.58f, y0 + 0.08f, zf + 0.04f), 0.6f, 8);
    b.roundedBox(Vec3(-0.58f, y0 + 0.30f, zf - 0.04f), Vec3(0.58f, y0 + 0.38f, zf + 0.04f), 0.6f, 8);
    b.beam(Vec3(-0.46f, y0 - 0.04f, zf), Vec3(-0.46f, y0 + 0.40f, zf), 0.06f);
    b.beam(Vec3(0.46f, y0 - 0.04f, zf), Vec3(0.46f, y0 + 0.40f, zf), 0.06f);
    b.beam(Vec3(-0.46f, y0 + 0.16f, zf), Vec3(-0.46f, y0 + 0.16f, zf + 0.23f), 0.05f);
    b.beam(Vec3(0.46f, y0 + 0.16f, zf), Vec3(0.46f, y0 + 0.16f, zf + 0.23f), 0.05f);
    // Livery: navy band, light blue pinstripe, door shields
    float band = st[3].yb + 0.24f;
    for (int sd = -1; sd <= 1; sd += 2) {
        float hw = halfWidthAt(st, n, (st[firstHigh].z + st[lastHigh].z) * 0.5f) + 0.012f;
        float x = sd * hw;
        b.color(24, 50, 135);
        b.box(Vec3(minf(x, x + sd * 0.012f), band, F.z + 0.4f), Vec3(maxf(x, x + sd * 0.012f), band + 0.14f, R.z - 0.35f), false);
        b.color(90, 160, 235);
        b.box(Vec3(minf(x, x + sd * 0.014f), band + 0.165f, F.z + 0.6f), Vec3(maxf(x, x + sd * 0.014f), band + 0.19f, R.z - 0.5f), false);
        float sz = st[firstHigh].z - 0.1f;
        b.color(24, 50, 135);
        b.roundedBox(Vec3(minf(x, x + sd * 0.02f), band + 0.22f, sz), Vec3(maxf(x, x + sd * 0.02f), band + 0.36f, sz + 0.15f), 0.3f, 6);
        b.color(220, 185, 80, MAT_CHROME);
        b.box(Vec3(minf(x, x + sd * 0.024f), band + 0.27f, sz + 0.05f), Vec3(maxf(x, x + sd * 0.024f), band + 0.31f, sz + 0.1f));
    }
    // A-pillar spotlight
    const Station& W = st[firstHigh];
    float sx = W.hw + 0.06f, sy = W.belt + 0.05f;
    b.color(30, 30, 32);
    b.roundedBox(Vec3(-sx - 0.05f, sy, W.z - 0.1f), Vec3(-sx + 0.05f, sy + 0.1f, W.z + 0.07f), 0.5f, 8);
    b.color(200, 200, 200, MAT_CHROME);
    b.quad(Vec3(-sx - 0.05f, sy + 0.01f, W.z - 0.101f), Vec3(-sx + 0.05f, sy + 0.01f, W.z - 0.101f),
           Vec3(-sx + 0.05f, sy + 0.09f, W.z - 0.101f), Vec3(-sx - 0.05f, sy + 0.09f, W.z - 0.101f));
    // Antennas: on the trunk lid if there is one, otherwise at the back of the roof
    b.color(15, 15, 15);
    float az, ay;
    if (R.z - st[lastHigh].z > 0.8f) { az = st[lastHigh].z + 1.05f; ay = st[lastHigh].belt + 0.06f; }
    else { az = st[lastHigh].z - 0.3f; ay = roof; }
    b.beam(Vec3(0.3f, ay, az), Vec3(0.3f, ay + 0.75f, az + 0.12f), 0.008f);
    b.beam(Vec3(-0.3f, ay, az), Vec3(-0.3f, ay + 0.75f, az + 0.12f), 0.008f);
}

// Open pickup bed behind the cab.
static void pickupBed(MeshBuilder& b) {
    float z0 = 0.80f, z1 = 2.80f, hw = 1.0f, y0 = 0.45f, y1 = 1.20f;
    b.color(255, 255, 255, MAT_PAINT);
    for (int sd = -1; sd <= 1; sd += 2) {
        sidePanel(b, sd, hw, z0, z1, y0, y1);                                   // outer bed sides
        float xi = hw - 0.07f, zl = z1 - 0.08f;
        b.color(30, 30, 32);   // bed liner, facing into the bed
        if (sd > 0) b.quad(Vec3(xi, 0.75f, z0), Vec3(xi, 0.75f, zl), Vec3(xi, y1, zl), Vec3(xi, y1, z0));
        else b.quad(Vec3(-xi, 0.75f, zl), Vec3(-xi, 0.75f, z0), Vec3(-xi, y1, z0), Vec3(-xi, y1, zl));
        b.color(255, 255, 255, MAT_PAINT);
        b.box(Vec3(sd > 0 ? xi : -hw, y1, z0), Vec3(sd > 0 ? hw : -xi, y1 + 0.03f, z1), true);   // rail cap
    }
    endPanel(b, 1, z1, -hw, hw, y0, y1);                                        // tailgate outside
    b.color(30, 30, 32);
    endPanel(b, -1, z1 - 0.08f, -hw + 0.07f, hw - 0.07f, 0.75f, y1);           // tailgate inside
    endPanel(b, 1, z0 + 0.0f, -hw + 0.07f, hw - 0.07f, 0.75f, y1);             // cab back seen from the bed
    b.color(28, 28, 30);
    b.quad(Vec3(-hw + 0.07f, 0.75f, z1 - 0.08f), Vec3(hw - 0.07f, 0.75f, z1 - 0.08f), Vec3(hw - 0.07f, 0.75f, z0), Vec3(-hw + 0.07f, 0.75f, z0));   // bed floor
    for (int i = 0; i < 6; ++i) {   // ribs in the floor
        float x = -0.75f + i * 0.3f;
        b.box(Vec3(x - 0.025f, 0.75f, z0), Vec3(x + 0.025f, 0.78f, z1 - 0.08f));
    }
    b.color(18, 18, 20);
    b.box(Vec3(-0.8f, 0.35f, z0), Vec3(0.8f, y0, z1 - 0.1f), false, true);     // frame under the bed
    // Tailgate handle and tail lights
    b.color(30, 30, 32);
    b.roundedBox(Vec3(-0.15f, 1.0f, z1), Vec3(0.15f, 1.06f, z1 + 0.03f), 0.5f, 6);
    for (int sd = -1; sd <= 1; sd += 2) {
        b.color(210, 18, 18, MAT_TAILLIGHT);
        b.box(Vec3(sd > 0 ? hw - 0.02f : -hw - 0.01f, 0.72f, z1 - 0.12f), Vec3(sd > 0 ? hw + 0.01f : -hw + 0.02f, 1.12f, z1 + 0.01f));
    }
    bumper(b, 1.04f, 0.38f, 0.56f, z1 + 0.02f, z1 + 0.22f, false);
    b.color(200, 202, 206, MAT_CHROME);
    b.roundedBox(Vec3(-1.0f, 0.42f, z1 + 0.02f), Vec3(1.0f, 0.52f, z1 + 0.2f), 0.6f, 8);
}

// Cargo box on a box truck: white panels, a company stripe in the truck's paint color, roll-up door.
static void cargoBox(MeshBuilder& b) {
    float z0 = -1.50f, z1 = 3.80f, hw = 1.20f, y0 = 0.95f, y1 = 3.40f;
    b.color(232, 232, 228);
    for (int sd = -1; sd <= 1; sd += 2) sidePanel(b, sd, hw, z0, z1, y0, y1);
    endPanel(b, -1, z0, -hw, hw, y0, y1);
    b.quad(Vec3(-hw, y1, z1), Vec3(hw, y1, z1), Vec3(hw, y1, z0), Vec3(-hw, y1, z0));   // roof
    b.color(40, 40, 42);
    b.quad(Vec3(-hw, y0, z0), Vec3(hw, y0, z0), Vec3(hw, y0, z1), Vec3(-hw, y0, z1));   // floor underside
    // Corner posts and top rails
    b.color(170, 172, 176, MAT_CHROME);
    for (int sd = -1; sd <= 1; sd += 2)
        for (int e = 0; e < 2; ++e) {
            float z = e ? z1 : z0;
            b.box(Vec3(sd * hw - 0.04f, y0, z - 0.04f), Vec3(sd * hw + 0.04f, y1 + 0.02f, z + 0.04f));
        }
    b.box(Vec3(-hw - 0.03f, y1 - 0.04f, z0), Vec3(-hw + 0.03f, y1 + 0.02f, z1));
    b.box(Vec3(hw - 0.03f, y1 - 0.04f, z0), Vec3(hw + 0.03f, y1 + 0.02f, z1));
    // Company stripe and logo panel in the paint color
    b.color(255, 255, 255, MAT_PAINT);
    for (int sd = -1; sd <= 1; sd += 2) {
        sidePanel(b, sd, hw + 0.004f, z0 + 0.3f, z1 - 0.3f, 1.55f, 1.85f);
        sidePanel(b, sd, hw + 0.004f, z0 + 1.0f, z0 + 2.6f, 2.15f, 2.95f);
        b.color(240, 240, 236);
        sidePanel(b, sd, hw + 0.008f, z0 + 1.15f, z0 + 2.45f, 2.35f, 2.75f);   // lettering block
        b.color(255, 255, 255, MAT_PAINT);
    }
    // Roll-up rear door with slats, handle, lights and an underride guard
    b.color(220, 220, 216);
    endPanel(b, 1, z1, -hw, hw, y0, y1);
    b.color(190, 190, 186);
    for (float y = y0 + 0.25f; y < y1 - 0.1f; y += 0.3f) b.box(Vec3(-hw + 0.08f, y, z1), Vec3(hw - 0.08f, y + 0.03f, z1 + 0.015f));
    b.color(30, 30, 32);
    b.box(Vec3(-0.12f, y0 + 0.15f, z1), Vec3(0.12f, y0 + 0.22f, z1 + 0.05f));
    for (int sd = -1; sd <= 1; sd += 2) {
        b.color(210, 18, 18, MAT_TAILLIGHT);
        b.roundedBox(Vec3(sd * 1.0f - 0.12f, 0.75f, z1 - 0.02f), Vec3(sd * 1.0f + 0.12f, 0.95f, z1 + 0.05f), 0.5f, 8);
        b.color(255, 150, 30, MAT_TAILLIGHT);
        b.box(Vec3(sd * hw - 0.03f, y1 - 0.12f, z1 - 0.02f), Vec3(sd * hw + 0.03f, y1 - 0.06f, z1 + 0.03f));
    }
    b.color(20, 20, 22);
    b.box(Vec3(-1.05f, 0.42f, z1 - 0.1f), Vec3(1.05f, 0.55f, z1 + 0.02f));
    b.beam(Vec3(-0.8f, 0.55f, z1 - 0.05f), Vec3(-0.8f, 0.95f, z1 - 0.05f), 0.06f);
    b.beam(Vec3(0.8f, 0.55f, z1 - 0.05f), Vec3(0.8f, 0.95f, z1 - 0.05f), 0.06f);
    // Chassis, fuel tank, side guards
    b.color(18, 18, 20);
    b.box(Vec3(-0.55f, 0.55f, -3.4f), Vec3(0.55f, 0.95f, z1 - 0.1f), false, true);
    b.color(185, 188, 194, MAT_CHROME);
    Vec3 T[2] = {Vec3(-0.85f, 0.72f, -1.2f), Vec3(-0.85f, 0.72f, 0.2f)};
    float tr[2] = {0.24f, 0.24f};
    b.tube(2, T, tr, tr, 2, 12, true, true);
    b.color(30, 30, 32);
    for (int sd = -1; sd <= 1; sd += 2) b.box(Vec3(sd * 1.12f - 0.03f, 0.55f, 0.4f), Vec3(sd * 1.12f + 0.03f, 0.8f, 1.05f));
}

// Flatbed tow truck. The car mesh has the chassis, toolboxes, mud flaps, the folded wheel-lift and
// tail lights; the tilting deck (rails, headboard with the winch and the amber beacons) is its own
// mesh (buildTowBed) so it can slide back and tip into a ramp while it loads a wreck.
static const float TOW_Z0 = -1.45f, TOW_Z1 = 3.70f, TOW_HW = 1.20f, TOW_Y0 = 0.95f, TOW_Y1 = 1.12f;
static void towChassis(MeshBuilder& b) {
    float z1 = TOW_Z1, y0 = TOW_Y0;
    b.color(18, 18, 20);
    b.box(Vec3(-0.55f, 0.55f, -3.4f), Vec3(0.55f, y0, z1 - 0.2f), false, true);
    b.color(185, 188, 194, MAT_CHROME);
    for (int sd = -1; sd <= 1; sd += 2) b.box(Vec3(sd > 0 ? 0.9f : -1.15f, 0.5f, -1.3f), Vec3(sd > 0 ? 1.15f : -0.9f, 0.93f, 0.3f));
    b.color(20, 20, 22);
    for (int sd = -1; sd <= 1; sd += 2) b.box(Vec3(sd * 1.0f - 0.25f, 0.25f, 2.55f), Vec3(sd * 1.0f + 0.25f, 0.8f, 2.58f));
    b.color(40, 41, 45);
    b.box(Vec3(-0.15f, 0.45f, z1 - 0.1f), Vec3(0.15f, 0.65f, z1 + 0.45f));
    b.box(Vec3(-0.9f, 0.4f, z1 + 0.35f), Vec3(0.9f, 0.55f, z1 + 0.5f));
    for (int sd = -1; sd <= 1; sd += 2) {
        b.color(210, 18, 18, MAT_TAILLIGHT);
        b.roundedBox(Vec3(sd * 1.0f - 0.12f, 0.78f, z1 - 0.02f), Vec3(sd * 1.0f + 0.12f, 0.93f, z1 + 0.04f), 0.5f, 8);
    }
}

void buildTowBed(MeshData* m) {
    MeshBuilder b(m);
    float z0 = TOW_Z0, z1 = TOW_Z1, hw = TOW_HW, y0 = TOW_Y0, y1 = TOW_Y1;
    // The deck: paint-coloured sides, a dark steel top with slats
    b.color(255, 255, 255, MAT_PAINT);
    b.box(Vec3(-hw, y0, z0), Vec3(hw, y1, z1), true, true);
    b.color(70, 72, 76, MAT_CHROME);
    b.box(Vec3(-hw + 0.06f, y1, z0 + 0.4f), Vec3(hw - 0.06f, y1 + 0.01f, z1 - 0.05f), false);
    b.color(45, 46, 50);
    for (float z = z0 + 0.55f; z < z1 - 0.1f; z += 0.45f) b.box(Vec3(-hw + 0.08f, y1 + 0.01f, z), Vec3(hw - 0.08f, y1 + 0.03f, z + 0.05f), false);
    // Side rails with stake pockets
    b.color(30, 30, 33);
    for (int sd = -1; sd <= 1; sd += 2) {
        b.box(Vec3(sd * hw - 0.05f, y1, z0 + 0.4f), Vec3(sd * hw + 0.05f, y1 + 0.08f, z1));
        for (float z = z0 + 0.8f; z < z1; z += 0.9f) b.box(Vec3(sd * hw - 0.06f, y0 + 0.02f, z), Vec3(sd * hw + 0.06f, y1, z + 0.1f));
    }
    // Headboard: a frame with a mesh panel, the winch drum and the beacons
    b.color(40, 41, 45);
    b.box(Vec3(-hw, y1, z0), Vec3(hw, 2.45f, z0 + 0.12f));
    b.color(90, 92, 96, MAT_CHROME);
    for (float x = -hw + 0.2f; x < hw - 0.1f; x += 0.22f) b.box(Vec3(x, y1 + 0.1f, z0 + 0.12f), Vec3(x + 0.03f, 2.35f, z0 + 0.14f), false);
    b.color(30, 30, 32);
    {
        Vec3 T[2] = {Vec3(-0.45f, y1 + 0.22f, z0 + 0.45f), Vec3(0.45f, y1 + 0.22f, z0 + 0.45f)};
        float tr[2] = {0.16f, 0.16f};
        b.tube(0, T, tr, tr, 2, 10, true, true);
    }
    b.color(150, 150, 150, MAT_CHROME);   // the winch cable running back along the deck
    b.beam(Vec3(0.0f, y1 + 0.2f, z0 + 0.6f), Vec3(0.0f, y1 + 0.06f, z1 - 0.3f), 0.012f);
    b.color(30, 30, 33);
    b.roundedBox(Vec3(-1.0f, 2.45f, z0 - 0.05f), Vec3(1.0f, 2.52f, z0 + 0.2f), 0.7f, 10);
    for (int i = 0; i < 4; ++i) {
        b.color(255, 150, 20, i % 2 ? MAT_LIGHT_BLUE : MAT_LIGHT_RED);   // amber on both phases
        b.roundedBox(Vec3(-0.96f + i * 0.5f, 2.52f, z0 - 0.03f), Vec3(-0.6f + i * 0.5f, 2.66f, z0 + 0.18f), 0.6f, 8);
    }
    b.finish();
}

// Light modules: red (MAT_LIGHT_RED) and white flashing on the other phase (MAT_LIGHT_BLUE slot).
static void flasher(MeshBuilder& b, const Vec3& mn, const Vec3& mx, bool red) {
    if (red) b.color(255, 30, 30, MAT_LIGHT_RED);
    else b.color(255, 255, 255, MAT_LIGHT_BLUE);
    b.roundedBox(mn, mx, 0.5f, 8);
}

// Box ambulance: white box with a red stripe, star of life, corner flashers, rear doors.
static void ambulanceBox(MeshBuilder& b) {
    float z0 = -1.50f, z1 = 3.05f, hw = 1.18f, y0 = 0.95f, y1 = 3.0f;
    b.color(238, 238, 236);
    for (int sd = -1; sd <= 1; sd += 2) sidePanel(b, sd, hw, z0, z1, y0, y1);
    endPanel(b, -1, z0, -hw, hw, y0, y1);
    b.quad(Vec3(-hw, y1, z1), Vec3(hw, y1, z1), Vec3(hw, y1, z0), Vec3(-hw, y1, z0));
    b.color(40, 40, 42);
    b.quad(Vec3(-hw, y0, z0), Vec3(hw, y0, z0), Vec3(hw, y0, z1), Vec3(-hw, y0, z1));
    // Red stripe and lettering block, the star of life in blue
    for (int sd = -1; sd <= 1; sd += 2) {
        b.color(200, 25, 30);
        sidePanel(b, sd, hw + 0.004f, z0, z1, 1.45f, 1.75f);
        b.color(200, 25, 30);
        sidePanel(b, sd, hw + 0.004f, z0 + 0.4f, z0 + 2.4f, 2.25f, 2.45f);   // "AMBULANCE" band
        b.color(30, 70, 170);
        float zc = z1 - 0.9f;
        sidePanel(b, sd, hw + 0.006f, zc - 0.07f, zc + 0.07f, 2.05f, 2.65f);
        sidePanel(b, sd, hw + 0.007f, zc - 0.3f, zc + 0.3f, 2.28f, 2.42f);
    }
    // Rear doors with windows, step bumper, lights
    b.color(228, 228, 226);
    endPanel(b, 1, z1, -hw, hw, y0, y1);
    b.color(25, 30, 36, MAT_GLASS);
    for (int sd = -1; sd <= 1; sd += 2) b.box(Vec3(sd > 0 ? 0.15f : -0.85f, 2.0f, z1), Vec3(sd > 0 ? 0.85f : -0.15f, 2.6f, z1 + 0.01f));
    b.color(150, 150, 150);
    b.box(Vec3(-0.01f, y0 + 0.05f, z1), Vec3(0.01f, y1 - 0.05f, z1 + 0.015f));
    for (int sd = -1; sd <= 1; sd += 2) {
        b.color(210, 18, 18, MAT_TAILLIGHT);
        b.roundedBox(Vec3(sd * 1.0f - 0.12f, 1.05f, z1 - 0.02f), Vec3(sd * 1.0f + 0.12f, 1.25f, z1 + 0.05f), 0.5f, 8);
    }
    b.color(20, 20, 22);
    b.box(Vec3(-1.05f, 0.5f, z1 - 0.1f), Vec3(1.05f, 0.65f, z1 + 0.25f));
    // Flashers on all four top corners and the front of the box
    for (int sd = -1; sd <= 1; sd += 2)
        for (int e = 0; e < 2; ++e) {
            float z = e ? z1 - 0.12f : z0 + 0.06f;
            flasher(b, Vec3(sd * hw - (sd > 0 ? 0.2f : 0.0f), y1 - 0.3f, z - 0.08f), Vec3(sd * hw + (sd > 0 ? 0.0f : 0.2f), y1 - 0.05f, z + 0.08f), (sd > 0) == (e == 0));
        }
    flasher(b, Vec3(-0.5f, y1 - 0.25f, z0 - 0.06f), Vec3(-0.1f, y1 - 0.08f, z0 + 0.02f), true);
    flasher(b, Vec3(0.1f, y1 - 0.25f, z0 - 0.06f), Vec3(0.5f, y1 - 0.08f, z0 + 0.02f), false);
    // Chassis
    b.color(18, 18, 20);
    b.box(Vec3(-0.55f, 0.55f, -3.4f), Vec3(0.55f, 0.95f, z1 - 0.1f), false, true);
}

// Fire engine body: red compartments with chrome roll-up doors, hose bed, a ladder on top.
static void fireBody(MeshBuilder& b) {
    float z0 = -2.55f, z1 = 5.2f, hw = 1.25f, y0 = 0.9f, y1 = 2.65f;
    b.color(255, 255, 255, MAT_PAINT);
    for (int sd = -1; sd <= 1; sd += 2) sidePanel(b, sd, hw, z0, z1, y0, y1);
    endPanel(b, -1, z0, -hw, hw, y0, y1 + 0.35f);
    endPanel(b, 1, z1, -hw, hw, y0, y1);
    b.quad(Vec3(-hw, y1, z1), Vec3(hw, y1, z1), Vec3(hw, y1, z0), Vec3(-hw, y1, z0));
    b.color(40, 40, 42);
    b.quad(Vec3(-hw, y0, z0), Vec3(hw, y0, z0), Vec3(hw, y0, z1), Vec3(-hw, y0, z1));
    // Compartment doors (brushed metal) and a white stripe
    for (int sd = -1; sd <= 1; sd += 2) {
        b.color(190, 192, 196, MAT_CHROME);
        for (int k = 0; k < 4; ++k) {
            float za = z0 + 0.3f + k * 1.85f;
            sidePanel(b, sd, hw + 0.005f, za, za + 1.6f, 1.15f, 2.45f);
        }
        b.color(240, 240, 236);
        sidePanel(b, sd, hw + 0.008f, z0, z1, 0.98f, 1.08f);
        b.color(30, 30, 32);   // pump panel
        sidePanel(b, sd, hw + 0.009f, z0 + 0.05f, z0 + 0.28f, 1.1f, 2.5f);
    }
    // Ladder: two rails with rungs, on brackets above the body
    b.color(205, 207, 212, MAT_CHROME);
    for (int sd = -1; sd <= 1; sd += 2) {
        b.beam(Vec3(sd * 0.55f, y1 + 0.45f, -4.2f), Vec3(sd * 0.55f, y1 + 0.45f, z1 + 0.4f), 0.07f);
        b.beam(Vec3(sd * 0.55f, y1, z0 + 0.5f), Vec3(sd * 0.55f, y1 + 0.45f, z0 + 0.5f), 0.06f);
        b.beam(Vec3(sd * 0.55f, y1, z1 - 0.6f), Vec3(sd * 0.55f, y1 + 0.45f, z1 - 0.6f), 0.06f);
    }
    for (float z = -4.0f; z < z1 + 0.3f; z += 0.35f) b.beam(Vec3(-0.55f, y1 + 0.45f, z), Vec3(0.55f, y1 + 0.45f, z), 0.035f);
    // Hose bed and rear step
    b.color(150, 30, 30);
    b.box(Vec3(-0.9f, y1, z1 - 2.2f), Vec3(0.9f, y1 + 0.2f, z1 - 0.1f));
    b.color(185, 188, 194, MAT_CHROME);
    b.box(Vec3(-1.1f, 0.6f, z1), Vec3(1.1f, 0.68f, z1 + 0.45f));
    for (int sd = -1; sd <= 1; sd += 2) {
        b.color(210, 18, 18, MAT_TAILLIGHT);
        b.roundedBox(Vec3(sd * 1.0f - 0.12f, 1.0f, z1 - 0.02f), Vec3(sd * 1.0f + 0.12f, 1.2f, z1 + 0.05f), 0.5f, 8);
        flasher(b, Vec3(sd * 1.0f - 0.12f, 2.3f, z1 - 0.02f), Vec3(sd * 1.0f + 0.12f, 2.5f, z1 + 0.06f), sd > 0);
    }
    // Lightbar on the cab roof and flashers on the front corners
    b.color(30, 30, 33);
    b.roundedBox(Vec3(-1.0f, 2.74f, -4.9f), Vec3(1.0f, 2.8f, -4.55f), 0.7f, 10);
    for (int i = 0; i < 6; ++i) {
        float x0 = -0.98f + i * 0.33f;
        flasher(b, Vec3(x0, 2.8f, -4.88f), Vec3(x0 + 0.3f, 2.95f, -4.57f), i % 2 == 0);
    }
    for (int sd = -1; sd <= 1; sd += 2) flasher(b, Vec3(sd * 1.1f - 0.1f, 1.1f, -5.25f), Vec3(sd * 1.1f + 0.1f, 1.3f, -5.15f), sd > 0);
    // Chrome front bumper and the chassis
    b.color(205, 207, 212, MAT_CHROME);
    b.roundedBox(Vec3(-1.2f, 0.45f, -5.55f), Vec3(1.2f, 0.75f, -5.2f), 0.6f, 8);
    b.color(18, 18, 20);
    b.box(Vec3(-0.6f, 0.5f, -5.1f), Vec3(0.6f, 0.9f, z1 - 0.1f), false, true);
}

// City bus: rounded body, a band of windows, two doors on the curb side, LED destination sign.
static void buildBus(MeshBuilder& b) {
    const float hw = 1.27f, z0 = -6.0f, z1 = 6.0f;
    b.color(255, 255, 255, MAT_PAINT);
    int s0 = b.mark();
    b.roundedBox(Vec3(-hw, 0.35f, z0), Vec3(hw, 2.95f, z1), 0.82f, 20);
    b.smoothFrom(s0, 40.0f);
    // Window band: dark frame, then glass panes with pillars between
    float wy0 = 1.28f, wy1 = 2.36f;
    for (int sd = -1; sd <= 1; sd += 2) {
        b.color(16, 18, 20);
        sidePanel(b, sd, hw + 0.004f, z0 + 0.4f, z1 - 0.5f, wy0 - 0.04f, wy1 + 0.04f);
        b.color(24, 32, 40, MAT_GLASS);
        for (float z = z0 + 0.55f; z + 1.3f < z1 - 0.5f; z += 1.45f) {
            bool door = sd > 0 && ((z < z0 + 1.6f) || (z > -0.6f && z < 0.9f));
            if (door) continue;
            sidePanel(b, sd, hw + 0.008f, z, z + 1.32f, wy0, wy1);
        }
        // Livery: blue stripe with a light blue pinstripe
        b.color(22, 64, 150);
        sidePanel(b, sd, hw + 0.004f, z0 + 0.3f, z1 - 0.2f, 0.72f, 1.0f);
        b.color(110, 170, 230);
        sidePanel(b, sd, hw + 0.004f, z0 + 0.3f, z1 - 0.2f, 1.05f, 1.11f);
    }
    // Doors on the curb side (right): tall glass panels in black frames
    for (int d = 0; d < 2; ++d) {
        float dz0 = d == 0 ? z0 + 0.35f : -0.5f, dz1 = dz0 + 1.25f;
        b.color(16, 18, 20);
        sidePanel(b, 1, hw + 0.006f, dz0, dz1, 0.42f, 2.42f);
        b.color(30, 40, 50, MAT_GLASS);
        sidePanel(b, 1, hw + 0.010f, dz0 + 0.05f, (dz0 + dz1) * 0.5f - 0.02f, 0.5f, 2.36f);
        sidePanel(b, 1, hw + 0.010f, (dz0 + dz1) * 0.5f + 0.02f, dz1 - 0.05f, 0.5f, 2.36f);
    }
    // Front: big windshield, LED destination sign, headlights, bumper
    b.color(24, 32, 40, MAT_GLASS);
    endPanel(b, -1, z0 - 0.006f, -1.12f, 1.12f, 1.05f, 2.55f);
    b.color(10, 10, 12);
    endPanel(b, -1, z0 - 0.006f, -1.12f, 1.12f, 2.58f, 2.88f);
    b.color(255, 170, 40, MAT_GLOW);
    endPanel(b, -1, z0 - 0.009f, -0.9f, 0.9f, 2.63f, 2.83f);
    b.color(22, 64, 150);
    endPanel(b, -1, z0 - 0.006f, -1.2f, 1.2f, 0.72f, 0.98f);
    for (int sd = -1; sd <= 1; sd += 2) {
        b.color(190, 192, 196, MAT_CHROME);
        b.roundedBox(Vec3(sd * 0.92f - 0.16f, 0.55f, z0 - 0.04f), Vec3(sd * 0.92f + 0.16f, 0.72f, z0 + 0.02f), 0.6f, 8);
        b.color(255, 248, 225, MAT_HEADLIGHT);
        b.roundedBox(Vec3(sd * 0.92f - 0.13f, 0.575f, z0 - 0.055f), Vec3(sd * 0.92f + 0.13f, 0.695f, z0 - 0.03f), 0.5f, 8);
        // Mirrors on long arms
        b.color(20, 20, 22);
        b.beam(Vec3(sd * (hw - 0.05f), 2.6f, z0 + 0.2f), Vec3(sd * (hw + 0.25f), 2.45f, z0 - 0.35f), 0.04f);
        b.roundedBox(Vec3(sd * (hw + 0.25f) - 0.08f, 2.0f, z0 - 0.42f), Vec3(sd * (hw + 0.25f) + 0.08f, 2.45f, z0 - 0.3f), 0.5f, 8);
    }
    b.color(28, 28, 30);
    b.roundedBox(Vec3(-hw - 0.02f, 0.3f, z0 - 0.12f), Vec3(hw + 0.02f, 0.52f, z0 + 0.1f), 0.6f, 10);
    // Rear: small back window, engine grille, tall tail lights, bumper
    b.color(24, 32, 40, MAT_GLASS);
    endPanel(b, 1, z1 + 0.006f, -0.95f, 0.95f, 1.95f, 2.5f);
    b.color(20, 20, 22);
    endPanel(b, 1, z1 + 0.006f, -0.9f, 0.9f, 0.6f, 1.4f);
    b.color(60, 60, 62);
    for (float y = 0.7f; y < 1.35f; y += 0.1f) b.box(Vec3(-0.88f, y, z1), Vec3(0.88f, y + 0.03f, z1 + 0.02f));
    for (int sd = -1; sd <= 1; sd += 2) {
        b.color(210, 18, 18, MAT_TAILLIGHT);
        b.roundedBox(Vec3(sd * 1.08f - 0.1f, 0.65f, z1 - 0.02f), Vec3(sd * 1.08f + 0.1f, 1.55f, z1 + 0.04f), 0.5f, 8);
    }
    b.color(28, 28, 30);
    b.roundedBox(Vec3(-hw - 0.02f, 0.3f, z1 - 0.1f), Vec3(hw + 0.02f, 0.52f, z1 + 0.12f), 0.6f, 10);
    // Roof air conditioning pod
    b.color(220, 220, 218);
    b.roundedBox(Vec3(-0.85f, 2.9f, -1.0f), Vec3(0.85f, 3.18f, 2.2f), 0.7f, 12);
    b.color(60, 62, 64);
    b.box(Vec3(-0.6f, 3.18f, -0.6f), Vec3(0.6f, 3.19f, 1.8f));
    // Wheel arches
    wheelArch(b, hw + 0.002f, -4.0f, 0.52f);
    wheelArch(b, hw + 0.002f, 2.6f, 0.52f);
    plates(b, z0 - 0.12f, 0.36f, z1 + 0.12f, 0.36f, false);
}

void buildCarModel(MeshData* m, int model) {
    MeshBuilder b(m);
    if (model == MODEL_BUS) { buildBus(b); b.finish(); return; }
    const Station* st;
    int n;
#define USE(T) st = T; n = sizeof(T) / sizeof(Station)
    switch (model) {
        case MODEL_SEDAN: USE(MIDSIZE); break;
        case MODEL_SUV: case MODEL_POLICE_SUV: USE(SUVBODY); break;
        case MODEL_VAN: USE(VANBODY); break;
        case MODEL_COMPACT: USE(COMPACT); break;
        case MODEL_COUPE: USE(COUPE); break;
        case MODEL_PICKUP: USE(PICKUP_CAB); break;
        case MODEL_BOX_TRUCK: case MODEL_AMBULANCE: case MODEL_TOW: USE(TRUCK_CAB); break;
        case MODEL_FIRETRUCK: USE(FIRE_CAB); break;
        default: USE(FULLSIZE); break;
    }
#undef USE
    Station boxed[16];
    if (n <= 16) { boxify(st, n, boxed); st = boxed; }
    glassShade = model == MODEL_TOW ? 78 : 20;   // see-through cab glass on the tow truck
    loftCar(b, st, n);
    glassShade = 20;
    const CarShape& cs = carShape(model);
    const Station& F = st[0];
    const Station& R = st[n - 1];
    bool police = isPoliceModel(model);
    bool ambulance = model == MODEL_AMBULANCE, fire = model == MODEL_FIRETRUCK, tow = model == MODEL_TOW;
    bool truck = model == MODEL_BOX_TRUCK || ambulance || fire || tow, pickup = model == MODEL_PICKUP;
    bool suvLike = model == MODEL_SUV || model == MODEL_POLICE_SUV;

    // Wheel arches
    wheelArch(b, halfWidthAt(st, n, cs.wheelFrontZ), cs.wheelFrontZ, cs.wheelRadius);
    if (truck) wheelArch(b, 1.202f, cs.wheelRearZ, cs.wheelRadius);
    else if (pickup) wheelArch(b, 1.002f, cs.wheelRearZ, cs.wheelRadius);
    else wheelArch(b, halfWidthAt(st, n, cs.wheelRearZ), cs.wheelRearZ, cs.wheelRadius);

    // Front: lights, grille, bumper
    float frontLightY = F.belt - 0.08f;
    float lx0 = minf(0.46f, F.hw * 0.5f), lx1 = minf(0.80f, F.hw * 0.86f);
    headlightCluster(b, lx0, lx1, frontLightY - 0.1f, frontLightY + 0.04f, st[1].z + 0.02f);
    grille(b, minf(0.36f, lx0 - 0.06f), frontLightY - 0.14f, frontLightY + 0.05f, st[1].z,
           !police && model != MODEL_VAN && model != MODEL_COMPACT);
    bumper(b, F.hw + 0.08f, F.yb - 0.06f, F.yb + 0.16f, F.z - 0.08f, F.z + 0.22f, !police && !suvLike && !truck && !pickup);
    // Rear: tail lights, bumper, plate, exhaust
    if (pickup) pickupBed(b);
    else if (ambulance) ambulanceBox(b);
    else if (fire) fireBody(b);
    else if (tow) towChassis(b);
    else if (truck) cargoBox(b);
    else {
        taillightCluster(b, minf(0.40f, R.hw * 0.48f), minf(0.84f, R.hw * 0.97f), R.belt - 0.22f, R.belt - 0.06f, R.z - 0.02f);
        bumper(b, R.hw + 0.08f, R.yb - 0.06f, R.yb + 0.16f, R.z - 0.22f, R.z + 0.08f, !police && !suvLike && model != MODEL_VAN);
    }
    float rearZ = pickup ? 2.80f : (ambulance ? 3.05f : (fire ? 5.2f : (tow ? 3.70f : (truck ? 3.80f : R.z))));
    plates(b, F.z - 0.08f, F.yb - 0.02f, rearZ + 0.06f, pickup || truck ? 0.6f : R.yb + 0.2f, police);
    exhaust(b, -0.55f, F.yb - 0.02f, rearZ + 0.02f);
    if (model == MODEL_COUPE) exhaust(b, 0.55f, F.yb - 0.02f, rearZ + 0.02f);

    // Doors: seams and handles
    float seamY0 = st[3].yb + 0.08f;
    if (model == MODEL_VAN) {
        doorSeam(b, 1.10f, -1.0f, seamY0, 1.26f);
        doorSeam(b, 1.10f, -0.2f, seamY0, 2.1f);
        doorSeam(b, 1.10f, 1.1f, seamY0, 2.1f);
        doorHandle(b, 1.10f, -1.15f, 1.0f);
        doorHandle(b, 1.10f, -0.05f, 1.1f);
    } else if (fire) {
        doorSeam(b, 1.24f, -4.6f, seamY0, 2.5f);
        doorSeam(b, 1.24f, -3.6f, seamY0, 2.5f);
        doorSeam(b, 1.24f, -2.7f, seamY0, 2.5f);
        doorHandle(b, 1.24f, -3.8f, 1.6f);
        doorHandle(b, 1.24f, -2.9f, 1.6f);
    } else if (truck) {
        doorSeam(b, 1.15f, -2.85f, seamY0, 2.3f);
        doorSeam(b, 1.15f, -1.75f, seamY0, 2.3f);
        doorHandle(b, 1.15f, -1.95f, 1.5f);
        // Step and grab handle
        b.color(170, 172, 176, MAT_CHROME);
        for (int sd = -1; sd <= 1; sd += 2) b.box(Vec3(sd * 1.15f - 0.12f, 0.45f, -2.6f), Vec3(sd * 1.15f + 0.12f, 0.5f, -2.0f));
    } else {
        float z0 = st[4].z + 0.05f, zb = st[6].z + 0.06f, zc = st[8].z + 0.1f;
        float hw = halfWidthAt(st, n, zb);
        float topY = st[6].belt;
        doorSeam(b, hw, z0, seamY0, topY);
        doorSeam(b, hw, zb, seamY0, topY);
        if (model != MODEL_COUPE) doorSeam(b, hw, zc, seamY0, topY);
        doorHandle(b, hw, zb - 0.15f, topY - 0.13f);
        if (model != MODEL_COUPE) doorHandle(b, hw, zc - 0.15f, topY - 0.13f);
        // Chrome window trim along the belt line
        if (!suvLike && !pickup) {
            b.color(205, 207, 212, MAT_CHROME);
            float tw = hw * 0.95f + 0.004f;
            b.box(Vec3(tw - 0.006f, topY - 0.012f, st[5].z), Vec3(tw + 0.004f, topY + 0.008f, st[8].z), true);
            b.box(Vec3(-tw - 0.004f, topY - 0.012f, st[5].z), Vec3(-tw + 0.006f, topY + 0.008f, st[8].z), true);
        }
    }
    // Side mirrors at the base of the windshield
    for (int i = 0; i + 1 < n; ++i)
        if (!st[i].high && st[i + 1].high) { sideMirrors(b, st[i].hw * 0.95f, st[i].belt + 0.04f, st[i].z + 0.12f, !police && !truck); break; }

    if (suvLike) {
        // Roof rails and black lower cladding
        if (!police) {
            b.color(200, 202, 206, MAT_CHROME);
            for (int s = -1; s <= 1; s += 2) {
                b.beam(Vec3(s * 0.72f, 1.86f, -0.5f), Vec3(s * 0.72f, 1.86f, 2.1f), 0.035f);
                b.beam(Vec3(s * 0.72f, 1.83f, -0.45f), Vec3(s * 0.72f, 1.86f, -0.4f), 0.03f);
                b.beam(Vec3(s * 0.72f, 1.83f, 2.05f), Vec3(s * 0.72f, 1.86f, 2.0f), 0.03f);
            }
        }
        b.color(26, 26, 28);
        for (int s = -1; s <= 1; s += 2) {
            float x = s * 1.025f;
            b.box(Vec3(minf(x, x + s * 0.02f), 0.38f, -1.85f), Vec3(maxf(x, x + s * 0.02f), 0.52f, 2.2f), true);
        }
    }
    if (pickup) {
        // Chrome grille surround and tow hooks
        b.color(200, 202, 206, MAT_CHROME);
        b.roundedBox(Vec3(-0.55f, frontLightY - 0.2f, F.z + 0.02f), Vec3(0.55f, frontLightY + 0.08f, F.z + 0.1f), 0.7f, 8);
        b.color(160, 20, 20);
        for (int s = -1; s <= 1; s += 2) b.box(Vec3(s * 0.6f - 0.04f, 0.42f, F.z - 0.12f), Vec3(s * 0.6f + 0.04f, 0.5f, F.z));
    }
    if (model == MODEL_COUPE) {
        // Hood scoop, twin racing stripes, ducktail spoiler
        b.color(255, 255, 255, MAT_PAINT);
        b.roundedBox(Vec3(-0.28f, 0.82f, -1.5f), Vec3(0.28f, 0.92f, -0.9f), 0.6f, 8);
        b.color(10, 10, 12);
        b.box(Vec3(-0.22f, 0.83f, -1.52f), Vec3(0.22f, 0.9f, -1.49f));
        b.color(235, 235, 232);
        for (int s = -1; s <= 1; s += 2) {
            float x0 = s > 0 ? 0.10f : -0.32f, x1 = x0 + 0.22f;
            for (int i = 0; i + 1 < n; ++i) {
                const Station& a = st[i];
                const Station& c = st[i + 1];
                float ya = (a.high ? a.roof : a.belt + 0.05f) + 0.006f, yc = (c.high ? c.roof : c.belt + 0.05f) + 0.006f;
                b.quad(Vec3(x0, ya, a.z), Vec3(x1, ya, a.z), Vec3(x1, yc, c.z), Vec3(x0, yc, c.z));
            }
        }
        b.color(255, 255, 255, MAT_PAINT);
        b.roundedBox(Vec3(-0.85f, 0.97f, 2.05f), Vec3(0.85f, 1.03f, 2.3f), 0.7f, 8);
    }
    if (truck && !fire) {
        // Amber cab marker lights and a sun visor
        b.color(255, 150, 30, MAT_TAILLIGHT);
        for (int i = -2; i <= 2; ++i) b.roundedBox(Vec3(i * 0.2f - 0.05f, 2.57f, -2.4f), Vec3(i * 0.2f + 0.05f, 2.62f, -2.3f), 0.5f, 6);
    }
    if (ambulance) {
        // Short lightbar on the cab roof
        b.color(30, 30, 33);
        b.roundedBox(Vec3(-0.8f, 2.55f, -2.7f), Vec3(0.8f, 2.6f, -2.4f), 0.7f, 10);
        for (int i = 0; i < 4; ++i) flasher(b, Vec3(-0.78f + i * 0.4f, 2.6f, -2.68f), Vec3(-0.42f + i * 0.4f, 2.74f, -2.42f), i % 2 == 0);
    }
    if (police) policeKit(b, st, n);
    else if (model == MODEL_TAXI) {
        // Boxy roof sign: a flat-sided lit box on a black base, a slightly narrower top edge
        b.color(255, 236, 170, MAT_GLOW);
        b.box(Vec3(-0.38f, 1.50f, 0.03f), Vec3(0.38f, 1.70f, 0.27f));
        b.box(Vec3(-0.34f, 1.70f, 0.05f), Vec3(0.34f, 1.73f, 0.25f));
        b.color(20, 20, 22);
        b.box(Vec3(-0.41f, 1.46f, 0.0f), Vec3(0.41f, 1.51f, 0.30f));
        for (int i = 0; i < 14; ++i) {
            float z = -1.6f + i * 0.25f;
            uint8_t c = i % 2 ? 20 : 235;
            b.color(c, c, c);
            // On the body's surface (the boxy sides are a little wider than the old round ones), so a
            // dent moves the stripe with the panel instead of leaving it floating or buried
            float sx = halfWidthAt(st, n, z + 0.125f) + 0.002f;
            b.box(Vec3(sx, 0.74f, z), Vec3(sx + 0.012f, 0.8f, z + 0.25f), false);
            b.box(Vec3(-sx - 0.012f, 0.74f, z), Vec3(-sx, 0.8f, z + 0.25f), false);
        }
    }
    b.finish();
}

// ============================================================================ wheels
// Unit wheel: radius 1, width 1, outer face toward +X. Scaled per car when drawn.
static void tire(MeshBuilder& b) {
    static const float R[] = {0.66f, 0.88f, 0.97f, 1.0f, 1.0f, 0.97f, 0.88f, 0.66f};
    static const float X[] = {-0.47f, -0.50f, -0.42f, -0.25f, 0.25f, 0.42f, 0.50f, 0.47f};
    b.color(24, 24, 26);
    int s = b.mark();
    b.latheX(R, X, 8, 18);
    b.smoothFrom(s, 45.0f);
    // Tread grooves
    b.color(12, 12, 13);
    for (int g = -1; g <= 1; g += 2) {
        static const float r2[] = {1.003f, 1.003f};
        float x2[] = {g * 0.12f - 0.03f, g * 0.12f + 0.03f};
        b.latheX(r2, x2, 2, 18);
    }
    // Brake disc and caliper behind the rim
    b.color(130, 130, 134);
    static const float dr[] = {0.0f, 0.55f, 0.55f, 0.0f};
    static const float dx[] = {0.05f, 0.05f, 0.12f, 0.12f};
    b.latheX(dr, dx, 4, 14);
    b.color(150, 25, 25);
    b.roundedBox(Vec3(0.06f, 0.3f, 0.25f), Vec3(0.2f, 0.62f, 0.45f), 0.5f, 6);
}

void buildAlloyWheel(MeshData* m) {
    MeshBuilder b(m);
    tire(b);
    // Dished alloy rim
    static const float R[] = {0.68f, 0.64f, 0.58f, 0.22f, 0.12f, 0.0f};
    static const float X[] = {0.47f, 0.44f, 0.36f, 0.30f, 0.40f, 0.41f};
    b.color(185, 188, 194, MAT_CHROME);
    int s = b.mark();
    b.latheX(R, X, 6, 18);
    b.smoothFrom(s, 40.0f);
    // Five spokes
    for (int i = 0; i < 5; ++i) {
        float a = TWO_PI * i / 5.0f;
        Vec3 d(0, cosf(a), sinf(a));
        b.beam(Vec3(0.40f, 0, 0) + d * 0.12f, Vec3(0.43f, 0, 0) + d * 0.6f, 0.12f);
    }
    b.color(40, 40, 44);
    b.roundedBox(Vec3(0.40f, -0.08f, -0.08f), Vec3(0.46f, 0.08f, 0.08f), 0.4f, 8);
    b.finish();
}

void buildSteelWheel(MeshData* m) {
    MeshBuilder b(m);
    tire(b);
    static const float R[] = {0.68f, 0.64f, 0.56f, 0.50f, 0.30f, 0.0f};
    static const float X[] = {0.47f, 0.42f, 0.38f, 0.42f, 0.38f, 0.38f};
    b.color(26, 26, 28);
    int s = b.mark();
    b.latheX(R, X, 6, 18);
    b.smoothFrom(s, 40.0f);
    // Vent holes and lug nuts
    b.color(8, 8, 8);
    for (int i = 0; i < 8; ++i) {
        float a = TWO_PI * i / 8.0f;
        Vec3 c(0.415f, cosf(a) * 0.43f, sinf(a) * 0.43f);
        b.box(c - Vec3(0.005f, 0.045f, 0.045f), c + Vec3(0.005f, 0.045f, 0.045f));
    }
    // Chrome center cap
    b.color(200, 202, 206, MAT_CHROME);
    static const float cr[] = {0.28f, 0.26f, 0.15f, 0.0f};
    static const float cx[] = {0.38f, 0.44f, 0.48f, 0.49f};
    int c0 = b.mark();
    b.latheX(cr, cx, 4, 14);
    b.smoothFrom(c0, 60.0f);
    b.finish();
}

// ============================================================================ street furniture
// facing: 0 = signal heads face +Z traffic (northbound...), the arm reaches over the road.
void buildTrafficSignal(MeshBuilder& b, const Vec2& corner, int facing, bool avenueHeads) {
    Vec2 arm = headingDir(facing * PI * 0.5f);   // direction the mast arm reaches
    Vec3 base(corner.x, 0.15f, corner.z);
    b.color(40, 44, 42);
    Vec3 P[2] = {base, base + Vec3(0, 6.4f, 0)};
    float r[2] = {0.12f, 0.09f};
    b.tube(1, P, r, r, 2, 8, false, true);
    Vec3 tip = base + Vec3(arm.x * 5.5f, 6.2f, arm.z * 5.5f);
    b.beam(base + Vec3(0, 6.2f, 0), tip, 0.1f);
    b.beam(base + Vec3(0, 5.2f, 0), base + Vec3(arm.x * 2.2f, 6.15f, arm.z * 2.2f), 0.05f);
    // Two signal heads over the road; lenses on both faces serve both directions of traffic.
    static const uint8_t lensColor[3][3] = {{255, 40, 30}, {255, 185, 40}, {60, 255, 140}};
    uint8_t baseCode = avenueHeads ? MAT_SIGNAL_AVE : MAT_SIGNAL_ST;
    for (int h = 0; h < 2; ++h) {
        Vec3 c = base + Vec3(arm.x * (2.8f + h * 2.3f), 5.55f, arm.z * (2.8f + h * 2.3f));
        b.color(30, 32, 30);
        Vec2 face = arm.right();
        Vec3 half(absf(face.x) > 0.5f ? 0.14f : 0.17f, 0.5f, absf(face.z) > 0.5f ? 0.14f : 0.17f);
        b.roundedBox(c - half, c + half, 0.55f, 6);
        for (int side = -1; side <= 1; side += 2) {
            Vec2 f = face * (float)side;
            for (int l = 0; l < 3; ++l) {
                Vec3 lc = c + Vec3(f.x * 0.15f, 0.32f - l * 0.32f, f.z * 0.15f);
                b.color(lensColor[l][0], lensColor[l][1], lensColor[l][2], (uint8_t)(baseCode + l * 2));
                Vec3 lh(absf(f.x) > 0.5f ? 0.012f : 0.09f, 0.09f, absf(f.z) > 0.5f ? 0.012f : 0.09f);
                b.box(lc - lh, lc + lh);
                b.color(25, 27, 25);   // visor
                Vec3 v0 = lc + Vec3(f.x * 0.07f, 0.1f, f.z * 0.07f);
                Vec3 vh(absf(f.x) > 0.5f ? 0.07f : 0.1f, 0.012f, absf(f.z) > 0.5f ? 0.07f : 0.1f);
                b.box(v0 - vh, v0 + vh);
            }
        }
    }
    // Green street-name blade
    b.color(20, 100, 50);
    Vec3 sc = base + Vec3(0, 6.75f, 0);
    b.box(sc - Vec3(absf(arm.z) * 0.9f + 0.02f, 0.11f, absf(arm.x) * 0.9f + 0.02f), sc + Vec3(absf(arm.z) * 0.9f + 0.02f, 0.11f, absf(arm.x) * 0.9f + 0.02f));
    b.color(235, 235, 235);
    b.box(sc - Vec3(absf(arm.z) * 0.8f + 0.025f, 0.03f, absf(arm.x) * 0.8f + 0.025f), sc + Vec3(absf(arm.z) * 0.8f + 0.025f, 0.03f, absf(arm.x) * 0.8f + 0.025f));
    // Pedestrian signal (walking person / orange hand), facing across the road it controls
    b.color(30, 32, 30);
    b.box(base + Vec3(-0.15f, 2.6f, -0.15f), base + Vec3(0.15f, 3.0f, 0.15f));
    b.color(255, 255, 255, avenueHeads ? MAT_WALK_AVE : MAT_WALK_ST);
    b.box(base + Vec3(-0.1f, 2.65f, -0.155f), base + Vec3(0.1f, 2.95f, 0.155f));
}

void buildSteamStack(MeshBuilder& b, const Vec2& p) {
    // The orange-and-white striped steam chimney found over manholes in New York streets.
    for (int i = 0; i < 5; ++i) {
        float y0 = 0.02f + i * 0.5f, y1 = y0 + 0.5f;
        float r0 = 0.42f - i * 0.03f, r1 = 0.42f - (i + 1) * 0.03f;
        if (i % 2 == 0) b.color(235, 110, 20); else b.color(240, 240, 235);
        Vec3 C[2] = {Vec3(p.x, y0, p.z), Vec3(p.x, y1, p.z)};
        float R0[2] = {r0, r1};
        int s = b.mark();
        b.tube(1, C, R0, R0, 2, 12, false, i == 4);
        b.smoothFrom(s, 50.0f);
    }
    b.color(30, 30, 32);
    b.cylinder(Vec3(p.x, 0.0f, p.z), 0.6f, 0.03f, 12);
}

void buildTrashCan(MeshBuilder& b, const Vec2& p) {
    // Green wire-mesh litter basket
    b.color(40, 70, 45);
    Vec3 C[3] = {Vec3(p.x, 0.15f, p.z), Vec3(p.x, 0.25f, p.z), Vec3(p.x, 1.0f, p.z)};
    float R[3] = {0.25f, 0.28f, 0.33f};
    int s = b.mark();
    b.tube(1, C, R, R, 3, 12, true, false);
    b.smoothFrom(s, 50.0f);
    b.color(25, 40, 28);
    Vec3 K[2] = {Vec3(p.x, 0.98f, p.z), Vec3(p.x, 1.04f, p.z)};
    float k[2] = {0.345f, 0.345f};
    b.tube(1, K, k, k, 2, 12, false, false);
    b.color(30, 28, 25);
    b.cylinder(Vec3(p.x, 0.9f, p.z), 0.31f, 0.02f, 12);   // garbage inside
}

void buildNewsBox(MeshBuilder& b, const Vec2& p, float heading, int colorIdx) {
    static const uint8_t cols[4][3] = {{200, 30, 30}, {30, 80, 170}, {230, 200, 40}, {40, 130, 60}};
    const uint8_t* c = cols[colorIdx % 4];
    Vec2 f = headingDir(heading), r = f.right();
    Vec3 base(p.x, 0.15f, p.z);
    b.color(c[0], c[1], c[2]);
    Vec3 half(absf(r.x) * 0.25f + absf(f.x) * 0.22f, 0.55f, absf(r.z) * 0.25f + absf(f.z) * 0.22f);
    b.roundedBox(base + Vec3(-half.x, 0.25f, -half.z), base + Vec3(half.x, 1.15f, half.z), 0.7f, 8);
    b.color(40, 40, 42);
    b.box(base + Vec3(-half.x * 0.8f, 0.0f, -half.z * 0.8f), base + Vec3(half.x * 0.8f, 0.25f, half.z * 0.8f));
    b.color(150, 170, 185, MAT_GLASS);
    Vec3 w = base + Vec3(f.x * (half.x + 0.005f) * (absf(f.x) > 0.5f ? 1.0f : 0.0f), 0.75f, f.z * (half.z + 0.005f) * (absf(f.z) > 0.5f ? 1.0f : 0.0f));
    Vec3 wh(absf(f.x) > 0.5f ? 0.005f : 0.18f, 0.18f, absf(f.z) > 0.5f ? 0.005f : 0.18f);
    b.box(w - wh, w + wh);
}

void buildMailbox(MeshBuilder& b, const Vec2& p, float heading) {
    (void)heading;
    Vec3 base(p.x, 0.15f, p.z);
    b.color(30, 50, 120);
    b.roundedBox(base + Vec3(-0.28f, 0.25f, -0.25f), base + Vec3(0.28f, 1.05f, 0.25f), 0.55f, 8);
    Vec3 C[2] = {base + Vec3(-0.28f, 1.05f, 0), base + Vec3(0.28f, 1.05f, 0)};
    float R[2] = {0.25f, 0.25f};
    int s = b.mark();
    b.tube(0, C, R, R, 2, 12, true, true);   // rounded top
    b.smoothFrom(s, 50.0f);
    b.color(25, 25, 28);
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2) b.box(base + Vec3(sx * 0.24f - 0.03f, 0.0f, sz * 0.21f - 0.03f), base + Vec3(sx * 0.24f + 0.03f, 0.25f, sz * 0.21f + 0.03f));
}

void buildSubwayEntrance(MeshBuilder& b, const Vec2& p, float heading) {
    Vec2 f = headingDir(heading), r = f.right();
    Vec3 base(p.x, 0.15f, p.z);
    // Railings around the stair opening, with the green globe lamps at the entrance
    b.color(30, 60, 40);
    Vec3 a = base - Vec3(r.x, 0, r.z) * 0.9f, c = base + Vec3(r.x, 0, r.z) * 0.9f;
    Vec3 back = Vec3(f.x, 0, f.z) * 4.0f;
    for (int s = 0; s < 2; ++s) {
        Vec3 side = s == 0 ? a : c;
        b.beam(side + Vec3(0, 1.0f, 0), side + back + Vec3(0, 1.0f, 0), 0.06f);
        for (int k = 0; k <= 4; ++k) b.beam(side + back * (k / 4.0f), side + back * (k / 4.0f) + Vec3(0, 1.0f, 0), 0.04f);
    }
    b.beam(a + back + Vec3(0, 1.0f, 0), c + back + Vec3(0, 1.0f, 0), 0.06f);
    // Dark stair well
    b.color(18, 18, 20);
    b.quad(a + Vec3(0, 0.005f, 0), c + Vec3(0, 0.005f, 0), c + back + Vec3(0, 0.005f, 0), a + back + Vec3(0, 0.005f, 0));
    for (int s = 0; s < 2; ++s) {
        Vec3 post = s == 0 ? a : c;
        b.color(30, 60, 40);
        b.beam(post, post + Vec3(0, 2.4f, 0), 0.08f);
        b.color(80, 255, 130, MAT_GLOW);
        b.sphere(post + Vec3(0, 2.62f, 0), 0.2f, 8, 6, 1.0f);
    }
}

void buildStreetTree(MeshBuilder& b, const Vec2& p, float size) {
    // Tree pit with iron guard, slim trunk, layered leaf canopy (London plane look)
    b.color(55, 45, 35);
    b.quad(Vec3(p.x - 0.7f, 0.16f, p.z + 0.7f), Vec3(p.x + 0.7f, 0.16f, p.z + 0.7f), Vec3(p.x + 0.7f, 0.16f, p.z - 0.7f), Vec3(p.x - 0.7f, 0.16f, p.z - 0.7f));
    b.color(25, 28, 25);
    b.box(Vec3(p.x - 0.72f, 0.15f, p.z - 0.72f), Vec3(p.x + 0.72f, 0.45f, p.z + 0.72f), false);
    b.color(95, 85, 70);
    Vec3 T[3] = {Vec3(p.x, 0.15f, p.z), Vec3(p.x + 0.05f, 2.4f * size, p.z), Vec3(p.x - 0.05f, 3.6f * size, p.z + 0.05f)};
    float tr[3] = {0.16f * size, 0.12f * size, 0.08f * size};
    int s = b.mark();
    b.tube(1, T, tr, tr, 3, 7, false, true);
    b.smoothFrom(s, 60.0f);
    uint32_t h = (uint32_t)(p.x * 131.0f + p.z * 71.0f);
    for (int i = 0; i < 3; ++i) {
        h = h * 1664525u + 1013904223u;
        float jx = ((h >> 8) & 255) / 255.0f - 0.5f, jz = ((h >> 16) & 255) / 255.0f - 0.5f;
        float g = 0.8f + ((h >> 4) & 15) / 40.0f;
        b.colorf(0.24f * g, 0.36f * g, 0.15f * g);
        int s2 = b.mark();
        b.sphere(Vec3(p.x + jx * 1.8f * size, (3.8f + i * 0.7f) * size, p.z + jz * 1.8f * size), (1.75f - i * 0.3f) * size, 6, 4, 0.75f);
        b.smoothFrom(s2, 80.0f);
    }
}

void buildManhole(MeshBuilder& b, const Vec2& p) {
    b.color(42, 40, 38);
    for (int i = 0; i < 12; ++i) {
        float a0 = TWO_PI * i / 12, a1 = TWO_PI * (i + 1) / 12;
        b.tri(Vec3(p.x, 0.012f, p.z), Vec3(p.x + cosf(a1) * 0.4f, 0.012f, p.z + sinf(a1) * 0.4f), Vec3(p.x + cosf(a0) * 0.4f, 0.012f, p.z + sinf(a0) * 0.4f));
    }
}
