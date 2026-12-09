#include "Scene.h"
#include "FontData.h"
#include "../game/Game.h"
#include <stdio.h>
#include <string.h>

static const float MPH = 2.23694f;
float Scene::fogScale = 1.0f;
bool Scene::instantFade = false;
float Scene::touchHint = 0.0f;

// Pulsing amber frame around something you can tap (Vita, until you've used it a few times).
void Scene::hintOutline(const Game& g, float x, float y, float w, float h) {
    if (touchHint <= 0.0f) return;
    int a = (int)((0.45f + 0.35f * sinf(g.clock * 5.0f)) * 255.0f * touchHint);
    uint32_t c = RGBA(250, 190, 50, a);
    float t = 3.0f;
    rect(x, y, w, t, c); rect(x, y + h - t, w, t, c);
    rect(x, y, t, h, c); rect(x + w - t, y, t, h, c);
}

Scene::Scene() : itemCount(0), hudQuadCount(0), canvasCount(0), interiorVisible(false),
                 culledChunks(0), drawnChunks(0), clipOn(false), clipX(0), clipY(0), clipW(0), clipH(0) {
    for (int c = 0; c < MeshLibrary::CHUNK_COUNT; ++c) chunkFade[c] = 0.0f;
    for (int k = 0; k < 8; ++k) glassWet[k] = 0.0f;
    lastClock = 0.0f;
}

DrawItem* Scene::add(int mesh, int pass, const Mat4& m) {
    if (itemCount >= MAX_ITEMS) return 0;
    DrawItem* it = &items[itemCount++];
    it->mesh = mesh;
    it->pass = pass;
    it->model = m;
    for (int i = 0; i < 4; ++i) { it->tint[i] = 1.0f; it->flash[i] = 0.0f; it->dent[i] = 0.0f; it->dentBox[i] = 1000.0f; }
    return it;
}

bool Scene::visible(const Vec3& c, float r) const {
    for (int i = 0; i < 6; ++i)
        if (planes[i][0] * c.x + planes[i][1] * c.y + planes[i][2] * c.z + planes[i][3] < -r) return false;
    return true;
}

static void setColor(float* out, const uint8_t c[3], float a = 1.0f) {
    out[0] = c[0] / 255.0f; out[1] = c[1] / 255.0f; out[2] = c[2] / 255.0f; out[3] = a;
}

// ------------------------------------------------------------------ lighting / time of day
void Scene::computeLighting(const Game& g) {
    float minutes = g.gameMinutesF();
    float dayT = fmodf(minutes, 1440.0f);
    // Sun rises at 6:00 and sets at 19:30.
    float t = (dayT - 360.0f) / (1170.0f - 360.0f);
    float elev = sinf(clampf(t, -0.2f, 1.2f) * PI);
    float azimuth = lerpf(-1.9f, 1.9f, clampf(t, 0.0f, 1.0f));
    Vec3 sun(sinf(azimuth) * cosf(elev * 1.2f), maxf(elev, -0.3f), -0.35f);
    light.sunDir = sun.normalized();
    float day = clampf(elev * 3.0f + 0.15f, 0.0f, 1.0f);
    float golden = clampf(1.0f - elev * 2.2f, 0.0f, 1.0f) * day;
    light.night = 1.0f - day;
    light.sunColor = Vec3(lerpf(1.0f, 1.25f, golden), lerpf(0.97f, 0.78f, golden), lerpf(0.9f, 0.5f, golden)) * (1.15f * day);
    light.skyColor = lerp3(Vec3(0.03f, 0.05f, 0.10f), Vec3(0.32f, 0.52f, 0.85f), day);
    light.horizonColor = lerp3(Vec3(0.10f, 0.10f, 0.16f), lerp3(Vec3(0.75f, 0.80f, 0.86f), Vec3(1.0f, 0.70f, 0.45f), golden), day);
    light.groundColor = lerp3(Vec3(0.04f, 0.04f, 0.05f), Vec3(0.30f, 0.27f, 0.24f), day);
    light.fogColor = light.horizonColor * 0.95f;
    light.fogStart = 70.0f;
    light.fogRange = lerpf(450.0f, 650.0f, day) * fogScale;
    light.fogMax = 0.92f;
    // Weather: clouds dim the sun and grey the sky, rain and fog pull the haze in
    const Weather& w = g.weather;
    Vec3 grey = lerp3(Vec3(0.05f, 0.055f, 0.065f), Vec3(0.50f, 0.53f, 0.57f), day);
    light.sunColor = light.sunColor * (1.0f - 0.72f * w.cloud);
    light.skyColor = lerp3(light.skyColor, grey * 0.9f, w.cloud * 0.85f);
    light.horizonColor = lerp3(light.horizonColor, grey, w.cloud * 0.8f);
    light.groundColor = lerp3(light.groundColor, grey * 0.55f, w.cloud * 0.5f);
    light.fogColor = light.horizonColor * 0.95f;
    light.fogRange *= lerpf(1.0f, 0.5f, w.rain) * lerpf(1.0f, 0.22f, w.fog);
    light.fogStart *= lerpf(1.0f, 0.35f, maxf(w.fog, w.rain * 0.5f));
    light.wetness = w.wetness;
    light.puddles = clampf(w.wetness * 1.3f - 0.3f, 0.0f, 1.0f);
    light.rain = w.rain;
}

// ------------------------------------------------------------------ build
void Scene::build(const Game& g, const MeshLibrary& lib, float aspect) {
    itemCount = 0;
    hudQuadCount = 0;
    canvasCount = 0;
    clipOn = false;
    for (int i = 0; i < cabin::SCREEN_COUNT; ++i) screenCanvas[i] = -1;
    overlayCanvas = -1;
    computeLighting(g);

    eye = g.camPos;
    view = Mat4::lookAt(g.camPos, g.camTarget, g.camUp());
    bool inCar = g.playerInCar();
    // ~64 degrees vertical; using the laptop narrows the view like leaning in to read it.
    float fov = inCar ? (g.cadOpen ? 0.66f : 1.12f) : 1.08f;
    // The world uses a farther near plane (better depth precision); the cabin gets its own.
    proj = Mat4::perspective(fov, aspect, inCar ? 0.45f : 0.15f, MeshLibrary::FAR_DRAW + 100.0f);
    projInterior = Mat4::perspective(fov, aspect, 0.03f, 4.0f);
    viewProj = proj * view;
    viewProjInterior = projInterior * view;
    const Mat4& M = viewProj;
    for (int i = 0; i < 3; ++i) {
        for (int s = 0; s < 2; ++s) {
            float* p = planes[i * 2 + s];
            float sign = s == 0 ? 1.0f : -1.0f;
            for (int k = 0; k < 4; ++k) p[k] = M.at(3, k) + sign * M.at(i, k);
            float l = sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
            for (int k = 0; k < 4; ++k) p[k] /= l;
        }
    }

    float skyR = (MeshLibrary::FAR_DRAW + 100.0f) * 0.8f;   // inside the far plane
    add(MESH_SKY, PASS_SKY, Mat4::translation(eye) * Mat4::scale(Vec3(skyR, skyR, skyR)));
    DrawItem* out = add(MeshLibrary::MESH_OUTSKIRTS, PASS_OPAQUE, Mat4());
    if (out) out->flash[2] = light.night;

    // Rain falls in two stacked boxes that scroll down around the camera
    if (light.rain > 0.02f && g.world.interiorAt(g.playerPos()) < 0 && !g.peds[g.playerPed].underground) {
        float fall = fmodf(g.clock * 9.0f, 12.0f);
        Vec3 base(floorf(eye.x), eye.y - 6.0f - fall, floorf(eye.z));
        for (int k = 0; k < 2; ++k) {
            DrawItem* it = add(MESH_RAIN, PASS_BLEND, Mat4::translation(base + Vec3(0, k * 12.0f, 0)));
            if (it) it->tint[3] = 0.32f * light.rain;
        }
    }
    culledChunks = drawnChunks = 0;
    Vec2 eye2(eye.x, eye.z);
    const float fadeStep = instantFade ? 1.0f : 1.0f / 30.0f;   // half a second at 60 fps
    for (int c = 0; c < MeshLibrary::CHUNK_COUNT; ++c) {
        // Detail close by (once it has streamed in), the far version everywhere else, and a
        // short dithered cross-fade when a block switches between them.
        float& fade = chunkFade[c];
        if (!lib.detailDrawable(c)) fade = 0.0f;
        else {
            bool want = MeshLibrary::chunkDistance(g.world, c, eye2) < MeshLibrary::DETAIL_DRAW;
            fade = want ? minf(1.0f, fade + fadeStep) : maxf(0.0f, fade - fadeStep);
        }
        for (int k = 0; k < 2; ++k) {
            bool detail = k == 0;
            if (detail ? fade <= 0.0f : fade >= 1.0f) continue;
            int id = detail ? MeshLibrary::MESH_CHUNK0 + c : MeshLibrary::MESH_LOD0 + c;
            const MeshData& m = lib.get(id);
            if (m.indexCount == 0) continue;
            float dist = (m.center - eye).len() - m.radius;
            if (dist > MeshLibrary::FAR_DRAW || !visible(m.center, m.radius)) { culledChunks++; continue; }
            DrawItem* it = add(id, PASS_OPAQUE, Mat4());
            if (it) {
                it->flash[0] = (float)g.signals.avenue;   // traffic lights show the live phase
                it->flash[1] = (float)g.signals.street;
                it->flash[2] = light.night;              // street lamps glow at night
                if (fade > 0.0f && fade < 1.0f) it->flash[3] = detail ? -(1.0f + fade) : -(3.0f + fade);
            }
            if (detail) drawnChunks++;
        }
    }
    // Rooms behind the open shop doors, and the doors themselves (they swing in as people walk up)
    for (int i = 0; i < g.world.interiorCount; ++i) {
        const Interior& r = g.world.interiors[i];
        const MeshData& m = lib.get(MeshLibrary::MESH_ROOM0 + i);
        if (m.indexCount == 0) continue;
        float dist = (m.center - eye).len() - m.radius;
        if (dist > 260.0f || !visible(m.center, m.radius)) continue;
        DrawItem* roomIt = add(MeshLibrary::MESH_ROOM0 + i, PASS_OPAQUE, Mat4());
        if (roomIt && i == g.world.hospitalInterior && g.lateNight()) {
            // The ER after midnight: half the overheads off, a cooler cast
            roomIt->tint[0] = 0.78f; roomIt->tint[1] = 0.8f; roomIt->tint[2] = 0.84f;
        }
        if (roomIt && i == g.world.precinctInterior) {
            // The night shift: the overheads go down to half, a warmer cast
            float dim = precinctDim(g);
            roomIt->tint[0] = dim; roomIt->tint[1] = dim * 0.97f; roomIt->tint[2] = dim * 0.9f;
        }
        if (dist > 120.0f) continue;
        // When the officer walks through, the leaf swings on back toward the wall so it stays out of view
        float near = clampf(1.0f - ((g.playerPos() - r.doorPos()).len() - 1.5f) / 2.5f, 0.0f, 1.0f);
        float ang = g.doorOpen[i] * (1.45f + 0.75f * near);
        bool pair = r.doorHalf > 0.8f;
        for (int leaf = 0; leaf < (pair ? 2 : 1); ++leaf) {
            float width = pair ? r.doorHalf : r.doorHalf * 2.0f;
            float u = leaf == 0 ? r.doorU - r.doorHalf : r.doorU + r.doorHalf;
            Vec2 hinge = r.toWorld(u, -0.15f);
            Vec2 dir = (leaf == 0 ? r.across : r.across * -1.0f) * cosf(ang) + r.inward * sinf(ang);
            Mat4 dm = Mat4::translation(Vec3(hinge.x, 0.16f, hinge.z)) * Mat4::rotationY(atan2f(dir.z, dir.x)) *
                      Mat4::scale(Vec3(width, 1.0f, 1.0f));
            add(MESH_DOOR, PASS_OPAQUE, dm);
            DrawItem* gl = add(MESH_DOOR_GLASS, PASS_BLEND, dm);
            if (gl) { gl->tint[0] = 0.75f; gl->tint[1] = 0.85f; gl->tint[2] = 0.9f; gl->tint[3] = 0.22f; }
        }
        if (i == g.world.precinctInterior) {
            // Holding cell doors swing out into the corridor; a star marks the officer's rank on the board
            for (int c = 0; c < World::CELLS; ++c) {
                const HoldingCell& h = g.world.cells[c];
                float a = g.cellDoor[c] * 1.35f;
                Vec2 hinge = r.toWorld(h.barsU, h.d0);
                Vec2 dir = r.inward * cosf(a) - r.across * sinf(a);
                add(MESH_CELL_DOOR, PASS_OPAQUE, Mat4::translation(Vec3(hinge.x, 0.16f, hinge.z)) * Mat4::rotationY(atan2f(dir.z, dir.x)));
            }
            // At night the desk lamp is on: a warm pool on the blotter
            if (light.night > 0.3f) {
                Vec2 lamp = r.toWorld(g.world.deskU + 0.8f, 6.83f);   // the banker's lamp on the raised desk (Rooms.cpp)
                float k = clampf((light.night - 0.3f) / 0.4f, 0.0f, 1.0f);
                DrawItem* pool = add(MESH_GLOW_BALL, PASS_BLEND, Mat4::translation(Vec3(lamp.x, 0.16f + 1.45f, lamp.z)) * Mat4::scale(Vec3(0.55f, 0.22f, 0.55f)));
                if (pool) { pool->tint[0] = 1.0f; pool->tint[1] = 0.78f; pool->tint[2] = 0.45f; pool->tint[3] = 0.2f * k; }
            }
            // The star goes at the far end of the officer's row (the board reads toward +along)
            float y = 2.3f - 0.45f - g.rank * 0.24f;
            Vec3 along = Vec3(0, 1, 0).cross(Vec3(r.across.x, 0, r.across.z));
            bool up = along.x * r.inward.x + along.z * r.inward.z > 0;
            Vec2 sp = r.toWorld(0.09f, up ? 8.6f - 0.35f : 5.0f + 0.35f);
            Vec2 nx = r.across;
            add(MESH_RANK_MARK, PASS_OPAQUE, Mat4::translation(Vec3(sp.x, 0.16f + y, sp.z)) * Mat4::rotationY(atan2f(nx.z, nx.x)));
        }
    }
    // Floodlights at night: a beam from each pole head down to a warm pool on the yard and the precinct lot
    if (light.night > 0.3f) {
        float k = clampf((light.night - 0.3f) / 0.4f, 0.0f, 1.0f);
        Vec3 heads[4], aims[4];
        float room[4];   // how far the pool can spread before it reaches the fence
        int np = 0;
        if (g.world.yard.valid) {
            const World::Yard& Y = g.world.yard;
            float zm = (Y.z0 + Y.z1) * 0.5f;
            float zr = (Y.z1 - Y.z0) * 0.5f - 0.6f;
            heads[np] = Vec3(Y.x0 + 0.5f, 7.25f, zm); room[np] = minf(8.0f, zr); aims[np++] = Vec3(Y.x0 + 8.6f, 0.2f, zm);
            heads[np] = Vec3(Y.x1 - 0.5f, 7.25f, zm); room[np] = minf(8.0f, zr); aims[np++] = Vec3(Y.x1 - 8.6f, 0.2f, zm);
        }
        if (g.world.lot.valid) {
            const World::Lot& L = g.world.lot;
            // Pools inside the fence: centered 7.6 m in from the side and back fences, 7 m across at most
            heads[np] = Vec3(L.x0 + 0.5f, 6.25f, L.z1 - 0.85f); room[np] = 7.0f; aims[np++] = Vec3(L.x0 + 7.6f, 0.18f, L.z1 - 7.6f);
            heads[np] = Vec3(L.x1 - 0.5f, 6.25f, L.z1 - 0.85f); room[np] = 7.0f; aims[np++] = Vec3(L.x1 - 7.6f, 0.18f, L.z1 - 7.6f);
        }
        for (int i = 0; i < np; ++i) {
            if ((aims[i] - eye).len() > 220.0f) continue;
            Vec3 dir = aims[i] - heads[i];
            float Ln = dir.len();
            Vec3 yAxis = dir * (-1.0f / Ln);
            Vec3 xAxis = yAxis.cross(Vec3(0, 1, 0)).normalized();
            Vec3 zAxis = xAxis.cross(yAxis).normalized();
            float r = room[i] * 0.8f;   // the beam's footprint stays inside the pool
            Mat4 cone;
            float X[3] = {xAxis.x, xAxis.y, xAxis.z}, Yv[3] = {yAxis.x, yAxis.y, yAxis.z}, Z[3] = {zAxis.x, zAxis.y, zAxis.z}, T[3] = {heads[i].x, heads[i].y, heads[i].z};
            for (int j = 0; j < 3; ++j) { cone.at(j, 0) = X[j] * r; cone.at(j, 1) = Yv[j] * Ln; cone.at(j, 2) = Z[j] * r; cone.at(j, 3) = T[j]; }
            DrawItem* c = add(MESH_SPOT_CONE, PASS_BLEND, cone);
            if (c) { c->tint[0] = 1.0f; c->tint[1] = 0.86f; c->tint[2] = 0.62f; c->tint[3] = 0.11f * k; }
            DrawItem* pl = add(MESH_GLOW_BALL, PASS_BLEND, Mat4::translation(aims[i]) * Mat4::scale(Vec3(room[i], 0.05f, room[i])));
            if (pl) { pl->tint[0] = 1.0f; pl->tint[1] = 0.82f; pl->tint[2] = 0.55f; pl->tint[3] = 0.2f * k; }
            DrawItem* hot = add(MESH_GLOW_BALL, PASS_BLEND, Mat4::translation(aims[i] + Vec3(0, 0.01f, 0)) * Mat4::scale(Vec3(room[i] * 0.48f, 0.05f, room[i] * 0.48f)));
            if (hot) { hot->tint[0] = 1.0f; hot->tint[1] = 0.88f; hot->tint[2] = 0.66f; hot->tint[3] = 0.14f * k; }
        }
    }
    addVehicles(g);
    addPeds(g);
    addSupportUnits(g);
    addSuspectMarkers(g);
    // Steam rising from the street stacks
    for (int i = 0; i < g.world.ventCount; ++i) {
        Vec3 base(g.world.steamVents[i], 2.4f);
        if ((base - eye).len() > 160.0f || !visible(base + Vec3(0, 3, 0), 5.0f)) continue;
        for (int k = 0; k < 5; ++k) {
            float ph = fmodf(g.clock * 0.35f + k / 5.0f + i * 0.13f, 1.0f);
            float sz = 0.45f + ph * 1.8f;
            Vec3 p = base + Vec3(sinf(g.clock * 0.7f + k) * ph * 0.6f, ph * 6.0f, ph * 1.2f);
            DrawItem* st = add(MESH_SMOKE, PASS_BLEND, Mat4::translation(p) * Mat4::scale(Vec3(sz, sz * 0.8f, sz)));
            if (st) { st->tint[0] = st->tint[1] = 0.92f; st->tint[2] = 0.95f; st->tint[3] = 0.32f * (1.0f - ph) * minf(1.0f, ph * 6.0f); }
        }
    }
    // On foot with the sidearm drawn: hands and pistol in front of the camera
    if (!inCar && g.pistolDraw > 0.02f) {
        Vec3 fwd = (g.camTarget - g.camPos).normalized();
        Vec3 right = fwd.cross(Vec3(0, 1, 0)).normalized();
        Vec3 up = right.cross(fwd);
        float k = g.pistolDraw * g.pistolDraw * (3.0f - 2.0f * g.pistolDraw);
        // Walking: a figure-eight sway with the steps; standing: a slow breath
        float walk = clampf(g.peds[g.playerPed].vel.len() / 2.0f, 0.0f, 1.0f);
        float bob = sinf(g.headBob) * 0.007f * walk + sinf(g.clock * 1.7f) * 0.0025f;
        float sway = sinf(g.headBob * 0.5f) * 0.009f * walk + sinf(g.clock * 0.9f) * 0.0015f;
        Vec3 off = right * (lerpf(0.18f, 0.075f, k) + sway) + up * (lerpf(-0.55f, -0.16f, k) + bob) + fwd * lerpf(0.3f, 0.46f, k);
        Vec3 o = g.camPos + off;
        Vec3 zAxis = fwd * -1.0f;
        // Tilt the muzzle up a little while it comes up
        float tilt = (1.0f - k) * 0.6f;
        Vec3 Z = (zAxis * cosf(tilt) + up * sinf(tilt)).normalized();   // muzzle dips while it comes up
        Vec3 Y = Z.cross(right).normalized();
        Mat4 M;
        M.at(0, 0) = right.x; M.at(0, 1) = Y.x; M.at(0, 2) = Z.x; M.at(0, 3) = o.x;
        M.at(1, 0) = right.y; M.at(1, 1) = Y.y; M.at(1, 2) = Z.y; M.at(1, 3) = o.y;
        M.at(2, 0) = right.z; M.at(2, 1) = Y.z; M.at(2, 2) = Z.z; M.at(2, 3) = o.z;
        DrawItem* gun = add(g.weapon == 1 ? MESH_TASER : MESH_SIDEARM, PASS_OPAQUE, M);
        // Taser probes: two wires from the muzzle to where they landed
        if (g.weapon == 1 && g.taserWire > 0.0f) {
            Vec3 muzzle = M.transformPoint(Vec3(0.0f, 0.015f, -0.2f));
            for (int k = 0; k < 2; ++k) {
                Vec3 hit(g.taserAt.x + (k ? 0.08f : -0.06f), k ? 1.05f : 1.3f, g.taserAt.z);
                Vec3 d = hit - muzzle;
                float len = d.len();
                if (len < 0.1f) continue;
                Vec3 Zw = d * (-1.0f / len), Xw = Zw.cross(Vec3(0, 1, 0)).normalized(), Yw = Zw.cross(Xw);
                Mat4 W;
                W.at(0, 0) = Xw.x * 0.004f; W.at(0, 1) = Yw.x * 0.004f; W.at(0, 2) = Zw.x * len; W.at(0, 3) = muzzle.x;
                W.at(1, 0) = Xw.y * 0.004f; W.at(1, 1) = Yw.y * 0.004f; W.at(1, 2) = Zw.y * len; W.at(1, 3) = muzzle.y;
                W.at(2, 0) = Xw.z * 0.004f; W.at(2, 1) = Yw.z * 0.004f; W.at(2, 2) = Zw.z * len; W.at(2, 3) = muzzle.z;
                DrawItem* wi = add(MESH_WIRE, PASS_BLEND, W);
                if (wi) { wi->tint[0] = wi->tint[1] = wi->tint[2] = 0.9f; wi->tint[3] = minf(1.0f, g.taserWire * 2.0f) * 0.8f; }
            }
        }
        if (gun) {
            const Ped& me = g.peds[g.playerPed];
            gun->flash[0] = me.skin[0] / 255.0f; gun->flash[1] = me.skin[1] / 255.0f; gun->flash[2] = me.skin[2] / 255.0f;
            gun->flash[3] = 1.0f;
        }
    }
    interiorVisible = inCar;
    if (inCar) addInterior(g);
    drawOverlay(g);
}

