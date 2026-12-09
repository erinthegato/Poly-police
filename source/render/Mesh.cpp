#include "Mesh.h"
#include "FontData.h"
#include "../game/Vehicle.h"
#include "Models.h"
#include <stdlib.h>
#include <string.h>

// ======================================================================== MeshBuilder
MeshBuilder::MeshBuilder(MeshData* target) : m(target), cr(255), cg(255), cb(255), ca(MAT_PLAIN) {}

void MeshBuilder::colorf(float r, float g, float b, uint8_t mat) {
    color((uint8_t)clampf(r * 255.0f, 0, 255), (uint8_t)clampf(g * 255.0f, 0, 255), (uint8_t)clampf(b * 255.0f, 0, 255), mat);
}

bool MeshBuilder::full() const { return m->vertexCount + 64 > m->vertexCap || m->indexCount + 96 > m->indexCap; }

int MeshBuilder::addVertex(const Vec3& p, const Vec3& n, float u, float v) {
    Vertex& vx = m->vertices[m->vertexCount];
    vx.x = p.x; vx.y = p.y; vx.z = p.z;
    vx.nx = n.x; vx.ny = n.y; vx.nz = n.z;
    vx.u = u; vx.v = v;
    vx.r = cr; vx.g = cg; vx.b = cb; vx.a = ca;
    return m->vertexCount++;
}

void MeshBuilder::quad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, float u0, float v0, float u1, float v1) {
    if (full()) return;
    // Normal from the diagonals: robust for slightly twisted (non-planar) quads.
    Vec3 n = (c - a).cross(d - b);
    if (n.len() < 1e-9f) n = (b - a).cross(c - a);
    if (n.len() < 1e-9f) n = (c - a).cross(d - a);
    n = n.normalized();
    int i0 = addVertex(a, n, u0, v0);
    int i1 = addVertex(b, n, u1, v0);
    int i2 = addVertex(c, n, u1, v1);
    int i3 = addVertex(d, n, u0, v1);
    uint16_t* I = m->indices + m->indexCount;
    I[0] = (uint16_t)i0; I[1] = (uint16_t)i1; I[2] = (uint16_t)i2;
    I[3] = (uint16_t)i0; I[4] = (uint16_t)i2; I[5] = (uint16_t)i3;
    m->indexCount += 6;
}

void MeshBuilder::tri(const Vec3& a, const Vec3& b, const Vec3& c) {
    if (full()) return;
    Vec3 n = (b - a).cross(c - a).normalized();
    int i0 = addVertex(a, n, 0, 0), i1 = addVertex(b, n, 1, 0), i2 = addVertex(c, n, 0, 1);
    uint16_t* I = m->indices + m->indexCount;
    I[0] = (uint16_t)i0; I[1] = (uint16_t)i1; I[2] = (uint16_t)i2;
    m->indexCount += 3;
}

void MeshBuilder::box(const Vec3& mn, const Vec3& mx, bool top, bool bottom, bool uvm) {
    Vec3 a(mn.x, mn.y, mn.z), b(mx.x, mn.y, mn.z), c(mx.x, mn.y, mx.z), d(mn.x, mn.y, mx.z);
    Vec3 e(mn.x, mx.y, mn.z), f(mx.x, mx.y, mn.z), g(mx.x, mx.y, mx.z), h(mn.x, mx.y, mx.z);
    float w = mx.x - mn.x, dpt = mx.z - mn.z;
    float y0 = uvm ? mn.y : 0.0f, y1 = uvm ? mx.y : 1.0f;
    // Side faces, counter-clockwise when seen from outside. UVs in meters if requested.
    quad(d, c, g, h, 0, y0, uvm ? w : 1, y1);    // +Z (south)
    quad(b, a, e, f, 0, y0, uvm ? w : 1, y1);    // -Z (north)
    quad(c, b, f, g, 0, y0, uvm ? dpt : 1, y1);  // +X (east)
    quad(a, d, h, e, 0, y0, uvm ? dpt : 1, y1);  // -X (west)
    if (top) quad(h, g, f, e);
    if (bottom) quad(a, b, c, d);
}

void MeshBuilder::cylinder(const Vec3& base, float r, float h, int sides, bool caps) {
    for (int i = 0; i < sides; ++i) {
        float a0 = TWO_PI * i / sides, a1 = TWO_PI * (i + 1) / sides;
        Vec3 p0(base.x + cosf(a0) * r, base.y, base.z + sinf(a0) * r);
        Vec3 p1(base.x + cosf(a1) * r, base.y, base.z + sinf(a1) * r);
        Vec3 p2 = p1 + Vec3(0, h, 0), p3 = p0 + Vec3(0, h, 0);
        quad(p1, p0, p3, p2);
        if (caps) {
            tri(Vec3(base.x, base.y + h, base.z), p2, p3);
            tri(base, p0, p1);
        }
    }
}

void MeshBuilder::cylinderX(const Vec3& c, float r, float w, int sides) {
    float x0 = c.x - w * 0.5f, x1 = c.x + w * 0.5f;
    for (int i = 0; i < sides; ++i) {
        float a0 = TWO_PI * i / sides, a1 = TWO_PI * (i + 1) / sides;
        Vec3 p0(x0, c.y + cosf(a0) * r, c.z + sinf(a0) * r), p1(x0, c.y + cosf(a1) * r, c.z + sinf(a1) * r);
        Vec3 q0(x1, p0.y, p0.z), q1(x1, p1.y, p1.z);
        quad(p0, p1, q1, q0);
        tri(Vec3(x1, c.y, c.z), q0, q1);
        tri(Vec3(x0, c.y, c.z), p1, p0);
    }
}

void MeshBuilder::cone(const Vec3& base, float r, float h, int sides) {
    Vec3 tip = base + Vec3(0, h, 0);
    for (int i = 0; i < sides; ++i) {
        float a0 = TWO_PI * i / sides, a1 = TWO_PI * (i + 1) / sides;
        Vec3 p0(base.x + cosf(a0) * r, base.y, base.z + sinf(a0) * r);
        Vec3 p1(base.x + cosf(a1) * r, base.y, base.z + sinf(a1) * r);
        tri(p1, p0, tip);
        tri(base, p0, p1);
    }
}

void MeshBuilder::sphere(const Vec3& c, float r, int slices, int stacks, float squashY) {
    for (int j = 0; j < stacks; ++j) {
        float t0 = PI * j / stacks - PI * 0.5f, t1 = PI * (j + 1) / stacks - PI * 0.5f;
        for (int i = 0; i < slices; ++i) {
            float a0 = TWO_PI * i / slices, a1 = TWO_PI * (i + 1) / slices;
            Vec3 p00(c.x + cosf(t0) * cosf(a0) * r, c.y + sinf(t0) * r * squashY, c.z + cosf(t0) * sinf(a0) * r);
            Vec3 p01(c.x + cosf(t0) * cosf(a1) * r, c.y + sinf(t0) * r * squashY, c.z + cosf(t0) * sinf(a1) * r);
            Vec3 p10(c.x + cosf(t1) * cosf(a0) * r, c.y + sinf(t1) * r * squashY, c.z + cosf(t1) * sinf(a0) * r);
            Vec3 p11(c.x + cosf(t1) * cosf(a1) * r, c.y + sinf(t1) * r * squashY, c.z + cosf(t1) * sinf(a1) * r);
            if (j == 0) tri(p00, p10, p11);
            else if (j == stacks - 1) tri(p00, p10, p01);
            else quad(p10, p11, p01, p00);
        }
    }
}

void MeshBuilder::beam(const Vec3& a, const Vec3& b, float t) {
    Vec3 d = (b - a).normalized();
    Vec3 helper = absf(d.y) > 0.9f ? Vec3(1, 0, 0) : Vec3(0, 1, 0);
    Vec3 u = d.cross(helper).normalized() * (t * 0.5f);
    Vec3 v = d.cross(u).normalized() * (t * 0.5f);
    Vec3 A[4] = {a + u + v, a - u + v, a - u - v, a + u - v};
    Vec3 B[4] = {b + u + v, b - u + v, b - u - v, b + u - v};
    for (int i = 0; i < 4; ++i) {
        int j = (i + 1) % 4;
        // Pick the winding whose normal points away from the beam's axis.
        Vec3 n = (B[i] - A[i]).cross(A[j] - A[i]);
        Vec3 mid = (A[i] + A[j]) * 0.5f - a;
        if (n.dot(mid) >= 0) quad(A[i], B[i], B[j], A[j]);
        else quad(A[j], B[j], B[i], A[i]);
    }
    quad(A[3], A[2], A[1], A[0]);
    quad(B[0], B[1], B[2], B[3]);
}

// Point on a ring around 'axis' at angle a, with a superellipse ('square') cross-section.
static Vec3 ringPoint(int axis, const Vec3& c, float r1, float r2, float a, float square) {
    float ca = cosf(a), sa = sinf(a);
    float e = 1.0f - square;
    float cx = signf(ca) * powf(absf(ca), e), sx = signf(sa) * powf(absf(sa), e);
    if (axis == 0) return Vec3(c.x, c.y + sx * r2, c.z + cx * r1);
    if (axis == 1) return Vec3(c.x + cx * r1, c.y, c.z + sx * r2);
    return Vec3(c.x + cx * r1, c.y + sx * r2, c.z);
}

void MeshBuilder::tube(int axis, const Vec3* C, const float* r1, const float* r2, int count, int sides,
                       bool capStart, bool capEnd, float square) {
    for (int i = 0; i + 1 < count; ++i) {
        for (int k = 0; k < sides; ++k) {
            float a0 = TWO_PI * k / sides, a1 = TWO_PI * (k + 1) / sides;
            Vec3 p00 = ringPoint(axis, C[i], r1[i], r2[i], a0, square), p01 = ringPoint(axis, C[i], r1[i], r2[i], a1, square);
            Vec3 p10 = ringPoint(axis, C[i + 1], r1[i + 1], r2[i + 1], a0, square), p11 = ringPoint(axis, C[i + 1], r1[i + 1], r2[i + 1], a1, square);
            Vec3 n = (p01 - p00).cross(p10 - p00);
            Vec3 out = (p00 + p01 + p10 + p11) * 0.25f - (C[i] + C[i + 1]) * 0.5f;
            if (n.dot(out) >= 0) quad(p00, p01, p11, p10);
            else quad(p10, p11, p01, p00);
        }
    }
    for (int end = 0; end < 2; ++end) {
        if ((end == 0 && !capStart) || (end == 1 && !capEnd)) continue;
        int i = end == 0 ? 0 : count - 1;
        int j = end == 0 ? 1 : count - 2;
        Vec3 away = C[i] - C[j];
        for (int k = 0; k < sides; ++k) {
            float a0 = TWO_PI * k / sides, a1 = TWO_PI * (k + 1) / sides;
            Vec3 p0 = ringPoint(axis, C[i], r1[i], r2[i], a0, square), p1 = ringPoint(axis, C[i], r1[i], r2[i], a1, square);
            Vec3 n = (p0 - C[i]).cross(p1 - C[i]);
            if (n.dot(away) >= 0) tri(C[i], p0, p1);
            else tri(C[i], p1, p0);
        }
    }
}

void MeshBuilder::roundedBox(const Vec3& mn, const Vec3& mx, float square, int sides) {
    Vec3 size = mx - mn, c = (mn + mx) * 0.5f;
    int axis = size.x >= size.y && size.x >= size.z ? 0 : (size.y >= size.z ? 1 : 2);
    float len = axis == 0 ? size.x : (axis == 1 ? size.y : size.z);
    float a = axis == 0 ? size.z : size.x, b = axis == 2 ? size.y : (axis == 0 ? size.y : size.z);
    float bevel = minf(minf(a, b) * 0.25f, len * 0.2f);
    Vec3 dir = axis == 0 ? Vec3(1, 0, 0) : (axis == 1 ? Vec3(0, 1, 0) : Vec3(0, 0, 1));
    Vec3 C[4] = {c - dir * (len * 0.5f), c - dir * (len * 0.5f - bevel), c + dir * (len * 0.5f - bevel), c + dir * (len * 0.5f)};
    float shrink = 1.0f - bevel * 2.0f / maxf(minf(a, b), 1e-4f) * 0.6f;
    float R1[4] = {a * 0.5f * shrink, a * 0.5f, a * 0.5f, a * 0.5f * shrink};
    float R2[4] = {b * 0.5f * shrink, b * 0.5f, b * 0.5f, b * 0.5f * shrink};
    int start = mark();
    tube(axis, C, R1, R2, 4, sides, true, true, square);
    smoothFrom(start, 50.0f);
}

void MeshBuilder::latheX(const float* R, const float* X, int count, int sides) {
    float rc = 0, xc = 0;
    for (int j = 0; j < count; ++j) { rc += R[j]; xc += X[j]; }
    rc /= count; xc /= count;
    for (int j = 0; j + 1 < count; ++j) {
        for (int k = 0; k < sides; ++k) {
            float a0 = TWO_PI * k / sides, a1 = TWO_PI * (k + 1) / sides;
            Vec3 p00(X[j], cosf(a0) * R[j], sinf(a0) * R[j]), p01(X[j], cosf(a1) * R[j], sinf(a1) * R[j]);
            Vec3 p10(X[j + 1], cosf(a0) * R[j + 1], sinf(a0) * R[j + 1]), p11(X[j + 1], cosf(a1) * R[j + 1], sinf(a1) * R[j + 1]);
            float am = (a0 + a1) * 0.5f;
            float dr = (R[j] + R[j + 1]) * 0.5f - rc, dx = (X[j] + X[j + 1]) * 0.5f - xc;
            Vec3 out(dx, cosf(am) * dr, sinf(am) * dr);
            Vec3 n = (p01 - p00).cross(p10 - p00);
            if (n.len() < 1e-9f) n = (p11 - p01).cross(p10 - p01);
            if (n.dot(out) >= 0) quad(p00, p01, p11, p10);
            else quad(p10, p11, p01, p00);
        }
    }
}

void MeshBuilder::flipFrom(int start) {
    for (int i = start; i < m->vertexCount; ++i) {
        Vertex& v = m->vertices[i];
        v.nx = -v.nx; v.ny = -v.ny; v.nz = -v.nz;
    }
    for (int k = m->indexCount - 3; k >= 0; k -= 3) {
        uint16_t* t = m->indices + k;
        if (t[0] < start || t[1] < start || t[2] < start) break;
        uint16_t tmp = t[1]; t[1] = t[2]; t[2] = tmp;
    }
}

void MeshBuilder::smoothFrom(int start, float maxAngleDeg) {
    int end = m->vertexCount;
    int n = end - start;
    if (n <= 0) return;
    Vec3* orig = (Vec3*)malloc(sizeof(Vec3) * n);
    for (int i = 0; i < n; ++i) { const Vertex& v = m->vertices[start + i]; orig[i] = Vec3(v.nx, v.ny, v.nz); }
    // Group corners at the same spot with a hash table (big meshes like heads have thousands of corners).
    int size = 1;
    while (size < n * 2) size <<= 1;
    int* head = (int*)malloc(sizeof(int) * size);
    int* next = (int*)malloc(sizeof(int) * n);
    int* tail = (int*)malloc(sizeof(int) * size);
    for (int i = 0; i < size; ++i) head[i] = tail[i] = -1;
    for (int i = 0; i < n; ++i) {
        const Vertex& v = m->vertices[start + i];
        int32_t qx = (int32_t)floorf(v.x * 10000.0f + 0.5f), qy = (int32_t)floorf(v.y * 10000.0f + 0.5f), qz = (int32_t)floorf(v.z * 10000.0f + 0.5f);
        uint32_t h = ((uint32_t)qx * 73856093u) ^ ((uint32_t)qy * 19349663u) ^ ((uint32_t)qz * 83492791u);
        int slot = (int)(h & (uint32_t)(size - 1));
        next[i] = -1;
        if (tail[slot] < 0) head[slot] = i; else next[tail[slot]] = i;   // keep vertex order inside a bucket
        tail[slot] = i;
    }
    float cosLimit = cosf(maxAngleDeg * PI / 180.0f);
    Vec3* result = (Vec3*)malloc(sizeof(Vec3) * n);
    for (int i = 0; i < n; ++i) {
        const Vertex& vi = m->vertices[start + i];
        int32_t qx = (int32_t)floorf(vi.x * 10000.0f + 0.5f), qy = (int32_t)floorf(vi.y * 10000.0f + 0.5f), qz = (int32_t)floorf(vi.z * 10000.0f + 0.5f);
        uint32_t h = ((uint32_t)qx * 73856093u) ^ ((uint32_t)qy * 19349663u) ^ ((uint32_t)qz * 83492791u);
        // Sum in vertex order (including itself) so every corner of a group gets a bit-identical
        // normal, which lets the weld pass merge them.
        Vec3 sum(0, 0, 0);
        for (int j = head[h & (uint32_t)(size - 1)]; j >= 0; j = next[j]) {
            const Vertex& vj = m->vertices[start + j];
            if (j != i) {
                if (vj.a != vi.a) continue;
                float dx = vj.x - vi.x, dy = vj.y - vi.y, dz = vj.z - vi.z;
                if (dx * dx + dy * dy + dz * dz > 1e-8f) continue;
                if (orig[j].dot(orig[i]) < cosLimit) continue;
            }
            sum = sum + orig[j];
        }
        result[i] = sum.normalized();
    }
    for (int i = 0; i < n; ++i) {
        Vertex& v = m->vertices[start + i];
        v.nx = result[i].x; v.ny = result[i].y; v.nz = result[i].z;
        // Smooth parts are never textured: clear UVs so shared corners can be welded together.
        v.u = 0.0f; v.v = 0.0f;
    }
    free(result); free(head); free(next); free(tail); free(orig);
}

void MeshBuilder::finish() {
    if (m->vertexCount == 0) { m->center = Vec3(); m->radius = 0; return; }
    Vec3 mn(1e9f, 1e9f, 1e9f), mx(-1e9f, -1e9f, -1e9f);
    for (int i = 0; i < m->vertexCount; ++i) {
        const Vertex& v = m->vertices[i];
        mn.x = minf(mn.x, v.x); mn.y = minf(mn.y, v.y); mn.z = minf(mn.z, v.z);
        mx.x = maxf(mx.x, v.x); mx.y = maxf(mx.y, v.y); mx.z = maxf(mx.z, v.z);
    }
    m->center = (mn + mx) * 0.5f;
    m->radius = (mx - mn).len() * 0.5f;
}

// ======================================================================== cars (see Models.cpp)
static const CarShape SHAPES[MODEL_COUNT] = {
    // radius width  x     front   rear
    {0.35f, 0.24f, 0.86f, -1.50f, 1.45f},  // police
    {0.33f, 0.22f, 0.80f, -1.40f, 1.35f},  // sedan
    {0.34f, 0.23f, 0.84f, -1.48f, 1.42f},  // taxi
    {0.40f, 0.26f, 0.88f, -1.50f, 1.45f},  // suv
    {0.40f, 0.26f, 0.94f, -1.95f, 1.65f},  // van
    {0.31f, 0.21f, 0.76f, -1.30f, 1.25f},  // hatchback
    {0.40f, 0.27f, 0.88f, -1.85f, 1.65f},  // pickup
    {0.35f, 0.27f, 0.82f, -1.42f, 1.33f},  // muscle coupe
    {0.40f, 0.26f, 0.88f, -1.52f, 1.48f},  // police utility
    {0.48f, 0.34f, 0.98f, -2.95f, 1.65f},  // box truck (dual rear wheels drawn as one wide wheel)
    {0.50f, 0.36f, 1.02f, -4.00f, 2.60f},  // city bus
    {0.46f, 0.32f, 0.98f, -2.95f, 1.30f},  // ambulance
    {0.52f, 0.38f, 1.04f, -3.90f, 2.70f},  // fire engine
    {0.48f, 0.34f, 0.98f, -2.95f, 1.75f},  // tow truck
};
const CarShape& carShape(int model) {
    if (model < 0 || model >= MODEL_COUNT) model = MODEL_SEDAN;
    return SHAPES[model];
}

// ======================================================================== effects
// Rain: thin streaks, each two crossed double-sided quads so they read from any angle.
static void buildRain(MeshData* m) {
    MeshBuilder b(m);
    Rng rng(4242);
    b.color(175, 185, 200);
    for (int i = 0; i < 420 && !b.full(); ++i) {
        Vec3 p(rng.range(-12.0f, 12.0f), rng.range(0.0f, 12.0f), rng.range(-12.0f, 12.0f));
        float len = rng.range(0.5f, 0.9f), w = 0.011f;
        Vec3 top = p + Vec3(0.05f, len, 0.03f);   // a little wind
        for (int k = 0; k < 2; ++k) {
            Vec3 s = k == 0 ? Vec3(w, 0, 0) : Vec3(0, 0, w);
            b.quad(p - s, p + s, top + s, top - s);
            b.quad(p + s, p - s, top - s, top + s);
        }
    }
    b.finish();
}

// Raindrops on the windshield, sorted into 8 sectors by their angle around the driver's
// wiper pivot, so each sector can be wiped clean when the blade passes over it.
static void buildDrops(MeshLibrary& lib) {
    using namespace cabin;
    MeshBuilder* mb[8];
    for (int k = 0; k < 8; ++k) mb[k] = new MeshBuilder(&lib.edit(MESH_DROPS0 + k));
    Vec3 across, up;
    wiperBasis(&across, &up);
    Vec3 n = windshieldNormal();
    Rng rng(9191);
    for (int i = 0; i < 700; ++i) {
        float u = rng.range(-0.95f, 0.95f), v = rng.range(0.03f, 0.97f);
        Vec3 c = windshieldPoint(u, v) + n * 0.012f;
        Vec3 rel = c - WIPER_PIVOT;
        float ang = atan2f(rel.dot(up), rel.dot(across));
        int k = (int)((ang - WIPER_MIN) / (WIPER_MAX - WIPER_MIN) * 8.0f);
        if (k < 0) k = 0;
        if (k > 7) k = 7;
        MeshBuilder& b = *mb[k];
        float r = rng.range(0.008f, 0.022f);
        float stretch = rng.range(1.0f, 1.8f);     // some drops run down the glass
        uint8_t g = (uint8_t)rng.range(200.0f, 245.0f);
        b.color(g, g, (uint8_t)minf(255.0f, g + 15.0f), MAT_GLASS);
        const int N = 6;
        for (int s = 0; s < N; ++s) {
            float a0 = TWO_PI * s / N, a1 = TWO_PI * (s + 1) / N;
            Vec3 p0 = c + across * (cosf(a0) * r) + up * (sinf(a0) * r * (sinf(a0) < 0 ? stretch : 1.0f));
            Vec3 p1 = c + across * (cosf(a1) * r) + up * (sinf(a1) * r * (sinf(a1) < 0 ? stretch : 1.0f));
            Vec3 cc = c + n * 0.002f;   // a little bulge
            Vec3 nn = (p0 - cc).cross(p1 - cc);
            if (nn.dot(n) > 0) b.tri(cc, p0, p1); else b.tri(cc, p1, p0);
        }
    }
    for (int k = 0; k < 8; ++k) { mb[k]->finish(); delete mb[k]; }
}

// Wiper: a black arm and a rubber blade, lying along +X from the pivot (+Y = toward the cabin).
static void buildWiper(MeshData* m) {
    MeshBuilder b(m);
    b.color(18, 18, 20);
    b.box(Vec3(0.0f, 0.0f, -0.012f), Vec3(0.58f, 0.018f, 0.012f));        // arm
    b.box(Vec3(-0.02f, 0.0f, -0.02f), Vec3(0.04f, 0.03f, 0.02f));         // pivot cap
    b.color(10, 10, 11);
    b.box(Vec3(0.08f, -0.004f, -0.008f), Vec3(0.62f, 0.006f, 0.008f));    // blade
    b.finish();
}

