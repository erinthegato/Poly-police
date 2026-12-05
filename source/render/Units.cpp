// Support units: the police dog (a German shepherd, drawn in parts so it can trot and sit),
// the Air 3 helicopter and its searchlight.
#include "Models.h"

// ---------------------------------------------------------------- the dog
// Coat colors: tan legs and chest, a black saddle over the back, dark muzzle.
static void tan(MeshBuilder& b) { b.color(178, 128, 72); }
static void saddle(MeshBuilder& b) { b.color(36, 30, 27); }

static void buildDogBody(MeshData* m) {
    MeshBuilder b(m);
    // Torso along Z: deep chest at the front (-Z), tucked waist, rump at the back
    Vec3 C[6] = {Vec3(0, 0.47f, -0.40f), Vec3(0, 0.46f, -0.27f), Vec3(0, 0.48f, -0.06f), Vec3(0, 0.48f, 0.12f),
                 Vec3(0, 0.48f, 0.28f), Vec3(0, 0.46f, 0.40f)};
    float rx[6] = {0.10f, 0.155f, 0.155f, 0.13f, 0.145f, 0.09f};
    float ry[6] = {0.13f, 0.19f, 0.17f, 0.135f, 0.145f, 0.10f};
    tan(b);
    int s0 = b.mark();
    b.tube(2, C, rx, ry, 6, 10, true, true, 0.15f);
    b.smoothFrom(s0, 70.0f);
    // The black saddle: a slightly bigger half-shell over the back
    saddle(b);
    for (int i = 1; i + 1 < 5; ++i) {
        Vec3 a = C[i], c = C[i + 1];
        const int N = 5;
        for (int k = 0; k < N; ++k) {
            float t0 = PI * (0.12f + 0.76f * k / N), t1 = PI * (0.12f + 0.76f * (k + 1) / N);
            Vec3 p00(a.x + cosf(t0) * rx[i] * 1.06f, a.y + sinf(t0) * ry[i] * 1.06f, a.z);
            Vec3 p01(a.x + cosf(t1) * rx[i] * 1.06f, a.y + sinf(t1) * ry[i] * 1.06f, a.z);
            Vec3 p10(c.x + cosf(t0) * rx[i + 1] * 1.06f, c.y + sinf(t0) * ry[i + 1] * 1.06f, c.z);
            Vec3 p11(c.x + cosf(t1) * rx[i + 1] * 1.06f, c.y + sinf(t1) * ry[i + 1] * 1.06f, c.z);
            Vec3 n = (p01 - p00).cross(p10 - p00);
            Vec3 out = (p00 + p11) * 0.5f - (a + c) * 0.5f;
            if (n.dot(out) >= 0) b.quad(p00, p01, p11, p10); else b.quad(p10, p11, p01, p00);
        }
    }
    // Neck up and forward to the head
    tan(b);
    Vec3 N[3] = {Vec3(0, 0.50f, -0.32f), Vec3(0, 0.60f, -0.42f), Vec3(0, 0.66f, -0.46f)};
    float nr[3] = {0.115f, 0.095f, 0.08f};
    int s1 = b.mark();
    b.tube(2, N, nr, nr, 3, 8, false, true, 0.1f);
    b.smoothFrom(s1, 70.0f);
    // Police harness: a navy vest with a reflective band
    b.color(28, 34, 58);
    b.roundedBox(Vec3(-0.165f, 0.34f, -0.30f), Vec3(0.165f, 0.66f, -0.04f), 0.7f, 8);
    b.color(210, 210, 200, MAT_GLOW);
    b.box(Vec3(-0.17f, 0.48f, -0.24f), Vec3(0.17f, 0.51f, -0.10f));
    b.finish();
}

