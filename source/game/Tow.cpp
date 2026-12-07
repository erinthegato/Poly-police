// Tow trucks: a flatbed from Hudson Towing comes for a wreck (your old car after a spare, or one you
// ask for on the radio), stops beside it, winches it up onto the bed and drives off with it.
#include "Game.h"
#include <stdio.h>
#include <string.h>

static const float BED_BACK = 1.1f;    // bed center behind the truck's center (model space +Z = back)
static const float BED_TOP = 1.14f;    // bed height above the road

int Game::towableNear(const Vec2& p) const {
    int best = -1;
    float bestD = 45.0f;
    for (int v = 0; v < MAX_VEHICLES; ++v) {
        const Vehicle& c = vehicles[v];
        if (!c.active || c.carriedBy >= 0 || c.driver >= 0 || c.fireTimer > 0.0f) continue;
        if (v == playerCar || isHeavyModel(c.model)) continue;
        if (!c.disabled() && c.flatTires == 0) continue;   // only cars that can't drive away
        float d = (c.pos - p).len();
        if (d < bestD) { bestD = d; best = v; }
    }
    return best;
}

bool Game::requestTow(int wreck) {
    if (towStage != 0 || wreck < 0 || !vehicles[wreck].active) return false;
    int t = dispatchUnit(MODEL_TOW, vehicles[wreck].pos);
    if (t < 0) return false;
    Vehicle& tr = vehicles[t];
    tr.color[0] = 232; tr.color[1] = 178; tr.color[2] = 28;   // Hudson Towing yellow
    snprintf(tr.plate, sizeof(tr.plate), "TOW-%02d", (int)(rng.next() % 60) + 10);
    tr.siren = SIREN_OFF;    // amber beacons only
    tr.lightsOn = true;
    ai[t].role = ROLE_CIVILIAN;   // not an emergency unit: it waits its turn at lights
    ai[t].mode = DRIVE_RESPOND;
    towTruck = t;
    towWreck = wreck;
    towStage = 1;
    towTimer = 0.0f;
    return true;
}

void Game::manageTow(float dt) {
    if (towStage == 0) return;
    if (towTruck < 0 || !vehicles[towTruck].active) { towStage = 0; towTruck = -1; return; }
    Vehicle& tr = vehicles[towTruck];
    AiDriver& d = ai[towTruck];
    towTimer += dt;
    if (towStage == 1) {
        if (towWreck < 0 || !vehicles[towWreck].active) { towStage = 3; d.mode = DRIVE_CRUISE; tr.lightsOn = false; return; }
        Vehicle& w = vehicles[towWreck];
        d.respondPos = w.pos;
        if (d.mode == DRIVE_RESPOND && (tr.pos - w.pos).len() < 16.0f) { d.mode = DRIVE_STOPPED; towTimer = 0.0f; }
        if (towTimer > 150.0f && d.mode == DRIVE_RESPOND) {   // stuck in traffic: it shows up anyway
            tr.pos = w.pos - w.forward() * 9.0f;
            tr.heading = w.heading;
            tr.vel = Vec2(0, 0);
            d.mode = DRIVE_STOPPED;
            towTimer = 0.0f;
        }
        if (d.mode == DRIVE_STOPPED && tr.speed() < 0.3f) {
            towStage = 2;
            towTimer = 0.0f;
            towFrom = w.pos;
            towFromHeading = w.heading;
            w.carriedBy = towTruck;
            w.vel = Vec2(0, 0);
            w.lightsOn = false; w.siren = SIREN_OFF;
            if ((tr.pos - playerPos()).len() < 80.0f) notice(1, "Hudson Towing: \"Got it from here, officer.\"");
        }
        return;
    }
    // Where the wreck sits on the bed
    Vec2 bed = tr.pos - tr.forward() * BED_BACK;
    if (towStage == 2) {
        if (towWreck < 0 || !vehicles[towWreck].active) { towStage = 3; return; }
        Vehicle& w = vehicles[towWreck];
        // Winched up: slides across to the truck, rises, turns to line up (6 s)
        float k = clampf(towTimer / 6.0f, 0.0f, 1.0f);
        float e = k * k * (3.0f - 2.0f * k);
        w.pos = towFrom + (bed - towFrom) * e;
        w.heading = wrapAngle(towFromHeading + wrapAngle(tr.heading - towFromHeading) * e);
        w.groundY = tr.groundY + BED_TOP * clampf(k * 1.6f, 0.0f, 1.0f);
        w.bodyPitch = -0.12f * sinf(e * PI);   // nose up as it climbs the ramp
        w.vel = Vec2(0, 0);
        if (k >= 1.0f) {
            towStage = 3;
            towTimer = 0.0f;
            d.mode = DRIVE_CRUISE;
            d.cruiseSpeed = SPEED_LIMIT - 1.0f;
            d.next = pickNextNode(towTruck, d.from, d.to);
            tr.lightsOn = false;
        }
        return;
    }
    // Leaving: the wreck rides on the bed; both go once out of sight
    if (towWreck >= 0 && vehicles[towWreck].active && vehicles[towWreck].carriedBy == towTruck) {
        Vehicle& w = vehicles[towWreck];
        w.pos = bed;
        w.heading = tr.heading;
        w.vel = tr.vel;
        w.groundY = tr.groundY + BED_TOP;
        w.bodyPitch = tr.bodyPitch; w.bodyRoll = tr.bodyRoll;
    }
    if ((tr.pos - playerPos()).len() > 220.0f || towTimer > 240.0f) despawnVehicle(towTruck);
}