static void buildEffects(MeshLibrary& lib) {
    buildRain(&lib.edit(MESH_RAIN));
    buildDrops(lib);
    buildWiper(&lib.edit(MESH_WIPER));
    {   // Soft round shadow: a disc whose red channel fades to the edge.
        MeshData* m = &lib.edit(MESH_SHADOW_BLOB);
        MeshBuilder b(m);
        const int N = 16;
        for (int i = 0; i < N; ++i) {
            float a0 = TWO_PI * i / N, a1 = TWO_PI * (i + 1) / N;
            Vec3 c(0, 0, 0), p0(cosf(a0), 0, sinf(a0)), p1(cosf(a1), 0, sinf(a1));
            Vec3 q0 = p0 * 0.55f, q1 = p1 * 0.55f;
            b.color(255, 0, 0, MAT_SHADOW);
            b.tri(c, q1, q0);
            // Outer ring fades out: build it vertex by vertex.
            int base = m->vertexCount;
            if (b.full()) break;
            Vec3 up(0, 1, 0);
            Vertex* V = m->vertices;
            const Vec3 pts[4] = {q0, q1, p1, p0};
            const uint8_t rr[4] = {255, 255, 0, 0};
            for (int k = 0; k < 4; ++k) {
                Vertex& vx = V[base + k];
                vx.x = pts[k].x; vx.y = 0; vx.z = pts[k].z;
                vx.nx = 0; vx.ny = 1; vx.nz = 0; vx.u = vx.v = 0;
                vx.r = rr[k]; vx.g = 0; vx.b = 0; vx.a = MAT_SHADOW;
            }
            m->vertexCount += 4;
            uint16_t* I = m->indices + m->indexCount;
            I[0] = (uint16_t)base; I[1] = (uint16_t)(base + 2); I[2] = (uint16_t)(base + 3);
            I[3] = (uint16_t)base; I[4] = (uint16_t)(base + 1); I[5] = (uint16_t)(base + 2);
            m->indexCount += 6;
            (void)up;
        }
        b.finish();
    }
    {   // Sky dome: a gradient hemisphere (colors are set in the shader by height).
        MeshData* m = &lib.edit(MESH_SKY);
        MeshBuilder b(m);
        const int SL = 16, ST = 6;
        for (int j = 0; j < ST; ++j) {
            float t0 = (PI * 0.5f) * j / ST - 0.15f, t1 = (PI * 0.5f) * (j + 1) / ST - 0.15f;
            for (int i = 0; i < SL; ++i) {
                float a0 = TWO_PI * i / SL, a1 = TWO_PI * (i + 1) / SL;
                Vec3 p00(cosf(t0) * cosf(a0), sinf(t0), cosf(t0) * sinf(a0));
                Vec3 p01(cosf(t0) * cosf(a1), sinf(t0), cosf(t0) * sinf(a1));
                Vec3 p10(cosf(t1) * cosf(a0), sinf(t1), cosf(t1) * sinf(a0));
                Vec3 p11(cosf(t1) * cosf(a1), sinf(t1), cosf(t1) * sinf(a1));
                b.color(255, 255, 255, MAT_SKY);
                b.quad(p00, p01, p11, p10);  // faces inward (we are inside the dome)
            }
        }
        b.finish();
    }
    {   // Waypoint beam: an open tube
        MeshBuilder b(&lib.edit(MESH_BEAM));
        b.color(255, 255, 255, MAT_GLOW);
        b.cylinder(Vec3(0, 0, 0), 1.0f, 1.0f, 12, false);
        // inner faces so it is visible from inside too
        for (int i = 0; i < 12; ++i) {
            float a0 = TWO_PI * i / 12, a1 = TWO_PI * (i + 1) / 12;
            Vec3 p0(cosf(a0), 0, sinf(a0)), p1(cosf(a1), 0, sinf(a1));
            b.quad(p0, p1, p1 + Vec3(0, 1, 0), p0 + Vec3(0, 1, 0));
        }
        b.finish();
    }
    {   // Marker arrow pointing down
        MeshBuilder b(&lib.edit(MESH_ARROW));
        b.color(255, 255, 255, MAT_GLOW);
        Vec3 tip(0, 0, 0);
        const int N = 4;
        for (int i = 0; i < N; ++i) {
            float a0 = TWO_PI * i / N, a1 = TWO_PI * (i + 1) / N;
            Vec3 p0(cosf(a0) * 0.35f, 0.6f, sinf(a0) * 0.35f), p1(cosf(a1) * 0.35f, 0.6f, sinf(a1) * 0.35f);
            b.tri(tip, p0, p1);
            b.tri(Vec3(0, 0.6f, 0), p1, p0);
        }
        b.finish();
    }
    {   // Flame tongue: a twisted double cone, unlit, colored by the tint (blended)
        MeshBuilder b(&lib.edit(MESH_FLAME));
        b.color(255, 255, 255, MAT_GLOW);
        const int N = 6;
        for (int k = 0; k < N; ++k) {
            float a0 = TWO_PI * k / N, a1 = TWO_PI * (k + 1) / N;
            Vec3 p0(cosf(a0) * 0.35f, 0.25f, sinf(a0) * 0.35f), p1(cosf(a1) * 0.35f, 0.25f, sinf(a1) * 0.35f);
            Vec3 top(0.08f, 1.0f, 0.05f), bot(0.0f, 0.0f, 0.0f);
            b.tri(top, p1, p0); b.tri(top, p0, p1);
            b.tri(bot, p0, p1); b.tri(bot, p1, p0);
        }
        b.finish();
    }
    {
        MeshBuilder b(&lib.edit(MESH_GLOW_BALL));
        b.color(255, 255, 255, MAT_GLOW);
        b.sphere(Vec3(0, 0, 0), 1.0f, 10, 6, 1.0f);
        b.finish();
    }
    for (int taser = 0; taser < 2; ++taser) {   // First person: a two-handed grip on the pistol / the taser, uniform sleeves
        MeshBuilder b(&lib.edit(taser ? MESH_TASER : MESH_SIDEARM));
        // Pistol: slide, frame, grip, trigger guard, sights. Taser: a bright yellow body with a black
        // cartridge on the front and a yellow-and-black grip.
        if (taser) {
            b.color(245, 200, 20);
            b.box(Vec3(-0.016f, -0.004f, -0.15f), Vec3(0.016f, 0.036f, 0.0f));
            b.color(20, 20, 22);
            b.box(Vec3(-0.018f, -0.01f, -0.20f), Vec3(0.018f, 0.04f, -0.15f));
            b.color(60, 200, 80, MAT_GLOW);   // the "ready" LED
            b.box(Vec3(-0.004f, 0.036f, -0.02f), Vec3(0.004f, 0.039f, -0.012f), false);
        }
        b.color(22, 22, 24, MAT_CHROME);
        if (!taser) b.box(Vec3(-0.0135f, 0.0f, -0.19f), Vec3(0.0135f, 0.032f, 0.0f));
        b.color(14, 14, 15);
        for (float z = -0.03f; z < 0.0f; z += 0.008f) b.box(Vec3(-0.0137f, 0.006f, z), Vec3(0.0137f, 0.028f, z + 0.003f), false);   // serrations
        b.box(Vec3(-0.012f, -0.018f, -0.17f), Vec3(0.012f, 0.0f, 0.0f));
        b.box(Vec3(-0.0145f, -0.12f, -0.035f), Vec3(0.0145f, -0.018f, 0.018f));
        b.box(Vec3(-0.006f, -0.045f, -0.085f), Vec3(0.006f, -0.018f, -0.08f));
        b.box(Vec3(-0.006f, -0.048f, -0.085f), Vec3(0.006f, -0.044f, -0.035f));
        b.box(Vec3(-0.003f, 0.032f, -0.185f), Vec3(0.003f, 0.039f, -0.178f));
        b.box(Vec3(-0.009f, 0.032f, -0.012f), Vec3(-0.004f, 0.039f, -0.004f));
        b.box(Vec3(0.004f, 0.032f, -0.012f), Vec3(0.009f, 0.039f, -0.004f));
        // Hands (skin = per-item color): the right palm wraps the grip with three fingers around the
        // front strap and the index finger straight along the frame; the left cups it, thumb forward
        b.color(255, 255, 255, MAT_SKIN);
        int h0 = b.mark();
        b.sphere(Vec3(0.022f, -0.068f, -0.002f), 0.03f, 10, 8, 1.6f);                       // right palm
        for (int f = 0; f < 3; ++f) {
            float y = -0.042f - f * 0.024f;
            b.beam(Vec3(0.03f, y, -0.03f), Vec3(-0.014f, y - 0.003f, -0.04f), 0.019f);      // fingers across the front strap
        }
        b.beam(Vec3(0.022f, -0.022f, -0.02f), Vec3(0.017f, -0.024f, -0.08f), 0.016f);        // index finger along the frame
        b.beam(Vec3(0.012f, -0.02f, 0.012f), Vec3(-0.004f, 0.006f, -0.03f), 0.018f);        // thumb over the top
        b.sphere(Vec3(-0.028f, -0.075f, -0.012f), 0.03f, 10, 8, 1.4f);                      // left palm
        for (int f = 0; f < 3; ++f) {
            float y = -0.052f - f * 0.022f;
            b.beam(Vec3(-0.04f, y, -0.035f), Vec3(0.022f, y + 0.002f, -0.045f), 0.018f);    // fingers over the right hand
        }
        b.beam(Vec3(-0.03f, -0.04f, 0.0f), Vec3(-0.018f, -0.012f, -0.055f), 0.018f);        // left thumb forward
        b.smoothFrom(h0, 70.0f);
        // Forearms in navy uniform sleeves, back toward the elbows
        b.color(28, 32, 56);
        b.beam(Vec3(0.03f, -0.08f, 0.06f), Vec3(0.13f, -0.26f, 0.38f), 0.06f);
        b.beam(Vec3(-0.035f, -0.09f, 0.05f), Vec3(-0.16f, -0.27f, 0.36f), 0.06f);
        b.color(20, 22, 40);
        b.beam(Vec3(0.025f, -0.075f, 0.05f), Vec3(0.034f, -0.088f, 0.075f), 0.066f);   // cuffs
        b.beam(Vec3(-0.03f, -0.085f, 0.045f), Vec3(-0.042f, -0.098f, 0.07f), 0.066f);
        b.finish();
    }
    {
        MeshBuilder b(&lib.edit(MESH_WIRE));
        b.color(225, 225, 230, MAT_GLOW);
        b.box(Vec3(-0.5f, -0.5f, -1.0f), Vec3(0.5f, 0.5f, 0.0f), true, true);
        b.finish();
    }
    {   // The partner's seat belt: from the pillar over the outboard shoulder, across the chest to
        // the buckle by the inboard hip, then back across the lap (cabin space, matches the rider)
        MeshBuilder b(&lib.edit(MESH_SEATBELT));
        b.color(84, 86, 92);   // grey webbing, so it reads against the navy uniform
        auto ribbon = [&](const Vec3& a, const Vec3& c, float w) {
            Vec3 d = (c - a).normalized(), side = d.cross(Vec3(0.0f, 0.0f, -1.0f));
            if (side.len() < 0.2f) side = d.cross(Vec3(0.0f, 1.0f, 0.0f));
            side = side.normalized() * (w * 0.5f);
            b.quad(a - side, c - side, c + side, a + side);
            b.quad(a + side, c + side, c - side, a - side);
        };
        const Vec3 pts[5] = {Vec3(0.75f, 1.24f, 0.24f), Vec3(0.65f, 1.15f, 0.04f), Vec3(0.50f, 0.96f, -0.08f),
                             Vec3(0.38f, 0.78f, -0.07f), Vec3(0.30f, 0.66f, -0.03f)};
        for (int i = 0; i < 4; ++i) ribbon(pts[i], pts[i + 1], 0.048f);
        ribbon(Vec3(0.30f, 0.66f, -0.05f), Vec3(0.50f, 0.68f, -0.11f), 0.048f);   // lap
        ribbon(Vec3(0.50f, 0.68f, -0.11f), Vec3(0.71f, 0.64f, -0.04f), 0.048f);
        b.color(150, 152, 158, MAT_CHROME);   // the buckle
        b.box(Vec3(0.27f, 0.62f, -0.06f), Vec3(0.33f, 0.70f, 0.0f));
        b.finish();
    }
    {   // Cracked windshield: a spider web from an impact point low on the passenger side
        using namespace cabin;
        MeshBuilder b(&lib.edit(MESH_WINDSHIELD_CRACK));
        b.color(235, 240, 245, MAT_GLOW);
        Vec3 n = windshieldNormal();
        Rng rng(4242);
        const float cu = 0.38f, cv = 0.32f;
        auto line = [&](float u0, float v0, float u1, float v1, float w) {
            Vec3 a = windshieldPoint(u0, v0) + n * 0.006f, c = windshieldPoint(u1, v1) + n * 0.006f;
            Vec3 d = (c - a).normalized(), side = d.cross(n).normalized() * w;
            b.quad(a - side, c - side, c + side, a + side);
            b.quad(a + side, c + side, c - side, a - side);
        };
        for (int k = 0; k < 11; ++k) {   // radial cracks, kinked once or twice
            float ang = TWO_PI * k / 11.0f + rng.range(-0.15f, 0.15f);
            float len = rng.range(0.35f, 0.8f), u = cu, v = cv;
            for (int seg = 0; seg < 3; ++seg) {
                float l = len / 3.0f, a = ang + rng.range(-0.3f, 0.3f);
                float u2 = clampf(u + cosf(a) * l * 0.55f, -0.97f, 0.97f), v2 = clampf(v + sinf(a) * l, 0.02f, 0.98f);
                line(u, v, u2, v2, 0.0016f);
                u = u2; v = v2;
            }
        }
        for (int ring = 1; ring <= 2; ++ring)   // concentric breaks around the impact
            for (int k = 0; k < 11; ++k) {
                float a0 = TWO_PI * k / 11.0f, a1 = TWO_PI * (k + 1) / 11.0f, r = 0.06f * ring + rng.range(-0.01f, 0.01f);
                line(cu + cosf(a0) * r * 0.55f, cv + sinf(a0) * r, cu + cosf(a1) * r * 0.55f, cv + sinf(a1) * r, 0.0012f);
            }
        b.finish();
    }
    {
        MeshBuilder b(&lib.edit(MESH_SMOKE));
        b.color(255, 255, 255, MAT_PAINT);   // color comes from the tint (dark smoke, white steam)
        int s0 = b.mark();
        b.sphere(Vec3(0, 0, 0), 1.0f, 8, 6, 1.0f);
        b.smoothFrom(s0, 80.0f);
        b.finish();
    }
}

// ======================================================================== city

// ---- building detail helpers (all work on one face of the building: the street side)
struct Face {
    // A vertical wall: points = origin + along * u + up * y, 'out' points away from the building.
    Vec3 origin, along, out;
    float width;
};

static Face streetFace(const World& w, const Building& bd) {
    // The lot's street side is whichever long side is closer to a street centerline.
    Face f;
    if (w.streetSide(bd) < 0) { f.origin = Vec3(bd.maxX, 0, bd.minZ); f.along = Vec3(-1, 0, 0); f.out = Vec3(0, 0, -1); }
    else { f.origin = Vec3(bd.minX, 0, bd.maxZ); f.along = Vec3(1, 0, 0); f.out = Vec3(0, 0, 1); }
    f.width = bd.maxX - bd.minX;
    return f;
}

// Box on a face: u0..u1 along the wall, y0..y1 up, d0..d1 outward from the wall.
static void faceBox(MeshBuilder& b, const Face& f, float u0, float u1, float y0, float y1, float d0, float d1, bool top = true) {
    Vec3 a = f.origin + f.along * u0 + f.out * d0, c = f.origin + f.along * u1 + f.out * d1;
    b.box(Vec3(minf(a.x, c.x), y0, minf(a.z, c.z)), Vec3(maxf(a.x, c.x), y1, maxf(a.z, c.z)), top);
}

// Iron fire escape: a platform at every floor, railings, zig-zag stairs and a drop ladder.
static void fireEscape(MeshBuilder& b, const Face& f, float u0, float u1, float firstY, float topY, float floorH) {
    b.color(30, 32, 30);
    int floors = 0;
    for (float y = firstY; y < topY - 1.0f; y += floorH) {
        faceBox(b, f, u0, u1, y, y + 0.06f, 0.0f, 1.1f);                       // grated platform
        faceBox(b, f, u0, u1, y + 0.95f, y + 1.0f, 1.05f, 1.1f);               // top rail
        faceBox(b, f, u0, u0 + 0.04f, y, y + 1.0f, 0.0f, 1.1f, false);          // end rails
        faceBox(b, f, u1 - 0.04f, u1, y, y + 1.0f, 0.0f, 1.1f, false);
        // Railing bars read as a dark panel from the street: two quads instead of dozens of bars
        {
            Vec3 r0 = f.origin + f.along * u0 + f.out * 1.08f, r1 = f.origin + f.along * u1 + f.out * 1.08f;
            b.color(24, 26, 24);
            b.quad(r0 + Vec3(0, y + 0.06f, 0), r1 + Vec3(0, y + 0.06f, 0), r1 + Vec3(0, y + 0.95f, 0), r0 + Vec3(0, y + 0.95f, 0));
            b.quad(r1 + Vec3(0, y + 0.06f, 0), r0 + Vec3(0, y + 0.06f, 0), r0 + Vec3(0, y + 0.95f, 0), r1 + Vec3(0, y + 0.95f, 0));
            b.color(30, 32, 30);
        }
        // Stair to the next floor, alternating direction
        if (y + floorH < topY - 1.0f) {
            bool flip = floors % 2 == 1;
            float sa = flip ? u1 - 0.5f : u0 + 0.5f, sb = flip ? u0 + 1.4f : u1 - 1.4f;
            Vec3 p0 = f.origin + f.along * sa + f.out * 0.55f + Vec3(0, y + 0.06f, 0);
            Vec3 p1 = f.origin + f.along * sb + f.out * 0.55f + Vec3(0, y + floorH, 0);
            b.beam(p0 + f.out * 0.25f, p1 + f.out * 0.25f, 0.06f);
            b.beam(p0 - f.out * 0.25f, p1 - f.out * 0.25f, 0.06f);
            int steps = 5;
            for (int k = 1; k < steps; ++k) {
                Vec3 q = p0 + (p1 - p0) * (k / (float)steps);
                b.beam(q - f.out * 0.25f, q + f.out * 0.25f, 0.035f);
            }
        }
        floors++;
    }
    // Drop ladder below the first platform
    Vec3 l0 = f.origin + f.along * (u1 - 0.6f) + f.out * 1.0f;
    b.beam(l0 + Vec3(0, firstY - 2.2f, 0), l0 + Vec3(0, firstY, 0), 0.04f);
    b.beam(l0 + f.along * 0.4f + Vec3(0, firstY - 2.2f, 0), l0 + f.along * 0.4f + Vec3(0, firstY, 0), 0.04f);
    for (float y = firstY - 2.0f; y < firstY; y += 0.5f) b.beam(l0 + Vec3(0, y, 0), l0 + f.along * 0.4f + Vec3(0, y, 0), 0.025f);
}

// Brownstone stoop: steps up to a raised front door, with iron railings.
static void stoop(MeshBuilder& b, const Face& f, float uc) {
    const int steps = 6;
    b.colorf(0.42f, 0.28f, 0.22f);
    for (int i = 0; i < steps; ++i) {
        float y1 = 0.15f + (i + 1) * 0.2f;
        float d = 2.6f - i * 0.42f;
        faceBox(b, f, uc - 1.0f, uc + 1.0f, 0.15f, y1, 0.0f, d);
    }
    b.colorf(0.10f, 0.08f, 0.07f);  // door
    faceBox(b, f, uc - 0.55f, uc + 0.55f, 1.35f, 3.6f, 0.0f, 0.06f, false);
    b.colorf(0.75f, 0.68f, 0.55f);  // door surround
    faceBox(b, f, uc - 0.75f, uc + 0.75f, 3.6f, 3.9f, 0.0f, 0.2f);
    b.color(22, 22, 22);
    for (int s = -1; s <= 1; s += 2) {
        Vec3 bot = f.origin + f.along * (uc + s * 0.95f) + f.out * 2.6f + Vec3(0, 1.0f, 0);
        Vec3 top = f.origin + f.along * (uc + s * 0.95f) + f.out * 0.1f + Vec3(0, 2.35f, 0);
        b.beam(bot, top, 0.04f);
        b.beam(bot - Vec3(0, 0.85f, 0), bot, 0.04f);
    }
}

// Green plywood sidewalk shed (scaffolding) over the sidewalk.
static void sidewalkShed(MeshBuilder& b, const Face& f) {
    float depth = World::SIDEWALK - 0.6f;
    b.color(30, 70, 45);
    faceBox(b, f, 0.3f, f.width - 0.3f, 3.0f, 3.4f, 0.0f, depth);
    b.color(200, 200, 195);
    faceBox(b, f, 0.3f, f.width - 0.3f, 2.9f, 3.0f, 0.0f, depth);
    b.color(28, 50, 34);
    for (float u = 0.4f; u < f.width - 0.2f; u += 2.4f) {
        Vec3 p = f.origin + f.along * u + f.out * (depth - 0.1f);
        b.beam(p + Vec3(0, 0.15f, 0), p + Vec3(0, 3.0f, 0), 0.1f);
    }
}

static void parapet(MeshBuilder& b, const Building& bd, float top, float h, float t) {
    b.box(Vec3(bd.minX, top, bd.minZ), Vec3(bd.maxX, top + h, bd.minZ + t));
    b.box(Vec3(bd.minX, top, bd.maxZ - t), Vec3(bd.maxX, top + h, bd.maxZ));
    b.box(Vec3(bd.minX, top, bd.minZ), Vec3(bd.minX + t, top + h, bd.maxZ));
    b.box(Vec3(bd.maxX - t, top, bd.minZ), Vec3(bd.maxX, top + h, bd.maxZ));
}

static void rooftopClutter(MeshBuilder& b, const Building& bd, float top) {
    float w = bd.maxX - bd.minX, d = bd.maxZ - bd.minZ;
    // Stair bulkhead
    float bx = bd.minX + w * (0.2f + 0.5f * hash01(bd.seed + 5)), bz = bd.minZ + d * 0.35f;
    b.colorf(0.45f, 0.42f, 0.40f);
    b.box(Vec3(bx, top, bz), Vec3(bx + 3.0f, top + 2.8f, bz + 2.4f));
    b.colorf(0.30f, 0.29f, 0.28f);
    b.box(Vec3(bx - 0.1f, top + 2.8f, bz - 0.1f), Vec3(bx + 3.1f, top + 2.95f, bz + 2.5f));
    // AC units with grilles
    for (int i = 0; i < 2; ++i) {
        float ax = bd.minX + w * (0.15f + 0.6f * hash01(bd.seed + 20 + i)), az = bd.minZ + d * (0.55f + 0.25f * hash01(bd.seed + 30 + i));
        b.colorf(0.62f, 0.62f, 0.60f);
        b.box(Vec3(ax, top, az), Vec3(ax + 1.6f, top + 1.1f, az + 1.1f));
        b.colorf(0.2f, 0.2f, 0.2f);
        b.cylinder(Vec3(ax + 0.8f, top + 1.1f, az + 0.55f), 0.42f, 0.02f, 10);
    }
}

static void waterTower(MeshBuilder& b, const Building& bd, float top) {
    float cx = bd.minX + (bd.maxX - bd.minX) * (0.3f + 0.4f * hash01(bd.seed + 2));
    float cz = bd.minZ + (bd.maxZ - bd.minZ) * 0.5f;
    b.colorf(0.22f, 0.20f, 0.19f);
    for (int i = 0; i < 4; ++i) {
        float lx = cx + (i & 1 ? 1.1f : -1.1f), lz = cz + (i & 2 ? 1.1f : -1.1f);
        b.beam(Vec3(lx, top, lz), Vec3(lx * 0.92f + cx * 0.08f, top + 3.0f, lz * 0.92f + cz * 0.08f), 0.18f);
    }
    b.beam(Vec3(cx - 1.1f, top + 1.5f, cz - 1.1f), Vec3(cx + 1.1f, top + 1.5f, cz + 1.1f), 0.06f);
    b.beam(Vec3(cx + 1.1f, top + 1.5f, cz - 1.1f), Vec3(cx - 1.1f, top + 1.5f, cz + 1.1f), 0.06f);
    // Wooden tank with steel hoops and a conical roof
    b.colorf(0.46f, 0.34f, 0.25f);
    Vec3 T[2] = {Vec3(cx, top + 3.0f, cz), Vec3(cx, top + 6.4f, cz)};
    float tr[2] = {1.65f, 1.6f};
    int s = b.mark();
    b.tube(1, T, tr, tr, 2, 14, true, false);
    b.smoothFrom(s, 40.0f);
    b.colorf(0.18f, 0.17f, 0.17f);
    for (int k = 0; k < 4; ++k) {
        Vec3 H[2] = {Vec3(cx, top + 3.4f + k * 0.8f, cz), Vec3(cx, top + 3.48f + k * 0.8f, cz)};
        float hr[2] = {1.62f + 0.03f - k * 0.012f, 1.62f + 0.03f - k * 0.012f};
        b.tube(1, H, hr, hr, 2, 14, false, false);
    }
    b.colorf(0.20f, 0.19f, 0.18f);
    b.cone(Vec3(cx, top + 6.4f, cz), 1.8f, 1.4f, 14);
    b.beam(Vec3(cx, top + 7.6f, cz), Vec3(cx, top + 8.2f, cz), 0.06f);
}

// Doorway of the room inside a building, in the street face's u coordinates (-1 if none).
struct DoorSpan { float u0, u1, top; bool any; };
static DoorSpan doorSpan(const World& w, const Building& bd) {
    DoorSpan d; d.any = false; d.u0 = d.u1 = -1.0f; d.top = 2.4f;
    int ri = w.buildingInterior[&bd - w.buildings];
    if (ri < 0) return d;
    const Interior& r = w.interiors[ri];
    Face f = streetFace(w, bd);
    Vec2 door = r.doorPos();
    float u = (Vec3(door.x, 0, door.z) - f.origin).dot(f.along);
    d.u0 = u - r.doorHalf; d.u1 = u + r.doorHalf; d.any = true;
    return d;
}

// The ground-floor band of a building, with a real doorway cut into the street face when it has a room.
static void groundBand(MeshBuilder& b, const World& w, const Building& bd, const Vec3& mn, float top) {
    DoorSpan ds = doorSpan(w, bd);
    if (!ds.any) { b.box(mn, Vec3(bd.maxX, top, bd.maxZ), false, false, true); return; }
    Face f = streetFace(w, bd);
    float y0 = mn.y, wdt = bd.maxX - bd.minX, dpt = bd.maxZ - bd.minZ;
    Vec3 a(bd.minX, y0, bd.minZ), bb(bd.maxX, y0, bd.minZ), c(bd.maxX, y0, bd.maxZ), d(bd.minX, y0, bd.maxZ);
    Vec3 e(bd.minX, top, bd.minZ), ff(bd.maxX, top, bd.minZ), g(bd.maxX, top, bd.maxZ), h(bd.minX, top, bd.maxZ);
    bool south = f.out.z > 0;   // the street face is the +Z side
    if (!south) b.quad(d, c, g, h, 0, y0, wdt, top); else b.quad(bb, a, e, ff, 0, y0, wdt, top);
    b.quad(c, bb, ff, g, 0, y0, dpt, top);
    b.quad(a, d, h, e, 0, y0, dpt, top);
    // Street face in three pieces around the door
    auto piece = [&](float u0, float u1, float yy0, float yy1) {
        if (u1 - u0 < 0.001f || yy1 - yy0 < 0.001f) return;
        Vec3 p0 = f.origin + f.along * u0 + Vec3(0, yy0, 0), p1 = f.origin + f.along * u1 + Vec3(0, yy0, 0);
        Vec3 p2 = f.origin + f.along * u1 + Vec3(0, yy1, 0), p3 = f.origin + f.along * u0 + Vec3(0, yy1, 0);
        b.quad(p0, p1, p2, p3, u0, yy0, u1, yy1);
    };
    piece(0.0f, ds.u0, y0, top);
    piece(ds.u1, f.width, y0, top);
    piece(ds.u0, ds.u1, ds.top, top);
    // Door frame and a lit transom window over the door (outside)
    b.color(150, 152, 156, MAT_CHROME);
    faceBox(b, f, ds.u0 - 0.08f, ds.u0, y0, ds.top + 0.08f, -0.02f, 0.06f);
    faceBox(b, f, ds.u1, ds.u1 + 0.08f, y0, ds.top + 0.08f, -0.02f, 0.06f);
    faceBox(b, f, ds.u0 - 0.08f, ds.u1 + 0.08f, ds.top, ds.top + 0.08f, -0.02f, 0.06f);
    // Backstop far behind the room: from a distance (room not drawn) the doorway reads as a dark interior
    int ri = w.buildingInterior[&bd - w.buildings];
    const Interior& r = w.interiors[ri];
    Vec2 bk0 = r.toWorld(-0.5f, r.depth + 0.25f), bk1 = r.toWorld(r.width + 0.5f, r.depth + 0.25f);
    b.color(14, 13, 12);
    Vec3 q0(bk0.x, y0, bk0.z), q1(bk1.x, y0, bk1.z);
    Vec3 n = (q1 - q0).cross(Vec3(0, 1, 0));
    if (n.dot(Vec3(-r.inward.x, 0, -r.inward.z)) >= 0) b.quad(q0, q1, q1 + Vec3(0, ds.top + 0.5f, 0), q0 + Vec3(0, ds.top + 0.5f, 0));
    else b.quad(q1, q0, q0 + Vec3(0, ds.top + 0.5f, 0), q1 + Vec3(0, ds.top + 0.5f, 0));
}

