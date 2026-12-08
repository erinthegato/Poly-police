// Checks the procedural meshes and the draw lists without a GPU.
#include "../source/game/Game.h"
#include "../source/render/Scene.h"
#include "../source/render/Models.h"
#include "../source/render/Touch.h"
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


static TouchControls touch;
// Where canvas pixel (u, v) of canvas ci lands on the screen (0..1, y down).
static bool canvasToScreen(const Scene& s, int ci, float u, float v, float* sx, float* sy) {
    if (ci < 0) return false;
    const Mat4& M = s.canvases[ci].mvp;
    float x = M.at(0, 0) * u + M.at(0, 1) * v + M.at(0, 3), y = M.at(1, 0) * u + M.at(1, 1) * v + M.at(1, 3);
    float w = M.at(3, 0) * u + M.at(3, 1) * v + M.at(3, 3);
    if (w <= 0) return false;
    *sx = (x / w + 1.0f) * 0.5f; *sy = (1.0f - y / w) * 0.5f;
    return true;
}
// One tap: finger down for a few frames, then up. Each frame: touch -> game -> scene.
static void settle(Game& g, Scene& s, MeshLibrary& lib) {   // let the head turn back to the road
    for (int f = 0; f < 150; ++f) { Input in; touch.update(0, 0, s, g, in); g.update(in, 1.0f / 60.0f); s.build(g, lib, 16.0f / 9.0f); }
}
static void tapAt(Game& g, Scene& s, MeshLibrary& lib, float x, float y) {
    for (int f = 0; f < 4; ++f) {
        Input in;
        TouchPoint tp = {7, x, y};
        touch.update(&tp, f < 3 ? 1 : 0, s, g, in);
        g.update(in, 1.0f / 60.0f);
        s.build(g, lib, 16.0f / 9.0f);
    }
}