static void buildDogHead(MeshData* m) {
    MeshBuilder b(m);
    tan(b);
    int s0 = b.mark();
    b.sphere(Vec3(0, 0.05f, -0.03f), 0.115f, 10, 7, 0.95f);
    // Long muzzle with a dark top and a black nose
    Vec3 C[3] = {Vec3(0, 0.03f, -0.09f), Vec3(0, 0.012f, -0.19f), Vec3(0, 0.0f, -0.26f)};
    float rx[3] = {0.07f, 0.052f, 0.036f}, ry[3] = {0.065f, 0.045f, 0.034f};
    b.color(70, 52, 38);
    b.tube(2, C, rx, ry, 3, 8, false, true, 0.2f);
    b.smoothFrom(s0, 70.0f);
    b.color(14, 12, 12);
    b.sphere(Vec3(0, 0.014f, -0.272f), 0.026f, 6, 4, 0.8f);
    // Eyes
    b.color(30, 22, 16);
    b.sphere(Vec3(0.05f, 0.085f, -0.1f), 0.015f, 5, 3);
    b.sphere(Vec3(-0.05f, 0.085f, -0.1f), 0.015f, 5, 3);
    // Tall pointed ears, black on the back
    for (int s = -1; s <= 1; s += 2) {
        Vec3 base0(s * 0.035f, 0.14f, 0.0f), base1(s * 0.095f, 0.12f, 0.02f), tip(s * 0.085f, 0.27f, 0.0f);
        Vec3 back = Vec3(0, 0, 0.012f);
        saddle(b);
        Vec3 n = (base1 - base0).cross(tip - base0);
        if (n.z > 0) b.tri(base0 + back, base1 + back, tip + back); else b.tri(base0 + back, tip + back, base1 + back);
        b.color(150, 104, 62);
        if (n.z > 0) b.tri(base0, tip, base1); else b.tri(base0, base1, tip);
    }
    b.finish();
}

static void buildDogLeg(MeshData* m) {
    MeshBuilder b(m);
    tan(b);
    Vec3 C[4] = {Vec3(0, 0.0f, 0), Vec3(0, -0.16f, 0.015f), Vec3(0, -0.32f, 0.0f), Vec3(0, -0.40f, -0.01f)};
    float r[4] = {0.072f, 0.05f, 0.035f, 0.036f};
    int s0 = b.mark();
    b.tube(1, C, r, r, 4, 7, true, false, 0.1f);
    b.smoothFrom(s0, 70.0f);
    b.color(120, 86, 52);
    b.roundedBox(Vec3(-0.04f, -0.42f, -0.07f), Vec3(0.04f, -0.38f, 0.025f), 0.6f, 6);   // paw
    b.finish();
}

static void buildDogTail(MeshData* m) {
    MeshBuilder b(m);
    Vec3 C[4] = {Vec3(0, 0, 0), Vec3(0, -0.06f, 0.12f), Vec3(0, -0.16f, 0.22f), Vec3(0, -0.28f, 0.27f)};
    float r[4] = {0.04f, 0.05f, 0.045f, 0.022f};
    saddle(b);
    int s0 = b.mark();
    b.tube(2, C, r, r, 4, 7, true, true, 0.0f);
    b.smoothFrom(s0, 80.0f);
    b.finish();
}

