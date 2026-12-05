// Enterable rooms: doors that swing open, the people who work inside, and small talk.
#include "Game.h"
#include <stdio.h>

void Game::manageInteriors(float dt) {
    Vec2 me = peds[playerPed].pos;
    bool onFoot = !playerInCar();
    for (int r = 0; r < world.interiorCount; ++r) {
        const Interior& room = world.interiors[r];
        Vec2 door = room.doorPos();
        float dist = (playerPos() - door).len();

        // Staff appear when the officer is close and leave when far away (saves ped slots).
        for (int k = 0; k < room.staffCount; ++k) {
            int& pi = staffPed[r][k];
            if (pi >= 0 && (!peds[pi].active || peds[pi].interior != r)) pi = -1;
            bool brokenInto = calloutState == CO_ACTIVE && calloutType == CALLOUT_BURGLARY && calloutRoom == r;   // closed for the night
            if (pi < 0 && dist < 70.0f && !brokenInto) {
                pi = spawnPed(room.staffPos[k], room.staffHeading[k], 0.0f);
                if (pi >= 0) {
                    Ped& p = peds[pi];
                    p.state = PED_STAFF;
                    p.interior = r;
                    p.pose = room.staffPose[k];
                    p.homeHeading = room.staffHeading[k];
                    p.target = room.staffPos[k];
                    if (room.type == INT_PRECINCT) makeCop(p);
                    else if (k == 0 && room.type == INT_LOBBY) {   // security guard: dark uniform
                        p.outfit = p.female ? OUTFIT_F_COAT : OUTFIT_JACKET;
                        p.shirt[0] = 30; p.shirt[1] = 32; p.shirt[2] = 40;
                        p.pants[0] = 30; p.pants[1] = 32; p.pants[2] = 40;
                        if (p.hairStyle == HAIR_CAP) p.hairStyle = HAIR_SHORT;
                    } else if (k == 0 && room.type == INT_DINER) {   // waitress / counterman in white
                        p.outfit = p.female ? OUTFIT_F_TOP : OUTFIT_TEE;
                        p.shirt[0] = 235; p.shirt[1] = 232; p.shirt[2] = 225;
                    }
                }
            } else if (pi >= 0 && dist > 110.0f && peds[pi].state == PED_STAFF) {
                peds[pi].active = false;
                pi = -1;
            }
        }

        // The door swings open when anyone walks up to it, then closes behind them.
        bool someone = false;
        for (int i = 0; i < MAX_PEDS && !someone; ++i) {
            const Ped& p = peds[i];
            if (!p.active || p.vehicle >= 0) continue;
            if ((p.pos - door).lenSq() < 2.4f * 2.4f) someone = true;
        }
        doorOpen[r] = approach(doorOpen[r], someone ? 1.0f : 0.0f, dt * (someone ? 3.5f : 1.2f));
    }

    // Walking in and out
    int now = onFoot ? world.interiorAt(me) : -1;
    if (now != playerInterior) {
        if (now >= 0) notice(0, "%s", world.interiors[now].name);
        playerInterior = now;
    }

    // Booking on foot: walk a cuffed suspect up to the precinct front desk.
    if (onFoot && playerInterior >= 0 && playerInterior == world.precinctInterior && custodyPed >= 0 &&
        peds[custodyPed].state == PED_CUFFED && world.interiorAt(peds[custodyPed].pos) == playerInterior) {
        say("Desk Sgt.: \"Alright, I'll take it from here. Nice work.\"");
        bookSuspect();
    }

    // Talking to people in a room
    if (onFoot && playerInterior >= 0 && menu.id == MENU_NONE && !inputEaten && stopStage == STOP_NONE) {
        int best = -1;
        float bestD = 3.2f;
        for (int k = 0; k < 3; ++k) {
            int pi = staffPed[playerInterior][k];
            if (pi < 0 || !peds[pi].active || peds[pi].state != PED_STAFF) continue;
            Vec2 to = peds[pi].pos - me;
            float d = to.len();
            if (d < bestD && headingDir(camYaw).dot(to.normalized()) > 0.6f) { bestD = d; best = pi; }
        }
        if (best >= 0) {
            snprintf(prompt, sizeof(prompt), "Cross: Talk");
            if (pressed(&Input::cross)) { inputEaten = true; staffTalk(best); }
        }
    }
}

