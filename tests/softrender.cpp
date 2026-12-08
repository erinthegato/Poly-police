// Developer preview: renders the same draw lists the PS3 uses with a simple CPU
// rasterizer and writes PPM screenshots. Shading mirrors shaders/world.fcg roughly.
//   make -f tests/Makefile.pc preview
#include "../source/game/Game.h"
#include "../source/render/Scene.h"
#include "../source/render/FontData.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../source/render/Models.h"
#include <math.h>

static const int W = 960, H = 540;
static float color[W * H * 3];
static float depth[W * H];

struct CV { float x, y, z, w; Vec3 wp, n; float u, v; float r, g, b, a; };

static float fractf(float x) { return x - floorf(x); }
static Vec3 mul3(const Vec3& a, const Vec3& b) { return Vec3(a.x * b.x, a.y * b.y, a.z * b.z); }

static Vec3 shade(const Scene& sc, const DrawItem& it, const CV& v, float* alphaOut) {
    const Lighting& L = sc.light;
    int mat = (int)(v.a * 255.0f + 0.5f);
    Vec3 base(v.r, v.g, v.b);
    Vec3 N = v.n.normalized();
    Vec3 V = (sc.eye - v.wp).normalized();
    *alphaOut = it.tint[3];
    if (mat <= 12) { *alphaOut = v.r * it.tint[3]; return Vec3(0, 0, 0); }
    if (mat <= 25) {  // sky gradient by direction
        float t = clampf(v.wp.y - sc.eye.y, 0, 1200) / 1200.0f;
        Vec3 dir = (v.wp - sc.eye).normalized();
        t = clampf(dir.y * 2.2f, 0, 1);
        return lerp3(L.horizonColor, L.skyColor, t);
    }
    Vec3 emissive(0, 0, 0);
    float spec = 0.15f, shin = 16.0f;
    bool unlit = false;
    if (mat > 134 && mat < 152) {
        int code = (int)floorf((mat - 136) * 0.5f + 0.5f);
        if (code < 6) {
            float state = code < 3 ? it.flash[0] : it.flash[1];
            int lamp = code < 3 ? code : code - 3;
            return base * (fabsf(state - lamp) < 0.5f ? 1.6f : 0.1f);
        }
        bool walk = (code == 6 ? it.flash[1] : it.flash[0]) > 1.5f;
        return walk ? Vec3(1.17f, 1.23f, 1.2f) : Vec3(1.3f, 0.55f, 0.1f);
    }
    if (mat >= 55 && mat <= 135) {
        float k = mat <= 65 ? it.flash[1] : mat <= 85 ? it.flash[0] : mat <= 115 ? maxf(it.flash[3], 0.15f) : mat <= 125 ? it.flash[2] : 1.0f;
        if (mat > 125) { base = mul3(base, Vec3(it.tint[0], it.tint[1], it.tint[2])); *alphaOut = it.tint[3]; }
        emissive = base * (0.25f + k);
        base = base * 0.2f;
        unlit = mat > 125;
    }
    if (mat >= 228 && mat <= 232) { base = mul3(base, Vec3(it.flash[0], it.flash[1], it.flash[2])); spec = 0.22f; shin = 18; }
    if (mat >= 243 && mat <= 245) { base = mul3(base, Vec3(it.tint[0], it.tint[1], it.tint[2])); spec = 0.06f; shin = 8; }
    if (mat >= 247 && mat <= 249) { base = mul3(base, Vec3(it.tint[0], it.tint[1], it.tint[2])); spec = 0.12f; shin = 10; }
    bool personInRoom = ((mat >= 228 && mat <= 232) || (mat >= 243 && mat <= 249)) && it.flash[3] > 1.5f;
    if (personInRoom) base = base * (1.0f - clampf(it.flash[3] - 2.0f, 0.0f, 1.0f));
    if (mat >= 175 && mat <= 181) base = mul3(base, Vec3(it.tint[0], it.tint[1], it.tint[2]));
    if ((mat >= 175 && mat <= 181) || personInRoom) {   // rooms: own lighting, tile / wood floors
        int surf = personInRoom ? 4 : 4 + (int)floorf((mat - 176) * 0.5f + 0.5f);
        if (surf == 5) {
            float tx = fractf(v.wp.x / 0.6f), tz = fractf(v.wp.z / 0.6f);
            float k = ((tx < 0.5f) != (tz < 0.5f)) ? 0.22f : 1.0f;
            if (fractf(v.wp.x / 0.3f) < 0.03f || fractf(v.wp.z / 0.3f) < 0.03f) k = 0.6f;
            base = base * k;
        } else if (surf == 6) {
            float plank = floorf(v.wp.x / 0.16f);
            float h = fractf(plank * 0.618f + floorf(v.wp.z / 2.4f + plank * 0.37f) * 0.31f);
            base = base * (0.82f + h * 0.3f);
            if (fractf(v.wp.x / 0.16f) < 0.06f) base = base * 0.7f;
        }
        float k = 0.58f + 0.42f * maxf(N.y, 0.0f) + 0.1f * maxf(-N.y, 0.0f);
        Vec3 Hh = (Vec3(0, 1, 0) + V).normalized();
        float sh = powf(maxf(N.dot(Hh), 0.0f), 30.0f) * 0.25f * 0.5f;
        Vec3 c = mul3(base, Vec3(1.0f, 0.96f, 0.88f)) * k + Vec3(sh, sh, sh);
        float dist = (v.wp - sc.eye).len();
        float f = clampf((dist - L.fogStart) / L.fogRange, 0, 1) * L.fogMax;
        return lerp3(c, L.fogColor, f);
    }
    if (mat >= 238 && mat <= 242) { base = mul3(base, Vec3(it.tint[0], it.tint[1], it.tint[2])); spec = 0.55f; shin = 40; }
    if (mat >= 195 && mat <= 215) { spec = 0.9f; shin = 64; }
    if (mat >= 216 && mat <= 224) { spec = 1.0f; shin = 90; }
    float dist = (v.wp - sc.eye).len();
    float detail = clampf(1.6f - dist * 0.025f, 0, 1);
    if (mat >= 155 && mat <= 175 && dist > 170.0f) {   // far facades: averaged windows (as world.fcg)
        int kind = mat > 168 ? 3 : (mat > 163 ? 2 : 1);
        float cw = kind == 3 ? 1.6f : 3.2f, ch = kind == 2 ? 4.6f : 3.4f;
        float h = fractf((floorf(v.u / cw) * 0.618034f + floorf(v.v / ch) * 0.414214f) * 7.123f);
        float glass = kind == 3 ? 0.85f : (kind == 2 ? 0.5f : 0.3f);
        base = lerp3(base, Vec3(0.08f, 0.10f, 0.13f), glass);
        spec = 0.5f; shin = 40;
        if (h > 0.66f) emissive = emissive + Vec3(0.8f, 0.66f, 0.45f) * (L.night * 0.75f * glass);
    } else if (mat >= 155 && mat <= 175) {
        int kind = mat > 168 ? 3 : (mat > 163 ? 2 : 1);
        float cw = kind == 3 ? 1.6f : 3.2f, ch = kind == 2 ? 4.6f : 3.4f;
        float fx = fractf(v.u / cw), fy = fractf(v.v / ch);
        float lox = kind == 3 ? 0.06f : (kind == 2 ? 0.1f : 0.22f), loy = kind == 3 ? 0.08f : (kind == 2 ? 0.05f : 0.25f);
        float hix = kind == 3 ? 1.0f : (kind == 2 ? 0.9f : 0.78f), hiy = kind == 3 ? 1.0f : (kind == 2 ? 0.75f : 0.85f);
        if (fx > lox && fy > loy && fx < hix && fy < hiy) {
            float h = fractf((floorf(v.u / cw) * 0.618034f + floorf(v.v / ch) * 0.414214f) * 7.123f);
            float ix = (fx - lox) / (hix - lox), iy = (fy - loy) / (hiy - loy);
            float edge = fminf(fminf(ix, 1 - ix) * (hix - lox) * cw, fminf(iy, 1 - iy) * (hiy - loy) * ch);
            if (edge < 0.07f && kind < 3) base = Vec3(0.78f, 0.76f, 0.72f);
            else {
                base = Vec3(0.07f, 0.09f, 0.12f) + Vec3(0.05f, 0.05f, 0.04f) * h;
                base = base * lerpf(1.0f, 0.55f, clampf((iy - 0.55f) * 2.2f, 0, 1) * (kind < 3 ? 1.0f : 0.3f));
                if (h > 0.72f && iy > 0.55f && kind == 1) base = lerp3(Vec3(0.62f, 0.58f, 0.5f), Vec3(0.45f, 0.42f, 0.36f), fractf(v.v * 14.0f) * detail);
                if (kind == 1 && (fabsf(ix - 0.5f) < 0.025f || fabsf(iy - 0.42f) < 0.02f)) base = Vec3(0.7f, 0.68f, 0.64f);
                spec = 0.8f; shin = 50;
                if (h > 0.66f) {
                    Vec3 room = h > 0.93f ? Vec3(0.45f, 0.55f, 0.85f) : (h > 0.8f ? Vec3(0.95f, 0.78f, 0.5f) : Vec3(0.75f, 0.6f, 0.38f));
                    emissive = room * (L.night * lerpf(1.0f, 0.55f, iy));
                }
            }
        } else if (kind == 1 && fx > lox - 0.03f && fx < hix + 0.03f && fy < loy && fy > loy - 0.05f) base = Vec3(0.72f, 0.68f, 0.6f);
        else if (kind == 1 && fx > lox && fx < hix && fy > hiy && fy < hiy + 0.05f) base = Vec3(0.66f, 0.62f, 0.55f);
        else if (mat < 160 && detail > 0) {
            float row = v.v / 0.076f, col = v.u / 0.215f + floorf(row) * 0.5f;
            float bx = fractf(col), by = fractf(row);
            float id = fractf((floorf(col) * 0.7548f + floorf(row) * 0.5698f) * 9.17f);
            Vec3 brick = base * (0.9f + id * 0.2f);
            if (bx < 0.06f || by < 0.13f) brick = Vec3(0.55f, 0.52f, 0.48f);
            base = lerp3(base, brick, detail);
        }
    }
    if (mat > 35 && mat < 45) {
        float ax = fabsf(fractf(v.wp.x / 160.0f + 0.5f) - 0.5f) * 160.0f, az = fabsf(fractf(v.wp.z / 80.0f + 0.5f) - 0.5f) * 80.0f;
        float d = ax < 7 ? ax : az, track = fabsf(d - 2.6f), wear = 1;
        if (track > 0.55f && track < 1.05f) wear = 0.93f;
        if (track < 0.25f) wear = 0.95f;
        if (fractf((floorf(v.wp.x / 5) * 0.4313f + floorf(v.wp.z / 5) * 0.7193f) * 13.7f) > 0.82f) wear *= 1.06f;
        base = base * wear;
    }
    if (mat > 45 && mat < 52) {
        float jx = fractf(v.wp.x / 1.5f), jz = fractf(v.wp.z / 1.5f);
        float slab = fractf((floorf(v.wp.x / 1.5f) * 0.5731f + floorf(v.wp.z / 1.5f) * 0.3187f) * 11.3f);
        base = base * (0.94f + slab * 0.1f);
        if (jx < 0.025f || jz < 0.025f) base = base * lerpf(1, 0.72f, detail);
    }
    if (unlit) return emissive;
    // Rain: darker ground that reflects the sky, puddles on the asphalt (as in world.fcg)
    float wetK = L.wetness * clampf(N.y * 4.0f - 3.0f, 0, 1) * ((mat > 35 && mat < 52) ? 1.0f : 0.45f);
    float wetRefl = 0.0f;
    if (wetK > 0.0f) {
        base = base * (1.0f - 0.5f * wetK);
        spec = lerpf(spec, 0.9f, wetK); shin = lerpf(shin, 70.0f, wetK);
        wetRefl = 0.3f * wetK;
        if (mat > 35 && mat < 45) {
            float n = sinf(v.wp.x * 0.21f + sinf(v.wp.z * 0.13f) * 2.0f) * sinf(v.wp.z * 0.17f + sinf(v.wp.x * 0.11f) * 2.0f);
            if (n > 1.0f - L.puddles * 0.85f) { base = base * 0.4f; wetRefl = 0.92f; shin = 200.0f; spec = 1.2f; }
        }
    }
    float ndl = maxf(N.dot(L.sunDir), 0.0f);
    Vec3 amb = lerp3(L.groundColor, L.skyColor, N.y * 0.5f + 0.5f);
    Vec3 Hh = (L.sunDir + V).normalized();
    float s = powf(maxf(N.dot(Hh), 0.0f), shin) * spec;
    Vec3 c = mul3(base, L.sunColor * ndl + amb * 0.9f) + L.sunColor * s + emissive;
    c = c + mul3(base, Vec3(1.0f, 0.62f, 0.28f)) * (L.night * clampf(1.0f - v.wp.y * 0.12f, 0, 1) * 0.55f);
    if ((mat >= 195 && mat <= 224) || (mat >= 238 && mat <= 242) || (spec >= 0.8f)) {
        float fres = 0.04f + 0.96f * powf(1.0f - maxf(N.dot(V), 0.0f), 5.0f);
        Vec3 R = (V * -1.0f) + N * (2.0f * N.dot(V));
        Vec3 env = lerp3(L.horizonColor, L.skyColor, clampf(R.y * 2.0f, 0, 1));
        c = lerp3(c, env, fres * (mat >= 238 ? 0.45f : (mat >= 216 && mat <= 224 ? 0.85f : (mat >= 195 && mat <= 215 ? 0.8f : 0.5f))));
    }
    if (wetRefl > 0.0f) {
        float fres = 0.04f + 0.96f * powf(1.0f - maxf(N.dot(V), 0.0f), 5.0f);
        Vec3 R = (V * -1.0f) + N * (2.0f * N.dot(V));
        Vec3 env = lerp3(L.horizonColor, L.skyColor, clampf(R.y * 2.0f, 0, 1)) + Vec3(1.0f, 0.62f, 0.28f) * (L.night * wetK * 0.45f);
        c = lerp3(c, env, fres * wetRefl);
    }
    if (it.pass != PASS_INTERIOR && it.pass != PASS_INTERIOR_BLEND) {
        float dist = (v.wp - sc.eye).len();
        float f = clampf((dist - L.fogStart) / L.fogRange, 0, 1) * L.fogMax;
        c = lerp3(c, L.fogColor, f);
    }
    return c;
}