// ---------------------------------------------------------------- Air 3
// A light police helicopter: white with a navy belly stripe, POLICE on both sides, skids,
// a searchlight under the nose. Nose toward -Z, the top of the rotor mast at y = 0.
static void buildHelicopter(MeshData* m) {
    MeshBuilder b(m);
    // Cabin pod: rounder at the nose, narrowing into the tail boom
    Vec3 C[7] = {Vec3(0, -1.55f, -2.6f), Vec3(0, -1.45f, -2.2f), Vec3(0, -1.35f, -1.3f), Vec3(0, -1.30f, -0.2f),
                 Vec3(0, -1.30f, 0.8f), Vec3(0, -1.10f, 1.8f), Vec3(0, -0.95f, 2.4f)};
    float rx[7] = {0.25f, 0.62f, 0.82f, 0.84f, 0.78f, 0.45f, 0.24f};
    float ry[7] = {0.25f, 0.62f, 0.82f, 0.85f, 0.75f, 0.40f, 0.22f};
    b.color(232, 234, 236, MAT_PAINT);
    int s0 = b.mark();
    b.tube(2, C, rx, ry, 7, 14, true, false, 0.12f);
    b.smoothFrom(s0, 60.0f);
    // Tail boom and fin
    Vec3 T[3] = {Vec3(0, -0.95f, 2.3f), Vec3(0, -0.85f, 5.2f), Vec3(0, -0.78f, 7.0f)};
    float tr[3] = {0.24f, 0.15f, 0.11f};
    int s1 = b.mark();
    b.tube(2, T, tr, tr, 3, 8, false, true, 0.0f);
    b.smoothFrom(s1, 60.0f);
    b.color(28, 36, 70);
    b.box(Vec3(-0.04f, -1.3f, 6.5f), Vec3(0.04f, 0.2f, 7.3f), true, true);          // vertical fin
    b.box(Vec3(-0.85f, -0.84f, 5.6f), Vec3(0.85f, -0.78f, 6.0f), true, true);       // stabilizer
    // Navy stripe along the belly and "POLICE" on both sides
    b.color(28, 36, 70);
    b.box(Vec3(-0.86f, -1.78f, -1.4f), Vec3(0.86f, -1.55f, 1.1f), true, true);
    b.color(28, 36, 70);
    float th = 0.42f, tw = signTextWidth("POLICE", th);
    signText(b, Vec3(0.865f, -1.25f, tw * 0.5f - 0.1f), Vec3(0, 0, -1), th, "POLICE");
    signText(b, Vec3(-0.865f, -1.25f, -tw * 0.5f - 0.1f), Vec3(0, 0, 1), th, "POLICE");
    // Glass: windshield wrapped around the nose and side windows
    b.color(30, 40, 50, MAT_GLASS);
    Vec3 G[3] = {Vec3(0, -1.30f, -2.45f), Vec3(0, -1.10f, -1.85f), Vec3(0, -0.98f, -1.1f)};
    float gx[3] = {0.40f, 0.70f, 0.80f}, gy[3] = {0.30f, 0.50f, 0.55f};
    int s2 = b.mark();
    b.tube(2, G, gx, gy, 3, 12, true, false, 0.1f);
    b.smoothFrom(s2, 60.0f);
    // Engine cowling and the rotor mast
    b.color(200, 202, 206, MAT_PAINT);
    b.roundedBox(Vec3(-0.55f, -0.75f, -0.4f), Vec3(0.55f, -0.35f, 1.6f), 0.6f, 10);
    b.color(50, 52, 56);
    b.cylinder(Vec3(0, -0.4f, 0), 0.09f, 0.4f, 8);
    b.cylinder(Vec3(0, -0.12f, 0), 0.22f, 0.12f, 10);
    // Skids
    b.color(60, 62, 66);
    for (int s = -1; s <= 1; s += 2) {
        b.beam(Vec3(s * 1.0f, -2.55f, -1.6f), Vec3(s * 1.0f, -2.55f, 1.4f), 0.06f);
        b.beam(Vec3(s * 1.0f, -2.55f, -1.6f), Vec3(s * 1.0f, -2.42f, -1.95f), 0.06f);
        b.beam(Vec3(s * 0.55f, -1.9f, -0.9f), Vec3(s * 1.0f, -2.55f, -0.9f), 0.05f);
        b.beam(Vec3(s * 0.55f, -1.9f, 0.8f), Vec3(s * 1.0f, -2.55f, 0.8f), 0.05f);
    }
    // Searchlight under the nose (the lens glows when it's on: drawn as headlight material)
    b.color(40, 42, 46);
    b.cylinder(Vec3(0.35f, -2.25f, -1.6f), 0.18f, 0.3f, 10);
    b.color(255, 250, 235, MAT_HEADLIGHT);
    b.box(Vec3(0.22f, -2.27f, -1.73f), Vec3(0.48f, -2.25f, -1.47f));
    // Navigation lights: steady red left and green right; the white tail strobe and the red
    // beacon on the belly blink (brake-light material, driven by the draw item's flash)
    b.color(255, 40, 30, MAT_HEADLIGHT);
    b.box(Vec3(-0.9f, -0.84f, 5.7f), Vec3(-0.8f, -0.74f, 5.85f));
    b.color(40, 255, 80, MAT_HEADLIGHT);
    b.box(Vec3(0.8f, -0.84f, 5.7f), Vec3(0.9f, -0.74f, 5.85f));
    b.color(255, 255, 255, MAT_TAILLIGHT);
    b.box(Vec3(-0.06f, 0.2f, 7.0f), Vec3(0.06f, 0.3f, 7.15f));
    b.color(255, 30, 20, MAT_TAILLIGHT);
    b.box(Vec3(-0.09f, -1.86f, 0.3f), Vec3(0.09f, -1.76f, 0.48f));
    b.finish();
}

