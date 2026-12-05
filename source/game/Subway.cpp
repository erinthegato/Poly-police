// The subway: trains running through the stations, commuters on the platforms, and getting
// people (the partner, prisoners) up and down the stairs.
#include "Game.h"
#include <stdio.h>

static const float TRAIN_HALF = 23.5f;   // three cars of 15.5 m
static const float TUNNEL_RUN = 95.0f;   // where trains appear / disappear in the tunnel

float Game::pedGround(const Ped& p) const {
    float h;
    if (p.underground || world.inStair(p.pos, &h)) return world.undergroundHeight(p.pos);
    return world.groundHeight(p.pos) + (world.onRoad(p.pos) ? 0.0f : 0.15f);
}

void Game::describeAt(const Vec2& p, bool underground, char* out, int outSize) const {
    int st = underground ? world.stationAt(p, 3.0f) : -1;
    if (st >= 0) { snprintf(out, outSize, "%s station", world.stations[st].name); return; }
    world.describeLocation(p, out, outSize);
}

// The way toward 'goal' for someone who may be on the other level: to the stairs first.
Vec2 Game::levelRoute(const Ped& p, const Vec2& goal, bool goalUnderground) const {
    float h;
    int st = -1, stair = -1;
    bool inS = world.inStair(p.pos, &h, &st, &stair);
    if (!inS && p.underground == goalUnderground) return goal;
    if (!inS) {
        // the stairway nearest to whichever end of the trip is underground
        Vec2 ref = goalUnderground ? goal : p.pos;
        float best = 1e30f;
        for (int s = 0; s < world.stationCount; ++s)
            for (int i = 0; i < 2; ++i) {
                float d = (world.stairTop(s, i) - ref).lenSq();
                if (d < best) { best = d; st = s; stair = i; }
            }
        if (st < 0) return goal;
    }
    Vec2 t = world.stairTop(st, stair), d = world.stairDir(st, stair);
    Vec2 bottom = t + d * World::STAIR_LEN;
    if (inS) {
        // on the stairs: keep going the way you need
        bool down = goalUnderground;
        if (p.underground == goalUnderground && !inS) return goal;
        return down ? bottom + d * 1.5f : t - d * 1.5f;
    }
    // Line up with the stairway first (the railings / walls block the sides), then step in.
    float lateral = absf(p.pos.x - t.x);
    if (goalUnderground) {   // street -> platform
        float along = (p.pos - t).dot(d);
        if (lateral < World::STAIR_HALF * 0.7f && along > -2.2f) return t + d * 1.0f;
        return t - d * 1.2f;
    }
    float back = (p.pos - bottom).dot(d);   // platform -> street: how far out in front of the bottom step
    if (lateral < World::STAIR_HALF * 0.7f && back < 2.2f) return bottom - d * 1.0f;
    return bottom + d * 1.2f;
}