// ------------------------------------------------------------------ vehicles
static Mat4 vehicleBody(const Vehicle& car) {
    return Mat4::trs(Vec3(car.pos, car.groundY + 0.05f + car.bounce), car.heading, car.slopePitch) * Mat4::rotationX(car.bodyPitch) *
           Mat4::rotationZ(car.bodyRoll);
}

void Scene::addVehicles(const Game& g) {
    for (int v = 0; v < Game::MAX_VEHICLES; ++v) {
        const Vehicle& car = g.vehicles[v];
        if (!car.active) continue;
        Vec3 c(car.pos, 1.0f);
        if ((c - eye).len() > 420.0f || !visible(c, car.spec().length)) continue;
        Mat4 base = Mat4::trs(Vec3(car.pos, car.groundY), car.heading, car.slopePitch);
        Mat4 body = vehicleBody(car);
        DrawItem* it = add(MESH_CAR_POLICE + car.model, PASS_OPAQUE, body);
        if (!it) return;
        setColor(it->tint, car.color);
        float dmg = 1.0f - (100.0f - car.health) * 0.0025f;
        if (car.fireTimer > 0.0f || (car.health <= 0.0f && car.dent[0] > 0.9f)) dmg = 0.25f;   // burnt
        for (int k = 0; k < 3; ++k) it->tint[k] *= dmg;
        // Crash damage: the vertex shader pushes the panels in where the car was hit
        for (int k = 0; k < 4; ++k) it->dent[k] = car.dent[k];
        it->dentBox[0] = car.spec().length * 0.5f;
        it->dentBox[1] = car.spec().width * 0.5f;
        it->dentBox[2] = car.roofCrush;         // roof pushed down (a rolled car)
        it->dentBox[3] = car.spec().height;
        bool occupied = car.driver >= 0;
        float night = light.night;
        if (car.lightsOn) {
            float t = fmodf(g.clock * 1.6f, 1.0f);
            float strobe = fmodf(g.clock * 14.0f, 1.0f) < 0.6f ? 1.0f : 0.35f;
            it->flash[0] = t < 0.5f ? 3.0f * strobe : 0.15f;
            it->flash[1] = t >= 0.5f ? 3.0f * strobe : 0.15f;
            it->flash[2] = (fmodf(g.clock * 3.2f, 1.0f) < 0.5f) ? 1.6f : 0.3f;   // wig-wag headlights
        } else {
            it->flash[0] = it->flash[1] = 0.1f;
            it->flash[2] = occupied ? 0.25f + night * 1.2f : 0.05f;
        }
        bool braking = car.controls.brake > 0.1f || car.controls.handbrake;
        it->flash[3] = (braking && occupied) ? 1.6f : (occupied ? 0.3f + night * 0.5f : 0.1f);
        // Smashed lights: one gone halves the glow, both gone kills it (the lenses are one material per car)
        int heads = ((car.brokenLights & 1) ? 1 : 0) + ((car.brokenLights & 2) ? 1 : 0);
        int tails = ((car.brokenLights & 4) ? 1 : 0) + ((car.brokenLights & 8) ? 1 : 0);
        if (heads) it->flash[2] = heads == 2 ? 0.0f : it->flash[2] * 0.5f;
        if (tails) it->flash[3] = tails == 2 ? 0.02f : it->flash[3] * 0.5f;
        if (car.health <= 0.0f) { it->flash[2] = 0.0f; it->flash[3] = 0.02f; }
        if (car.model == MODEL_TOW) {
            // The flatbed: slides back and tips into a ramp (hinged at its back edge) while it loads
            float tilt = (v == g.towTruck) ? g.towTilt : 0.0f;
            float e = tilt * tilt * (3.0f - 2.0f * tilt);
            Vec3 hinge(0.0f, 0.95f, 3.7f);
            Mat4 bm = body * Mat4::translation(Vec3(0.0f, -0.55f * e, 1.4f * e)) * Mat4::translation(hinge) * Mat4::rotationX(0.17f * e) * Mat4::translation(hinge * -1.0f);
            DrawItem* bed = add(MESH_TOW_BED, PASS_OPAQUE, bm);
            if (bed) { memcpy(bed->tint, it->tint, sizeof(float) * 4); memcpy(bed->flash, it->flash, sizeof(float) * 4); }
        }

        const CarShape& cs = carShape(car.model);
        for (int w = 0; w < 4; ++w) {
            bool front = w < 2;
            float side = (w % 2 == 0) ? 1.0f : -1.0f;
            // Wheels stay on the road while the body rolls above them.
            Mat4 wm = base * Mat4::translation(Vec3(side * cs.wheelX, cs.wheelRadius, front ? cs.wheelFrontZ : cs.wheelRearZ));
            if (front) wm = wm * Mat4::rotationY(car.steerAngle);
            if (side < 0) wm = wm * Mat4::rotationY(PI);
            wm = wm * Mat4::rotationX(side < 0 ? car.wheelSpin : -car.wheelSpin);
            // A flat tire sits on its rim: lower and squashed at the bottom
            int bit = (front ? 1 : 4) << (side > 0 ? 1 : 0);
            bool flat = (car.flatTires & bit) != 0;
            if (flat) wm = Mat4::translation(Vec3(0, -cs.wheelRadius * 0.18f, 0)) * wm;
            wm = wm * Mat4::scale(Vec3(cs.wheelWidth, cs.wheelRadius * (flat ? 0.86f : 1.0f), cs.wheelRadius));
            bool steel = isPoliceModel(car.model) || car.model == MODEL_TAXI || isHeavyModel(car.model);
            add(steel ? MESH_WHEEL_STEEL : MESH_WHEEL, PASS_OPAQUE, wm);
        }
        DrawItem* sh = add(MESH_SHADOW_BLOB, PASS_BLEND,
                           base * Mat4::translation(Vec3(0, 0.03f, 0)) * Mat4::scale(Vec3(car.spec().width * 0.75f, 1, car.spec().length * 0.62f)));
        if (sh) sh->tint[3] = 0.6f;
        if (car.fireTimer > 0.0f) {
            // Burning: flames licking out of the engine bay and the cabin, a warm glow, thick black smoke
            float L = car.spec().length, Wd = car.spec().width;
            for (int p = 0; p < 9; ++p) {
                float ph = fmodf(g.clock * (2.0f + (p % 3) * 0.35f) + p * 0.37f, 1.0f);
                float x = ((p % 3) - 1.0f) * Wd * 0.26f + sinf(g.clock * 3.0f + p) * 0.05f;
                float z = -L * (0.36f - (p / 3) * 0.14f);              // three rows: hood, windshield, roof
                float y = (p < 3 ? 0.85f : 1.05f + (p / 3) * 0.15f) + ph * 0.7f;
                Vec3 fp = base.transformPoint(Vec3(x, y, z));
                float sz = (0.45f + 0.3f * sinf(g.clock * 11.0f + p * 1.7f)) * (1.0f - ph * 0.55f) * (p < 3 ? 1.15f : 0.85f);
                DrawItem* f = add(MESH_FLAME, PASS_BLEND, Mat4::translation(fp) * Mat4::rotationY(p * 1.3f + g.clock) * Mat4::scale(Vec3(sz, sz * 1.8f, sz)));
                if (f) { f->tint[0] = 1.0f; f->tint[1] = 0.38f + 0.35f * (1.0f - ph); f->tint[2] = 0.06f + 0.1f * (1.0f - ph); f->tint[3] = 0.85f * (1.0f - ph); }
            }
            float flick = 0.8f + 0.2f * sinf(g.clock * 17.0f) * sinf(g.clock * 5.3f);
            DrawItem* gl = add(MESH_GLOW_BALL, PASS_BLEND, base * Mat4::translation(Vec3(0, 1.0f, -L * 0.2f)) * Mat4::scale(Vec3(Wd * 1.1f, 1.2f, L * 0.55f)));
            if (gl) { gl->tint[0] = 1.0f; gl->tint[1] = 0.5f; gl->tint[2] = 0.15f; gl->tint[3] = 0.1f * flick; }
            for (int p = 0; p < 5; ++p) {   // the column of black smoke
                float ph = fmodf(g.clock * 0.45f + p / 5.0f, 1.0f);
                Vec3 sp = base.transformPoint(Vec3(sinf(p * 2.1f) * 0.3f, 1.6f + ph * 6.0f, -L * 0.2f + ph * 1.5f));
                float sz = 0.7f + ph * 2.2f;
                DrawItem* sm = add(MESH_SMOKE, PASS_BLEND, Mat4::translation(sp) * Mat4::scale(Vec3(sz, sz * 0.8f, sz)));
                if (sm) { sm->tint[0] = sm->tint[1] = sm->tint[2] = 0.08f; sm->tint[3] = 0.55f * (1.0f - ph) * minf(1.0f, ph * 5.0f); }
            }
        }
        if (car.health < 25.0f) {
            for (int p = 0; p < 3; ++p) {
                float ph = fmodf(g.clock * 0.7f + p / 3.0f, 1.0f);
                Vec3 sp = base.transformPoint(Vec3(0, 1.0f + ph * 3.0f, -car.spec().length * 0.38f - ph * 0.8f));
                DrawItem* s = add(MESH_SMOKE, PASS_BLEND, Mat4::translation(sp) * Mat4::scale(Vec3(0.4f + ph, 0.4f + ph, 0.4f + ph)));
                if (s) { s->tint[0] = s->tint[1] = s->tint[2] = car.health <= 0 ? 0.15f : 0.5f; s->tint[3] = 0.45f * (1.0f - ph); }
            }
        }
    }
}