// Far away: a simple pod, boom and fin, with the lights blown up so they still read as points
static void buildHelicopterFar(MeshData* m) {
    MeshBuilder b(m);
    b.color(232, 234, 236, MAT_PAINT);
    Vec3 C[4] = {Vec3(0, -1.5f, -2.5f), Vec3(0, -1.35f, -1.2f), Vec3(0, -1.3f, 0.8f), Vec3(0, -1.0f, 2.4f)};
    float rx[4] = {0.35f, 0.82f, 0.8f, 0.25f}, ry[4] = {0.35f, 0.82f, 0.78f, 0.22f};
    b.tube(2, C, rx, ry, 4, 6, true, true, 0.1f);
    b.box(Vec3(-0.15f, -1.05f, 2.3f), Vec3(0.15f, -0.75f, 7.0f), true, true);
    b.color(28, 36, 70);
    b.box(Vec3(-0.05f, -1.3f, 6.5f), Vec3(0.05f, 0.2f, 7.3f), true, true);
    b.box(Vec3(-0.86f, -1.78f, -1.4f), Vec3(0.86f, -1.55f, 1.1f), true, true);
    b.color(30, 40, 50, MAT_GLASS);
    b.box(Vec3(-0.6f, -1.45f, -2.4f), Vec3(0.6f, -0.95f, -1.4f), true, false);
    b.color(255, 40, 30, MAT_HEADLIGHT);
    b.box(Vec3(-1.2f, -1.0f, 5.5f), Vec3(-0.8f, -0.6f, 6.0f));
    b.color(40, 255, 80, MAT_HEADLIGHT);
    b.box(Vec3(0.8f, -1.0f, 5.5f), Vec3(1.2f, -0.6f, 6.0f));
    b.color(255, 255, 255, MAT_TAILLIGHT);
    b.box(Vec3(-0.25f, 0.1f, 6.9f), Vec3(0.25f, 0.5f, 7.4f));
    b.color(255, 30, 20, MAT_TAILLIGHT);
    b.box(Vec3(-0.3f, -2.1f, 0.1f), Vec3(0.3f, -1.75f, 0.6f));
    b.finish();
}

static void buildRotor(MeshData* m) {
    MeshBuilder b(m);
    b.color(34, 36, 40);
    for (int k = 0; k < 4; ++k) {
        float a = k * PI * 0.5f;
        Vec3 dir(cosf(a), 0, sinf(a)), side(-sinf(a), 0, cosf(a));
        Vec3 r0 = dir * 0.25f, r1 = dir * 5.3f;
        float w = 0.13f;
        b.quad(r0 + side * w, r1 + side * w, r1 - side * w, r0 - side * w);            // top
        b.quad(r0 - side * w + Vec3(0, -0.04f, 0), r1 - side * w + Vec3(0, -0.04f, 0),
               r1 + side * w + Vec3(0, -0.04f, 0), r0 + side * w + Vec3(0, -0.04f, 0)); // bottom
    }
    b.cylinder(Vec3(0, -0.05f, 0), 0.28f, 0.1f, 10);
    b.finish();
}

static void buildDisc(MeshData* m, int rings, bool glow) {
    MeshBuilder b(m);
    b.color(255, 255, 255, glow ? MAT_GLOW : MAT_PAINT);   // color and transparency from the tint
    const int N = 24;
    for (int r = 0; r < rings; ++r) {
        float r0 = rings == 1 ? 0.0f : (float)r / rings, r1 = (float)(r + 1) / rings;
        for (int i = 0; i < N; ++i) {
            float a0 = TWO_PI * i / N, a1 = TWO_PI * (i + 1) / N;
            Vec3 p00(cosf(a0) * r0, 0, sinf(a0) * r0), p01(cosf(a1) * r0, 0, sinf(a1) * r0);
            Vec3 p10(cosf(a0) * r1, 0, sinf(a0) * r1), p11(cosf(a1) * r1, 0, sinf(a1) * r1);
            // both faces (seen from above and below)
            if (r0 == 0.0f) { b.tri(p00, p11, p10); b.tri(p00, p10, p11); }
            else { b.quad(p00, p01, p11, p10); b.quad(p10, p11, p01, p00); }
        }
    }
    b.finish();
}