static void rasterTri(const Scene& sc, const DrawItem* it, CV v[3], bool blend, bool depthWrite, bool hudTex) {
    float sx[3], sy[3], sz[3], iw[3];
    for (int i = 0; i < 3; ++i) {
        iw[i] = 1.0f / v[i].w;
        sx[i] = (v[i].x * iw[i] * 0.5f + 0.5f) * W;
        sy[i] = (1.0f - (v[i].y * iw[i] * 0.5f + 0.5f)) * H;
        sz[i] = v[i].z * iw[i] * 0.5f + 0.5f;
    }
    float area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
    if (fabsf(area) < 1e-6f) return;
    if (!hudTex && it && area > 0) return;  // back-face culling (CCW front, y flipped)
    int x0 = (int)fmaxf(0, floorf(fminf(sx[0], fminf(sx[1], sx[2]))));
    int x1 = (int)fminf(W - 1, ceilf(fmaxf(sx[0], fmaxf(sx[1], sx[2]))));
    int y0 = (int)fmaxf(0, floorf(fminf(sy[0], fminf(sy[1], sy[2]))));
    int y1 = (int)fminf(H - 1, ceilf(fmaxf(sy[0], fmaxf(sy[1], sy[2]))));
    for (int py = y0; py <= y1; ++py)
        for (int px = x0; px <= x1; ++px) {
            float qx = px + 0.5f, qy = py + 0.5f;
            float w0 = ((sx[1] - qx) * (sy[2] - qy) - (sx[2] - qx) * (sy[1] - qy)) / area;
            float w1 = ((sx[2] - qx) * (sy[0] - qy) - (sx[0] - qx) * (sy[2] - qy)) / area;
            float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            float z = w0 * sz[0] + w1 * sz[1] + w2 * sz[2];
            int idx = py * W + px;
            if (depthWrite || blend) { if (z > depth[idx] + (hudTex ? 1e-4f : 0)) continue; }
            if (it && it->flash[3] < -0.5f) {   // block cross-fade (same pattern as world.fcg)
                float h = fractf(px * 0.7548777f + py * 0.5698403f);
                float vv = it->flash[3] < -2.5f ? -it->flash[3] - 3.0f : -it->flash[3] - 1.0f;
                if ((it->flash[3] < -2.5f) ? (h < vv) : (h >= vv)) continue;
            }
            // Perspective-correct interpolation
            float p0 = w0 * iw[0], p1 = w1 * iw[1], p2 = w2 * iw[2], ps = 1.0f / (p0 + p1 + p2);
            CV o;
#define I(F) o.F = (v[0].F * p0 + v[1].F * p1 + v[2].F * p2) * ps
            I(u); I(v); I(r); I(g); I(b); I(a);
            o.wp = (v[0].wp * p0 + v[1].wp * p1 + v[2].wp * p2) * ps;
            o.n = (v[0].n * p0 + v[1].n * p1 + v[2].n * p2) * ps;
#undef I
            Vec3 c;
            float alpha;
            if (hudTex) {
                int tx = (int)clampf(o.u * 256.0f, 0, 255), ty = (int)clampf(o.v * 256.0f, 0, 255);
                alpha = font::alpha[ty * 256 + tx] / 255.0f * o.a;
                c = Vec3(o.r, o.g, o.b);
            } else {
                c = shade(sc, *it, o, &alpha);
            }
            if (blend || hudTex) {
                float* d = &color[idx * 3];
                d[0] = d[0] * (1 - alpha) + c.x * alpha; d[1] = d[1] * (1 - alpha) + c.y * alpha; d[2] = d[2] * (1 - alpha) + c.z * alpha;
            } else {
                color[idx * 3] = c.x; color[idx * 3 + 1] = c.y; color[idx * 3 + 2] = c.z;
            }
            if (depthWrite) depth[idx] = z;
        }
}

// Clip a triangle against the near plane (w > small) and rasterize.
static void clipAndRaster(const Scene& sc, const DrawItem* it, CV in[3], bool blend, bool depthWrite, bool hud) {
    CV poly[4];
    int n = 0;
    const float eps = 1e-3f;
    for (int i = 0; i < 3; ++i) {
        const CV& a = in[i];
        const CV& b = in[(i + 1) % 3];
        float da = a.w + a.z, db = b.w + b.z;  // z > -w
        if (da >= eps) poly[n++] = a;
        if ((da >= eps) != (db >= eps) && n < 4) {
            float t = da / (da - db);
            CV c;
#define L(F) c.F = a.F + (b.F - a.F) * t
            L(x); L(y); L(z); L(w); L(u); L(v); L(r); L(g); L(b); L(a);
            c.wp = lerp3(a.wp, b.wp, t); c.n = lerp3(a.n, b.n, t);
#undef L
            poly[n++] = c;
        }
    }
    for (int i = 1; i + 1 < n; ++i) {
        CV t[3] = {poly[0], poly[i], poly[i + 1]};
        rasterTri(sc, it, t, blend, depthWrite, hud);
    }
}

static void drawItem(const Scene& sc, const MeshLibrary& lib, const DrawItem& it) {
    const MeshData& m = lib.get(it.mesh);
    bool cabinPass = it.pass == PASS_INTERIOR || it.pass == PASS_INTERIOR_BLEND;
    Mat4 mvp = (cabinPass ? sc.viewProjInterior : sc.viewProj) * it.model;
    bool blend = it.pass == PASS_BLEND || it.pass == PASS_INTERIOR_BLEND;
    bool dw = it.pass == PASS_OPAQUE || it.pass == PASS_INTERIOR;
    for (int i = 0; i + 2 < m.indexCount; i += 3) {
        CV v[3];
        for (int k = 0; k < 3; ++k) {
            const Vertex& s = m.vertices[m.indices[i + k]];
            Vec3 p = it.dent[0] + it.dent[1] + it.dent[2] + it.dent[3] > 0.0f ? dentVertex(it, Vec3(s.x, s.y, s.z)) : Vec3(s.x, s.y, s.z);
            Vec3 c = mvp.transformPoint(p);
            v[k].x = c.x; v[k].y = c.y; v[k].z = c.z;
            v[k].w = mvp.at(3, 0) * p.x + mvp.at(3, 1) * p.y + mvp.at(3, 2) * p.z + mvp.at(3, 3);
            v[k].wp = it.model.transformPoint(p);
            v[k].n = it.model.transformDir(Vec3(s.nx, s.ny, s.nz));
            v[k].u = s.u; v[k].v = s.v;
            v[k].r = s.r / 255.0f; v[k].g = s.g / 255.0f; v[k].b = s.b / 255.0f; v[k].a = s.a / 255.0f;
            if (it.dent[0] + it.dent[1] + it.dent[2] + it.dent[3] > 0.0f) {
                float k2 = dentShade(it, Vec3(s.x, s.y, s.z));
                v[k].r *= k2; v[k].g *= k2; v[k].b *= k2;
            }
        }
        clipAndRaster(sc, &it, v, blend, dw, false);
    }
}