static void storefront(MeshBuilder& b, const Face& f, uint32_t seed, float shopTop, const DoorSpan& door) {
    // Split long frontages into individual shops, each with its own sign and awning or shutter.
    static const float signs[7][3] = {{0.75f, 0.10f, 0.10f}, {0.10f, 0.35f, 0.65f}, {0.85f, 0.65f, 0.10f},
                                      {0.10f, 0.45f, 0.20f}, {0.55f, 0.15f, 0.55f}, {0.90f, 0.90f, 0.88f}, {0.95f, 0.45f, 0.10f}};
    b.colorf(0.11f, 0.11f, 0.12f);
    faceBox(b, f, 0.0f, f.width, shopTop - 0.95f, shopTop, 0.0f, 0.18f);
    int bays = (int)(f.width / 9.0f);
    if (bays < 1) bays = 1;
    float bw = f.width / bays;
    for (int i = 0; i < bays; ++i) {
        uint32_t s = seed * 31u + (uint32_t)i * 7919u;
        float u0 = i * bw, u1 = u0 + bw;
        bool doorHere = door.any && door.u1 > u0 && door.u0 < u1;
        // Pilaster between shops
        b.colorf(0.30f, 0.29f, 0.28f);
        if (!(door.any && door.u0 < u0 + 0.35f && door.u1 > u0)) faceBox(b, f, u0, u0 + 0.35f, 0.15f, shopTop - 0.95f, 0.0f, 0.12f, false);
        const float* c = signs[s % 7];
        float signW = minf(bw * 0.7f, 5.0f);
        float sc = (u0 + u1) * 0.5f;
        b.colorf(c[0] * 0.8f, c[1] * 0.8f, c[2] * 0.8f);
        faceBox(b, f, sc - signW * 0.5f, sc + signW * 0.5f, shopTop - 0.85f, shopTop - 0.1f, 0.18f, 0.24f);
        b.colorf(minf(c[0] + 0.25f, 1.0f), minf(c[1] + 0.25f, 1.0f), minf(c[2] + 0.25f, 1.0f), MAT_GLOW);
        faceBox(b, f, sc - signW * 0.38f, sc + signW * 0.38f, shopTop - 0.62f, shopTop - 0.33f, 0.24f, 0.25f, false);
        float r = hash01(s + 3);
        if (r < 0.45f) {
            static const float aw[4][3] = {{0.55f, 0.08f, 0.08f}, {0.08f, 0.30f, 0.15f}, {0.10f, 0.15f, 0.40f}, {0.20f, 0.20f, 0.22f}};
            const float* a = aw[(s >> 3) % 4];
            b.colorf(a[0], a[1], a[2]);
            Vec3 p0 = f.origin + f.along * (u0 + 0.6f) + Vec3(0, shopTop - 1.05f, 0);
            Vec3 p1 = f.origin + f.along * (u1 - 0.6f) + Vec3(0, shopTop - 1.05f, 0);
            Vec3 o = f.out * 1.5f + Vec3(0, -0.75f, 0);
            b.quad(p0 + o, p1 + o, p1, p0);
            b.quad(p0, p1, p1 + o, p0 + o);
            b.quad(p0 + o, p0 + o + Vec3(0, -0.3f, 0), p1 + o + Vec3(0, -0.3f, 0), p1 + o);
            b.quad(p1 + o, p1 + o + Vec3(0, -0.3f, 0), p0 + o + Vec3(0, -0.3f, 0), p0 + o);
        } else if (r < 0.62f && !doorHere) {   // (no roll-down shutter over an open shop's door)
            b.colorf(0.50f, 0.50f, 0.50f);
            faceBox(b, f, u0 + 0.5f, u1 - 0.3f, 0.15f, shopTop - 1.0f, 0.0f, 0.08f, false);
            b.colorf(0.38f, 0.38f, 0.38f);
            for (float y = 0.5f; y < shopTop - 1.0f; y += 0.4f) faceBox(b, f, u0 + 0.5f, u1 - 0.3f, y, y + 0.03f, 0.08f, 0.1f, false);
        }
    }
}

// Hudson City Criminal Court: stone portico with columns, wide steps and the name over the doors
static void buildCourthouseFront(MeshBuilder& b, const World& w) {
    if (w.courtInterior < 0) return;
    const Interior& r = w.interiors[w.courtInterior];
    Vec2 door = r.doorPos(), out = r.inward * -1.0f, side = r.across;
    float facade = 0.3f;   // the room's front wall is 0.3 m inside the building face
    Vec2 face = door + out * facade;
    auto P = [&](float a, float o, float y) { Vec2 q = face + side * a + out * o; return Vec3(q.x, y, q.z); };
    auto boxAO = [&](float a0, float a1, float o0, float o1, float y0, float y1) {
        Vec3 p0 = P(a0, o0, y0), p1 = P(a1, o1, y1);
        b.box(Vec3(minf(p0.x, p1.x), p0.y, minf(p0.z, p1.z)), Vec3(maxf(p0.x, p1.x), p1.y, maxf(p0.z, p1.z)));
    };
    // Steps up to a landing
    b.color(196, 192, 182);
    for (int k = 0; k < 3; ++k) boxAO(-7.0f, 7.0f, 0.0f, 2.4f - k * 0.6f, 0.15f, 0.15f + (k + 1) * 0.06f);
    // Columns and the entablature with the name
    b.color(215, 210, 198);
    for (int k = 0; k < 6; ++k) {
        float a = -6.0f + k * 2.4f;
        if (absf(a) < 1.3f) continue;
        Vec3 base = P(a, 1.4f, 0.33f);
        b.cylinder(base, 0.32f, 5.6f, 12);
        b.box(base + Vec3(-0.42f, -0.05f, -0.42f), base + Vec3(0.42f, 0.25f, 0.42f));
        b.box(base + Vec3(-0.42f, 5.5f, -0.42f), base + Vec3(0.42f, 5.75f, 0.42f));
    }
    boxAO(-6.8f, 6.8f, 0.0f, 1.95f, 6.08f, 7.1f);
    b.color(180, 175, 164);
    boxAO(-7.0f, 7.0f, 0.0f, 2.05f, 7.1f, 7.3f);
    b.color(60, 55, 50);
    Vec3 along(side.x, 0, side.z);
    // Lettering on the entablature, facing the street (reads left to right from the sidewalk)
    Vec3 readDir = Vec3(0, 1, 0).cross(Vec3(out.x, 0, out.z));
    const char* name = "HUDSON CITY CRIMINAL COURT";
    float th = 0.42f, tw = signTextWidth(name, th);
    Vec3 c = P(0.0f, 1.96f, 6.38f);
    signText(b, c - readDir * (tw * 0.5f), readDir, th, name);
    (void)along;
    // Lamps either side of the doors
    for (int sd = -1; sd <= 1; sd += 2) {
        Vec3 base = P(sd * 2.2f, 0.4f, 0.33f);
        b.color(30, 30, 32);
        b.cylinder(base, 0.05f, 2.6f, 6);
        b.color(255, 236, 190, MAT_GLOW);
        b.sphere(base + Vec3(0, 2.8f, 0), 0.22f, 8, 6);
    }
}

// Hudson General Hospital: the emergency entrance (canopy over the sidewalk with EMERGENCY in red,
// sliding glass doors, a red-cross sign) and the hospital's name across the facade.
static void buildHospitalFront(MeshBuilder& b, const World& w) {
    if (w.hospitalBuilding < 0) return;
    Vec2 out = w.hospitalOut, side(1.0f, 0.0f), door = w.hospitalDoor;
    float curbZ = w.streetZ((int)floorf((door.z + out.z * 5.0f) / World::STREET_SPACING + 0.5f)) - out.z * World::ROAD_HALF;
    float depth = clampf(absf(curbZ - door.z) - 0.5f, 1.8f, 3.6f);   // canopy stops short of the curb
    auto P = [&](float a, float o, float y) { Vec2 q = door + side * a + out * o; return Vec3(q.x, y, q.z); };
    auto boxAO = [&](float a0, float a1, float o0, float o1, float y0, float y1) {
        Vec3 p0 = P(a0, o0, y0), p1 = P(a1, o1, y1);
        b.box(Vec3(minf(p0.x, p1.x), p0.y, minf(p0.z, p1.z)), Vec3(maxf(p0.x, p1.x), p1.y, maxf(p0.z, p1.z)));
    };
    Vec3 readDir = Vec3(0, 1, 0).cross(Vec3(out.x, 0, out.z));   // left to right seen from the street
    // Sliding glass doors in an aluminum frame, lit from inside
    b.color(170, 175, 180, MAT_CHROME);
    boxAO(-2.4f, 2.4f, -0.05f, 0.12f, 0.15f, 3.05f);
    b.color(150, 200, 215, MAT_GLOW);
    boxAO(-2.2f, -0.05f, 0.12f, 0.14f, 0.2f, 2.85f);
    boxAO(0.05f, 2.2f, 0.12f, 0.14f, 0.2f, 2.85f);
    // The canopy: a white slab on two steel posts, a red band with EMERGENCY on the street edge
    b.color(235, 235, 232);
    boxAO(-6.0f, 6.0f, 0.0f, depth, 3.6f, 3.95f);
    b.color(60, 62, 66, MAT_CHROME);
    for (int sd = -1; sd <= 1; sd += 2) {
        Vec3 base = P(sd * 5.4f, depth - 0.3f, 0.15f);
        b.cylinder(base, 0.1f, 3.45f, 8);
    }
    b.color(200, 22, 28);
    boxAO(-6.05f, 6.05f, depth, depth + 0.06f, 3.55f, 4.0f);
    b.color(255, 255, 255, MAT_GLOW);
    {
        const char* t = "EMERGENCY";
        float th = 0.34f, tw = signTextWidth(t, th);
        Vec3 c = P(0.0f, depth + 0.075f, 3.6f);
        signText(b, c - readDir * (tw * 0.5f), readDir, th, t);
    }
    b.color(255, 240, 220, MAT_GLOW);   // downlights under the canopy
    for (int k = -2; k <= 2; ++k) boxAO(k * 2.2f - 0.3f, k * 2.2f + 0.3f, depth * 0.5f - 0.3f, depth * 0.5f + 0.3f, 3.58f, 3.6f);
    // Red-cross sign beside the doors
    b.color(250, 250, 250, MAT_GLOW);
    boxAO(3.0f, 4.4f, 0.0f, 0.12f, 2.0f, 3.4f);
    b.color(220, 20, 26, MAT_GLOW);
    boxAO(3.55f, 3.85f, 0.12f, 0.14f, 2.15f, 3.25f);
    boxAO(3.15f, 4.25f, 0.12f, 0.14f, 2.55f, 2.85f);
    // The name across the facade
    b.color(30, 70, 140);
    boxAO(-9.0f, 9.0f, 0.0f, 0.08f, 6.6f, 7.5f);
    b.color(255, 255, 255, MAT_GLOW);
    {
        const char* t = "HUDSON GENERAL HOSPITAL";
        float th = 0.5f, tw = signTextWidth(t, th);
        Vec3 c = P(0.0f, 0.09f, 6.8f);
        signText(b, c - readDir * (tw * 0.5f), readDir, th, t);
    }
}

static void buildBuilding(MeshBuilder& b, const World& w, const Building& bd) {
    if (w.courtBuilding >= 0 && &bd == &w.buildings[w.courtBuilding]) buildCourthouseFront(b, w);
    if (w.hospitalBuilding >= 0 && &bd == &w.buildings[w.hospitalBuilding]) buildHospitalFront(b, w);
    const float sidewalkTop = 0.15f;
    Vec3 mn(bd.minX, sidewalkTop, bd.minZ), mx(bd.maxX, bd.height, bd.maxZ);
    float v = hash01(bd.seed) * 0.15f - 0.075f;  // small per-building color variation
    float shopTop = 4.6f;
    Face face = streetFace(w, bd);
    float width = bd.maxX - bd.minX;
    switch (bd.style) {
    case STYLE_BRICK: {
        static const float bricks[4][3] = {{0.55f, 0.27f, 0.20f}, {0.48f, 0.30f, 0.24f}, {0.62f, 0.40f, 0.30f}, {0.40f, 0.22f, 0.18f}};
        const float* c = bricks[bd.seed % 4];
        bool brownstone = isBrownstone(bd);
        if (brownstone) {
            // Residential brownstone: no shop, raised entrance
            b.colorf(0.40f + v, 0.27f + v, 0.21f + v, MAT_WINDOWS);
            b.box(mn, mx, false, false, true);
            stoop(b, face, width * 0.5f);
        } else {
            b.colorf(0.18f, 0.16f, 0.15f, MAT_STOREFRONT);
            groundBand(b, w, bd, mn, shopTop);
            b.colorf(c[0] + v, c[1] + v, c[2] + v, MAT_BRICK);
            b.box(Vec3(mn.x, shopTop, mn.z), mx, false, false, true);
            storefront(b, face, bd.seed, shopTop, doorSpan(w, bd));
        }
        // Stone string courses every three floors
        b.colorf(0.72f + v, 0.68f + v, 0.60f + v);
        for (float y = shopTop + 3.4f * 3; y < bd.height - 2.0f; y += 3.4f * 3)
            b.box(Vec3(mn.x - 0.1f, y, mn.z - 0.1f), Vec3(mx.x + 0.1f, y + 0.25f, mx.z + 0.1f), true);
        // Two-tier cornice with a dentil band
        b.colorf(0.74f + v, 0.70f + v, 0.63f + v);
        b.box(Vec3(mn.x - 0.15f, mx.y - 0.9f, mn.z - 0.15f), Vec3(mx.x + 0.15f, mx.y - 0.55f, mx.z + 0.15f));
        b.box(Vec3(mn.x - 0.55f, mx.y - 0.2f, mn.z - 0.55f), Vec3(mx.x + 0.55f, mx.y + 0.25f, mx.z + 0.55f));
        b.colorf(0.62f + v, 0.58f + v, 0.52f + v);
        for (float u = 0.3f; u < face.width - 0.3f; u += 1.0f)
            faceBox(b, face, u, u + 0.35f, mx.y - 0.55f, mx.y - 0.2f, 0.0f, 0.35f, false);
        // Fire escape on the street face (the most New York thing there is)
        if (!brownstone && bd.height > 15.0f && hash01(bd.seed + 9) < 0.7f) {
            float fw = minf(7.0f, width * 0.45f);
            float u0 = width * (0.2f + 0.3f * hash01(bd.seed + 11));
            fireEscape(b, face, u0, minf(u0 + fw, width - 0.6f), shopTop + 1.8f, bd.height - 1.0f, 3.4f);
        }
        b.colorf(0.30f, 0.29f, 0.28f);
        b.quad(Vec3(mn.x - 0.55f, mx.y + 0.26f, mx.z + 0.55f), Vec3(mx.x + 0.55f, mx.y + 0.26f, mx.z + 0.55f),
               Vec3(mx.x + 0.55f, mx.y + 0.26f, mn.z - 0.55f), Vec3(mn.x - 0.55f, mx.y + 0.26f, mn.z - 0.55f));
        if (hash01(bd.seed + 13) < 0.5f) waterTower(b, bd, mx.y + 0.25f);
        else rooftopClutter(b, bd, mx.y + 0.25f);
        if (!brownstone && hash01(bd.seed + 17) < 0.14f) sidewalkShed(b, face);
        break;
    }
    case STYLE_OFFICE: {
        float tierH = bd.height > 85.0f ? bd.height * 0.72f : bd.height;
        // Stone lobby base, then the glass tower
        b.colorf(0.55f + v, 0.53f + v, 0.50f + v, MAT_STOREFRONT);
        groundBand(b, w, bd, mn, 6.0f);
        b.colorf(0.30f + v, 0.38f + v, 0.46f + v, MAT_CURTAIN);
        b.box(Vec3(mn.x, 6.0f, mn.z), Vec3(mx.x, tierH, mx.z), false, false, true);
        b.colorf(0.62f, 0.62f, 0.64f);
        b.box(Vec3(mn.x - 0.15f, 5.8f, mn.z - 0.15f), Vec3(mx.x + 0.15f, 6.3f, mx.z + 0.15f));
        // Vertical corner piers
        b.colorf(0.40f + v, 0.42f + v, 0.45f + v);
        b.box(Vec3(mn.x - 0.2f, 6.0f, mn.z - 0.2f), Vec3(mn.x + 0.6f, tierH, mn.z + 0.6f), false);
        b.box(Vec3(mx.x - 0.6f, 6.0f, mn.z - 0.2f), Vec3(mx.x + 0.2f, tierH, mn.z + 0.6f), false);
        b.box(Vec3(mn.x - 0.2f, 6.0f, mx.z - 0.6f), Vec3(mn.x + 0.6f, tierH, mx.z + 0.2f), false);
        b.box(Vec3(mx.x - 0.6f, 6.0f, mx.z - 0.6f), Vec3(mx.x + 0.2f, tierH, mx.z + 0.2f), false);
        // Lobby canopy (the courthouse has its portico instead)
        if (!(w.courtBuilding >= 0 && &bd == &w.buildings[w.courtBuilding]) && !(w.hospitalBuilding >= 0 && &bd == &w.buildings[w.hospitalBuilding])) {
            b.colorf(0.15f, 0.15f, 0.16f);
            faceBox(b, face, width * 0.3f, width * 0.7f, 4.2f, 4.45f, 0.0f, 2.6f);
            b.colorf(0.85f, 0.85f, 0.80f, MAT_GLOW);
            faceBox(b, face, width * 0.32f, width * 0.68f, 4.15f, 4.2f, 0.2f, 2.4f, false);
        }
        b.colorf(0.35f, 0.36f, 0.38f);
        b.box(Vec3(mn.x, tierH, mn.z), Vec3(mx.x, tierH + 0.6f, mx.z));
        b.colorf(0.40f, 0.41f, 0.43f);
        parapet(b, bd, tierH + 0.6f, 1.0f, 0.3f);
        if (tierH < bd.height) {
            float ix = (mx.x - mn.x) * 0.15f, iz = (mx.z - mn.z) * 0.15f;
            b.colorf(0.30f + v, 0.38f + v, 0.46f + v, MAT_CURTAIN);
            b.box(Vec3(mn.x + ix, tierH + 0.6f, mn.z + iz), Vec3(mx.x - ix, bd.height, mx.z - iz), false, false, true);
            b.colorf(0.35f, 0.36f, 0.38f);
            b.box(Vec3(mn.x + ix, bd.height, mn.z + iz), Vec3(mx.x - ix, bd.height + 0.6f, mx.z - iz));
            if (bd.height > 140.0f) {
                // Art deco crown and spire
                float cx = (mn.x + mx.x) * 0.5f, cz = (mn.z + mx.z) * 0.5f;
                float hw = (mx.x - mn.x) * 0.25f, hd = (mx.z - mn.z) * 0.25f;
                for (int t = 0; t < 3; ++t) {
                    b.colorf(0.55f - t * 0.05f, 0.55f - t * 0.05f, 0.58f - t * 0.05f);
                    float k = 1.0f - t * 0.28f;
                    b.box(Vec3(cx - hw * k, bd.height + 0.6f + t * 3.0f, cz - hd * k), Vec3(cx + hw * k, bd.height + 3.6f + t * 3.0f, cz + hd * k));
                }
                b.colorf(0.75f, 0.75f, 0.78f, MAT_CHROME);
                b.cone(Vec3(cx, bd.height + 9.6f, cz), hw * 0.25f, 18.0f, 8);
                b.color(255, 40, 40, MAT_GLOW);
                b.sphere(Vec3(cx, bd.height + 27.8f, cz), 0.35f, 6, 4, 1.0f);
            }
        } else {
            rooftopClutter(b, bd, tierH + 0.6f);
        }
        break;
    }
    case STYLE_CONCRETE: {
        b.colorf(0.20f, 0.20f, 0.21f, MAT_STOREFRONT);
        groundBand(b, w, bd, mn, shopTop);
        b.colorf(0.62f + v, 0.60f + v, 0.56f + v, MAT_WINDOWS);
        b.box(Vec3(mn.x, shopTop, mn.z), mx, false, false, true);
        storefront(b, face, bd.seed, shopTop, doorSpan(w, bd));
        // Floor slab edges every floor, for a mid-century look
        b.colorf(0.70f + v, 0.68f + v, 0.64f + v);
        for (float y = shopTop + 3.4f; y < bd.height - 1.0f; y += 3.4f)
            faceBox(b, face, -0.1f, width + 0.1f, y - 0.1f, y + 0.12f, 0.0f, 0.18f);
        // A column of balconies on some
        if (hash01(bd.seed + 23) < 0.4f) {
            float u = width * 0.5f;
            for (float y = shopTop + 3.4f; y < bd.height - 2.0f; y += 3.4f) {
                b.colorf(0.66f, 0.64f, 0.60f);
                faceBox(b, face, u - 1.6f, u + 1.6f, y - 0.1f, y + 0.1f, 0.0f, 1.3f);
                b.color(35, 35, 37);
                faceBox(b, face, u - 1.6f, u + 1.6f, y + 0.95f, y + 1.0f, 1.25f, 1.3f);
                faceBox(b, face, u - 1.6f, u + 1.6f, y + 0.1f, y + 0.95f, 1.27f, 1.28f, false);
            }
        }
        b.colorf(0.45f, 0.45f, 0.44f);
        b.box(Vec3(mn.x, mx.y, mn.z), Vec3(mx.x, mx.y + 1.0f, mx.z));
        b.colorf(0.30f, 0.29f, 0.28f);
        b.quad(Vec3(mn.x, mx.y + 1.01f, mx.z), Vec3(mx.x, mx.y + 1.01f, mx.z), Vec3(mx.x, mx.y + 1.01f, mn.z), Vec3(mn.x, mx.y + 1.01f, mn.z));
        rooftopClutter(b, bd, mx.y + 1.0f);
        if (hash01(bd.seed + 17) < 0.12f) sidewalkShed(b, face);
        break;
    }
    case STYLE_PRECINCT: {
        // Pale stone station house with a rusticated base
        b.colorf(0.55f, 0.52f, 0.47f, MAT_WINDOWS);
        groundBand(b, w, bd, mn, 4.5f);
        b.colorf(0.70f, 0.66f, 0.58f, MAT_WINDOWS);
        b.box(Vec3(mn.x, 4.5f, mn.z), mx, false, false, true);
        b.colorf(0.62f, 0.59f, 0.53f);
        for (float y = 0.9f; y < 4.4f; y += 0.9f) b.box(Vec3(mn.x - 0.06f, y, mn.z - 0.06f), Vec3(mx.x + 0.06f, y + 0.08f, mx.z + 0.06f), false);
        b.colorf(0.55f, 0.52f, 0.47f);
        b.box(Vec3(mn.x - 0.4f, mx.y - 0.6f, mn.z - 0.4f), Vec3(mx.x + 0.4f, mx.y + 0.4f, mx.z + 0.4f));
        float cx = (mn.x + mx.x) * 0.5f;
        // Stone surround around the (real) entrance and a low landing in front of it
        b.colorf(0.62f, 0.59f, 0.53f);
        b.box(Vec3(cx - 1.6f, 0.15f, mn.z - 0.25f), Vec3(cx - 1.0f, 3.1f, mn.z), false);
        b.box(Vec3(cx + 1.0f, 0.15f, mn.z - 0.25f), Vec3(cx + 1.6f, 3.1f, mn.z), false);
        b.box(Vec3(cx - 1.6f, 2.4f, mn.z - 0.25f), Vec3(cx + 1.6f, 3.1f, mn.z), true);
        b.colorf(0.6f, 0.6f, 0.58f);
        b.box(Vec3(cx - 3.5f, 0.15f, mn.z - 1.6f), Vec3(cx + 3.5f, 0.17f, mn.z));
        for (int s = -1; s <= 1; s += 2) {
            b.colorf(0.1f, 0.1f, 0.1f);
            b.cylinder(Vec3(cx + s * 2.8f, 0.15f, mn.z - 0.5f), 0.07f, 2.4f, 6);
            b.color(60, 255, 100, MAT_GLOW);
            b.sphere(Vec3(cx + s * 2.8f, 2.75f, mn.z - 0.5f), 0.28f, 8, 5, 1.0f);
        }
        // Tall lobby windows either side of the door (blinds drawn, the lobby lights glowing through)
        for (int sd = -1; sd <= 1; sd += 2)
            for (int k = 0; k < 4; ++k) {
                float wx = cx + sd * (4.0f + k * 2.4f), x0 = wx - 0.7f, x1 = wx + 0.7f;
                b.colorf(0.62f, 0.59f, 0.53f);
                b.box(Vec3(x0 - 0.18f, 0.75f, mn.z - 0.12f), Vec3(x1 + 0.18f, 0.9f, mn.z), true);    // sill
                b.box(Vec3(x0 - 0.18f, 3.1f, mn.z - 0.12f), Vec3(x1 + 0.18f, 3.3f, mn.z), true);     // lintel
                b.color(225, 200, 150, MAT_GLOW);
                b.quad(Vec3(x1, 0.9f, mn.z - 0.03f), Vec3(x0, 0.9f, mn.z - 0.03f), Vec3(x0, 3.1f, mn.z - 0.03f), Vec3(x1, 3.1f, mn.z - 0.03f));
                b.color(120, 108, 90);
                for (float yy = 1.0f; yy < 3.05f; yy += 0.12f)
                    b.quad(Vec3(x1, yy, mn.z - 0.035f), Vec3(x0, yy, mn.z - 0.035f), Vec3(x0, yy + 0.025f, mn.z - 0.035f), Vec3(x1, yy + 0.025f, mn.z - 0.035f));
                b.color(30, 32, 34);
                b.box(Vec3(wx - 0.03f, 0.9f, mn.z - 0.06f), Vec3(wx + 0.03f, 3.1f, mn.z - 0.02f), false);
                b.box(Vec3(x0, 2.2f, mn.z - 0.06f), Vec3(x1, 2.26f, mn.z - 0.02f), false);
                b.box(Vec3(x0 - 0.04f, 0.9f, mn.z - 0.06f), Vec3(x0, 3.1f, mn.z - 0.02f), false);
                b.box(Vec3(x1, 0.9f, mn.z - 0.06f), Vec3(x1 + 0.04f, 3.1f, mn.z - 0.02f), false);
            }
        // The side facing the lot: the roll-call room's lit windows, then the cell block's
        // small barred windows high up
        for (int k = 0; k < 6; ++k) {
            float wz = mn.z + 5.0f + k * 3.2f;
            bool cells = k >= 3;
            float y0 = cells ? 2.3f : 1.0f, y1 = cells ? 3.0f : 3.0f, hw = cells ? 0.5f : 0.75f;
            b.colorf(0.62f, 0.59f, 0.53f);
            b.box(Vec3(mn.x - 0.12f, y0 - 0.15f, wz - hw - 0.15f), Vec3(mn.x, y0, wz + hw + 0.15f), true);
            if (cells) b.color(150, 150, 140, MAT_GLOW); else b.color(235, 215, 165, MAT_GLOW);
            b.quad(Vec3(mn.x - 0.03f, y0, wz - hw), Vec3(mn.x - 0.03f, y0, wz + hw), Vec3(mn.x - 0.03f, y1, wz + hw), Vec3(mn.x - 0.03f, y1, wz - hw));
            b.color(28, 30, 32, MAT_CHROME);
            if (cells) {
                for (float z = wz - hw + 0.1f; z < wz + hw; z += 0.14f) b.cylinder(Vec3(mn.x - 0.08f, y0, z), 0.015f, y1 - y0, 4, false);
                b.box(Vec3(mn.x - 0.1f, y0 + (y1 - y0) * 0.5f, wz - hw), Vec3(mn.x - 0.06f, y0 + (y1 - y0) * 0.5f + 0.04f, wz + hw), false);
            } else {
                b.box(Vec3(mn.x - 0.06f, y0, wz - 0.03f), Vec3(mn.x - 0.02f, y1, wz + 0.03f), false);
                b.box(Vec3(mn.x - 0.06f, 2.2f, wz - hw), Vec3(mn.x - 0.02f, 2.26f, wz + hw), false);
            }
        }
        b.color(30, 60, 150);
        b.box(Vec3(cx - 7.0f, 4.0f, mn.z - 0.25f), Vec3(cx + 7.0f, 5.2f, mn.z), false);
        b.color(235, 235, 240, MAT_GLOW);
        b.box(Vec3(cx - 5.0f, 4.35f, mn.z - 0.3f), Vec3(cx + 5.0f, 4.85f, mn.z - 0.25f), false);
        b.colorf(0.8f, 0.8f, 0.82f, MAT_CHROME);
        b.cylinder(Vec3(mn.x + 3.0f, mx.y + 0.4f, mn.z + 3.0f), 0.08f, 8.0f, 6);
        b.color(200, 30, 40);
        b.box(Vec3(mn.x + 3.08f, mx.y + 6.4f, mn.z + 3.0f), Vec3(mn.x + 5.2f, mx.y + 8.0f, mn.z + 3.04f));
        b.colorf(0.30f, 0.29f, 0.28f);
        b.quad(Vec3(mn.x - 0.4f, mx.y + 0.41f, mx.z + 0.4f), Vec3(mx.x + 0.4f, mx.y + 0.41f, mx.z + 0.4f),
               Vec3(mx.x + 0.4f, mx.y + 0.41f, mn.z - 0.4f), Vec3(mn.x - 0.4f, mx.y + 0.41f, mn.z - 0.4f));
        rooftopClutter(b, bd, mx.y + 0.4f);
        break;
    }
    }
}