static void buildTailRotor(MeshData* m) {
    MeshBuilder b(m);
    b.color(34, 36, 40);
    b.box(Vec3(-0.03f, -0.65f, -0.06f), Vec3(0.03f, 0.65f, 0.06f), true, true);
    b.box(Vec3(-0.03f, -0.06f, -0.65f), Vec3(0.03f, 0.06f, 0.65f), true, true);
    b.finish();
}

static void buildSpotCone(MeshData* m) {
    MeshBuilder b(m);
    b.color(255, 255, 255, MAT_GLOW);   // light: unlit, tinted, see-through
    const int N = 16;
    for (int i = 0; i < N; ++i) {
        float a0 = TWO_PI * i / N, a1 = TWO_PI * (i + 1) / N;
        Vec3 apex(0, 0, 0), p0(cosf(a0), -1, sinf(a0)), p1(cosf(a1), -1, sinf(a1));
        b.tri(apex, p0, p1);
        b.tri(apex, p1, p0);
    }
    b.finish();
}

// ---------------------------------------------------------------- the subway
// A stainless steel car with a lit window band, door recesses (the leaves are drawn separately so
// they can slide), a cab window and the orange route bullet at each end, trucks underneath.
static void buildSubwayCar(MeshData* m) {
    MeshBuilder b(m);
    const float HL = 7.75f, HW = 1.5f, FL = 1.1f, ROOF = 3.6f;
    const float doors[2] = {-3.8f, 3.8f};
    // Undercarriage and trucks
    b.color(36, 36, 38);
    b.box(Vec3(-1.2f, 0.35f, -HL + 0.6f), Vec3(1.2f, FL, HL - 0.6f), false, true);
    for (int k = -1; k <= 1; k += 2) {
        b.color(28, 28, 30);
        b.box(Vec3(-1.25f, 0.0f, k * 5.3f - 1.3f), Vec3(1.25f, 0.7f, k * 5.3f + 1.3f), true, true);
    }
    // Body sides: stainless panels around the windows and door recesses
    for (int s = -1; s <= 1; s += 2) {
        float x = s * HW;
        b.color(176, 180, 186, MAT_CHROME);
        float zs[5] = {-HL, doors[0] - 0.7f, doors[0] + 0.7f, doors[1] - 0.7f, doors[1] + 0.7f};
        // solid panels between the doors: below the windows, above them
        float segs[3][2] = {{-HL, doors[0] - 0.7f}, {doors[0] + 0.7f, doors[1] - 0.7f}, {doors[1] + 0.7f, HL}};
        (void)zs;
        for (int g = 0; g < 3; ++g) {
            float za = segs[g][0], zb = segs[g][1];
            b.color(176, 180, 186, MAT_CHROME);
            if (s > 0) {
                b.quad(Vec3(x, FL, zb), Vec3(x, FL, za), Vec3(x, 2.0f, za), Vec3(x, 2.0f, zb));
                b.quad(Vec3(x, 2.9f, zb), Vec3(x, 2.9f, za), Vec3(x, ROOF - 0.25f, za), Vec3(x, ROOF - 0.25f, zb));
            } else {
                b.quad(Vec3(x, FL, za), Vec3(x, FL, zb), Vec3(x, 2.0f, zb), Vec3(x, 2.0f, za));
                b.quad(Vec3(x, 2.9f, za), Vec3(x, 2.9f, zb), Vec3(x, ROOF - 0.25f, zb), Vec3(x, ROOF - 0.25f, za));
            }
            // the lit window band (the inside of the car)
            b.color(214, 218, 200, MAT_GLOW);
            float wx = x + s * 0.005f;
            for (float z = za + 0.25f; z < zb - 0.9f; z += 1.6f) {
                float z2 = minf(z + 1.35f, zb - 0.25f);
                if (s > 0) b.quad(Vec3(wx, 2.05f, z2), Vec3(wx, 2.05f, z), Vec3(wx, 2.85f, z), Vec3(wx, 2.85f, z2));
                else b.quad(Vec3(wx, 2.05f, z), Vec3(wx, 2.05f, z2), Vec3(wx, 2.85f, z2), Vec3(wx, 2.85f, z));
            }
        }
        // Door recesses: dark lit interior seen when the leaves slide open
        for (int d = 0; d < 2; ++d) {
            float za = doors[d] - 0.7f, zb = doors[d] + 0.7f;
            b.color(205, 208, 190, MAT_GLOW);
            float rx = x - s * 0.08f;
            if (s > 0) b.quad(Vec3(rx, FL, zb), Vec3(rx, FL, za), Vec3(rx, 3.1f, za), Vec3(rx, 3.1f, zb));
            else b.quad(Vec3(rx, FL, za), Vec3(rx, FL, zb), Vec3(rx, 3.1f, zb), Vec3(rx, 3.1f, za));
            b.color(176, 180, 186, MAT_CHROME);
            if (s > 0) b.quad(Vec3(x, 3.1f, zb), Vec3(x, 3.1f, za), Vec3(x, ROOF - 0.25f, za), Vec3(x, ROOF - 0.25f, zb));
            else b.quad(Vec3(x, 3.1f, za), Vec3(x, 3.1f, zb), Vec3(x, ROOF - 0.25f, zb), Vec3(x, ROOF - 0.25f, za));
        }
    }
    // Roof
    b.color(150, 152, 156, MAT_CHROME);
    b.roundedBox(Vec3(-HW, ROOF - 0.5f, -HL), Vec3(HW, ROOF, HL), 0.5f, 10);
    // Ends: stainless with a dark cab window, the route bullet and marker lights
    for (int e = -1; e <= 1; e += 2) {
        float z = e * HL;
        b.color(170, 174, 180, MAT_CHROME);
        if (e > 0) b.quad(Vec3(-HW, FL, z), Vec3(HW, FL, z), Vec3(HW, ROOF - 0.25f, z), Vec3(-HW, ROOF - 0.25f, z));
        else b.quad(Vec3(HW, FL, z), Vec3(-HW, FL, z), Vec3(-HW, ROOF - 0.25f, z), Vec3(HW, ROOF - 0.25f, z));
        b.color(24, 28, 32, MAT_GLASS);
        float gz = z + e * 0.01f;
        if (e > 0) b.quad(Vec3(-1.25f, 2.0f, gz), Vec3(-0.3f, 2.0f, gz), Vec3(-0.3f, 3.0f, gz), Vec3(-1.25f, 3.0f, gz));
        else b.quad(Vec3(1.25f, 2.0f, gz), Vec3(0.3f, 2.0f, gz), Vec3(0.3f, 3.0f, gz), Vec3(1.25f, 3.0f, gz));
        // route bullet: an orange disc with a white H
        b.color(240, 120, 20, MAT_GLOW);
        Vec3 c(0.75f, 2.5f, z + e * 0.02f);
        if (e < 0) c.x = -0.75f;
        const int N = 12;
        for (int i = 0; i < N; ++i) {
            float a0 = TWO_PI * i / N, a1 = TWO_PI * (i + 1) / N;
            Vec3 p0 = c + Vec3(cosf(a0) * 0.28f, sinf(a0) * 0.28f, 0), p1 = c + Vec3(cosf(a1) * 0.28f, sinf(a1) * 0.28f, 0);
            if (e > 0) b.tri(c, p0, p1); else b.tri(c, p1, p0);
        }
        b.color(255, 255, 255, MAT_GLOW);
        float th = 0.42f, tw = signTextWidth("H", th);
        if (e > 0) signText(b, Vec3(c.x - tw * 0.5f, c.y - th * 0.52f, c.z + 0.005f), Vec3(1, 0, 0), th, "H");
        else signText(b, Vec3(c.x + tw * 0.5f, c.y - th * 0.52f, c.z - 0.005f), Vec3(-1, 0, 0), th, "H");
        b.color(255, 250, 230, MAT_HEADLIGHT);
        for (int s = -1; s <= 1; s += 2) b.box(Vec3(s * 1.2f - 0.08f, 1.4f, z - 0.02f), Vec3(s * 1.2f + 0.08f, 1.55f, z + 0.02f));
    }
    b.finish();
}