static void drawCanvas(const Scene& sc, const Canvas& c) {
    for (int q = c.quadStart; q < c.quadStart + c.quadCount; ++q) {
        const HudVertex* hv = &sc.hud[q * 4];
        CV v[4];
        for (int k = 0; k < 4; ++k) {
            Vec3 p(hv[k].x, hv[k].y, 0);
            Vec3 cl = c.mvp.transformPoint(p);
            v[k].x = cl.x; v[k].y = cl.y; v[k].z = cl.z;
            v[k].w = c.mvp.at(3, 0) * p.x + c.mvp.at(3, 1) * p.y + c.mvp.at(3, 3);
            if (!c.depthTest) v[k].z = -v[k].w * 0.9f;  // always in front (just inside the near plane)
            v[k].u = hv[k].u; v[k].v = hv[k].v;
            v[k].r = hv[k].r / 255.0f; v[k].g = hv[k].g / 255.0f; v[k].b = hv[k].b / 255.0f; v[k].a = hv[k].a / 255.0f;
            v[k].wp = Vec3(); v[k].n = Vec3(0, 0, 1);
        }
        CV t1[3] = {v[0], v[1], v[2]}, t2[3] = {v[0], v[2], v[3]};
        clipAndRaster(sc, 0, t1, true, false, true);
        clipAndRaster(sc, 0, t2, true, false, true);
    }
}

static void render(const Scene& sc, const MeshLibrary& lib, const char* path) {
    for (int i = 0; i < W * H; ++i) { depth[i] = 1e9f; color[i * 3] = color[i * 3 + 1] = color[i * 3 + 2] = 0; }
    for (int pass = PASS_SKY; pass <= PASS_BLEND; ++pass) {
        for (int i = 0; i < sc.itemCount; ++i) {
            if (sc.items[i].pass != pass) continue;
            if (pass == PASS_SKY) {  // sky: no depth
                for (int k = 0; k < W * H; ++k) depth[k] = 1e9f;
            }
            drawItem(sc, lib, sc.items[i]);
            if (pass == PASS_SKY) for (int k = 0; k < W * H; ++k) depth[k] = 1e9f;
        }
    }
    if (sc.interiorVisible) {
        for (int k = 0; k < W * H; ++k) depth[k] = 1e9f;  // clear depth, then draw the cabin
        for (int i = 0; i < sc.itemCount; ++i) if (sc.items[i].pass == PASS_INTERIOR) drawItem(sc, lib, sc.items[i]);
        for (int i = 0; i < sc.itemCount; ++i) if (sc.items[i].pass == PASS_INTERIOR_BLEND) drawItem(sc, lib, sc.items[i]);
    }
    for (int c = 0; c < sc.canvasCount; ++c) drawCanvas(sc, sc.canvases[c]);
    FILE* f = fopen(path, "wb");
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H * 3; ++i) {
        float x = color[i];
        x = x / (1.0f + x * 0.12f);           // gentle tone map like the shader
        fputc((int)clampf(powf(clampf(x, 0, 1), 1.0f / 1.05f) * 255.0f, 0, 255), f);
    }
    fclose(f);
    printf("wrote %s (items %d)\n", path, sc.itemCount);
}

static Game game;
static MeshLibrary lib;
static Scene scene;

static void look(const Vec3& from, const Vec3& at) {
    Input none;
    game.update(none, 0.0f);   // no simulation step; keeps the camera we set
    game.camPos = from;
    game.camTarget = at;
    game.camRoll = 0;
}

static void shot(const char* dir, const char* name) {
    char path[256];
    snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
    lib.streamSync(game.world, Vec2(game.camPos.x, game.camPos.z), MeshLibrary::CHUNK_COUNT);   // detail around the camera
    scene.build(game, lib, 16.0f / 9.0f);
    render(scene, lib, path);
}

// The Vita's loading screen (replaces vitaGL's splash while the city loads)
static void loadingShot(const char* dir) {
    char path[256];
    snprintf(path, sizeof(path), "%s/82_loading.ppm", dir);
    scene.buildLoading("sending models to the GPU (480/1250)", 0.7f);
    render(scene, lib, path);
}

// A camera spot on the sidewalk that isn't inside a street tree's canopy
static float treeFreeX(const World& w, float x, float z) {
    static const float tries[6] = {0.0f, -4.0f, 4.0f, -8.0f, 8.0f, -12.0f};
    for (int k = 0; k < 6; ++k) {
        bool clear = true;
        for (int i = 0; i < w.treeCount && clear; ++i)
            if ((w.trees[i].pos - Vec2(x + tries[k] + 3.0f, z)).len() < 5.5f) clear = false;   // (looking along +x)
        if (clear) return x + tries[k];
    }
    return x;
}

static void clearArea(const Vec2& c, float r) {
    for (int v = 0; v < Game::MAX_VEHICLES; ++v)
        if (v != game.playerCar && game.vehicles[v].active && (game.vehicles[v].pos - c).len() < r) {
            if (game.vehicles[v].driver >= 0) game.peds[game.vehicles[v].driver].active = false;
            game.vehicles[v].active = false;
        }
}

static int placeCar(int model, const Vec2& pos, float heading, uint8_t r, uint8_t g, uint8_t b) {
    for (int v = 0; v < Game::MAX_VEHICLES; ++v) {
        if (game.vehicles[v].active || v == game.playerCar) continue;
        Vehicle& c = game.vehicles[v];
        c.reset(model, pos, heading);
        c.color[0] = r; c.color[1] = g; c.color[2] = b;
        game.ai[v].mode = DRIVE_PARKED;
        return v;
    }
    return -1;
}

struct Look { bool cop, female; int outfit, hair, shoes; uint8_t shirt[3], pants[3]; int skin; uint8_t hairC[3]; };
static int placePed(const Vec2& pos, float heading, int state, const Look& lk) {
    static const uint8_t skins[4][3] = {{235, 195, 165}, {200, 150, 110}, {150, 100, 70}, {95, 62, 42}};
    for (int i = 0; i < Game::MAX_PEDS; ++i) {
        Ped& p = game.peds[i];
        if (p.active) continue;
        p = Ped(); p.active = true; p.vehicle = -1; p.homeCar = -1; p.interior = -1;
        p.pos = pos; p.heading = heading; p.state = state; p.isCop = lk.cop;
        for (int k = 0; k < 3; ++k) { p.shirt[k] = lk.shirt[k]; p.pants[k] = lk.pants[k]; p.skin[k] = skins[lk.skin % 4][k]; p.hair[k] = lk.hairC[k]; }
        p.female = lk.female; p.outfit = (uint8_t)lk.outfit; p.hairStyle = (uint8_t)lk.hair; p.shoes = (uint8_t)lk.shoes;
        p.height = lk.female ? 0.95f : 1.0f;
        p.animPhase = 0.7f + i;
        Rng rr(i + 3); p.profile.generate(rr, 0);
        return i;
    }
    return -1;
}
static void placePed(const Vec2& pos, float heading, bool cop, int state, uint8_t s0, uint8_t s1, uint8_t s2, int skin) {
    Look lk = {cop, false, cop ? OUTFIT_COP : OUTFIT_SHIRT, HAIR_SHORT, cop ? SHOES_BOOT : SHOES_DRESS, {s0, s1, s2},
               {(uint8_t)(cop ? 22 : 40), (uint8_t)(cop ? 26 : 45), (uint8_t)(cop ? 44 : 70)}, skin, {40, 28, 20}};
    placePed(pos, heading, state, lk);
}