// Chunks are centered on intersections: chunk (a, s) reaches halfway to the neighbouring
// avenues and streets (the river column's chunks reach to the middle of the water).
static int chunkIndexFor(const World& w, const Vec2& p) {
    int cx = w.avenueIndexAt(p.x);
    int cz = (int)floorf((p.z + World::STREET_SPACING * 0.5f) / World::STREET_SPACING);
    if (cz < 0) cz = 0;
    if (cz >= World::STREETS) cz = World::STREETS - 1;
    return cz * World::AVENUES + cx;
}

void chunkRect(const World& w, int a, int s, float* x0, float* z0, float* x1, float* z1) {
    const float pad = 700.0f;   // the edge chunks reach out over the outskirts
    *x0 = a == 0 ? w.minX() - pad : (w.avenueX(a - 1) + w.avenueX(a)) * 0.5f;
    *x1 = a == World::AVENUES - 1 ? w.maxX() + pad : (w.avenueX(a) + w.avenueX(a + 1)) * 0.5f;
    *z0 = s == 0 ? w.minZ() - pad : w.streetZ(s) - World::STREET_SPACING * 0.5f;
    *z1 = s == World::STREETS - 1 ? w.maxZ() + pad : w.streetZ(s) + World::STREET_SPACING * 0.5f;
}

// Flat rectangle (x0,z0)-(x1,z1) at height y, clipped to the chunk rectangle c[4]. UVs are meters.
static void clippedTop(MeshBuilder& b, float x0, float z0, float x1, float z1, float y, const float* c) {
    x0 = maxf(x0, c[0]); z0 = maxf(z0, c[1]); x1 = minf(x1, c[2]); z1 = minf(z1, c[3]);
    if (x1 - x0 < 0.01f || z1 - z0 < 0.01f) return;
    b.quad(Vec3(x0, y, z1), Vec3(x1, y, z1), Vec3(x1, y, z0), Vec3(x0, y, z0), x0, z1, x1, z0);
}

// Road arms leaving intersection (a, s): 0 east, 1 west, 2 north (+z), 3 south.
static bool armExists(const World& w, int a, int s, int dir) {
    Node n = {a, s}, m = n;
    if (dir == 0) m.a++; else if (dir == 1) m.a--; else if (dir == 2) m.s++; else m.s--;
    return w.linkExists(n, m);
}

// How far the ground part of an arm reaches: the bridge's arms stop at the river's edge.
static float armLength(const World& w, int a, int s, int dir, const float* c) {
    float cx = w.avenueX(a), cz = w.streetZ(s);
    float shore = World::ROAD_HALF + World::SIDEWALK + 2.0f;
    if (dir == 0) return (a == World::RIVER_COL ? minf(c[2], cx + shore) : c[2]) - cx;
    if (dir == 1) return cx - (a == World::RIVER_COL + 1 ? maxf(c[0], cx - shore) : c[0]);
    if (dir == 2) return c[3] - cz;
    return cz - c[1];
}

// Ground, roads and markings belonging to the chunk around intersection (a, s).
static void buildChunkGround(MeshBuilder& b, const World& w, int a, int s) {
    const float R = World::ROAD_HALF;
    float cx = w.avenueX(a), cz = w.streetZ(s);
    float c[4];
    chunkRect(w, a, s, &c[0], &c[1], &c[2], &c[3]);
    Node node = {a, s};
    bool here = w.validNode(node);
    b.color(78, 78, 82, MAT_ASPHALT);
    // Under city blocks the asphalt fills the whole quarter (the sidewalk slab sits on top).
    for (int q = 0; q < 4; ++q) {
        int ba = a - ((q & 1) ? 0 : 1), bs = s - ((q & 2) ? 0 : 1);
        if (!w.walkableBlock(ba, bs) && !(ba == w.parkBlockA && bs == w.parkBlockS)) continue;
        float qx0 = (q & 1) ? cx : c[0], qx1 = (q & 1) ? c[2] : cx;
        float qz0 = (q & 2) ? cz : c[1], qz1 = (q & 2) ? c[3] : cz;
        clippedTop(b, qx0, qz0, qx1, qz1, 0.0f, c);
    }
    // Everywhere else only the roads themselves
    if (here) clippedTop(b, cx - R, cz - R, cx + R, cz + R, 0.0f, c);
    bool arm[4];
    float len[4];
    for (int d = 0; d < 4; ++d) {
        arm[d] = here && armExists(w, a, s, d);
        len[d] = arm[d] ? armLength(w, a, s, d, c) : 0.0f;
    }
    if (arm[0]) clippedTop(b, cx + R, cz - R, cx + len[0], cz + R, 0.0f, c);
    if (arm[1]) clippedTop(b, cx - len[1], cz - R, cx - R, cz + R, 0.0f, c);
    if (arm[2]) clippedTop(b, cx - R, cz + R, cx + R, cz + len[2], 0.0f, c);
    if (arm[3]) clippedTop(b, cx - R, cz - len[3], cx + R, cz - R, 0.0f, c);
    if (!here) return;

    // Double yellow center lines, stopping before the crosswalks.
    b.color(225, 185, 40);
    float stop = R + 3.2f;
    for (int side = -1; side <= 1; side += 2) {
        float lx = cx + side * 0.16f, lz = cz + side * 0.16f;
        if (arm[3] && len[3] > stop) b.quad(Vec3(lx - 0.06f, 0.02f, cz - stop), Vec3(lx + 0.06f, 0.02f, cz - stop),
                                            Vec3(lx + 0.06f, 0.02f, cz - len[3]), Vec3(lx - 0.06f, 0.02f, cz - len[3]));
        if (arm[2] && len[2] > stop) b.quad(Vec3(lx - 0.06f, 0.02f, cz + len[2]), Vec3(lx + 0.06f, 0.02f, cz + len[2]),
                                            Vec3(lx + 0.06f, 0.02f, cz + stop), Vec3(lx - 0.06f, 0.02f, cz + stop));
        if (arm[1] && len[1] > stop) b.quad(Vec3(cx - len[1], 0.02f, lz + 0.06f), Vec3(cx - stop, 0.02f, lz + 0.06f),
                                            Vec3(cx - stop, 0.02f, lz - 0.06f), Vec3(cx - len[1], 0.02f, lz - 0.06f));
        if (arm[0] && len[0] > stop) b.quad(Vec3(cx + stop, 0.02f, lz + 0.06f), Vec3(cx + len[0], 0.02f, lz + 0.06f),
                                            Vec3(cx + len[0], 0.02f, lz - 0.06f), Vec3(cx + stop, 0.02f, lz - 0.06f));
    }
    // Crosswalk stripes on every approach
    b.color(225, 225, 220);
    for (int dir = 0; dir < 4; ++dir) {
        int armDir = dir == 0 ? 3 : dir == 1 ? 2 : dir == 2 ? 1 : 0;
        if (!arm[armDir] || len[armDir] < R + 3.0f) continue;
        bool ns = dir < 2;
        float sgn = (dir % 2) ? 1.0f : -1.0f;
        for (float t = -R + 0.6f; t < R - 0.4f; t += 1.1f) {
            if (ns) {
                float zA = cz + sgn * (R + 0.5f), zB = cz + sgn * (R + 2.9f);
                float za = minf(zA, zB), zb = maxf(zA, zB);
                b.quad(Vec3(cx + t, 0.02f, zb), Vec3(cx + t + 0.55f, 0.02f, zb), Vec3(cx + t + 0.55f, 0.02f, za), Vec3(cx + t, 0.02f, za));
            } else {
                float xA = cx + sgn * (R + 0.5f), xB = cx + sgn * (R + 2.9f);
                float xa = minf(xA, xB), xb = maxf(xA, xB);
                b.quad(Vec3(xa, 0.02f, cz + t + 0.55f), Vec3(xb, 0.02f, cz + t + 0.55f), Vec3(xb, 0.02f, cz + t), Vec3(xa, 0.02f, cz + t));
            }
        }
    }
}

// ---- Central Park, inside one chunk: grass, the sidewalk around it, the stone wall,
// the lake, the loop drive and the rocks.
static void parkRects(const World& w, float r[2][4]) {
    const float R = World::ROAD_HALF;
    float x0 = w.avenueX(World::PARK_A0) + R, x1 = w.avenueX(World::PARK_A1) - R;
    float tz = w.streetZ(World::TRANSVERSE_S);
    r[0][0] = x0; r[0][1] = w.streetZ(World::PARK_S0) + R; r[0][2] = x1; r[0][3] = tz - R;
    r[1][0] = x0; r[1][1] = tz + R; r[1][2] = x1; r[1][3] = w.streetZ(World::PARK_S1) - R;
}

static void buildParkPiece(MeshBuilder& b, const World& w, int a, int s, bool lod) {
    float c[4];
    chunkRect(w, a, s, &c[0], &c[1], &c[2], &c[3]);
    float r[2][4];
    parkRects(w, r);
    const float S = World::SIDEWALK, top = 0.15f;
    for (int k = 0; k < 2; ++k) {
        const float* p = r[k];
        if (p[2] < c[0] || p[0] > c[2] || p[3] < c[1] || p[1] > c[3]) continue;
        b.color(150, 148, 142, MAT_SIDEWALK);
        clippedTop(b, p[0], p[1], p[2], p[1] + S, top, c);
        clippedTop(b, p[0], p[3] - S, p[2], p[3], top, c);
        clippedTop(b, p[0], p[1] + S, p[0] + S, p[3] - S, top, c);
        clippedTop(b, p[2] - S, p[1] + S, p[2], p[3] - S, top, c);
        b.color(62, 96, 44);
        clippedTop(b, p[0] + S, p[1] + S, p[2] - S, p[3] - S, top + 0.01f, c);
        if (lod) continue;
        // Curb faces
        b.color(120, 118, 114);
        if (p[1] >= c[1] && p[1] <= c[3]) { float xa = maxf(p[0], c[0]), xb = minf(p[2], c[2]);
            if (xb > xa) b.quad(Vec3(xb, 0, p[1]), Vec3(xa, 0, p[1]), Vec3(xa, top, p[1]), Vec3(xb, top, p[1])); }
        if (p[3] >= c[1] && p[3] <= c[3]) { float xa = maxf(p[0], c[0]), xb = minf(p[2], c[2]);
            if (xb > xa) b.quad(Vec3(xa, 0, p[3]), Vec3(xb, 0, p[3]), Vec3(xb, top, p[3]), Vec3(xa, top, p[3])); }
        if (p[0] >= c[0] && p[0] <= c[2]) { float za = maxf(p[1], c[1]), zb = minf(p[3], c[3]);
            if (zb > za) b.quad(Vec3(p[0], 0, za), Vec3(p[0], 0, zb), Vec3(p[0], top, zb), Vec3(p[0], top, za)); }
        if (p[2] >= c[0] && p[2] <= c[2]) { float za = maxf(p[1], c[1]), zb = minf(p[3], c[3]);
            if (zb > za) b.quad(Vec3(p[2], 0, zb), Vec3(p[2], 0, za), Vec3(p[2], top, za), Vec3(p[2], top, zb)); }
    }
    // The lake (in the chunk holding its center)
    Vec2 lc = w.lakeCenter;
    if (lc.x >= c[0] && lc.x < c[2] && lc.z >= c[1] && lc.z < c[3]) {
        const int N = lod ? 12 : 28;
        Vec3 cen(lc.x, top + 0.02f, lc.z);
        for (int i = 0; i < N; ++i) {
            float t0 = TWO_PI * i / N, t1 = TWO_PI * (i + 1) / N;
            float w0 = 1.0f + 0.08f * sinf(t0 * 3.0f), w1 = 1.0f + 0.08f * sinf(t1 * 3.0f);
            Vec3 p0(lc.x + cosf(t0) * w.lakeRx * w0, top + 0.02f, lc.z + sinf(t0) * w.lakeRz * w0);
            Vec3 p1(lc.x + cosf(t1) * w.lakeRx * w1, top + 0.02f, lc.z + sinf(t1) * w.lakeRz * w1);
            b.color(36, 58, 62, MAT_WATER);
            b.tri(cen, p1, p0);
            if (lod) continue;
            // Stone edging
            Vec3 q0 = cen + (p0 - cen) * 1.015f, q1 = cen + (p1 - cen) * 1.015f;
            q0.y = q1.y = top + 0.12f;
            b.color(128, 122, 110);
            b.quad(p0, p1, q1, q0);
        }
    }
    if (lod) return;
    // Loop drive and paths: asphalt ribbons, each segment in the chunk holding its midpoint
    for (int i = 0; i < World::DRIVE_POINTS; ++i) {
        Vec2 p0 = w.parkDrive[i], p1 = w.parkDrive[(i + 1) % World::DRIVE_POINTS];
        Vec2 mid = (p0 + p1) * 0.5f;
        if (mid.x < c[0] || mid.x >= c[2] || mid.z < c[1] || mid.z >= c[3]) continue;
        Vec2 pm = w.parkDrive[(i + World::DRIVE_POINTS - 1) % World::DRIVE_POINTS], p2 = w.parkDrive[(i + 2) % World::DRIVE_POINTS];
        Vec2 n0 = (p1 - pm).normalized().right(), n1 = (p2 - p0).normalized().right();
        const float hw = 4.0f, y = top + 0.03f;
        b.color(84, 84, 86, MAT_ASPHALT);
        Vec2 a0 = p0 - n0 * hw, b0 = p0 + n0 * hw, a1 = p1 - n1 * hw, b1 = p1 + n1 * hw;
        Vec3 A0(a0.x, y, a0.z), B0(b0.x, y, b0.z), A1(a1.x, y, a1.z), B1(b1.x, y, b1.z);
        Vec3 nrm = (A1 - A0).cross(B0 - A0);
        if (nrm.y > 0) b.quad(A0, A1, B1, B0); else b.quad(A0, B0, B1, A1);
    }
    // Footpaths (gravel)
    for (int i = 0; i < w.pathCount; ++i) {
        Vec2 a = w.paths[i].a, e = w.paths[i].b;
        Vec2 mid = (a + e) * 0.5f;
        if (mid.x < c[0] || mid.x >= c[2] || mid.z < c[1] || mid.z >= c[3]) continue;
        Vec2 sd = (e - a).normalized().right() * 1.6f, d = (e - a).normalized() * 1.6f;
        a = a - d; e = e + d;   // overlap at the bends
        const float y = top + 0.025f;
        b.color(138, 128, 110);
        Vec3 A0(a.x - sd.x, y, a.z - sd.z), A1(a.x + sd.x, y, a.z + sd.z), B0(e.x - sd.x, y, e.z - sd.z), B1(e.x + sd.x, y, e.z + sd.z);
        Vec3 nrm = (B0 - A0).cross(A1 - A0);
        if (nrm.y > 0) b.quad(A0, B0, B1, A1); else b.quad(A0, A1, B1, B0);
    }
    // Benches: wooden slats on cast-iron legs
    for (int i = 0; i < w.benchCount; ++i) {
        const World::Bench& bn = w.benches[i];
        if (bn.pos.x < c[0] || bn.pos.x >= c[2] || bn.pos.z < c[1] || bn.pos.z >= c[3]) continue;
        Vec2 f = headingDir(bn.heading), r = f.right();
        Vec3 o(bn.pos.x, top, bn.pos.z), F(f.x, 0, f.z), Rr(r.x, 0, r.z);
        b.color(24, 30, 26);
        for (int k = -1; k <= 1; k += 2) {
            Vec3 leg = o + Rr * (k * 0.8f);
            b.beam(leg + F * 0.2f, leg + F * 0.2f + Vec3(0, 0.45f, 0), 0.06f);
            b.beam(leg - F * 0.2f, leg - F * 0.25f + Vec3(0, 0.85f, 0), 0.06f);
        }
        b.color(118, 82, 50);
        for (int k = 0; k < 3; ++k) {
            Vec3 sc = o + F * (0.18f - k * 0.13f) + Vec3(0, 0.46f, 0);
            b.beam(sc - Rr * 0.95f, sc + Rr * 0.95f, 0.05f);
        }
        for (int k = 0; k < 2; ++k) {
            Vec3 bc = o - F * (0.24f + k * 0.02f) + Vec3(0, 0.62f + k * 0.16f, 0);
            b.beam(bc - Rr * 0.95f, bc + Rr * 0.95f, 0.05f);
        }
    }
    // The stone wall around the park
    for (int i = w.parkWallStart; i < w.parkWallEnd; ++i) {
        const Solid& sd = w.solids[i];
        float mx = (sd.minX + sd.maxX) * 0.5f, mz = (sd.minZ + sd.maxZ) * 0.5f;
        if (mx < c[0] || mx >= c[2] || mz < c[1] || mz >= c[3]) continue;
        b.color(118, 112, 100);
        b.box(Vec3(sd.minX, top, sd.minZ), Vec3(sd.maxX, top + 0.85f, sd.maxZ), true);
        b.color(140, 134, 122);
        b.box(Vec3(sd.minX - 0.08f, top + 0.85f, sd.minZ - 0.08f), Vec3(sd.maxX + 0.08f, top + 0.95f, sd.maxZ + 0.08f), true);
    }
    // Rock outcrops (Manhattan schist)
    for (int i = 0; i < w.rockCount; ++i) {
        const World::Rock& rk = w.rocks[i];
        if (rk.pos.x < c[0] || rk.pos.x >= c[2] || rk.pos.z < c[1] || rk.pos.z >= c[3]) continue;
        float g = 0.38f + hash01(rk.seed) * 0.12f;
        b.colorf(g, g * 0.98f, g * 0.94f);
        int start = b.mark();
        b.sphere(Vec3(rk.pos.x, top - rk.height * 0.25f, rk.pos.z), rk.radius, 9, 5, rk.height / rk.radius);
        b.sphere(Vec3(rk.pos.x + rk.radius * 0.5f, top - rk.height * 0.3f, rk.pos.z - rk.radius * 0.3f), rk.radius * 0.6f, 7, 4, rk.height * 0.8f / rk.radius);
        b.smoothFrom(start, 70.0f);
    }
}

// ---- Sign lettering from the HUD font: each glyph is sampled on a coarse grid and every
// horizontal run of "ink" becomes one quad. 'origin' is the bottom-left of the first letter,
// 'along' the reading direction (unit), letters 'height' meters tall. Returns the text width.
float signTextWidth(const char* text, float height) {
    float px = height / font::CELL_H, w = 0;
    for (const char* c = text; *c; ++c) { int i = (unsigned char)*c - 32; if (i >= 0 && i < 96) w += font::advance[i] * px; }
    return w;
}
void signText(MeshBuilder& b, Vec3 origin, Vec3 along, float height, const char* text) {
    const int G = 2;                                  // sample every 2 font pixels
    float px = height / font::CELL_H;
    Vec3 up(0, 1, 0);
    for (const char* c = text; *c; ++c) {
        int idx = (unsigned char)*c - 32;
        if (idx < 0 || idx >= 96) continue;
        int cx = (idx % font::COLS) * font::CELL_W, cy = (idx / font::COLS) * font::CELL_H;
        for (int gy = 0; gy < font::CELL_H; gy += G) {
            int run = -1;
            for (int gx = 0; gx <= font::CELL_W; gx += G) {
                bool ink = false;
                if (gx < font::CELL_W) {
                    int sum = 0;
                    for (int yy = 0; yy < G; ++yy) for (int xx = 0; xx < G; ++xx) sum += font::alpha[(cy + gy + yy) * font::ATLAS + cx + gx + xx];
                    ink = sum > 110 * G * G;
                }
                if (ink && run < 0) run = gx;
                if (!ink && run >= 0) {
                    float x0 = run * px, x1 = gx * px, y1 = (font::CELL_H - gy) * px, y0 = y1 - G * px;
                    Vec3 a = origin + along * x0 + up * y0, bb = origin + along * x1 + up * y0;
                    b.quad(a, bb, bb + up * (y1 - y0), a + up * (y1 - y0));
                    run = -1;
                }
            }
        }
        origin = origin + along * (font::advance[idx] * px);
    }
}

// A green guide sign: panel with a white border and up to two lines of text, facing -along x right.
// 'left' is the panel's bottom-left corner as seen by the driver, 'along' runs to the driver's right.
static void guideSign(MeshBuilder& b, Vec3 left, Vec3 along, float width, float height, const char* line1, const char* line2, bool lod) {
    Vec3 up(0, 1, 0), back = Vec3(along.z, 0, -along.x);   // away from the driver
    Vec3 a = left, c = left + along * width + up * height;
    b.color(26, 128, 76);
    Vec3 mn(minf(a.x, c.x), a.y, minf(a.z, c.z)), mx(maxf(a.x, c.x), c.y, maxf(a.z, c.z));
    mn = mn + Vec3(minf(back.x * 0.1f, 0.0f), 0, minf(back.z * 0.1f, 0.0f));
    mx = mx + Vec3(maxf(back.x * 0.1f, 0.0f), 0, maxf(back.z * 0.1f, 0.0f));
    b.box(mn, mx, true, true);
    if (lod) return;
    Vec3 face = left - back * 0.01f;
    // White retroreflective border and lettering (MAT_GLOW: reads under headlights at night)
    b.color(236, 238, 232, MAT_GLOW);
    const float bw = 0.07f, in = 0.1f;
    Vec3 p0 = face + along * in + up * in;
    float W = width - 2 * in, H = height - 2 * in;
    b.quad(p0, p0 + along * W, p0 + along * W + up * bw, p0 + up * bw);
    b.quad(p0 + up * (H - bw), p0 + along * W + up * (H - bw), p0 + along * W + up * H, p0 + up * H);
    b.quad(p0, p0 + along * bw, p0 + along * bw + up * H, p0 + up * H);
    b.quad(p0 + along * (W - bw), p0 + along * W, p0 + along * W + up * H, p0 + along * (W - bw) + up * H);
    const char* lines[2] = {line1, line2};
    int n = line2 ? 2 : 1;
    float th = minf(0.85f, (height - 0.35f) / (n * 0.98f));
    for (int k = 0; k < n; ++k) {
        float tw = signTextWidth(lines[k], th);
        if (tw > width - 0.4f) { th *= (width - 0.4f) / tw; tw = signTextWidth(lines[k], th); }
        float y = height * 0.5f + (n == 2 ? (k == 0 ? -0.02f : -th * 0.98f) : -th * 0.5f) - th * 0.05f;
        signText(b, face - back * 0.005f + along * ((width - tw) * 0.5f) + up * y, along, th, lines[k]);
    }
}