static void buildSubwayDoor(MeshData* m) {
    MeshBuilder b(m);
    b.color(170, 174, 180, MAT_CHROME);
    b.box(Vec3(-0.04f, 0.0f, -0.33f), Vec3(0.04f, 1.95f, 0.33f), true, true);
    b.color(205, 208, 190, MAT_GLOW);
    b.box(Vec3(-0.045f, 1.0f, -0.24f), Vec3(0.045f, 1.75f, 0.24f));
    b.finish();
}

// A busker's acoustic guitar: two-lobed body with a sound hole, neck and headstock toward -X.
static void buildGuitar(MeshData* m) {
    MeshBuilder b(m);
    b.color(150, 92, 44);
    int s0 = b.mark();
    b.sphere(Vec3(0.06f, 0, 0), 0.19f, 10, 6, 1.0f);
    b.sphere(Vec3(-0.16f, 0.0f, 0), 0.15f, 10, 6, 1.0f);
    b.smoothFrom(s0, 70.0f);
    // flatten: the body is a thin slab (scale the lobes via a box face plate in front)
    b.color(198, 150, 92);
    b.box(Vec3(-0.30f, -0.17f, -0.055f), Vec3(0.24f, 0.17f, -0.045f));
    b.color(20, 14, 10);
    b.cylinder(Vec3(-0.05f, 0, -0.06f), 0.05f, 0.012f, 10);
    b.color(70, 44, 26);
    b.box(Vec3(-0.85f, -0.025f, -0.03f), Vec3(-0.28f, 0.025f, 0.01f));       // neck
    b.box(Vec3(-1.0f, -0.04f, -0.025f), Vec3(-0.85f, 0.04f, 0.01f));         // headstock
    b.finish();
}

