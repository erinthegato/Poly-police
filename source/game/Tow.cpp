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
    // A rolled car at a crash scene: dispatch sends Hudson Towing without being asked
    if (pendingTowWreck >= 0) {
        pendingTowTimer -= dt;
        if (!vehicles[pendingTowWreck].active) pendingTowWreck = -1;
        else if (pendingTowTimer <= 0.0f && towStage == 0) {
            if (requestTow(pendingTowWreck)) {
                events.radioChirps++;
                notice(1, "Dispatch: Units at the rollover, Hudson Towing is on the way for the car on its roof.");
                addCadLog(0, "Tow dispatched for the rollover, plate %s", vehicles[pendingTowWreck].plate);
            }
            pendingTowWreck = -1;
        }
    }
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
        // The bed tips into a ramp (1.5 s), the wreck is winched across and up it (5 s), the bed levels (1.5 s)
        towTilt = clampf(minf(towTimer / 1.5f, (8.0f - towTimer) / 1.5f), 0.0f, 1.0f);
        float k = clampf((towTimer - 1.5f) / 5.0f, 0.0f, 1.0f);
        float e = k * k * (3.0f - 2.0f * k);
        float te = towTilt * towTilt * (3.0f - 2.0f * towTilt);
        Vec2 ramp = tr.pos - tr.forward() * (BED_BACK + 1.4f * te);   // the bed slid back with the tilt
        w.pos = towFrom + (ramp - towFrom) * e;
        w.heading = wrapAngle(towFromHeading + wrapAngle(tr.heading - towFromHeading) * e);
        w.groundY = tr.groundY + (BED_TOP - 0.55f * towTilt) * clampf(k * 1.4f, 0.0f, 1.0f);
        w.bodyPitch = -0.17f * towTilt * clampf(k * 3.0f, 0.0f, 1.0f);   // nose up on the ramp
        w.vel = Vec2(0, 0);
        if (towTimer >= 8.0f) {
            // Into the impound log: it'll be parked at the yard in Northport
            Towed t;
            t.model = w.model;
            memcpy(t.color, w.color, 3);
            memcpy(t.plate, w.plate, sizeof(t.plate));
            t.plate[sizeof(t.plate) - 1] = 0;
            for (int k = 0; k < 4; ++k) t.dent[k] = w.dent[k];
            t.wreck = w.disabled();
            for (int k = TOWED_LOG - 1; k > 0; --k) towed[k] = towed[k - 1];
            towed[0] = t;
            if (towedCount < TOWED_LOG) towedCount++;
            towTilt = 0.0f;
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

// ================================================================== the impound yard
// When you come near: the towed cars (yours and the ones you had hauled) in the first slots, the rest
// with impounded cars waiting for their owners; a clerk at the trailer who reads you the log.
void Game::manageYard(float dt) {
    (void)dt;
    const World::Yard& Y = world.yard;
    if (!Y.valid) return;
    Vec2 mid((Y.x0 + Y.x1) * 0.5f, (Y.z0 + Y.z1) * 0.5f);
    float d = (playerPos() - mid).len();
    if (d > 200.0f) {
        for (int k = 0; k < 8; ++k) if (yardCar[k] >= 0) { int v = yardCar[k]; yardCar[k] = -1; despawnVehicle(v); }
        if (yardClerk >= 0) { peds[yardClerk].active = false; yardClerk = -1; }
        if (yardOwner >= 0 && yardOwnerStage < 4 && yardOwner != custodyPed && yardOwner != stopPed) peds[yardOwner].active = false;
        yardOwner = -1; yardOwnerStage = 0; yardReleased = 0;
        return;
    }
    if (d < 150.0f) {
        Rng r(4711);   // the same cars each visit
        static const int MODELS[6] = {MODEL_SEDAN, MODEL_COUPE, MODEL_SUV, MODEL_COMPACT, MODEL_PICKUP, MODEL_TAXI};

        for (int k = 0; k < 8; ++k) {
            int m = MODELS[r.next() % 6];
            uint8_t c[3];
            civilianPaint(r.next(), c);
            float jitter = r.range(-0.15f, 0.15f);
            if (yardCar[k] >= 0 || (yardReleased & (1 << k))) continue;
            bool taken = false;
            for (int v = 0; v < MAX_VEHICLES; ++v) if (vehicles[v].active && (vehicles[v].pos - Y.slot[k]).len() < 2.5f) taken = true;
            if (taken) continue;
            int v = -1;
            for (int i = 0; i < MAX_VEHICLES; ++i) if (!vehicles[i].active) { v = i; break; }
            if (v < 0) break;
            Vehicle& car = vehicles[v];
            float h = (k < 4 ? 0.0f : PI) + jitter;   // noses toward the aisle
            if (k < towedCount) {
                const Towed& t = towed[k];
                car.reset(t.model, Y.slot[k], h);
                memcpy(car.color, t.color, 3);
                memcpy(car.plate, t.plate, sizeof(t.plate));
                for (int q = 0; q < 4; ++q) car.dent[q] = t.dent[q];
                if (t.wreck) car.health = 0.0f;
            } else {
                car.reset(m, Y.slot[k], h);
                car.color[0] = c[0]; car.color[1] = c[1]; car.color[2] = c[2];
                makePlate(car.plate);
                if (m == MODEL_TAXI) { car.color[0] = 240; car.color[1] = 190; car.color[2] = 20; }
            }
            ai[v].mode = DRIVE_PARKED;
            ai[v].role = ROLE_CIVILIAN;
            ai[v].order = ORD_NONE;
            yardCar[k] = v;
        }
        if (yardClerk < 0) {
            int c = spawnPed(Y.clerk, 0.0f, 0.0f);
            if (c >= 0) {
                Ped& p = peds[c];
                p.state = PED_STAFF;
                p.target = Y.clerk;
                p.homeHeading = p.heading = 0.0f;
                p.outfit = OUTFIT_JACKET;
                p.shirt[0] = 232; p.shirt[1] = 178; p.shirt[2] = 28;   // a Hudson Towing jacket
                yardClerk = c;
            }
        }
    }
    manageYardOwner(dt);
    if (yardClerk >= 0 && !playerInCar() && menu.id == MENU_NONE && !prompt[0] && (peds[playerPed].pos - peds[yardClerk].pos).len() < 2.2f) {
        snprintf(prompt, sizeof(prompt), "Cross: Talk to the impound clerk");
        if (pressed(&Input::cross)) {
            inputEaten = true;
            if (towedCount == 0) say("Clerk: \"Nothing in from your precinct this week. Just the usual: abandoned, unpaid, stolen.\"");
            else {
                char line[160];
                int n = snprintf(line, sizeof(line), "Clerk: \"From you guys: ");
                for (int k = 0; k < towedCount && n < (int)sizeof(line) - 30; ++k)
                    n += snprintf(line + n, sizeof(line) - n, "%s%s (%s)", k ? ", " : "", towed[k].plate, modelName(towed[k].model));
                snprintf(line + n, sizeof(line) - n, ". First row by the gate.\"");
                say("%s", line);
            }
        }
    }
}

// An owner collecting a car: 1 walking in through the gate, 2 at the clerk with the papers,
// 3 walking to the car, 4 driving out through the gate (then they're just traffic).
void Game::manageYardOwner(float dt) {
    const World::Yard& Y = world.yard;
    Vec2 mid((Y.x0 + Y.x1) * 0.5f, (Y.z0 + Y.z1) * 0.5f);
    float gx = (Y.gate0 + Y.gate1) * 0.5f;
    Vec2 gateOut(gx, Y.z0 - 2.0f), gateIn(gx, Y.z0 + 2.5f), atClerk = Y.clerk + Vec2(0.0f, -1.3f);
    if (yardOwner >= 0 && !peds[yardOwner].active) { yardOwner = -1; yardOwnerStage = 0; }
    if (yardOwnerStage == 0) {
        yardOwnerTimer -= dt;
        if (yardOwnerTimer > 0.0f || (playerPos() - mid).len() > 110.0f) return;
        yardOwnerTimer = rng.range(80.0f, 150.0f);
        // Pick an impounded car (not one of yours)
        int slot = -1;
        for (int k = 7; k >= towedCount; --k) if (yardCar[k] >= 0 && vehicles[yardCar[k]].driver < 0 && !vehicles[yardCar[k]].disabled()) { slot = k; break; }
        if (slot < 0) return;
        int p = spawnPed(gateOut + Vec2(-4.0f, -0.5f), 0.0f, 0.4f);
        if (p < 0) return;
        Ped& o = peds[p];
        o.state = PED_GOTO;
        o.target = gateOut;
        o.homeCar = yardCar[slot];
        yardOwner = p; yardOwnerSlot = slot; yardOwnerStage = 1;
        yardOwnerBad = rng.chance(0.22f);
        yardOwnerChecked = false;
        if (yardOwnerBad) { o.profile.warrant = WARRANT_FELONY; o.profile.attitude = ATT_NERVOUS; o.profile.fleeChance = 0.45f; }
        else { o.profile.warrant = WARRANT_NONE; o.profile.fleeChance = 0.0f; }
        return;
    }
    Ped& o = peds[yardOwner];
    if (yardOwnerStage == 1) {
        if ((o.pos - o.target).len() < 0.5f) {
            if ((o.target - gateOut).len() < 0.1f) o.target = gateIn;
            else if ((o.target - gateIn).len() < 0.1f) o.target = atClerk;
            else { yardOwnerStage = 2; yardOwnerTimer = 14.0f; o.state = PED_STANDING; o.heading = dirHeading(Y.clerk - o.pos); }
        }
        return;
    }
    if (yardOwnerStage == 2) {
        // At the window: the officer can check the papers; otherwise the clerk signs them out
        if (o.state != PED_STANDING) { yardOwnerStage = 5; return; }   // ran, or you took over
        yardOwnerTimer -= dt;
        bool near = !playerInCar() && (peds[playerPed].pos - o.pos).len() < 2.4f;
        if (near && menu.id == MENU_NONE && !prompt[0] && !yardOwnerChecked) {
            snprintf(prompt, sizeof(prompt), "Cross: Check the owner's release papers");
            if (pressed(&Input::cross)) {
                inputEaten = true;
                yardOwnerChecked = true;
                const Vehicle& car = vehicles[o.homeCar];
                if (yardOwnerBad) {
                    say("Clerk: \"Officer, the registration on these doesn't match plate %s. Somebody's been busy with a printer.\"", car.plate);
                    notice(1, "Forged release papers. Run the man's ID (talk to him) and decide.");
                    stopPed = yardOwner; stopVehicle = -1; stopStage = STOP_STOPPED;
                    o.profile.idChecked = false;
                    yardOwnerStage = 5;
                    score += 10;
                    return;
                }
                say("Owner: \"Here's the registration and the release form. Two hundred bucks to get my own car back...\"");
                notice(2, "Papers check out (+5). He's free to go.");
                score += 5;
                yardOwnerTimer = 0.0f;
            }
        }
        if (yardOwnerTimer <= 0.0f && !(near && !yardOwnerChecked && yardOwnerBad)) {
            yardOwnerStage = 3;
            yardOwnerStep = 0;
            o.state = PED_GOTO;
        }
        return;
    }
    if (yardOwnerStage == 3) {
        int v = o.homeCar;
        if (v < 0 || !vehicles[v].active) { yardOwnerStage = 5; return; }
        // Down the middle aisle between the rows, then across to the driver's door (not through cars)
        if (o.state == PED_GOTO) {
            float aisleZ = (Y.slot[0].z + Y.slot[4].z) * 0.5f;
            Vec2 pts[2] = {Vec2(Y.x0 + 12.0f, aisleZ), Vec2(vehicles[v].pos.x, aisleZ)};
            if (yardOwnerStep < 2) {
                o.target = pts[yardOwnerStep];
                if ((o.pos - o.target).len() < 0.6f) yardOwnerStep++;
                return;
            }
            o.state = PED_WALK_TO_CAR;
        }
        if (vehicles[v].driver == yardOwner) {
            // Out through the gate and into the eastbound lane
            AiDriver& a = ai[v];
            a = AiDriver();
            a.mode = DRIVE_LOT;
            float laneZ = Y.z0 - World::ROAD_HALF - World::SIDEWALK + World::LANE_OFFSET;   // the street in front
            a.lotPath[0] = Vec2(gx, (Y.z0 + Y.z1) * 0.5f);
            a.lotPath[1] = gateIn;
            a.lotPath[2] = Vec2(gx, laneZ + 1.0f);
            a.lotPath[3] = Vec2(gx + 9.0f, laneZ);
            a.lotCount = 4; a.lotStep = 0; a.lotExit = true;
            int s = (int)floorf((laneZ) / World::STREET_SPACING + 0.5f), aa = World::RIVER_COL + 2;
            a.exitFrom = Node{aa, s}; a.exitTo = Node{aa + 1, s};
            for (int k = 0; k < 8; ++k) if (yardCar[k] == v) { yardCar[k] = -1; yardReleased |= (uint8_t)(1 << k); }
            yardOwnerStage = 4;
        }
        return;
    }
    if (yardOwnerStage == 4 || yardOwnerStage == 5) { yardOwner = -1; yardOwnerStage = 0; }
}