void Game::updateSubway(float dt) {
    // ---- Trains: in from the tunnel, stop, doors open, out the other side, alternating tracks
    for (int i = 0; i < world.stationCount; ++i) {
        Train& t = trains[i];
        const float hallHalf = (world.stations[i].z1 - world.stations[i].z0) * 0.5f;
        (void)hallHalf;
        switch (t.phase) {
        case 0:   // nothing in the station
            t.timer -= dt;
            if (t.timer <= 0.0f) { t.phase = 1; t.pos = -TUNNEL_RUN; t.speed = 16.0f; }
            break;
        case 1: { // pulling in: brake to stop with the train centered on the platform
            float left = -t.pos;
            t.speed = minf(16.0f, sqrtf(maxf(0.0f, 2.0f * 1.3f * left)) + 0.3f);
            t.pos += t.speed * dt;
            if (t.pos >= 0.0f) { t.pos = 0.0f; t.speed = 0.0f; t.phase = 2; t.timer = 0.0f; }
            break;
        }
        case 2:   // in the station
            t.timer += dt;
            t.doorsOpen = t.timer > 1.2f && t.timer < 11.0f;
            if (t.timer > 12.5f) { t.phase = 3; t.doorsOpen = false; }
            break;
        case 3:   // pulling out
            t.speed = minf(16.0f, t.speed + 1.1f * dt);
            t.pos += t.speed * dt;
            if (t.pos > TUNNEL_RUN) { t.phase = 0; t.timer = rng.range(18.0f, 32.0f); t.track ^= 1; t.speed = 0.0f; }
            break;
        }
    }

    // ---- Which station the officer is in
    Ped& me = peds[playerPed];
    int now = me.underground ? world.stationAt(me.pos, 3.0f) : -1;
    if (now != playerStation) {
        if (now >= 0) notice(0, "%s station", world.stations[now].name);
        playerStation = now;
    }

    // ---- Commuters: only while the officer is down there
    int count = 0;
    for (int i = 0; i < MAX_PEDS; ++i) {
        Ped& p = peds[i];
        if (!p.active || p.state != PED_COMMUTER) continue;
        if (playerStation < 0 && p.underground) { p.active = false; continue; }
        count++;
    }
    if (playerStation >= 0) {
        const SubwayStation& s = world.stations[playerStation];
        const Train& t = trains[playerStation];
        // A busker by the west stairs, playing for tips
        bool busker = false;
        for (int i = 0; i < MAX_PEDS; ++i)
            if (peds[i].active && peds[i].state == PED_COMMUTER && peds[i].pathKind == 3) busker = true;
        if (!busker) {
            Vec2 spot(s.x - World::HALL_HALF + 1.2f, s.z0 + 17.0f);
            int k = spawnPed(spot, PI * 0.5f, 0.05f);
            if (k >= 0) {
                Ped& c = peds[k];
                c.underground = true; c.ambient = true; c.state = PED_COMMUTER; c.pathKind = 3;
                c.target = spot; c.danger = Vec2(s.x, spot.z); c.walkSpeed = 1.0f;
                if (c.outfit == OUTFIT_SUIT) c.outfit = OUTFIT_HOODIE;
            }
        }
        // Keep people waiting: standing near the edge, or sitting on the benches
        if (count < 10 && rng.chance(dt * 1.0f)) {
            float side = rng.chance(0.5f) ? -1.0f : 1.0f;
            Vec2 spot(s.x + side * rng.range(World::PLATFORM_EDGE + 1.2f, World::HALL_HALF - 1.6f), rng.range(s.z0 + 14.0f, s.z1 - 14.0f));
            uint8_t pose = 0;
            if (rng.chance(0.35f)) {
                // a free seat on one of this side's benches
                int bench = rng.rangeInt(0, 1), seat = rng.rangeInt(0, 2);
                Vec2 seatPos(s.x + side * (World::HALL_HALF - 0.42f), s.z0 + (s.z1 - s.z0) * (0.38f + 0.24f * bench) + (seat - 1) * 0.75f);
                bool taken = false;
                for (int i = 0; i < MAX_PEDS; ++i)
                    if (peds[i].active && peds[i].state == PED_COMMUTER && (peds[i].pos - seatPos).len() < 0.5f) taken = true;
                if (!taken) { spot = seatPos; pose = 1; }
            }
            int k = spawnPed(spot, side < 0 ? PI * 0.5f : -PI * 0.5f, 0.1f);
            if (k >= 0) {
                Ped& c = peds[k];
                c.underground = true;
                c.ambient = true;
                c.state = PED_COMMUTER;
                c.pathKind = 0;
                c.pose = pose;
                c.target = spot;
                c.danger = Vec2(s.x, spot.z);   // looks toward the tracks
                c.walkSpeed = 1.3f;
            }
        }
        // Doors open: people on that side board, a couple get off and head for the stairs
        float trackSide = t.track == 0 ? -1.0f : 1.0f;
        float dirZ = t.track == 0 ? 1.0f : -1.0f;
        float midZ = (s.z0 + s.z1) * 0.5f;
        static bool wasOpen[World::MAX_STATIONS];
        bool justOpened = t.doorsOpen && !wasOpen[playerStation];
        wasOpen[playerStation] = t.doorsOpen;
        if (justOpened) {
            int off = rng.rangeInt(2, 4);
            for (int n = 0; n < off; ++n) {
                float doorZ = midZ + dirZ * ((n % 3 - 1) * 15.5f + (n < 3 ? 3.8f : -3.8f));
                Vec2 door(s.x + trackSide * (World::PLATFORM_EDGE + 0.4f), doorZ);
                int k = spawnPed(door, trackSide < 0 ? -PI * 0.5f : PI * 0.5f, 0.1f);
                if (k < 0) continue;
                Ped& c = peds[k];
                c.underground = true;
                c.ambient = true;
                c.state = PED_COMMUTER;
                c.pathKind = 2;   // leaving
                c.walkSpeed = rng.range(1.3f, 1.6f);
            }
        }
        for (int i = 0; i < MAX_PEDS; ++i) {
            Ped& c = peds[i];
            if (!c.active || c.state != PED_COMMUTER || c.pathKind != 0 || !t.doorsOpen) continue;
            if (c.pose == 1 && (i & 1)) continue;   // some benchers wait for the next one
            c.pose = 0;
            if ((c.pos.x - s.x) * trackSide <= 0.0f || world.stationAt(c.pos) != playerStation) continue;
            c.pathKind = 1;   // boarding
            float best = 1e9f;
            for (int car = -1; car <= 1; ++car)
                for (int dd = -1; dd <= 1; dd += 2) {
                    float dz = midZ + car * 15.5f + dd * 3.8f;
                    if (absf(dz - c.pos.z) < best) { best = absf(dz - c.pos.z); c.target = Vec2(s.x + trackSide * (World::PLATFORM_EDGE + 0.3f), dz); }
                }
            c.walkSpeed = 1.5f;
        }
    }
}