static void buildGuitarCase(MeshData* m) {
    MeshBuilder b(m);
    b.color(24, 22, 22);
    b.box(Vec3(-0.22f, 0.0f, -0.55f), Vec3(0.22f, 0.12f, 0.55f), false, false);   // shell
    b.color(120, 30, 40);
    b.box(Vec3(-0.19f, 0.02f, -0.5f), Vec3(0.19f, 0.06f, 0.5f));                  // velvet lining
    b.color(60, 140, 70);
    for (int k = 0; k < 4; ++k) b.box(Vec3(-0.12f + k * 0.06f, 0.06f, -0.2f + k * 0.09f), Vec3(-0.06f + k * 0.06f, 0.065f, -0.12f + k * 0.09f));   // a few bills
    b.finish();
}

static void buildTubeLight(MeshData* m) {
    MeshBuilder b(m);
    b.color(255, 255, 246, MAT_GLOW);
    b.box(Vec3(-0.12f, -0.06f, 0.0f), Vec3(0.12f, 0.0f, 2.4f), false, true);
    b.finish();
}

void buildSupportUnits(MeshLibrary& lib) {
    buildGuitar(&lib.edit(MESH_GUITAR));
    buildGuitarCase(&lib.edit(MESH_GUITAR_CASE));
    buildTubeLight(&lib.edit(MESH_TUBE_LIGHT));
    buildSubwayCar(&lib.edit(MESH_SUBWAY_CAR));
    buildSubwayDoor(&lib.edit(MESH_SUBWAY_DOOR));
    buildDogBody(&lib.edit(MESH_DOG_BODY));
    buildDogHead(&lib.edit(MESH_DOG_HEAD));
    buildDogLeg(&lib.edit(MESH_DOG_LEG));
    buildDogTail(&lib.edit(MESH_DOG_TAIL));
    buildHelicopter(&lib.edit(MESH_HELI));
    buildHelicopterFar(&lib.edit(MESH_HELI_FAR));
    buildRotor(&lib.edit(MESH_HELI_ROTOR));
    buildDisc(&lib.edit(MESH_HELI_DISC), 1, false);
    buildTailRotor(&lib.edit(MESH_HELI_TAIL_ROTOR));
    buildDisc(&lib.edit(MESH_SPOT_POOL), 1, true);
    buildSpotCone(&lib.edit(MESH_SPOT_CONE));
}