// ------------------------------------------------------------------ the police dog
// Trots with diagonal leg pairs (gallops when fast), wags when standing, sits for an alert.
void Scene::addDog(const Ped& p, float ground, float t) {
    float spd = p.vel.len();
    float walk = clampf(spd / 1.5f, 0.0f, 1.0f), run = clampf((spd - 4.0f) / 4.0f, 0.0f, 1.0f);
    float ph = p.animPhase * 1.4f;
    float bob = sinf(ph * 2.0f) * 0.02f * walk * (1.0f + run);
    Mat4 base = Mat4::trs(Vec3(p.pos, ground), p.heading);
    bool sit = p.pose == 1;
    const float LEG = 0.42f, lx = 0.09f;
    Mat4 body = base * Mat4::translation(Vec3(0, bob, 0));
    // Sitting: the body pivots up around the haunches, which drop to the ground
    if (sit) body = base * Mat4::translation(Vec3(0, -0.20f, 0.08f)) * Mat4::translation(Vec3(0, 0.46f, 0.30f)) *
                    Mat4::rotationX(0.62f) * Mat4::translation(Vec3(0, -0.46f, -0.30f));
    else if (run > 0.0f) body = body * Mat4::rotationX(sinf(ph * 2.0f) * 0.06f * run);
    add(MESH_DOG_BODY, PASS_OPAQUE, body);
    Mat4 yaw = Mat4::rotationY(p.heading);
    for (int k = 0; k < 4; ++k) {
        bool front = k < 2;
        float side = (k % 2 == 0) ? 1.0f : -1.0f;
        Vec3 hipLocal(side * lx, LEG, front ? -0.27f : 0.27f);
        Vec3 hip = body.transformPoint(hipLocal);
        Mat4 leg;
        if (!sit) {
            float phase = ph + ((k == 0 || k == 3) ? 0.0f : PI);     // trot: diagonal pairs together
            if (run > 0.0f && !front) phase = ph + PI * 0.6f + (side > 0 ? 0.0f : 0.3f);   // gallop
            float swing = sinf(phase) * (0.5f + 0.4f * run) * walk;
            leg = body * Mat4::translation(hipLocal) * Mat4::rotationX(swing);
        } else if (front) {
            // straight front legs from the raised shoulders down to the ground
            float h = maxf(0.1f, hip.y - ground);
            leg = Mat4::translation(hip) * yaw * Mat4::rotationX(-0.12f) * Mat4::scale(Vec3(1.0f, h / LEG, 1.0f));
        } else {
            // hind legs folded flat along the ground beside the haunches
            leg = Mat4::translation(Vec3(hip.x, ground + 0.12f, hip.z)) * yaw * Mat4::rotationX(1.35f) * Mat4::scale(Vec3(1.15f, 0.75f, 1.15f));
        }
        add(MESH_DOG_LEG, PASS_OPAQUE, leg);
    }
    // Head: up and alert, a little nod with the trot (level when sitting)
    Mat4 head = body * Mat4::translation(Vec3(0, 0.66f, -0.46f)) * Mat4::rotationX(sinf(ph * 2.0f) * 0.05f * walk - (sit ? 0.55f : 0.0f));
    add(MESH_DOG_HEAD, PASS_OPAQUE, head);
    float wag = walk < 0.3f ? sinf(t * 9.0f) * 0.45f : sinf(ph) * 0.15f;
    add(MESH_DOG_TAIL, PASS_OPAQUE, body * Mat4::translation(Vec3(0, 0.50f, 0.38f)) * Mat4::rotationY(wag) * Mat4::rotationX(-0.25f * run));
}

// ------------------------------------------------------------------ Air 3
// A small amber arrow bobbing over the case suspect (and a callout's suspect) once you're close
void Scene::addSuspectMarkers(const Game& g) {
    int who[2] = {g.caseStage == 2 ? g.casePed : -1, g.calloutState == CO_ACTIVE ? g.calloutPed : -1};
    for (int k = 0; k < 2; ++k) {
        int i = who[k];
        if (i < 0 || !g.peds[i].active || g.peds[i].vehicle >= 0) continue;
        const Ped& p = g.peds[i];
        if (p.state == PED_CUFFED || p.state == PED_IN_CUSTODY || p.state == PED_PRISONER || p.underground != g.peds[g.playerPed].underground) continue;
        float d = (p.pos - g.playerPos()).len();
        if (d > 30.0f) continue;
        float y = (p.underground ? World::SUB_FLOOR : 0.0f) + 2.15f + 0.08f * sinf(g.clock * 3.0f);
        DrawItem* it = add(MESH_ARROW, PASS_BLEND, Mat4::translation(Vec3(p.pos.x, y, p.pos.z)) * Mat4::rotationY(g.clock * 1.5f) *
                                                    Mat4::scale(Vec3(0.5f, 0.5f, 0.5f)));
        if (it) { it->tint[0] = 1.0f; it->tint[1] = 0.72f; it->tint[2] = 0.15f; it->tint[3] = clampf((30.0f - d) / 6.0f, 0.0f, 0.9f); }
    }
}

void Scene::addSupportUnits(const Game& g) {
    // Subway trains: only worth drawing from down in (or on the stairs of) a station
    float h;
    int nearSt = -1;
    const Ped& me = g.peds[g.playerPed];
    if (me.underground) nearSt = g.world.stationAt(me.pos, 3.0f);
    else if (g.world.inStair(me.pos, &h, &nearSt)) {}
    if (nearSt >= 0) {
        // One tired fluorescent tube in every station
        const SubwayStation& s = g.world.stations[nearSt];
        float ph = fmodf(g.clock + nearSt * 2.3f, 7.3f);
        float fl = ph < 0.9f ? (fmodf(g.clock * 19.0f, 1.0f) < 0.45f ? 0.15f : 1.0f) : 1.0f;
        DrawItem* tube = add(MESH_TUBE_LIGHT, PASS_OPAQUE, Mat4::translation(Vec3(s.x - 7.3f, World::SUB_CEIL - 0.02f, s.z0 + 21.0f)));
        if (tube) tube->tint[0] = tube->tint[1] = tube->tint[2] = fl;
    }
    if (nearSt >= 0 && g.trains[nearSt].phase != 0) {
        const SubwayStation& s = g.world.stations[nearSt];
        const Game::Train& t = g.trains[nearSt];
        float dz = t.track == 0 ? 1.0f : -1.0f;
        float tx = s.x + (t.track == 0 ? -2.2f : 2.2f);
        float mid = (s.z0 + s.z1) * 0.5f;
        float heading = dz > 0 ? PI : 0.0f;
        float open = t.doorsOpen ? clampf((t.timer - 1.2f) / 0.8f, 0.0f, 1.0f) * clampf((11.0f - t.timer) / 0.8f, 0.0f, 1.0f) : 0.0f;
        float platformSide = t.track == 0 ? -1.0f : 1.0f;   // the doors on the platform side open
        for (int car = -1; car <= 1; ++car) {
            float along = t.pos + car * 15.5f;
            Vec3 c(tx, World::SUB_TRACK, mid + dz * along);
            Mat4 m = Mat4::trs(c, heading);
            DrawItem* it = add(MESH_SUBWAY_CAR, PASS_OPAQUE, m);
            if (it) {
                it->flash[2] = 1.0f;
                // Old cars: the interior lights stutter now and then
                float ph = fmodf(g.clock * 0.37f + car * 0.29f + nearSt * 0.17f, 1.0f);
                float fl = (ph < 0.05f && fmodf(g.clock * 17.0f + car, 1.0f) < 0.5f) ? 0.35f : 1.0f;
                it->tint[0] = it->tint[1] = it->tint[2] = fl;
            }
            for (int d = 0; d < 2; ++d) {
                float doorZ = d == 0 ? -3.8f : 3.8f;
                for (int leaf = -1; leaf <= 1; leaf += 2) {
                    // local x of the platform side: the car faces along dz, so its right is -dz in world x
                    float localSide = platformSide * (dz > 0 ? -1.0f : 1.0f);
                    Vec3 lp(localSide * 1.49f, 1.1f, doorZ + leaf * (0.35f + open * 0.62f));
                    add(MESH_SUBWAY_DOOR, PASS_OPAQUE, m * Mat4::translation(lp));
                    Vec3 lq(-localSide * 1.49f, 1.1f, doorZ + leaf * 0.35f);   // far side stays shut
                    add(MESH_SUBWAY_DOOR, PASS_OPAQUE, m * Mat4::translation(lq));
                }
            }
        }
    }
    if (g.airState == AIR_NONE) return;
    Vec3 hp = g.airPos;
    float speed = g.airVel.len();
    float pitch = -clampf(speed / 45.0f, 0.0f, 1.0f) * 0.16f;   // nose down when flying fast
    Mat4 body = Mat4::trs(hp, g.airHeading, pitch, sinf(g.clock * 0.7f) * 0.03f);
    float hd = (hp - eye).len();
    if (hd < MeshLibrary::FAR_DRAW + 600.0f && visible(hp, 9.0f)) {
        bool far = hd > 150.0f;
        DrawItem* it = add(far ? MESH_HELI_FAR : MESH_HELI, PASS_OPAQUE, body);
        if (it) {
            it->flash[2] = 0.35f + light.night * 1.4f;                                     // red / green nav lights
            float strobe = fmodf(g.clock, 1.1f);
            it->flash[3] = (strobe < 0.07f || (strobe > 0.18f && strobe < 0.24f)) ? 3.5f : 0.0f;   // double flash
        }
        if (!far) {
            add(MESH_HELI_ROTOR, PASS_OPAQUE, body * Mat4::rotationY(g.clock * 27.0f));
            add(MESH_HELI_TAIL_ROTOR, PASS_OPAQUE, body * Mat4::translation(Vec3(0.2f, -0.8f, 6.95f)) * Mat4::rotationX(g.clock * 55.0f));
        }
        DrawItem* d = add(MESH_HELI_DISC, PASS_BLEND, body * Mat4::scale(Vec3(5.3f, 1.0f, 5.3f)));
        if (d) { d->tint[0] = d->tint[1] = 0.12f; d->tint[2] = 0.14f; d->tint[3] = far ? 0.3f : 0.22f; }
    }
    if (!g.airSpotlight) return;
    // The searchlight: a faint beam down to a bright pool on the ground
    Vec3 src = body.transformPoint(Vec3(0.35f, -2.35f, -1.6f));
    Vec3 aim(g.airAim, g.world.groundHeight(g.airAim) + (g.world.onRoad(g.airAim) ? 0.06f : 0.21f));   // above the curb
    Vec3 dir = aim - src;
    float L = dir.len();
    if (L < 1.0f) return;
    Vec3 yAxis = dir * (-1.0f / L);                       // local +Y points back up the beam
    Vec3 xAxis = absf(yAxis.y) < 0.95f ? yAxis.cross(Vec3(0, 1, 0)).normalized() : Vec3(1, 0, 0);
    Vec3 zAxis = xAxis.cross(yAxis).normalized();
    float r = L * 0.055f;
    Mat4 cone;
    for (int i = 0; i < 3; ++i) {
        float X[3] = {xAxis.x, xAxis.y, xAxis.z}, Y[3] = {yAxis.x, yAxis.y, yAxis.z}, Z[3] = {zAxis.x, zAxis.y, zAxis.z}, T[3] = {src.x, src.y, src.z};
        cone.at(i, 0) = X[i] * r; cone.at(i, 1) = Y[i] * L; cone.at(i, 2) = Z[i] * r; cone.at(i, 3) = T[i];
    }
    float night = light.night;
    DrawItem* c = add(MESH_SPOT_CONE, PASS_BLEND, cone);
    if (c) { c->tint[0] = 1.0f; c->tint[1] = 0.97f; c->tint[2] = 0.88f; c->tint[3] = 0.07f * night; }
    const float radii[3] = {r * 1.25f, r * 0.85f, r * 0.45f};
    for (int k = 0; k < 3; ++k) {
        DrawItem* pool = add(MESH_SPOT_POOL, PASS_BLEND, Mat4::translation(aim + Vec3(0, k * 0.01f, 0)) * Mat4::scale(Vec3(radii[k], 1.0f, radii[k])));
        if (pool) { pool->tint[0] = 1.0f; pool->tint[1] = 0.96f; pool->tint[2] = 0.86f; pool->tint[3] = 0.20f * night; }
    }
}

