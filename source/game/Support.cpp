// Air support (the Air 3 helicopter) and the K-9 unit.
#include "Game.h"
#include <stdio.h>
#include <string.h>

Vec2 Game::suspectPos() const {
    if (pursuit && pursuitVehicle >= 0) return vehicles[pursuitVehicle].pos;
    if (pursuit && pursuitPed >= 0) return peds[pursuitPed].pos;
    return playerPos();
}

static bool darkOut(float minutes) {
    float h = fmodf(minutes / 60.0f, 24.0f);
    return h < 6.3f || h > 19.2f;
}

// ---------------------------------------------------------------- Air 3
void Game::requestAir() {
    if (airState != AIR_NONE) return;
    airState = AIR_INBOUND;
    Vec2 s = suspectPos();
    float a = rng.range(0.0f, TWO_PI);
    Vec2 from = s + Vec2(cosf(a), sinf(a)) * 650.0f;
    airPos = Vec3(from.x, 150.0f, from.z);
    airVel = Vec2(0, 0);
    airHeading = dirHeading(s - from);
    airTimer = 0.0f;
    airOrbit = a;
    airAim = s;
    airHasEyes = false;
    airLinger = 0.0f;
    events.radioChirps++;
    notice(1, "Air 3: Copy, Unit 27. Inbound, about fifteen seconds out.");
    voiceRadio(VO_AIR_INBOUND);
    addCadLog(1, "#%d Air 3 requested", incidentNumber);
}

void Game::updateAirSupport(float dt) {
    airHasEyes = false;
    if (airState == AIR_NONE) return;
    airTimer += dt;
    Vec2 target = suspectPos();
    Vec2 here(airPos.x, airPos.z);
    Vec2 want;
    float topSpeed, altitude;
    if (airState == AIR_LEAVING) {
        Vec2 away = (here - playerPos());
        want = here + (away.lenSq() > 1.0f ? away.normalized() : Vec2(1, 0)) * 200.0f;
        topSpeed = 55.0f;
        altitude = 170.0f;
        if (airTimer > 30.0f) { airState = AIR_NONE; return; }
    } else {
        // Circle the suspect at 70 m, low enough to light them up
        airOrbit += dt * 0.16f;
        want = target + Vec2(cosf(airOrbit), sinf(airOrbit)) * 70.0f;
        topSpeed = airState == AIR_INBOUND ? 62.0f : 34.0f;
        altitude = 110.0f;
    }
    Vec2 to = want - here;
    float dist = to.len();
    Vec2 desired = dist > 0.1f ? to * (minf(topSpeed, dist * 0.6f) / dist) : Vec2(0, 0);
    airVel = airVel + (desired - airVel) * minf(1.0f, dt * 0.8f);
    here = here + airVel * dt;
    airPos = Vec3(here.x, airPos.y + (altitude - airPos.y) * minf(1.0f, dt * 0.5f), here.z);
    if (airVel.len() > 2.0f) airHeading = wrapAngle(airHeading + wrapAngle(dirHeading(airVel) - airHeading) * minf(1.0f, dt * 1.5f));
    else airHeading = wrapAngle(airHeading + wrapAngle(dirHeading(target - here) - airHeading) * minf(1.0f, dt * 1.0f));

    float overhead = (target - here).len();
    if (airState == AIR_INBOUND && overhead < 160.0f) {
        airState = AIR_ON_SCENE;
        notice(1, "Air 3: Eyes on the suspect. We'll call it from up here.");
        voiceRadio(VO_AIR_EYES);
    }
    if (airState == AIR_ON_SCENE) {
        airHasEyes = pursuit && overhead < 220.0f;
        airAim = airAim + (target - airAim) * minf(1.0f, dt * 3.0f);
        if (airHasEyes) {
            hasWaypoint = true;    // the map shows the suspect live
            waypoint = target;
            if (pursuitVehicle >= 0) ai[pursuitVehicle].hideTimer = 0.0f;
            if (fmodf(airTimer, 9.0f) < dt) {
                char where[64];
                describeAt(target, pursuitPed >= 0 && peds[pursuitPed].underground, where, sizeof(where));
                notice(1, "Air 3: Suspect at %s.", where);
            }
        }
        // Pursuit over: hang around for a bit, then head home
        airLinger = pursuit ? 0.0f : airLinger + dt;
        if (airLinger > 20.0f) {
            airState = AIR_LEAVING;
            airTimer = 0.0f;
            notice(1, "Air 3: Clearing the area. Good work down there.");
            voiceRadio(VO_AIR_CLEAR);
        }
    }
    if (airState == AIR_INBOUND && !pursuit) {
        airLinger += dt;
        if (airLinger > 20.0f) { airState = AIR_LEAVING; airTimer = 0.0f; }
    }
    airSpotlight = darkOut(gameMinutesF()) && airState != AIR_LEAVING;
}

