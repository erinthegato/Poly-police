// Developer preview: renders the same draw lists the PS3 uses with a simple CPU
// rasterizer and writes PPM screenshots. Shading mirrors shaders/world.fcg roughly.
//   make -f tests/Makefile.pc preview
#include "../source/game/Game.h"
#include "../source/render/Scene.h"
#include "../source/render/FontData.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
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
    *alphaOut = 1.0f;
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
    if (mat >= 55 && mat <= 135) {
        float k = mat <= 65 ? it.flash[1] : mat <= 85 ? it.flash[0] : mat <= 115 ? maxf(it.flash[3], 0.15f) : mat <= 125 ? it.flash[2] : 1.0f;
        if (mat > 125) { base = mul3(base, Vec3(it.tint[0], it.tint[1], it.tint[2])); *alphaOut = it.tint[3]; }
        emissive = base * (0.25f + k);
        base = base * 0.2f;
        unlit = mat > 125;
    }
    if (mat >= 228 && mat <= 232) base = mul3(base, Vec3(it.flash[0], it.flash[1], it.flash[2]));
    if (mat >= 238 && mat <= 242) { base = mul3(base, Vec3(it.tint[0], it.tint[1], it.tint[2])); spec = 0.6f; shin = 40; }
    if (mat >= 195 && mat <= 215) { spec = 0.9f; shin = 60; }
    if (mat >= 155 && mat <= 175) {
        // Procedural windows from the wall UVs (meters).
        float fw = mat >= 168 ? 1.6f : 3.2f, fh = mat >= 163 && mat <= 167 ? 4.6f : 3.4f;
        float cu = fractf(v.u / fw), cvv = fractf(v.v / fh);
        bool win = mat >= 168 ? (cu > 0.06f && cvv > 0.08f) : (cu > 0.22f && cu < 0.78f && cvv > 0.25f && cvv < 0.85f);
        if (mat >= 163 && mat <= 167) win = cu > 0.1f && cu < 0.9f && cvv > 0.05f && cvv < 0.75f;
        if (win) {
            float h = fractf(sinf(floorf(v.u / fw) * 12.9898f + floorf(v.v / fh) * 78.233f) * 43758.5f);
            base = Vec3(0.08f, 0.1f, 0.13f) + Vec3(0.05f, 0.05f, 0.04f) * h;
            spec = 0.8f; shin = 50;
            if (L.night > 0.3f && h > 0.55f) emissive = Vec3(0.9f, 0.75f, 0.45f) * L.night;
        }
    }
    if (unlit) return emissive;
    float ndl = maxf(N.dot(L.sunDir), 0.0f);
    Vec3 amb = lerp3(L.groundColor, L.skyColor, N.y * 0.5f + 0.5f);
    Vec3 Hh = (L.sunDir + V).normalized();
    float s = powf(maxf(N.dot(Hh), 0.0f), shin) * spec;
    Vec3 c = mul3(base, L.sunColor * ndl + amb * 0.9f) + L.sunColor * s + emissive;
    if (mat >= 195 && mat <= 242) {
        float fres = 0.04f + 0.96f * powf(1.0f - maxf(N.dot(V), 0.0f), 5.0f);
        Vec3 R = (V * -1.0f) + N * (2.0f * N.dot(V));
        Vec3 env = lerp3(L.horizonColor, L.skyColor, clampf(R.y * 2.0f, 0, 1));
        c = lerp3(c, env, fres * (mat >= 238 ? 0.5f : 0.8f));
    }
    if (it.pass != PASS_INTERIOR) {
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
    Mat4 mvp = (it.pass == PASS_INTERIOR ? sc.viewProjInterior : sc.viewProj) * it.model;
    bool blend = it.pass == PASS_BLEND;
    bool dw = it.pass == PASS_OPAQUE || it.pass == PASS_INTERIOR;
    for (int i = 0; i + 2 < m.indexCount; i += 3) {
        CV v[3];
        for (int k = 0; k < 3; ++k) {
            const Vertex& s = m.vertices[m.indices[i + k]];
            Vec3 p(s.x, s.y, s.z);
            Vec3 c = mvp.transformPoint(p);
            v[k].x = c.x; v[k].y = c.y; v[k].z = c.z;
            v[k].w = mvp.at(3, 0) * p.x + mvp.at(3, 1) * p.y + mvp.at(3, 2) * p.z + mvp.at(3, 3);
            v[k].wp = it.model.transformPoint(p);
            v[k].n = it.model.transformDir(Vec3(s.nx, s.ny, s.nz));
            v[k].u = s.u; v[k].v = s.v;
            v[k].r = s.r / 255.0f; v[k].g = s.g / 255.0f; v[k].b = s.b / 255.0f; v[k].a = s.a / 255.0f;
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
            if (!c.depthTest) v[k].z = -v[k].w;  // always in front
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

int main(int argc, char** argv) {
    const char* outDir = argc > 1 ? argv[1] : ".";
    static Game game;
    game.init(1);
    static MeshLibrary lib;
    lib.build(game.world);
    static Scene scene;
    char path[256];
    Input in;
    // 1) On foot, looking at the cruiser and the street
    game.update(in, 0.5f);
    game.camYaw = game.vehicles[game.playerCar].heading + 1.2f;
    in.ry = 0; game.update(in, 1.0f / 60.0f);
    scene.build(game, lib, 16.0f / 9.0f);
    snprintf(path, sizeof(path), "%s/1_on_foot.ppm", outDir); render(scene, lib, path);
    // 2) In the driver's seat
    in.triangle = true; game.update(in, 1.0f / 60.0f); in.triangle = false;
    in.r2 = 0.7f; for (int i = 0; i < 150; ++i) game.update(in, 1.0f / 60.0f);
    in.r2 = 0; in.l2 = 0.3f; for (int i = 0; i < 20; ++i) game.update(in, 1.0f / 60.0f); in.l2 = 0;
    in.circle = true; game.update(in, 1.0f / 60.0f); in.circle = false;
    for (int i = 0; i < 30; ++i) game.update(in, 1.0f / 60.0f);
    scene.build(game, lib, 16.0f / 9.0f);
    snprintf(path, sizeof(path), "%s/2_driving.ppm", outDir); render(scene, lib, path);
    // 3) Using the CAD laptop
    in.r1 = true; game.update(in, 1.0f / 60.0f); in.r1 = false;
    for (int i = 0; i < 60; ++i) game.update(in, 1.0f / 60.0f);
    scene.build(game, lib, 16.0f / 9.0f);
    snprintf(path, sizeof(path), "%s/3_cad.ppm", outDir); render(scene, lib, path);
    in.r1 = true; game.update(in, 1.0f / 60.0f); in.r1 = false;
    // 4) People: put three pedestrians in front of an on-foot officer in different poses
    in.triangle = true; game.update(in, 1.0f / 60.0f); in.triangle = false;
    for (int i = 0; i < 40; ++i) game.update(in, 1.0f / 60.0f);
    Ped& me = game.peds[game.playerPed];
    game.camPitch = -0.1f;
    Vec2 f = headingDir(game.camYaw), r = f.right();
    int states[3] = {PED_FLEEING, PED_HANDS_UP, PED_KNOCKED};
    for (int k = 0; k < 3; ++k) {
        for (int i = 0; i < Game::MAX_PEDS; ++i) {
            Ped& p = game.peds[i];
            if (p.active) continue;
            p = Ped(); p.active = true; p.vehicle = -1; p.homeCar = -1;
            p.pos = me.pos + f * 4.5f + r * ((k - 1) * 1.6f);
            p.heading = game.camYaw + PI + (k == 0 ? 1.2f : 0.0f);
            p.state = states[k]; p.prevState = PED_STANDING;
            p.shirt[0] = 150; p.shirt[1] = 40 + k * 60; p.shirt[2] = 40; p.pants[0] = p.pants[1] = 40; p.pants[2] = 80;
            p.skin[0] = 200; p.skin[1] = 150; p.skin[2] = 110;
            p.vel = k == 0 ? headingDir(p.heading) * 5.0f : Vec2();
            p.animPhase = 1.0f; p.fallDir = headingDir(game.camYaw); p.stateTimer = 0.3f;
            Rng rr(5); p.profile.generate(rr, 0);
            break;
        }
    }
    scene.build(game, lib, 16.0f / 9.0f);
    snprintf(path, sizeof(path), "%s/4_people.ppm", outDir); render(scene, lib, path);
    return 0;
}