// ------------------------------------------------------------------ people (procedural animation)
void Scene::addPeds(const Game& g) {
    const Vec2 playerPos = g.peds[g.playerPed].pos;
    for (int i = 0; i < Game::MAX_PEDS; ++i) {
        const Ped& p = g.peds[i];
        // The partner riding in the player's car sits in the passenger seat, drawn with the cabin
        bool rider = i == g.partnerPed && p.vehicle >= 0 && p.vehicle == g.playerCar && g.playerInCar();
        if (!p.active || (p.vehicle >= 0 && !rider) || p.isPlayer) continue;   // first person: never draw yourself
        Vec3 c(p.pos, 1.0f);
        if (!rider && ((c - eye).len() > 160.0f || !visible(c, 1.2f))) continue;
        int pass = rider ? PASS_INTERIOR : PASS_OPAQUE;
        float ground = g.pedGround(p);
        if (p.isDog) { addDog(p, ground, g.clock + i * 0.7f); continue; }
        float spd = p.vel.len();
        float walk = clampf(spd / 1.4f, 0.0f, 1.0f);             // 0 standing .. 1 walking
        float run = clampf((spd - 2.2f) / 3.2f, 0.0f, 1.0f);     // 0 walking .. 1 sprinting
        float ph = p.animPhase;
        float tPerson = g.clock + i * 1.37f;

        // ---- body tilt (falls, tackles) and its pivot
        float tilt = 0.0f;       // + = falling backwards, - = face down
        float heading = p.heading;
        float flail = 0.0f, crouch = 0.0f;
        if (p.state == PED_KNOCKED) {
            float t = p.stateTimer;
            heading = dirHeading(p.fallDir * -1.0f);   // facing the car that hit them
            if (t < 0.45f) { tilt = (t / 0.45f) * (t / 0.45f) * PI * 0.5f; flail = 1.0f; }
            else if (t < 1.6f) { tilt = PI * 0.5f; flail = clampf(1.0f - (t - 0.45f) * 2.0f, 0.0f, 1.0f) * 0.5f; }
            else { float u = clampf((t - 1.6f) / 1.1f, 0.0f, 1.0f); tilt = (1.0f - u) * PI * 0.5f; crouch = sinf(u * PI); }
            walk = run = 0.0f;
        } else if (p.state == PED_TACKLED) {
            tilt = -PI * 0.5f;
            walk = run = 0.0f;
            flail = 0.25f;
        }
        crouch = maxf(crouch, p.crouch);   // behind cover
        float lying = absf(tilt) / (PI * 0.5f);

        // ---- pelvis: bob down at mid-stance, sway side to side when walking
        float bob = (cosf(ph * 2.0f) * 0.022f - 0.01f) * walk * (1.0f + run);
        float sway = sinf(ph) * 0.028f * walk * (1.0f - run);
        float hipY = lerpf(0.93f + bob - crouch * 0.35f, 0.16f, lying);
        if ((p.state == PED_STAFF && p.pose == 1) || (p.state == PED_COMMUTER && p.pose == 1) || rider) hipY = 0.52f;
        Mat4 base = Mat4::trs(Vec3(p.pos, ground), heading) * Mat4::scale(Vec3(p.height, p.height, p.height));
        if (rider) {
            // Toward the door side of the seat, so nothing reaches the laptop on its console mount
            base = vehicleBody(g.vehicles[p.vehicle]) * Mat4::translation(Vec3(0.50f, 0.08f, 0.10f)) *
                   Mat4::scale(Vec3(p.height, p.height, p.height));
            walk = run = 0.0f;
        }
        if (rider) add(MESH_SEATBELT, PASS_INTERIOR, vehicleBody(g.vehicles[p.vehicle]));   // buckled in
        // Lean into turns, like a person carrying momentum.
        float bank = clampf(-p.turnRate * spd * 0.035f, -0.25f, 0.25f);
        Mat4 hip = base * Mat4::translation(Vec3(sway, hipY, 0)) * Mat4::rotationZ(bank) * Mat4::rotationX(tilt);

        // ---- torso: forward lean with speed, counter-twist to the hips, breathing
        float lean = -(0.04f * walk + 0.20f * run) + crouch * -0.6f;
        float twist = sinf(ph) * 0.13f * walk;
        float breathe = sinf(tPerson * 1.7f) * 0.012f;
        Mat4 torso = hip * Mat4::rotationX(lean + breathe) * Mat4::rotationY(twist);

        float shirt[4], pants[4], skin[4], hair[4];
        setColor(shirt, p.shirt);
        setColor(pants, p.pants);
        setColor(skin, p.skin);
        setColor(hair, p.hair);
        // Close people get the high-detail body; the rest the light one.
        int lod = rider || (c - eye).len() < 18.0f ? 0 : 1;
        bool fem = p.female;
        int outfit = p.outfit;
        bool skirt = outfit == OUTFIT_F_SKIRT;
        bool bareArms = outfit == OUTFIT_TEE || outfit == OUTFIT_F_TOP || skirt;
        bool heavySleeve = outfit == OUTFIT_JACKET || outfit == OUTFIT_HOODIE || outfit == OUTFIT_SUIT || outfit == OUTFIT_F_COAT;
        int torsoPart = PP_TORSO_SHIRT;
        switch (outfit) {
            case OUTFIT_JACKET: torsoPart = PP_TORSO_JACKET; break;
            case OUTFIT_HOODIE: torsoPart = PP_TORSO_HOODIE; break;
            case OUTFIT_TEE: torsoPart = PP_TORSO_TEE; break;
            case OUTFIT_SUIT: torsoPart = PP_TORSO_SUIT; break;
            case OUTFIT_COP: torsoPart = PP_TORSO_COP; break;
            case OUTFIT_F_COAT: torsoPart = PP_TORSO_F_COAT; break;
            case OUTFIT_F_TOP: case OUTFIT_F_SKIRT: torsoPart = PP_TORSO_F_TOP; break;
            default: break;
        }
        float shoulderX = fem ? 0.212f : 0.236f, hipX = fem ? 0.095f : 0.09f;
        Mat4 armScale = fem ? Mat4::scale(Vec3(0.88f, 1.0f, 0.88f)) : Mat4::scale(Vec3(1, 1, 1));
        Mat4 legScale = fem ? Mat4::scale(Vec3(0.95f, 1.0f, 0.95f)) : Mat4::scale(Vec3(1, 1, 1));
        Mat4 torsoScale = (fem && outfit == OUTFIT_COP) ? Mat4::scale(Vec3(0.9f, 1.0f, 0.95f)) : Mat4::scale(Vec3(1, 1, 1));
        // Inside a room, people are lit by its ceiling lights instead of the sun (flash.w = 2 tells the shader)
        {
            int room = g.world.interiorAt(p.pos);
            skin[3] = (room >= 0 || p.underground) ? 2.0f : 1.0f;
            if (room >= 0 && room == g.world.precinctInterior) skin[3] = 2.0f + (1.0f - precinctDim(g));   // dimmed with the room
            if (room >= 0 && room == g.world.hospitalInterior && g.lateNight()) skin[3] = 2.2f;
        }
        DrawItem* it;
#define PART(PP, MAT, COLOR) it = add(MeshLibrary::pedMesh(PP, lod), pass, MAT); if (it) { memcpy(it->tint, COLOR, sizeof(float) * 4); memcpy(it->flash, skin, sizeof(float) * 4); }
        PART(torsoPart, torso * torsoScale, shirt);
        if (outfit != OUTFIT_F_COAT) {
            if (skirt) { PART(PP_SKIRT, hip, pants); }
            else { PART(PP_HIPS, hip, pants); }
        }

        // ---- head: looks at the officer when nearby (or around while idle)
        float lookYaw = 0.0f, lookPitch = 0.0f;
        Vec2 toCop = playerPos - p.pos;
        if (toCop.len() < 14.0f && lying < 0.5f) {
            lookYaw = clampf(wrapAngle(dirHeading(toCop) - heading - twist), -1.1f, 1.1f);
            lookPitch = -0.05f;
        } else if (spd < 0.3f) {
            lookYaw = sinf(tPerson * 0.35f) * 0.5f;
        }
        if (p.state == PED_FLEEING) lookYaw = sinf(tPerson * 0.8f) > 0.6f ? 1.4f : 0.0f;   // glances back
        Mat4 head = torso * Mat4::translation(Vec3(0, 0.58f, 0)) * Mat4::rotationY(-lookYaw) * Mat4::rotationX(lookPitch - lean * 0.5f);
        PART(fem ? PP_HEAD_F : PP_HEAD_M, head, hair);   // tint = hair color (eyebrows)
        if (p.isCop) { PART(PP_COP_CAP, head, shirt); }
        else {
            switch (p.hairStyle) {
                case HAIR_SHORT: PART(PP_HAIR_SHORT, head, hair); break;
                case HAIR_LONG: PART(PP_HAIR_LONG, head, hair); break;
                case HAIR_CAP: PART(PP_HAIR_CAP, head, pants); break;
                case HAIR_BUZZ: PART(PP_HAIR_BUZZ, head, hair); break;
                case HAIR_BUN: PART(PP_HAIR_BUN, head, hair); break;
                case HAIR_CURLY: PART(PP_HAIR_CURLY, head, hair); break;
                default: break;   // bald
            }
        }

        bool seated = (p.state == PED_STAFF && p.pose == 1) || (p.state == PED_COMMUTER && p.pose == 1) || rider;
        bool busker = p.state == PED_COMMUTER && p.pathKind == 3;
        for (int s = -1; s <= 1; s += 2) {
            // ---- legs: thigh swing + knee bend that peaks during the swing phase
            float legPh = ph + (s < 0 ? 0.0f : PI);
            float thighA = sinf(legPh) * (0.42f + 0.38f * run) * walk;
            float kneeA = walk * (0.08f + (0.55f + 0.85f * run) * 0.5f * (1.0f + sinf(legPh - 1.3f)));
            thighA += crouch * 1.3f;
            kneeA += crouch * 2.2f;
            if (flail > 0.0f) { thighA += sinf(tPerson * 13.0f + s) * 0.5f * flail; kneeA += 0.4f * flail; }
            if (p.state == PED_TACKLED) { thighA = 0.0f; kneeA = 0.25f + sinf(tPerson * 6.0f + s) * 0.2f; }
            if (seated) { thighA = PI * 0.5f - 0.05f; kneeA = PI * 0.5f + s * 0.06f; }
            Mat4 thigh = hip * Mat4::translation(Vec3(s * hipX, 0, 0)) * Mat4::rotationX(thighA);
            PART(skirt ? PP_THIGH_BARE : PP_THIGH_PANTS, thigh * legScale, pants);
            Mat4 shin = thigh * Mat4::translation(Vec3(0, -0.46f, 0)) * Mat4::rotationX(-kneeA);
            int shinPart = PP_SHIN_DRESS;
            if (skirt) shinPart = PP_SHIN_BARE_FLAT;
            else if (p.shoes == SHOES_SNEAKER) shinPart = PP_SHIN_SNEAKER;
            else if (p.shoes == SHOES_BOOT) shinPart = PP_SHIN_BOOT;
            else if (p.shoes == SHOES_FLAT) shinPart = PP_SHIN_FLAT;
            PART(shinPart, shin * legScale, pants);

            // ---- arms: swing opposite to the legs, elbows bend more when running
            Mat4 shoulder = torso * Mat4::translation(Vec3(s * shoulderX, 0.55f, 0));
            Mat4 upper, fore;
            float armPh = ph + (s < 0 ? PI : 0.0f);
            if (p.state == PED_HANDS_UP) {
                float shake = sinf(tPerson * 9.0f) * 0.03f;
                upper = shoulder * Mat4::rotationZ(s * (PI - 0.45f + shake)) * Mat4::rotationX(0.15f);
                fore = upper * Mat4::translation(Vec3(0, -0.30f, 0)) * Mat4::rotationX(0.45f);
            } else if (p.state == PED_CUFFED || p.state == PED_IN_CUSTODY || p.state == PED_PRISONER) {
                upper = shoulder * Mat4::rotationX(-0.45f) * Mat4::rotationZ(-s * 0.12f);
                fore = upper * Mat4::translation(Vec3(0, -0.30f, 0)) * Mat4::rotationX(-0.5f) * Mat4::rotationZ(-s * 0.9f);
            } else if (p.waveTimer > 0.0f && s > 0) {
                // Right hand up, waving from the elbow
                float wv = sinf(tPerson * 12.0f) * 0.35f;
                upper = shoulder * Mat4::rotationZ(s * 2.5f) * Mat4::rotationX(0.2f);
                fore = upper * Mat4::translation(Vec3(0, -0.30f, 0)) * Mat4::rotationZ(-s * (0.5f + wv));
            } else if (busker) {
                // Guitar: left hand up on the neck, right hand strumming over the sound hole
                if (s < 0) {
                    upper = shoulder * Mat4::rotationX(0.75f) * Mat4::rotationZ(s * 0.35f);
                    fore = upper * Mat4::translation(Vec3(0, -0.30f, 0)) * Mat4::rotationX(1.1f) * Mat4::rotationZ(-s * 0.35f);
                } else {
                    float strum = sinf(tPerson * 7.5f) * 0.18f;
                    upper = shoulder * Mat4::rotationX(0.35f) * Mat4::rotationZ(s * 0.15f);
                    fore = upper * Mat4::translation(Vec3(0, -0.30f, 0)) * Mat4::rotationX(1.25f + strum) * Mat4::rotationZ(-s * 0.95f);
                }
            } else if (rider) {
                // Riding along: hands resting on the thighs, elbows in, clear of the laptop
                upper = shoulder * Mat4::rotationX(0.28f) * Mat4::rotationZ(s * 0.05f);
                fore = upper * Mat4::translation(Vec3(0, -0.30f, 0)) * Mat4::rotationX(0.95f) * Mat4::rotationZ(-s * 0.15f);
            } else if (seated) {
                upper = shoulder * Mat4::rotationX(0.45f) * Mat4::rotationZ(s * 0.10f);
                fore = upper * Mat4::translation(Vec3(0, -0.30f, 0)) * Mat4::rotationX(1.15f) * Mat4::rotationZ(-s * 0.25f);
            } else {
                float swing = sinf(armPh) * (0.35f + 0.5f * run) * walk;
                float spread = 0.07f + flail * (1.2f + sinf(tPerson * 11.0f + s) * 0.6f);
                if (p.state == PED_STANDING && p.profile.attitude == ATT_NERVOUS) spread += sinf(tPerson * 2.3f) * 0.05f;
                upper = shoulder * Mat4::rotationX(swing) * Mat4::rotationZ(s * spread);
                float elbow = 0.18f + 0.25f * walk + 1.05f * run + flail * 0.6f;
                fore = upper * Mat4::translation(Vec3(0, -0.30f, 0)) * Mat4::rotationX(elbow);
            }
            int upperPart = bareArms ? PP_UPPER_SHORT : (heavySleeve ? PP_UPPER_JACKET : PP_UPPER_SLEEVE);
            int forePart = bareArms ? (s > 0 ? PP_FORE_BARE_R : PP_FORE_BARE_L) : (s > 0 ? PP_FORE_SLEEVE_R : PP_FORE_SLEEVE_L);
            PART(upperPart, upper * armScale, shirt);
            PART(forePart, fore * armScale, shirt);
        }
#undef PART
        if (busker) {
            add(MESH_GUITAR, PASS_OPAQUE, torso * Mat4::translation(Vec3(0.02f, 0.2f, -0.2f)) * Mat4::rotationZ(0.32f));
            add(MESH_GUITAR_CASE, PASS_OPAQUE, base * Mat4::translation(Vec3(0.0f, 0.0f, -0.95f)) * Mat4::rotationY(1.4f));
        }
        if (!rider) {
            DrawItem* sh = add(MESH_SHADOW_BLOB, PASS_BLEND, base * Mat4::translation(Vec3(0, 0.02f, 0)) *
                                                                 Mat4::scale(Vec3(0.45f + lying * 0.3f, 1, 0.45f + lying * 0.6f)));
            if (sh) sh->tint[3] = 0.5f;
        }
    }
}

