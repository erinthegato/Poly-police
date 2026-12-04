// Checks the procedural meshes and the draw lists without a GPU.
#include "../source/game/Game.h"
#include "../source/render/Scene.h"
#include <stdio.h>
#include <math.h>
static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { fails++; printf("  FAIL: %s\n", m); } } while (0)

// Every triangle's winding must agree with its stored normal (so back-face culling is safe).
static int badWinding(const MeshData& m) {
    int bad = 0;
    for (int i = 0; i + 2 < m.indexCount; i += 3) {
        const Vertex &a = m.vertices[m.indices[i]], &b = m.vertices[m.indices[i + 1]], &c = m.vertices[m.indices[i + 2]];
        Vec3 n = (Vec3(b.x, b.y, b.z) - Vec3(a.x, a.y, a.z)).cross(Vec3(c.x, c.y, c.z) - Vec3(a.x, a.y, a.z));
        if (n.len() < 1e-9f) continue;
        if (n.dot(Vec3(a.nx, a.ny, a.nz)) < 0) bad++;
    }
    return bad;
}
// For convex primitives, the normal must point away from the center.
static int inwardFaces(const MeshData& m, Vec3 center) {
    int bad = 0;
    for (int i = 0; i + 2 < m.indexCount; i += 3) {
        const Vertex &a = m.vertices[m.indices[i]], &b = m.vertices[m.indices[i + 1]], &c = m.vertices[m.indices[i + 2]];
        Vec3 mid = (Vec3(a.x, a.y, a.z) + Vec3(b.x, b.y, b.z) + Vec3(c.x, c.y, c.z)) * (1.0f / 3.0f);
        if ((mid - center).dot(Vec3(a.nx, a.ny, a.nz)) < -1e-4f) bad++;
    }
    return bad;
}