void Game::staffTalk(int pi) {
    const Ped& p = peds[pi];
    const Interior& room = world.interiors[p.interior];
    int k = 0;
    for (int i = 0; i < 3; ++i) if (staffPed[p.interior][i] == pi) k = i;
    uint32_t v = rng.next() % 4;
    switch (room.type) {
    case INT_DELI:
        if (k == 0) {
            static const char* L[4] = {"Clerk: \"Officer! Coffee's on the house, take one for the road.\"",
                                       "Clerk: \"Quiet night. Some kids were hanging out front earlier.\"",
                                       "Clerk: \"You want a bacon egg and cheese? Five minutes.\"",
                                       "Clerk: \"Don't mind the cat, she runs the place.\""};
            say("%s", L[v]);
        } else say("Customer: \"Evening, officer.\"");
        break;
    case INT_DINER:
        if (k == 0) {
            static const char* L[4] = {"Waitress: \"Sit anywhere, hon. Coffee?\"",
                                       "Waitress: \"Pie's fresh. Cherry or apple?\"",
                                       "Waitress: \"Your partner was in earlier asking about you.\"",
                                       "Waitress: \"Kitchen closes at two, just so you know.\""};
            say("%s", L[v]);
        } else say("Regular: \"Hey, officer. Busy night out there?\"");
        break;
    case INT_PIZZA:
        if (k == 0) {
            static const char* L[4] = {"Pizza man: \"Plain slice, officer? On me. Don't argue.\"",
                                       "Pizza man: \"Bridge traffic was murder today. Nobody's coming over.\"",
                                       "Pizza man: \"My cousin's a cop in the Bronx. Real Bronx.\"",
                                       "Pizza man: \"Somebody's been tagging my gate again. Keep an eye out?\""};
            say("%s", L[v]);
        } else say("Customer: \"Best slice in Brookfield, I swear.\"");
        break;
    case INT_LOBBY:
        say("%s", v < 2 ? "Guard: \"Help you, officer? Building's quiet tonight.\""
                        : "Guard: \"Elevators are key-card only after nine.\"");
        break;
    default:
        if (k == 0) {
            if (custodyPed >= 0 && peds[custodyPed].state == PED_IN_CUSTODY)
                say("Desk Sgt.: \"Bring your prisoner in here and I'll book them.\"");
            else {
                static const char* L[4] = {"Desk Sgt.: \"Twenty-seven, you're still on the clock. Go find some work.\"",
                                           "Desk Sgt.: \"Coffee machine's broken again. Don't ask.\"",
                                           "Desk Sgt.: \"Lieutenant wants your reports by end of tour.\"",
                                           "Desk Sgt.: \"Midtown's busy tonight. Watch yourself out there.\""};
                say("%s", L[v]);
            }
        } else say("Officer: \"Hey. You working the Midtown sector tonight?\"");
        break;
    }
}

// Curbs and potholes under the player's car: a jolt in the suspension and the controller.
void Game::checkCurbs() {
    if (!playerInCar()) return;
    Vehicle& car = vehicles[peds[playerPed].vehicle];
    float half = car.spec().wheelbase * 0.5f;
    bool f = world.onRoad(car.pos + car.forward() * half);
    bool r = world.onRoad(car.pos - car.forward() * half);
    float spd = car.speed();
    if ((f != frontOnRoad || r != rearOnRoad) && spd > 1.5f) {
        float strength = clampf(spd / 18.0f, 0.15f, 1.0f);
        events.bumps++;
        events.bumpStrength = maxf(events.bumpStrength, strength);
        car.bounceVel += 0.35f + strength * 0.6f;
        car.pitchVel += (f != frontOnRoad ? -1.0f : 1.0f) * strength * 0.4f;
    }
    frontOnRoad = f;
    rearOnRoad = r;
}