// ---------------------------------------------------------------- K-9
void Game::requestK9() {
    if (k9State != K9_NONE) return;
    Vec2 scene = (stopStage == STOP_STOPPED && stopVehicle >= 0) ? vehicles[stopVehicle].pos : suspectPos();
    int v = -1;
    for (int tries = 0; tries < 12 && v < 0; ++tries) {
        Node from, to;
        if (!world.randomNodeNear(rng, scene, 160.0f, 320.0f, &from, &to)) continue;
        v = spawnVehicle(MODEL_POLICE_SUV, from, to, 12.0f, 0.0f, true);
    }
    if (v < 0) { notice(1, "Dispatch: No K-9 available right now."); return; }
    Vehicle& car = vehicles[v];
    strcpy(car.plate, "K9-27");
    car.color[0] = 40; car.color[1] = 46; car.color[2] = 58;   // K-9 units run in dark blue
    car.lightsOn = true;
    car.siren = SIREN_OFF;
    AiDriver& d = ai[v];
    d.mode = DRIVE_RESPOND;
    d.role = ROLE_K9;
    d.respondPos = scene;
    d.redRunner = false;
    d.next = pickNextNode(v, d.from, d.to);
    makeCop(peds[car.driver]);
    snprintf(peds[car.driver].profile.firstName, sizeof(peds[car.driver].profile.firstName), "%s", "Okafor");
    int dog = spawnPed(car.pos, car.heading, 0.0f);
    if (dog < 0) { despawnVehicle(v); notice(1, "Dispatch: No K-9 available right now."); return; }
    Ped& g = peds[dog];
    g.isDog = true;
    g.isCop = true;
    g.vehicle = v;
    g.state = PED_IN_VEHICLE;
    g.height = 1.0f;
    snprintf(g.profile.firstName, sizeof(g.profile.firstName), "%s", "Rex");
    car.rearPassenger = dog;
    k9Car = v;
    k9Handler = car.driver;
    k9Dog = dog;
    k9State = K9_ENROUTE;
    k9Timer = 0.0f;
    k9Target = (stopStage == STOP_STOPPED && stopVehicle >= 0) ? stopVehicle : -1;
    events.radioChirps++;
    notice(1, "K-9 12: Unit 27, me and Rex are on the way.");
    voiceRadio(VO_K9_ENROUTE);
    addCadLog(1, "#%d K-9 requested", incidentNumber);
}