// ------------------------------------------------------------------ the cabin
void Scene::addInterior(const Game& g) {
    const Vehicle& car = g.vehicles[g.peds[g.playerPed].vehicle];
    carBody = vehicleBody(car);
    DrawItem* it = add(MESH_INTERIOR, PASS_INTERIOR, carBody);
    if (it) {
        // Light from the lightbar spills into the cabin at night.
        it->flash[2] = light.night;
    }
    // Steering wheel turns with the front wheels (about 14:1 ratio).
    Mat4 wheel = carBody * Mat4::translation(cabin::WHEEL_CENTER) * Mat4::rotationX(cabin::WHEEL_TILT) *
                 Mat4::rotationZ(-car.steerAngle * 7.5f);
    add(MESH_STEERING, PASS_INTERIOR, wheel);

    // Wipers and rain on the windshield. Drops build up in each sector of the glass and
    // are wiped away as the blade passes over that sector.
    {
        float dt = clampf(g.clock - lastClock, 0.0f, 0.1f);
        lastClock = g.clock;
        float ph = car.wiperPhase;
        float a = cabin::WIPER_MIN + (cabin::WIPER_MAX - cabin::WIPER_MIN) * (0.5f - 0.5f * cosf(ph * TWO_PI));
        float sector = (cabin::WIPER_MAX - cabin::WIPER_MIN) / 8.0f;
        const bool covered = false;
        for (int k = 0; k < 8; ++k) {
            float& wgl = glassWet[k];
            if (light.rain > 0.02f && !covered) wgl = minf(1.0f, wgl + light.rain * dt * (0.25f + 0.08f * k));
            else wgl = maxf(0.0f, wgl - dt * 0.03f);   // dries off slowly
            float center = cabin::WIPER_MIN + (k + 0.5f) * sector;
            if (ph > 0.0f && absf(a - center) < sector * 0.6f) wgl = 0.0f;
            if (wgl > 0.01f) {
                DrawItem* d = add(MESH_DROPS0 + k, PASS_INTERIOR_BLEND, carBody);
                if (d) d->tint[3] = wgl * 0.75f;
            }
        }
        if (g.vehicles[g.playerCar].windshieldCracked) {
            DrawItem* c = add(MESH_WINDSHIELD_CRACK, PASS_INTERIOR_BLEND, carBody);
            if (c) { c->tint[0] = c->tint[1] = c->tint[2] = 0.9f; c->tint[3] = 0.55f; }
        }
        Vec3 across, up;
        cabin::wiperBasis(&across, &up);
        Vec3 n = cabin::windshieldNormal();
        for (int w = 0; w < 2; ++w) {
            Vec3 pivot = cabin::WIPER_PIVOT + across * (w * 0.62f);
            float ang = a - w * 0.08f;
            Vec3 X = across * cosf(ang) + up * sinf(ang), Y = n, Z = X.cross(Y);
            Mat4 M;
            M.at(0, 0) = X.x; M.at(0, 1) = Y.x; M.at(0, 2) = Z.x; M.at(0, 3) = pivot.x + n.x * 0.02f;
            M.at(1, 0) = X.y; M.at(1, 1) = Y.y; M.at(1, 2) = Z.y; M.at(1, 3) = pivot.y + n.y * 0.02f;
            M.at(2, 0) = X.z; M.at(2, 1) = Y.z; M.at(2, 2) = Z.z; M.at(2, 3) = pivot.z + n.z * 0.02f;
            add(MESH_WIPER, PASS_INTERIOR, carBody * M);
        }
    }

    // Screens: each is a canvas mapped onto its physical place in the cabin.
    for (int sIdx = 0; sIdx < cabin::SCREEN_COUNT; ++sIdx) {
        const cabin::Screen& sc = cabin::screen(sIdx);
        Vec3 o, r, d, n;
        cabin::screenBasis(sIdx, &o, &r, &d, &n);
        float sx = sc.w / sc.canvasW, sy = sc.h / sc.canvasH;
        Mat4 local;
        local.at(0, 0) = r.x * sx; local.at(0, 1) = d.x * sy; local.at(0, 2) = n.x; local.at(0, 3) = o.x + n.x * 0.002f;
        local.at(1, 0) = r.y * sx; local.at(1, 1) = d.y * sy; local.at(1, 2) = n.y; local.at(1, 3) = o.y + n.y * 0.002f;
        local.at(2, 0) = r.z * sx; local.at(2, 1) = d.z * sy; local.at(2, 2) = n.z; local.at(2, 3) = o.z + n.z * 0.002f;
        screenCanvas[sIdx] = canvasCount;
        beginCanvas(viewProjInterior * carBody * local, true, true);
        float w = (float)sc.canvasW, h = (float)sc.canvasH;
        switch (sIdx) {
            case cabin::LAPTOP: drawCad(g, w, h); break;
            case cabin::CLUSTER: drawCluster(g, w, h); break;
            case cabin::RADAR: drawRadar(g, w, h); break;
            case cabin::GPS: drawGps(g, w, h); break;
            case cabin::CONSOLE: drawConsole(g, w, h); break;
        }
        if (sIdx == cabin::LAPTOP || sIdx == cabin::GPS) hintOutline(g, 0, 0, w, h);
        endCanvas();
    }
}

// ================================================================== 2D primitives
static const float WHITE_U = (15 * 16 + 8 + 0.5f) / 256.0f, WHITE_V = (5 * 32 + 16 + 0.5f) / 256.0f;

void Scene::beginCanvas(const Mat4& mvp, bool depthTest, bool interior) {
    if (canvasCount >= MAX_CANVASES) return;
    Canvas& c = canvases[canvasCount];
    c.mvp = mvp;
    c.quadStart = hudQuadCount;
    c.quadCount = 0;
    c.depthTest = depthTest;
    c.interior = interior;
}

void Scene::endCanvas() {
    if (canvasCount >= MAX_CANVASES) return;
    Canvas& c = canvases[canvasCount];
    c.quadCount = hudQuadCount - c.quadStart;
    canvasCount++;
    clipOn = false;
}

void Scene::quad4(const float xs[4], const float ys[4], uint32_t rgba) {
    if (hudQuadCount >= MAX_HUD_QUADS) return;
    HudVertex* v = &hud[hudQuadCount * 4];
    for (int i = 0; i < 4; ++i) {
        v[i].x = xs[i]; v[i].y = ys[i];
        v[i].u = WHITE_U; v[i].v = WHITE_V;
        v[i].r = (uint8_t)(rgba >> 24); v[i].g = (uint8_t)(rgba >> 16); v[i].b = (uint8_t)(rgba >> 8); v[i].a = (uint8_t)rgba;
    }
    hudQuadCount++;
}

void Scene::rect(float x, float y, float w, float h, uint32_t rgba) {
    if (clipOn) {
        float x0 = maxf(x, clipX), y0 = maxf(y, clipY);
        float x1 = minf(x + w, clipX + clipW), y1 = minf(y + h, clipY + clipH);
        if (x1 <= x0 || y1 <= y0) return;
        x = x0; y = y0; w = x1 - x0; h = y1 - y0;
    }
    const float xs[4] = {x, x + w, x + w, x}, ys[4] = {y, y, y + h, y + h};
    quad4(xs, ys, rgba);
}

float Scene::textWidth(const char* s, float scale) const {
    float w = 0;
    for (; *s; ++s) {
        int c = (unsigned char)*s;
        if (c < 32 || c > 127) c = '?';
        w += font::advance[c - 32] * scale;
    }
    return w;
}

float Scene::text(float x, float y, const char* s, float scale, uint32_t rgba) {
    float cx = x;
    for (; *s; ++s) {
        int c = (unsigned char)*s;
        if (c < 32 || c > 127) c = '?';
        int i = c - 32;
        if (c != ' ' && hudQuadCount < MAX_HUD_QUADS) {
            float u0 = (i % font::COLS) * font::CELL_W / (float)font::ATLAS;
            float v0 = (i / font::COLS) * font::CELL_H / (float)font::ATLAS;
            float u1 = u0 + font::CELL_W / (float)font::ATLAS, v1 = v0 + font::CELL_H / (float)font::ATLAS;
            float w = font::CELL_W * scale, h = font::CELL_H * scale;
            HudVertex* v = &hud[hudQuadCount * 4];
            const float xs[4] = {cx, cx + w, cx + w, cx}, ys[4] = {y, y, y + h, y + h};
            const float us[4] = {u0, u1, u1, u0}, vs[4] = {v0, v0, v1, v1};
            for (int k = 0; k < 4; ++k) {
                v[k].x = xs[k]; v[k].y = ys[k]; v[k].u = us[k]; v[k].v = vs[k];
                v[k].r = (uint8_t)(rgba >> 24); v[k].g = (uint8_t)(rgba >> 16); v[k].b = (uint8_t)(rgba >> 8); v[k].a = (uint8_t)rgba;
            }
            hudQuadCount++;
        }
        cx += font::advance[i] * scale;
    }
    return cx - x;
}

void Scene::textShadow(float x, float y, const char* s, float scale, uint32_t rgba) {
    text(x + 1.5f, y + 1.5f, s, scale, RGBA(0, 0, 0, (int)((rgba & 0xFF) * 0.75f)));
    text(x, y, s, scale, rgba);
}

int Scene::textWrapped(float x, float y, const char* s, float scale, float maxW, float lineH, uint32_t rgba, int maxLines) {
    char line[160];
    int lines = 0;
    const char* p = s;
    while (*p && lines < maxLines) {
        int len = 0, lastSpace = -1;
        float w = 0;
        while (p[len] && len < 158) {
            int c = (unsigned char)p[len];
            if (c < 32 || c > 127) c = '?';
            float cw = font::advance[c - 32] * scale;
            if (w + cw > maxW && len > 0) break;
            if (p[len] == ' ') lastSpace = len;
            w += cw;
            len++;
        }
        if (p[len] && lastSpace > 0) len = lastSpace;
        memcpy(line, p, len);
        line[len] = 0;
        textShadow(x, y + lines * lineH, line, scale, rgba);
        lines++;
        p += len;
        while (*p == ' ') p++;
    }
    return lines;
}