int main() {
    static Game game;
    game.init(1);
    static MeshLibrary lib;
    lib.build(game.world);
    int lodTris = 0;
    for (int c = 0; c < MeshLibrary::CHUNK_COUNT; ++c) lodTris += lib.get(MeshLibrary::MESH_LOD0 + c).indexCount / 3;
    int streamed = lib.streamSync(game.world, game.playerPos(), MeshLibrary::CHUNK_COUNT);
    printf("meshes: %d vertices, %d triangles total, %.1f MB (%d detailed chunks streamed in, %.1f MB of them)\n", lib.totalVertices(),
           lib.totalTriangles(), lib.memoryBytes() / 1048576.0f, streamed, lib.residentChunkBytes() / 1048576.0f);
    CHECK(lib.memoryBytes() < 72 * 1024 * 1024, "resident mesh memory fits comfortably in RSX memory");
    CHECK(streamed >= 12 && streamed < 90, "a sensible number of chunks around the player");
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
    printf("far city %d tris, streamed city %d tris, rooms %d tris (%d interiors, biggest %d), person close-up %d tris / far %d tris\n",
           lodTris, cityTris, roomTris, game.world.interiorCount, maxRoom, pedTris0, pedTris1);
    CHECK(lodTris < 120000, "far city stays light");
    CHECK(cityTris < 900000, "streamed detail within budget");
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
    CHECK(biggest < 60000 - 64, "chunk buffers never overflowed");

    // Vita edition: PS1-style people
    {
        static MeshLibrary vl;
        vl.ps1People = true;
        buildPeople(vl);
        int tris = 0, bad = 0;
        for (int k = 0; k < 12; ++k) tris += vl.get(MeshLibrary::pedMesh(typical[k], 0)).indexCount / 3;
        for (int p = 0; p < PP_COUNT; ++p) bad += badWinding(vl.get(MeshLibrary::pedMesh(p, 0)));
        printf("PS1-style person (Vita): %d triangles, %d bad triangles\n", tris, bad);
        CHECK(tris > 150 && tris < 800, "Vita people are PS1-light");
        CHECK(bad == 0, "Vita people winding matches normals");
    }

    // Memory check: worst spot on the whole map (both boroughs, both bridges, the park, midtown)
    // for each streaming budget. GPU memory = always-resident meshes + the detailed chunks around you.
    {
        int fixedBytes = 0;
        for (int i = 0; i < MeshLibrary::MESH_COUNT; ++i) {
            if (MeshLibrary::isChunkMesh(i)) continue;
            const MeshData& m = lib.get(i);
            fixedBytes += m.vertexCount * (int)sizeof(Vertex) + m.indexCount * 2;
        }
        const World& w = game.world;
        float riverMid = (w.avenueX(World::RIVER_COL) + w.avenueX(World::RIVER_COL + 1)) * 0.5f;
        Vec2 spots[] = {w.nodePos(Node{6, 8}), w.nodePos(Node{5, 22}), w.nodePos(Node{9, 12}),
                        Vec2(riverMid, w.streetZ(World::BRIDGE_S)), Vec2(riverMid, w.streetZ(World::BRIDGE2_S)),
                        w.nodePos(Node{World::RIVER_COL + 2, 12}), w.nodePos(Node{World::RIVER_COL + 2, World::NORTH_S0 + 3}),
                        w.nodePos(Node{World::RIVER_COL + 1, World::NORTH_S0 + 1}), w.precinctDropoff()};
        const int SPOTS = sizeof(spots) / sizeof(spots[0]);
        struct Budget { const char* name; float build, evict; int limitMB; } budgets[3] = {
            {"PS3", 470.0f, 640.0f, 96}, {"Vita", 320.0f, 460.0f, 64}, {"Vita smoother", 250.0f, 380.0f, 48}};
        float saveB = MeshLibrary::BUILD_RADIUS, saveE = MeshLibrary::EVICT_RADIUS;
        for (int k = 0; k < 3; ++k) {
            MeshLibrary::BUILD_RADIUS = budgets[k].build; MeshLibrary::EVICT_RADIUS = budgets[k].evict;
            int peak = 0, peakSpot = 0, peakChunks = 0;
            for (int i = 0; i < SPOTS; ++i) {
                int ev[MeshLibrary::CHUNK_COUNT];
                int n = lib.chunksToEvict(w, spots[i], ev, MeshLibrary::CHUNK_COUNT);
                for (int e = 0; e < n; ++e) lib.dropChunk(ev[e]);
                lib.streamSync(w, spots[i], MeshLibrary::CHUNK_COUNT);
                // the worst case is everything inside the evict radius still resident
                int bytes = fixedBytes + lib.residentChunkBytes(), chunks = 0;
                for (int c = 0; c < MeshLibrary::CHUNK_COUNT; ++c) if (lib.chunkState[c] == MeshLibrary::CH_READY) chunks++;
                if (bytes > peak) { peak = bytes; peakSpot = i; peakChunks = chunks; }
            }
            printf("memory %-13s: fixed %.1f MB, peak %.1f MB with %d detailed chunks (spot %d)\n", budgets[k].name,
                   fixedBytes / 1048576.0f, peak / 1048576.0f, peakChunks, peakSpot);
            CHECK(peak < budgets[k].limitMB * 1024 * 1024, "mesh memory stays within the platform budget everywhere on the map");
        }
        MeshLibrary::BUILD_RADIUS = saveB; MeshLibrary::EVICT_RADIUS = saveE;
        int ev[MeshLibrary::CHUNK_COUNT];
        int n = lib.chunksToEvict(w, game.playerPos(), ev, MeshLibrary::CHUNK_COUNT);
        for (int e = 0; e < n; ++e) lib.dropChunk(ev[e]);
        lib.streamSync(w, game.playerPos(), MeshLibrary::CHUNK_COUNT);
    }

    {
        int nearT = lib.get(MESH_HELI).indexCount / 3, farT = lib.get(MESH_HELI_FAR).indexCount / 3;
        printf("Air 3: %d triangles up close, %d far away\n", nearT, farT);
        CHECK(farT > 0 && farT < 400 && farT * 4 < nearT, "the far helicopter is light");
    }
    static Scene scene;
    Input in;
    int maxItems = 0, maxQuads = 0, maxFrameTris = 0;
    for (int f = 0; f < 60 * 40; ++f) {
        if (f == 30) { in.triangle = true; } else in.triangle = false;   // get in the car
        in.r2 = (f > 60 && f < 900) ? 0.6f : 0.0f;
        in.lx = (f > 400 && f < 460) ? 0.8f : 0.0f;
        in.r1 = (f == 1000);                                             // open CAD
        game.update(in, 1.0f / 60.0f);
        lib.streamSync(game.world, game.playerPos(), 2);
        scene.build(game, lib, 16.0f / 9.0f);
        int frameTris = 0;
        for (int i = 0; i < scene.itemCount; ++i) frameTris += lib.get(scene.items[i].mesh).indexCount / 3;
        if (frameTris > maxFrameTris) maxFrameTris = frameTris;
        if (scene.itemCount > maxItems) maxItems = scene.itemCount;
        if (scene.hudQuadCount > maxQuads) maxQuads = scene.hudQuadCount;
        for (int i = 0; i < scene.itemCount; ++i)
            for (int k = 0; k < 16; ++k) if (!isfinite(scene.items[i].model.m[k])) { CHECK(false, "finite model matrix"); i = scene.itemCount; break; }
    }
    printf("peak draw items %d / %d, HUD quads %d / %d, canvases %d, chunks drawn %d culled %d\n", maxItems, Scene::MAX_ITEMS,
           maxQuads, Scene::MAX_HUD_QUADS, scene.canvasCount, scene.drawnChunks, scene.culledChunks);
    printf("peak triangles submitted in one frame: %d\n", maxFrameTris);
    CHECK(maxFrameTris < 700000, "per-frame triangle budget (RSX)");
    CHECK(game.playerInCar(), "in car");
    CHECK(scene.interiorVisible && scene.canvasCount == cabin::SCREEN_COUNT + 1, "cabin + 5 screens + overlay");
    CHECK(maxItems < Scene::MAX_ITEMS && maxQuads < Scene::MAX_HUD_QUADS, "lists have headroom");
    // The laptop screen must be in front of the driver (inside the view when looking at it).
    const Canvas& lap = scene.canvases[cabin::LAPTOP];
    Vec3 p = lap.mvp.transformPoint(Vec3(268, 196, 0));
    float w = lap.mvp.at(3, 0) * 268 + lap.mvp.at(3, 1) * 196 + lap.mvp.at(3, 3);
    printf("laptop center in clip space: x=%.2f y=%.2f w=%.2f (CAD open=%d)\n", p.x / w, p.y / w, w, game.cadOpen);
    CHECK(w > 0 && fabsf(p.x / w) < 1 && fabsf(p.y / w) < 1, "laptop visible when using the CAD");
    // ---- Touchscreen (Vita): every in-car control by tapping the screens
    {
        float sx, sy;
        tapAt(game, scene, lib, 0.5f, 0.2f);   // tap the road: puts the laptop away
        CHECK(!game.cadOpen, "touch: tapping the view closes the CAD");
        settle(game, scene, lib);
        Vehicle& car = game.vehicles[game.playerCar];
        bool lights = car.lightsOn;
        tapAt(game, scene, lib, 0.25f, 0.75f);   // lower half of the view: glance down at the controls
        for (int f = 0; f < 60; ++f) { Input in; touch.update(0, 0, scene, game, in); game.update(in, 1.0f / 60.0f); scene.build(game, lib, 16.0f / 9.0f); }
        const cabin::Screen& con = cabin::screen(cabin::CONSOLE);
        float bw = (con.canvasW - 20) / 4.0f, bh = (con.canvasH - 14) / 2.0f;   // 4 x 2 buttons
        bool ok = canvasToScreen(scene, scene.screenCanvas[cabin::CONSOLE], 4 + bw * 0.5f, 4 + bh * 0.5f, &sx, &sy);
        CHECK(game.cadOpen == false, "touch: a glance doesn't open the laptop");
        printf("touch: LIGHTS button at %.2f, %.2f of the screen (in front %d, cam pitch %.2f orbit %.2f)\n", sx, sy, ok, game.camPitch, game.camOrbit);
        CHECK(ok && sx > 0 && sx < 1 && sy > 0 && sy < 1, "touch: the light controller is on screen");
        tapAt(game, scene, lib, sx, sy);
        CHECK(car.lightsOn != lights, "touch: LIGHTS toggles the lightbar");
        canvasToScreen(scene, scene.screenCanvas[cabin::CONSOLE], 4 + bw * 1.5f + 4, 4 + bh * 0.5f, &sx, &sy);
        tapAt(game, scene, lib, sx, sy);
        CHECK(car.siren == SIREN_WAIL && car.lightsOn, "touch: WAIL starts the siren");
        tapAt(game, scene, lib, sx, sy);
        CHECK(car.siren == SIREN_OFF, "touch: WAIL again stops it");
        const cabin::Screen& lap = cabin::screen(cabin::LAPTOP);
        canvasToScreen(scene, scene.screenCanvas[cabin::LAPTOP], lap.canvasW * 0.5f, lap.canvasH * 0.6f, &sx, &sy);
        tapAt(game, scene, lib, sx, sy);
        CHECK(game.cadOpen, "touch: tapping the laptop opens the CAD");
        canvasToScreen(scene, scene.screenCanvas[cabin::LAPTOP], lap.canvasW * 0.875f, 54.0f, &sx, &sy);
        tapAt(game, scene, lib, sx, sy);
        CHECK(game.cadTab == CAD_TABS - 1, "touch: CAD tabs");
        // The CASES tab with a long docket: drag the page up to scroll down (Vita)
        game.courtCount = 6;
        for (int i = 0; i < 6; ++i) { snprintf(game.court[i].name, sizeof(game.court[i].name), "Case %d", i); game.court[i].pc = 0; }
        canvasToScreen(scene, scene.screenCanvas[cabin::LAPTOP], lap.canvasW * (CAD_CASES + 0.5f) / CAD_TABS, 54.0f, &sx, &sy);
        tapAt(game, scene, lib, sx, sy);
        CHECK(game.cadTab == CAD_CASES, "touch: the CASES tab");
        {
            float ax, ay, bx2, by2;
            canvasToScreen(scene, scene.screenCanvas[cabin::LAPTOP], lap.canvasW * 0.5f, lap.canvasH * 0.85f, &ax, &ay);
            canvasToScreen(scene, scene.screenCanvas[cabin::LAPTOP], lap.canvasW * 0.5f, lap.canvasH * 0.35f, &bx2, &by2);
            int before = game.caseScroll;
            for (int f = 0; f <= 12; ++f) {   // finger down, slides up, lifts
                Input in;
                float t = f / 10.0f;
                TouchPoint tp = {9, ax + (bx2 - ax) * minf(t, 1.0f), ay + (by2 - ay) * minf(t, 1.0f)};
                touch.update(&tp, f < 12 ? 1 : 0, scene, game, in);
                game.update(in, 1.0f / 60.0f);
                scene.build(game, lib, 16.0f / 9.0f);
            }
            printf("touch: dragged the CASES page, scroll %d -> %d\n", before, game.caseScroll);
            CHECK(game.caseScroll > before && game.cadOpen, "touch: dragging the page up scrolls the docket");
        }
        game.courtCount = 0; game.caseScroll = 0;
        tapAt(game, scene, lib, 0.5f, 0.2f);
        settle(game, scene, lib);
        const cabin::Screen& gps = cabin::screen(cabin::GPS);
        canvasToScreen(scene, scene.screenCanvas[cabin::GPS], gps.canvasW * 0.5f + 42.0f, (gps.canvasH - 24) * 0.5f, &sx, &sy);
        Vec2 me = game.playerPos();
        tapAt(game, scene, lib, sx, sy);
        printf("touch: route set %.0f m east of the car\n", (game.waypoint - me).x);
        CHECK(game.hasWaypoint && absf((game.waypoint - me).x - 100.0f) < 25.0f, "touch: tapping the GPS map sets a route");
        tapAt(game, scene, lib, 0.25f, 0.75f);   // glance down again
        for (int f = 0; f < 60; ++f) { Input in; touch.update(0, 0, scene, game, in); game.update(in, 1.0f / 60.0f); scene.build(game, lib, 16.0f / 9.0f); }
        canvasToScreen(scene, scene.screenCanvas[cabin::CONSOLE], 4 + bw * 2.5f + 8, 4 + bh * 1.5f + 6, &sx, &sy);
        tapAt(game, scene, lib, sx, sy);
        CHECK(game.vehicles[game.playerCar].wipers, "touch: WIPER starts the wipers");
        canvasToScreen(scene, scene.screenCanvas[cabin::CONSOLE], 4 + bw * 1.5f + 4, 4 + bh * 1.5f + 6, &sx, &sy);
        tapAt(game, scene, lib, sx, sy);
        CHECK(game.menu.id == MENU_RADIO, "touch: RADIO opens the radio menu");
        int closeLine = game.menu.count - 1;
        float y0 = 600 - game.menu.count * 27.0f + closeLine * 27 + 13;
        tapAt(game, scene, lib, 1000.0f / Scene::HUD_W, y0 / Scene::HUD_H);
        CHECK(game.menu.id == MENU_NONE, "touch: tapping a menu line chooses it");
    }
    printf("%s\n", fails ? "RENDER TESTS FAILED" : "render tests passed");
    return fails ? 1 : 0;
}