void Game::updateK9(float dt) {
    if (k9State == K9_NONE) return;
    if (k9Car < 0 || !vehicles[k9Car].active || k9Dog < 0 || !peds[k9Dog].active || k9Handler < 0 || !peds[k9Handler].active) {
        if (k9Dog >= 0 && peds[k9Dog].active && peds[k9Dog].vehicle < 0) peds[k9Dog].active = false;
        if (k9Handler >= 0 && peds[k9Handler].active && peds[k9Handler].vehicle < 0) peds[k9Handler].active = false;
        k9State = K9_NONE; k9Car = k9Dog = k9Handler = -1;
        return;
    }
    k9Timer += dt;
    Vehicle& car = vehicles[k9Car];
    Ped& dog = peds[k9Dog];
    Ped& h = peds[k9Handler];
    bool chase = pursuit && pursuitPed >= 0 && peds[pursuitPed].state == PED_FLEEING;
    // (k9Target is a car while sniffing, but the runner's ped index during a chase or a guard)
    bool carTarget = k9State != K9_CHASE && k9State != K9_GUARD && k9Target >= 0 && k9Target < MAX_VEHICLES;
    Vec2 scene = chase ? peds[pursuitPed].pos : (carTarget && vehicles[k9Target].active ? vehicles[k9Target].pos : playerPos());

    if (k9State == K9_ENROUTE) {
        ai[k9Car].respondPos = scene;
        bool there = (car.pos - scene).len() < (chase ? 45.0f : 26.0f);
        if (there && ai[k9Car].mode == DRIVE_RESPOND) ai[k9Car].mode = DRIVE_STOPPED;
        if (k9Timer > 90.0f && !there) {   // couldn't get there: drop them off near the officer
            car.pos = playerPos() + Vec2(12.0f, 0.0f);
            car.vel = Vec2(0, 0);
            ai[k9Car].mode = DRIVE_STOPPED;
        }
        if (ai[k9Car].mode != DRIVE_STOPPED || car.speed() > 1.0f) return;
        // Out of the car: the handler, then the dog from the back
        exitVehicle(k9Handler);
        exitVehicle(k9Dog);
        dog.pos = car.rearDoorPos();
        h.state = dog.state = PED_UNIT;
        h.target = h.pos; dog.target = dog.pos;
        events.doorSlams++;
        k9Timer = 0.0f;
        k9Corner = 0;
        if (chase) {
            k9State = K9_CHASE;
            k9Target = pursuitPed;
            say("K-9 handler: \"Police K-9! Stop or I'll send the dog!\"");
            voice(VO_K9_WARN, h.pos);
        } else if (k9Target >= 0) {
            k9State = K9_SNIFF;
            say("K-9 handler: \"Alright Rex, let's see what we've got. Such!\"");
        } else {
            k9State = K9_RETURN;
        }
        return;
    }
    if (k9State == K9_CHASE) {
        if (k9Target < 0 || !peds[k9Target].active || peds[k9Target].state != PED_FLEEING) {
            k9State = (k9Target >= 0 && peds[k9Target].active && peds[k9Target].state == PED_TACKLED) ? K9_GUARD : K9_RETURN;
            return;
        }
        Ped& s = peds[k9Target];
        dog.target = s.pos + s.vel * 0.3f;
        dog.walkSpeed = 9.5f;            // faster than anyone can run
        dog.danger = s.pos;
        h.target = s.pos; h.walkSpeed = 5.0f; h.danger = s.pos;
        if ((s.pos - dog.pos).len() < 1.3f) {
            s.state = PED_TACKLED;
            s.stateTimer = 0.0f;
            s.vel = Vec2(0, 0);
            s.resisted = true;
            events.tackles++;
            say("K-9 handler: \"Good boy! He's down, he's down!\"");
            voice(VO_K9_GOOD, h.pos);
            notice(2, "Rex has the suspect. Hold Square to handcuff.");
            score += 25;
            k9State = K9_GUARD;
            k9Timer = 0.0f;
        }
        return;
    }
    if (k9State == K9_GUARD) {
        // Hold the suspect until the cuffs are on
        Ped& s = peds[k9Target];
        dog.target = s.pos + Vec2(0.9f, 0.4f);
        dog.walkSpeed = 2.0f;
        dog.danger = s.pos;
        h.target = s.pos + Vec2(-2.0f, 1.0f); h.walkSpeed = 2.0f; h.danger = s.pos;
        if (s.state == PED_TACKLED) s.stateTimer = minf(s.stateTimer, 0.5f);   // doesn't get up with a dog on him
        if (!s.active || s.state == PED_CUFFED || s.state == PED_IN_CUSTODY) { k9State = K9_RETURN; k9Timer = 0.0f; say("K-9 handler: \"Aus! Good job, Rex.\""); }
        return;
    }
    if (k9State == K9_SNIFF) {
        if (k9Target < 0 || !vehicles[k9Target].active) { k9State = K9_RETURN; return; }
        const Vehicle& sv = vehicles[k9Target];
        // Walk the dog around the car: front corners, back corners, then the trunk
        float hl = sv.spec().length * 0.5f + 0.9f, hw = sv.spec().width * 0.5f + 0.8f;
        Vec2 corners[5] = {sv.pos + sv.forward() * hl + sv.right() * hw, sv.pos + sv.forward() * hl - sv.right() * hw,
                           sv.pos - sv.forward() * hl - sv.right() * hw, sv.pos - sv.forward() * hl + sv.right() * hw,
                           sv.pos - sv.forward() * hl};
        dog.target = corners[k9Corner];
        dog.walkSpeed = 1.9f;
        dog.danger = sv.pos;
        h.target = dog.pos + (h.pos - dog.pos).normalized() * 1.6f;
        h.walkSpeed = 2.2f;
        h.danger = dog.pos;
        if ((dog.pos - dog.target).len() < 0.7f) {
            if (k9Timer > 1.6f) { k9Corner++; k9Timer = 0.0f; }
        } else k9Timer = 0.0f;
        if (k9Corner >= 5) {
            int drv = sv.driver >= 0 ? sv.driver : (stopPed >= 0 ? stopPed : -1);
            if (drv < 0) for (int i = 0; i < MAX_PEDS; ++i) if (peds[i].active && peds[i].homeCar == k9Target && !peds[i].isCop) { drv = i; break; }
            bool drugs = drv >= 0 && peds[drv].profile.contraband == ITEM_DRUGS;
            int pas = sv.passenger;
            if (pas >= 0 && peds[pas].profile.contraband == ITEM_DRUGS) drugs = true;
            if (drugs) {
                dog.pose = 1;   // sits: a passive alert
                say("K-9 handler: \"He's alerting on the trunk. That's probable cause.\"");
                voice(VO_K9_ALERT, h.pos);
                Profile& pr = peds[drv >= 0 ? drv : pas].profile;
                pr.dogAlert = true;
                pr.searched = true;
                notice(3, "K-9 alert! The search turns up %s.", contrabandText(ITEM_DRUGS));
                if (drv >= 0) { peds[drv].profile.dogAlert = true; if (peds[drv].profile.contraband == ITEM_DRUGS) peds[drv].profile.searched = true; }
                score += 15;
            } else {
                say("K-9 handler: \"Nothing. Rex isn't interested in this one.\"");
                notice(2, "K-9: no alert on the car.");
            }
            k9State = K9_RETURN;
            k9Timer = 0.0f;
        }
        return;
    }
    if (k9State == K9_RETURN) {
        // Back to the K-9 car and on with the shift
        if (k9Timer > 2.5f) dog.pose = 0;
        Vec2 dd = car.rearDoorPos(), hd = car.driverDoorPos();
        dog.target = dd; dog.walkSpeed = 2.4f; dog.danger = dd;
        h.target = hd; h.walkSpeed = 1.8f; h.danger = hd;
        if (k9Timer < 2.5f) return;
        bool dogIn = dog.vehicle >= 0, handlerIn = h.vehicle >= 0;
        if (!dogIn && (dog.pos - dd).len() < 1.6f) { dog.vehicle = k9Car; dog.state = PED_IN_VEHICLE; car.rearPassenger = k9Dog; dogIn = true; }
        if (!handlerIn && dogIn && (h.pos - hd).len() < 1.6f) { enterVehicleAsDriver(k9Handler, k9Car); handlerIn = true; events.doorSlams++; }
        if (k9Timer > 40.0f && !(dogIn && handlerIn)) {   // stuck somewhere: load up
            if (!dogIn) { dog.vehicle = k9Car; dog.state = PED_IN_VEHICLE; car.rearPassenger = k9Dog; }
            if (!handlerIn) enterVehicleAsDriver(k9Handler, k9Car);
            dogIn = handlerIn = true;
        }
        if (dogIn && handlerIn) {
            car.lightsOn = false;
            Node from = world.nearestNode(car.pos), to = from;
            for (int d = 0; d < 4; ++d) {
                Node t = from;
                if (d == 0) t.a++; else if (d == 1) t.a--; else if (d == 2) t.s++; else t.s--;
                if (world.linkExists(from, t)) { to = t; break; }
            }
            initAiOnLane(k9Car, from, to);
            ai[k9Car].role = ROLE_K9;
            ai[k9Car].mode = DRIVE_CRUISE;
            k9State = K9_NONE;
            k9Car = k9Dog = k9Handler = k9Target = -1;
        }
    }
}