int main() {
    static Game game;
    game.init(1);
    static MeshLibrary lib;
    lib.build(game.world);
    printf("meshes: %d vertices, %d triangles total, %.1f MB\n", lib.totalVertices(), lib.totalTriangles(), lib.memoryBytes() / 1048576.0f);
    CHECK(lib.memoryBytes() < 40 * 1024 * 1024, "mesh memory fits comfortably in RSX memory (CPU copy freed after upload)");
    int cityTris = 0, pedTris0 = 0, pedTris1 = 0, roomTris = 0, maxRoom = 0;
    for (int c = 0; c < MeshLibrary::CHUNK_COUNT; ++c) cityTris += lib.get(MeshLibrary::MESH_CHUNK0 + c).indexCount / 3;
    for (int r = 0; r < World::MAX_INTERIORS; ++r) {
        int t = lib.get(MeshLibrary::MESH_ROOM0 + r).indexCount / 3;
        roomTris += t; if (t > maxRoom) maxRoom = t;
    }
    // A typical person: head, short hair, shirt, hips, two of each limb
    const int typical[] = {PP_HEAD_M, PP_HAIR_SHORT, PP_TORSO_SHIRT, PP_HIPS, PP_UPPER_SLEEVE, PP_UPPER_SLEEVE,
                           PP_FORE_SLEEVE_R, PP_FORE_SLEEVE_L, PP_THIGH_PANTS, PP_THIGH_PANTS, PP_SHIN_SNEAKER, PP_SHIN_SNEAKER};
    for (int k = 0; k < 12; ++k) { pedTris0 += lib.get(MeshLibrary::pedMesh(typical[k], 0)).indexCount / 3; pedTris1 += lib.get(MeshLibrary::pedMesh(typical[k], 1)).indexCount / 3; }
    printf("city %d tris, rooms %d tris (%d interiors, biggest %d), person close-up %d tris / far %d tris\n",
           cityTris, roomTris, game.world.interiorCount, maxRoom, pedTris0, pedTris1);
    CHECK(cityTris < 360000, "whole-city triangle budget");
    CHECK(game.world.interiorCount >= 8 && maxRoom > 2000 && maxRoom < 20000, "rooms are furnished, within budget");
    CHECK(pedTris0 > 7000 && pedTris0 < 14000, "close-up people are high-poly (GTA IV range)");
    CHECK(pedTris1 < 2500, "distant people are light");
    for (int i = 0; i < MeshLibrary::MESH_COUNT; ++i) {
        const MeshData& m = lib.get(i);
        CHECK(m.vertexCount < 65536, "16-bit index limit");
        if (badWinding(m)) printf("  mesh %d: %d bad triangles\n", i, badWinding(m));
        CHECK(badWinding(m) == 0, "winding matches normals");
        for (int k = 0; k < m.indexCount; ++k) if (m.indices[k] >= m.vertexCount) { CHECK(false, "index in range"); break; }
    }
    // Test primitives for outward-facing normals.
    MeshData t; Vertex vb[4000]; uint16_t ib[6000];
    t.vertices = vb; t.indices = ib; t.vertexCap = 4000; t.indexCap = 6000;
    const char* names[5] = {"box", "cylinder", "sphere", "cylinderX", "beam"};
    for (int k = 0; k < 5; ++k) {
        t.vertexCount = t.indexCount = 0;
        MeshBuilder b(&t);
        Vec3 c(0, 0, 0);
        if (k == 0) { b.box(Vec3(-1, -1, -1), Vec3(1, 1, 1), true, true); }
        if (k == 1) { b.cylinder(Vec3(0, -1, 0), 1, 2, 8); }
        if (k == 2) { b.sphere(c, 1, 8, 6); }
        if (k == 3) { b.cylinderX(c, 1, 1, 10); }
        if (k == 4) { b.beam(Vec3(-1, -0.3f, 0.2f), Vec3(1, 0.5f, -0.1f), 0.2f); }
        int bad = inwardFaces(t, c);
        if (bad) printf("  %s has %d inward faces\n", names[k], bad);
        CHECK(bad == 0, "primitive normals point outward");
    }
    // Car bodies must face outward (otherwise you'd see into the car from outside).
    for (int model = 0; model < MODEL_COUNT; ++model) {
        const MeshData& m = lib.get(MESH_CAR_POLICE + model);
        int side = 0, outward = 0;
        for (int i = 0; i + 2 < m.indexCount; i += 3) {
            const Vertex& a = m.vertices[m.indices[i]];
            if (fabsf(a.nx) < 0.5f || a.a != MAT_GLASS) continue;  // lofted side glass only
            float cx = (a.x + m.vertices[m.indices[i + 1]].x + m.vertices[m.indices[i + 2]].x) / 3.0f;
            if (fabsf(cx) < 0.3f) continue;
            side++;
            if (a.nx * cx > 0) outward++;
        }
        if (outward < side * 9 / 10) printf("  car %d: only %d of %d side faces face outward\n", model, outward, side);
        CHECK(side > 0 && outward == side, "car body faces outward");
    }
    int biggest = 0;
    for (int c = 0; c < MeshLibrary::CHUNK_COUNT; ++c) biggest = biggest > lib.get(MeshLibrary::MESH_CHUNK0 + c).vertexCount ? biggest : lib.get(MeshLibrary::MESH_CHUNK0 + c).vertexCount;
    printf("largest city chunk: %d vertices\n", biggest);
    CHECK(biggest < 40000 - 64, "chunk buffers never overflowed");

    static Scene scene;
    Input in;
    int maxItems = 0, maxQuads = 0;
    for (int f = 0; f < 60 * 40; ++f) {
        if (f == 30) { in.triangle = true; } else in.triangle = false;   // get in the car
        in.r2 = (f > 60 && f < 900) ? 0.6f : 0.0f;
        in.lx = (f > 400 && f < 460) ? 0.8f : 0.0f;
        in.r1 = (f == 1000);                                             // open CAD
        game.update(in, 1.0f / 60.0f);
        scene.build(game, lib, 16.0f / 9.0f);
        if (scene.itemCount > maxItems) maxItems = scene.itemCount;
        if (scene.hudQuadCount > maxQuads) maxQuads = scene.hudQuadCount;
        for (int i = 0; i < scene.itemCount; ++i)
            for (int k = 0; k < 16; ++k) if (!isfinite(scene.items[i].model.m[k])) { CHECK(false, "finite model matrix"); i = scene.itemCount; break; }
    }
    printf("peak draw items %d / %d, HUD quads %d / %d, canvases %d, chunks drawn %d culled %d\n", maxItems, Scene::MAX_ITEMS,
           maxQuads, Scene::MAX_HUD_QUADS, scene.canvasCount, scene.drawnChunks, scene.culledChunks);
    CHECK(game.playerInCar(), "in car");
    CHECK(scene.interiorVisible && scene.canvasCount == cabin::SCREEN_COUNT + 1, "cabin + 5 screens + overlay");
    CHECK(maxItems < Scene::MAX_ITEMS && maxQuads < Scene::MAX_HUD_QUADS, "lists have headroom");
    // The laptop screen must be in front of the driver (inside the view when looking at it).
    const Canvas& lap = scene.canvases[cabin::LAPTOP];
    Vec3 p = lap.mvp.transformPoint(Vec3(268, 196, 0));
    float w = lap.mvp.at(3, 0) * 268 + lap.mvp.at(3, 1) * 196 + lap.mvp.at(3, 3);
    printf("laptop center in clip space: x=%.2f y=%.2f w=%.2f (CAD open=%d)\n", p.x / w, p.y / w, w, game.cadOpen);
    CHECK(w > 0 && fabsf(p.x / w) < 1 && fabsf(p.y / w) < 1, "laptop visible when using the CAD");
    printf("%s\n", fails ? "RENDER TESTS FAILED" : "render tests passed");
    return fails ? 1 : 0;
}
