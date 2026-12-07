// GTA IV-style people: sculpted heads with real noses, lips, eyes and ears; hands with
// fingers; clothing with collars, seams, pockets and folds; several outfits, hair styles
// and shoes. Every part is built twice: a close-up version (~10k triangles per person)
// and a light version for people further than ~18 m away.
#include "Mesh.h"
#include "Models.h"
#include <stdlib.h>
#include <string.h>

// ------------------------------------------------------------------ small helpers
static float gauss2(float x, float y, float sx, float sy) { return expf(-(x * x / (2.0f * sx * sx) + y * y / (2.0f * sy * sy))); }
static float gauss1(float x, float s) { return expf(-(x * x) / (2.0f * s * s)); }
static float smooth(float e0, float e1, float x) {
    float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Re-colors vertices [start, end) with a function of their position (baked shading, lips, seams...).
template <class F> static void paint(MeshBuilder& b, int start, F fn) {
    for (int i = start; i < b.m->vertexCount; ++i) {
        Vertex& v = b.m->vertices[i];
        fn(Vec3(v.x, v.y, v.z), v);
    }
}
static void setRGB(Vertex& v, float r, float g, float bl) {
    v.r = (uint8_t)clampf(r * 255.0f, 0, 255); v.g = (uint8_t)clampf(g * 255.0f, 0, 255); v.b = (uint8_t)clampf(bl * 255.0f, 0, 255);
}
static void darken(Vertex& v, float k) { v.r = (uint8_t)(v.r * k); v.g = (uint8_t)(v.g * k); v.b = (uint8_t)(v.b * k); }

// Quad with whichever winding faces away from 'inside'.
static void quadOut(MeshBuilder& b, const Vec3& a, const Vec3& c, const Vec3& d, const Vec3& e, const Vec3& inside) {
    Vec3 n = (d - a).cross(e - c);
    Vec3 mid = (a + c + d + e) * 0.25f;
    if (n.dot(mid - inside) >= 0.0f) b.quad(a, c, d, e);
    else b.quad(e, d, c, a);
}

// A smooth tube following any path (fingers, ear rims, drawstrings). Radii per point.
static void pipe(MeshBuilder& b, const Vec3* P, const float* R, int n, int sides, bool capEnd) {
    Vec3 prevN(0, 0, 0);
    Vec3 ringPts[16][16];
    for (int i = 0; i < n; ++i) {
        Vec3 t = (i == 0 ? P[1] - P[0] : (i == n - 1 ? P[n - 1] - P[n - 2] : P[i + 1] - P[i - 1])).normalized();
        Vec3 nn;
        if (i == 0) {
            Vec3 helper = absf(t.y) > 0.8f ? Vec3(1, 0, 0) : Vec3(0, 1, 0);
            nn = t.cross(helper).normalized();
        } else {
            nn = (prevN - t * prevN.dot(t)).normalized();   // parallel transport: no twisting
        }
        prevN = nn;
        Vec3 bb = t.cross(nn);
        for (int k = 0; k < sides; ++k) {
            float a = TWO_PI * k / sides;
            ringPts[i][k] = P[i] + (nn * cosf(a) + bb * sinf(a)) * R[i];
        }
    }
    for (int i = 0; i + 1 < n; ++i)
        for (int k = 0; k < sides; ++k) {
            int k1 = (k + 1) % sides;
            quadOut(b, ringPts[i][k], ringPts[i][k1], ringPts[i + 1][k1], ringPts[i + 1][k], (P[i] + P[i + 1]) * 0.5f);
        }
    if (capEnd) {
        Vec3 t = (P[n - 1] - P[n - 2]).normalized();
        Vec3 tip = P[n - 1] + t * R[n - 1] * 0.8f;
        for (int k = 0; k < sides; ++k) {
            int k1 = (k + 1) % sides;
            Vec3 a = ringPts[n - 1][k], c = ringPts[n - 1][k1];
            Vec3 nrm = (c - a).cross(tip - a);
            if (nrm.dot(t) >= 0) b.tri(a, c, tip); else b.tri(a, tip, c);
        }
    }
}

// Part of a sphere around 'axis' up to angle 'maxA' (irises, pupils, eyelids).
static void sphereCap(MeshBuilder& b, const Vec3& c, float r, const Vec3& axis, float a0, float a1, int segs, int rings) {
    Vec3 u = axis.cross(absf(axis.y) > 0.9f ? Vec3(1, 0, 0) : Vec3(0, 1, 0)).normalized();
    Vec3 w = axis.cross(u);
    for (int j = 0; j < rings; ++j) {
        float t0 = a0 + (a1 - a0) * j / rings, t1 = a0 + (a1 - a0) * (j + 1) / rings;
        for (int k = 0; k < segs; ++k) {
            float p0 = TWO_PI * k / segs, p1 = TWO_PI * (k + 1) / segs;
            Vec3 A = c + (axis * cosf(t0) + (u * cosf(p0) + w * sinf(p0)) * sinf(t0)) * r;
            Vec3 B = c + (axis * cosf(t0) + (u * cosf(p1) + w * sinf(p1)) * sinf(t0)) * r;
            Vec3 C = c + (axis * cosf(t1) + (u * cosf(p1) + w * sinf(p1)) * sinf(t1)) * r;
            Vec3 D = c + (axis * cosf(t1) + (u * cosf(p0) + w * sinf(p0)) * sinf(t1)) * r;
            if (j == 0 && a0 < 1e-4f) { Vec3 n = (C - A).cross(D - A); if (n.dot(A - c) >= 0) b.tri(A, C, D); else b.tri(A, D, C); }
            else quadOut(b, A, B, C, D, c);
        }
    }
}

// ------------------------------------------------------------------ heads
struct HeadParams { bool female; float rx, ry, rz; Vec3 c; };
static HeadParams headParams(bool female) {
    HeadParams h;
    h.female = female;
    h.rx = female ? 0.071f : 0.075f;
    h.ry = female ? 0.108f : 0.112f;
    h.rz = female ? 0.093f : 0.097f;
    h.c = Vec3(0, 0.172f, 0.008f);
    return h;
}
static Vec3 unitDir(float theta, float phi) {
    if (theta >= PI - 1e-5f) return Vec3(0, 1, 0);   // exact pole, so every column meets in one point
    if (theta <= 1e-5f) return Vec3(0, -1, 0);
    float st = sinf(theta);
    return Vec3(st * sinf(phi), -cosf(theta), -st * cosf(phi));   // phi = 0 faces forward (-Z), theta = 0 is the bottom
}

// The sculpted head surface: an ellipsoid shaped into a jaw, cheekbones, brow, eye sockets, nose, lips and chin.
static Vec3 headPoint(float theta, float phi, const HeadParams& h, float* lipW = 0, float* socketW = 0) {
    Vec3 d = unitDir(theta, phi);
    Vec3 p(d.x * h.rx, d.y * h.ry, d.z * h.rz);
    float front = smooth(0.15f, 0.85f, -d.z);
    float low = smooth(0.05f, -0.85f, d.y);
    float back = smooth(0.1f, 0.9f, d.z);
    // Jaw narrows toward the chin; the back of the skull rounds out; lower back tucks into the neck
    p.x *= 1.0f - (h.female ? 0.30f : 0.22f) * low;
    p.z += 0.010f * back * smooth(-0.3f, 0.4f, d.y);
    p.z -= 0.014f * back * low;
    // Flatter face plane, prominent chin
    p.z = lerpf(p.z, maxf(p.z, -h.rz * 0.94f), front * 0.5f);
    p.z -= 0.010f * front * gauss1(d.y + 0.72f, 0.18f);
    // Temples pinch in a little
    p.x *= 1.0f - 0.04f * smooth(0.5f, 0.9f, absf(d.x)) * gauss1(d.y - 0.35f, 0.25f);

    float fx = p.x, fy = p.y + h.c.y;
    float dz = 0.0f, sock = 0.0f;
    for (int s = -1; s <= 1; s += 2) {
        float g = gauss2(fx - s * 0.034f, fy - 0.184f, 0.0155f, 0.0105f);
        sock = maxf(sock, g);
        dz += 0.0088f * g;                                                                      // eye socket
        dz -= (h.female ? 0.0028f : 0.0050f) * gauss2(fx - s * 0.033f, fy - 0.205f, 0.021f, 0.0055f);   // brow ridge
        dz -= 0.0050f * gauss2(fx - s * 0.049f, fy - 0.163f, 0.016f, 0.013f);                    // cheekbone
        dz -= 0.0042f * gauss2(fx - s * 0.0125f, fy - 0.1475f, 0.0062f, 0.0058f);                // nostril wing
        dz += 0.0022f * gauss2(fx - s * 0.026f, fy - 0.140f, 0.006f, 0.014f);                    // smile line
    }
    // Nose: a ridge from the bridge to the tip, wider at the tip, tucked under
    float t = clampf((0.199f - fy) / (0.199f - 0.150f), 0.0f, 1.0f);
    float noseProfile = (0.22f + 0.78f * t * t) * (1.0f - smooth(0.150f, 0.139f, fy)) * smooth(0.207f, 0.196f, fy);
    dz -= (h.female ? 0.0165f : 0.0205f) * noseProfile * gauss1(fx, lerpf(0.0062f, 0.0118f, t));
    // Lips and mouth
    float up = gauss2(fx, fy - 0.1285f, h.female ? 0.020f : 0.019f, 0.0042f);
    float lo = gauss2(fx, fy - 0.1165f, h.female ? 0.018f : 0.017f, 0.0048f);
    dz -= (h.female ? 0.0058f : 0.0045f) * up;
    dz -= (h.female ? 0.0068f : 0.0056f) * lo;
    dz += 0.0030f * gauss2(fx, fy - 0.1225f, 0.022f, 0.0013f);
    dz += 0.0022f * gauss2(fx, fy - 0.1385f, 0.0038f, 0.0055f);   // philtrum
    dz -= 0.0040f * gauss2(fx, fy - 0.093f, 0.018f, 0.010f);       // chin pad
    p.z += dz * front;
    if (lipW) *lipW = maxf(up, lo) * front;
    if (socketW) *socketW = sock * front;
    return h.c + p;
}

// Builds a grid surface p(i, j): rows 0..R, columns wrap around.
template <class F> static void gridWrap(MeshBuilder& b, int R, int C, const Vec3& inside, F fn) {
    for (int i = 0; i < R; ++i)
        for (int j = 0; j < C; ++j) {
            Vec3 a = fn(i, j), c = fn(i, j + 1), d = fn(i + 1, j + 1), e = fn(i + 1, j);
            if ((a - c).dot(a - c) < 1e-12f && (d - e).dot(d - e) < 1e-12f) continue;
            quadOut(b, a, c, d, e, inside);
        }
}

static void buildHead(MeshBuilder& b, bool female, int lod) {
    HeadParams h = headParams(female);
    const int R = lod == 0 ? 28 : 10, C = lod == 0 ? 34 : 12;
    // Neck
    b.color(255, 255, 255, MAT_SKIN);
    Vec3 N[3] = {Vec3(0, -0.02f, 0.014f), Vec3(0, 0.05f, 0.012f), Vec3(0, 0.11f, 0.018f)};
    float na[3] = {0.052f, female ? 0.044f : 0.050f, female ? 0.042f : 0.048f}, nb[3] = {0.050f, 0.047f, 0.045f};
    int s0 = b.mark();
    b.tube(1, N, na, nb, 3, lod == 0 ? 18 : 8, false, false);
    // Skull and face
    gridWrap(b, R, C, h.c, [&](int i, int j) { return headPoint(PI * i / R, TWO_PI * j / C, h); });
    b.smoothFrom(s0, 75.0f);
    // Baked skin shading: lips, eye sockets, nostrils, cheeks, jaw shadow
    paint(b, s0, [&](const Vec3& p, Vertex& v) {
        float fx = p.x, fy = p.y;
        float front = smooth(0.0f, 0.06f, -(p.z - h.c.z));
        float lip = maxf(gauss2(fx, fy - 0.1285f, 0.019f, 0.0042f), gauss2(fx, fy - 0.1165f, 0.017f, 0.0048f)) * front;
        float sock = maxf(gauss2(fx - 0.034f, fy - 0.184f, 0.016f, 0.011f), gauss2(fx + 0.034f, fy - 0.184f, 0.016f, 0.011f)) * front;
        float r = 1.0f, g = 0.97f, bl = 0.95f;
        // Lips
        float lr = female ? 0.80f : 0.84f, lg = female ? 0.46f : 0.58f, lb = female ? 0.50f : 0.56f;
        r = lerpf(r, lr, clampf(lip * 1.6f, 0, 1)); g = lerpf(g, lg, clampf(lip * 1.6f, 0, 1)); bl = lerpf(bl, lb, clampf(lip * 1.6f, 0, 1));
        // Darker around the eyes, nostrils and mouth corners
        float ao = 1.0f - 0.22f * sock;
        ao -= 0.35f * (gauss2(fx - 0.009f, fy - 0.1415f, 0.004f, 0.003f) + gauss2(fx + 0.009f, fy - 0.1415f, 0.004f, 0.003f)) * front;
        ao -= 0.12f * gauss2(absf(fx) - 0.022f, fy - 0.122f, 0.004f, 0.004f) * front;
        ao -= 0.15f * smooth(0.06f, -0.02f, p.y);   // under the jaw
        // Warm cheeks (and a little makeup)
        float cheek = maxf(gauss2(fx - 0.045f, fy - 0.150f, 0.016f, 0.012f), gauss2(fx + 0.045f, fy - 0.150f, 0.016f, 0.012f)) * front;
        g -= cheek * (female ? 0.07f : 0.04f); bl -= cheek * (female ? 0.07f : 0.04f);
        if (female) { float lid = sock * smooth(0.180f, 0.192f, fy); r -= lid * 0.12f; g -= lid * 0.16f; bl -= lid * 0.10f; }
        else {   // a hint of stubble along the jaw and upper lip
            float stub = front * smooth(0.150f, 0.090f, fy) * (1.0f - clampf(lip * 2.0f, 0, 1)) * smooth(0.02f, 0.05f, absf(fx) + 0.03f);
            r -= stub * 0.10f; g -= stub * 0.10f; bl -= stub * 0.07f;
        }
        setRGB(v, r * ao, g * ao, bl * ao);
    });

    // Eyes: white eyeball, colored iris, black pupil, then lids so the eye reads as almond-shaped
    for (int s = -1; s <= 1; s += 2) {
        float ex = s * 0.034f, ey = 0.184f;
        float theta = acosf(-clampf((ey - h.c.y) / h.ry, -1, 1));
        float phi = asinf(clampf(ex / h.rx / sinf(theta), -1, 1));
        Vec3 surf = headPoint(theta, phi, h);
        float er = 0.0118f;
        Vec3 ec(ex, ey, surf.z + er - 0.0016f);
        if (lod == 0) {
            b.color(232, 228, 220);
            b.sphere(ec, er, 14, 10);
            Vec3 fwd(0, 0, -1);
            b.color(58, 40, 28);
            sphereCap(b, ec, er + 0.0003f, fwd, 0.0f, 0.48f, 14, 2);
            b.color(8, 8, 8);
            sphereCap(b, ec, er + 0.0005f, fwd, 0.0f, 0.20f, 10, 1);
            // Upper and lower lids (skin)
            b.color(235, 225, 218, MAT_SKIN);
            int l0 = b.mark();
            Vec3 lidUp = Vec3(0, 0.80f, -0.60f).normalized();
            sphereCap(b, ec, er + 0.0011f, lidUp, 0.0f, 0.95f, 14, 3);
            Vec3 lidLo = Vec3(0, -0.92f, -0.40f).normalized();
            sphereCap(b, ec, er + 0.0009f, lidLo, 0.0f, 0.85f, 14, 2);
            b.smoothFrom(l0, 80.0f);
            // Lash line
            b.color(20, 16, 14);
            Vec3 lp[7]; float lr[7];
            for (int k = 0; k < 7; ++k) {
                float a = -1.05f + 2.1f * k / 6.0f;
                Vec3 dir = (lidUp * cosf(0.95f) + Vec3(sinf(a), 0, 0) * sinf(0.95f) * 1.0f + Vec3(0, -0.2f, -0.6f) * 0.0f).normalized();
                lp[k] = ec + Vec3(sinf(a) * er * 0.92f, cosf(a) * er * 0.38f + er * 0.12f, -er * 0.72f * cosf(a * 0.7f)) * 1.06f;
                (void)dir;
                lr[k] = female ? 0.0012f : 0.0008f;
            }
            pipe(b, lp, lr, 7, 4, false);
        } else {
            b.color(225, 222, 215);
            b.sphere(ec, er, 6, 4);
            b.color(40, 28, 20);
            b.sphere(ec + Vec3(0, 0, -er * 0.75f), er * 0.45f, 6, 4);
        }
        // Eyebrow: a strip lying on the brow, in the hair color
        b.color(230, 230, 230, MAT_HAIR);
        int bs = lod == 0 ? 8 : 3;
        float thick = female ? 0.0042f : 0.0062f;
        for (int k = 0; k < bs; ++k) {
            float t0 = (float)k / bs, t1 = (float)(k + 1) / bs;
            Vec3 q[4];
            for (int e = 0; e < 4; ++e) {
                float t = (e == 0 || e == 3) ? t0 : t1;
                float x = s * lerpf(0.016f, female ? 0.054f : 0.056f, t);
                float y = 0.2025f + 0.0055f * sinf(t * PI * 0.9f) - 0.004f * t + ((e >= 2) ? thick * (1.0f - 0.5f * t) : 0.0f);
                float th = acosf(-clampf((y - h.c.y) / h.ry, -1, 1));
                float ph = asinf(clampf(x / h.rx / sinf(th), -1, 1));
                Vec3 sp = headPoint(th, ph, h);
                q[e] = sp + (sp - h.c).normalized() * 0.0014f;
            }
            quadOut(b, q[0], q[1], q[2], q[3], h.c);
        }
    }
    // Ears: an oval with a rolled rim and a darker hollow
    for (int s = -1; s <= 1; s += 2) {
        b.color(245, 232, 225, MAT_SKIN);
        float ex = s * (h.rx * 0.95f + 0.002f);
        Vec3 E[3] = {Vec3(ex - s * 0.004f, 0.168f, 0.016f), Vec3(ex + s * 0.003f, 0.168f, 0.018f), Vec3(ex + s * 0.009f, 0.170f, 0.022f)};
        float ea[3] = {0.014f, 0.017f, 0.015f}, eb[3] = {0.026f, 0.030f, 0.027f};
        int e0 = b.mark();
        b.tube(0, E, ea, eb, 3, lod == 0 ? 14 : 6, false, true, 0.15f);
        b.smoothFrom(e0, 70.0f);
        if (lod == 0) {
            Vec3 rp[9]; float rr[9];
            for (int k = 0; k < 9; ++k) {
                float a = -0.4f + (PI + 1.0f) * k / 8.0f;   // from the lobe, up over the top, down the back
                rp[k] = Vec3(ex + s * 0.0105f, 0.170f + sinf(a - PI * 0.5f) * -0.026f, 0.022f + cosf(a - PI * 0.5f) * 0.014f);
                rr[k] = 0.0028f;
            }
            b.color(240, 225, 218, MAT_SKIN);
            pipe(b, rp, rr, 9, 6, false);
            b.color(170, 130, 120, MAT_SKIN);
            Vec3 H[2] = {Vec3(ex + s * 0.0095f, 0.168f, 0.020f), Vec3(ex + s * 0.0115f, 0.168f, 0.020f)};
            float ha[2] = {0.006f, 0.006f}, hb[2] = {0.011f, 0.011f};
            b.tube(0, H, ha, hb, 2, 10, false, true);
        }
    }
}

// ------------------------------------------------------------------ hair
// Where the hair stops on the head, by angle around it (0 = middle of the forehead).
static float hairline(float a) {
    static const float A[] = {0.0f, 0.6f, 0.95f, 1.3f, 1.6f, 1.9f, 2.3f, PI};
    static const float Y[] = {0.64f, 0.56f, 0.42f, 0.31f, 0.27f, 0.06f, -0.24f, -0.40f};
    for (int i = 0; i + 1 < 8; ++i)
        if (a <= A[i + 1]) return lerpf(Y[i], Y[i + 1], smooth(A[i], A[i + 1], a));
    return Y[7];
}

static void buildHair(MeshBuilder& b, int style, bool female, int lod) {
    HeadParams h = headParams(female);
    const int R = lod == 0 ? 14 : 6, C = lod == 0 ? 34 : 12;
    if (style == PP_COP_CAP || style == PP_HAIR_CAP) {
        bool cop = style == PP_COP_CAP;
        if (cop) b.color(30, 36, 64); else b.color(255, 255, 255, MAT_CLOTH);
        int s = b.mark();
        // Crown: covers the head above the ears, with a seam ridge
        Vec3 c = h.c;
        int rows = lod == 0 ? 8 : 4;
        gridWrap(b, rows, C, c, [&](int i, int j) {
            float v = (float)i / rows;
            float phi = TWO_PI * j / C;
            float y0 = cop ? 0.214f : 0.205f;
            float yy = lerpf(y0, cop ? 0.315f : 0.300f, v);
            float k = sqrtf(maxf(0.0f, 1.0f - powf((yy - c.y) / (h.ry * 1.08f), 2.0f)));
            float rx = h.rx * 1.08f * k + (cop ? 0.010f + 0.030f * v * v : 0.0f);
            float rz = h.rz * 1.08f * k + (cop ? 0.016f + 0.034f * v * v : 0.0f);
            if (i == rows) { rx = cop ? 0.0f : 0.0f; rz = 0.0f; }
            if (cop && i == rows - 1) { rx *= 1.0f; }
            return Vec3(sinf(phi) * rx, yy, -cosf(phi) * rz + c.z - (cop ? 0.004f : 0.0f));
        });
        b.smoothFrom(s, 55.0f);
        if (cop) {
            b.color(12, 12, 14);   // patent leather visor and band
            b.roundedBox(Vec3(-0.085f, 0.203f, -0.205f), Vec3(0.085f, 0.218f, -0.08f), 0.7f, lod == 0 ? 12 : 6);
            Vec3 Bd[2] = {Vec3(0, 0.212f, c.z), Vec3(0, 0.236f, c.z)};
            float ba[2] = {h.rx * 1.1f, h.rx * 1.1f}, bb[2] = {h.rz * 1.1f, h.rz * 1.1f};
            b.tube(1, Bd, ba, bb, 2, C, false, false, 0.1f);
            b.color(225, 190, 90, MAT_CHROME);   // cap shield
            b.roundedBox(Vec3(-0.022f, 0.245f, -0.135f), Vec3(0.022f, 0.292f, -0.117f), 0.3f, 8);
            b.color(200, 200, 205, MAT_CHROME);  // chin strap buttons
            for (int sd = -1; sd <= 1; sd += 2) b.sphere(Vec3(sd * 0.078f, 0.222f, -0.06f), 0.005f, 6, 4);
        } else {
            b.roundedBox(Vec3(-0.072f, 0.198f, -0.20f), Vec3(0.072f, 0.212f, -0.085f), 0.75f, lod == 0 ? 12 : 6);   // brim
            b.sphere(Vec3(0, 0.301f, c.z), 0.006f, 6, 4);   // button on top
            b.color(255, 255, 255, MAT_CLOTH);
            if (lod == 0) for (int k = 0; k < 6; ++k) {   // panel seams
                float phi = TWO_PI * k / 6.0f;
                Vec3 pp[5]; float rr[5];
                for (int q = 0; q < 5; ++q) {
                    float yy = lerpf(0.21f, 0.298f, q / 4.0f);
                    float kk = sqrtf(maxf(0.0f, 1.0f - powf((yy - c.y) / (h.ry * 1.08f), 2.0f)));
                    pp[q] = Vec3(sinf(phi) * h.rx * 1.08f * kk * 1.01f, yy, -cosf(phi) * h.rz * 1.08f * kk * 1.01f + c.z);
                    rr[q] = 0.0012f;
                }
                b.color(200, 200, 200, MAT_CLOTH);
                pipe(b, pp, rr, 5, 3, false);
            }
        }
        return;
    }

    float thick = 0.0075f, volume = 0.006f, curl = 0.0f, ridge = 0.0015f;
    if (style == PP_HAIR_BUZZ) { thick = 0.0025f; volume = 0.0f; ridge = 0.0f; }
    if (style == PP_HAIR_CURLY) { thick = 0.015f; volume = 0.010f; curl = 0.0055f; ridge = 0.0f; }
    if (style == PP_HAIR_BUN) { thick = 0.0045f; volume = 0.002f; }
    if (style == PP_HAIR_LONG) { thick = 0.008f; volume = 0.006f; }
    if (lod > 0) { curl = 0.0f; ridge = 0.0f; }
    bool longFall = style == PP_HAIR_LONG;
    int extra = longFall ? (lod == 0 ? 10 : 4) : 0;   // rows that continue down past the hairline

    b.color(255, 255, 255, MAT_HAIR);
    int s0 = b.mark();
    auto hp = [&](int i, int j) {
        float phi = TWO_PI * j / C;
        float a = absf(wrapAngle(phi));
        float hl = hairline(a);
        if (style == PP_HAIR_BUN) hl = hl > 0.5f ? hl + 0.03f : hl;   // pulled back
        float thTop = PI, thLine = acosf(-clampf(hl, -0.99f, 0.99f));
        if (i <= R) {
            float v = (float)i / R;
            float th = lerpf(thTop, thLine, v);
            Vec3 d = unitDir(th, phi);
            Vec3 base = h.c + Vec3(d.x * h.rx, d.y * h.ry, d.z * h.rz);
            float edge = smooth(1.0f, 0.75f, v);   // thins out at the hairline
            float crown = smooth(0.0f, 0.25f, v);  // no strand texture right at the crown (keeps the pole clean)
            float t = thick * (0.35f + 0.65f * edge) + volume * smooth(0.2f, 0.95f, d.y);
            if (ridge > 0.0f) t += ridge * sinf(phi * 26.0f + v * 4.0f) * edge * crown;
            if (curl > 0.0f) t += curl * sinf(phi * 9.0f + d.y * 11.0f) * sinf(th * 13.0f) * edge * crown;
            if (longFall) t += 0.004f * smooth(0.8f, 1.6f, a) * crown;
            return base + d * t;
        }
        // Long hair falling past the hairline at the back and sides, down to the shoulder blades
        // From the hairline down to the shoulder blades, staying outside the head and bulging over the ears.
        // At the front it only drops a little: a fringe above the brows.
        float fallLen = smooth(1.1f, 1.9f, a);
        float drop = maxf(fallLen, 0.08f);
        float v = (float)(i - R) / extra;
        Vec3 d = unitDir(thLine, phi);
        Vec3 top = h.c + Vec3(d.x * h.rx, d.y * h.ry, d.z * h.rz) + d * (thick * 0.35f + 0.004f * smooth(0.8f, 1.6f, a));
        if (i == R) return top;
        float yEnd = lerpf(top.y, -0.12f, drop);
        float y = lerpf(top.y, yEnd, v);
        Vec3 out(sinf(phi), 0, -cosf(phi));
        auto shell = [&](float yy) { float q = (yy - h.c.y) / h.ry; return q > -1.0f && q < 1.0f ? sqrtf(1.0f - q * q) : 0.0f; };
        float sTop = Vec2(top.x / h.rx, (top.z - h.c.z) / h.rz).len();
        float sEnd = maxf(shell(yEnd) + 0.12f, (0.066f + maxf(0.0f, 0.12f - yEnd) * 0.18f) / h.rz);
        float sc = maxf(lerpf(sTop, sEnd, v), shell(y) + 0.10f) + sinf(v * PI) * 0.17f * fallLen;
        return Vec3(out.x * h.rx * sc, y, out.z * h.rz * sc + h.c.z);
    };
    gridWrap(b, R + extra, C, h.c, hp);
    b.smoothFrom(s0, 70.0f);
    // Darker roots near the scalp line, lighter tips
    paint(b, s0, [&](const Vec3& p, Vertex& v) {
        float k = 0.82f + 0.18f * smooth(0.18f, 0.29f, p.y);
        setRGB(v, k, k, k);
    });
    if (style == PP_HAIR_BUN) {
        int sb = b.mark();
        b.sphere(Vec3(0, 0.248f, h.c.z + h.rz + 0.012f), 0.030f, lod == 0 ? 14 : 6, lod == 0 ? 10 : 4);
        b.smoothFrom(sb, 80.0f);
        b.color(30, 30, 30);
        Vec3 T[2] = {Vec3(0, 0.248f, h.c.z + h.rz - 0.01f), Vec3(0, 0.248f, h.c.z + h.rz - 0.002f)};
        float tr[2] = {0.016f, 0.016f};
        b.tube(2, T, tr, tr, 2, 10, false, false);
    }
}

// ------------------------------------------------------------------ torso
struct Ring { float y, rx, rz, zo; };
// Male and female body silhouettes from the hips (y=-0.07) to the neck (0.64).
static const Ring MALE_BODY[] = {
    {-0.07f, 0.168f, 0.112f, 0.000f}, {0.00f, 0.170f, 0.111f, 0.000f}, {0.08f, 0.160f, 0.104f, -0.002f},
    {0.18f, 0.162f, 0.106f, -0.004f}, {0.28f, 0.173f, 0.114f, -0.008f}, {0.36f, 0.187f, 0.121f, -0.014f},
    {0.43f, 0.201f, 0.122f, -0.015f}, {0.49f, 0.206f, 0.117f, -0.009f}, {0.535f, 0.200f, 0.105f, -0.002f},
    {0.570f, 0.178f, 0.092f, 0.004f}, {0.600f, 0.136f, 0.078f, 0.008f}, {0.625f, 0.085f, 0.062f, 0.010f},
    {0.640f, 0.060f, 0.055f, 0.012f}};
static const Ring FEMALE_BODY[] = {
    {-0.07f, 0.178f, 0.114f, 0.000f}, {0.00f, 0.168f, 0.108f, 0.000f}, {0.08f, 0.138f, 0.094f, -0.002f},
    {0.18f, 0.140f, 0.096f, -0.004f}, {0.28f, 0.152f, 0.104f, -0.010f}, {0.36f, 0.165f, 0.120f, -0.022f},
    {0.43f, 0.177f, 0.118f, -0.018f}, {0.49f, 0.182f, 0.110f, -0.008f}, {0.535f, 0.178f, 0.098f, -0.002f},
    {0.570f, 0.160f, 0.086f, 0.004f}, {0.600f, 0.124f, 0.072f, 0.008f}, {0.625f, 0.078f, 0.058f, 0.010f},
    {0.640f, 0.055f, 0.050f, 0.012f}};

// Lofts the body with clothing thickness 'pad' and an optional longer hem.
static int loftBody(MeshBuilder& b, const Ring* rings, int n, float pad, float hemY, float hemFlare, int sides, float bottomY) {
    Vec3 C[20]; float A[20], B[20];
    int k = 0;
    if (hemY < rings[0].y) {
        // Long hem (coat) below the hips, flaring out
        C[k] = Vec3(0, hemY, 0); A[k] = rings[0].rx + pad + hemFlare; B[k] = rings[0].rz + pad + hemFlare * 0.8f; k++;
        C[k] = Vec3(0, (hemY + rings[0].y) * 0.5f, 0); A[k] = rings[0].rx + pad + hemFlare * 0.5f; B[k] = rings[0].rz + pad + hemFlare * 0.4f; k++;
    }
    for (int i = 0; i < n; ++i) {
        if (rings[i].y < bottomY - 1e-4f) continue;
        float pd = rings[i].y > 0.60f ? pad * 0.4f : pad;
        C[k] = Vec3(0, rings[i].y, rings[i].zo); A[k] = rings[i].rx + pd; B[k] = rings[i].rz + pd; k++;
    }
    int s = b.mark();
    b.tube(1, C, A, B, k, sides, false, false, 0.22f);
    return s;
}

// Collar, placket, pockets... the outfit details on the chest.
static void torsoDetails(MeshBuilder& b, int part, bool female, int lod, float pad) {
    bool hi = lod == 0;
    int sides = hi ? 12 : 6;
    float chestZ = -(female ? 0.120f : 0.121f) - pad - 0.014f;   // front surface at chest height (y ~0.40)
    switch (part) {
    case PP_TORSO_SHIRT: case PP_TORSO_COP: {
        // Pointed shirt collar around the neck
        b.color(255, 255, 255, MAT_CLOTH);
        Vec3 K[3] = {Vec3(0, 0.598f, 0.006f), Vec3(0, 0.632f, 0.010f), Vec3(0, 0.655f, 0.012f)};
        float ka[3] = {0.080f, 0.070f, 0.066f}, kb[3] = {0.068f, 0.060f, 0.058f};
        b.tube(1, K, ka, kb, 3, hi ? 20 : 8, false, false, 0.1f);
        for (int sd = -1; sd <= 1; sd += 2) {   // collar points
            b.quad(Vec3(sd * 0.004f, 0.598f, -0.068f), Vec3(sd * 0.050f, 0.612f, -0.052f), Vec3(sd * 0.034f, 0.580f, -0.074f), Vec3(sd * 0.006f, 0.570f, -0.078f));
            b.quad(Vec3(sd * 0.006f, 0.570f, -0.078f), Vec3(sd * 0.034f, 0.580f, -0.074f), Vec3(sd * 0.050f, 0.612f, -0.052f), Vec3(sd * 0.004f, 0.598f, -0.068f));
        }
        if (!hi) break;
        // Placket and buttons
        b.color(235, 235, 235, MAT_CLOTH);
        for (float y = 0.06f; y < 0.56f; y += 0.03f) {
            float z = -0.104f - 0.012f * smooth(0.2f, 0.42f, y) * smooth(0.55f, 0.45f, y) - pad - 0.001f;
            b.box(Vec3(-0.011f, y, z - 0.002f), Vec3(0.011f, y + 0.03f, z + 0.002f), false);
        }
        b.color(240, 240, 235);
        for (int i = 0; i < 6; ++i) {
            float y = 0.10f + i * 0.085f;
            float z = -0.104f - 0.012f * smooth(0.2f, 0.42f, y) * smooth(0.55f, 0.45f, y) - pad - 0.004f;
            b.cylinder(Vec3(0, y, z), 0.0045f, 0.002f, 6);
        }
        // Chest pocket(s)
        b.color(240, 240, 240, MAT_CLOTH);
        for (int sd = (part == PP_TORSO_COP ? -1 : 1); sd <= 1; sd += 2) {
            b.roundedBox(Vec3(sd * 0.095f - 0.042f, 0.34f, chestZ + 0.004f), Vec3(sd * 0.095f + 0.042f, 0.425f, chestZ + 0.010f), 0.8f, 8);
            b.roundedBox(Vec3(sd * 0.095f - 0.045f, 0.405f, chestZ + 0.001f), Vec3(sd * 0.095f + 0.045f, 0.435f, chestZ + 0.008f), 0.8f, 8);
        }
        break;
    }
    case PP_TORSO_JACKET: case PP_TORSO_SUIT: case PP_TORSO_F_COAT: {
        bool suit = part == PP_TORSO_SUIT;
        // Open front showing the shirt (and a tie with the suit)
        b.color(238, 238, 236);
        for (int i = 0; i < 5; ++i) {
            float y0 = 0.40f + i * 0.04f, y1 = y0 + 0.04f;
            float w0 = maxf(0.006f, (0.62f - y0) * 0.30f), w1 = maxf(0.006f, (0.62f - y1) * 0.30f);
            float z0 = chestZ + 0.006f + (y0 - 0.40f) * 0.15f, z1 = chestZ + 0.006f + (y1 - 0.40f) * 0.15f;
            b.quad(Vec3(-w0, y0, z0), Vec3(w0, y0, z0), Vec3(w1, y1, z1), Vec3(-w1, y1, z1));
        }
        if (suit) {
            b.color(120, 24, 32);
            Vec3 T[4] = {Vec3(0, 0.58f, chestZ - 0.001f), Vec3(0, 0.50f, chestZ - 0.002f), Vec3(0, 0.30f, chestZ + 0.000f), Vec3(0, 0.24f, chestZ + 0.006f)};
            float ta[4] = {0.010f, 0.016f, 0.022f, 0.004f}, tb[4] = {0.004f, 0.004f, 0.004f, 0.003f};
            b.tube(1, T, ta, tb, 4, 6, true, true, 0.4f);
        }
        // Lapels folded back over the chest
        b.color(255, 255, 255, MAT_CLOTH);
        for (int sd = -1; sd <= 1; sd += 2) {
            Vec3 a(sd * 0.012f, 0.40f, chestZ - 0.002f), c(sd * (0.075f + (suit ? 0.02f : 0.0f)), 0.50f, chestZ + 0.004f);
            Vec3 d(sd * 0.065f, 0.62f, -0.06f), e(sd * 0.040f, 0.60f, -0.075f);
            if (sd > 0) { b.quad(a, c, d, e); b.quad(e, d, c, a); } else { b.quad(e, d, c, a); b.quad(a, c, d, e); }
        }
        // Collar at the back of the neck
        Vec3 K[2] = {Vec3(0, 0.60f, 0.012f), Vec3(0, 0.66f, 0.016f)};
        float ka[2] = {0.088f, 0.078f}, kb[2] = {0.074f, 0.068f};
        b.tube(1, K, ka, kb, 2, hi ? 20 : 8, false, false, 0.1f);
        // Zip / button line and pocket flaps
        b.color(40, 40, 42);
        b.box(Vec3(-0.004f, part == PP_TORSO_F_COAT ? -0.33f : -0.07f, chestZ + 0.012f), Vec3(0.004f, 0.40f, chestZ + 0.016f), false);
        b.color(255, 255, 255, MAT_CLOTH);
        for (int sd = -1; sd <= 1; sd += 2) {
            b.roundedBox(Vec3(sd * 0.10f - 0.05f, 0.08f, -0.124f - pad), Vec3(sd * 0.10f + 0.05f, 0.105f, -0.114f - pad), 0.8f, 8);
            if (suit) { b.color(240, 240, 238); b.box(Vec3(-0.12f, 0.43f, chestZ + 0.002f), Vec3(-0.08f, 0.445f, chestZ + 0.006f)); b.color(255, 255, 255, MAT_CLOTH); }
        }
        if (suit) {
            b.color(20, 20, 22);
            for (int i = 0; i < 2; ++i) b.cylinder(Vec3(0.012f, 0.22f + i * 0.1f, chestZ + 0.012f), 0.007f, 0.003f, 8);
        }
        break;
    }
    case PP_TORSO_HOODIE: {
        // Hood bunched behind the neck, kangaroo pocket, drawstrings, ribbed hem
        b.color(255, 255, 255, MAT_CLOTH);
        Vec3 H[4] = {Vec3(0, 0.56f, 0.030f), Vec3(0, 0.62f, 0.050f), Vec3(0, 0.68f, 0.070f), Vec3(0, 0.70f, 0.080f)};
        float ha[4] = {0.120f, 0.110f, 0.090f, 0.050f}, hb[4] = {0.090f, 0.095f, 0.075f, 0.040f};
        int s = b.mark();
        b.tube(1, H, ha, hb, 4, hi ? 20 : 8, false, true, 0.2f);
        b.smoothFrom(s, 60.0f);
        paint(b, s, [](const Vec3& p, Vertex& v) { if (p.z < -0.03f) darken(v, 0.55f); });   // inside of the hood opening
        b.roundedBox(Vec3(-0.11f, 0.05f, -0.130f - pad), Vec3(0.11f, 0.20f, -0.112f - pad), 0.85f, 10);
        b.color(200, 200, 200, MAT_CLOTH);
        for (int sd = -1; sd <= 1; sd += 2) {
            Vec3 P[3] = {Vec3(sd * 0.03f, 0.58f, -0.085f), Vec3(sd * 0.032f, 0.50f, chestZ + 0.002f), Vec3(sd * 0.034f, 0.42f, chestZ + 0.000f)};
            float r[3] = {0.0025f, 0.0025f, 0.0035f};
            pipe(b, P, r, 3, 4, true);
        }
        Vec3 R[2] = {Vec3(0, -0.075f, 0), Vec3(0, -0.035f, 0)};
        float ra[2] = {0.176f + pad, 0.174f + pad}, rb[2] = {0.118f + pad, 0.116f + pad};
        b.color(225, 225, 225, MAT_CLOTH);
        b.tube(1, R, ra, rb, 2, hi ? 28 : 10, false, false, 0.22f);
        break;
    }
    case PP_TORSO_TEE: case PP_TORSO_F_TOP: {
        // Crew / scoop neck ribbing
        b.color(part == PP_TORSO_F_TOP ? 200 : 230, part == PP_TORSO_F_TOP ? 200 : 230, part == PP_TORSO_F_TOP ? 200 : 230, MAT_CLOTH);
        Vec3 K[2] = {Vec3(0, 0.606f, 0.006f), Vec3(0, 0.624f, 0.009f)};
        float ka[2] = {part == PP_TORSO_F_TOP ? 0.110f : 0.082f, part == PP_TORSO_F_TOP ? 0.100f : 0.074f};
        float kb[2] = {part == PP_TORSO_F_TOP ? 0.080f : 0.068f, part == PP_TORSO_F_TOP ? 0.076f : 0.062f};
        b.tube(1, K, ka, kb, 2, hi ? 24 : 8, false, false, 0.15f);
        break;
    }
    default: break;
    }
    if (part == PP_TORSO_COP) {
        // Badge, name plate, collar brass, shoulder patches, epaulets, mic
        b.color(225, 190, 90, MAT_CHROME);
        b.roundedBox(Vec3(-0.120f, 0.43f, chestZ - 0.004f), Vec3(-0.072f, 0.49f, chestZ + 0.006f), 0.4f, 8);
        b.color(15, 30, 80);
        b.box(Vec3(-0.106f, 0.452f, chestZ - 0.005f), Vec3(-0.086f, 0.468f, chestZ - 0.003f));
        b.color(28, 28, 30);
        b.box(Vec3(0.06f, 0.425f, chestZ + 0.002f), Vec3(0.135f, 0.445f, chestZ + 0.006f));
        b.color(230, 230, 230);
        b.box(Vec3(0.065f, 0.429f, chestZ + 0.0015f), Vec3(0.130f, 0.441f, chestZ + 0.0025f));
        b.color(225, 190, 90, MAT_CHROME);
        for (int sd = -1; sd <= 1; sd += 2) b.box(Vec3(sd * 0.045f - 0.008f, 0.600f, -0.073f), Vec3(sd * 0.045f + 0.008f, 0.612f, -0.068f));
        for (int sd = -1; sd <= 1; sd += 2) {
            b.color(255, 255, 255, MAT_CLOTH);   // epaulet
            b.roundedBox(Vec3(sd * 0.18f - 0.025f, 0.545f, -0.035f), Vec3(sd * 0.18f + 0.025f, 0.559f, 0.050f), 0.7f, 8);
            b.color(225, 190, 90, MAT_CHROME);
            b.sphere(Vec3(sd * 0.18f, 0.560f, -0.025f), 0.005f, 6, 4);
            b.color(30, 60, 150);   // shoulder patch
            float x = sd * (0.204f + pad);
            b.roundedBox(Vec3(minf(x, x + sd * 0.008f), 0.43f, -0.035f), Vec3(maxf(x, x + sd * 0.008f), 0.51f, 0.035f), 0.5f, 8);
            b.color(220, 185, 80);
            b.box(Vec3(minf(x, x + sd * 0.009f), 0.47f, -0.025f), Vec3(maxf(x, x + sd * 0.009f), 0.478f, 0.025f));
        }
        b.color(20, 20, 22);   // shoulder mic with cord
        b.roundedBox(Vec3(0.105f, 0.49f, chestZ - 0.012f), Vec3(0.150f, 0.56f, chestZ + 0.01f), 0.6f, 8);
        Vec3 cord[3] = {Vec3(0.13f, 0.49f, chestZ), Vec3(0.17f, 0.35f, -0.10f), Vec3(0.19f, 0.06f, -0.06f)};
        float cr[3] = {0.003f, 0.003f, 0.003f};
        pipe(b, cord, cr, 3, 4, false);
        // Outer vest carrier over the shirt: black panels front and back, shoulder straps, a white
        // POLICE placard on the chest and back, the badge pinned on the front, a pouch and a pen pocket
        {
            b.color(24, 26, 32);
            Vec3 V[4] = {Vec3(0, 0.10f, 0.006f), Vec3(0, 0.24f, 0.004f), Vec3(0, 0.38f, -0.008f), Vec3(0, 0.47f, -0.006f)};
            float va[4] = {0.188f, 0.198f, 0.212f, 0.200f}, vb[4] = {0.128f, 0.136f, 0.148f, 0.140f};
            b.tube(1, V, va, vb, 4, hi ? 28 : 10, false, false, 0.35f);
            for (int sd = -1; sd <= 1; sd += 2) {   // straps over the shoulders
                Vec3 S[3] = {Vec3(sd * 0.115f, 0.47f, -0.135f), Vec3(sd * 0.125f, 0.585f, -0.02f), Vec3(sd * 0.115f, 0.47f, 0.125f)};
                float sr[3] = {0.022f, 0.022f, 0.022f};
                pipe(b, S, sr, 3, 5, false);
            }
            float vz = -0.157f;   // the carrier's front surface
            b.color(235, 235, 232);
            b.box(Vec3(-0.085f, 0.265f, vz - 0.004f), Vec3(0.085f, 0.315f, vz + 0.002f), false);   // POLICE placard
            b.box(Vec3(-0.11f, 0.30f, 0.142f), Vec3(0.11f, 0.36f, 0.150f), false);                   // and on the back
            b.color(20, 30, 70);
            for (int i = 0; i < 6; ++i)   // the lettering, as dark ticks that read at a distance
                b.box(Vec3(-0.075f + i * 0.027f, 0.276f, vz - 0.006f), Vec3(-0.059f + i * 0.027f, 0.304f, vz - 0.004f), false);
            for (int i = 0; i < 6; ++i)
                b.box(Vec3(-0.098f + i * 0.035f, 0.312f, 0.150f), Vec3(-0.078f + i * 0.035f, 0.348f, 0.153f), false);
            b.color(225, 190, 90, MAT_CHROME);
            b.roundedBox(Vec3(-0.130f, 0.38f, vz - 0.008f), Vec3(-0.085f, 0.44f, vz + 0.002f), 0.4f, 8);   // badge
            b.color(32, 34, 40);
            b.roundedBox(Vec3(0.05f, 0.14f, vz - 0.03f), Vec3(0.13f, 0.22f, vz + 0.004f), 0.6f, 8);         // pouch
            b.roundedBox(Vec3(-0.13f, 0.14f, vz - 0.022f), Vec3(-0.06f, 0.20f, vz + 0.004f), 0.6f, 8);
        }
        // Duty belt with holster and gun, magazines, cuff case, radio, flashlight
        b.color(18, 18, 20);
        Vec3 Bc[2] = {Vec3(0, -0.035f, 0), Vec3(0, 0.035f, 0)};
        float ba[2] = {0.182f, 0.182f}, bb[2] = {0.124f, 0.124f};
        b.tube(1, Bc, ba, bb, 2, sides * 2, false, false, 0.22f);
        b.color(180, 180, 185, MAT_CHROME);
        b.box(Vec3(-0.025f, -0.02f, -0.128f), Vec3(0.025f, 0.02f, -0.122f));
        b.color(22, 22, 24);
        b.roundedBox(Vec3(0.165f, -0.14f, -0.07f), Vec3(0.215f, 0.05f, 0.06f), 0.5f, 8);    // holster
        b.color(30, 30, 32);
        b.roundedBox(Vec3(0.170f, 0.03f, -0.02f), Vec3(0.208f, 0.10f, 0.03f), 0.5f, 8);     // gun grip
        b.color(22, 22, 24);
        b.roundedBox(Vec3(-0.10f, -0.03f, -0.150f), Vec3(-0.04f, 0.04f, -0.122f), 0.5f, 8); // magazines
        b.roundedBox(Vec3(-0.10f, -0.03f, 0.115f), Vec3(-0.02f, 0.035f, 0.145f), 0.5f, 8);  // cuff case
        b.roundedBox(Vec3(-0.215f, -0.06f, -0.04f), Vec3(-0.170f, 0.06f, 0.05f), 0.5f, 8);  // radio
        b.color(30, 30, 32);
        Vec3 F[2] = {Vec3(-0.15f, -0.18f, 0.08f), Vec3(-0.15f, 0.03f, 0.08f)};
        float fr[2] = {0.014f, 0.016f};
        b.tube(1, F, fr, fr, 2, 8, true, true);                                              // flashlight
    } else if (part == PP_TORSO_SHIRT || part == PP_TORSO_SUIT) {
        // Belt (seen where the shirt tucks in)
        b.color(36, 26, 20);
        Vec3 Bc[2] = {Vec3(0, -0.022f, 0), Vec3(0, 0.018f, 0)};
        float ba[2] = {0.174f + pad, 0.173f + pad}, bb[2] = {0.116f + pad, 0.115f + pad};
        b.tube(1, Bc, ba, bb, 2, sides * 2, false, false, 0.22f);
        b.color(190, 180, 120, MAT_CHROME);
        b.box(Vec3(-0.022f, -0.016f, -0.122f - pad), Vec3(0.022f, 0.014f, -0.117f - pad));
    }
}

static void buildTorso(MeshBuilder& b, int part, int lod) {
    bool female = part == PP_TORSO_F_TOP || part == PP_TORSO_F_COAT;
    const Ring* body = female ? FEMALE_BODY : MALE_BODY;
    int n = 13;
    float pad = 0.004f, hemY = 0.0f, flare = 0.0f, bottom = 0.0f;
    switch (part) {
        case PP_TORSO_JACKET: pad = 0.014f; bottom = -0.07f; break;
        case PP_TORSO_HOODIE: pad = 0.016f; bottom = -0.07f; break;
        case PP_TORSO_TEE: pad = 0.006f; bottom = -0.07f; break;
        case PP_TORSO_SUIT: pad = 0.012f; hemY = -0.12f; flare = 0.006f; bottom = -0.07f; break;
        case PP_TORSO_COP: pad = 0.012f; break;   // body armor under the shirt
        case PP_TORSO_F_TOP: pad = 0.004f; bottom = -0.07f; break;
        case PP_TORSO_F_COAT: pad = 0.016f; hemY = -0.30f; flare = 0.030f; bottom = -0.07f; break;
        default: break;
    }
    int sides = lod == 0 ? 30 : 10;
    b.color(255, 255, 255, MAT_CLOTH);
    int s = loftBody(b, body, n, pad, hemY < 0.0f ? hemY : 1.0f, flare, sides, bottom);
    if (female) {
        // Bust: sculpt the front of the body itself (no separate shapes, so no seams)
        float amount = part == PP_TORSO_F_COAT ? 0.016f : 0.024f;
        for (int i = s; i < b.m->vertexCount; ++i) {
            Vertex& v = b.m->vertices[i];
            if (v.z > -0.02f) continue;
            float g = maxf(gauss2(v.x - 0.058f, v.y - 0.372f, 0.042f, 0.042f), gauss2(v.x + 0.058f, v.y - 0.372f, 0.042f, 0.042f));
            v.z -= amount * g * smooth(-0.02f, -0.09f, v.z);
        }
    }
    b.smoothFrom(s, 70.0f);
    // Baked cloth shading: armpits, side seams, under the collar, waist folds
    paint(b, s, [&](const Vec3& p, Vertex& v) {
        float k = 1.0f;
        float side = absf(p.x);
        k -= 0.25f * smooth(0.14f, 0.20f, side) * gauss1(p.y - 0.45f, 0.05f) * smooth(0.05f, -0.02f, absf(p.z) - 0.06f);
        k -= 0.10f * smooth(0.60f, 0.63f, p.y);
        k -= 0.12f * smooth(0.012f, 0.0f, absf(p.z - 0.0f)) * smooth(0.12f, 0.15f, side);   // side seams
        if (lod == 0 && p.y < 0.2f && p.y > -0.05f) k -= 0.04f * (0.5f + 0.5f * sinf(p.y * 90.0f + p.x * 20.0f));   // folds
        if (p.y < -0.02f) k -= 0.06f;
        k = clampf(k, 0.5f, 1.0f);
        setRGB(v, k, k, k);
        if (part == PP_TORSO_TEE && p.z < -0.03f && p.y > 0.585f && absf(p.x) < 0.07f) { setRGB(v, 1.0f, 0.97f, 0.95f); v.a = MAT_SKIN; }
    });
    torsoDetails(b, part, female, lod, pad);
}

// Pants from the waist down to the hip joints (moves with the hips, not the torso).
static void buildHips(MeshBuilder& b, int lod) {
    Vec3 C[5]; float A[5], B[5];
    const float y[5] = {-0.14f, -0.10f, -0.04f, 0.02f, 0.07f};
    const float a[5] = {0.150f, 0.168f, 0.176f, 0.172f, 0.162f};
    const float c[5] = {0.100f, 0.112f, 0.118f, 0.114f, 0.106f};
    for (int i = 0; i < 5; ++i) { C[i] = Vec3(0, y[i], 0.004f); A[i] = a[i]; B[i] = c[i]; }
    b.color(255, 255, 255, MAT_CLOTH);
    int s = b.mark();
    b.tube(1, C, A, B, 5, lod == 0 ? 28 : 10, true, false, 0.25f);
    b.smoothFrom(s, 70.0f);
    paint(b, s, [&](const Vec3& p, Vertex& v) {
        float k = 1.0f - 0.25f * smooth(-0.06f, -0.13f, p.y) * smooth(0.06f, 0.0f, absf(p.x));   // crotch
        k -= 0.15f * smooth(0.008f, 0.0f, absf(p.x)) * smooth(0.0f, -0.05f, p.z);               // fly / back seam
        setRGB(v, k, k, k);
    });
    if (lod == 0) {
        // Back pockets and front pocket openings
        b.color(225, 225, 225, MAT_CLOTH);
        for (int sd = -1; sd <= 1; sd += 2) {
            b.roundedBox(Vec3(sd * 0.075f - 0.045f, -0.10f, 0.112f), Vec3(sd * 0.075f + 0.045f, -0.02f, 0.122f), 0.85f, 8);
            Vec3 P[3] = {Vec3(sd * 0.09f, 0.03f, -0.112f), Vec3(sd * 0.13f, -0.01f, -0.10f), Vec3(sd * 0.16f, -0.04f, -0.07f)};
            float r[3] = {0.002f, 0.002f, 0.002f};
            b.color(160, 160, 160, MAT_CLOTH);
            pipe(b, P, r, 3, 4, false);
        }
    }
}

static void buildSkirt(MeshBuilder& b, int lod) {
    Vec3 C[5]; float A[5], B[5];
    const float y[5] = {-0.40f, -0.30f, -0.15f, 0.0f, 0.07f};
    const float a[5] = {0.218f, 0.210f, 0.198f, 0.184f, 0.172f};
    const float c[5] = {0.168f, 0.158f, 0.145f, 0.124f, 0.116f};
    for (int i = 0; i < 5; ++i) { C[i] = Vec3(0, y[i], 0.0f); A[i] = a[i]; B[i] = c[i]; }
    b.color(255, 255, 255, MAT_CLOTH);
    int s = b.mark();
    b.tube(1, C, A, B, 5, lod == 0 ? 30 : 10, false, false, 0.1f);
    // Inside of the skirt (so you can't see through it from below)
    Vec3 Ci[2] = {Vec3(0, -0.398f, 0), Vec3(0, -0.20f, 0)};
    float Ai[2] = {0.208f, 0.180f}, Bi[2] = {0.158f, 0.126f};
    int si = b.mark();
    b.tube(1, Ci, Ai, Bi, 2, lod == 0 ? 30 : 10, false, false, 0.1f);
    // flip the inner faces to point inward
    for (int i = si; i + 3 < b.m->vertexCount; i += 4) {
        Vertex* v = &b.m->vertices[i];
        for (int k = 0; k < 4; ++k) { v[k].nx = -v[k].nx; v[k].ny = -v[k].ny; v[k].nz = -v[k].nz; darken(v[k], 0.5f); }
    }
    for (int i = 0; i < b.m->indexCount; i += 3) {
        if (b.m->indices[i] < si) continue;
        uint16_t t = b.m->indices[i + 1]; b.m->indices[i + 1] = b.m->indices[i + 2]; b.m->indices[i + 2] = t;
    }
    b.smoothFrom(s, 60.0f);
    paint(b, s, [&](const Vec3& p, Vertex& v) {
        if (v.r < 200) return;
        float k = 0.9f + 0.1f * sinf(atan2f(p.x, p.z) * 14.0f) * smooth(0.0f, -0.35f, p.y);   // pleats
        setRGB(v, k, k, k);
    });
}

// ------------------------------------------------------------------ arms and hands
static void buildUpperArm(MeshBuilder& b, int part, int lod) {
    float pad = part == PP_UPPER_JACKET ? 0.012f : 0.003f;
    const int n = 8;
    const float y[n] = {0.035f, 0.02f, -0.02f, -0.08f, -0.15f, -0.22f, -0.28f, -0.315f};
    const float a[n] = {0.030f, 0.050f, 0.058f, 0.054f, 0.050f, 0.046f, 0.042f, 0.041f};
    const float c[n] = {0.032f, 0.052f, 0.058f, 0.057f, 0.052f, 0.047f, 0.043f, 0.042f};
    const float z[n] = {0.0f, 0.0f, 0.0f, -0.004f, -0.006f, -0.004f, 0.0f, 0.0f};
    Vec3 C[n]; float A[n], B[n];
    for (int i = 0; i < n; ++i) { C[i] = Vec3(0, y[i], z[i]); A[i] = a[i] + pad; B[i] = c[i] + pad; }
    b.color(255, 255, 255, MAT_CLOTH);
    int s = b.mark();
    b.tube(1, C, A, B, n, lod == 0 ? 20 : 8, true, false, 0.05f);
    b.smoothFrom(s, 70.0f);
    bool shortSleeve = part == PP_UPPER_SHORT;
    paint(b, s, [&](const Vec3& p, Vertex& v) {
        float k = 1.0f - 0.18f * smooth(-0.26f, -0.31f, p.y) * smooth(0.0f, -0.03f, p.z);   // inner elbow crease
        k -= 0.15f * smooth(0.0f, -0.03f, p.y) * smooth(0.0f, -0.04f, p.x + 0.02f);          // armpit side
        setRGB(v, k, k, k);
        if (shortSleeve && p.y < -0.125f) { setRGB(v, 1.0f, 0.97f, 0.95f); v.a = MAT_SKIN; }
    });
    if (shortSleeve) {
        b.color(235, 235, 235, MAT_CLOTH);   // sleeve hem
        Vec3 H[2] = {Vec3(0, -0.135f, -0.006f), Vec3(0, -0.115f, -0.006f)};
        float ha[2] = {0.058f, 0.058f}, hb[2] = {0.060f, 0.060f};
        b.tube(1, H, ha, hb, 2, lod == 0 ? 20 : 8, false, false, 0.05f);
    }
}

// Right hand: palm faces -X (toward the body), thumb forward (-Z), fingers relaxed and slightly curled.
static void buildHand(MeshBuilder& b, int lod) {
    b.color(255, 255, 255, MAT_SKIN);
    int s = b.mark();
    if (lod > 0) {
        Vec3 H[5]; float ha[5], hb[5];
        H[0] = Vec3(0, -0.232f, 0); ha[0] = 0.020f; hb[0] = 0.028f;
        H[1] = Vec3(-0.002f, -0.262f, -0.002f); ha[1] = 0.019f; hb[1] = 0.040f;
        H[2] = Vec3(-0.004f, -0.315f, -0.002f); ha[2] = 0.019f; hb[2] = 0.043f;
        H[3] = Vec3(-0.010f, -0.365f, 0.0f); ha[3] = 0.017f; hb[3] = 0.039f;
        H[4] = Vec3(-0.014f, -0.388f, 0.0f); ha[4] = 0.010f; hb[4] = 0.024f;
        b.tube(1, H, ha, hb, 5, 8, false, true, 0.35f);
        b.smoothFrom(s, 60.0f);
        Vec3 T[3] = {Vec3(-0.004f, -0.255f, -0.030f), Vec3(-0.012f, -0.29f, -0.045f), Vec3(-0.016f, -0.315f, -0.048f)};
        float tr[3] = {0.011f, 0.010f, 0.008f};
        pipe(b, T, tr, 3, 6, true);
        return;
    }
    // Palm
    Vec3 P[4]; float pa[4], pb[4];
    P[0] = Vec3(0.000f, -0.228f, 0.0f); pa[0] = 0.019f; pb[0] = 0.027f;
    P[1] = Vec3(-0.001f, -0.252f, -0.002f); pa[1] = 0.017f; pb[1] = 0.036f;
    P[2] = Vec3(-0.003f, -0.290f, -0.001f); pa[2] = 0.016f; pb[2] = 0.040f;
    P[3] = Vec3(-0.005f, -0.322f, 0.0f); pa[3] = 0.014f; pb[3] = 0.037f;
    b.tube(1, P, pa, pb, 4, 16, false, true, 0.45f);
    b.smoothFrom(s, 65.0f);
    // Four fingers: index (front) to little finger (back), each with three curled segments
    const float fz[4] = {-0.026f, -0.009f, 0.008f, 0.024f};
    const float len[4] = {0.074f, 0.082f, 0.077f, 0.062f};
    const float rad[4] = {0.0088f, 0.0090f, 0.0085f, 0.0075f};
    for (int f = 0; f < 4; ++f) {
        Vec3 pts[4];
        float rr[4];
        pts[0] = Vec3(-0.004f, -0.318f + absf(fz[f] + 0.001f) * 0.15f, fz[f]);
        float seg[3] = {len[f] * 0.45f, len[f] * 0.31f, len[f] * 0.24f};
        float bend = 0.0f;
        for (int k = 0; k < 3; ++k) {
            bend += (k == 0 ? 0.30f : 0.42f) + f * 0.05f;   // curl toward the palm, more for the little finger
            Vec3 dir(-sinf(bend), -cosf(bend), (fz[f] - 0.0f) * 0.6f);
            pts[k + 1] = pts[k] + dir.normalized() * seg[k];
        }
        rr[0] = rad[f]; rr[1] = rad[f] * 0.92f; rr[2] = rad[f] * 0.84f; rr[3] = rad[f] * 0.74f;
        int fs = b.mark();
        pipe(b, pts, rr, 4, 8, true);
        b.smoothFrom(fs, 70.0f);
        // Lighter nail on the back of the fingertip
        paint(b, fs, [&](const Vec3& p, Vertex& v) {
            if ((p - pts[3]).len() < rad[f] * 1.4f && p.x > pts[3].x + rad[f] * 0.2f) setRGB(v, 1.0f, 0.90f, 0.88f);
            else if ((p - pts[1]).len() < rad[f] * 1.1f || (p - pts[2]).len() < rad[f] * 1.05f) setRGB(v, 0.94f, 0.88f, 0.86f);   // knuckle creases
        });
    }
    // Thumb: from the base of the palm, forward and down, curving in
    Vec3 T[4] = {Vec3(-0.006f, -0.248f, -0.026f), Vec3(-0.014f, -0.272f, -0.042f), Vec3(-0.020f, -0.297f, -0.048f), Vec3(-0.024f, -0.318f, -0.046f)};
    float tr[4] = {0.0125f, 0.0105f, 0.0095f, 0.0082f};
    int ts = b.mark();
    pipe(b, T, tr, 4, 8, true);
    b.smoothFrom(ts, 70.0f);
}

static void buildForearm(MeshBuilder& b, int part, int lod) {
    bool bare = part == PP_FORE_BARE_R || part == PP_FORE_BARE_L;
    const int n = 6;
    const float y[n] = {0.03f, 0.0f, -0.06f, -0.13f, -0.20f, -0.236f};
    const float a[n] = {0.040f, 0.044f, 0.045f, 0.039f, 0.031f, 0.026f};
    const float c[n] = {0.042f, 0.046f, 0.045f, 0.036f, 0.025f, 0.021f};
    Vec3 C[n]; float A[n], B[n];
    float pad = bare ? 0.0f : 0.005f;
    for (int i = 0; i < n; ++i) { C[i] = Vec3(0, y[i], i == 2 ? -0.004f : 0.0f); A[i] = a[i] + pad; B[i] = c[i] + pad; }
    b.color(255, 255, 255, bare ? MAT_SKIN : MAT_CLOTH);
    int s = b.mark();
    b.tube(1, C, A, B, n, lod == 0 ? 18 : 8, true, false, 0.08f);
    b.smoothFrom(s, 70.0f);
    if (!bare) {
        paint(b, s, [&](const Vec3& p, Vertex& v) {
            float k = 1.0f - 0.08f * (0.5f + 0.5f * sinf(p.y * 70.0f)) * smooth(-0.10f, -0.20f, p.y);   // bunched sleeve
            setRGB(v, k, k, k);
        });
        b.color(235, 235, 235, MAT_CLOTH);   // cuff
        Vec3 K[2] = {Vec3(0, -0.230f, 0), Vec3(0, -0.205f, 0)};
        float ka[2] = {0.031f, 0.033f}, kb[2] = {0.026f, 0.028f};
        b.tube(1, K, ka, kb, 2, lod == 0 ? 18 : 8, true, false, 0.2f);
    } else {
        paint(b, s, [&](const Vec3& p, Vertex& v) { (void)p; setRGB(v, 1.0f, 0.97f, 0.95f); });
    }
    buildHand(b, lod);
}

// ------------------------------------------------------------------ legs and shoes
static void buildThigh(MeshBuilder& b, bool bare, int lod) {
    const int n = 7;
    const float y[n] = {0.06f, 0.02f, -0.06f, -0.18f, -0.30f, -0.40f, -0.475f};
    const float a[n] = {0.084f, 0.088f, 0.086f, 0.077f, 0.066f, 0.058f, 0.056f};
    const float c[n] = {0.086f, 0.092f, 0.092f, 0.082f, 0.068f, 0.060f, 0.060f};
    const float z[n] = {0.0f, -0.004f, -0.008f, -0.010f, -0.006f, -0.002f, 0.0f};
    float pad = bare ? -0.006f : 0.004f;
    Vec3 C[n]; float A[n], B[n];
    for (int i = 0; i < n; ++i) { C[i] = Vec3(0, y[i], z[i]); A[i] = a[i] + pad; B[i] = c[i] + pad; }
    b.color(255, 255, 255, bare ? MAT_SKIN : MAT_CLOTH);
    int s = b.mark();
    b.tube(1, C, A, B, n, lod == 0 ? 22 : 8, false, false, 0.05f);
    b.smoothFrom(s, 70.0f);
    paint(b, s, [&](const Vec3& p, Vertex& v) {
        if (bare) { setRGB(v, 1.0f, 0.97f, 0.95f); return; }
        float k = 1.0f - 0.10f * smooth(0.008f, 0.0f, absf(p.x + 0.0f) - 0.07f);   // outer seam
        k -= 0.06f * (0.5f + 0.5f * sinf(p.y * 60.0f)) * smooth(-0.32f, -0.42f, p.y) * smooth(0.0f, -0.05f, p.z);   // knee folds
        setRGB(v, k, k, k);
    });
}

// Shoe lofted from heel to toe. Upper color rgb, sole color, sole thickness.
static void shoe(MeshBuilder& b, int lod, float wMul, const uint8_t up[3], const uint8_t sole[3], float soleT, float heelLift, uint8_t mat = MAT_PLAIN) {
    Vec3 S[6]; float sa[6], sb[6];
    float yb = -0.447f;
    S[0] = Vec3(0, -0.405f + heelLift, 0.085f); sa[0] = 0.034f * wMul; sb[0] = 0.040f;
    S[1] = Vec3(0, -0.408f + heelLift * 0.8f, 0.050f); sa[1] = 0.044f * wMul; sb[1] = 0.050f;
    S[2] = Vec3(0, -0.418f, -0.020f); sa[2] = 0.048f * wMul; sb[2] = 0.040f;
    S[3] = Vec3(0, -0.428f, -0.090f); sa[3] = 0.048f * wMul; sb[3] = 0.030f;
    S[4] = Vec3(0, -0.433f, -0.150f); sa[4] = 0.040f * wMul; sb[4] = 0.022f;
    S[5] = Vec3(0, -0.437f, -0.185f); sa[5] = 0.024f * wMul; sb[5] = 0.013f;
    b.color(up[0], up[1], up[2], mat);
    int s = b.mark();
    b.tube(2, S, sa, sb, 6, lod == 0 ? 16 : 6, true, true, 0.35f);
    b.smoothFrom(s, 60.0f);
    // Sole
    b.color(sole[0], sole[1], sole[2]);
    b.roundedBox(Vec3(-0.052f * wMul, yb - soleT + heelLift * 0.5f, -0.195f), Vec3(0.052f * wMul, yb + 0.012f, 0.096f), 0.8f, lod == 0 ? 12 : 6);
    if (heelLift > 0.0f) b.box(Vec3(-0.025f, yb - soleT, 0.05f), Vec3(0.025f, yb + heelLift * 0.5f, 0.09f));
}

static void buildShin(MeshBuilder& b, int part, int lod) {
    bool bare = part == PP_SHIN_BARE_FLAT;
    // Calf and ankle, or a straight trouser leg falling over the shoe
    const int n = 6;
    const float y[n] = {0.03f, -0.04f, -0.13f, -0.25f, -0.36f, -0.405f};
    float a[n] = {0.056f, 0.058f, 0.059f, 0.050f, 0.040f, 0.036f};
    float c[n] = {0.060f, 0.064f, 0.068f, 0.056f, 0.042f, 0.040f};
    float z[n] = {0.0f, 0.004f, 0.010f, 0.006f, 0.0f, 0.0f};
    if (!bare) for (int i = 2; i < n; ++i) { a[i] = maxf(a[i], 0.054f); c[i] = maxf(c[i], 0.058f); z[i] = 0.004f; }
    if (part == PP_SHIN_BOOT) { a[4] = a[5] = 0.054f; }
    Vec3 C[n]; float A[n], B[n];
    for (int i = 0; i < n; ++i) { C[i] = Vec3(0, y[i], z[i]); A[i] = a[i] + (bare ? -0.004f : 0.003f); B[i] = c[i] + (bare ? -0.004f : 0.003f); }
    b.color(255, 255, 255, bare ? MAT_SKIN : MAT_CLOTH);
    int s = b.mark();
    b.tube(1, C, A, B, n, lod == 0 ? 20 : 8, false, false, 0.05f);
    b.smoothFrom(s, 70.0f);
    paint(b, s, [&](const Vec3& p, Vertex& v) {
        if (bare) { setRGB(v, 1.0f, 0.97f, 0.95f); return; }
        float k = 1.0f - 0.10f * (0.5f + 0.5f * sinf(p.y * 45.0f)) * smooth(-0.30f, -0.40f, p.y);   // break over the shoe
        setRGB(v, k, k, k);
    });
    static const uint8_t black[3] = {24, 20, 18}, dark[3] = {14, 14, 14}, white[3] = {236, 236, 232}, offwhite[3] = {246, 246, 240};
    static const uint8_t tan[3] = {150, 110, 80}, red[3] = {120, 30, 36}, beige[3] = {190, 170, 140};
    switch (part) {
    case PP_SHIN_DRESS: shoe(b, lod, 1.0f, black, dark, 0.012f, 0.0f); break;
    case PP_SHIN_SNEAKER:
        shoe(b, lod, 1.05f, white, offwhite, 0.022f, 0.0f);
        if (lod == 0) {
            b.color(60, 70, 90);   // side panel stripe
            for (int sd = -1; sd <= 1; sd += 2)
                b.quad(Vec3(sd * 0.0505f, -0.425f, 0.02f), Vec3(sd * 0.0505f, -0.430f, -0.09f), Vec3(sd * 0.047f, -0.410f, -0.07f), Vec3(sd * 0.048f, -0.405f, 0.03f)),
                b.quad(Vec3(sd * 0.048f, -0.405f, 0.03f), Vec3(sd * 0.047f, -0.410f, -0.07f), Vec3(sd * 0.0505f, -0.430f, -0.09f), Vec3(sd * 0.0505f, -0.425f, 0.02f));
            b.color(230, 230, 225);
            for (int i = 0; i < 4; ++i) b.box(Vec3(-0.018f, -0.392f - i * 0.008f, -0.03f - i * 0.022f), Vec3(0.018f, -0.386f - i * 0.008f, -0.022f - i * 0.022f));
        }
        break;
    case PP_SHIN_BOOT: {
        shoe(b, lod, 1.08f, black, dark, 0.020f, 0.0f);
        b.color(24, 20, 18);
        Vec3 Bt[2] = {Vec3(0, -0.42f, 0.01f), Vec3(0, -0.31f, 0.006f)};
        float ba[2] = {0.052f, 0.058f}, bb[2] = {0.060f, 0.064f};
        b.tube(1, Bt, ba, bb, 2, lod == 0 ? 16 : 6, false, false, 0.1f);
        break;
    }
    case PP_SHIN_FLAT: shoe(b, lod, 0.9f, tan, black, 0.010f, 0.0f); break;
    case PP_SHIN_BARE_FLAT: {
        // Bare foot top in a low shoe
        b.color(255, 255, 255, MAT_SKIN);
        Vec3 F[4] = {Vec3(0, -0.405f, 0.045f), Vec3(0, -0.418f, -0.02f), Vec3(0, -0.430f, -0.10f), Vec3(0, -0.437f, -0.16f)};
        float fa[4] = {0.034f, 0.038f, 0.040f, 0.030f}, fb[4] = {0.036f, 0.026f, 0.018f, 0.012f};
        int fs = b.mark();
        b.tube(2, F, fa, fb, 4, lod == 0 ? 14 : 6, false, true, 0.3f);
        b.smoothFrom(fs, 60.0f);
        paint(b, fs, [](const Vec3& p, Vertex& v) { (void)p; setRGB(v, 1.0f, 0.97f, 0.95f); });
        static const uint8_t shoeC[3][3] = {{20, 20, 22}, {120, 30, 36}, {190, 170, 140}};
        (void)red; (void)beige;
        const uint8_t* sc = shoeC[0];
        b.color(sc[0], sc[1], sc[2]);
        b.roundedBox(Vec3(-0.044f, -0.452f, -0.19f), Vec3(0.044f, -0.434f, 0.09f), 0.8f, lod == 0 ? 12 : 6);
        Vec3 T[3] = {Vec3(0, -0.432f, -0.08f), Vec3(0, -0.436f, -0.15f), Vec3(0, -0.440f, -0.186f)};
        float ta[3] = {0.044f, 0.040f, 0.024f}, tb[3] = {0.021f, 0.016f, 0.010f};
        b.tube(2, T, ta, tb, 3, lod == 0 ? 14 : 6, true, true, 0.3f);
        Vec3 H[2] = {Vec3(0, -0.438f, 0.088f), Vec3(0, -0.438f, 0.03f)};
        float ha[2] = {0.036f, 0.040f}, hb[2] = {0.022f, 0.016f};
        b.tube(2, H, ha, hb, 2, lod == 0 ? 14 : 6, true, false, 0.3f);
        break;
    }
    default: break;
    }
}

// ------------------------------------------------------------------ library
// Mirror a mesh left-right (the left hand is the right hand mirrored).
static void mirrorInto(MeshData& dst, const MeshData& src) {
    for (int i = 0; i < src.vertexCount; ++i) {
        Vertex v = src.vertices[i];
        v.x = -v.x; v.nx = -v.nx;
        dst.vertices[i] = v;
    }
    for (int i = 0; i + 2 < src.indexCount; i += 3) {
        dst.indices[i] = src.indices[i]; dst.indices[i + 1] = src.indices[i + 2]; dst.indices[i + 2] = src.indices[i + 1];
    }
    dst.vertexCount = src.vertexCount;
    dst.indexCount = src.indexCount;
}

void buildPeople(MeshLibrary& lib) {
    for (int part = 0; part < PP_COUNT; ++part) {
        for (int lod = 0; lod < 2; ++lod) {
            int id = MeshLibrary::pedMesh(part, lod);
            lib.allocLarge(id, 30000, 45000);
            MeshData& m = lib.edit(id);
            if (part == PP_FORE_SLEEVE_L || part == PP_FORE_BARE_L) {
                mirrorInto(m, lib.get(MeshLibrary::pedMesh(part - 1, lod)));
            } else if (lib.ps1People) {
                MeshBuilder b(&m);
                buildPs1Part(b, part);
            } else {
                MeshBuilder b(&m);
                switch (part) {
                    case PP_HEAD_M: buildHead(b, false, lod); break;
                    case PP_HEAD_F: buildHead(b, true, lod); break;
                    case PP_HAIR_SHORT: case PP_HAIR_CAP: case PP_HAIR_BUZZ: case PP_HAIR_CURLY: case PP_COP_CAP:
                        buildHair(b, part, false, lod); break;
                    case PP_HAIR_LONG: case PP_HAIR_BUN: buildHair(b, part, true, lod); break;
                    case PP_HIPS: buildHips(b, lod); break;
                    case PP_SKIRT: buildSkirt(b, lod); break;
                    case PP_UPPER_SLEEVE: case PP_UPPER_JACKET: case PP_UPPER_SHORT: buildUpperArm(b, part, lod); break;
                    case PP_FORE_SLEEVE_R: case PP_FORE_BARE_R: buildForearm(b, part, lod); break;
                    case PP_THIGH_PANTS: buildThigh(b, false, lod); break;
                    case PP_THIGH_BARE: buildThigh(b, true, lod); break;
                    case PP_SHIN_DRESS: case PP_SHIN_SNEAKER: case PP_SHIN_BOOT: case PP_SHIN_FLAT: case PP_SHIN_BARE_FLAT:
                        buildShin(b, part, lod); break;
                    default: buildTorso(b, part, lod); break;
                }
            }
            MeshBuilder fin(&m);
            fin.finish();
            MeshLibrary::weldAndTrim(m);
        }
    }
}