// Sign gantry over the road at a bridge end: two posts, a truss beam, a sign over each lane
// direction's half and a pair of lamps lighting the panel from below.
static void buildGantry(MeshBuilder& b, const World& w, float x, float bz, bool facingWest,
                        const char* l1, const char* l2, const float* c, bool lod) {
    if (x < c[0] || x >= c[2] || bz < c[1] || bz >= c[3]) return;
    const float H = World::BRIDGE_HALF;
    float y = w.groundHeight(Vec2(x, bz));
    float topY = y + 6.6f;
    b.color(118, 122, 124);
    for (int side = -1; side <= 1; side += 2) {
        float z = bz + side * (H - 0.35f);
        b.box(Vec3(x - 0.22f, y + 0.15f, z - 0.22f), Vec3(x + 0.22f, topY + 0.6f, z + 0.22f), true, false);
        b.box(Vec3(x - 0.5f, y + 0.15f, z - 0.5f), Vec3(x + 0.5f, y + 0.5f, z + 0.5f));   // footing
    }
    // Box truss beam across the road
    for (int k = 0; k < 2; ++k) {
        float yy = topY + k * 0.6f;
        b.beam(Vec3(x - 0.3f, yy, bz - H + 0.35f), Vec3(x - 0.3f, yy, bz + H - 0.35f), 0.1f);
        b.beam(Vec3(x + 0.3f, yy, bz - H + 0.35f), Vec3(x + 0.3f, yy, bz + H - 0.35f), 0.1f);
    }
    if (!lod)
        for (float z = bz - H + 0.9f; z < bz + H - 0.6f; z += 1.2f) {
            b.beam(Vec3(x - 0.3f, topY, z), Vec3(x - 0.3f, topY + 0.6f, z + 0.6f), 0.05f);
            b.beam(Vec3(x + 0.3f, topY, z), Vec3(x + 0.3f, topY + 0.6f, z + 0.6f), 0.05f);
        }
    // The sign over the lanes heading toward it (right-hand traffic)
    float sx = facingWest ? x - 0.45f : x + 0.45f;
    Vec3 along = facingWest ? Vec3(0, 0, 1) : Vec3(0, 0, -1);
    float z0 = facingWest ? bz - 0.3f : bz + 0.3f;
    guideSign(b, Vec3(sx, topY - 1.0f, z0), along, 6.6f, 2.3f, l1, l2, lod);
    if (lod) return;
    // Sign lights on short arms under the panel
    for (int k = 0; k < 2; ++k) {
        Vec3 p = Vec3(sx, topY - 1.15f, z0) + along * (1.8f + k * 3.0f) + Vec3(facingWest ? -0.5f : 0.5f, 0, 0);
        b.color(60, 62, 64);
        b.beam(Vec3(sx, topY - 1.0f, p.z), p, 0.04f);
        b.color(255, 240, 210, MAT_HEADLIGHT);
        b.box(p - Vec3(0.18f, 0.06f, 0.18f), p + Vec3(0.18f, 0.02f, 0.18f));
    }
}

// ---- The East River waterfront: promenades with railings on every shore.
// A seawall face plus railing along one strip, skipping the bridge mouths (on the x-facing walls).
static void seawallX(MeshBuilder& b, const World& w, float x, float z0, float z1, float top, int dir) {
    float bz[2] = {w.streetZ(World::BRIDGE_S), w.streetZ(World::BRIDGE2_S)}, bh = World::BRIDGE_HALF;
    // Split [z0,z1] around both bridge mouths
    float za[3] = {z0, bz[0] + bh, bz[1] + bh}, zb[3] = {bz[0] - bh, bz[1] - bh, z1};
    for (int k = 0; k < 3; ++k) {
        float lo = maxf(za[k], z0), hi = minf(zb[k], z1);
        if (hi <= lo) continue;
        b.color(104, 100, 92);
        if (dir > 0) b.quad(Vec3(x, -0.6f, hi), Vec3(x, -0.6f, lo), Vec3(x, top, lo), Vec3(x, top, hi));
        else b.quad(Vec3(x, -0.6f, lo), Vec3(x, -0.6f, hi), Vec3(x, top, hi), Vec3(x, top, lo));
        b.color(30, 34, 32);
        float rx = x - dir * 0.3f;
        b.box(Vec3(rx - 0.05f, top, lo), Vec3(rx + 0.05f, top + 1.05f, hi), true);
        for (float z = lo + 1.0f; z < hi; z += 3.0f) b.box(Vec3(rx - 0.08f, top, z), Vec3(rx + 0.08f, top + 1.1f, z + 0.12f), true);
    }
}

static void buildWaterfront(MeshBuilder& b, const World& w, int a, int s, bool lod) {
    float c[4];
    chunkRect(w, a, s, &c[0], &c[1], &c[2], &c[3]);
    const float R = World::ROAD_HALF, S = World::SIDEWALK, top = 0.15f;
    const float edge = R + S + 2.0f;
    float mx = w.avenueX(World::RIVER_COL), bx = w.avenueX(World::RIVER_COL + 1);
    // Promenade strips: x0, z0, x1, z1 and which side the water is on (0 +x, 1 -x, 2 +z, 3 -z)
    struct Strip { float x0, z0, x1, z1; int water; } strips[7];
    int n = 0;
    strips[n++] = {mx + R, w.minZ() - 700.0f, mx + edge, w.maxZ() + 700.0f, 0};         // Manhattan east side
    const int bs0[2] = {World::BORO_S0, World::NORTH_S0}, bs1[2] = {World::BORO_S1, World::NORTH_S1};
    for (int k = 0; k < 2; ++k) {
        float z0 = w.streetZ(bs0[k]), z1 = w.streetZ(bs1[k]);
        strips[n++] = {bx - edge, z0 - edge, bx - R, z1 + edge, 1};                        // west side
        strips[n++] = {bx - edge, z0 - edge, w.maxX() + 700.0f, z0 - R, 3};                // south shore
        strips[n++] = {bx - edge, z1 + R, w.maxX() + 700.0f, z1 + edge, 2};                // north shore
    }
    for (int i = 0; i < n; ++i) {
        const Strip& st = strips[i];
        b.color(150, 148, 142, MAT_SIDEWALK);
        clippedTop(b, st.x0, st.z0, st.x1, st.z1, top, c);
        if (lod) continue;
        // Seawall face down to the water and an iron railing along the edge
        float x0 = maxf(st.x0, c[0]), x1 = minf(st.x1, c[2]), z0 = maxf(st.z0, c[1]), z1 = minf(st.z1, c[3]);
        if (x1 <= x0 || z1 <= z0) continue;
        if (st.water == 0) {
            if (st.x1 >= c[0] && st.x1 < c[2]) seawallX(b, w, st.x1, z0, z1, top, 1);
        } else if (st.water == 1) {
            if (st.x0 >= c[0] && st.x0 < c[2]) seawallX(b, w, st.x0, z0, z1, top, -1);
        } else if (st.water == 3) {
            b.color(104, 100, 92);
            b.quad(Vec3(x0, -0.6f, st.z0), Vec3(x1, -0.6f, st.z0), Vec3(x1, top, st.z0), Vec3(x0, top, st.z0));
            b.color(30, 34, 32);
            b.box(Vec3(x0, top, st.z0 + 0.25f), Vec3(x1, top + 1.05f, st.z0 + 0.35f), true);
        } else {
            b.color(104, 100, 92);
            b.quad(Vec3(x1, -0.6f, st.z1), Vec3(x0, -0.6f, st.z1), Vec3(x0, top, st.z1), Vec3(x1, top, st.z1));
            b.color(30, 34, 32);
            b.box(Vec3(x0, top, st.z1 - 0.35f), Vec3(x1, top + 1.05f, st.z1 - 0.25f), true);
        }
    }
}

static void buildTruss(MeshBuilder& b, const World& w, float bz, float xa, float xb, const float* c, bool lod);

// ---- The two East River bridges. Kingsbridge: a steel deck on stone towers with cables.
// The Northport Bridge: the same deck inside a riveted steel truss.
static void buildBridge(MeshBuilder& b, const World& w, int a, int s, bool lod, int which) {
    float c[4];
    chunkRect(w, a, s, &c[0], &c[1], &c[2], &c[3]);
    const float R = World::ROAD_HALF, H = World::BRIDGE_HALF;
    float bz = w.streetZ(which == 1 ? World::BRIDGE_S : World::BRIDGE2_S);
    if (bz < c[1] || bz >= c[3]) return;
    float edge = R + World::SIDEWALK + 2.0f;
    float xa = w.avenueX(World::RIVER_COL) + edge, xb = w.avenueX(World::RIVER_COL + 1) - edge;
    const float step = lod ? 40.0f : 10.0f;
    for (float x = xa; x < xb - 0.01f; x += step) {
        float x1 = minf(x + step, xb);
        float mid = (x + x1) * 0.5f;
        if (mid < c[0] || mid >= c[2]) continue;
        float y0 = w.groundHeight(Vec2(x, bz)), y1 = w.groundHeight(Vec2(x1, bz));
        // Road deck
        b.color(78, 78, 82, MAT_ASPHALT);
        b.quad(Vec3(x, y0, bz + R), Vec3(x1, y1, bz + R), Vec3(x1, y1, bz - R), Vec3(x, y0, bz - R), x, bz + R, x1, bz - R);
        // Walkways a step up on both sides
        b.color(140, 138, 132, MAT_SIDEWALK);
        b.quad(Vec3(x, y0 + 0.15f, bz + H), Vec3(x1, y1 + 0.15f, bz + H), Vec3(x1, y1 + 0.15f, bz + R), Vec3(x, y0 + 0.15f, bz + R), x, bz + H, x1, bz + R);
        b.quad(Vec3(x, y0 + 0.15f, bz - R), Vec3(x1, y1 + 0.15f, bz - R), Vec3(x1, y1 + 0.15f, bz - H), Vec3(x, y0 + 0.15f, bz - H), x, bz - R, x1, bz - H);
        // Steel girder underneath and on the sides
        b.color(66, 74, 78);
        b.quad(Vec3(x, y0 - 1.6f, bz - H), Vec3(x1, y1 - 1.6f, bz - H), Vec3(x1, y1 - 1.6f, bz + H), Vec3(x, y0 - 1.6f, bz + H));
        b.quad(Vec3(x1, y1 - 1.6f, bz + H), Vec3(x, y0 - 1.6f, bz + H), Vec3(x, y0 + 0.15f, bz + H), Vec3(x1, y1 + 0.15f, bz + H));
        b.quad(Vec3(x, y0 - 1.6f, bz - H), Vec3(x1, y1 - 1.6f, bz - H), Vec3(x1, y1 + 0.15f, bz - H), Vec3(x, y0 + 0.15f, bz - H));
        if (lod) continue;
        // Center line
        b.color(225, 185, 40);
        b.quad(Vec3(x, y0 + 0.02f, bz + 0.22f), Vec3(x1, y1 + 0.02f, bz + 0.22f), Vec3(x1, y1 + 0.02f, bz + 0.1f), Vec3(x, y0 + 0.02f, bz + 0.1f));
        b.quad(Vec3(x, y0 + 0.02f, bz - 0.1f), Vec3(x1, y1 + 0.02f, bz - 0.1f), Vec3(x1, y1 + 0.02f, bz - 0.22f), Vec3(x, y0 + 0.02f, bz - 0.22f));
        // Railings: posts and a top rail
        b.color(48, 56, 60);
        for (int side = -1; side <= 1; side += 2) {
            float z = bz + side * (H - 0.2f);
            b.beam(Vec3(x, y0 + 1.25f, z), Vec3(x1, y1 + 1.25f, z), 0.08f);
            b.beam(Vec3(x, y0 + 0.15f, z), Vec3(x, y0 + 1.25f, z), 0.07f);
        }
        // Lamps every 40 m
        if (fmodf(x - xa, 40.0f) < 0.5f) {
            for (int side = -1; side <= 1; side += 2) {
                float z = bz + side * (H - 0.4f);
                b.color(40, 46, 44);
                b.cylinder(Vec3(x, y0 + 0.15f, z), 0.09f, 6.5f, 6);
                b.box(Vec3(x - 0.25f, y0 + 6.4f, z - side * 1.6f - 0.15f), Vec3(x + 0.25f, y0 + 6.6f, z + 0.1f));
                b.color(255, 220, 160, MAT_HEADLIGHT);
                float lz = z - side * 1.4f;
                b.quad(Vec3(x - 0.2f, y0 + 6.39f, lz - 0.14f), Vec3(x + 0.2f, y0 + 6.39f, lz - 0.14f),
                       Vec3(x + 0.2f, y0 + 6.39f, lz + 0.14f), Vec3(x - 0.2f, y0 + 6.39f, lz + 0.14f));
            }
        }
    }
    // Guide signs at both ends: the borough ahead going out, Manhattan coming back
    const char* boro = which == 1 ? "BROOKFIELD" : "NORTHPORT";
    const char* name = which == 1 ? "KINGSBRIDGE" : "NORTHPORT BR";
    buildGantry(b, w, xa + 14.0f, bz, true, name, boro, c, lod);
    buildGantry(b, w, xb - 14.0f, bz, false, "MANHATTAN", which == 1 ? "53 ST" : "65 ST", c, lod);
    if (which == 2) { buildTruss(b, w, bz, xa, xb, c, lod); return; }
    // Two stone towers with steel cables (the river's landmark)
    float t[2] = {xa + (xb - xa) * 0.3f, xa + (xb - xa) * 0.7f};
    for (int k = 0; k < 2; ++k) {
        if (t[k] < c[0] || t[k] >= c[2]) continue;
        float deck = w.groundHeight(Vec2(t[k], bz));
        const float topY = deck + 46.0f;
        b.color(150, 140, 122, MAT_WINDOWS);
        for (int side = -1; side <= 1; side += 2) {
            float z = bz + side * (H + 1.6f);
            b.box(Vec3(t[k] - 3.0f, -0.6f, z - 1.6f), Vec3(t[k] + 3.0f, topY, z + 1.6f), true, false, !lod);
        }
        b.color(140, 130, 112);
        b.box(Vec3(t[k] - 2.6f, topY - 5.0f, bz - H - 1.0f), Vec3(t[k] + 2.6f, topY - 2.0f, bz + H + 1.0f), true);
        b.box(Vec3(t[k] - 2.6f, deck - 1.6f, bz - H - 1.0f), Vec3(t[k] + 2.6f, deck - 0.6f, bz + H + 1.0f), false, true);
        // Pier in the water
        b.color(110, 104, 92);
        b.box(Vec3(t[k] - 6.0f, -0.6f, bz - H - 5.0f), Vec3(t[k] + 6.0f, 2.0f, bz + H + 5.0f), true);
        // Aircraft-warning beacons and floodlit tower tops
        b.color(255, 230, 190, MAT_HEADLIGHT);
        for (int side = -1; side <= 1; side += 2) {
            float z = bz + side * (H + 1.6f);
            b.box(Vec3(t[k] - 0.5f, topY, z - 0.5f), Vec3(t[k] + 0.5f, topY + 0.9f, z + 0.5f));
        }
        if (lod) {
            // far away: just the light necklace along each cable
            for (int side = -1; side <= 1; side += 2) {
                float z = bz + side * (H + 1.6f);
                float toward[2] = {k == 0 ? xa : (t[0] + t[1]) * 0.5f, k == 0 ? (t[0] + t[1]) * 0.5f : xb};
                for (int e = 0; e < 2; ++e)
                    for (int i = 1; i < 8; ++i) {
                        float u = i / 8.0f, x = lerpf(t[k], toward[e], u);
                        float y = lerpf(topY - 0.5f, w.groundHeight(Vec2(x, bz)) + 2.5f, 1.0f - (1.0f - u) * (1.0f - u));
                        b.box(Vec3(x - 0.4f, y - 0.1f, z - 0.4f), Vec3(x + 0.4f, y + 0.6f, z + 0.4f));
                    }
            }
            continue;
        }
        // Main cables sag from tower top toward the deck at mid-span and the shore
        b.color(60, 66, 70);
        for (int side = -1; side <= 1; side += 2) {
            float z = bz + side * (H + 1.6f);
            float toward[2] = {k == 0 ? xa : (t[0] + t[1]) * 0.5f, k == 0 ? (t[0] + t[1]) * 0.5f : xb};
            for (int e = 0; e < 2; ++e) {
                Vec3 prev(t[k], topY - 0.5f, z);
                const int N = 8;
                for (int i = 1; i <= N; ++i) {
                    float u = (float)i / N;
                    float x = lerpf(t[k], toward[e], u);
                    float y = lerpf(topY - 0.5f, w.groundHeight(Vec2(x, bz)) + 2.5f, 1.0f - (1.0f - u) * (1.0f - u));
                    Vec3 cur(x, y, z);
                    b.beam(prev, cur, 0.35f);
                    // A "necklace" of lights along the cable (they glow at night)
                    b.color(255, 236, 190, MAT_HEADLIGHT);
                    b.box(cur - Vec3(0.28f, 0.05f, 0.28f), cur + Vec3(0.28f, 0.5f, 0.28f));
                    b.color(60, 66, 70);
                    // vertical hangers
                    if (i < N) b.beam(cur, Vec3(x, w.groundHeight(Vec2(x, bz)) + 0.15f, z), 0.06f);
                    prev = cur;
                }
            }
        }
    }
}

// Steel truss over the Northport Bridge deck: two side trusses (top chord, posts, diagonals),
// overhead cross bracing, piers in the water and red warning lights. LOD keeps the chords and lights.
static void buildTruss(MeshBuilder& b, const World& w, float bz, float xa, float xb, const float* c, bool lod) {
    const float H = World::BRIDGE_HALF, panel = 16.0f;
    // The truss is tallest over the middle (a gentle camelback) and covers the deck between the piers.
    float t0 = xa + 50.0f, t1 = xb - 50.0f;
    int panels = (int)((t1 - t0) / panel);
    float pw = (t1 - t0) / panels;
    for (int i = 0; i < panels; ++i) {
        float x0 = t0 + i * pw, x1 = x0 + pw, mid = (x0 + x1) * 0.5f;
        if (mid < c[0] || mid >= c[2]) continue;
        float y0 = w.groundHeight(Vec2(x0, bz)), y1 = w.groundHeight(Vec2(x1, bz));
        float u0 = (x0 - t0) / (t1 - t0), u1 = (x1 - t0) / (t1 - t0);
        float h0 = 10.0f + 4.0f * sinf(u0 * PI), h1 = 10.0f + 4.0f * sinf(u1 * PI);
        for (int side = -1; side <= 1; side += 2) {
            float z = bz + side * (H + 0.4f);
            b.color(92, 70, 58);                                 // rust-red painted steel
            Vec3 bl(x0, y0 - 0.4f, z), br(x1, y1 - 0.4f, z), tl(x0, y0 + h0, z), tr(x1, y1 + h1, z);
            b.beam(bl, br, lod ? 0.6f : 0.4f);                   // bottom chord
            b.beam(tl, tr, lod ? 0.6f : 0.45f);                  // top chord
            if (lod) continue;
            b.beam(bl, tl, 0.3f);                                // post
            if (i == panels - 1) b.beam(br, tr, 0.3f);
            b.beam(i < panels / 2 ? bl : br, i < panels / 2 ? tr : tl, 0.22f);   // diagonal (Pratt pattern)
            // Riveted gusset plates at the joints
            b.color(84, 63, 52);
            float o = side * 0.32f;
            b.box(Vec3(x0 - 0.55f, y0 - 0.85f, z + o - 0.03f), Vec3(x0 + 0.55f, y0 + 0.25f, z + o + 0.03f), true, true);
            b.box(Vec3(x0 - 0.55f, y0 + h0 - 0.75f, z + o - 0.03f), Vec3(x0 + 0.55f, y0 + h0 + 0.3f, z + o + 0.03f), true, true);
        }
        if (lod) continue;
        // Overhead sway bracing between the two trusses
        b.color(80, 62, 52);
        float zl = bz - H - 0.4f, zr = bz + H + 0.4f;
        b.beam(Vec3(x0, y0 + h0, zl), Vec3(x0, y0 + h0, zr), 0.2f);
        b.beam(Vec3(x0, y0 + h0, zl), Vec3(x1, y1 + h1, zr), 0.12f);
        b.beam(Vec3(x0, y0 + h0, zr), Vec3(x1, y1 + h1, zl), 0.12f);
    }
    // Portals at each end: a deeper cross girder with the bridge's name plate
    for (int e = 0; e < 2; ++e) {
        float x = e == 0 ? t0 : t1;
        if (x < c[0] || x >= c[2]) continue;
        float y = w.groundHeight(Vec2(x, bz)) + 10.0f;
        b.color(92, 70, 58);
        b.box(Vec3(x - 0.3f, y - 1.6f, bz - H - 0.4f), Vec3(x + 0.3f, y, bz + H + 0.4f), true, true);
        if (lod) continue;
        b.beam(Vec3(x, y - 1.6f, bz - H - 0.4f), Vec3(x, y - 4.0f, bz - H + 1.6f), 0.2f);   // knee braces
        b.beam(Vec3(x, y - 1.6f, bz + H + 0.4f), Vec3(x, y - 4.0f, bz + H - 1.6f), 0.2f);
        b.color(206, 196, 160, MAT_GLOW);
        const char* plate = "NORTHPORT BRIDGE";
        float th = 0.9f, tw = signTextWidth(plate, th);
        if (e == 0) signText(b, Vec3(x - 0.32f, y - 1.5f, bz - tw * 0.5f), Vec3(0, 0, 1), th, plate);
        else signText(b, Vec3(x + 0.32f, y - 1.5f, bz + tw * 0.5f), Vec3(0, 0, -1), th, plate);
    }
    // Piers and their warning lights (also on the far version, so the bridge reads at night)
    for (int k = 0; k <= 4; ++k) {
        float x = t0 + (t1 - t0) * k / 4.0f;
        if (x < c[0] || x >= c[2]) continue;
        float deck = w.groundHeight(Vec2(x, bz));
        if (k > 0 && k < 4) {
            b.color(118, 112, 100);
            b.box(Vec3(x - 3.5f, -0.6f, bz - H - 2.0f), Vec3(x + 3.5f, deck - 1.6f, bz + H + 2.0f), true, false, !lod);
        }
        float u = (x - t0) / (t1 - t0), top = deck + 10.0f + 4.0f * sinf(u * PI);
        b.color(255, 60, 40, MAT_HEADLIGHT);
        for (int side = -1; side <= 1; side += 2) {
            float z = bz + side * (H + 0.4f);
            b.box(Vec3(x - 0.35f, top + 0.4f, z - 0.35f), Vec3(x + 0.35f, top + 1.0f, z + 0.35f));
        }
    }
}

// Is a building, tree or lamp at p inside chunk c?
static bool inChunk(const World& w, const Vec2& p, int c) { return chunkIndexFor(w, p) == c; }

// A horizontal rectangle with the subway stairway openings cut out (recursive split around each hole).
static void slabWithHoles(MeshBuilder& b, float x0, float z0, float x1, float z1, float y, const World& w, int from) {
    if (x1 - x0 < 0.01f || z1 - z0 < 0.01f) return;
    for (int st = 0; st < w.stationCount; ++st)
        for (int i = 0; i < 2; ++i) {
            if (st * 2 + i < from) continue;
            Vec2 t = w.stairTop(st, i), d = w.stairDir(st, i);
            float hx0 = t.x - World::STAIR_HALF, hx1 = t.x + World::STAIR_HALF;
            float hz0 = minf(t.z, t.z + d.z * World::STAIR_LEN), hz1 = maxf(t.z, t.z + d.z * World::STAIR_LEN);
            if (hx1 <= x0 || hx0 >= x1 || hz1 <= z0 || hz0 >= z1) continue;
            int next = st * 2 + i + 1;
            slabWithHoles(b, x0, z0, x1, maxf(z0, hz0), y, w, next);                 // in front of the hole
            slabWithHoles(b, x0, minf(z1, hz1), x1, z1, y, w, next);                 // behind it
            slabWithHoles(b, x0, maxf(z0, hz0), maxf(x0, hx0), minf(z1, hz1), y, w, next);   // left
            slabWithHoles(b, minf(x1, hx1), maxf(z0, hz0), x1, minf(z1, hz1), y, w, next);   // right
            return;
        }
    b.quad(Vec3(x0, y, z1), Vec3(x1, y, z1), Vec3(x1, y, z0), Vec3(x0, y, z0), x0, z1, x1, z0);
}