// ================================================================== in-car screens
static const char* unitStatusText(int s) {
    switch (s) {
        case UNIT_ENROUTE: return "EN ROUTE";
        case UNIT_ONSCENE: return "ON SCENE";
        case UNIT_PURSUIT: return "PURSUIT";
        case UNIT_TRANSPORT: return "TRANSPORT";
        default: return "AVAILABLE";
    }
}
static uint32_t unitStatusColor(int s) {
    switch (s) {
        case UNIT_ENROUTE: return RGBA(230, 160, 30);
        case UNIT_ONSCENE: return RGBA(50, 120, 230);
        case UNIT_PURSUIT: return RGBA(220, 50, 45);
        case UNIT_TRANSPORT: return RGBA(140, 80, 200);
        default: return RGBA(40, 160, 80);
    }
}
static void compass(const Vec2& d, char* out, int n) {
    static const char* names[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    float a = atan2f(d.x, -d.z);
    int i = ((int)floorf((a + PI / 8.0f) / (PI / 4.0f)) % 8 + 8) % 8;
    snprintf(out, n, "%s", names[i]);
}

// ---- Laptop: the CAD. Clean layout: header, tabs, a few labeled fields, footer.
void Scene::drawCad(const Game& g, float w, float h) {
    const float x = 0, y = 0;
    const float pad = 18, labelW = 128;
    const uint32_t bg = RGBA(14, 18, 26), line = RGBA(52, 62, 80), muted = RGBA(140, 150, 165);
    const uint32_t white = RGBA(236, 240, 245), green = RGBA(70, 190, 100), amber = RGBA(235, 165, 40), red = RGBA(230, 60, 55);
    char buf[96];
    rect(x, y, w, h, bg);
    rect(x, y, w, 38, RGBA(22, 38, 70));
    text(x + pad, y + 8, "HCPD MOBILE CAD", 0.55f, white);
    int st = g.unitStatus();
    int mins = g.gameMinutes() % 1440;
    snprintf(buf, sizeof(buf), "%02d:%02d", mins / 60, mins % 60);
    float tx = x + w - pad - textWidth(buf, 0.5f);
    text(tx, y + 9, buf, 0.5f, muted);
    float bw = textWidth(unitStatusText(st), 0.42f) + 18;
    rect(tx - 14 - bw, y + 9, bw, 20, unitStatusColor(st));
    text(tx - 14 - bw + 9, y + 9, unitStatusText(st), 0.42f, white);
    text(tx - 30 - bw - textWidth("UNIT 27", 0.45f), y + 10, "UNIT 27", 0.45f, white);

    static const char* tabs[CAD_TABS] = {"CALL", "PERSON", "VEHICLE", "LOG", "SHIFT", "CASES", "CAM"};
    float tw = w / CAD_TABS, ty = y + 38;
    rect(x, ty, w, 32, RGBA(18, 24, 34));
    for (int i = 0; i < CAD_TABS; ++i) {
        bool active = g.cadTab == i;
        float tx0 = x + i * tw;
        if (active) { rect(tx0, ty, tw, 32, RGBA(30, 40, 58)); rect(tx0, ty + 29, tw, 3, RGBA(240, 190, 50)); }
        text(tx0 + (tw - textWidth(tabs[i], 0.48f)) * 0.5f, ty + 5, tabs[i], 0.48f, active ? white : muted);
        bool dot = (i == CAD_CALL && g.calloutState == CO_OFFERED) ||
                   (i == CAD_PERSON && g.cadPerson.valid && g.cadPerson.warrant != WARRANT_NONE) ||
                   (i == CAD_VEHICLE && g.cadVehicle.valid && g.cadVehicle.stolen);
        if (dot && !active) rect(tx0 + tw - 16, ty + 10, 7, 7, i == CAD_CALL ? amber : red);
    }

    float cx = x + pad, cy = ty + 32 + 16, vx = cx + labelW;
    const float rowH = 30;
    const char* hint = "";
#define FIELD(LABEL, VALUE, COLOR) { text(cx, cy + 3, LABEL, 0.46f, muted); text(vx, cy, VALUE, 0.56f, COLOR); cy += rowH; }
#define PILL(PX, PY, LABEL, COLOR) { float _w = textWidth(LABEL, 0.42f) + 16; rect(PX, PY, _w, 22, COLOR); text((PX) + 8, (PY) + 1, LABEL, 0.42f, white); }

    if (g.cadTab == CAD_CALL) {
        bool hasCall = g.calloutState != CO_IDLE || g.stopStage != STOP_NONE || g.pursuit || g.custodyPed >= 0;
        if (!hasCall) {
            text(cx, cy + 10, "No active incident", 0.65f, white);
            text(cx, cy + 44, "Unit is available for calls.", 0.48f, muted);
            char loc[64];
            g.describeAt(g.playerPos(), g.peds[g.playerPed].underground, loc, sizeof(loc));
            cy += 96;
            FIELD("LOCATION", loc, white);
            snprintf(buf, sizeof(buf), "%d pts   %d arrests   %d tickets", g.score, g.arrests, g.citations);
            FIELD("CAREER", buf, white);
            if (g.rank + 1 < Game::RANKS)
                snprintf(buf, sizeof(buf), "%s  -  %s at %d pts, %d arrests", Game::rankName(g.rank), Game::rankName(g.rank + 1),
                         Game::rankPoints(g.rank + 1), Game::rankArrests(g.rank + 1));
            else snprintf(buf, sizeof(buf), "%s", Game::rankName(g.rank));
            FIELD("RANK", buf, white);
            if (g.boloActive) {
                char col[16];
                colorName(g.boloColor, col, sizeof(col));
                snprintf(buf, sizeof(buf), "%s %s  %s  (%s)", col, modelName(g.boloModel), g.boloPlate, g.boloReason);
                FIELD("BOLO", buf, red);
            }
            if (g.caseStage > 0) FIELD("CASE", g.caseStage == 1 ? "Search the address (GPS)" : "Find the suspect (GPS area)", amber);
        } else {
            const char* type = g.pursuit ? "PURSUIT" : g.custodyPed >= 0 ? "PRISONER TRANSPORT" : g.calloutState != CO_IDLE ?
                calloutTitle(g.calloutType)
                : "TRAFFIC STOP";
            int prio = g.pursuit ? 1 : g.callPriority;
            snprintf(buf, sizeof(buf), "#%d", g.incidentNumber);
            float px = cx + text(cx, cy, buf, 0.6f, muted) + 12;
            char pl[4];
            snprintf(pl, sizeof(pl), "P%d", prio);
            PILL(px, cy + 2, pl, prio == 1 ? red : prio == 2 ? amber : RGBA(90, 100, 115));
            text(px + 46, cy, type, 0.6f, white);
            cy += 42;
            Vec2 at = g.calloutState != CO_IDLE ? g.calloutPos : (g.stopVehicle >= 0 ? g.vehicles[g.stopVehicle].pos : g.playerPos());
            if (g.hasWaypoint) at = g.waypoint;
            char loc[64];
            g.world.describeLocation(at, loc, sizeof(loc));
            FIELD("LOCATION", loc, white);
            const char* status = g.calloutState == CO_OFFERED ? "PENDING - awaiting unit" : unitStatusText(st);
            FIELD("STATUS", status, g.calloutState == CO_OFFERED ? amber : white);
            Vec2 d = at - g.playerPos();
            char dir[4];
            compass(d, dir, sizeof(dir));
            snprintf(buf, sizeof(buf), "%d m %s", (int)d.len(), dir);
            FIELD("DISTANCE", buf, white);
            text(cx, cy + 2, "NEXT STEP", 0.42f, muted);
            textWrapped(vx, cy, g.objective, 0.46f, w - vx - pad, 22, RGBA(240, 205, 110), 2);
            cy += 50;
            rect(cx, cy, w - pad * 2, 1, line);
            cy += 10;
            for (int i = 0; i < 2; ++i) if (g.callNarrative[i][0]) { text(cx, cy, g.callNarrative[i], 0.46f, RGBA(200, 206, 216)); cy += 22; }
            if (g.boloActive) {
                char col[16];
                colorName(g.boloColor, col, sizeof(col));
                snprintf(buf, sizeof(buf), "BOLO: %s %s %s (%s)", col, modelName(g.boloModel), g.boloPlate, g.boloReason);
                text(cx, cy, buf, 0.46f, red);
                cy += 22;
            }
            if (g.calloutState == CO_OFFERED) hint = "X  Accept call";
        }
    } else if (g.cadTab == CAD_SHIFT) {
        // The tour so far (the same numbers as the end-of-tour report in your locker)
        text(cx, cy, "THIS TOUR", 0.6f, white);
        cy += 40;
        int hours = (int)((g.gameMinutesF() - g.shiftStartMinutes) / 60.0f);
        snprintf(buf, sizeof(buf), "%d h on duty", hours);
        FIELD("TIME", buf, white);
        snprintf(buf, sizeof(buf), "%d arrests  %d citations  %d warnings", g.arrests - g.shiftStartArrests,
                 g.citations - g.shiftStartCitations, g.warnings - g.shiftStartWarnings);
        FIELD("ENFORCEMENT", buf, white);
        snprintf(buf, sizeof(buf), "%d BOLO stops  %d leads  %d cases closed", g.shiftBolos, g.shiftLeads, g.shiftCases);
        FIELD("PROACTIVE", buf, white);
        snprintf(buf, sizeof(buf), "%d convicted  %d dismissed  %d waiting", g.shiftConvictions, g.shiftDismissed, g.courtCount);
        FIELD("COURT", buf, g.courtCount > 0 ? amber : white);
        int bad = g.mistakes - g.shiftStartMistakes;
        snprintf(buf, sizeof(buf), "%d", bad);
        FIELD("MISTAKES", buf, bad > 0 ? red : white);
        snprintf(buf, sizeof(buf), "drawn %d  taser %d%s", g.shiftDrawn, g.shiftTased, g.shiftForceBad ? "  UNDER REVIEW" : "");
        FIELD("USE OF FORCE", buf, g.shiftForceBad ? red : white);
        // Your IA file: reprimands on record (career) and where an open case stands
        const char* ia = !g.iaPending ? "" : (g.iaRep == 1 || g.iaRep == 3 ? "  -  delegate on his way" : (g.iaRep == 2 ? "  -  delegate waiting" : "  -  IA WAITING"));
        snprintf(buf, sizeof(buf), "%d reprimand%s on record%s", g.iaReprimands, g.iaReprimands == 1 ? "" : "s", ia);
        FIELD("IA FILE", buf, g.iaPending ? red : (g.iaReprimands > 0 ? amber : white));
        snprintf(buf, sizeof(buf), "%+d", g.score - g.shiftStartScore);
        FIELD("POINTS", buf, green);
    } else if (g.cadTab == CAD_BODYCAM) {
        // Bodycam replay: an overhead view of the clip, looping, with the moment of the event marked
        const Game::BodyClip* c = g.clipCount > 0 ? &g.clips[g.clipPick] : 0;
        if (!c || c->frames < 2) {
            text(cx, cy + 10, c ? "Clip still recording..." : "No bodycam clips this tour", 0.65f, white);
            text(cx, cy + 44, "Drawing a weapon or firing the taser saves a clip.", 0.48f, muted);
        } else {
            snprintf(buf, sizeof(buf), "%s %d/%d  %02d:%02d", c->dash ? "DASHCAM" : "BODYCAM", g.clipPick + 1, g.clipCount, c->minutes / 60, c->minutes % 60);
            text(cx, cy, buf, 0.5f, white);
            text(cx + 260, cy, c->caption, 0.44f, c->unjustified ? red : amber);
            float mx = cx, my = cy + 30, mw = w - 2 * pad, mh = h - (my - y) - 70;
            rect(mx, my, mw, mh, RGBA(12, 16, 22));
            // First pass: from a second before the event to the end; after that the whole clip loops
            int start = c->eventFrame > 4 ? c->eventFrame - 4 : 0;
            float t = g.clipPlay * 4.0f, first = (float)(c->frames - start + 8);
            int fi = t < first ? start + (int)t : (int)fmodf(t - first, (float)(c->frames + 8));   // a short hold at the end
            if (fi >= c->frames) fi = c->frames - 1;
            const Game::BodyFrame& f = c->f[fi];
            const Game::BodyFrame& ev = c->f[c->eventFrame];
            Vec2 center = ev.me;
            float sc = mh / (c->dash ? 60.0f : 30.0f);   // ~30 m across on foot, 60 m for the dashcam
            setClip(mx, my, mw, mh);
            for (int gl = -3; gl <= 3; ++gl) {   // a faint 6 m grid
                rect(mx + mw * 0.5f + gl * 6.0f * sc, my, 1, mh, RGBA(26, 32, 42));
                rect(mx, my + mh * 0.5f + gl * 6.0f * sc, mw, 1, RGBA(26, 32, 42));
            }
#define BX(P) (mx + mw * 0.5f + ((P).x - center.x) * sc)
#define BY(P) (my + mh * 0.5f + ((P).z - center.z) * sc)
            // Cars: grey boxes with a nose line (the dashcam's subject car in red)
            for (int k = 0; k < f.cn; ++k) {
                bool subj = c->dash && f.cid[k] == c->subject;
                uint32_t col = subj ? RGBA(240, 70, 60) : RGBA(95, 100, 112);
                rect(BX(f.c[k]) - 8, BY(f.c[k]) - 8, 16, 16, col);
                Vec2 nose = f.c[k] + headingDir(f.ch[k]) * 3.0f;
                rect(BX(nose) - 3, BY(nose) - 3, 6, 6, col);
                if (subj) text(BX(f.c[k]) + 11, BY(f.c[k]) - 9, "SUSPECT", 0.4f, RGBA(255, 120, 110));
            }
            for (int k = 0; k < f.n; ++k) {
                bool subj = !c->dash && f.id[k] == c->subject;
                uint32_t col = subj ? RGBA(240, 70, 60) : (f.kind[k] == 3 ? RGBA(80, 140, 240) : RGBA(150, 155, 165));
                float r = subj ? 9.0f : 6.0f;
                rect(BX(f.p[k]) - r, BY(f.p[k]) - r, r * 2, r * 2, col);
                if (subj) text(BX(f.p[k]) + r + 3, BY(f.p[k]) - 9, "SUBJECT", 0.4f, RGBA(255, 120, 110));
                if (subj && c->taser && fi >= c->eventFrame && fi < c->eventFrame + 6) {   // the probes
                    Vec2 a = f.me, b2 = f.p[k];
                    for (int s2 = 0; s2 <= 14; ++s2) {
                        Vec2 q = a + (b2 - a) * (s2 / 14.0f);
                        rect(BX(q) - 2, BY(q) - 2, 4, 4, RGBA(250, 220, 80));
                    }
                }
            }
            // The officer: a blue square with a line showing where they faced
            rect(BX(f.me) - 9, BY(f.me) - 9, 18, 18, RGBA(60, 200, 255));
            text(BX(f.me) + 12, BY(f.me) + 2, c->dash ? "UNIT 27" : "YOU", 0.4f, RGBA(120, 220, 255));
            Vec2 look = f.me + headingDir(f.yaw) * 3.0f;
            for (int s2 = 1; s2 <= 8; ++s2) {
                Vec2 q = f.me + (look - f.me) * (s2 / 8.0f);
                rect(BX(q) - 2, BY(q) - 2, 4, 4, RGBA(60, 200, 255));
            }
#undef BX
#undef BY
            clearClip();
            // Timeline with the event marked
            float ty2 = my + mh + 10, tw2 = mw;
            rect(mx, ty2, tw2, 6, RGBA(30, 38, 50));
            rect(mx, ty2, tw2 * (fi + 1) / (float)c->frames, 6, RGBA(80, 140, 220));
            rect(mx + tw2 * c->eventFrame / (float)c->frames - 2, ty2 - 4, 4, 14, c->unjustified ? red : amber);
            snprintf(buf, sizeof(buf), "%+.1f s", (fi - c->eventFrame) * 0.25f);
            text(mx, ty2 + 12, buf, 0.42f, muted);
            text(mx + 90, ty2 + 12, "You (blue)   Subject (red)   Officers (dark blue)   Others (grey)", 0.38f, muted);
        }
        if (g.cadOpen && g.clipCount > 1) hint = "Up/Down  Older / newer clip";
    } else if (g.cadTab == CAD_CASES) {
        // The court docket: what you'll be asked about, straight from your arrest reports
        if (g.courtCount == 0 && g.appealCount == 0) {
            text(cx, cy + 10, "No cases waiting for court", 0.65f, white);
            text(cx, cy + 44, "Book an arrest and it shows up here.", 0.48f, muted);
        } else {
            snprintf(buf, sizeof(buf), "%d case%s for Criminal Court%s", g.courtCount, g.courtCount == 1 ? "" : "s",
                     g.appealCount > 0 ? "  +  appeals" : "");
            text(cx, cy, buf, 0.6f, white);
            cy += 36;
            // One list, cases then appeals, scrolled with D-pad up / down (or a drag on the Vita)
            float bottom = y + h - 54;
            int total = g.courtCount + g.appealCount;
            int first = clampi(g.caseScroll, 0, total > 0 ? total - 1 : 0);
            if (first > 0) { text(x + w - pad - 120, cy - 30, "^ more above", 0.4f, muted); }
            int k = first;
            for (; k < total; ++k) {
                bool appeal = k >= g.courtCount;
                float need = appeal ? (k == g.courtCount ? 52.0f : 24.0f) : 50.0f;
                if (cy + need > bottom) break;
                if (!appeal) {
                    const Game::CourtCase& c = g.court[k];
                    text(cx, cy, c.name, 0.5f, white);
                    const char* ev = !c.needsEvidence ? "no evidence seized" : (c.evidenceIn ? "evidence vouchered" : "EVIDENCE NOT VOUCHERED");
                    text(cx + 250, cy, ev, 0.42f, !c.needsEvidence ? muted : (c.evidenceIn ? green : red));
                    cy += 22;
                    snprintf(buf, sizeof(buf), "ID %s.  PC: %s", c.idRan ? "run" : "not run", Game::pcText(c.pc));
                    text(cx + 12, cy, buf, 0.42f, muted);
                    cy += 28;
                } else {
                    if (k == g.courtCount || k == first) {   // the appeals heading
                        cy += 4;
                        snprintf(buf, sizeof(buf), "APPEALS (%d)", g.appealCount);
                        text(cx, cy, buf, 0.5f, amber);
                        cy += 24;
                    }
                    const Game::Appeal& ap = g.appeals[k - g.courtCount];
                    text(cx, cy, ap.name, 0.5f, white);
                    const char* st;
                    uint32_t col;
                    if (ap.ready) { st = "READY - take the stand"; col = green; }
                    else if (ap.kind == Game::APPEAL_EVIDENCE) { st = "voucher the evidence"; col = amber; }
                    else { st = "waiting for a witness"; col = muted; }
                    text(cx + 250, cy, st, 0.42f, col);
                    cy += 24;
                }
            }
            if (k < total) {
                snprintf(buf, sizeof(buf), "v %d more (D-pad down)", total - k);
                text(cx, cy + 2, buf, 0.42f, muted);
            }
        }
    } else if (g.cadTab == CAD_PERSON) {
        const CadPerson& p = g.cadPerson;
        if (!p.valid) {
            text(cx, cy + 10, "No person query", 0.65f, white);
            text(cx, cy + 44, "Ask for ID during a stop, then run it here.", 0.48f, muted);
        } else {
            text(cx, cy, p.name, 0.75f, white);
            cy += 46;
            snprintf(buf, sizeof(buf), "%d", p.age);
            FIELD("AGE", buf, white);
            uint32_t lc = p.license == LICENSE_VALID ? green : p.license == LICENSE_EXPIRED ? amber : red;
            text(cx, cy + 2, "LICENSE", 0.42f, muted);
            PILL(vx, cy, licenseText(p.license), lc);
            cy += rowH + 4;
            text(cx, cy + 2, "WARRANTS", 0.42f, muted);
            if (p.warrant == WARRANT_NONE) PILL(vx, cy, "NONE", green)
            else PILL(vx, cy, p.warrant == WARRANT_FELONY ? "FELONY WARRANT" : "MISDEMEANOR WARRANT", red)
            cy += rowH + 4;
            snprintf(buf, sizeof(buf), "%02d:%02d", (p.minutes % 1440) / 60, p.minutes % 60);
            FIELD("QUERIED", buf, muted);
        }
        if (g.stopPed >= 0 && g.peds[g.stopPed].profile.idChecked && !g.peds[g.stopPed].profile.idRan) hint = "X  Run current subject's ID";
    } else if (g.cadTab == CAD_VEHICLE) {
        const CadVehicle& v = g.cadVehicle;
        if (!v.valid) {
            text(cx, cy + 10, "No vehicle query", 0.65f, white);
            text(cx, cy + 44, "Get behind a car and press X to run its plate.", 0.48f, muted);
        } else {
            float pw = textWidth(v.plate, 0.8f) + 32;
            rect(cx, cy, pw, 40, RGBA(240, 236, 220));
            rect(cx, cy, pw, 6, RGBA(30, 60, 140));
            text(cx + 16, cy + 6, v.plate, 0.8f, RGBA(25, 30, 60));
            if (v.stolen) PILL(cx + pw + 14, cy + 9, "STOLEN", red)
            else PILL(cx + pw + 14, cy + 9, "NO WANTS", green)
            cy += 56;
            FIELD("VEHICLE", v.description, white);
            FIELD("OWNER", v.owner, white);
            text(cx, cy + 2, "REGISTRATION", 0.42f, muted);
            PILL(vx, cy, v.registrationExpired ? "EXPIRED" : "VALID", v.registrationExpired ? amber : green);
            cy += rowH + 4;
            snprintf(buf, sizeof(buf), "%02d:%02d", (v.minutes % 1440) / 60, v.minutes % 60);
            FIELD("QUERIED", buf, muted);
        }
        if (g.stopVehicle >= 0) hint = "X  Run stopped vehicle's plate";
        else if (g.radarTarget >= 0) hint = "X  Run plate of vehicle ahead";
    } else {
        if (g.cadLogCount == 0) text(cx, cy + 10, "No entries", 0.6f, muted);
        for (int i = 0; i < g.cadLogCount; ++i) {
            const CadLogEntry& e = g.cadLog[i];
            float ry = cy + i * 28;
            if (i % 2 == 0) rect(x + 8, ry - 3, w - 16, 28, RGBA(20, 26, 36));
            snprintf(buf, sizeof(buf), "%02d:%02d", (e.minutes % 1440) / 60, e.minutes % 60);
            text(cx, ry, buf, 0.44f, muted);
            text(cx + 64, ry, e.text, 0.44f, e.kind == 2 ? RGBA(255, 120, 105) : e.kind == 1 ? RGBA(130, 220, 150) : white);
        }
    }
#undef FIELD
#undef PILL
    rect(x, y + h - 32, w, 32, RGBA(18, 24, 34));
    text(x + pad, y + h - 28, g.cadOpen ? "<  >  Tabs      O  Close" : "R1  Use terminal", 0.42f, muted);
    if (hint[0] && g.cadOpen) text(x + w - pad - textWidth(hint, 0.42f), y + h - 28, hint, 0.42f, RGBA(240, 190, 50));
}

// ---- Gauge cluster: speed, a tachometer bar, gear and warning lights.
void Scene::drawCluster(const Game& g, float w, float h) {
    const Vehicle& car = g.vehicles[g.peds[g.playerPed].vehicle];
    char buf[16];
    rect(0, 0, w, h, RGBA(4, 6, 10));
    int mph = (int)(car.speed() * MPH + 0.5f);
    snprintf(buf, sizeof(buf), "%d", mph);
    float sw = textWidth(buf, 2.2f);
    text((w - sw) * 0.5f, 8, buf, 2.2f, RGBA(235, 240, 250));
    text((w - textWidth("MPH", 0.45f)) * 0.5f, 78, "MPH", 0.45f, RGBA(120, 140, 170));
    // Tachometer: 12 segments on the left, turning amber/red near the limit
    int lit = (int)(car.rpm * 12.0f + 0.5f);
    for (int i = 0; i < 12; ++i) {
        uint32_t c = i >= lit ? RGBA(26, 30, 38) : (i >= 10 ? RGBA(230, 60, 50) : i >= 8 ? RGBA(235, 165, 40) : RGBA(80, 170, 240));
        rect(14 + i * 7, 96 - i * 6, 5, 10 + i * 6, c);
    }
    // Gear and warnings on the right
    const char* gear = car.forwardSpeed() < -0.5f ? "R" : (car.speed() < 0.3f && car.controls.throttle < 0.05f ? "P" : "D");
    text(w - 46, 14, gear, 1.0f, RGBA(235, 240, 250));
    if (car.health < 50.0f) {
        uint32_t c = car.health < 25.0f ? RGBA(235, 60, 50) : RGBA(235, 165, 40);
        rect(w - 70, 72, 54, 22, c);
        text(w - 66, 72, "ENG", 0.45f, RGBA(20, 20, 20));
    }
    if (car.flatTires) {   // tire pressure light (amber), blinking while moving
        bool on = car.speed() < 1.0f || fmodf(g.clock * 2.0f, 1.0f) < 0.6f;
        rect(w - 128, 72, 54, 22, on ? RGBA(235, 165, 40) : RGBA(60, 44, 16));
        text(w - 122, 72, "TIRE", 0.45f, RGBA(20, 20, 20));
    }
    if (car.brokenLights & 3) {   // a headlight is out
        rect(w - 128, 46, 54, 22, RGBA(235, 165, 40));
        text(w - 122, 46, "LAMP", 0.45f, RGBA(20, 20, 20));
    }
    if (car.fireTimer > 0.0f) {
        rect(w - 128, 97, 112, 21, fmodf(g.clock * 4.0f, 1.0f) < 0.5f ? RGBA(235, 60, 50) : RGBA(90, 20, 16));
        text(w - 120, 97, "FIRE - GET OUT", 0.4f, RGBA(255, 255, 255));
    }
    if (car.controls.handbrake) {
        rect(w - 70, 46, 54, 22, RGBA(220, 40, 40));
        text(w - 63, 46, "(P)", 0.45f, RGBA(255, 255, 255));
    }
}

// ---- Radar: target speed in red LED digits, patrol speed in green, plate of the target.
void Scene::drawRadar(const Game& g, float w, float h) {
    char buf[16];
    rect(0, 0, w, h, RGBA(6, 4, 4));
    bool hasTarget = g.radarTarget >= 0;
    text(10, 2, "TARGET", 0.36f, RGBA(150, 80, 70));
    snprintf(buf, sizeof(buf), hasTarget ? "%02d" : "--", (int)(g.radarSpeed * MPH + 0.5f));
    bool fast = hasTarget && g.radarSpeed > Game::SPEED_LIMIT + 2.3f;
    uint32_t red = fast && fmodf(g.clock * 3.0f, 1.0f) < 0.5f ? RGBA(255, 120, 90) : RGBA(255, 45, 35);
    text(10, 16, buf, 1.5f, red);
    const Vehicle& car = g.vehicles[g.peds[g.playerPed].vehicle];
    text(w - 92, 2, "PATROL", 0.36f, RGBA(70, 140, 80));
    snprintf(buf, sizeof(buf), "%02d", (int)(car.speed() * MPH + 0.5f));
    text(w - 92, 16, buf, 1.5f, RGBA(60, 240, 90));
    if (hasTarget) text(96, 30, g.vehicles[g.radarTarget].plate, 0.45f, RGBA(255, 190, 120));
    if (g.stopStage != STOP_NONE) text(110, 6, "LOCK", 0.4f, RGBA(255, 200, 60));
}

// ---- GPS: north-up map around the car with the waypoint.
void Scene::drawGps(const Game& g, float w, float h) {
    const World& wd = g.world;
    rect(0, 0, w, h, RGBA(30, 34, 40));
    float mapTop = 0, mapH = h - 24;
    setClip(0, mapTop, w, mapH);
    Vec2 center = g.playerPos();
    float scale = 0.42f;  // pixels per meter
    float cx = w * 0.5f, cy = mapTop + mapH * 0.5f;
#define GX(X) (cx + ((X) - center.x) * scale)
#define GY(Z) (cy + ((Z) - center.z) * scale)
    // Water, parks and the roads that exist
    {
        float shore = wd.avenueX(World::RIVER_COL) + World::ROAD_HALF + World::SIDEWALK + 2.0f;
        uint32_t water = RGBA(36, 70, 100), grass = RGBA(52, 96, 56);
        rect(GX(wd.minX() - 900), GY(wd.minZ() - 900), (900 - 6) * scale, (wd.maxZ() - wd.minZ() + 1800) * scale, water);
        rect(GX(shore), GY(wd.minZ() - 900), 3000 * scale, (wd.maxZ() - wd.minZ() + 1800) * scale, water);
        float bw = wd.avenueX(World::RIVER_COL + 1) - World::ROAD_HALF - World::SIDEWALK - 2.0f;
        float bs = wd.streetZ(World::BORO_S0) - World::ROAD_HALF - World::SIDEWALK - 2.0f;
        float bn = wd.streetZ(World::BORO_S1) + World::ROAD_HALF + World::SIDEWALK + 2.0f;
        rect(GX(bw), GY(bs), 3000 * scale, (bn - bs) * scale, RGBA(60, 62, 66));
        float ns = wd.streetZ(World::NORTH_S0) - World::ROAD_HALF - World::SIDEWALK - 2.0f;
        float nn = wd.streetZ(World::NORTH_S1) + World::ROAD_HALF + World::SIDEWALK + 2.0f;
        rect(GX(bw), GY(ns), 3000 * scale, (nn - ns) * scale, RGBA(60, 62, 66));
        float i = World::ROAD_HALF + World::SIDEWALK;
        float px = wd.avenueX(wd.parkBlockA) + i, pz = wd.streetZ(wd.parkBlockS) + i;
        rect(GX(px), GY(pz), (World::AVENUE_SPACING - 2 * i) * scale, (World::STREET_SPACING - 2 * i) * scale, grass);
        float cpx = wd.avenueX(World::PARK_A0) + World::ROAD_HALF, cpz = wd.streetZ(World::PARK_S0) + World::ROAD_HALF;
        rect(GX(cpx), GY(cpz), (wd.avenueX(World::PARK_A1) - wd.avenueX(World::PARK_A0) - 2 * World::ROAD_HALF) * scale,
             (wd.streetZ(World::PARK_S1) - wd.streetZ(World::PARK_S0) - 2 * World::ROAD_HALF) * scale, grass);
        rect(GX(wd.lakeCenter.x - wd.lakeRx * 0.8f), GY(wd.lakeCenter.z - wd.lakeRz * 0.8f), wd.lakeRx * 1.6f * scale, wd.lakeRz * 1.6f * scale, water);
    }
    uint32_t road = RGBA(170, 175, 185);
    for (int a = 0; a < World::AVENUES; ++a)
        for (int s = 0; s + 1 < World::STREETS; ++s) {
            Node n0 = {a, s}, n1 = {a, s + 1};
            if (!wd.linkExists(n0, n1)) continue;
            rect(GX(wd.avenueX(a) - World::ROAD_HALF), GY(wd.streetZ(s) - World::ROAD_HALF), World::ROAD_HALF * 2 * scale,
                 (World::STREET_SPACING + World::ROAD_HALF * 2) * scale, road);
        }
    for (int s = 0; s < World::STREETS; ++s)
        for (int a = 0; a + 1 < World::AVENUES; ++a) {
            Node n0 = {a, s}, n1 = {a + 1, s};
            if (!wd.linkExists(n0, n1)) continue;
            rect(GX(wd.avenueX(a) - World::ROAD_HALF), GY(wd.streetZ(s) - World::ROAD_HALF),
                 (wd.avenueX(a + 1) - wd.avenueX(a) + World::ROAD_HALF * 2) * scale, World::ROAD_HALF * 2 * scale, road);
        }
    // Subway entrances: green dots (the globe lamps) with a white S
    for (int st = 0; st < wd.stationCount; ++st)
        for (int i = 0; i < 2; ++i) {
            Vec2 e = wd.stairTop(st, i);
            float ex = GX(e.x), ey = GY(e.z);
            if (ex < -10 || ex > w + 10 || ey < mapTop - 10 || ey > mapTop + mapH + 10) continue;
            rect(ex - 6, ey - 6, 12, 12, RGBA(14, 40, 24));
            rect(ex - 5, ey - 5, 10, 10, RGBA(60, 190, 110));
            text(ex - textWidth("S", 0.3f) * 0.5f, ey - 6.5f, "S", 0.3f, RGBA(250, 250, 250));
        }
    // Precinct
    Vec2 pc = wd.precinctDropoff();
    rect(GX(pc.x) - 5, GY(pc.z) - 5, 10, 10, RGBA(40, 90, 220));
    // The impound yard: a yellow square with a T
    if (wd.yard.valid) {
        float ex = GX((wd.yard.gate0 + wd.yard.gate1) * 0.5f), ey = GY(wd.yard.z0 + 4.0f);
        rect(ex - 6, ey - 6, 12, 12, RGBA(30, 30, 32));
        rect(ex - 5, ey - 5, 10, 10, RGBA(232, 178, 28));
        text(ex - textWidth("T", 0.3f) * 0.5f, ey - 6.5f, "T", 0.3f, RGBA(20, 20, 22));
    }
    // Hudson General: a white square with a red H
    if (wd.hospitalBuilding >= 0) {
        Vec2 hd = wd.hospitalDoor;
        float ex = GX(hd.x), ey = GY(hd.z);
        rect(ex - 6, ey - 6, 12, 12, RGBA(200, 25, 30));
        rect(ex - 5, ey - 5, 10, 10, RGBA(245, 245, 245));
        text(ex - textWidth("H", 0.3f) * 0.5f, ey - 6.5f, "H", 0.3f, RGBA(200, 25, 30));
    }
    // Criminal Court: a stone-grey square with a C, always on the map
    if (wd.courtInterior >= 0) {
        Vec2 cd = wd.interiors[wd.courtInterior].doorPos();
        float ex = GX(cd.x), ey = GY(cd.z);
        rect(ex - 6, ey - 6, 12, 12, RGBA(30, 30, 34));
        rect(ex - 5, ey - 5, 10, 10, RGBA(190, 185, 170));
        text(ex - textWidth("C", 0.3f) * 0.5f, ey - 6.5f, "C", 0.3f, RGBA(30, 30, 34));
    }
    clearClip();
    // Waypoint: shown on the map, or as an edge marker pointing toward it
    if (g.hasWaypoint) {
        float wx = clampf(GX(g.waypoint.x), 6, w - 6), wy = clampf(GY(g.waypoint.z), mapTop + 6, mapTop + mapH - 6);
        rect(wx - 6, wy - 6, 12, 12, RGBA(20, 20, 20));
        rect(wx - 4, wy - 4, 8, 8, RGBA(250, 200, 40));
    }
    // The car: a small arrow showing heading
    {
        const Vehicle& car = g.vehicles[g.peds[g.playerPed].vehicle];
        Vec2 f = headingDir(car.heading), r = f.right();
        Vec2 tip = f * 9.0f, l = r * -5.5f - f * 5.0f, rr = r * 5.5f - f * 5.0f, back = f * -2.0f;
        const float xs[4] = {cx + tip.x, cx + rr.x, cx + back.x, cx + l.x};
        const float ys[4] = {cy + tip.z, cy + rr.z, cy + back.z, cy + l.z};
        quad4(xs, ys, RGBA(240, 60, 50));
    }
#undef GX
#undef GY
    // Status line: current street and distance to the waypoint
    rect(0, h - 24, w, 24, RGBA(14, 16, 20));
    char loc[64];
    wd.describeLocation(center, loc, sizeof(loc));
    text(6, h - 23, loc, 0.36f, RGBA(220, 225, 235));
    if (g.hasWaypoint) {
        char d[24];
        snprintf(d, sizeof(d), "%.1f mi", (g.waypoint - center).len() / 1609.0f);
        text(w - 6 - textWidth(d, 0.4f), h - 23, d, 0.4f, RGBA(250, 200, 40));
    }
}

// ---- Lightbar / siren controller: lit buttons show what is on.
void Scene::drawConsole(const Game& g, float w, float h) {
    const Vehicle& car = g.vehicles[g.peds[g.playerPed].vehicle];
    rect(0, 0, w, h, RGBA(12, 12, 14));
    struct Btn { const char* label; bool on; uint32_t color; } btns[7] = {
        {"LIGHTS", car.lightsOn, RGBA(230, 50, 45)},
        {"WAIL", car.siren == SIREN_WAIL, RGBA(235, 160, 40)},
        {"YELP", car.siren == SIREN_YELP, RGBA(235, 160, 40)},
        {"HORN", car.horn, RGBA(220, 220, 220)},
        {"STOP", g.stopStage != STOP_NONE, RGBA(80, 150, 240)},   // pull over the car ahead (L1)
        {"RADIO", g.menu.id == MENU_RADIO, RGBA(80, 150, 240)},   // radio menu (Select)
        {"WIPER", car.wipers, RGBA(120, 200, 120)},               // windshield wipers (D-pad up)
    };
    float bw = (w - 20) / 4.0f, bh = (h - 14) / 2.0f;
    for (int i = 0; i < 7; ++i) {
        float x = 4 + (i % 4) * (bw + 4), y = 4 + (i / 4) * (bh + 6);
        bool flashLit = btns[i].on && (i != 0 || fmodf(g.clock * 3.2f, 1.0f) < 0.6f);
        rect(x, y, bw, bh, flashLit ? btns[i].color : RGBA(34, 34, 38));
        hintOutline(g, x, y, bw, bh);
        text(x + (bw - textWidth(btns[i].label, 0.36f)) * 0.5f, y + bh * 0.5f - 6, btns[i].label, 0.36f,
             flashLit ? RGBA(20, 20, 20) : RGBA(150, 150, 155));
    }
}

int Scene::consoleButtonAt(float w, float h, float x, float y) {
    float bw = (w - 20) / 4.0f, bh = (h - 14) / 2.0f;
    for (int i = 0; i < 7; ++i) {
        float bx = 4 + (i % 4) * (bw + 4), by = 4 + (i / 4) * (bh + 6);
        if (x >= bx - 2 && x <= bx + bw + 2 && y >= by - 3 && y <= by + bh + 3) return i;
    }
    return -1;
}

int Scene::menuItemAt(const Game& g, float hx, float hy) const {
    const Menu& m = g.menu;
    if (m.id == MENU_NONE) return -1;
    for (int i = 0; i < m.count; ++i) {
        float x0, x1, y0, y1;
        if (m.id == MENU_PAUSE) { x0 = 110; x1 = 1180; y0 = 140 + 116 + i * 30; y1 = y0 + 30; }
        else { float y = 600 - m.count * 27.0f; x0 = 790; x1 = 1280; y0 = y + i * 27; y1 = y0 + 27; }
        if (hx >= x0 && hx <= x1 && hy >= y0 && hy < y1) return i;
    }
    return -1;
}

bool Scene::canvasPoint(int ci, float sx, float sy, float* u, float* v) const {
    if (ci < 0 || ci >= canvasCount) return false;
    const Mat4& M = canvases[ci].mvp;
    float x = sx * 2.0f - 1.0f, y = 1.0f - sy * 2.0f;
    // Solve M * (u, v, 0, 1) = (x * w, y * w, ., w) for u, v
    float a = M.at(0, 0) - x * M.at(3, 0), b = M.at(0, 1) - x * M.at(3, 1), c = x * M.at(3, 3) - M.at(0, 3);
    float d = M.at(1, 0) - y * M.at(3, 0), e = M.at(1, 1) - y * M.at(3, 1), f = y * M.at(3, 3) - M.at(1, 3);
    float det = a * e - b * d;
    if (absf(det) < 1e-12f) return false;
    *u = (c * e - b * f) / det;
    *v = (a * f - c * d) / det;
    float w = M.at(3, 0) * *u + M.at(3, 1) * *v + M.at(3, 3);
    return w > 0.0f;
}

// ================================================================== loading screen
void Scene::buildLoading(const char* step, float progress) {
    itemCount = 0;
    hudQuadCount = 0;
    canvasCount = 0;
    interiorVisible = false;
    overlayCanvas = 0;
    eye = Vec3(0, 0, 0);
    light.sunDir = Vec3(0, 1, 0);
    light.sunColor = light.skyColor = light.horizonColor = light.groundColor = Vec3(0, 0, 0);
    light.fogColor = Vec3(0.03f, 0.035f, 0.05f);
    light.fogStart = 0.0f; light.fogRange = 1.0f; light.fogMax = 0.0f;
    light.night = light.wetness = light.puddles = light.rain = 0.0f;
    Mat4 ortho;
    ortho.at(0, 0) = 2.0f / HUD_W; ortho.at(0, 3) = -1.0f;
    ortho.at(1, 1) = -2.0f / HUD_H; ortho.at(1, 3) = 1.0f;
    beginCanvas(ortho, false, false);
    const char* title = "POLY POLICE";
    text((HUD_W - textWidth(title, 1.6f)) * 0.5f, HUD_H * 0.4f, title, 1.6f, RGBA(235, 238, 245));
    const char* sub = "Hudson City Police Department";
    text((HUD_W - textWidth(sub, 0.6f)) * 0.5f, HUD_H * 0.4f + 62.0f, sub, 0.6f, RGBA(120, 150, 210));
    float bw = 420.0f, bx = (HUD_W - bw) * 0.5f, by = HUD_H * 0.62f;
    rect(bx, by, bw, 6.0f, RGBA(40, 46, 60));
    rect(bx, by, bw * clampf(progress, 0.0f, 1.0f), 6.0f, RGBA(70, 120, 230));
    text((HUD_W - textWidth(step, 0.5f)) * 0.5f, by + 18.0f, step, 0.5f, RGBA(150, 156, 170));
    endCanvas();
}

// ================================================================== flat overlay (minimal)
void Scene::drawOverlay(const Game& g) {
    overlayCanvas = canvasCount;
    Mat4 ortho;
    ortho.at(0, 0) = 2.0f / HUD_W; ortho.at(0, 3) = -1.0f;
    ortho.at(1, 1) = -2.0f / HUD_H; ortho.at(1, 3) = 1.0f;
    beginCanvas(ortho, false, false);

    // Hurt: a red edge that fades; officer down: the screen goes dark
    if (g.hitFlash > 0.01f) {
        // Many thin rings, each a little fainter: a smooth red falloff toward the middle
        const int RINGS = 16;
        const float step = 5.0f;
        for (int k = 0; k < RINGS; ++k) {
            float f = 1.0f - (float)k / RINGS;
            int ak = (int)(g.hitFlash * 34.0f * f * f);
            if (ak <= 0) continue;
            float e = step * k;
            rect(e, e, HUD_W - 2 * e, step, RGBA(150, 0, 0, ak));
            rect(e, HUD_H - e - step, HUD_W - 2 * e, step, RGBA(150, 0, 0, ak));
            rect(e, e + step, step, HUD_H - 2 * e - 2 * step, RGBA(150, 0, 0, ak));
            rect(HUD_W - e - step, e + step, step, HUD_H - 2 * e - 2 * step, RGBA(150, 0, 0, ak));
        }
    }
    if (g.downTimer > 0.0f) {
        int a = (int)(clampf((5.0f - g.downTimer) / 2.5f, 0.0f, 1.0f) * 235.0f);
        rect(0, 0, HUD_W, HUD_H, RGBA(25, 0, 0, a));
        const char* t = "OFFICER DOWN";
        textShadow((HUD_W - textWidth(t, 1.1f)) * 0.5f, 320, t, 1.1f, RGBA(235, 70, 60, a));
    }
    // On foot: health (green, red when low) and the vest (blue) on separate bars, lower right
    // (they fade away when you're unhurt with a full vest, and come back the moment anything changes)
    {
        bool full = g.officerHp >= Game::OFFICER_MAX - 0.5f && g.vestHp >= Game::VEST_MAX - 0.5f && g.hurtTimer > 6.0f;
        bool show = !g.playerInCar() && g.downTimer <= 0.0f && (!full || g.aiming);
        float dt = clampf(g.clock - barsClock, 0.0f, 0.1f);
        barsClock = g.clock;
        barsAlpha = approach(barsAlpha, show ? 1.0f : 0.0f, dt * (show ? 4.0f : 0.8f));
        if (instantFade) barsAlpha = show ? 1.0f : 0.0f;
    }
    if (barsAlpha > 0.01f) {
        float A = barsAlpha;
        float bx = HUD_W - 248, by = 660, bw = 200;
        float hp = clampf(g.officerHp / Game::OFFICER_MAX, 0.0f, 1.0f);
        float vest = clampf(g.vestHp / Game::VEST_MAX, 0.0f, 1.0f);
        bool low = hp < 0.3f;
        bool blink = low && fmodf(g.clock * 2.5f, 1.0f) < 0.5f;
        rect(bx - 2, by - 2, bw + 4, 12, RGBA(0, 0, 0, (int)(150 * A)));
        rect(bx, by, bw * hp, 8, blink ? RGBA(255, 90, 70, (int)(230 * A)) : low ? RGBA(200, 45, 35, (int)(230 * A)) : RGBA(90, 190, 95, (int)(220 * A)));
        rect(bx - 2, by + 14, bw + 4, 10, RGBA(0, 0, 0, (int)(150 * A)));
        if (vest > 0.0f) rect(bx, by + 16, bw * vest, 6, RGBA(90, 150, 230, (int)(220 * A)));
        text(bx - 38, by - 5, "HP", 0.4f, RGBA(220, 230, 220, (int)(200 * A)));
        text(bx - 46, by + 10, "VEST", 0.36f, vest > 0.0f ? RGBA(170, 200, 240, (int)(200 * A)) : RGBA(200, 110, 100, (int)(200 * A)));
    }

    // Radio traffic and feedback: plain subtitles at the lower left, no boxes.
    float y = 520;
    int shown = 0;
    for (int i = 0; i < Game::MAX_NOTICES && shown < 4; ++i) {
        const Notice& n = g.notices[i];
        if (n.time <= 0) continue;
        int alpha = (int)(clampf(n.time / 0.6f, 0, 1) * 255);
        uint32_t col = n.kind == 1 ? RGBA(150, 195, 255, alpha) : n.kind == 2 ? RGBA(140, 225, 150, alpha)
                     : n.kind == 3 ? RGBA(255, 135, 120, alpha) : RGBA(230, 230, 230, alpha);
        int lines = 1 + (int)(textWidth(n.text, 0.46f) / 560.0f);
        if (lines > 2) lines = 2;
        y -= lines * 20 + 6;
        textWrapped(48, y, n.text, 0.46f, 570.0f, 20.0f, col, 2);
        shown++;
    }
    // Spoken dialogue
    if (g.subtitleTime > 0 && g.subtitle[0]) {
        int a = (int)(clampf(g.subtitleTime / 0.5f, 0, 1) * 255);
        float tw = minf(textWidth(g.subtitle, 0.6f), 820.0f);
        textWrapped((HUD_W - tw) * 0.5f, 618, g.subtitle, 0.6f, 830.0f, 24.0f, RGBA(255, 255, 240, a), 2);
    }
    // Contextual prompt (the only always-needed UI) and a tiny aim dot on foot
    if (g.prompt[0]) {
        float tw = textWidth(g.prompt, 0.52f);
        textShadow((HUD_W - tw) * 0.5f, 392, g.prompt, 0.52f, RGBA(255, 255, 255, 230));
    }
    if (!g.playerInCar() && g.menu.id == MENU_NONE) {
        if (g.pistolDraw > 0.8f) {
            // Sights up: a small open reticle, red over a person you're covering
            uint32_t c = g.coverTarget >= 0 ? RGBA(255, 70, 60, 220) : RGBA(255, 255, 255, 170);
            if (g.weapon == 1) {   // taser: yellow, red only when the target is within reach
                bool inReach = g.coverTarget >= 0 && (g.peds[g.coverTarget].pos - g.peds[g.playerPed].pos).len() <= Game::TASER_RANGE;
                c = inReach ? RGBA(255, 70, 60, 230) : RGBA(250, 210, 40, 200);
                char tb[16];
                snprintf(tb, sizeof(tb), "%d", g.taserCartridges);
                text(HUD_W * 0.5f + 16, HUD_H * 0.5f + 8, tb, 0.4f, RGBA(250, 210, 40, 220));
            }
            float cx = HUD_W * 0.5f, cy = HUD_H * 0.5f;
            rect(cx - 12, cy - 1, 7, 2, c); rect(cx + 5, cy - 1, 7, 2, c);
            rect(cx - 1, cy - 12, 2, 7, c); rect(cx - 1, cy + 5, 2, 7, c);
        } else rect(HUD_W * 0.5f - 2, HUD_H * 0.5f - 2, 4, 4, RGBA(255, 255, 255, 150));
    }
    if (touchHint > 0.0f && g.playerInCar() && !g.cadOpen && g.menu.id == MENU_NONE) {
        const char* tip = "Tap low on the screen to glance at the controls. Tap the screens to use them.";
        float tw = textWidth(tip, 0.42f);
        textShadow((HUD_W - tw) * 0.5f, 676, tip, 0.42f, RGBA(250, 205, 110, (int)(220 * touchHint)));
    }
    if (g.menu.id != MENU_NONE) drawMenu(g);
    endCanvas();
}

void Scene::drawMenu(const Game& g) {
    const Menu& m = g.menu;
    if (m.id == MENU_PAUSE) {
        rect(0, 0, HUD_W, HUD_H, RGBA(0, 0, 0, 160));
        float x = 140, y = 140;
        text(x, y, m.title, 0.9f, RGBA(255, 255, 255));
        char buf[96];
        snprintf(buf, sizeof(buf), "Score %d    Arrests %d    Tickets %d    Warnings %d    Mistakes %d",
                 g.score, g.arrests, g.citations, g.warnings, g.mistakes);
        text(x, y + 44, buf, 0.5f, RGBA(200, 205, 215));
        textWrapped(x, y + 72, g.objective, 0.5f, 900, 22, RGBA(240, 205, 110), 2);
        for (int i = 0; i < m.count; ++i) {
            const MenuItem& it = m.items[i];
            bool sel = i == m.selected;
            float ry = y + 116 + i * 30;
            if (sel) rect(x - 14, ry + 4, 6, 20, RGBA(240, 190, 50));
            text(x, ry, it.text, 0.5f, sel ? RGBA(255, 255, 255) : (it.enabled ? RGBA(200, 200, 200) : RGBA(130, 134, 140)));
        }
        return;
    }
    // Dialogue / radio choices: a compact list above the subtitles, no panel.
    float rowH = 27;
    float y = 600 - m.count * rowH;
    float x = 820;
    textShadow(x, y - 30, m.title, 0.5f, RGBA(240, 205, 110));
    for (int i = 0; i < m.count; ++i) {
        const MenuItem& it = m.items[i];
        bool sel = i == m.selected;
        float ry = y + i * rowH;
        if (sel) rect(x - 12, ry + 6, 5, 16, RGBA(240, 190, 50));
        textShadow(x, ry, it.text, 0.5f, sel ? RGBA(255, 255, 255) : (it.enabled ? RGBA(200, 200, 200, 230) : RGBA(130, 134, 140, 200)));
    }
}