int main(int argc, char** argv) {
    const char* dir = argc > 1 ? argv[1] : ".";
    game.init(1);
    Scene::instantFade = true;
    lib.build(game.world);
    const World& w = game.world;
    Input in;
    game.update(in, 0.3f);

    // 1) Street level on a cross street, looking down the block
    Vec2 corner = w.nodePos(Node{1, 2});
    clearArea(corner + Vec2(80, 0), 120.0f);
    look(Vec3(treeFreeX(w, corner.x + 14.0f, corner.z + World::ROAD_HALF + 2.0f), 1.7f, corner.z + World::ROAD_HALF + 2.0f), Vec3(corner.x + 60.0f, 6.0f, corner.z - 2.0f));
    shot(dir, "1_street");

    // 2) Car lineup at the curb
    Vec2 lot = w.nodePos(Node{4, 6}) + Vec2(40.0f, World::CURB_OFFSET);
    clearArea(lot, 60.0f);
    placeCar(MODEL_POLICE, lot + Vec2(0, 0), PI * 0.5f, 235, 235, 235);
    placeCar(MODEL_TAXI, lot + Vec2(7.0f, 0), PI * 0.5f, 240, 190, 20);
    placeCar(MODEL_SEDAN, lot + Vec2(14.0f, 0), PI * 0.5f, 110, 20, 26);
    placeCar(MODEL_SUV, lot + Vec2(21.5f, 0), PI * 0.5f, 30, 32, 38);
    look(Vec3(lot.x - 6.0f, 1.6f, lot.z - 7.5f), Vec3(lot.x + 6.0f, 0.6f, lot.z));
    shot(dir, "2_cars");
    look(Vec3(lot.x - 1.5f, 1.2f, lot.z - 3.2f), Vec3(lot.x + 0.4f, 0.8f, lot.z));
    shot(dir, "3_police_car_closeup");

    // 3) People: a lineup of outfits, then faces up close
    Vec2 sw = w.nodePos(Node{2, 7}) + Vec2(30.0f, World::ROAD_HALF + 2.0f);
    clearArea(sw, 30.0f);
    for (int i = 0; i < Game::MAX_PEDS; ++i) if (i != game.playerPed && game.peds[i].active && game.peds[i].vehicle < 0 && (game.peds[i].pos - sw).len() < 25.0f) game.peds[i].active = false;
    {
        const Look L[6] = {
            {true, false, OUTFIT_COP, HAIR_SHORT, SHOES_BOOT, {28, 36, 64}, {22, 26, 44}, 1, {30, 22, 16}},
            {false, false, OUTFIT_SUIT, HAIR_SHORT, SHOES_DRESS, {40, 40, 48}, {40, 40, 48}, 0, {90, 60, 36}},
            {false, true, OUTFIT_F_COAT, HAIR_LONG, SHOES_FLAT, {150, 120, 90}, {36, 48, 76}, 1, {50, 34, 22}},
            {false, false, OUTFIT_HOODIE, HAIR_CAP, SHOES_SNEAKER, {120, 24, 30}, {36, 48, 76}, 3, {24, 18, 14}},
            {false, true, OUTFIT_F_SKIRT, HAIR_BUN, SHOES_FLAT, {35, 70, 120}, {30, 30, 34}, 2, {24, 18, 14}},
            {false, false, OUTFIT_TEE, HAIR_CURLY, SHOES_SNEAKER, {230, 230, 225}, {50, 60, 90}, 2, {24, 18, 14}}};
        for (int k = 0; k < 6; ++k) placePed(sw + Vec2(-3.0f + k * 1.2f, 0.0f), 0.0f, PED_STANDING, L[k]);
        game.peds[game.playerPed].pos = sw + Vec2(0.0f, -30.0f);   // far away so nobody turns to look
        look(Vec3(sw.x, 1.45f, sw.z - 4.6f), Vec3(sw.x, 1.0f, sw.z));
        shot(dir, "4_people");
        look(Vec3(sw.x - 2.15f, 1.62f, sw.z - 0.75f), Vec3(sw.x - 1.75f, 1.58f, sw.z));
        shot(dir, "4b_faces");
        look(Vec3(sw.x + 2.6f, 1.55f, sw.z - 0.8f), Vec3(sw.x + 2.2f, 1.5f, sw.z));
        shot(dir, "4c_faces");
        look(Vec3(sw.x - 1.6f, 1.0f, sw.z - 1.2f), Vec3(sw.x - 2.6f, 0.9f, sw.z));
        shot(dir, "4d_hands");
        // Vita edition: the same people as PS1-style low-poly figures
        lib.ps1People = true; buildPeople(lib);
        look(Vec3(sw.x, 1.45f, sw.z - 4.6f), Vec3(sw.x, 1.0f, sw.z));
        shot(dir, "20_vita_people");
        look(Vec3(sw.x - 2.15f, 1.62f, sw.z - 1.1f), Vec3(sw.x - 1.75f, 1.55f, sw.z));
        shot(dir, "20b_vita_faces");
        lib.ps1People = false; buildPeople(lib);
        for (int i = 0; i < Game::MAX_PEDS; ++i) if (i != game.playerPed && game.peds[i].active && game.peds[i].vehicle < 0 && (game.peds[i].pos - sw).len() < 25.0f) game.peds[i].active = false;
        game.peds[game.playerPed].pos = game.vehicles[game.playerCar].driverDoorPos();
    }

    // New vehicles at the curb
    {
        Vec2 row = w.nodePos(Node{1, 5}) + Vec2(25.0f, World::CURB_OFFSET);
        clearArea(row, 80.0f);
        placeCar(MODEL_COMPACT, row, PI * 0.5f, 200, 90, 40);
        placeCar(MODEL_COUPE, row + Vec2(6.0f, 0), PI * 0.5f, 24, 46, 96);
        placeCar(MODEL_PICKUP, row + Vec2(13.0f, 0), PI * 0.5f, 140, 140, 145);
        placeCar(MODEL_POLICE_SUV, row + Vec2(20.5f, 0), PI * 0.5f, 235, 235, 235);
        placeCar(MODEL_BOX_TRUCK, row + Vec2(30.0f, 0), PI * 0.5f, 170, 30, 40);
        placeCar(MODEL_BUS, row + Vec2(45.0f, 0), PI * 0.5f, 235, 235, 235);
        look(Vec3(row.x - 7.0f, 1.7f, row.z - 9.0f), Vec3(row.x + 8.0f, 0.9f, row.z));
        shot(dir, "8_vehicles_a");
        look(Vec3(row.x + 19.0f, 2.0f, row.z - 11.0f), Vec3(row.x + 36.0f, 1.3f, row.z));
        shot(dir, "8_vehicles_b");
        // Ambulance and fire engine, lights on
        clearArea(row, 80.0f);
        int a = placeCar(MODEL_AMBULANCE, row + Vec2(4.0f, 0), PI * 0.5f, 235, 235, 235);
        int f = placeCar(MODEL_FIRETRUCK, row + Vec2(17.0f, 0), PI * 0.5f, 185, 18, 22);
        game.vehicles[a].lightsOn = game.vehicles[f].lightsOn = true;
        look(Vec3(row.x - 6.0f, 1.8f, row.z - 10.0f), Vec3(row.x + 12.0f, 1.6f, row.z));
        shot(dir, "29_ambulance_fire");
    }

    // Rooms: walk in through the door of each kind
    {
        const char* names[INT_TYPE_COUNT] = {"9_deli", "10_diner", "11_lobby", "12_precinct", "24_pizzeria", "56_courtroom", "70_hospital_er"};
        bool done[INT_TYPE_COUNT] = {false, false, false, false, false, false, false};
        for (int i = 0; i < w.interiorCount; ++i) {
            const Interior& r = w.interiors[i];
            if (done[r.type]) continue;
            done[r.type] = true;
            Ped& me = game.peds[game.playerPed];
            me.pos = r.toWorld(r.doorU, 1.0f);
            for (int f = 0; f < 30; ++f) game.update(in, 1.0f / 60.0f);   // staff appear, the door opens
            Vec2 e = r.toWorld(r.doorU, 0.6f), t = r.toWorld(r.width * 0.5f, r.depth * 0.8f);
            look(Vec3(e.x, 1.68f, e.z), Vec3(t.x, 1.2f, t.z));
            char nm[32]; snprintf(nm, sizeof(nm), "%s", names[r.type]);
            shot(dir, nm);
            if (r.type == INT_PRECINCT) {
                // Holding cells (one prisoner on the bench), the locker room, the rank board
                int pz = game.spawnPed(r.toWorld(w.cells[0].benchU - 0.3f, w.cells[0].benchD), 0.0f, 0.0f);
                if (pz >= 0) game.lodgePrisoner(pz, false);
                me.pos = r.toWorld(w.cells[0].barsU - 2.5f, 15.0f);
                for (int f = 0; f < 90; ++f) game.update(in, 1.0f / 60.0f);
                Vec2 c0 = r.toWorld(w.cells[0].barsU - 3.2f, 9.9f), c1 = r.toWorld(w.cells[0].barsU + 1.5f, 13.5f);
                look(Vec3(c0.x, 1.7f, c0.z), Vec3(c1.x, 1.0f, c1.z));
                shot(dir, "46_precinct_cells");
                Vec2 l0 = r.toWorld(6.8f, 10.2f), l1 = r.toWorld(0.6f, r.depth - 1.5f);
                look(Vec3(l0.x, 1.7f, l0.z), Vec3(l1.x, 1.1f, l1.z));
                shot(dir, "47_locker_room");
                Vec2 b0 = r.toWorld(3.2f, 6.8f), b1 = r.toWorld(0.0f, 6.8f);
                look(Vec3(b0.x, 1.6f, b0.z), Vec3(b1.x, 1.5f, b1.z));
                shot(dir, "48_rank_board");
                Vec2 d0 = r.toWorld(w.deskU - 3.5f, 1.5f), d1 = r.toWorld(w.deskU, 7.5f);
                look(Vec3(d0.x, 1.7f, d0.z), Vec3(d1.x, 1.6f, d1.z));
                shot(dir, "49_sergeants_desk");
                Vec2 ev0 = r.toWorld(w.evidenceU + 2.2f, w.evidenceD - 2.0f), ev1 = r.toWorld(w.evidenceU - 1.0f, w.evidenceD);
                look(Vec3(ev0.x, 1.65f, ev0.z), Vec3(ev1.x, 1.5f, ev1.z));
                shot(dir, "58_evidence_window");
                // Interview room, roll call
                Vec2 i0 = r.toWorld(w.interviewU + 1.6f, w.interviewD - 0.6f), i1 = r.toWorld(w.interviewU - 0.3f, w.interviewD + 2.0f);
                look(Vec3(i0.x, 1.65f, i0.z), Vec3(i1.x, 0.9f, i1.z));
                shot(dir, "50_interview_room");
                me.pos = r.toWorld(w.podiumU, w.podiumD + 5.0f);
                for (int f = 0; f < 60; ++f) game.update(in, 1.0f / 60.0f);
                game.briefingStage = 1; game.briefingTimer = 0.0f;   // the lieutenant points at the sector map
                for (int f = 0; f < 50; ++f) game.update(in, 1.0f / 60.0f);
                Vec2 m0 = r.toWorld(w.podiumU + 0.3f, w.podiumD + 4.6f), m1 = r.toWorld(w.podiumU - 0.6f, w.podiumD - 0.6f);
                look(Vec3(m0.x, 1.7f, m0.z), Vec3(m1.x, 1.5f, m1.z));
                shot(dir, "51_roll_call");
                // Outside: the front with its lobby windows, and the lot next door
                const World::Lot& L = w.lot;
                me.pos = Vec2((L.x0 + L.x1) * 0.5f, L.z0 - 5.0f);
                for (int f = 0; f < 60; ++f) game.update(in, 1.0f / 60.0f);
                me.pos = Vec2(L.x1 + 40.0f, L.z0 - 30.0f);
                Vec2 f0 = r.toWorld(r.doorU - 16.0f, -14.0f), f1 = r.toWorld(r.doorU - 2.0f, 0.0f);
                look(Vec3(f0.x, 1.7f, f0.z), Vec3(f1.x, 3.0f, f1.z));
                shot(dir, "52_precinct_front");
                Vec3 g0(L.gate1 + 2.0f, 2.2f, L.z0 - 6.0f), g1((L.x0 + L.x1) * 0.5f - 2.0f, 1.0f, L.z1 - 6.0f);
                look(g0, g1);
                shot(dir, "53_precinct_lot");
                Vec3 v0((L.gate0 + L.gate1) * 0.5f - 9.0f, 1.5f, L.laneZ - 9.0f), v1((L.gate0 + L.gate1) * 0.5f, 0.3f, L.z0 + 2.0f);
                look(v0, v1);
                shot(dir, "54_lot_driveway");
                // Serving a search warrant: backup at the door, the occupant's hands up inside
                game.startCase(CALLOUT_STOLEN);
                if (game.caseStage == 1 && game.caseRoom >= 0) {
                    const Interior& cr = w.interiors[game.caseRoom];
                    me.pos = game.caseAddr;
                    for (int f = 0; f < 10; ++f) game.update(in, 1.0f / 60.0f);
                    in.cross = true; game.update(in, 1.0f / 60.0f); in.cross = false;
                    for (int f = 0; f < 60 * 5; ++f) game.update(in, 1.0f / 60.0f);
                    for (int k = 0; k < 2; ++k) if (game.raidOcc[k] >= 0) { game.peds[game.raidOcc[k]].state = PED_HANDS_UP; game.peds[game.raidOcc[k]].pos = cr.toWorld(cr.width * (k ? 0.7f : 0.35f), cr.depth * 0.7f); }
                    me.pos = cr.toWorld(cr.doorU, -3.0f);
                    for (int f = 0; f < 30; ++f) game.update(in, 1.0f / 60.0f);
                    Vec2 e0 = cr.toWorld(cr.doorU - 0.3f, -2.2f), e1 = cr.toWorld(cr.width * 0.5f, cr.depth * 0.7f);
                    look(Vec3(e0.x, 1.65f, e0.z), Vec3(e1.x, 1.1f, e1.z));
                    shot(dir, "55_search_warrant");
                    game.caseStage = 0; game.endRaid();
                }
            }
            if (r.type == INT_COURT) {
                // The well from the gallery, and the courthouse from across the street
                Vec2 c0 = r.toWorld(r.width * 0.3f, 4.0f), c1 = r.toWorld(r.width * 0.55f, r.depth - 2.0f);
                look(Vec3(c0.x, 1.7f, c0.z), Vec3(c1.x, 1.6f, c1.z));
                shot(dir, "57_courtroom_well");
                me.pos = r.toWorld(r.doorU, -8.0f);
                for (int f = 0; f < 30; ++f) game.update(in, 1.0f / 60.0f);
                Vec2 f0 = r.toWorld(r.doorU - 9.0f, -24.0f), f1 = r.toWorld(r.doorU, 0.0f);
                look(Vec3(f0.x, 1.7f, f0.z), Vec3(f1.x, 4.5f, f1.z));
                shot(dir, "59_courthouse_front");
            }
            if (r.type == INT_DELI) {
                Vec2 o = r.toWorld(r.doorU, -6.5f), d = r.toWorld(r.doorU, 0.0f);
                me.pos = r.toWorld(r.doorU, -1.5f);
                for (int f = 0; f < 40; ++f) game.update(in, 1.0f / 60.0f);
                look(Vec3(o.x, 1.65f, o.z), Vec3(d.x, 1.6f, d.z));
                shot(dir, "13_shopfront");
            }
        }
        game.peds[game.playerPed].pos = game.vehicles[game.playerCar].driverDoorPos();
    }

    // 4) In the cruiser
    in.triangle = true; game.update(in, 1.0f / 60.0f); in.triangle = false;
    if (!game.playerInCar()) {
        Ped& me = game.peds[game.playerPed];
        me.pos = game.vehicles[game.playerCar].driverDoorPos();
        in.triangle = true; game.update(in, 1.0f / 60.0f); in.triangle = false;
    }
    in.r2 = 0.7f; for (int i = 0; i < 150; ++i) game.update(in, 1.0f / 60.0f);
    in.r2 = 0; in.circle = true; game.update(in, 1.0f / 60.0f); in.circle = false;
    for (int i = 0; i < 30; ++i) game.update(in, 1.0f / 60.0f);
    shot(dir, "5_driving");
    {   // Look over at the partner in the passenger seat
        const Vehicle& car = game.vehicles[game.playerCar];
        Mat4 body = Mat4::trs(Vec3(car.pos, car.groundY + 0.05f), car.heading);
        Vec3 e = body.transformPoint(cabin::EYE), t = body.transformPoint(cabin::EYE + Vec3(1.0f, -0.12f, 0.1f));
        Input none;
        game.update(none, 0.0f);
        game.camPos = e; game.camTarget = t; game.camRoll = 0;
        shot(dir, "30_partner");
    }
    // Same view in the rain, wipers on: drops build up, the blades clear them
    {
        Weather keep = game.weather;
        game.weather.mode = 1 + WX_RAIN; game.weather.kind = WX_RAIN;
        game.weather.rain = 1.0f; game.weather.cloud = 1.0f; game.weather.wetness = 1.0f;
        game.vehicles[game.playerCar].wipers = true;
        Input none;
        for (int f = 0; f < 200; ++f) { game.update(none, 1.0f / 60.0f); scene.build(game, lib, 16.0f / 9.0f); }
        shot(dir, "28_driving_rain");
        game.weather = keep;
        game.vehicles[game.playerCar].wipers = false;
    }

    // 6) Street life: a minute of simulated pedestrians, traffic and patrols, seen from a corner
    {
        in.triangle = true; game.update(in, 1.0f / 60.0f); in.triangle = false;   // out of the car
        Ped& me = game.peds[game.playerPed];
        Vec2 c = w.nodePos(Node{3, 4}) + Vec2(World::ROAD_HALF + 2.0f, World::ROAD_HALF + 2.0f);
        me.pos = c;
        for (int i = 0; i < 60 * 60; ++i) { me.pos = c; game.update(in, 1.0f / 60.0f); }
        // aim at the nearest walker 6-40 m away so the shot shows people, not an empty street
        Vec2 aim = c + Vec2(-6.0f, 40.0f); float best = 1e9f;
        for (int i = 0; i < Game::MAX_PEDS; ++i) {
            const Ped& p = game.peds[i];
            if (!p.active || !p.ambient) continue;
            float d = (p.pos - c).len();
            if (d > 6.0f && d < 40.0f && d < best) { best = d; aim = p.pos; }
        }
        Vec2 back = c - (aim - c).normalized() * 3.0f;
        look(Vec3(back.x, 1.7f, back.z), Vec3(aim.x, 1.2f, aim.z));
        shot(dir, "7_street_life");
        int walkers = 0, crossing = 0;
        for (int i = 0; i < Game::MAX_PEDS; ++i) if (game.peds[i].active && game.peds[i].ambient) { walkers++; if (game.peds[i].state == PED_CROSSING) crossing++; }
        printf("street life: %d pedestrians (%d crossing), lights avenue=%d street=%d\n", walkers, crossing, game.signals.avenue, game.signals.street);
        in.triangle = true; game.update(in, 1.0f / 60.0f); in.triangle = false;
    }

    // Open world: Central Park, the bridge, Brookfield
    {
        Ped& me = game.peds[game.playerPed];
        float px = w.avenueX(World::PARK_A0) + World::ROAD_HALF + 2.0f, pz = w.streetZ(World::PARK_S0 + 2);
        me.pos = Vec2(px - 30.0f, pz);
        look(Vec3(px - 4.0f, 1.8f, pz - 20.0f), Vec3(px + 60.0f, 2.0f, pz + 30.0f));
        shot(dir, "14_central_park_edge");
        Vec2 d0 = w.parkDrive[3], d1 = w.parkDrive[5];
        me.pos = d0;
        look(Vec3(d0.x, 1.7f, d0.z), Vec3(d1.x, 1.5f, d1.z));
        shot(dir, "15_park_drive");
        Vec2 lk = w.lakeCenter + Vec2(-w.lakeRx - 8.0f, 0.0f);
        look(Vec3(lk.x, 2.0f, lk.z), Vec3(w.lakeCenter.x + 60.0f, 3.0f, w.lakeCenter.z - 20.0f));
        shot(dir, "16_lake");
        // Joggers on the drive (spawned by the game as you come near)
        me.pos = w.parkDrive[8] + Vec2(0.0f, 10.0f);
        for (int f = 0; f < 60 * 12; ++f) { me.pos = w.parkDrive[8] + Vec2(0.0f, 10.0f); game.update(in, 1.0f / 60.0f); }
        {
            Vec2 aim = w.parkDrive[10]; float best = 1e9f;
            for (int i = 0; i < Game::MAX_PEDS; ++i) {
                const Ped& p = game.peds[i];
                if (!p.active || p.state != PED_PATH) continue;
                float d = (p.pos - me.pos).len();
                if (d > 6.0f && d < best) { best = d; aim = p.pos; }
            }
            Vec2 from = aim - (aim - me.pos).normalized() * 9.0f;
            look(Vec3(from.x, 1.7f, from.z), Vec3(aim.x, 1.2f, aim.z));
            shot(dir, "25_joggers");
        }
        float bz = w.streetZ(World::BRIDGE_S);
        float bx = w.avenueX(World::RIVER_COL) + 30.0f;
        me.pos = Vec2(bx, bz);
        clearArea(me.pos, 200.0f);
        look(Vec3(bx - 20.0f, 1.7f, bz - 2.6f), Vec3(bx + 200.0f, 12.0f, bz));
        shot(dir, "17_bridge_approach");
        float mid = (w.avenueX(World::RIVER_COL) + w.avenueX(World::RIVER_COL + 1)) * 0.5f;
        float y = w.groundHeight(Vec2(mid, bz));
        me.pos = Vec2(mid, bz);
        look(Vec3(mid + 40.0f, y + 1.8f, bz + 8.0f), Vec3(mid - 400.0f, y - 2.0f, bz - 160.0f));
        shot(dir, "18_bridge_skyline");
        Vec2 bk = w.nodePos(Node{World::RIVER_COL + 2, 11});
        me.pos = bk;
        look(Vec3(bk.x - 60.0f, 1.7f, bk.z + World::ROAD_HALF + 2.0f), Vec3(bk.x + 20.0f, 5.0f, bk.z));
        shot(dir, "19_brookfield");
        // The Northport Bridge (steel truss) and the warehouses of Northport
        float bz2 = w.streetZ(World::BRIDGE2_S);
        me.pos = Vec2(bx, bz2);
        clearArea(me.pos, 200.0f);
        look(Vec3(bx - 20.0f, 1.7f, bz2 - 2.6f), Vec3(bx + 200.0f, 10.0f, bz2));
        shot(dir, "31_truss_bridge");
        float y2 = w.groundHeight(Vec2(mid, bz2));
        me.pos = Vec2(mid, bz2);
        look(Vec3(mid - 140.0f, y2 + 3.0f, bz2 - 70.0f), Vec3(mid + 60.0f, y2 + 6.0f, bz2));
        shot(dir, "32_truss_side");
        Vec2 np = w.nodePos(Node{World::RIVER_COL + 2, World::NORTH_S0 + 3});
        me.pos = np;
        look(Vec3(np.x - 60.0f, 1.7f, np.z + World::ROAD_HALF + 2.0f), Vec3(np.x + 20.0f, 6.0f, np.z));
        shot(dir, "33_northport");
        // Sign gantry and truss portal, from the driver's seat height on the Manhattan side
        float gx = w.avenueX(World::RIVER_COL) + World::ROAD_HALF + World::SIDEWALK + 2.0f;
        me.pos = Vec2(gx - 30.0f, bz2);
        look(Vec3(gx - 40.0f, 1.3f, bz2 + World::LANE_OFFSET), Vec3(gx + 60.0f, 5.5f, bz2 + 2.0f));
        shot(dir, "35_bridge_sign");
        me.pos = Vec2(gx - 30.0f, bz);
        look(Vec3(gx - 40.0f, 1.3f, bz + World::LANE_OFFSET), Vec3(gx + 60.0f, 5.5f, bz + 2.0f));
        shot(dir, "36_kingsbridge_sign");
        float tpx = gx + 50.0f;
        float tpy = w.groundHeight(Vec2(tpx - 30.0f, bz2));
        look(Vec3(tpx - 30.0f, tpy + 1.3f, bz2 + World::LANE_OFFSET), Vec3(tpx + 10.0f, tpy + 8.0f, bz2));
        shot(dir, "37_truss_portal");
        me.pos = game.vehicles[game.playerCar].driverDoorPos();
    }

    // 5) Night: same street, 3.5 hours later
    in.triangle = true; game.update(in, 1.0f / 60.0f); in.triangle = false;
    game.clock += 30.0f * 60.0f * 3.6f;
    look(Vec3(treeFreeX(w, corner.x + 14.0f, corner.z + World::ROAD_HALF + 2.0f), 1.7f, corner.z + World::ROAD_HALF + 2.0f), Vec3(corner.x + 60.0f, 6.0f, corner.z - 2.0f));
    shot(dir, "6_night");

    // Weather: a rainy evening and a foggy morning on the same street
    game.weather.mode = 1 + WX_RAIN; game.weather.kind = WX_RAIN;
    game.weather.cloud = 1.0f; game.weather.rain = 1.0f; game.weather.wetness = 1.0f; game.weather.fog = 0.0f;
    game.clock -= 30.0f * 60.0f * 2.6f;   // back to about 6 PM
    look(Vec3(treeFreeX(w, corner.x + 14.0f, corner.z + World::ROAD_HALF + 2.0f), 1.7f, corner.z + World::ROAD_HALF + 2.0f), Vec3(corner.x + 60.0f, 6.0f, corner.z - 2.0f));
    shot(dir, "21_rain");
    game.clock += 30.0f * 60.0f * 3.6f;   // night rain
    shot(dir, "22_rain_night");
    game.weather.rain = 0.0f; game.weather.fog = 1.0f; game.weather.cloud = 0.8f; game.weather.wetness = 0.5f;
    game.clock += 30.0f * 60.0f * 10.5f;
    shot(dir, "23_fog_morning");

    // Night: the bridge's light necklace from the Manhattan shore, and the park's acorn lamps
    game.weather.fog = 0.0f; game.weather.cloud = 0.0f; game.weather.wetness = 0.0f; game.weather.mode = 1 + WX_CLEAR;
    game.clock += 30.0f * 60.0f * 14.0f;   // about 21:00
    {
        float bz = w.streetZ(World::BRIDGE_S);
        float x = w.avenueX(World::RIVER_COL) + World::ROAD_HALF + 4.0f;
        look(Vec3(x, 1.8f, bz - 60.0f), Vec3(x + 300.0f, 25.0f, bz + 20.0f));
        shot(dir, "26_bridge_night");
        float bz2 = w.streetZ(World::BRIDGE2_S);
        look(Vec3(x, 1.8f, bz2 - 80.0f), Vec3(x + 300.0f, 15.0f, bz2 + 10.0f));
        shot(dir, "34_truss_night");
        Vec2 pk = w.paths[0].a;
        Vec2 pk2 = w.paths[1].b;
        look(Vec3(pk.x, 1.7f, pk.z), Vec3(pk2.x, 1.6f, pk2.z));
        shot(dir, "27_park_night");
    }

    // Air 3 over a street at night, searchlight on a corner
    {
        Vec2 c = w.nodePos(Node{6, 9});
        clearArea(c, 90.0f);
        game.airState = AIR_ON_SCENE;
        game.airPos = Vec3(c.x + 25.0f, 62.0f, c.z + 2.0f);
        game.airHeading = 1.9f;
        game.airVel = Vec2(0, 0);
        game.airAim = c + Vec2(-8.0f, 3.0f);
        game.airSpotlight = true;
        look(Vec3(c.x - 70.0f, 1.7f, c.z + 1.0f), Vec3(c.x + 30.0f, 24.0f, c.z + 1.0f));
        shot(dir, "38_air3_night");
        // Day: the helicopter close by, and the K-9 team at a traffic stop with the new paints
        game.startShift(11 * 60);
        game.airSpotlight = false;
        game.airPos = Vec3(c.x + 25.0f, 35.0f, c.z - 20.0f);
        look(Vec3(c.x - 20.0f, 1.7f, c.z + World::ROAD_HALF + 3.0f), Vec3(c.x + 25.0f, 33.0f, c.z - 20.0f));
        shot(dir, "39_air3_day");
        game.airState = AIR_NONE;
        Vec2 k = w.nodePos(Node{3, 4}) + Vec2(45.0f, World::CURB_OFFSET);
        clearArea(k, 70.0f);
        placeCar(MODEL_POLICE_SUV, k, PI * 0.5f, 40, 46, 58);                  // K-9 unit
        placeCar(MODEL_POLICE, k + Vec2(-9.0f, 0.0f), PI * 0.5f, 34, 44, 84);   // Highway navy
        placeCar(MODEL_POLICE_SUV, k + Vec2(-18.0f, 0.0f), PI * 0.5f, 112, 115, 122);   // Ghost grey
        Look handler = {true, false, OUTFIT_COP, HAIR_SHORT, SHOES_BOOT, {28, 36, 64}, {22, 26, 44}, 2, {30, 22, 18}};
        placePed(k + Vec2(4.0f, -4.2f), PI * 1.3f, PED_STANDING, handler);
        int d = placePed(k + Vec2(2.6f, -3.4f), PI * 1.6f, PED_STANDING, handler);
        if (d >= 0) { game.peds[d].isDog = true; game.peds[d].vel = Vec2(0, 0); }
        int d2 = placePed(k + Vec2(-4.0f, -4.6f), PI * 0.5f, PED_STANDING, handler);
        if (d2 >= 0) { game.peds[d2].isDog = true; game.peds[d2].vel = Vec2(1.8f, 0); game.peds[d2].animPhase = 1.1f; game.peds[d2].pose = 0; }
        look(Vec3(k.x + 1.0f, 1.5f, k.z - 9.5f), Vec3(k.x - 3.0f, 0.6f, k.z - 3.0f));
        shot(dir, "40_k9_unit");
        int d3 = placePed(k + Vec2(0.0f, -4.6f), PI * 0.5f, PED_STANDING, handler);
        if (d3 >= 0) { game.peds[d3].isDog = true; game.peds[d3].pose = 1; }
        look(Vec3(k.x + 2.5f, 0.9f, k.z - 7.5f), Vec3(k.x - 0.5f, 0.4f, k.z - 4.4f));
        shot(dir, "41_k9_close");
    }

    // The subway: the entrance on the sidewalk, the platform with a train in, the stairs
    if (w.stationCount > 0) {
        const SubwayStation& st = w.stations[0];
        Vec2 top = w.stairTop(0, 0);
        clearArea(top, 60.0f);
        look(Vec3(top.x + 1.6f, 1.7f, top.z - 7.0f), Vec3(top.x - 0.3f, -0.8f, top.z + 4.0f));
        shot(dir, "42_subway_entrance");
        Ped& me = game.peds[game.playerPed];
        me.underground = true;
        me.pos = Vec2(st.x - 8.0f, st.z0 + 30.0f);
        game.trains[0].phase = 2; game.trains[0].pos = 0.0f; game.trains[0].timer = 6.0f; game.trains[0].doorsOpen = true; game.trains[0].track = 0;
        Look rider = {false, false, OUTFIT_JACKET, HAIR_SHORT, SHOES_SNEAKER, {60, 70, 90}, {40, 40, 50}, 1, {30, 22, 18}};
        Look rider2 = {false, true, OUTFIT_F_COAT, HAIR_LONG, SHOES_FLAT, {150, 40, 50}, {30, 30, 36}, 0, {90, 60, 30}};
        int r1 = placePed(Vec2(st.x - 6.5f, st.z0 + 24.0f), PI * 0.5f, PED_STANDING, rider);
        int r2 = placePed(Vec2(st.x - 8.5f, st.z0 + 36.0f), PI * 0.4f, PED_STANDING, rider2);
        if (r1 >= 0) game.peds[r1].underground = true;
        if (r2 >= 0) game.peds[r2].underground = true;
        look(Vec3(st.x - 5.8f, World::SUB_FLOOR + 1.65f, st.z0 + 15.0f), Vec3(st.x - 3.0f, World::SUB_FLOOR + 1.0f, st.z0 + 40.0f));
        shot(dir, "43_subway_platform");
        game.trains[0].phase = 0;
        look(Vec3(st.x - 6.0f, World::SUB_FLOOR + 1.65f, (st.z0 + st.z1) * 0.5f), Vec3(st.x + 9.0f, World::SUB_FLOOR + 2.4f, (st.z0 + st.z1) * 0.5f - 6.0f));
        shot(dir, "44_subway_across");
        look(Vec3(top.x, World::SUB_FLOOR + 1.65f, top.z + World::STAIR_LEN + 3.0f), Vec3(top.x, -1.0f, top.z));
        shot(dir, "45_subway_stairs");
        me.underground = false;
    }
    // Damage: dents, a flat, smashed lights, a burning wreck; the cracked windshield and the hurt officer
    {
        Ped& me = game.peds[game.playerPed];
        me.underground = false;
        for (int k = 0; k < 4 && game.playerInCar(); ++k) {
            Input none, t; t.triangle = true;
            game.vehicles[game.playerCar].vel = Vec2(0, 0);
            game.update(none, 1.0f / 60.0f); game.update(t, 1.0f / 60.0f);
        }
        printf("damage shots: in car %d\n", (int)game.playerInCar());
        Vec2 row = w.nodePos(Node{2, 3}) + Vec2(25.0f, World::CURB_OFFSET);
        clearArea(row, 70.0f);
        int a = placeCar(MODEL_SEDAN, row, PI * 0.5f, 120, 20, 24);
        int b = placeCar(MODEL_TAXI, row + Vec2(7.5f, 0), PI * 0.5f, 240, 190, 20);
        int c = placeCar(MODEL_COMPACT, row + Vec2(15.0f, 0), PI * 0.5f, 200, 200, 205);
        if (a >= 0) { Vehicle& v = game.vehicles[a]; v.dent[Vehicle::DENT_FRONT] = 0.85f; v.brokenLights = 3; v.windshieldCracked = true; v.health = 20.0f; }
        if (b >= 0) { Vehicle& v = game.vehicles[b]; v.dent[Vehicle::DENT_LEFT] = 0.8f; v.dent[Vehicle::DENT_REAR] = 0.4f; v.flatTires = 1 | 4; v.brokenLights = 4; }
        if (c >= 0) { Vehicle& v = game.vehicles[c]; v.dent[Vehicle::DENT_FRONT] = 0.7f; v.dent[Vehicle::DENT_RIGHT] = 0.5f; v.health = 0.0f; v.fireTimer = 20.0f; }
        me.pos = row + Vec2(0.0f, -12.0f);
        look(Vec3(row.x - 6.0f, 1.7f, row.z - 8.5f), Vec3(row.x + 8.0f, 0.7f, row.z));
        shot(dir, "60_damaged_cars");
        if (a >= 0) {   // close on the crushed sedan's front corner: the bumper bends with the body
            const Vehicle& v = game.vehicles[a];
            Vec2 fw = v.forward(), sd(-fw.z, fw.x);
            Vec2 nose = v.pos + fw * 2.3f;
            Vec2 e = nose + fw * 2.2f - sd * 2.0f;
            look(Vec3(e.x, 0.9f, e.z), Vec3(nose.x, 0.45f, nose.z));
            shot(dir, "83_bumper_bend");
        }
        {   // The crash looks side by side: head-on, rear-ended, T-boned, rolled
            Vec2 row2 = row + Vec2(60.0f, 0.0f);
            clearArea(row2 + Vec2(12.0f, 0.0f), 30.0f);
            const int kinds[4] = {Vehicle::CRASH_HEAD_ON, Vehicle::CRASH_REAR_ENDED, Vehicle::CRASH_T_BONED_RIGHT, Vehicle::CRASH_ROLLED};
            for (int k = 0; k < 4; ++k) {
                int v = placeCar(MODEL_SEDAN, row2 + Vec2(k * 7.0f, 0.0f), PI * 0.5f, k == 3 ? 40 : 200, k == 3 ? 90 : 200, k == 3 ? 60 : 205);
                if (v >= 0) game.vehicles[v].applyCrash(kinds[k], 0.9f, 0x5a5a5u * (k + 1));
            }
            look(Vec3(row2.x + 10.5f, 2.0f, row2.z - 12.0f), Vec3(row2.x + 10.5f, 0.7f, row2.z));
            shot(dir, "85_crash_presets");
        }
        look(Vec3(row.x + 10.0f, 1.2f, row.z - 4.5f), Vec3(row.x + 5.5f, 0.5f, row.z));
        shot(dir, "61_taxi_side_hit");
        look(Vec3(row.x + 9.0f, 1.6f, row.z - 7.0f), Vec3(row.x + 15.0f, 0.9f, row.z));
        shot(dir, "60b_burning_wreck");
        // The officer on foot, just hit: health low, vest half gone
        game.officerHp = 26.0f; game.vestHp = 45.0f; game.hitFlash = 0.8f;
        look(Vec3(row.x - 2.0f, 1.68f, row.z - 10.0f), Vec3(row.x + 12.0f, 1.2f, row.z));
        shot(dir, "62_officer_hurt_hud");
        game.healOfficer(); game.hitFlash = 0.0f;
        // In the cruiser with a cracked windshield
        Vehicle& mine = game.vehicles[game.playerCar];
        mine.reset(mine.model, row + Vec2(-25.0f, 0.0f), PI * 0.5f);
        mine.windshieldCracked = true; mine.flatTires = 1; mine.brokenLights = 1; mine.health = 40.0f;
        me.pos = mine.driverDoorPos();
        Input t; t.triangle = true;
        Input none;
        for (int k = 0; k < 4 && !game.playerInCar(); ++k) { me.pos = mine.driverDoorPos(); game.update(none, 1.0f / 60.0f); game.update(t, 1.0f / 60.0f); }
        for (int f = 0; f < 20; ++f) game.update(none, 1.0f / 60.0f);
        shot(dir, "63_cracked_windshield");
        mine.repair();
        for (int k = 0; k < 4 && game.playerInCar(); ++k) { game.update(none, 1.0f / 60.0f); game.update(t, 1.0f / 60.0f); }
    }

    // A flatbed tow truck hauling a wreck, and the sidearm drawn on foot
    {
        Vec2 row = w.nodePos(Node{3, 3}) + Vec2(25.0f, World::CURB_OFFSET);
        clearArea(row, 60.0f);
        int t = placeCar(MODEL_TOW, row, PI * 0.5f, 232, 178, 28);
        int wk = placeCar(MODEL_SEDAN, row, PI * 0.5f, 24, 46, 96);
        if (t >= 0 && wk >= 0) {
            Vehicle& tr = game.vehicles[t];
            Vehicle& wr = game.vehicles[wk];
            tr.lightsOn = true;
            wr.pos = tr.pos - tr.forward() * 1.1f;
            wr.groundY = tr.groundY + 1.14f;
            wr.carriedBy = t;
            wr.dent[Vehicle::DENT_FRONT] = 0.8f; wr.brokenLights = 3; wr.health = 0.0f; wr.windshieldCracked = true;
        }
        look(Vec3(row.x - 9.0f, 2.0f, row.z - 8.0f), Vec3(row.x + 1.0f, 1.2f, row.z));
        shot(dir, "67_tow_truck");
        if (t >= 0) {   // the cab from the front quarter: the darker glass, the driver behind it
            Vehicle& tr = game.vehicles[t];
            Vec2 fw = tr.forward(), sd(-fw.z, fw.x);
            Vec2 e = tr.pos + fw * 8.5f - sd * 4.5f, at = tr.pos + fw * 2.4f;
            look(Vec3(e.x, 1.6f, e.z), Vec3(at.x, 1.7f, at.z));
            shot(dir, "81_tow_cab");
        }
        if (t >= 0) game.vehicles[t].active = false;
        if (wk >= 0) game.vehicles[wk].active = false;
        // Sidearm up, covering a man on the sidewalk
        Ped& me = game.peds[game.playerPed];
        Vec2 at = row + Vec2(0.0f, 8.0f);
        me.pos = at + Vec2(-7.0f, 0.0f);
        Look guy = {false, false, OUTFIT_HOODIE, HAIR_SHORT, SHOES_SNEAKER, {50, 50, 56}, {40, 40, 50}, 1, {30, 22, 18}};
        int gp = placePed(at, -PI * 0.5f, PED_HANDS_UP, guy);
        game.pistolDraw = 1.0f; game.aiming = true; game.coverTarget = gp;
        game.camYaw = dirHeading(Vec2(1, 0));
        look(Vec3(me.pos.x, 1.66f, me.pos.z), Vec3(at.x, 1.3f, at.z));
        shot(dir, "69_sidearm_cover");
        game.pistolDraw = 0.0f; game.aiming = false; game.coverTarget = -1;
        if (gp >= 0) game.peds[gp].active = false;
    }
    // The flatbed tipped into a ramp mid-load, and the taser drawn
    {
        Vec2 row = w.nodePos(Node{3, 3}) + Vec2(25.0f, World::CURB_OFFSET);
        clearArea(row, 60.0f);
        int t = placeCar(MODEL_TOW, row, PI * 0.5f, 232, 178, 28);
        int wk = placeCar(MODEL_COMPACT, row, PI * 0.5f, 120, 20, 24);
        if (t >= 0 && wk >= 0) {
            Vehicle& tr = game.vehicles[t];
            Vehicle& wr = game.vehicles[wk];
            tr.lightsOn = true;
            game.towTruck = t; game.towTilt = 1.0f;
            wr.pos = tr.pos - tr.forward() * 4.6f;
            wr.groundY = tr.groundY + 0.35f; wr.bodyPitch = -0.17f;
            wr.carriedBy = t;
            wr.dent[Vehicle::DENT_FRONT] = 0.6f; wr.health = 0.0f;
        }
        look(Vec3(row.x + 2.0f, 1.8f, row.z - 9.0f), Vec3(row.x - 3.0f, 0.9f, row.z));
        shot(dir, "71_tow_ramp");
        game.towTruck = -1; game.towTilt = 0.0f;
        if (t >= 0) game.vehicles[t].active = false;
        if (wk >= 0) { game.vehicles[wk].carriedBy = -1; game.vehicles[wk].active = false; }
        Ped& me = game.peds[game.playerPed];
        Vec2 at = row + Vec2(0.0f, 8.0f);
        me.pos = at + Vec2(-6.0f, 0.0f);
        Look guy = {false, false, OUTFIT_JACKET, HAIR_SHORT, SHOES_SNEAKER, {90, 40, 30}, {40, 40, 50}, 2, {30, 22, 18}};
        int gp = placePed(at, -PI * 0.5f, PED_STANDING, guy);
        game.weapon = 1; game.pistolDraw = 1.0f; game.aiming = true; game.coverTarget = gp; game.taserWire = 0.8f; game.taserAt = at;
        look(Vec3(me.pos.x, 1.66f, me.pos.z), Vec3(at.x, 1.2f, at.z));
        shot(dir, "72_taser");
        game.weapon = 0; game.pistolDraw = 0.0f; game.aiming = false; game.coverTarget = -1; game.taserWire = 0.0f;
        if (gp >= 0) game.peds[gp].active = false;
        // Two officers in their vests
        Look cop = {true, false, OUTFIT_COP, HAIR_SHORT, SHOES_BOOT, {28, 36, 64}, {22, 26, 44}, 1, {30, 22, 18}};
        Look cop2 = {true, true, OUTFIT_COP, HAIR_BUN, SHOES_BOOT, {28, 36, 64}, {22, 26, 44}, 0, {90, 60, 30}};
        int c1 = placePed(at + Vec2(0.0f, -0.6f), -PI * 0.5f, PED_STANDING, cop);
        int c2 = placePed(at + Vec2(0.3f, 0.6f), -PI * 0.6f, PED_STANDING, cop2);
        look(Vec3(at.x - 3.2f, 1.6f, at.z - 0.2f), Vec3(at.x, 1.1f, at.z));
        shot(dir, "73_officer_vests");
        if (c1 >= 0) game.peds[c1].active = false;
        if (c2 >= 0) game.peds[c2].active = false;
    }
    // The impound yard in Northport
    if (w.yard.valid) {
        const World::Yard& Y = w.yard;
        Ped& me = game.peds[game.playerPed];
        me.pos = Vec2((Y.gate0 + Y.gate1) * 0.5f, Y.z0 - 6.0f);
        Input none;
        for (int f = 0; f < 30; ++f) game.update(none, 1.0f / 60.0f);
        look(Vec3(Y.x0 - 3.0f, 2.2f, Y.z0 - 10.0f), Vec3((Y.x0 + Y.x1) * 0.5f, 1.0f, (Y.z0 + Y.z1) * 0.5f));
        shot(dir, "74_tow_yard");
    }
    // Hudson General's emergency entrance, from across the street
    if (w.hospitalBuilding >= 0) {
        Vec2 d = w.hospitalDoor, o = w.hospitalOut;
        clearArea(d + o * 10.0f, 30.0f);
        Vec2 e = d + o * 17.0f + Vec2(-8.0f, 0.0f);
        look(Vec3(e.x, 1.7f, e.z), Vec3(d.x, 3.2f, d.z));
        shot(dir, "68_hospital_er");
    }

    // Inside Hudson General's ER: the waiting room and the nurses' station, by day and after midnight
    if (w.hospitalInterior >= 0) {
        const Interior& r = w.interiors[w.hospitalInterior];
        Ped& me = game.peds[game.playerPed];
        me.pos = r.toWorld(r.doorU, 1.5f);
        Input none;
        for (int f = 0; f < 60; ++f) game.update(none, 1.0f / 60.0f);
        Vec2 e = r.toWorld(r.width - 1.0f, 0.8f), t = r.toWorld(r.width * 0.35f, r.depth * 0.45f);
        look(Vec3(e.x, 1.7f, e.z), Vec3(t.x, 1.0f, t.z));
        shot(dir, "75_er_waiting");
    }

    // Walking into the diner: the door swings back toward the wall, out of the way
    for (int i = 0; i < w.interiorCount; ++i) {
        const Interior& r = w.interiors[i];
        if (r.type != INT_DINER) continue;
        Ped& me = game.peds[game.playerPed];
        me.pos = r.toWorld(r.doorU, -0.4f);
        Input none;
        for (int f = 0; f < 60; ++f) game.update(none, 1.0f / 60.0f);
        Vec2 e = r.toWorld(r.doorU, -0.5f), t = r.toWorld(r.doorU, 4.0f);
        look(Vec3(e.x, 1.68f, e.z), Vec3(t.x, 1.5f, t.z));
        shot(dir, "64_diner_doorway");
        break;
    }

    // The precinct at night: the overheads dimmed, the desk lamp on, a drunk sleeping in cell B
    if (w.precinctInterior >= 0) {
        game.startShift(23 * 60);
        const Interior& r = w.interiors[w.precinctInterior];
        for (int i = 0; i < Game::MAX_PEDS; ++i)   // make room: everyone out on the streets goes home
            if (i != game.playerPed && game.peds[i].active && game.peds[i].state != PED_STAFF && game.peds[i].vehicle < 0) game.peds[i].active = false;
        Ped& me = game.peds[game.playerPed];
        me.pos = r.toWorld(w.deskU, w.deskD);
        Input none;
        for (int f = 0; f < 120; ++f) game.update(none, 1.0f / 60.0f);
        Vec2 d0 = r.toWorld(w.deskU - 3.5f, 1.5f), d1 = r.toWorld(w.deskU, 7.5f);
        look(Vec3(d0.x, 1.7f, d0.z), Vec3(d1.x, 1.6f, d1.z));
        shot(dir, "65_precinct_night");
        Vec2 c0 = r.toWorld(w.cells[1].barsU - 0.6f, w.cells[1].benchD), c1 = r.toWorld(w.cells[1].benchU, w.cells[1].benchD);
        look(Vec3(c0.x, 1.55f, c0.z), Vec3(c1.x, 0.8f, c1.z));
        shot(dir, "66_drunk_tank");
    }
    // The ER after midnight: dimmer, a guard by the door, more people waiting
    if (w.hospitalInterior >= 0) {
        const Interior& r = w.interiors[w.hospitalInterior];
        Ped& me = game.peds[game.playerPed];
        me.pos = r.toWorld(r.doorU, 1.5f);
        Input none;
        for (int f = 0; f < 90; ++f) game.update(none, 1.0f / 60.0f);
        Vec2 e = r.toWorld(r.width - 1.0f, 0.8f), t = r.toWorld(r.width * 0.35f, r.depth * 0.45f);
        look(Vec3(e.x, 1.7f, e.z), Vec3(t.x, 1.0f, t.z));
        shot(dir, "76_er_night");
    }
    // Floodlights after dark: the impound yard and the precinct lot
    if (w.yard.valid) {
        const World::Yard& Y = w.yard;
        Ped& me = game.peds[game.playerPed];
        me.pos = Vec2((Y.gate0 + Y.gate1) * 0.5f, Y.z0 - 6.0f);
        Input none;
        for (int f = 0; f < 30; ++f) game.update(none, 1.0f / 60.0f);
        look(Vec3(Y.x0 - 3.0f, 2.2f, Y.z0 - 10.0f), Vec3((Y.x0 + Y.x1) * 0.5f, 1.0f, (Y.z0 + Y.z1) * 0.5f));
        shot(dir, "78_yard_night");
    }
    {
        const World::Lot& L = w.lot;
        Ped& me = game.peds[game.playerPed];
        me.pos = Vec2((L.x0 + L.x1) * 0.5f, L.z0 - 5.0f);
        Input none;
        for (int f = 0; f < 30; ++f) game.update(none, 1.0f / 60.0f);
        look(Vec3(L.gate1 + 2.0f, 2.2f, L.z0 - 6.0f), Vec3((L.x0 + L.x1) * 0.5f - 2.0f, 1.0f, L.z1 - 6.0f));
        shot(dir, "79_lot_night");
    }
    // The CAD's bodycam replay: a clip of the officer drawing on someone, seen on the laptop
    {
        Ped& me = game.peds[game.playerPed];
        Vehicle& car = game.vehicles[game.playerCar];
        me.underground = false;
        Vec2 spot = w.nodePos(Node{2, 5}) + Vec2(30.0f, World::CURB_OFFSET + 6.0f);
        clearArea(spot, 40.0f);
        me.pos = spot;
        Look guy = {false, false, OUTFIT_HOODIE, HAIR_SHORT, SHOES_SNEAKER, {50, 50, 56}, {40, 40, 50}, 1, {30, 22, 18}};
        int gp = placePed(spot + Vec2(6.0f, 1.0f), PI, PED_FLEEING, guy);
        Input none;
        for (int f = 0; f < 60 * 11; ++f) { game.update(none, 1.0f / 60.0f); if (gp >= 0) game.peds[gp].pos = spot + Vec2(6.0f + (f % 240) * 0.02f, 1.0f); }
        game.bodycamEvent(gp, true, false, "Taser fired, 5.2 m, subject resisting");
        for (int f = 0; f < 60 * 5; ++f) game.update(none, 1.0f / 60.0f);
        if (gp >= 0) game.peds[gp].active = false;
        car.reset(car.model, spot + Vec2(0.0f, -6.0f), PI * 0.5f);
        game.applyPatrolCar();
        me.pos = car.driverDoorPos();
        Input t; t.triangle = true;
        for (int k = 0; k < 3 && !game.playerInCar(); ++k) { game.update(none, 1.0f / 60.0f); game.update(t, 1.0f / 60.0f); }
        game.cadTab = CAD_BODYCAM;
        game.update(none, 1.0f / 60.0f);
        Mat4 body = Mat4::trs(Vec3(car.pos, car.groundY + 0.05f), car.heading);
        Vec3 o, r, d, n;
        cabin::screenBasis(cabin::LAPTOP, &o, &r, &d, &n);
        const cabin::Screen& sc2 = cabin::screen(cabin::LAPTOP);
        Vec3 mid = o + r * (sc2.w * 0.5f) + d * (sc2.h * 0.5f);
        Vec3 e = body.transformPoint(mid + n * 0.42f), tt = body.transformPoint(mid);
        game.camPos = e; game.camTarget = tt; game.camRoll = 0;
        shot(dir, "77_cad_bodycam");
        // The dashcam: a car pulling away in front of the cruiser
        Vehicle* other = 0;
        for (int i = 0; i < Game::MAX_VEHICLES; ++i)
            if (game.vehicles[i].active && i != game.playerCar && game.vehicles[i].driver >= 0 && !isPoliceModel(game.vehicles[i].model)) { other = &game.vehicles[i]; break; }
        if (other) {
            int ov = (int)(other - game.vehicles);
            other->reset(other->model, car.pos + Vec2(9.0f, 0.0f), car.heading);
            game.vehicles[ov].vel = Vec2(6.0f, 0.0f);
            for (int f = 0; f < 60 * 3; ++f) { game.update(none, 1.0f / 60.0f); car.vel = Vec2(0, 0); }
            game.dashcamEvent(ov, "Pursuit: sedan, plate HC 4471");
            for (int f = 0; f < 60 * 5; ++f) { game.update(none, 1.0f / 60.0f); car.vel = Vec2(0, 0); }
            game.cadTab = CAD_BODYCAM;
            game.update(none, 1.0f / 60.0f);
            game.camPos = e; game.camTarget = tt; game.camRoll = 0;
            game.clipPlay = 3.5f;   // the replay starts a second before the event: 2.5 s after it
            shot(dir, "80_cad_dashcam");
            // The CASES tab with a long docket and appeals, scrolled down a little
            static const char* names[9] = {"Luis Ortega", "Dana Whitfield", "Marcus Bell", "Tina Kovac", "Andre Mills",
                                           "Rosa Delgado", "Frank Russo", "Amy Chen", "Leon Price"};
            game.courtCount = 6;
            for (int i = 0; i < 6; ++i) {
                Game::CourtCase& c = game.court[i];
                snprintf(c.name, sizeof(c.name), "%s", names[i]);
                c.idRan = i % 2 == 0; c.pc = i % Game::PC_KINDS; c.needsEvidence = i % 3 == 0; c.evidenceIn = i == 3;
            }
            game.appealCount = 3;
            for (int i = 0; i < 3; ++i) {
                Game::Appeal& a = game.appeals[i];
                snprintf(a.name, sizeof(a.name), "%s", names[6 + i]);
                a.kind = i == 1 ? Game::APPEAL_EVIDENCE : Game::APPEAL_WITNESS; a.ready = i == 0; a.evidenceIn = false; a.timer = 100.0f; a.pc = 0;
            }
            game.cadTab = CAD_CASES;
            game.caseScroll = 2;
            game.update(none, 1.0f / 60.0f);
            game.camPos = e; game.camTarget = tt; game.camRoll = 0;
            shot(dir, "84_cad_cases");
            game.courtCount = 0; game.appealCount = 0; game.caseScroll = 0;
        }
    }
    loadingShot(dir);
    return 0;
}