// ---- Subway station under an avenue: platforms, tracks running off into tunnels, white tile
// walls with the station name in the mosaic band, fluorescent lights and the stairways.
static void buildStairway(MeshBuilder& b, const World& w, int st, int i) {
    Vec2 t2 = w.stairTop(st, i), d2 = w.stairDir(st, i);
    Vec3 t(t2.x, 0.15f, t2.z), d(d2.x, 0, d2.z), side(1, 0, 0);
    const float L = World::STAIR_LEN, H = World::STAIR_HALF, F = World::SUB_FLOOR;
    // Steps: tread and riser, with a yellow nosing line
    const int N = 32;
    float run = L / N, rise = (0.15f - F) / N;
    for (int k = 0; k < N; ++k) {
        float y = 0.15f - (k + 1) * rise;
        Vec3 p0 = t + d * (k * run), p1 = t + d * ((k + 1) * run);
        b.color(128, 126, 122, MAT_INDOOR);
        Vec3 a0 = p0 - side * H + Vec3(0, y - 0.15f, 0), a1 = p0 + side * H + Vec3(0, y - 0.15f, 0);
        Vec3 b0 = p1 - side * H + Vec3(0, y - 0.15f, 0), b1 = p1 + side * H + Vec3(0, y - 0.15f, 0);
        if (d.z > 0) b.quad(a0, b0, b1, a1); else b.quad(a1, b1, b0, a0);                 // tread (faces up)
        Vec3 r0 = a0 + Vec3(0, rise, 0), r1 = a1 + Vec3(0, rise, 0);
        if (d.z > 0) b.quad(a0, a1, r1, r0); else b.quad(a1, a0, r0, r1);                 // riser (faces up the stairs)
        b.color(200, 170, 40, MAT_INDOOR);
        Vec3 n0 = a0 + d * 0.05f + Vec3(0, 0.005f, 0), n1 = a1 + d * 0.05f + Vec3(0, 0.005f, 0);
        if (d.z > 0) b.quad(a0 + Vec3(0, 0.005f, 0), n0, n1, a1 + Vec3(0, 0.005f, 0)); else b.quad(a1 + Vec3(0, 0.005f, 0), n1, n0, a0 + Vec3(0, 0.005f, 0));
    }
    // Side walls: white tile inside the stairway (street level down to the steps), and the outside
    // faces seen from the platform (floor to the hall ceiling)
    for (int s = -1; s <= 1; s += 2) {
        Vec3 wx = side * (s * H);
        Vec3 top0 = t + wx, top1 = t + wx + d * L;
        b.color(222, 222, 214, MAT_INDOOR);
        Vec3 q0 = top0 + Vec3(0, -0.2f, 0), q1 = top1 + Vec3(0, F - 0.15f - 0.2f, 0), q2 = top1, q3 = top0;
        Vec3 n = (q1 - q0).cross(q3 - q0);
        if (n.dot(side * (-(float)s)) > 0) b.quad(q0, q1, q2, q3); else b.quad(q3, q2, q1, q0);
        // outside face (toward the platform), from 3.5 m behind the top to just before the bottom
        Vec3 o0 = t + wx * 1.06f - d * 3.5f + Vec3(0, F - 0.15f, 0), o1 = t + wx * 1.06f + d * (L - 0.8f) + Vec3(0, F - 0.15f, 0);
        Vec3 o2 = o1 + Vec3(0, World::SUB_CEIL - F, 0), o3 = o0 + Vec3(0, World::SUB_CEIL - F, 0);
        Vec3 on = (o1 - o0).cross(o3 - o0);
        b.color(222, 222, 214, MAT_INDOOR);
        if (on.dot(side * (float)s) > 0) b.quad(o0, o1, o2, o3); else b.quad(o3, o2, o1, o0);
    }
    // The ends of the opening in the hall ceiling
    b.color(200, 200, 194, MAT_INDOOR);
    Vec3 e0 = t - side * H + Vec3(0, World::SUB_CEIL - 0.15f, 0), e1 = t + side * H + Vec3(0, World::SUB_CEIL - 0.15f, 0);
    if (d.z > 0) b.quad(e0, e1, e1 + Vec3(0, 0.15f - World::SUB_CEIL, 0), e0 + Vec3(0, 0.15f - World::SUB_CEIL, 0));
    else b.quad(e1, e0, e0 + Vec3(0, 0.15f - World::SUB_CEIL, 0), e1 + Vec3(0, 0.15f - World::SUB_CEIL, 0));
    Vec3 f0 = e0 + d * L, f1 = e1 + d * L;
    if (d.z > 0) b.quad(f1, f0, f0 + Vec3(0, 0.15f - World::SUB_CEIL, 0), f1 + Vec3(0, 0.15f - World::SUB_CEIL, 0));
    else b.quad(f0, f1, f1 + Vec3(0, 0.15f - World::SUB_CEIL, 0), f0 + Vec3(0, 0.15f - World::SUB_CEIL, 0));
    // On the sidewalk: green railings around the opening, the globe lamps and a SUBWAY sign
    b.color(30, 60, 40);
    for (int s = -1; s <= 1; s += 2) {
        Vec3 r = t + side * (s * (H + 0.04f));
        b.beam(r + Vec3(0, 1.0f, 0), r + d * L + Vec3(0, 1.0f, 0), 0.05f);
        for (int k = 0; k <= 6; ++k) b.beam(r + d * (L * k / 6.0f), r + d * (L * k / 6.0f) + Vec3(0, 1.0f, 0), 0.035f);
    }
    b.beam(t - side * (H + 0.04f) + d * L + Vec3(0, 1.0f, 0), t + side * (H + 0.04f) + d * L + Vec3(0, 1.0f, 0), 0.05f);
    for (int s = -1; s <= 1; s += 2) {
        Vec3 post = t + side * (s * (H + 0.04f));
        b.color(30, 60, 40);
        b.beam(post, post + Vec3(0, 2.4f, 0), 0.07f);
        b.color(80, 255, 130, MAT_GLOW);
        b.sphere(post + Vec3(0, 2.62f, 0), 0.2f, 8, 6, 1.0f);
    }
    b.color(20, 20, 22);
    Vec3 sg = t + Vec3(0, 2.15f, 0) - d * 0.02f;
    b.box(sg - side * 0.62f - Vec3(0, 0.16f, 0.03f), sg + side * 0.62f + Vec3(0, 0.16f, 0.03f), true, true);
    b.color(236, 236, 230, MAT_GLOW);
    float th = 0.22f, tw = signTextWidth("SUBWAY", th);
    Vec3 along = d.z > 0 ? Vec3(1, 0, 0) : Vec3(-1, 0, 0);   // reads from the sidewalk side
    signText(b, sg - d * 0.035f - along * (tw * 0.5f) - Vec3(0, 0.1f, 0), along, th, "SUBWAY");
}

static void buildStation(MeshBuilder& b, const World& w, int st) {
    const SubwayStation& s = w.stations[st];
    const float F = World::SUB_FLOOR, T = World::SUB_TRACK - 0.15f, C = World::SUB_CEIL;
    const float E = World::PLATFORM_EDGE, HH = World::HALL_HALF, TUN = 110.0f;
    float x = s.x, z0 = s.z0, z1 = s.z1;
    // Platforms
    for (int sd = -1; sd <= 1; sd += 2) {
        float xa = sd < 0 ? x - HH : x + E, xb = sd < 0 ? x - E : x + HH;
        b.color(146, 144, 138, MAT_INDOOR);
        b.quad(Vec3(xa, F, z1), Vec3(xb, F, z1), Vec3(xb, F, z0), Vec3(xa, F, z0));
        // yellow warning strip and the platform edge face
        float ex = x + sd * E, ix = x + sd * (E + 0.6f);
        b.color(215, 180, 40, MAT_INDOOR);
        float sa = minf(ex, ix), sb = maxf(ex, ix);
        b.quad(Vec3(sa, F + 0.005f, z1), Vec3(sb, F + 0.005f, z1), Vec3(sb, F + 0.005f, z0), Vec3(sa, F + 0.005f, z0));
        b.color(90, 88, 84, MAT_INDOOR);
        if (sd < 0) b.quad(Vec3(ex, T, z1), Vec3(ex, T, z0), Vec3(ex, F, z0), Vec3(ex, F, z1));   // faces the pit
        else b.quad(Vec3(ex, T, z0), Vec3(ex, T, z1), Vec3(ex, F, z1), Vec3(ex, F, z0));
        // Side walls: white tile with a maroon mosaic band and the station name
        float wx = x + sd * HH;
        b.color(226, 226, 218, MAT_INDOOR);
        if (sd < 0) b.quad(Vec3(wx, F, z1), Vec3(wx, F, z0), Vec3(wx, C, z0), Vec3(wx, C, z1));
        else b.quad(Vec3(wx, F, z0), Vec3(wx, F, z1), Vec3(wx, C, z1), Vec3(wx, C, z0));
        b.color(120, 34, 36, MAT_INDOOR);
        float bx = wx - sd * 0.02f;
        if (sd < 0) b.quad(Vec3(bx, -4.15f, z1), Vec3(bx, -4.15f, z0), Vec3(bx, -3.35f, z0), Vec3(bx, -3.35f, z1));
        else b.quad(Vec3(bx, -4.15f, z0), Vec3(bx, -4.15f, z1), Vec3(bx, -3.35f, z1), Vec3(bx, -3.35f, z0));
        char shortName[16];
        int n = 0;
        for (const char* c = s.name; *c && *c != ' ' && n < 14; ++c) shortName[n++] = *c;   // "49", "45", "Lexington", "Kent"
        shortName[n] = 0;
        const char* label = s.name;
        float th = 0.5f, tw = signTextWidth(label, th);
        if (tw > 9.0f) { th *= 9.0f / tw; tw = 9.0f; }
        Vec3 along = sd < 0 ? Vec3(0, 0, -1) : Vec3(0, 0, 1);   // reads left to right from the platform
        b.color(236, 234, 226, MAT_INDOOR);
        for (int k = 0; k < 3; ++k) {
            float zc = z0 + (z1 - z0) * (0.2f + 0.3f * k);
            Vec3 o(bx - sd * 0.01f, -4.0f, zc - along.z * tw * 0.5f);
            signText(b, o, along, th, label);
        }
        (void)shortName;
        // End walls of the platform
        b.color(226, 226, 218, MAT_INDOOR);
        b.quad(Vec3(xa, F, z0), Vec3(xb, F, z0), Vec3(xb, C, z0), Vec3(xa, C, z0));
        b.quad(Vec3(xb, F, z1), Vec3(xa, F, z1), Vec3(xa, C, z1), Vec3(xb, C, z1));
        // Fluorescent strips over the platform, benches against the wall, the hanging direction sign
        for (float z = z0 + 3.0f; z < z1 - 2.0f; z += 4.5f) {
            float lx = x + sd * 7.3f;
            if (sd < 0 && absf(z - (z0 + 21.0f)) < 0.1f) continue;   // the flickering one is drawn live
            b.color(255, 255, 246, MAT_GLOW);
            b.box(Vec3(lx - 0.12f, C - 0.08f, z), Vec3(lx + 0.12f, C - 0.02f, z + 2.4f), false, true);
        }
        for (int k = 0; k < 2; ++k) {
            float zc = z0 + (z1 - z0) * (0.38f + 0.24f * k);
            float bx0 = sd < 0 ? wx + 0.15f : wx - 0.65f;
            b.color(120, 84, 50, MAT_INDOOR);
            b.box(Vec3(bx0, F + 0.42f, zc - 1.2f), Vec3(bx0 + 0.5f, F + 0.48f, zc + 1.2f), true, true);
            b.box(Vec3(sd < 0 ? wx + 0.05f : wx - 0.15f, F + 0.48f, zc - 1.2f), Vec3(sd < 0 ? wx + 0.15f : wx - 0.05f, F + 0.95f, zc + 1.2f));
            b.color(60, 60, 64, MAT_INDOOR);
            b.box(Vec3(bx0 + 0.05f, F, zc - 1.1f), Vec3(bx0 + 0.12f, F + 0.42f, zc - 1.0f));
            b.box(Vec3(bx0 + 0.05f, F, zc + 1.0f), Vec3(bx0 + 0.12f, F + 0.42f, zc + 1.1f));
        }
        {
            const char* dirText = sd < 0 ? "UPTOWN" : "DOWNTOWN";
            float sx0 = x + sd * 7.6f, zc = (z0 + z1) * 0.5f;
            b.color(18, 18, 20, MAT_INDOOR);
            b.box(Vec3(sx0 - 0.05f, -3.05f, zc - 1.4f), Vec3(sx0 + 0.05f, -2.65f, zc + 1.4f), true, true);
            b.box(Vec3(sx0 - 0.02f, -2.65f, zc - 1.0f), Vec3(sx0 + 0.02f, C, zc - 0.97f));
            b.box(Vec3(sx0 - 0.02f, -2.65f, zc + 0.97f), Vec3(sx0 + 0.02f, C, zc + 1.0f));
            b.color(240, 240, 236, MAT_GLOW);
            float dth = 0.3f, dtw = signTextWidth(dirText, dth);
            // both faces of the sign
            signText(b, Vec3(sx0 - 0.055f, -3.0f, zc + dtw * 0.5f), Vec3(0, 0, -1), dth, dirText);
            signText(b, Vec3(sx0 + 0.055f, -3.0f, zc - dtw * 0.5f), Vec3(0, 0, 1), dth, dirText);
        }
    }
    // Ceiling over the hall, with the stairway openings left open
    b.color(196, 196, 190, MAT_INDOOR);
    {
        // face down: build each piece as an upward quad and flip it
        int start = b.mark();
        slabWithHoles(b, x - HH, z0, x + HH, z1, C, w, 0);
        b.flipFrom(start);
    }
    // The track pit and the tunnels running off both ends
    b.color(52, 48, 44, MAT_INDOOR);
    b.quad(Vec3(x - E, T, z1 + TUN), Vec3(x + E, T, z1 + TUN), Vec3(x + E, T, z0 - TUN), Vec3(x - E, T, z0 - TUN));
    b.color(40, 40, 42, MAT_INDOOR);
    for (int e = 0; e < 2; ++e) {
        float za = e == 0 ? z0 - TUN : z1, zb = e == 0 ? z0 : z1 + TUN;
        b.quad(Vec3(x - E, T, za), Vec3(x - E, T, zb), Vec3(x - E, C, zb), Vec3(x - E, C, za));     // west wall faces +x
        b.quad(Vec3(x + E, T, zb), Vec3(x + E, T, za), Vec3(x + E, C, za), Vec3(x + E, C, zb));     // east wall faces -x
        b.quad(Vec3(x - E, C, za), Vec3(x - E, C, zb), Vec3(x + E, C, zb), Vec3(x + E, C, za));     // tunnel roof faces down
        // a few dim work lights along the tunnel
        for (float z = za + 8.0f; z < zb - 4.0f; z += 22.0f) {
            b.color(255, 210, 140, MAT_GLOW);
            b.box(Vec3(x - E + 0.02f, -3.0f, z), Vec3(x - E + 0.1f, -2.9f, z + 0.25f));
            b.color(40, 40, 42, MAT_INDOOR);
        }
    }
    b.color(14, 14, 16, MAT_INDOOR);
    b.quad(Vec3(x - E, T, z0 - TUN), Vec3(x + E, T, z0 - TUN), Vec3(x + E, C, z0 - TUN), Vec3(x - E, C, z0 - TUN));
    b.quad(Vec3(x + E, T, z1 + TUN), Vec3(x - E, T, z1 + TUN), Vec3(x - E, C, z1 + TUN), Vec3(x + E, C, z1 + TUN));
    // Rails, ties and the third rail, two tracks
    for (int k = -1; k <= 1; k += 2) {
        float tx = x + k * 2.2f;
        b.color(70, 60, 50, MAT_INDOOR);
        for (float z = z0 - 20.0f; z < z1 + 20.0f; z += 1.1f) b.box(Vec3(tx - 1.2f, T, z), Vec3(tx + 1.2f, T + 0.1f, z + 0.25f));
        b.color(150, 146, 140, MAT_INDOOR);
        for (int r = -1; r <= 1; r += 2)
            b.box(Vec3(tx + r * 0.72f - 0.04f, T + 0.1f, z0 - TUN), Vec3(tx + r * 0.72f + 0.04f, World::SUB_TRACK, z1 + TUN));
        b.color(120, 100, 60, MAT_INDOOR);
        b.box(Vec3(tx + k * 1.45f - 0.1f, T + 0.15f, z0 - TUN), Vec3(tx + k * 1.45f + 0.1f, T + 0.4f, z1 + TUN));
    }
    // I-beam columns between the tracks
    b.color(40, 70, 70, MAT_INDOOR);
    for (float z = z0 + 2.5f; z < z1 - 1.0f; z += 5.0f) b.box(Vec3(x - 0.15f, T, z - 0.15f), Vec3(x + 0.15f, C, z + 0.15f));
    for (int i = 0; i < 2; ++i) buildStairway(b, w, st, i);
}

// Sidewalk slab and curb around a block (a..a+1, s..s+1).
static void buildBlockSidewalk(MeshBuilder& b, const World& w, int a, int s) {
    const float R = World::ROAD_HALF;
    float x0 = w.avenueX(a) + R, x1 = w.avenueX(a + 1) - R;
    float z0 = w.streetZ(s) + R, z1 = w.streetZ(s + 1) - R;
    const float top = 0.15f;
    bool park = a == w.parkBlockA && s == w.parkBlockS;
    if (!park && !w.walkableBlock(a, s)) return;
    b.color(150, 148, 142, MAT_SIDEWALK);
    // Top surface (with the subway stairway openings cut out)
    slabWithHoles(b, x0, z0, x1, z1, top, w, 0);
    // Granite curb stones along the edge
    b.color(165, 162, 156);
    b.box(Vec3(x0, top, z0), Vec3(x1, top + 0.005f, z0 + 0.3f), true);
    b.box(Vec3(x0, top, z1 - 0.3f), Vec3(x1, top + 0.005f, z1), true);
    b.box(Vec3(x0, top, z0), Vec3(x0 + 0.3f, top + 0.005f, z1), true);
    b.box(Vec3(x1 - 0.3f, top, z0), Vec3(x1, top + 0.005f, z1), true);
    // Curb faces
    b.color(120, 118, 114);
    b.quad(Vec3(x0, 0, z1), Vec3(x1, 0, z1), Vec3(x1, top, z1), Vec3(x0, top, z1));
    b.quad(Vec3(x1, 0, z0), Vec3(x0, 0, z0), Vec3(x0, top, z0), Vec3(x1, top, z0));
    b.quad(Vec3(x1, 0, z1), Vec3(x1, 0, z0), Vec3(x1, top, z0), Vec3(x1, top, z1));
    b.quad(Vec3(x0, 0, z0), Vec3(x0, 0, z1), Vec3(x0, top, z1), Vec3(x0, top, z0));
    if (park) {
        float i = World::SIDEWALK;
        b.color(70, 110, 52);
        b.quad(Vec3(x0 + i, top + 0.02f, z1 - i), Vec3(x1 - i, top + 0.02f, z1 - i),
               Vec3(x1 - i, top + 0.02f, z0 + i), Vec3(x0 + i, top + 0.02f, z0 + i));
        // Diagonal paths
        b.color(170, 160, 140);
        float mxp = (x0 + x1) * 0.5f;
        b.quad(Vec3(mxp - 1.5f, top + 0.03f, z1 - i), Vec3(mxp + 1.5f, top + 0.03f, z1 - i),
               Vec3(mxp + 1.5f, top + 0.03f, z0 + i), Vec3(mxp - 1.5f, top + 0.03f, z0 + i));
        // Low iron fence
        b.color(25, 30, 25);
        b.box(Vec3(x0 + i - 0.05f, top, z0 + i - 0.05f), Vec3(x1 - i + 0.05f, top + 0.9f, z0 + i + 0.05f), true);
        b.box(Vec3(x0 + i - 0.05f, top, z1 - i - 0.05f), Vec3(x1 - i + 0.05f, top + 0.9f, z1 - i + 0.05f), true);
    }
}

static void buildLamp(MeshBuilder& b, const LampPost& l) {
    if (l.style == 1) {
        // Central Park acorn lamp: fluted green-black post and a glowing glass globe
        Vec3 base(l.pos.x, 0.16f, l.pos.z);
        b.color(28, 36, 30);
        b.cylinder(base, 0.16f, 0.5f, 8);
        b.cylinder(base + Vec3(0, 0.5f, 0), 0.07f, 3.0f, 8);
        b.cylinder(base + Vec3(0, 3.5f, 0), 0.13f, 0.12f, 8);
        b.color(255, 228, 175, MAT_HEADLIGHT);
        b.sphere(base + Vec3(0, 3.92f, 0), 0.3f, 10, 7, 1.25f);
        b.color(28, 36, 30);
        b.cone(base + Vec3(0, 4.26f, 0), 0.12f, 0.22f, 8);
        return;
    }
    Vec3 base(l.pos.x, 0.15f, l.pos.z);
    b.color(40, 46, 44);
    b.cylinder(base, 0.09f, 7.5f, 6);
    Vec2 d = headingDir(l.heading);
    Vec3 tip = base + Vec3(d.x * 2.2f, 7.4f, d.z * 2.2f);
    Vec3 mn(minf(base.x, tip.x) - 0.06f, 7.45f + 0.15f, minf(base.z, tip.z) - 0.06f);
    Vec3 mx(maxf(base.x, tip.x) + 0.06f, 7.6f + 0.15f, maxf(base.z, tip.z) + 0.06f);
    b.box(mn, mx);
    b.box(Vec3(tip.x - 0.3f, 7.3f, tip.z - 0.18f), Vec3(tip.x + 0.3f, 7.5f, tip.z + 0.18f));
    b.color(255, 220, 160, MAT_HEADLIGHT);
    b.quad(Vec3(tip.x - 0.25f, 7.29f, tip.z - 0.14f), Vec3(tip.x + 0.25f, 7.29f, tip.z - 0.14f),
           Vec3(tip.x + 0.25f, 7.29f, tip.z + 0.14f), Vec3(tip.x - 0.25f, 7.29f, tip.z + 0.14f));
}

static void buildHydrant(MeshBuilder& b, const Vec2& p) {
    Vec3 base(p.x, 0.15f, p.z);
    b.color(170, 30, 25);
    b.cylinder(base, 0.14f, 0.55f, 6);
    b.cylinder(base + Vec3(0, 0.55f, 0), 0.1f, 0.15f, 6);
    b.box(base + Vec3(-0.22f, 0.32f, -0.05f), base + Vec3(0.22f, 0.4f, 0.05f));
}

static void buildOutskirts(MeshBuilder& b, const World& w) {
    // Ground planes, the Hudson to the west, the East River, and a distant skyline.
    const float far = 1900.0f;
    const float R = World::ROAD_HALF, S = World::SIDEWALK;
    float cx = (w.minX() + w.maxX()) * 0.5f, cz = (w.minZ() + w.maxZ()) * 0.5f;
    float eastShore = w.avenueX(World::RIVER_COL) + R + S + 2.0f;            // Manhattan's east edge
    float boroW = w.avenueX(World::RIVER_COL + 1) - R - S - 2.0f;           // Brookfield's west edge
    float boroS = w.streetZ(World::BORO_S0) - R - S - 2.0f, boroN = w.streetZ(World::BORO_S1) + R + S + 2.0f;
    float northS = w.streetZ(World::NORTH_S0) - R - S - 2.0f, northN = w.streetZ(World::NORTH_S1) + R + S + 2.0f;
    b.color(88, 86, 80);
    // Manhattan ground
    b.quad(Vec3(w.minX() - 30.0f, -0.05f, cz + far), Vec3(eastShore, -0.05f, cz + far),
           Vec3(eastShore, -0.05f, cz - far), Vec3(w.minX() - 30.0f, -0.05f, cz - far));
    // Brookfield ground (a peninsula reaching out east)
    b.quad(Vec3(boroW, -0.05f, boroN), Vec3(cx + far, -0.05f, boroN), Vec3(cx + far, -0.05f, boroS), Vec3(boroW, -0.05f, boroS));
    // Northport ground (the second peninsula, further uptown)
    b.quad(Vec3(boroW, -0.05f, northN), Vec3(cx + far, -0.05f, northN), Vec3(cx + far, -0.05f, northS), Vec3(boroW, -0.05f, northS));
    // Water: the Hudson to the west, the East River and the bay around Brookfield
    b.color(40, 62, 72, MAT_WATER);
    b.quad(Vec3(cx - far, -0.6f, cz + far), Vec3(w.minX() - 6.0f, -0.6f, cz + far),
           Vec3(w.minX() - 6.0f, -0.6f, cz - far), Vec3(cx - far, -0.6f, cz - far));
    b.quad(Vec3(eastShore, -0.6f, cz + far), Vec3(cx + far, -0.6f, cz + far), Vec3(cx + far, -0.6f, cz - far), Vec3(eastShore, -0.6f, cz - far));
    // Hudson river wall and railing
    b.color(110, 108, 100);
    b.box(Vec3(w.minX() - 6.0f, -0.6f, w.minZ() - 300.0f), Vec3(w.minX() - 0.5f, 0.15f, w.maxZ() + 300.0f));
    b.color(30, 34, 32);
    b.box(Vec3(w.minX() - 1.2f, 0.15f, w.minZ() - 300.0f), Vec3(w.minX() - 1.0f, 1.1f, w.maxZ() + 300.0f), true);
    // Jersey barriers where the streets leave the playable area
    b.color(165, 162, 155);
    b.box(Vec3(w.minX(), 0, w.minZ() - 1.0f), Vec3(eastShore - S, 0.85f, w.minZ() - 0.4f));
    b.box(Vec3(w.minX(), 0, w.maxZ() + 0.4f), Vec3(eastShore - S, 0.85f, w.maxZ() + 1.0f));
    b.box(Vec3(w.maxX() + 0.4f, 0, boroS + 2.0f), Vec3(w.maxX() + 1.0f, 0.85f, boroN - 2.0f));
    b.box(Vec3(w.maxX() + 0.4f, 0, northS + 2.0f), Vec3(w.maxX() + 1.0f, 0.85f, northN - 2.0f));
    // Distant skyline blocks (fog hides their simplicity): uptown, downtown and further into Brookfield
    Rng rng(777);
    for (int i = 0; i < 260 && !b.full(); ++i) {
        float x, z;
        int zone = i % 4;
        if (zone == 0) { x = rng.range(w.minX(), eastShore - 30.0f); z = w.maxZ() + rng.range(60.0f, 900.0f); }
        else if (zone == 1) { x = rng.range(w.minX(), eastShore - 30.0f); z = w.minZ() - rng.range(60.0f, 900.0f); }
        else if (zone == 2) { x = w.maxX() + rng.range(60.0f, 900.0f); z = rng.range(boroS + 30.0f, boroN - 30.0f); }
        else { x = w.maxX() + rng.range(60.0f, 900.0f); z = rng.range(northS + 30.0f, northN - 30.0f); }
        float sz = rng.range(14.0f, 40.0f);
        float h = zone >= 2 ? rng.range(10.0f, zone == 3 ? 70.0f : 40.0f) : rng.range(30.0f, 200.0f);
        float g = rng.range(0.35f, 0.6f);
        b.colorf(g * 0.9f, g * 0.95f, g, h > 90.0f ? MAT_CURTAIN : MAT_WINDOWS);
        b.box(Vec3(x - sz, 0, z - sz), Vec3(x + sz, h, z + sz), true, false, true);
    }
    // Far shores: the Jersey palisades and the Queens-ish skyline across the bay
    b.color(70, 78, 62);
    b.box(Vec3(w.minX() - 700.0f, -0.6f, cz - far), Vec3(w.minX() - 560.0f, 25.0f, cz + far));
    b.color(78, 80, 74);
    b.box(Vec3(boroW + 400.0f, -0.6f, northN + 650.0f), Vec3(cx + far, 6.0f, northN + 800.0f));
    b.box(Vec3(boroW, -0.6f, boroS - 800.0f), Vec3(cx + far, 6.0f, boroS - 650.0f));
}

// Everything in one chunk at full detail.

