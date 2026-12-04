#include "Mesh.h"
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
};
const CarShape& carShape(int model) {
    if (model < 0 || model >= MODEL_COUNT) model = MODEL_SEDAN;
    return SHAPES[model];
}

// ======================================================================== effects
static void buildEffects(MeshLibrary& lib) {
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

static void buildBuilding(MeshBuilder& b, const World& w, const Building& bd) {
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
        // Lobby canopy
        b.colorf(0.15f, 0.15f, 0.16f);
        faceBox(b, face, width * 0.3f, width * 0.7f, 4.2f, 4.45f, 0.0f, 2.6f);
        b.colorf(0.85f, 0.85f, 0.80f, MAT_GLOW);
        faceBox(b, face, width * 0.32f, width * 0.68f, 4.15f, 4.2f, 0.2f, 2.4f, false);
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

static int chunkIndexFor(const World& w, const Vec2& p) {
    int cx = (int)floorf((p.x + World::AVENUE_SPACING * 0.5f) / World::AVENUE_SPACING);
    int cz = (int)floorf((p.z + World::STREET_SPACING * 0.5f) / World::STREET_SPACING);
    if (cx < 0) cx = 0;
    if (cx >= World::AVENUES) cx = World::AVENUES - 1;
    if (cz < 0) cz = 0;
    if (cz >= World::STREETS) cz = World::STREETS - 1;
    (void)w;
    return cz * World::AVENUES + cx;
}

// Ground, roads and markings belonging to the chunk around intersection (a, s).
static void buildChunkGround(MeshBuilder& b, const World& w, int a, int s) {
    const float R = World::ROAD_HALF, S = World::SIDEWALK;
    float cx = w.avenueX(a), cz = w.streetZ(s);
    float hx = World::AVENUE_SPACING * 0.5f, hz = World::STREET_SPACING * 0.5f;
    // Asphalt under the whole chunk area (blocks sit on top of it).
    float x0 = maxf(cx - hx, w.minX()), x1 = minf(cx + hx, w.maxX());
    float z0 = maxf(cz - hz, w.minZ()), z1 = minf(cz + hz, w.maxZ());
    b.color(78, 78, 82, MAT_ASPHALT);
    b.quad(Vec3(x0, 0, z1), Vec3(x1, 0, z1), Vec3(x1, 0, z0), Vec3(x0, 0, z0), x0, z1, x1, z0);

    // Double yellow center lines, stopping before the crosswalks.
    b.color(225, 185, 40);
    float stop = R + 3.2f;
    // Avenue (north-south) through this node
    for (int side = -1; side <= 1; side += 2) {
        float lx = cx + side * 0.16f;
        if (z0 < cz - stop) b.quad(Vec3(lx - 0.06f, 0.02f, cz - stop), Vec3(lx + 0.06f, 0.02f, cz - stop),
                                   Vec3(lx + 0.06f, 0.02f, z0), Vec3(lx - 0.06f, 0.02f, z0));
        if (z1 > cz + stop) b.quad(Vec3(lx - 0.06f, 0.02f, z1), Vec3(lx + 0.06f, 0.02f, z1),
                                   Vec3(lx + 0.06f, 0.02f, cz + stop), Vec3(lx - 0.06f, 0.02f, cz + stop));
    }
    // Street (east-west)
    for (int side = -1; side <= 1; side += 2) {
        float lz = cz + side * 0.16f;
        if (x0 < cx - stop) b.quad(Vec3(x0, 0.02f, lz + 0.06f), Vec3(cx - stop, 0.02f, lz + 0.06f),
                                   Vec3(cx - stop, 0.02f, lz - 0.06f), Vec3(x0, 0.02f, lz - 0.06f));
        if (x1 > cx + stop) b.quad(Vec3(cx + stop, 0.02f, lz + 0.06f), Vec3(x1, 0.02f, lz + 0.06f),
                                   Vec3(x1, 0.02f, lz - 0.06f), Vec3(cx + stop, 0.02f, lz - 0.06f));
    }
    // Crosswalk stripes on all four approaches, plus stop lines.
    b.color(225, 225, 220);
    for (int dir = 0; dir < 4; ++dir) {
        bool ns = dir < 2;
        float sgn = (dir % 2) ? 1.0f : -1.0f;
        if (ns && (cz + sgn * R < w.minZ() || cz + sgn * R > w.maxZ())) continue;
        if (!ns && (cx + sgn * R < w.minX() || cx + sgn * R > w.maxX())) continue;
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
    (void)S;
}

// Sidewalk slab and curb around a block (a..a+1, s..s+1).
static void buildBlockSidewalk(MeshBuilder& b, const World& w, int a, int s) {
    const float R = World::ROAD_HALF;
    float x0 = w.avenueX(a) + R, x1 = w.avenueX(a + 1) - R;
    float z0 = w.streetZ(s) + R, z1 = w.streetZ(s + 1) - R;
    const float top = 0.15f;
    bool park = a == w.parkBlockA && s == w.parkBlockS;
    b.color(150, 148, 142, MAT_SIDEWALK);
    // Top surface
    b.quad(Vec3(x0, top, z1), Vec3(x1, top, z1), Vec3(x1, top, z0), Vec3(x0, top, z0), x0, z1, x1, z0);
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
    // Big ground plane under everything, a river on the west side, and a distant skyline.
    const float far = 1600.0f;
    b.color(88, 86, 80);
    float cx = (w.minX() + w.maxX()) * 0.5f, cz = (w.minZ() + w.maxZ()) * 0.5f;
    b.quad(Vec3(w.minX() - 30.0f, -0.05f, cz + far), Vec3(cx + far, -0.05f, cz + far),
           Vec3(cx + far, -0.05f, cz - far), Vec3(w.minX() - 30.0f, -0.05f, cz - far));
    // River (Hudson-like) to the west
    b.color(40, 62, 72, MAT_WATER);
    b.quad(Vec3(cx - far, -0.6f, cz + far), Vec3(w.minX() - 6.0f, -0.6f, cz + far),
           Vec3(w.minX() - 6.0f, -0.6f, cz - far), Vec3(cx - far, -0.6f, cz - far));
    // River wall and railing
    b.color(110, 108, 100);
    b.box(Vec3(w.minX() - 6.0f, -0.6f, w.minZ() - 300.0f), Vec3(w.minX() - 0.5f, 0.15f, w.maxZ() + 300.0f));
    b.color(30, 34, 32);
    b.box(Vec3(w.minX() - 1.2f, 0.15f, w.minZ() - 300.0f), Vec3(w.minX() - 1.0f, 1.1f, w.maxZ() + 300.0f), true);
    // Jersey barriers along the north, south and east edges of the playable area
    b.color(165, 162, 155);
    b.box(Vec3(w.minX(), 0, w.minZ() - 1.0f), Vec3(w.maxX(), 0.85f, w.minZ() - 0.4f));
    b.box(Vec3(w.minX(), 0, w.maxZ() + 0.4f), Vec3(w.maxX(), 0.85f, w.maxZ() + 1.0f));
    b.box(Vec3(w.maxX() + 0.4f, 0, w.minZ()), Vec3(w.maxX() + 1.0f, 0.85f, w.maxZ()));
    // Distant skyline blocks (fog hides their simplicity)
    Rng rng(777);
    for (int i = 0; i < 140 && !b.full(); ++i) {
        float ang = rng.range(-PI * 0.45f, PI * 1.45f);   // everywhere except straight across the river
        Vec2 dir(cosf(ang), sinf(ang));
        if (dir.x < -0.3f) continue;
        float dist = rng.range(150.0f, 700.0f);
        Vec2 c = Vec2(cx, cz) + dir * (dist + 420.0f);
        if (c.x > w.minX() - 20 && c.x < w.maxX() + 20 && c.z > w.minZ() - 20 && c.z < w.maxZ() + 20) continue;
        float sz = rng.range(20.0f, 45.0f), h = rng.range(30.0f, 200.0f);
        float g = rng.range(0.35f, 0.6f);
        b.colorf(g * 0.9f, g * 0.95f, g, h > 90.0f ? MAT_CURTAIN : MAT_WINDOWS);
        b.box(Vec3(c.x - sz, 0, c.z - sz), Vec3(c.x + sz, h, c.z + sz), true, false, true);
    }
    // Far shore across the river (New Jersey-ish palisades)
    b.color(70, 78, 62);
    b.box(Vec3(w.minX() - 700.0f, -0.6f, cz - far), Vec3(w.minX() - 560.0f, 25.0f, cz + far));
}

// ======================================================================== cabin
namespace cabin {
static const Screen SCREENS[SCREEN_COUNT] = {
    {Vec3(0.13f, 0.90f, -0.30f), 0.340f, 0.249f, 536, 392},  // laptop (CAD), low on the console mount
    {Vec3(-0.38f, 0.885f, -0.60f), 0.330f, 0.116f, 340, 120}, // gauge cluster
    {Vec3(0.30f, 1.035f, -0.80f), 0.170f, 0.055f, 255, 82},   // radar unit on the dash top
    {Vec3(0.04f, 1.03f, -0.74f), 0.190f, 0.120f, 228, 144},   // GPS in the center of the dash
    {Vec3(0.06f, 0.70f, -0.50f), 0.150f, 0.080f, 225, 120},   // lightbar / siren controller
};
const Screen& screen(int i) { return SCREENS[i]; }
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
    b.beam(Vec3(0.10f, 0.62f, -0.06f), Vec3(0.13f, 0.77f, -0.18f), 0.035f);
    b.color(28, 29, 32);
    b.quad(Vec3(-0.03f, 0.77f, 0.0f), Vec3(0.31f, 0.77f, -0.04f), Vec3(0.29f, 0.79f, -0.24f), Vec3(-0.05f, 0.79f, -0.20f));
    b.color(60, 62, 66);
    for (int row = 0; row < 4; ++row)
        for (int k = 0; k < 9; ++k) {
            float x = -0.02f + k * 0.034f, z = -0.19f + row * 0.04f;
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
MeshLibrary::MeshLibrary() {
    for (int i = 0; i < MESH_COUNT; ++i) meshes[i] = MeshData();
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
    buildAlloyWheel(&meshes[MESH_WHEEL]);
    buildSteelWheel(&meshes[MESH_WHEEL_STEEL]);
    buildPeople(*this);
    buildEffects(*this);
    buildInterior(&meshes[MESH_INTERIOR]);
    buildShopDoor(&meshes[MESH_DOOR]);
    for (int i = 0; i < World::MAX_INTERIORS; ++i) {
        if (i >= world.interiorCount) continue;
        alloc(MESH_ROOM0 + i, 40000, 60000);
        MeshBuilder rb(&meshes[MESH_ROOM0 + i]);
        buildRoom(rb, world, i);
        rb.finish();
        weldAndTrim(meshes[MESH_ROOM0 + i]);
    }
    buildSteering(&meshes[MESH_STEERING]);

    // Largest chunk is ~6k vertices; leave headroom. Buffers are shrunk to fit afterwards.
    for (int c = 0; c < CHUNK_COUNT; ++c) alloc(MESH_CHUNK0 + c, 40000, 60000);
    alloc(MESH_OUTSKIRTS, 12000, 18000);

    for (int s = 0; s < World::STREETS; ++s)
        for (int a = 0; a < World::AVENUES; ++a) {
            MeshBuilder b(&meshes[chunkMesh(a, s)]);
            buildChunkGround(b, world, a, s);
            // Fire hydrants at two corners of each intersection
            Vec2 n = world.nodePos(Node{a, s});
            float o = World::ROAD_HALF + 1.0f;
            if (a + 1 < World::AVENUES && s + 1 < World::STREETS) buildHydrant(b, n + Vec2(o, o));
            if (a > 0 && s > 0) buildHydrant(b, n + Vec2(-o, -o));
            // Traffic signals on two opposite corners: avenues green, cross streets red.
            float c = World::ROAD_HALF + 0.9f;
            if (a + 1 < World::AVENUES && s > 0) {
                buildTrafficSignal(b, n + Vec2(c, -c), 3, true);    // arm reaches west over the avenue
            }
            if (a > 0 && s + 1 < World::STREETS) {
                buildTrafficSignal(b, n + Vec2(-c, c), 0, false);   // arm reaches north over the street
            }
            // Corner furniture, varied by a hash of the intersection
            uint32_t h = (uint32_t)(a * 73856093u) ^ (uint32_t)(s * 19349663u);
            float side = World::ROAD_HALF + 2.0f;
            if (a + 1 < World::AVENUES && s + 1 < World::STREETS) {
                buildTrashCan(b, n + Vec2(side + 1.5f, side));
                if (h % 3 == 0) buildMailbox(b, n + Vec2(side + 3.0f, side + 0.5f), 0.0f);
                if (h % 4 == 1) {
                    buildNewsBox(b, n + Vec2(side, side + 2.2f), PI * 1.5f, (int)(h >> 4));
                    buildNewsBox(b, n + Vec2(side, side + 3.0f), PI * 1.5f, (int)(h >> 6));
                }
            }
            if (a > 0 && s + 1 < World::STREETS && h % 5 == 2)
                buildSubwayEntrance(b, n + Vec2(-(World::ROAD_HALF + 2.3f), World::ROAD_HALF + 9.0f), PI);
            // Manholes along the avenue
            if (s + 1 < World::STREETS) buildManhole(b, n + Vec2(1.2f, 25.0f + (h % 20)));
        }
    for (int a = 0; a + 1 < World::AVENUES; ++a)
        for (int s = 0; s + 1 < World::STREETS; ++s) {
            Vec2 c((world.avenueX(a) + world.avenueX(a + 1)) * 0.5f, (world.streetZ(s) + world.streetZ(s + 1)) * 0.5f);
            MeshBuilder b(&meshes[MESH_CHUNK0 + chunkIndexFor(world, c)]);
            buildBlockSidewalk(b, world, a, s);
        }
    for (int i = 0; i < world.buildingCount; ++i) {
        const Building& bd = world.buildings[i];
        Vec2 c((bd.minX + bd.maxX) * 0.5f, (bd.minZ + bd.maxZ) * 0.5f);
        MeshBuilder b(&meshes[MESH_CHUNK0 + chunkIndexFor(world, c)]);
        buildBuilding(b, world, bd);
    }
    for (int i = 0; i < world.lampCount; ++i) {
        MeshBuilder b(&meshes[MESH_CHUNK0 + chunkIndexFor(world, world.lamps[i].pos)]);
        buildLamp(b, world.lamps[i]);
    }
    for (int i = 0; i < world.ventCount; ++i) {
        MeshBuilder b(&meshes[MESH_CHUNK0 + chunkIndexFor(world, world.steamVents[i])]);
        buildSteamStack(b, world.steamVents[i]);
    }
    for (int i = 0; i < world.treeCount; ++i) {
        MeshBuilder b(&meshes[MESH_CHUNK0 + chunkIndexFor(world, world.trees[i].pos)]);
        if (i < world.parkTreeCount) buildStreetTree(b, world.trees[i].pos, world.trees[i].size * 1.25f);
        else buildStreetTree(b, world.trees[i].pos, world.trees[i].size);
    }
    for (int c = 0; c < CHUNK_COUNT; ++c) { MeshBuilder b(&meshes[MESH_CHUNK0 + c]); b.finish(); }
    MeshBuilder ob(&meshes[MESH_OUTSKIRTS]);
    buildOutskirts(ob, world);
    ob.finish();

    // Share identical vertices (smooth surfaces repeat each corner up to 4 times).
    for (int i = 0; i < MESH_COUNT; ++i) weld(meshes[i]);

    // Give back unused memory (the PS3 only has 256 MB of main RAM).
    for (int i = 0; i < MESH_COUNT; ++i) {
        MeshData& m = meshes[i];
        if (m.vertexCount == 0) continue;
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
    if (m.vertexCount == 0) return;
    Vertex* v = (Vertex*)realloc(m.vertices, sizeof(Vertex) * m.vertexCount);
    uint16_t* ix = (uint16_t*)realloc(m.indices, sizeof(uint16_t) * m.indexCount);
    if (v) m.vertices = v;
    if (ix) m.indices = ix;
    m.vertexCap = m.vertexCount;
    m.indexCap = m.indexCount;
}

void MeshLibrary::releaseGeometry() {
    // Keep counts and bounds (used for culling), drop the CPU copies once they're on the GPU.
    for (int i = 0; i < MESH_COUNT; ++i) {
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