// The precinct lot: asphalt with painted bays, chain-link fence with a rolling gate (open),
// a "POLICE VEHICLES ONLY" sign, flood lights on poles and a paint bay with a canopy.
static void buildPrecinctLot(MeshBuilder& b, const World& w) {
    const World::Lot& L = w.lot;
    const float y = 0.155f, H = 2.4f;
    b.color(70, 70, 74, MAT_ASPHALT);
    b.quad(Vec3(L.x0, y, L.z1), Vec3(L.x1, y, L.z1), Vec3(L.x1, y, L.z0), Vec3(L.x0, y, L.z0));
    // Bay lines and a hatched no-parking box at the gate
    b.color(225, 222, 205);
    for (int k = 0; k < 3; ++k) {
        float x = L.bay[0].x - 2.25f + k * 4.5f;
        b.quad(Vec3(x - 0.06f, y + 0.004f, L.z1 - 0.4f), Vec3(x + 0.06f, y + 0.004f, L.z1 - 0.4f),
               Vec3(x + 0.06f, y + 0.004f, L.z1 - 6.0f), Vec3(x - 0.06f, y + 0.004f, L.z1 - 6.0f));
    }
    b.color(230, 190, 40);
    for (int k = 0; k < 8; ++k) {
        float x = L.gate0 + k * 1.0f;
        b.quad(Vec3(x, y + 0.004f, L.z0 + 3.0f), Vec3(x + 0.25f, y + 0.004f, L.z0 + 3.0f),
               Vec3(x + 0.85f, y + 0.004f, L.z0 + 0.3f), Vec3(x + 0.6f, y + 0.004f, L.z0 + 0.3f));
    }
    // Driveway: the curb drops to the road in a ramped apron, and a concrete strip crosses the sidewalk
    {
        float edge = L.laneZ - World::LANE_OFFSET + World::ROAD_HALF;   // where the road meets the curb
        float a0 = L.gate0 - 0.6f, a1 = L.gate1 + 0.6f;
        b.color(168, 166, 160, MAT_SIDEWALK);
        b.quad(Vec3(a0, 0.157f, L.z0), Vec3(a1, 0.157f, L.z0), Vec3(a1, 0.157f, edge), Vec3(a0, 0.157f, edge));
        b.quad(Vec3(a0, 0.157f, edge), Vec3(a1, 0.157f, edge), Vec3(a1, 0.006f, edge - 0.9f), Vec3(a0, 0.006f, edge - 0.9f));
        // Flared sides where the curb dips
        b.tri(Vec3(a0 - 1.2f, 0.157f, edge), Vec3(a0, 0.157f, edge), Vec3(a0, 0.006f, edge - 0.9f));
        b.tri(Vec3(a1, 0.157f, edge), Vec3(a1 + 1.2f, 0.157f, edge), Vec3(a1, 0.006f, edge - 0.9f));
        b.color(120, 118, 112);
        b.quad(Vec3(a0 - 1.2f, 0.157f, edge), Vec3(a0, 0.006f, edge - 0.9f), Vec3(a0, 0.006f, edge - 0.9f), Vec3(a0 - 1.2f, 0.0f, edge - 0.01f));
    }
    // Fence: posts every 2.5 m, top and bottom rails, wires; open at the gate
    struct Side { Vec2 a, c; } sides[5] = {
        {Vec2(L.x0, L.z0), Vec2(L.gate0, L.z0)}, {Vec2(L.gate1, L.z0), Vec2(L.x1, L.z0)},
        {Vec2(L.x1, L.z0), Vec2(L.x1, L.z1)}, {Vec2(L.x1, L.z1), Vec2(L.x0, L.z1)}, {Vec2(L.x0, L.z1), Vec2(L.x0, L.z0)}};
    for (int k = 0; k < 5; ++k) {
        Vec2 a = sides[k].a, c = sides[k].c, dir = (c - a).normalized();
        float len = (c - a).len();
        b.color(120, 124, 126, MAT_CHROME);
        int posts = (int)(len / 2.5f) + 1;
        for (int i = 0; i <= posts; ++i) {
            Vec2 p = a + dir * minf(len, i * 2.5f);
            b.cylinder(Vec3(p.x, y, p.z), 0.04f, H, 6);
        }
        b.beam(Vec3(a.x, y + H - 0.05f, a.z), Vec3(c.x, y + H - 0.05f, c.z), 0.045f);
        b.beam(Vec3(a.x, y + 0.08f, a.z), Vec3(c.x, y + 0.08f, c.z), 0.03f);
        b.color(105, 110, 112);
        for (float t = 0.12f; t < len; t += 0.16f) {
            Vec2 p = a + dir * t;
            b.beam(Vec3(p.x, y + 0.08f, p.z), Vec3(p.x, y + H - 0.05f, p.z), 0.008f);
        }
        for (float h = 0.4f; h < H - 0.1f; h += 0.35f) b.beam(Vec3(a.x, y + h, a.z), Vec3(c.x, y + h, c.z), 0.008f);
    }
    // Rolling gate pushed open along the inside of the fence
    b.color(110, 114, 116, MAT_CHROME);
    b.box(Vec3(L.gate1 + 0.2f, y, L.z0 + 0.15f), Vec3(L.gate1 + 8.0f, y + 0.08f, L.z0 + 0.25f));
    for (float x = L.gate1 + 0.3f; x < L.gate1 + 8.0f; x += 0.5f) b.box(Vec3(x, y, L.z0 + 0.16f), Vec3(x + 0.04f, y + H, L.z0 + 0.24f));
    b.box(Vec3(L.gate1 + 0.2f, y + H - 0.1f, L.z0 + 0.15f), Vec3(L.gate1 + 8.0f, y + H, L.z0 + 0.25f));
    // Sign on the fence by the gate, facing the street
    b.color(245, 245, 240);
    b.box(Vec3(L.gate0 - 3.2f, y + 1.3f, L.z0 - 0.06f), Vec3(L.gate0 - 0.2f, y + 2.1f, L.z0 - 0.02f));
    b.color(20, 40, 110);
    signText(b, Vec3(L.gate0 - 0.35f, y + 1.72f, L.z0 - 0.065f), Vec3(-1, 0, 0), 0.24f, "27 PCT");
    b.color(190, 30, 30);
    signText(b, Vec3(L.gate0 - 0.35f, y + 1.38f, L.z0 - 0.065f), Vec3(-1, 0, 0), 0.17f, "POLICE ONLY");
    // Flood lights on two poles
    for (int k = 0; k < 2; ++k) {
        Vec3 base(k ? L.x1 - 0.5f : L.x0 + 0.5f, y, L.z1 - 0.5f);
        b.color(90, 92, 96, MAT_CHROME);
        b.cylinder(base, 0.07f, 6.5f, 6);
        b.box(base + Vec3(-0.35f, 6.3f, -0.6f), base + Vec3(0.35f, 6.6f, -0.1f));
        b.color(255, 240, 200, MAT_GLOW);
        b.quad(base + Vec3(-0.3f, 6.29f, -0.55f), base + Vec3(0.3f, 6.29f, -0.55f), base + Vec3(0.3f, 6.29f, -0.15f), base + Vec3(-0.3f, 6.29f, -0.15f));
    }
    // Paint bay: a canopy on four posts, a tarp wall at the back, spray lamps
    Vec2 c = L.paint;
    b.color(130, 134, 138, MAT_CHROME);
    for (int i = 0; i < 4; ++i) {
        float px = c.x + ((i & 1) ? 3.0f : -3.0f), pz = c.z + ((i & 2) ? 4.5f : -4.5f);
        b.cylinder(Vec3(px, y, pz), 0.06f, 3.6f, 6);
    }
    b.color(40, 60, 110);
    b.box(Vec3(c.x - 3.2f, y + 3.6f, c.z - 4.7f), Vec3(c.x + 3.2f, y + 3.75f, c.z + 4.7f), true, true);
    b.color(200, 196, 186);
    b.box(Vec3(c.x - 3.0f, y, c.z + 4.4f), Vec3(c.x + 3.0f, y + 3.5f, c.z + 4.5f));
    b.color(255, 250, 235, MAT_GLOW);
    for (int i = 0; i < 2; ++i)
        b.box(Vec3(c.x - 2.0f + i * 3.4f, y + 3.5f, c.z - 3.0f), Vec3(c.x - 1.4f + i * 3.4f, y + 3.58f, c.z + 3.0f), false, true);
    b.color(60, 60, 64);   // paint cans and a compressor
    b.box(Vec3(c.x + 2.2f, y, c.z + 3.4f), Vec3(c.x + 2.9f, y + 0.8f, c.z + 4.3f));
    for (int i = 0; i < 3; ++i) {
        static const uint8_t pc[3][3] = {{34, 44, 84}, {112, 115, 122}, {222, 212, 182}};
        b.color(pc[i][0], pc[i][1], pc[i][2]);
        b.cylinder(Vec3(c.x - 2.6f + i * 0.35f, y, c.z + 3.9f), 0.14f, 0.38f, 8);
    }
    // Floor marking in the paint bay
    b.color(230, 190, 40);
    b.quad(Vec3(c.x - 2.6f, y + 0.004f, c.z + 3.0f), Vec3(c.x + 2.6f, y + 0.004f, c.z + 3.0f),
           Vec3(c.x + 2.6f, y + 0.004f, c.z + 2.85f), Vec3(c.x - 2.6f, y + 0.004f, c.z + 2.85f));
}

// Chain-link fence along a run of sides (posts every 2.5 m, rails, wires)
static void chainFence(MeshBuilder& b, const Vec2* a, const Vec2* c, int n, float y, float H) {
    for (int k = 0; k < n; ++k) {
        Vec2 dir = (c[k] - a[k]).normalized();
        float len = (c[k] - a[k]).len();
        b.color(120, 124, 126, MAT_CHROME);
        int posts = (int)(len / 2.5f) + 1;
        for (int i = 0; i <= posts; ++i) {
            Vec2 p = a[k] + dir * minf(len, i * 2.5f);
            b.cylinder(Vec3(p.x, y, p.z), 0.04f, H, 6);
        }
        b.beam(Vec3(a[k].x, y + H - 0.05f, a[k].z), Vec3(c[k].x, y + H - 0.05f, c[k].z), 0.045f);
        b.beam(Vec3(a[k].x, y + 0.08f, a[k].z), Vec3(c[k].x, y + 0.08f, c[k].z), 0.03f);
        b.color(105, 110, 112);
        for (float t = 0.12f; t < len; t += 0.16f) {
            Vec2 p = a[k] + dir * t;
            b.beam(Vec3(p.x, y + 0.08f, p.z), Vec3(p.x, y + H - 0.05f, p.z), 0.008f);
        }
        for (float h = 0.4f; h < H - 0.1f; h += 0.35f) b.beam(Vec3(a[k].x, y + h, a[k].z), Vec3(c[k].x, y + h, c[k].z), 0.008f);
        // Razor wire coil on top
        b.color(150, 152, 156, MAT_CHROME);
        for (float t = 0.0f; t < len; t += 0.3f) {
            Vec2 p = a[k] + dir * t;
            b.beam(Vec3(p.x, y + H + 0.05f, p.z), Vec3(p.x + dir.x * 0.3f, y + H + 0.25f, p.z + dir.z * 0.3f), 0.01f);
        }
    }
}

// Hudson Towing's impound yard in Northport: asphalt, a fence with razor wire, the gate on the street,
// an office trailer with a lit window, floodlights, parking stripes, and the yard's sign.
static void buildTowYard(MeshBuilder& b, const World& w) {
    const World::Yard& Y = w.yard;
    const float y = 0.155f, H = 2.6f;
    b.color(62, 62, 66, MAT_ASPHALT);
    b.quad(Vec3(Y.x0, y, Y.z1), Vec3(Y.x1, y, Y.z1), Vec3(Y.x1, y, Y.z0), Vec3(Y.x0, y, Y.z0));
    b.color(220, 216, 200);
    for (int r = 0; r < 2; ++r)
        for (int k = 0; k <= 4; ++k) {
            float x = Y.slot[0].x - 2.75f + k * 5.5f;
            float z0 = r == 0 ? Y.z0 + 3.0f : Y.z1 - 8.0f, z1 = z0 + 5.0f;
            b.quad(Vec3(x - 0.06f, y + 0.004f, z1), Vec3(x + 0.06f, y + 0.004f, z1), Vec3(x + 0.06f, y + 0.004f, z0), Vec3(x - 0.06f, y + 0.004f, z0));
        }
    // Driveway across the sidewalk with a ramped apron at the curb
    {
        float edge = Y.z0 - World::SIDEWALK;
        float a0 = Y.gate0 - 0.6f, a1 = Y.gate1 + 0.6f;
        b.color(168, 166, 160, MAT_SIDEWALK);
        b.quad(Vec3(a0, 0.157f, Y.z0), Vec3(a1, 0.157f, Y.z0), Vec3(a1, 0.157f, edge), Vec3(a0, 0.157f, edge));
        b.quad(Vec3(a0, 0.157f, edge), Vec3(a1, 0.157f, edge), Vec3(a1, 0.006f, edge - 0.9f), Vec3(a0, 0.006f, edge - 0.9f));
    }
    Vec2 A[5] = {Vec2(Y.x0, Y.z0), Vec2(Y.gate1, Y.z0), Vec2(Y.x1, Y.z0), Vec2(Y.x1, Y.z1), Vec2(Y.x0, Y.z1)};
    Vec2 C[5] = {Vec2(Y.gate0, Y.z0), Vec2(Y.x1, Y.z0), Vec2(Y.x1, Y.z1), Vec2(Y.x0, Y.z1), Vec2(Y.x0, Y.z0)};
    chainFence(b, A, C, 5, y, H);
    // The gate rolled open along the inside of the fence
    b.color(110, 114, 116, MAT_CHROME);
    b.box(Vec3(Y.gate1 + 0.2f, y, Y.z0 + 0.15f), Vec3(Y.gate1 + 8.0f, y + 0.08f, Y.z0 + 0.25f));
    for (float x = Y.gate1 + 0.3f; x < Y.gate1 + 8.0f; x += 0.5f) b.box(Vec3(x, y, Y.z0 + 0.16f), Vec3(x + 0.04f, y + H, Y.z0 + 0.24f));
    // Sign over the gate on two posts, facing the street
    b.color(60, 62, 66, MAT_CHROME);
    b.cylinder(Vec3(Y.gate0 - 0.3f, y, Y.z0 - 0.1f), 0.08f, 4.4f, 8);
    b.cylinder(Vec3(Y.gate1 + 0.3f, y, Y.z0 - 0.1f), 0.08f, 4.4f, 8);
    b.color(232, 178, 28);
    b.box(Vec3(Y.gate0 - 0.6f, y + 3.4f, Y.z0 - 0.16f), Vec3(Y.gate1 + 0.6f, y + 4.5f, Y.z0 - 0.04f));
    b.color(20, 20, 22);
    {
        const char* t1 = "HUDSON TOWING";
        float tw = signTextWidth(t1, 0.38f);
        signText(b, Vec3((Y.gate0 + Y.gate1) * 0.5f + tw * 0.5f, y + 4.0f, Y.z0 - 0.17f), Vec3(-1, 0, 0), 0.38f, t1);
        const char* t2 = "HCPD IMPOUND - NO ENTRY";
        tw = signTextWidth(t2, 0.22f);
        signText(b, Vec3((Y.gate0 + Y.gate1) * 0.5f + tw * 0.5f, y + 3.55f, Y.z0 - 0.17f), Vec3(-1, 0, 0), 0.22f, t2);
    }
    // Office trailer on blocks: siding, a door with steps, a lit window, a window AC unit
    {
        float x0 = Y.x0 + 1.5f, x1 = Y.x0 + 7.5f, z0 = Y.z1 - 7.0f, z1 = Y.z1 - 1.0f, yb = y + 0.45f, yt = y + 3.0f;
        b.color(70, 70, 72);
        for (int k = 0; k < 4; ++k) b.box(Vec3(k & 1 ? x1 - 0.5f : x0, y, k & 2 ? z1 - 0.5f : z0), Vec3(k & 1 ? x1 : x0 + 0.5f, yb, k & 2 ? z1 : z0 + 0.5f));
        b.color(215, 212, 200);
        b.box(Vec3(x0, yb, z0), Vec3(x1, yt, z1), true, true);
        b.color(150, 148, 140);
        for (float yy = yb + 0.2f; yy < yt; yy += 0.25f) b.box(Vec3(x0 - 0.01f, yy, z0 - 0.01f), Vec3(x1 + 0.01f, yy + 0.02f, z0), false);   // siding lines
        b.color(120, 60, 40);
        b.box(Vec3(Y.office.x - 0.45f, yb, z0 - 0.02f), Vec3(Y.office.x + 0.45f, yb + 2.05f, z0), false);   // door
        b.color(110, 112, 116, MAT_CHROME);
        for (int k = 0; k < 3; ++k) b.box(Vec3(Y.office.x - 0.6f, y + k * 0.15f, z0 - 1.0f + k * 0.3f), Vec3(Y.office.x + 0.6f, y + (k + 1) * 0.15f, z0));
        b.color(255, 232, 180, MAT_GLOW);
        b.box(Vec3(x0 + 0.6f, yb + 1.0f, z0 - 0.02f), Vec3(x0 + 2.0f, yb + 1.9f, z0), false);
        b.color(200, 200, 196);
        b.box(Vec3(x1 - 1.6f, yb + 1.3f, z0 - 0.4f), Vec3(x1 - 0.8f, yb + 1.8f, z0));
    }
    // Floodlights on poles at the corners
    for (int k = 0; k < 2; ++k) {
        Vec3 base(k ? Y.x1 - 0.5f : Y.x0 + 0.5f, y, (Y.z0 + Y.z1) * 0.5f);
        b.color(90, 92, 96, MAT_CHROME);
        b.cylinder(base, 0.08f, 7.5f, 6);
        b.box(base + Vec3(-0.35f, 7.3f, -0.35f), base + Vec3(0.35f, 7.6f, 0.35f));
        b.color(255, 240, 200, MAT_GLOW);
        b.quad(base + Vec3(-0.3f, 7.29f, 0.3f), base + Vec3(0.3f, 7.29f, 0.3f), base + Vec3(0.3f, 7.29f, -0.3f), base + Vec3(-0.3f, 7.29f, -0.3f));
    }
}

static void buildChunkDetail(MeshBuilder& b, const World& world, int a, int s) {
    int c = s * World::AVENUES + a;
    buildChunkGround(b, world, a, s);
    for (int st = 0; st < world.stationCount; ++st)
        if (chunkIndexFor(world, Vec2(world.stations[st].x, world.stations[st].z0 + 4.0f)) == c) buildStation(b, world, st);
    if (world.lot.valid && inChunk(world, Vec2((world.lot.x0 + world.lot.x1) * 0.5f, (world.lot.z0 + world.lot.z1) * 0.5f), c))
        buildPrecinctLot(b, world);
    if (world.yard.valid && inChunk(world, Vec2((world.yard.x0 + world.yard.x1) * 0.5f, (world.yard.z0 + world.yard.z1) * 0.5f), c))
        buildTowYard(b, world);
    buildParkPiece(b, world, a, s, false);
    buildWaterfront(b, world, a, s, false);
    buildBridge(b, world, a, s, false, 1);
    buildBridge(b, world, a, s, false, 2);
    Node node = {a, s};
    if (world.validNode(node)) {
        Vec2 n = world.nodePos(node);
        float o = World::ROAD_HALF + 1.0f;
        // Fire hydrants at two corners of each intersection
        if (world.walkableBlock(a, s)) buildHydrant(b, n + Vec2(o, o));
        if (world.walkableBlock(a - 1, s - 1)) buildHydrant(b, n + Vec2(-o, -o));
        // Traffic signals on two opposite corners: avenues green, cross streets red.
        float cc = World::ROAD_HALF + 0.9f;
        bool cross = (armExists(world, a, s, 0) || armExists(world, a, s, 1)) && (armExists(world, a, s, 2) || armExists(world, a, s, 3));
        bool bridgeEnd = World::isBridgeStreet(s) && (a == World::RIVER_COL || a == World::RIVER_COL + 1);   // always signalled
        if (cross && (bridgeEnd || world.walkableBlock(a, s - 1) || world.blockType(a, s - 1) == BLOCK_PARK)) buildTrafficSignal(b, n + Vec2(cc, -cc), 3, true);
        if (cross && (bridgeEnd || world.walkableBlock(a - 1, s) || world.blockType(a - 1, s) == BLOCK_PARK)) buildTrafficSignal(b, n + Vec2(-cc, cc), 0, false);
        // Corner furniture, varied by a hash of the intersection
        uint32_t h = (uint32_t)(a * 73856093u) ^ (uint32_t)(s * 19349663u);
        float side = World::ROAD_HALF + 2.0f;
        if (world.walkableBlock(a, s)) {
            buildTrashCan(b, n + Vec2(side + 1.5f, side));
            if (h % 3 == 0) buildMailbox(b, n + Vec2(side + 3.0f, side + 0.5f), 0.0f);
            if (h % 4 == 1) {
                buildNewsBox(b, n + Vec2(side, side + 2.2f), PI * 1.5f, (int)(h >> 4));
                buildNewsBox(b, n + Vec2(side, side + 3.0f), PI * 1.5f, (int)(h >> 6));
            }
        }

        // Manholes along the avenue
        if (armExists(world, a, s, 2)) buildManhole(b, n + Vec2(1.2f, 25.0f + (h % 20)));
    }
    for (int ba = a - 1; ba <= a; ++ba)
        for (int bs = s - 1; bs <= s; ++bs) {
            if (ba < 0 || bs < 0 || ba + 1 >= World::AVENUES || bs + 1 >= World::STREETS) continue;
            Vec2 cen((world.avenueX(ba) + world.avenueX(ba + 1)) * 0.5f, (world.streetZ(bs) + world.streetZ(bs + 1)) * 0.5f);
            if (inChunk(world, cen, c)) buildBlockSidewalk(b, world, ba, bs);
        }
    for (int i = 0; i < world.buildingCount; ++i) {
        const Building& bd = world.buildings[i];
        if (inChunk(world, Vec2((bd.minX + bd.maxX) * 0.5f, (bd.minZ + bd.maxZ) * 0.5f), c)) buildBuilding(b, world, bd);
    }
    for (int i = 0; i < world.lampCount; ++i)
        if (inChunk(world, world.lamps[i].pos, c)) buildLamp(b, world.lamps[i]);
    for (int i = 0; i < world.ventCount; ++i)
        if (inChunk(world, world.steamVents[i], c)) buildSteamStack(b, world.steamVents[i]);
    for (int i = 0; i < world.treeCount; ++i) {
        if (!inChunk(world, world.trees[i].pos, c)) continue;
        if (i < world.parkTreeCount) buildStreetTree(b, world.trees[i].pos, world.trees[i].size * 1.25f);
        else buildStreetTree(b, world.trees[i].pos, world.trees[i].size);
    }
}

// The same chunk as a few boxes and flat quads, for drawing far away.
static void buildChunkLod(MeshBuilder& b, const World& world, int a, int s) {
    int c = s * World::AVENUES + a;
    float r[4];
    chunkRect(world, a, s, &r[0], &r[1], &r[2], &r[3]);
    const float R = World::ROAD_HALF;
    // Ground: asphalt under city quarters and roads, sidewalk tops on the blocks
    b.color(78, 78, 82, MAT_ASPHALT);
    Node node = {a, s};
    float cx = world.avenueX(a), cz = world.streetZ(s);
    if (world.validNode(node)) {
        clippedTop(b, cx - R, cz - R, cx + R, cz + R, 0.0f, r);
        for (int d = 0; d < 4; ++d) {
            if (!armExists(world, a, s, d)) continue;
            float len = armLength(world, a, s, d, r);
            if (d == 0) clippedTop(b, cx + R, cz - R, cx + len, cz + R, 0.0f, r);
            if (d == 1) clippedTop(b, cx - len, cz - R, cx - R, cz + R, 0.0f, r);
            if (d == 2) clippedTop(b, cx - R, cz + R, cx + R, cz + len, 0.0f, r);
            if (d == 3) clippedTop(b, cx - R, cz - len, cx + R, cz - R, 0.0f, r);
        }
    }
    for (int ba = a - 1; ba <= a; ++ba)
        for (int bs = s - 1; bs <= s; ++bs) {
            bool smallPark = ba == world.parkBlockA && bs == world.parkBlockS;
            if (!world.walkableBlock(ba, bs) && !smallPark) continue;
            float x0 = world.avenueX(ba) + R, x1 = world.avenueX(ba + 1) - R, z0 = world.streetZ(bs) + R, z1 = world.streetZ(bs + 1) - R;
            if (smallPark) b.color(70, 110, 52); else b.color(150, 148, 142, MAT_SIDEWALK);
            clippedTop(b, x0, z0, x1, z1, 0.15f, r);
        }
    buildParkPiece(b, world, a, s, true);
    buildWaterfront(b, world, a, s, true);
    buildBridge(b, world, a, s, true, 1);
    buildBridge(b, world, a, s, true, 2);
    // Buildings as plain boxes with the same wall material (the shader still draws windows)
    for (int i = 0; i < world.buildingCount; ++i) {
        const Building& bd = world.buildings[i];
        if (!inChunk(world, Vec2((bd.minX + bd.maxX) * 0.5f, (bd.minZ + bd.maxZ) * 0.5f), c)) continue;
        float v = hash01(bd.seed) * 0.15f - 0.075f;
        if (bd.style == STYLE_OFFICE) b.colorf(0.30f + v, 0.38f + v, 0.46f + v, MAT_CURTAIN);
        else if (bd.style == STYLE_BRICK && !isBrownstone(bd)) {
            static const float bricks[4][3] = {{0.55f, 0.27f, 0.20f}, {0.48f, 0.30f, 0.24f}, {0.62f, 0.40f, 0.30f}, {0.40f, 0.22f, 0.18f}};
            const float* k = bricks[bd.seed % 4];
            b.colorf(k[0] + v, k[1] + v, k[2] + v, MAT_BRICK);
        } else if (bd.style == STYLE_BRICK) b.colorf(0.40f + v, 0.27f + v, 0.21f + v, MAT_WINDOWS);
        else b.colorf(0.62f + v, 0.60f + v, 0.56f + v, MAT_WINDOWS);
        b.box(Vec3(bd.minX, 0.15f, bd.minZ), Vec3(bd.maxX, bd.height, bd.maxZ), false, false, true);
        b.colorf(0.30f, 0.29f, 0.28f);
        b.quad(Vec3(bd.minX, bd.height, bd.maxZ), Vec3(bd.maxX, bd.height, bd.maxZ), Vec3(bd.maxX, bd.height, bd.minZ), Vec3(bd.minX, bd.height, bd.minZ));
    }
    // Park trees as simple cones (street trees are too small to matter far away)
    for (int i = 0; i < world.parkTreeCount; ++i) {
        if (!inChunk(world, world.trees[i].pos, c)) continue;
        float sz = world.trees[i].size * 1.25f;
        b.color(46, 70, 34);
        b.cone(Vec3(world.trees[i].pos.x, 2.0f * sz, world.trees[i].pos.z), 3.2f * sz, 6.5f * sz, 4);
    }
}

// ======================================================================== cabin
namespace cabin {
static const Screen SCREENS[SCREEN_COUNT] = {
    {Vec3(0.09f, 0.90f, -0.31f), 0.340f, 0.249f, 536, 392},  // laptop (CAD), low on the console mount, turned toward the driver
    {Vec3(-0.38f, 0.885f, -0.60f), 0.330f, 0.116f, 340, 120}, // gauge cluster
    {Vec3(0.30f, 1.035f, -0.80f), 0.170f, 0.055f, 255, 82},   // radar unit on the dash top
    {Vec3(0.04f, 1.03f, -0.74f), 0.190f, 0.120f, 228, 144},   // GPS in the center of the dash
    {Vec3(0.06f, 0.70f, -0.50f), 0.150f, 0.080f, 225, 120},   // lightbar / siren controller
};
const Screen& screen(int i) { return SCREENS[i]; }
Vec3 windshieldPoint(float u, float v) {
    Vec3 bottom(u * 0.86f, 0.94f, -1.09f), top(u * 0.70f, 1.39f, -0.42f);
    return bottom + (top - bottom) * v;
}
void wiperBasis(Vec3* across, Vec3* up) {
    *across = Vec3(1, 0, 0);
    *up = (windshieldPoint(0, 1) - windshieldPoint(0, 0)).normalized();
}
Vec3 windshieldNormal() {
    Vec3 a, u;
    wiperBasis(&a, &u);
    Vec3 n = a.cross(u);
    return n.z > 0 ? n : n * -1.0f;   // into the cabin (toward +z, the driver)
}
void screenBasis(int i, Vec3* origin, Vec3* right, Vec3* down, Vec3* normal) {
    const Screen& s = SCREENS[i];
    Vec3 n = (EYE - s.center).normalized();
    if (i == CLUSTER) n = (Vec3(0, 0.25f, 1)).normalized();  // cluster sits upright in the dash
    Vec3 r = Vec3(0, 1, 0).cross(n).normalized();
    Vec3 up = n.cross(r).normalized();
    *right = r;
    *down = -up;
    *normal = n;
    *origin = s.center - r * (s.w * 0.5f) + up * (s.h * 0.5f);
}
}  // namespace cabin

// A flat rectangle facing the driver: the physical housing behind a screen.
static void screenHousing(MeshBuilder& b, int i, float border, float depth) {
    Vec3 o, r, d, n;
    cabin::screenBasis(i, &o, &r, &d, &n);
    const cabin::Screen& s = cabin::screen(i);
    Vec3 tl = o - r * border - d * border, tr = o + r * (s.w + border) - d * border;
    Vec3 br = o + r * (s.w + border) + d * (s.h + border), bl = o + d * (s.h + border) - r * border;
    Vec3 back = n * -depth;
    b.color(22, 23, 26);
    b.quad(bl, br, tr, tl);                                // bezel face (toward the driver)
    b.quad(tl + back, tr + back, br + back, bl + back);    // back
    b.quad(tl, tr, tr + back, tl + back);
    b.quad(br, bl, bl + back, br + back);
    b.quad(tr, br, br + back, tr + back);
    b.quad(bl, tl, tl + back, bl + back);
    // Screen glass, very slightly in front of the bezel (the HUD draws on top of this)
    b.color(6, 8, 12);
    Vec3 f = n * 0.001f;
    b.quad(o + d * s.h + f, o + r * s.w + d * s.h + f, o + r * s.w + f, o + f);
}

static void buildInterior(MeshData* m) {
    MeshBuilder b(m);
    // Dashboard: a soft, rounded molding instead of a slab
    b.color(38, 38, 42);
    {
        Vec3 C[2] = {Vec3(-0.92f, 0.76f, -0.80f), Vec3(0.92f, 0.76f, -0.80f)};
        float rz[2] = {0.26f, 0.26f}, ry[2] = {0.20f, 0.20f};
        int s0 = b.mark();
        b.tube(0, C, rz, ry, 2, 12, true, true, 0.55f);
        b.smoothFrom(s0, 50.0f);
    }
    b.color(30, 30, 33);
    b.roundedBox(Vec3(-0.62f, 0.90f, -0.76f), Vec3(-0.14f, 1.02f, -0.56f), 0.6f, 10);   // cluster hood
    b.color(46, 46, 50);
    b.box(Vec3(-0.90f, 0.62f, -0.56f), Vec3(-0.70f, 0.90f, -0.52f));        // left vent block
    b.color(20, 20, 22);
    for (int k = 0; k < 4; ++k) b.box(Vec3(-0.88f, 0.70f + k * 0.04f, -0.525f), Vec3(-0.72f, 0.715f + k * 0.04f, -0.515f));
    // Steering column
    b.color(28, 28, 30);
    b.beam(Vec3(-0.38f, 0.74f, -0.60f), cabin::WHEEL_CENTER + Vec3(0, -0.02f, -0.04f), 0.09f);
    // Center console with the equipment
    b.color(34, 34, 37);
    b.box(Vec3(-0.12f, 0.28f, -0.62f), Vec3(0.22f, 0.62f, 0.45f), true);
    // Laptop mount: pole and keyboard tray
    b.color(50, 50, 54);
    b.beam(Vec3(0.06f, 0.62f, -0.06f), Vec3(0.09f, 0.77f, -0.18f), 0.035f);
    b.color(28, 29, 32);
    b.quad(Vec3(-0.07f, 0.77f, 0.0f), Vec3(0.27f, 0.77f, -0.04f), Vec3(0.25f, 0.79f, -0.24f), Vec3(-0.09f, 0.79f, -0.20f));
    b.color(60, 62, 66);
    for (int row = 0; row < 4; ++row)
        for (int k = 0; k < 9; ++k) {
            float x = -0.06f + k * 0.034f, z = -0.19f + row * 0.04f;
            b.box(Vec3(x, 0.791f, z), Vec3(x + 0.026f, 0.799f, z + 0.03f));
        }
    screenHousing(b, cabin::LAPTOP, 0.015f, 0.012f);
    screenHousing(b, cabin::CLUSTER, 0.008f, 0.03f);
    screenHousing(b, cabin::RADAR, 0.012f, 0.06f);
    screenHousing(b, cabin::GPS, 0.010f, 0.025f);
    screenHousing(b, cabin::CONSOLE, 0.01f, 0.05f);
    // Radio handset hanging on the dash
    b.color(18, 18, 20);
    b.box(Vec3(0.30f, 0.70f, -0.56f), Vec3(0.36f, 0.82f, -0.52f));
    b.beam(Vec3(0.33f, 0.70f, -0.54f), Vec3(0.22f, 0.55f, -0.50f), 0.012f);
    // A-pillars, B-pillars, roof liner, sun visors, rear-view mirror
    b.color(70, 68, 64);
    for (int sd = -1; sd <= 1; sd += 2) {
        b.beam(Vec3(sd * 0.90f, 0.93f, -1.10f), Vec3(sd * 0.73f, 1.40f, -0.40f), 0.07f);
        b.beam(Vec3(sd * 0.91f, 0.93f, 0.85f), Vec3(sd * 0.74f, 1.40f, 0.82f), 0.12f);
    }
    b.color(118, 114, 106);
    b.quad(Vec3(-0.76f, 1.39f, -0.42f), Vec3(0.76f, 1.39f, -0.42f), Vec3(0.76f, 1.39f, 1.20f), Vec3(-0.76f, 1.39f, 1.20f));
    b.color(96, 92, 86);
    b.box(Vec3(-0.70f, 1.33f, -0.44f), Vec3(-0.12f, 1.37f, -0.26f));
    b.box(Vec3(0.12f, 1.33f, -0.44f), Vec3(0.70f, 1.37f, -0.26f));
    b.color(20, 20, 22);
    b.box(Vec3(-0.13f, 1.26f, -0.52f), Vec3(0.13f, 1.33f, -0.48f));
    b.beam(Vec3(0, 1.33f, -0.50f), Vec3(0, 1.39f, -0.47f), 0.02f);
    b.color(150, 160, 175);
    b.quad(Vec3(-0.12f, 1.27f, -0.479f), Vec3(0.12f, 1.27f, -0.479f), Vec3(0.12f, 1.32f, -0.479f), Vec3(-0.12f, 1.32f, -0.479f));
    // Door panels with armrests and window sills
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = sd * 0.90f;
        b.color(44, 44, 48);
        if (sd < 0) b.quad(Vec3(x, 0.28f, 1.10f), Vec3(x, 0.28f, -0.62f), Vec3(x, 0.92f, -0.62f), Vec3(x, 0.92f, 1.10f));
        else b.quad(Vec3(x, 0.28f, -0.62f), Vec3(x, 0.28f, 1.10f), Vec3(x, 0.92f, 1.10f), Vec3(x, 0.92f, -0.62f));
        b.color(32, 32, 35);
        b.box(Vec3(sd < 0 ? x : x - 0.08f, 0.90f, -0.62f), Vec3(sd < 0 ? x + 0.08f : x, 0.95f, 1.10f), true);
        b.box(Vec3(sd < 0 ? x : x - 0.10f, 0.62f, -0.30f), Vec3(sd < 0 ? x + 0.10f : x, 0.68f, 0.30f), true);
        b.color(140, 140, 145);
        b.box(Vec3(sd < 0 ? x : x - 0.03f, 0.78f, -0.45f), Vec3(sd < 0 ? x + 0.03f : x, 0.80f, -0.36f));  // door handle
    }
    // Passenger seat (visible when looking right) and a shotgun lock between the seats
    b.color(36, 36, 40);
    b.roundedBox(Vec3(0.20f, 0.40f, -0.25f), Vec3(0.68f, 0.60f, 0.30f), 0.6f, 10);
    b.roundedBox(Vec3(0.22f, 0.55f, 0.22f), Vec3(0.66f, 1.25f, 0.42f), 0.6f, 10);
    b.roundedBox(Vec3(0.32f, 1.24f, 0.27f), Vec3(0.56f, 1.42f, 0.39f), 0.6f, 10);
    b.color(28, 28, 31);
    for (int k = 0; k < 4; ++k) b.box(Vec3(0.24f + k * 0.11f, 0.6f, 0.215f), Vec3(0.245f + k * 0.11f, 1.2f, 0.22f));  // stitching
    b.color(25, 25, 27);
    b.beam(Vec3(0.0f, 0.62f, 0.10f), Vec3(0.0f, 1.20f, 0.18f), 0.04f);
    // Prisoner partition behind the front seats: frame + cage bars
    b.color(30, 30, 33);
    b.box(Vec3(-0.85f, 0.95f, 0.74f), Vec3(0.85f, 1.00f, 0.78f));
    b.box(Vec3(-0.80f, 1.33f, 0.74f), Vec3(0.80f, 1.38f, 0.78f));
    for (int k = 0; k <= 16; ++k) {
        float x = -0.80f + k * 0.1f;
        b.box(Vec3(x - 0.006f, 1.00f, 0.755f), Vec3(x + 0.006f, 1.33f, 0.765f));
    }
    for (int k = 0; k < 4; ++k) b.box(Vec3(-0.80f, 1.06f + k * 0.08f, 0.755f), Vec3(0.80f, 1.07f + k * 0.08f, 0.765f));
    b.color(26, 26, 28);
    b.quad(Vec3(-0.9f, 0.28f, 0.78f), Vec3(0.9f, 0.28f, 0.78f), Vec3(0.9f, 0.95f, 0.78f), Vec3(-0.9f, 0.95f, 0.78f));
    // Floor
    b.color(24, 24, 26);
    b.quad(Vec3(-0.9f, 0.27f, 0.78f), Vec3(0.9f, 0.27f, 0.78f), Vec3(0.9f, 0.27f, -1.0f), Vec3(-0.9f, 0.27f, -1.0f));
    b.finish();
}

static void buildSteering(MeshData* m) {
    // Built around (0,0,0) in the wheel plane (XY), facing +Z (toward the driver).
    MeshBuilder b(m);
    const int SEG = 24, TUBE = 8;
    const float R = cabin::WHEEL_RADIUS, r = 0.017f;
    // Leather rim: a real torus
    b.color(24, 24, 26);
    int s0 = b.mark();
    for (int i = 0; i < SEG; ++i) {
        float a0 = TWO_PI * i / SEG, a1 = TWO_PI * (i + 1) / SEG;
        for (int k = 0; k < TUBE; ++k) {
            float t0 = TWO_PI * k / TUBE, t1 = TWO_PI * (k + 1) / TUBE;
            #define TP(A, T) Vec3(cosf(A) * (R + cosf(T) * r), sinf(A) * (R + cosf(T) * r), sinf(T) * r)
            Vec3 p00 = TP(a0, t0), p01 = TP(a0, t1), p10 = TP(a1, t0), p11 = TP(a1, t1);
            #undef TP
            Vec3 out = (p00 + p11) * 0.5f - Vec3(cosf((a0 + a1) * 0.5f) * R, sinf((a0 + a1) * 0.5f) * R, 0);
            Vec3 n = (p10 - p00).cross(p01 - p00);
            if (n.dot(out) >= 0) b.quad(p00, p10, p11, p01); else b.quad(p01, p11, p10, p00);
        }
    }
    b.smoothFrom(s0, 60.0f);
    // Spokes and airbag hub
    b.color(34, 34, 37);
    b.beam(Vec3(-R, 0, 0), Vec3(-0.06f, 0, 0), 0.03f);
    b.beam(Vec3(R, 0, 0), Vec3(0.06f, 0, 0), 0.03f);
    b.beam(Vec3(0, -R, 0), Vec3(0, -0.05f, 0), 0.03f);
    b.color(30, 30, 33);
    b.roundedBox(Vec3(-0.075f, -0.065f, -0.03f), Vec3(0.075f, 0.055f, 0.04f), 0.6f, 10);
    b.color(170, 170, 175, MAT_CHROME);
    b.roundedBox(Vec3(-0.014f, -0.012f, 0.038f), Vec3(0.014f, 0.014f, 0.045f), 0.5f, 6);
    // Gloved hands at 10 and 2 with uniform sleeves
    for (int sd = -1; sd <= 1; sd += 2) {
        float ang = sd < 0 ? PI * 0.83f : PI * 0.17f;
        Vec3 h(cosf(ang) * R, sinf(ang) * R, 0.0f);
        b.color(20, 20, 22);
        b.roundedBox(h + Vec3(-0.04f, -0.045f, -0.03f), h + Vec3(0.04f, 0.04f, 0.05f), 0.6f, 8);
        b.color(22, 26, 44);
        Vec3 C[3] = {h + Vec3(0, -0.02f, 0.05f), h + Vec3(sd * 0.015f, -0.045f, 0.10f), h + Vec3(sd * 0.03f, -0.07f, 0.15f)};
        float rr[3] = {0.032f, 0.036f, 0.04f};
        int s1 = b.mark();
        b.tube(2, C, rr, rr, 3, 8, false, false);
        b.smoothFrom(s1, 60.0f);
    }
    b.finish();
}

// ======================================================================== library
MeshLibrary::MeshLibrary() : gpuManaged(false), ps1People(false) {
    for (int i = 0; i < MESH_COUNT; ++i) meshes[i] = MeshData();
    for (int c = 0; c < CHUNK_COUNT; ++c) chunkState[c] = CH_EMPTY;
}

MeshLibrary::~MeshLibrary() {
    for (int i = 0; i < MESH_COUNT; ++i) {
        free(meshes[i].vertices);
        free(meshes[i].indices);
    }
}

void MeshLibrary::alloc(int id, int maxVerts, int maxIndices) {
    MeshData& m = meshes[id];
    free(m.vertices);
    free(m.indices);
    m.vertices = (Vertex*)malloc(sizeof(Vertex) * maxVerts);
    m.indices = (uint16_t*)malloc(sizeof(uint16_t) * maxIndices);
    m.vertexCap = maxVerts;
    m.indexCap = maxIndices;
    m.vertexCount = m.indexCount = 0;
}

void MeshLibrary::build(const World& world) {
    for (int id = 0; id < MESH_FIXED_COUNT; ++id) alloc(id, 8000, 12000);
    for (int model = 0; model < MODEL_COUNT; ++model) buildCarModel(&meshes[MESH_CAR_POLICE + model], model);
    buildTowBed(&meshes[MESH_TOW_BED]);
    buildAlloyWheel(&meshes[MESH_WHEEL]);
    buildSteelWheel(&meshes[MESH_WHEEL_STEEL]);
    buildPeople(*this);
    buildEffects(*this);
    buildInterior(&meshes[MESH_INTERIOR]);
    buildShopDoor(&meshes[MESH_DOOR]);
    buildShopDoorGlass(&meshes[MESH_DOOR_GLASS]);
    buildCellDoor(&meshes[MESH_CELL_DOOR]);
    buildRankMark(&meshes[MESH_RANK_MARK]);
    buildSupportUnits(*this);
    for (int i = 0; i < World::MAX_INTERIORS; ++i) {
        if (i >= world.interiorCount) continue;
        alloc(MESH_ROOM0 + i, 40000, 60000);
        MeshBuilder rb(&meshes[MESH_ROOM0 + i]);
        buildRoom(rb, world, i);
        rb.finish();
        weldAndTrim(meshes[MESH_ROOM0 + i]);
    }
    buildSteering(&meshes[MESH_STEERING]);

    // Far versions of every chunk stay loaded; detailed chunks stream in around the player.
    for (int c = 0; c < CHUNK_COUNT; ++c) {
        alloc(MESH_LOD0 + c, 20000, 30000);
        MeshBuilder b(&meshes[MESH_LOD0 + c]);
        buildChunkLod(b, world, c % CHUNKS_X, c / CHUNKS_X);
        b.finish();
        weldAndTrim(meshes[MESH_LOD0 + c]);
        chunkState[c] = CH_EMPTY;
    }
    alloc(MESH_OUTSKIRTS, 12000, 18000);
    MeshBuilder ob(&meshes[MESH_OUTSKIRTS]);
    buildOutskirts(ob, world);
    ob.finish();

    // Share identical vertices (smooth surfaces repeat each corner up to 4 times).
    for (int i = 0; i < MESH_COUNT; ++i) if (!isChunkMesh(i)) weld(meshes[i]);

    // Give back unused memory (the PS3 only has 256 MB of main RAM).
    for (int i = 0; i < MESH_COUNT; ++i) {
        MeshData& m = meshes[i];
        if (m.vertexCount == 0 || isChunkMesh(i)) continue;
        Vertex* v = (Vertex*)realloc(m.vertices, sizeof(Vertex) * m.vertexCount);
        uint16_t* ix = (uint16_t*)realloc(m.indices, sizeof(uint16_t) * m.indexCount);
        if (v) m.vertices = v;
        if (ix) m.indices = ix;
        m.vertexCap = m.vertexCount;
        m.indexCap = m.indexCount;
    }
}

void MeshLibrary::weldAndTrim(MeshData& m) {
    weld(m);
    if (m.vertexCount == 0 || m.indexCount == 0) {
        free(m.vertices); free(m.indices);
        m.vertices = 0; m.indices = 0;
        m.vertexCount = m.indexCount = m.vertexCap = m.indexCap = 0;
        return;
    }
    Vertex* v = (Vertex*)realloc(m.vertices, sizeof(Vertex) * m.vertexCount);
    uint16_t* ix = (uint16_t*)realloc(m.indices, sizeof(uint16_t) * m.indexCount);
    if (v) m.vertices = v;
    if (ix) m.indices = ix;
    m.vertexCap = m.vertexCount;
    m.indexCap = m.indexCount;
}

// ---- streaming of detailed chunks
float MeshLibrary::BUILD_RADIUS = 470.0f;
float MeshLibrary::EVICT_RADIUS = 640.0f;
float MeshLibrary::DETAIL_DRAW = 440.0f;
float MeshLibrary::FAR_DRAW = 1400.0f;
float MeshLibrary::chunkDistance(const World& w, int c, const Vec2& p) {
    float x0, z0, x1, z1;
    chunkRect(w, c % CHUNKS_X, c / CHUNKS_X, &x0, &z0, &x1, &z1);
    float dx = maxf(maxf(x0 - p.x, 0.0f), p.x - x1), dz = maxf(maxf(z0 - p.z, 0.0f), p.z - z1);
    return sqrtf(dx * dx + dz * dz);
}

void MeshLibrary::buildChunk(const World& world, int c) {
    int id = MESH_CHUNK0 + c;
    alloc(id, 60000, 96000);
    MeshBuilder b(&meshes[id]);
    buildChunkDetail(b, world, c % CHUNKS_X, c / CHUNKS_X);
    b.finish();
    weldAndTrim(meshes[id]);
}

int MeshLibrary::nextChunkToBuild(const World& world, const Vec2& p, const Vec2& look) const {
    int best = -1;
    float bestD = 1e30f;
    for (int c = 0; c < CHUNK_COUNT; ++c) {
        if (chunkState[c] != CH_EMPTY) continue;
        float d = chunkDistance(world, c, p);
        if (d >= BUILD_RADIUS) continue;
        float score = minf(d * 1.6f, chunkDistance(world, c, look));   // ahead first, but not at any cost
        if (score < bestD) { bestD = score; best = c; }
    }
    return best;
}

int MeshLibrary::chunksToEvict(const World& world, const Vec2& p, int* out, int maxOut) const {
    int n = 0;
    for (int c = 0; c < CHUNK_COUNT && n < maxOut; ++c) {
        if (chunkState[c] != CH_READY && chunkState[c] != CH_ON_GPU) continue;
        if (chunkDistance(world, c, p) > EVICT_RADIUS) out[n++] = c;
    }
    return n;
}

void MeshLibrary::dropChunk(int c) {
    MeshData& m = meshes[MESH_CHUNK0 + c];
    free(m.vertices);
    free(m.indices);
    m = MeshData();
    chunkState[c] = CH_EMPTY;
}

void MeshLibrary::releaseChunkCpu(int c) {
    MeshData& m = meshes[MESH_CHUNK0 + c];
    free(m.vertices);
    free(m.indices);
    m.vertices = 0;
    m.indices = 0;
    m.vertexCap = m.indexCap = 0;
}

int MeshLibrary::streamSync(const World& world, const Vec2& p, int maxBuilds) {
    int ev[CHUNK_COUNT];
    int n = chunksToEvict(world, p, ev, CHUNK_COUNT);
    for (int i = 0; i < n; ++i) dropChunk(ev[i]);
    int built = 0;
    while (built < maxBuilds) {
        int c = nextChunkToBuild(world, p);
        if (c < 0) break;
        buildChunk(world, c);
        chunkState[c] = CH_READY;
        built++;
    }
    return built;
}

bool MeshLibrary::detailDrawable(int c) const {
    int st = chunkState[c];
    return st == CH_ON_GPU || (st == CH_READY && !gpuManaged);
}

int MeshLibrary::residentChunkBytes() const {
    int n = 0;
    for (int c = 0; c < CHUNK_COUNT; ++c) {
        if (chunkState[c] != CH_READY && chunkState[c] != CH_ON_GPU) continue;
        const MeshData& m = meshes[MESH_CHUNK0 + c];
        n += m.vertexCount * (int)sizeof(Vertex) + m.indexCount * 2;
    }
    return n;
}

void MeshLibrary::releaseMeshCpu(int i) {
    if (i < 0 || i >= MESH_COUNT) return;
    free(meshes[i].vertices);
    free(meshes[i].indices);
    meshes[i].vertices = 0;
    meshes[i].indices = 0;
    meshes[i].vertexCap = meshes[i].indexCap = 0;
}

void MeshLibrary::releaseGeometry() {
    // Keep counts and bounds (used for culling), drop the CPU copies once they're on the GPU.
    // Streamed chunks are handled one by one (releaseChunkCpu).
    for (int i = 0; i < MESH_COUNT; ++i) {
        if (i >= MESH_CHUNK0 && i < MESH_CHUNK0 + CHUNK_COUNT) continue;
        free(meshes[i].vertices);
        free(meshes[i].indices);
        meshes[i].vertices = 0;
        meshes[i].indices = 0;
        meshes[i].vertexCap = meshes[i].indexCap = 0;
    }
}

void MeshLibrary::weld(MeshData& m) {
    int n = m.vertexCount;
    if (n <= 0) return;
    int size = 1;
    while (size < n * 2) size <<= 1;
    int* table = (int*)malloc(sizeof(int) * size);
    int* remap = (int*)malloc(sizeof(int) * n);
    for (int i = 0; i < size; ++i) table[i] = -1;
    int unique = 0;
    for (int i = 0; i < n; ++i) {
        const uint8_t* bytes = (const uint8_t*)&m.vertices[i];
        uint32_t h = 2166136261u;
        for (size_t k = 0; k < sizeof(Vertex); ++k) h = (h ^ bytes[k]) * 16777619u;
        int slot = (int)(h & (uint32_t)(size - 1));
        while (true) {
            int t = table[slot];
            if (t < 0) {
                m.vertices[unique] = m.vertices[i];
                table[slot] = unique;
                remap[i] = unique++;
                break;
            }
            if (memcmp(&m.vertices[t], &m.vertices[i], sizeof(Vertex)) == 0) { remap[i] = t; break; }
            slot = (slot + 1) & (size - 1);
        }
    }
    for (int k = 0; k < m.indexCount; ++k) m.indices[k] = (uint16_t)remap[m.indices[k]];
    m.vertexCount = unique;
    free(table);
    free(remap);
}

int MeshLibrary::memoryBytes() const {
    int n = 0;
    for (int i = 0; i < MESH_COUNT; ++i) n += meshes[i].vertexCap * (int)sizeof(Vertex) + meshes[i].indexCap * 2;
    return n;
}

int MeshLibrary::totalVertices() const {
    int n = 0;
    for (int i = 0; i < MESH_COUNT; ++i) n += meshes[i].vertexCount;
    return n;
}

int MeshLibrary::totalTriangles() const {
    int n = 0;
    for (int i = 0; i < MESH_COUNT; ++i) n += meshes[i].indexCount / 3;
    return n;
}
