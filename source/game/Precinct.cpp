// The 27th Precinct beyond the front desk: interviewing prisoners for leads, roll call with a
// BOLO (be on the lookout) for the shift, and the lot where the cruisers park.
#include "Game.h"
#include <stdio.h>
#include <string.h>

// ================================================================== interviews
void Game::openInterview(int pi) {
    Ped& p = peds[pi];
    interviewPed = pi;
    p.target = precinctPoint(world.interviewU, world.interviewD + 1.95f);   // the chair across the table
    p.pos = p.target;
    p.homeHeading = p.heading = dirHeading(world.interiors[world.precinctInterior].inward * -1.0f);
    p.pose = 1;
    char name[40];
    p.profile.fullName(name, sizeof(name));
    menu.id = MENU_INTERVIEW;
    menu.selected = 0;
    menu.count = 0;
    snprintf(menu.title, sizeof(menu.title), "Interview: %s", name);
    addMenuItem("Ask about the arrest", ACT_IV_CHARGE, true);
    addMenuItem("Offer to put in a good word", ACT_IV_DEAL, true);
    addMenuItem("Lean on them", ACT_IV_PRESS, true);
    addMenuItem("End the interview", ACT_IV_END, true);
    say("%s sits down across the table.", name);
}

void Game::endInterview() {
    if (interviewPed >= 0 && peds[interviewPed].active) {
        Ped& p = peds[interviewPed];
        p.interview |= 2;
        // Back to the cell bench
        for (int c = 0; c < World::CELLS; ++c)
            if (jailPed[c] == interviewPed) {
                const HoldingCell& h = world.cells[c];
                p.target = p.pos = precinctPoint(h.benchU - 0.25f, h.benchD);
                p.homeHeading = p.heading = dirHeading(world.interiors[world.precinctInterior].across * -1.0f);
            }
    }
    interviewPed = -1;
    if (menu.id == MENU_INTERVIEW) menu.id = MENU_NONE;
}

// A tip opens a case: an address to search first, then the second suspect to bring in.
void Game::giveLead(int type, const char* tip) {
    score += 25;
    addCadLog(1, "Interview lead: %s", tip);
    shiftLeads++;
    if (caseStage != 0) { notice(2, "Lead noted (+25). Finish the open case first."); return; }
    startCase(type);
}

void Game::startCase(int type) {
    // The address is one of the city's rooms (a back room behind a shop or an office lobby),
    // a few blocks away. The judge signs the warrant on the way over.
    Vec2 me = playerPos();
    int best = -1;
    float bestScore = 1e9f;
    for (int r = 0; r < world.interiorCount; ++r) {
        if (r == world.precinctInterior || r == world.courtInterior || (calloutState == CO_ACTIVE && r == calloutRoom)) continue;
        float d = (world.interiors[r].doorPos() - me).len();
        if (d < 220.0f || d > 650.0f) continue;
        float sc = absf(d - 380.0f) + rng.range(0.0f, 150.0f);
        if (sc < bestScore) { bestScore = sc; best = r; }
    }
    if (best < 0) { notice(1, "Detectives: we'll follow that lead up ourselves."); return; }
    const Interior& room = world.interiors[best];
    caseRoom = best;
    caseAddr = room.doorPos() - room.inward * 1.6f;
    caseType = type;
    caseStage = 1;
    casePed = caseCar = -1;
    raidStage = 0; raidCleared = 0;
    world.describeLocation(caseAddr, caseWhere, sizeof(caseWhere));
    hasWaypoint = true;
    waypoint = caseAddr;
    snprintf(objective, sizeof(objective), "Case: serve the search warrant at %.28s (Cross at the door).", room.name);
    addCadLog(1, "Case opened: warrant for %s", room.name);
    notice(2, "Lead! +25. The judge signed a search warrant for %s, near %s. Marked on the GPS.", room.name, caseWhere);
}

// Room coordinates of the three corners to clear and (k = 3) the spot to search
Vec2 Game::raidPoint(int k) const {
    const Interior& r = world.interiors[caseRoom];
    float W = r.width, D = r.depth;
    static const float WANT[4][2] = {{0.2f, 0.35f}, {0.8f, 0.35f}, {0.5f, 0.72f}, {0.5f, 0.55f}};
    float u0 = W * WANT[k][0], d0 = D * WANT[k][1];
    // The nearest spot that isn't inside the furniture
    for (int ring = 0; ring < 12; ++ring)
        for (int t = 0; t < 8; ++t) {
            float a = t * (TWO_PI / 8.0f), rr = ring * 0.35f;
            float u = clampf(u0 + cosf(a) * rr, 0.7f, W - 0.7f), d = clampf(d0 + sinf(a) * rr, 1.0f, D - 0.7f);
            bool free = true;
            for (int i = 0; i < r.propCount && free; ++i) {
                const Prop& p = r.props[i];
                if (p.solid && u > p.u0 - 0.55f && u < p.u1 + 0.55f && d > p.d0 - 0.55f && d < p.d1 + 0.55f) free = false;
            }
            if (free) return r.toWorld(u, d);
            if (ring == 0) break;
        }
    return r.toWorld(u0, d0);
}

void Game::endRaid() {
    // Backup takes the people found inside; everyone leaves when you're well away
    for (int k = 0; k < 2; ++k) {
        if (raidCop[k] >= 0 && peds[raidCop[k]].active) peds[raidCop[k]].active = false;
        if (raidOcc[k] >= 0 && peds[raidOcc[k]].active && raidOcc[k] != custodyPed && peds[raidOcc[k]].state != PED_FLEEING &&
            raidOcc[k] != pursuitPed && peds[raidOcc[k]].state != PED_CUFFED && peds[raidOcc[k]].state != PED_IN_CUSTODY &&
            peds[raidOcc[k]].state != PED_PRISONER && peds[raidOcc[k]].state != PED_STAFF) peds[raidOcc[k]].active = false;
        raidCop[k] = raidOcc[k] = -1;
    }
}

void Game::searchCaseAddress() {
    // The evidence names the second suspect
    raidStage = 4;
    if (rng.chance(0.5f)) { startStakeout(); return; }
    Node n, nb;
    if (!world.randomNodeNear(rng, caseAddr, 200.0f, 400.0f, &n, &nb)) n = world.nearestNode(caseAddr);
    Vec2 spot = world.nodePos(n) + Vec2(World::ROAD_HALF + 2.0f, World::ROAD_HALF + 2.0f);
    casePed = spawnPed(spot, rng.range(0.0f, TWO_PI), 1.0f);
    if (casePed < 0) { notice(1, "Nothing worth taking. The case stays open."); return; }
    Ped& s = peds[casePed];
    s.state = PED_LOITER;
    s.profile.warrant = WARRANT_FELONY;
    s.profile.attitude = rng.chance(0.5f) ? ATT_HOSTILE : ATT_NERVOUS;
    s.profile.fleeChance = 0.55f;
    s.profile.contraband = caseType == CALLOUT_STOLEN ? ITEM_STOLEN_GOODS : (caseType == CALLOUT_WAREHOUSE ? ITEM_DRUGS : ITEM_GUN);
    char name[40];
    s.profile.fullName(name, sizeof(name));
    world.describeLocation(spot, caseWhere, sizeof(caseWhere));
    if (caseType == CALLOUT_STOLEN)
        say("In a drawer: a spare key and a garage receipt made out to %s. Last seen near %s.", name, caseWhere);
    else if (caseType == CALLOUT_WAREHOUSE)
        say("Packaging and a ledger in the back. The supplier is %s, working the corner near %s.", name, caseWhere);
    else
        say("A burner phone behind the counter. Last text, from %s: \"Meet me near %s.\"", name, caseWhere);
    caseStage = 2;
    waypoint = spot + Vec2(rng.range(-20.0f, 20.0f), rng.range(-20.0f, 20.0f));   // the area, not the exact spot
    hasWaypoint = true;
    snprintf(objective, sizeof(objective), "Case: find %.28s near %.44s, bring them in.", name, caseWhere);
    addCadLog(1, "Case: suspect %s, felony warrant, near %s", name, caseWhere);
    score += 10;
}

// Some suspects don't hang around on corners: watch their door until they come out to their car
void Game::startStakeout() {
    Vec2 me = caseAddr;
    int best = -1;
    float bestScore = 1e9f;
    for (int i = 0; i < world.buildingCount; ++i) {
        const Building& bd = world.buildings[i];
        if (bd.style == STYLE_PRECINCT) continue;
        Vec2 c((bd.minX + bd.maxX) * 0.5f, (bd.minZ + bd.maxZ) * 0.5f);
        float d = (c - me).len();
        if (d < 150.0f || d > 340.0f) continue;
        float sc = absf(d - 240.0f) + rng.range(0.0f, 100.0f);
        if (sc < bestScore) { bestScore = sc; best = i; }
    }
    caseCar = -1;
    if (best >= 0) {
        const Building& bd = world.buildings[best];
        float mx = (bd.minX + bd.maxX) * 0.5f;
        int side = world.streetSide(bd);
        stakeAddr = side < 0 ? Vec2(mx, bd.minZ - 1.0f) : Vec2(mx, bd.maxZ + 1.0f);
        // Their car waits at the curb in front: a street link alongside the door, its right-hand lane on this side
        Node n = world.nearestNode(stakeAddr);
        for (int k = 0; k < 4 && caseCar < 0; ++k) {
            Node a = n, b = n;
            if (k == 0) b.a++; else if (k == 1) b.a--; else if (k == 2) { a.a--; } else { a.a++; }
            if (!world.linkExists(a, b)) continue;
            Vec2 pa = world.nodePos(a), pb = world.nodePos(b), dir = (pb - pa).normalized();
            float len = (pb - pa).len(), t = (stakeAddr - pa).dot(dir);
            float lat = dir.right().dot(stakeAddr - pa);   // the door is just past the curb on the right
            if (lat <= 0.0f || lat > World::ROAD_HALF + World::SIDEWALK + 3.0f || t < 12.0f || t > len - 16.0f) continue;
            static const int MODELS[4] = {MODEL_SEDAN, MODEL_COUPE, MODEL_SUV, MODEL_COMPACT};
            int v = spawnVehicle(MODELS[rng.next() % 4], a, b, t + 6.0f, 0.0f, false);
            if (v < 0) break;
            Vehicle& car = vehicles[v];
            car.pos = car.pos + dir.right() * (World::CURB_OFFSET - World::LANE_OFFSET);
            car.vel = Vec2(0, 0);
            ai[v].mode = DRIVE_PARKED;
            caseCar = v;
        }
    }
    if (best < 0 || caseCar < 0) {   // nowhere to stake out: they're on the street instead
        raidStage = 4;
        Node n, nb;
        if (!world.randomNodeNear(rng, caseAddr, 200.0f, 400.0f, &n, &nb)) n = world.nearestNode(caseAddr);
        Vec2 spot = world.nodePos(n) + Vec2(World::ROAD_HALF + 2.0f, World::ROAD_HALF + 2.0f);
        casePed = spawnPed(spot, 0.0f, 1.0f);
        if (casePed >= 0) { peds[casePed].state = PED_LOITER; peds[casePed].profile.warrant = WARRANT_FELONY; caseStage = 2; waypoint = spot; }
        return;
    }
    world.describeLocation(stakeAddr, caseWhere, sizeof(caseWhere));
    stakeTimer = 0.0f;
    stakeNeed = rng.range(22.0f, 38.0f);
    stakeWarn = 0.0f;
    stakeSuspicion = 0.0f;
    stakePeekPed = -1;
    stakePeeked = false;
    caseStage = 3;
    hasWaypoint = true;
    waypoint = stakeAddr;
    say("An address on a lease in the back office: the suspect lives near %s. They'll come out to their car eventually.", caseWhere);
    snprintf(objective, sizeof(objective), "Stakeout: watch the door near %.40s from your parked car. Not too close.", caseWhere);
    addCadLog(1, "Case: stakeout near %s", caseWhere);
    score += 10;
}

void Game::closeCase() {
    score += 150;
    caseStage = 0;
    casePed = caseCar = -1;
    shiftCases++;
    notice(2, "Case closed! Detectives send their thanks. +150");
    addCadLog(1, "Case closed");
}

void Game::manageCase(float dt) {
    Vec2 me = peds[playerPed].pos;
    bool onFoot = !playerInCar();
    if (caseStage == 1 && caseRoom >= 0) {
        const Interior& room = world.interiors[caseRoom];
        if (raidStage == 0) {
            if (onFoot && (me - caseAddr).len() < 2.8f && menu.id == MENU_NONE && !prompt[0]) {
                snprintf(prompt, sizeof(prompt), "Cross: Knock and announce (search warrant)");
                if (pressed(&Input::cross) && !inputEaten) {
                    inputEaten = true;
                    say("You: \"Police! Search warrant! Open the door!\"");
                    // Backup stacks up beside the door
                    for (int k = 0; k < 2; ++k) {
                        Vec2 at = caseAddr + room.across * (k ? 1.6f : -1.6f) - room.inward * 0.6f;
                        raidCop[k] = spawnPed(at + room.inward * -6.0f, dirHeading(room.inward), 0.0f);
                        if (raidCop[k] >= 0) { makeCop(peds[raidCop[k]]); peds[raidCop[k]].state = PED_GOTO; peds[raidCop[k]].target = at; }
                    }
                    raidStage = 1;
                    raidTimer = 3.0f;
                }
            }
        } else if (raidStage == 1) {
            raidTimer -= dt;
            if (raidTimer <= 0.0f) {
                say("Backup: \"No answer. Breaching!\"");
                // Whoever was inside: most give up, now and then one runs for it
                int n = rng.chance(0.5f) ? 2 : 1;
                for (int k = 0; k < n; ++k) {
                    Vec2 at = room.toWorld(room.width * (k ? 0.75f : 0.3f), room.depth * 0.8f);
                    raidOcc[k] = spawnPed(at, dirHeading(room.inward * -1.0f), 0.6f);
                    if (raidOcc[k] < 0) continue;
                    Ped& o = peds[raidOcc[k]];
                    o.interior = caseRoom;
                    o.state = PED_HANDS_UP;
                    // Most of them are holding something connected to the case
                    int item = caseType == CALLOUT_WAREHOUSE ? ITEM_DRUGS : (caseType == CALLOUT_STOLEN ? ITEM_STOLEN_GOODS : (rng.chance(0.5f) ? ITEM_GUN : ITEM_DRUGS));
                    o.profile.contraband = rng.chance(0.65f) ? item : ITEM_NONE;
                    o.profile.searched = false;
                    if (k == 0 && rng.chance(0.3f)) { o.state = PED_FLEEING; o.stateTimer = 0.0f; say("Occupant: \"Cops!\""); }
                }
                for (int k = 0; k < 2; ++k)
                    if (raidCop[k] >= 0) peds[raidCop[k]].target = room.toWorld(room.doorU + (k ? 1.2f : -1.2f), 1.4f);
                raidStage = 2;
                raidCleared = 0;
                snprintf(objective, sizeof(objective), "Clear the room: check the left, right and back (walk to each).");
            }
        } else if (raidStage == 2) {
            doorOpen[caseRoom] = 1.0f;
            static const char* CALL[3] = {"Backup: \"Left side clear!\"", "Backup: \"Right side clear!\"", "Backup: \"Back's clear!\""};
            for (int k = 0; k < 3; ++k)
                if (!(raidCleared & (1 << k)) && onFoot && (me - raidPoint(k)).len() < 2.4f) { raidCleared |= 1 << k; say("%s", CALL[k]); }
            if (raidCleared == 7) {
                raidStage = 3;
                snprintf(objective, sizeof(objective), "Room's clear. Search it for evidence (Cross in the middle).");
            }
        } else if (raidStage == 3) {
            if (onFoot && (me - raidPoint(3)).len() < 2.2f && menu.id == MENU_NONE && !prompt[0]) {
                snprintf(prompt, sizeof(prompt), "Cross: Search the room");
                if (pressed(&Input::cross) && !inputEaten) { inputEaten = true; searchCaseAddress(); }
            }
        }
    } else if (caseStage == 3) {
        // The stakeout: parked, engine idle, close enough to see the door but not so close they make you
        if (stakeWarn > 0.0f) stakeWarn -= dt;
        float d = (playerPos() - stakeAddr).len();
        bool seen = d < 75.0f && !world.lineBlocked(playerPos(), stakeAddr);
        bool parked = playerInCar() && vehicles[playerCar].speed() < 0.5f;
        bool siren = playerInCar() && vehicles[playerCar].siren != SIREN_OFF;
        // Suspicion: hanging around too close (worse on foot), or lights and siren in view
        float rise = 0.0f;
        if (seen) {
            if (siren) rise = 0.5f;
            else if (d < 14.0f) rise = playerInCar() ? 0.22f : 0.4f;
            else if (d < 25.0f) rise = playerInCar() ? 0.05f : 0.15f;
        }
        if (stakePeekPed >= 0 && seen && d < 30.0f) rise += 0.3f;   // they're looking right at you
        stakeSuspicion = rise > 0.0f ? minf(1.0f, stakeSuspicion + rise * dt) : maxf(0.0f, stakeSuspicion - 0.04f * dt);
        if (rise > 0.0f && d < 25.0f && stakeWarn <= 0.0f) { notice(0, "Too close: they'll make you. Back off a little."); stakeWarn = 6.0f; }
        if (seen && parked && !siren && d >= 14.0f) stakeTimer += dt;
        if (!prompt[0] && seen) {
            char bar[11];
            int n = (int)(stakeSuspicion * 10.0f + 0.5f);
            for (int k = 0; k < 10; ++k) bar[k] = k < n ? '#' : '-';
            bar[10] = 0;
            snprintf(prompt, sizeof(prompt), "%s   Suspicion [%s]", parked ? "Watching the door..." : "Stakeout", bar);
        }
        // Halfway through, someone checks the street from the doorway
        if (!stakePeeked && stakeTimer > stakeNeed * 0.5f) {
            stakePeeked = true;
            stakePeekPed = spawnPed(stakeAddr, 0.0f, 0.0f);
            if (stakePeekPed >= 0) {
                Ped& p = peds[stakePeekPed];
                p.state = PED_STAFF;      // stands in the doorway, turning toward the officer
                p.target = stakeAddr;
                p.homeHeading = p.heading = dirHeading(playerPos() - stakeAddr);
                stakePeekTimer = 3.5f;
                if (seen) notice(0, "Someone's checking the street from the doorway...");
            }
        }
        if (stakePeekPed >= 0) {
            stakePeekTimer -= dt;
            if (stakePeekTimer <= 0.0f || !peds[stakePeekPed].active) {
                if (peds[stakePeekPed].active) peds[stakePeekPed].active = false;
                stakePeekPed = -1;
            }
        }
        bool bolt = stakeSuspicion >= 1.0f;
        if (stakeTimer >= stakeNeed || bolt) {
            if (stakePeekPed >= 0) { peds[stakePeekPed].active = false; stakePeekPed = -1; }
            if (!bolt && (caseCar < 0 || !vehicles[caseCar].active)) { notice(1, "Their car is gone. The case went cold."); caseStage = 0; return; }
            casePed = spawnPed(stakeAddr, 0.0f, 1.0f);
            if (casePed < 0) return;
            Ped& s = peds[casePed];
            s.profile.warrant = WARRANT_FELONY;
            s.profile.fleeChance = 0.5f;
            s.profile.attitude = ATT_NERVOUS;
            s.profile.contraband = caseType == CALLOUT_STOLEN ? ITEM_STOLEN_GOODS : (caseType == CALLOUT_WAREHOUSE ? ITEM_DRUGS : ITEM_GUN);
            char name[40];
            s.profile.fullName(name, sizeof(name));
            hasWaypoint = false;
            caseStage = 2;
            if (bolt) {
                // They made you: out the door and running
                s.state = PED_FLEEING;
                s.stateTimer = 0.0f;
                say("Suspect: \"Cops!\"");
                suspectVoice(casePed, VO_S_COPS);
                startPursuit(-1, casePed);
                notice(2, "They made you! %s is running!", name);
                snprintf(objective, sizeof(objective), "Case: %.28s is running on foot. Catch them.", name);
            } else {
                s.state = PED_WALK_TO_CAR;
                s.homeCar = caseCar;
                notice(2, "That's %s coming out! They're heading for the car.", name);
                snprintf(objective, sizeof(objective), "Case: %.28s is driving off. Pull them over and bring them in.", name);
            }
        }
    } else if (caseStage == 2) {
        if (casePed < 0 || !peds[casePed].active) {
            caseStage = 0;
            casePed = caseCar = -1;
            notice(1, "The case went cold.");
            addCadLog(2, "Case gone cold");
        }
    }
    // Backup and the people from the raid go once you're well clear of the place
    if (caseRoom >= 0 && (raidCop[0] >= 0 || raidCop[1] >= 0 || raidOcc[0] >= 0 || raidOcc[1] >= 0) &&
        (caseStage != 1 || raidStage >= 4) && (playerPos() - world.interiors[caseRoom].doorPos()).len() > 60.0f)
        endRaid();
}

void Game::interviewAction(int action) {
    if (interviewPed < 0 || !peds[interviewPed].active) { endInterview(); return; }
    Ped& p = peds[interviewPed];
    Profile& pr = p.profile;
    if (action == ACT_IV_END) { endInterview(); return; }
    // Do they know anything worth trading? Decided once, by what they were caught with.
    if (!(p.interview & 4)) {
        bool deep = pr.contraband == ITEM_GUN || pr.contraband == ITEM_DRUGS || pr.contraband == ITEM_STOLEN_GOODS || pr.warrant == WARRANT_FELONY;
        p.interview |= 4;
        if (rng.chance(deep ? 0.75f : 0.25f)) p.interview |= 8;
    }
    bool knows = (p.interview & 8) != 0;
    int leadType = CALLOUT_WANTED;
    const char* tip = "a man with a felony warrant hangs out on a corner nearby";
    if (pr.contraband == ITEM_STOLEN_GOODS) { leadType = CALLOUT_STOLEN; tip = "the crew's driver is out in a stolen car"; }
    else if (pr.contraband == ITEM_GUN) { tip = "the guy who sold the gun is on the street tonight"; }
    else if (pr.contraband == ITEM_DRUGS) { leadType = CALLOUT_WAREHOUSE; tip = "the supply comes out of a Northport warehouse"; }

    if (action == ACT_IV_CHARGE) {
        p.interview |= 1;
        if (pr.contraband == ITEM_GUN) say("Prisoner: \"It ain't mine. I was holding it for a guy, that's all.\"");
        else if (pr.contraband == ITEM_DRUGS) say("Prisoner: \"That's personal use, man. Everybody knows where it comes from.\"");
        else if (pr.contraband == ITEM_STOLEN_GOODS) say("Prisoner: \"I didn't take nothing. I just drive for some people.\"");
        else if (pr.warrant != WARRANT_NONE) say("Prisoner: \"That warrant's old news. I was gonna handle it.\"");
        else say("Prisoner: \"I don't even know why I'm here. I want my phone call.\"");
        return;
    }
    if (action == ACT_IV_DEAL) {
        float chance = knows ? ((p.interview & 1) ? 0.8f : 0.55f) : 0.0f;
        if (rng.chance(chance)) {
            say("Prisoner: \"Okay... okay. You didn't hear it from me: %s.\"", tip);
            giveLead(leadType, tip);
            endInterview();
        } else if (knows) say("Prisoner: \"A good word? That's it? I need more than that.\"");
        else { say("Prisoner: \"I'd take the deal if I knew something. I don't.\""); endInterview(); }
        return;
    }
    // Leaning on them: the nervous ones crack, the hard ones want a lawyer
    if (pr.attitude == ATT_HOSTILE || (pr.attitude == ATT_CALM && rng.chance(0.5f))) {
        say("Prisoner: \"I'm done talking. Lawyer.\"");
        endInterview();
        return;
    }
    if (knows && rng.chance(0.75f)) {
        say("Prisoner: \"Alright! Alright. %s. Now back off.\"", tip);
        giveLead(leadType, tip);
    } else say("Prisoner: \"I swear I don't know anything!\"");
    endInterview();
}

// ================================================================== roll call and the BOLO
static const char* SECTORS[4] = {"Sector Adam, Midtown north of 50th", "Sector Boy, the west side down to 42nd",
                                 "Sector Charlie, the park blocks", "Sector David, over the bridge in Brookfield"};
static const char* REASONS[4] = {"armed robbery", "a hit and run", "a carjacking", "a shooting"};

void Game::manageBriefing(float dt) {
    int pr = world.precinctInterior;
    if (pr < 0) return;
    const Interior& room = world.interiors[pr];
    float dist = (playerPos() - room.doorPos()).len();
    Vec2 podium = precinctPoint(world.podiumU, world.podiumD);
    // The lieutenant waits at the podium until roll call is done
    if (briefingPed >= 0 && (!peds[briefingPed].active || peds[briefingPed].state != PED_STAFF)) briefingPed = -1;
    bool want = briefingStage < 4 && dist < 70.0f;
    if (want && briefingPed < 0) {
        briefingPed = spawnPed(podium, dirHeading(room.inward), 0.0f);
        if (briefingPed >= 0) {
            Ped& p = peds[briefingPed];
            p.state = PED_STAFF;
            p.interior = pr;
            p.target = podium;
            p.homeHeading = dirHeading(room.inward);
            p.pose = 0;
            makeCop(p);
        }
    } else if (briefingPed >= 0 && (dist > 110.0f || (briefingStage >= 4 && playerInterior != pr && dist > 30.0f))) {
        peds[briefingPed].active = false;
        briefingPed = -1;
    }
    if (briefingStage >= 4 || briefingPed < 0) return;

    if (briefingStage == 0) {
        if (playerInterior == pr && (peds[playerPed].pos - podium).len() < 5.5f) {
            briefingStage = 1;
            briefingTimer = 0.0f;
        } else if (playerInterior == pr && !prompt[0]) {
            snprintf(prompt, sizeof(prompt), "Roll call is in the back room");
        }
        return;
    }
    briefingTimer -= dt;
    if (briefingTimer > 0.0f) return;
    // He points at the sector map, then the BOLO board, then turns back to the room
    Ped& lt = peds[briefingPed];
    Vec2 mapAt = precinctPoint(world.podiumU - 2.1f, 9.4f), boloAt = precinctPoint(world.podiumU + 2.1f, 9.4f);
    if (briefingStage == 1) {
        lt.homeHeading = dirHeading(mapAt - lt.pos);
        lt.waveTimer = 3.5f;
        say("Lt. Moran: \"Alright, listen up. Twenty-seven, you've got %s.\"", SECTORS[rng.next() % 4]);
        voice(VO_LT_LISTEN, lt.pos);
        briefingTimer = 4.5f;
        briefingStage = 2;
    } else if (briefingStage == 2) {
        lt.homeHeading = dirHeading(boloAt - lt.pos);
        lt.waveTimer = 4.5f;
        // The lookout for the shift
        static const int MODELS[6] = {MODEL_SEDAN, MODEL_COUPE, MODEL_SUV, MODEL_COMPACT, MODEL_PICKUP, MODEL_VAN};
        static const uint8_t PAINT[5][3] = {{30, 30, 34}, {200, 200, 205}, {120, 20, 24}, {24, 46, 96}, {60, 70, 60}};
        boloModel = MODELS[rng.next() % 6];
        const uint8_t* c = PAINT[rng.next() % 5];
        boloColor[0] = c[0]; boloColor[1] = c[1]; boloColor[2] = c[2];
        makePlate(boloPlate);
        snprintf(boloReason, sizeof(boloReason), "%s", REASONS[rng.next() % 4]);
        boloActive = true;
        boloCar = -1;
        boloRadarSeen = false;
        boloTimer = rng.range(50.0f, 110.0f);
        char col[16];
        colorName(boloColor, col, sizeof(col));
        say("Lt. Moran: \"BOLO: %s %s, plate %s, wanted for %s. Driver is a felon. Eyes open.\"", col, modelName(boloModel), boloPlate, boloReason);
        voice(VO_LT_BOLO, lt.pos);
        addCadLog(1, "BOLO %s %s %s (%s)", col, modelName(boloModel), boloPlate, boloReason);
        briefingTimer = 5.5f;
        briefingStage = 3;
    } else {
        lt.homeHeading = dirHeading(room.inward);
        lt.waveTimer = 1.2f;
        say("Lt. Moran: \"That's it. Be safe out there. Dismissed.\"");
        voice(VO_LT_DISMISS, lt.pos);
        briefingStage = 4;
    }
}

void Game::manageBolo(float dt) {
    if (!boloActive) return;
    if (boloCar >= 0 && (!vehicles[boloCar].active || vehicles[boloCar].model != boloModel || strcmp(vehicles[boloCar].plate, boloPlate) != 0))
        boloCar = -1;
    if (boloCar < 0) {
        // It turns up somewhere a few blocks away after a while
        boloTimer -= dt;
        if (boloTimer > 0.0f) return;
        Node n, nb;
        if (!world.randomNodeNear(rng, playerPos(), 220.0f, 380.0f, &n, &nb)) { boloTimer = 5.0f; return; }
        int v = spawnVehicle(boloModel, n, nb, 12.0f, 1.0f, true);
        if (v < 0) { boloTimer = 5.0f; return; }
        Vehicle& car = vehicles[v];
        car.color[0] = boloColor[0]; car.color[1] = boloColor[1]; car.color[2] = boloColor[2];
        strcpy(car.plate, boloPlate);
        Profile& pr = peds[car.driver].profile;
        pr.warrant = WARRANT_FELONY;
        pr.fleeChance = 0.6f;
        pr.attitude = ATT_HOSTILE;
        if (strstr(boloReason, "robbery") || strstr(boloReason, "shooting")) pr.contraband = ITEM_GUN;
        boloCar = v;
        char where[64];
        world.describeLocation(car.pos, where, sizeof(where));
        notice(1, "Dispatch: 27, a caller saw the BOLO vehicle near %s.", where);
        return;
    }
    if (!boloRadarSeen && radarTarget == boloCar) {
        boloRadarSeen = true;
        notice(2, "Radar: plate %s matches the BOLO!", boloPlate);
    }
}

// ================================================================== the precinct lot
int Game::spawnParkedCruiser(int model, const Vec2& pos, float heading) {
    int v = -1;
    for (int i = 0; i < MAX_VEHICLES; ++i)
        if (!vehicles[i].active && i != playerCar) { v = i; break; }
    if (v < 0) return -1;
    Vehicle& car = vehicles[v];
    car.reset(model, pos, heading);
    uint8_t c[3];
    liveryColor(livery, c);
    car.color[0] = c[0]; car.color[1] = c[1]; car.color[2] = c[2];
    snprintf(car.plate, sizeof(car.plate), "HCPD-%d", model == MODEL_POLICE_SUV ? 31 : 29);
    ai[v] = AiDriver();
    ai[v].mode = DRIVE_PARKED;
    return v;
}

void Game::manageLot(float dt) {
    (void)dt;
    const World::Lot& L = world.lot;
    if (!L.valid) return;
    Vec2 me = peds[playerPed].pos;
    Vec2 mid((L.x0 + L.x1) * 0.5f, (L.z0 + L.z1) * 0.5f);
    float d = (playerPos() - mid).len();
    static const int MODELS[2] = {MODEL_POLICE, MODEL_POLICE_SUV};
    for (int k = 0; k < 2; ++k) {
        int& v = lotCar[k];
        if (v >= 0 && (!vehicles[v].active || v == playerCar || vehicles[v].driver >= 0 || (vehicles[v].pos - L.bay[k]).len() > 2.0f)) v = -1;
        if (v >= 0 || d > 160.0f) continue;
        // Refill an empty bay when nobody is looking at it up close
        if ((me - L.bay[k]).len() < 12.0f) continue;
        bool taken = false;
        for (int i = 0; i < MAX_VEHICLES; ++i)
            if (vehicles[i].active && (vehicles[i].pos - L.bay[k]).len() < 3.5f) taken = true;
        if (!taken) v = spawnParkedCruiser(MODELS[k], L.bay[k], L.heading);
    }
    if (playerInCar() || menu.id != MENU_NONE || inputEaten || prompt[0]) return;
    // On foot in the lot: take a parked cruiser (Triangle), or repaint yours in the paint bay
    for (int k = 0; k < 2; ++k)
        if (lotCar[k] >= 0 && (me - vehicles[lotCar[k]].driverDoorPos()).len() < 3.0f) {
            if (carRank(k) > rank) snprintf(prompt, sizeof(prompt), "Police utility: %s and up", rankName(carRank(k)));
            else snprintf(prompt, sizeof(prompt), "Triangle: Take this %s", k ? "police utility" : "cruiser");
            return;
        }
    const Vehicle& mine = vehicles[playerCar];
    if ((me - L.paint).len() < 4.0f && (mine.pos - L.paint).len() < 5.0f && mine.speed() < 0.5f && mine.damaged() && mine.fireTimer <= 0.0f) {
        snprintf(prompt, sizeof(prompt), "Cross: Repair your car (%d%%)", (int)(mine.health + 0.5f));
        if (pressed(&Input::cross)) {
            inputEaten = true;
            vehicles[playerCar].repair();
            notice(2, "Garage: dents out, new tires, new glass. Good as new.");
        }
        return;
    }
    if ((me - L.paint).len() < 4.0f && (mine.pos - L.paint).len() < 5.0f && mine.speed() < 0.5f) {
        snprintf(prompt, sizeof(prompt), "Cross: Repaint your car (%s)", liveryName(livery));
        if (pressed(&Input::cross)) {
            inputEaten = true;
            int next = livery;
            for (int n = 1; n <= LIVERIES; ++n) {
                int l = (livery + n) % LIVERIES;
                if (liveryRank(l) <= rank) { next = l; break; }
            }
            if (next == livery) notice(0, "Paint shop: that's the only scheme you've unlocked so far.");
            else {
                livery = next;
                uint8_t c[3];
                liveryColor(livery, c);
                Vehicle& car = vehicles[playerCar];
                car.color[0] = c[0]; car.color[1] = c[1]; car.color[2] = c[2];
                saveRequested = true;
                notice(2, "Paint shop: your car is now %s.", liveryName(livery));
            }
        }
    }
}

// ================================================================== precinct life
// Officers sign cruisers out and bring them back: walk from the door to the car and drive out
// through the gate, or pull in from the street, park and walk inside. The desk phone rings.
void Game::manageLife(float dt) {
    const World::Lot& L = world.lot;
    int pr = world.precinctInterior;
    if (!L.valid || pr < 0) return;
    const Interior& room = world.interiors[pr];
    Vec2 mid((L.x0 + L.x1) * 0.5f, (L.z0 + L.z1) * 0.5f);
    float d = (playerPos() - mid).len();
    float gateX = (L.gate0 + L.gate1) * 0.5f;
    Vec2 doorOut = room.doorPos() - room.inward * 1.5f, doorIn = room.toWorld(room.doorU, 2.5f);
    Vec2 gateOut(gateX, L.z0 - 2.0f), gateIn(gateX, L.z0 + 3.0f);

    // The desk phone: rings now and then while the officer is in the building, then the sergeant picks up
    if (playerInterior == pr) {
        phoneTimer -= dt;
        if (phoneTimer <= 0.0f && phoneRing <= 0.0f) { phoneRing = rng.range(4.0f, 7.0f); phoneTimer = rng.range(45.0f, 90.0f); }
    }
    phonePos = precinctPoint(world.deskU + 1.2f, 6.6f);
    if (phoneRing > 0.0f) {
        phoneRing -= dt;
        if (phoneRing <= 0.0f && playerInterior == pr && (peds[playerPed].pos - phonePos).len() < 14.0f && !subtitle[0]) {
            static const char* L4[4] = {"Desk Sgt. (phone): \"Twenty-seventh, Sergeant Ruiz... No ma'am, that's a 311 call.\"",
                                        "Desk Sgt. (phone): \"Twenty-seven... Yeah, he's here. Hold on.\"",
                                        "Desk Sgt. (phone): \"Precinct... Your car was towed, sir, not stolen.\"",
                                        "Desk Sgt. (phone): \"Twenty-seven. Uh-huh. I'll send a car when one frees up.\""};
            int pick = rng.next() % 4;
            say("%s", L4[pick]);
            if (pick == 0) voice(VO_DESK_PHONE1, phonePos);
            else if (pick == 3) voice(VO_DESK_PHONE2, phonePos);
        }
    }

    if (d > 220.0f) {   // nobody watching: reset quietly
        if (lifePed >= 0 && peds[lifePed].active && lifeState != 2) peds[lifePed].active = false;
        lifePed = -1;
        if (lifeState == 1 || lifeState == 5) lifeState = lifeState == 1 ? 0 : 3;
        return;
    }
    if (lifePed >= 0 && !peds[lifePed].active) lifePed = -1;
    if (lifeCar >= 0 && !vehicles[lifeCar].active) { lifeCar = -1; if (lifeState != 0 && lifeState != 3) lifeState = 3; }
    lifeTimer -= dt;
    auto walk = [&](const Vec2* pts, int n) -> bool {   // the officer's walk; true when done
        Ped& p = peds[lifePed];
        if (lifeStep >= n) return true;
        p.state = PED_GOTO;
        p.target = pts[lifeStep];
        if ((p.pos - p.target).len() < 0.6f) lifeStep++;
        return lifeStep >= n;
    };
    switch (lifeState) {
    case 0: {   // a car in bay 3 waits for its officer
        if (lifeCar >= 0 && (vehicles[lifeCar].driver >= 0 || lifeCar == playerCar || (vehicles[lifeCar].pos - L.bay[2]).len() > 4.0f)) lifeCar = -1;
        if (lifeCar < 0 && (playerPos() - L.bay[2]).len() > 15.0f) {
            bool taken = false;
            for (int i = 0; i < MAX_VEHICLES; ++i) if (vehicles[i].active && (vehicles[i].pos - L.bay[2]).len() < 3.5f) taken = true;
            if (!taken) lifeCar = spawnParkedCruiser(MODEL_POLICE, L.bay[2], L.heading);
        }
        if (lifeCar >= 0 && lifeTimer <= 0.0f) {
            lifePed = spawnPed(doorIn, dirHeading(room.inward * -1.0f), 0.0f);
            if (lifePed >= 0) { makeCop(peds[lifePed]); lifeStep = 0; lifeState = 1; }
            lifeTimer = 40.0f;
        }
        break;
    }
    case 1: {   // out the door, through the gate, to the driver's door
        if (lifePed < 0 || lifeCar < 0 || vehicles[lifeCar].driver >= 0 || lifeCar == playerCar) { lifeState = 3; lifeTimer = 30.0f; break; }
        Vec2 pts[4] = {doorOut, gateOut, gateIn, vehicles[lifeCar].driverDoorPos()};
        if (walk(pts, 4) || lifeTimer <= 0.0f) {
            enterVehicleAsDriver(lifePed, lifeCar);
            events.doorSlams++;
            AiDriver& a = ai[lifeCar];
            a = AiDriver();
            a.mode = DRIVE_LOT;
            a.lotPath[0] = Vec2(L.bay[2].x, L.z0 + 9.0f);
            a.lotPath[1] = gateIn;
            a.lotPath[2] = Vec2(gateX, L.laneZ + 1.0f);
            a.lotPath[3] = Vec2(gateX + 9.0f, L.laneZ);
            a.lotCount = 4; a.lotStep = 0; a.lotExit = true;
            a.exitFrom = L.laneFrom; a.exitTo = L.laneTo;
            lifePed = -1;
            lifeState = 2;
            lifeTimer = 40.0f;
        }
        break;
    }
    case 2:   // driving out; once it's in traffic it's just another patrol car
        if (lifeCar < 0 || ai[lifeCar].mode != DRIVE_LOT || lifeTimer <= 0.0f) { lifeCar = -1; lifeState = 3; lifeTimer = rng.range(50.0f, 90.0f); }
        break;
    case 3: {   // later, a cruiser comes back from patrol along the street and turns in
        if (lifeTimer > 0.0f) break;
        bool taken = false;
        for (int i = 0; i < MAX_VEHICLES; ++i) if (vehicles[i].active && (vehicles[i].pos - L.bay[2]).len() < 3.5f) taken = true;
        Vec2 start(gateX - 70.0f, L.laneZ);
        if (taken || (playerPos() - start).len() < 30.0f) { lifeTimer = 10.0f; break; }
        lifeCar = spawnParkedCruiser(MODEL_POLICE, start, dirHeading(Vec2(1, 0)));
        if (lifeCar < 0) { lifeTimer = 10.0f; break; }
        int cop = spawnPed(start, 0.0f, 0.0f);
        if (cop < 0) { vehicles[lifeCar].active = false; lifeCar = -1; lifeTimer = 10.0f; break; }
        makeCop(peds[cop]);
        enterVehicleAsDriver(cop, lifeCar);
        AiDriver& a = ai[lifeCar];
        a = AiDriver();
        a.mode = DRIVE_LOT;
        a.lotPath[0] = Vec2(gateX - 7.0f, L.laneZ);
        a.lotPath[1] = Vec2(gateX, L.z0 + 2.0f);
        a.lotPath[2] = Vec2(L.bay[2].x, L.z1 - 13.0f);
        a.lotPath[3] = L.bay[2];
        a.lotCount = 4; a.lotStep = 0; a.lotExit = false;
        lifeState = 4;
        lifeTimer = 60.0f;
        break;
    }
    case 4:   // parking; then the officer gets out
        if (lifeCar < 0) { lifeState = 0; lifeTimer = 30.0f; break; }
        if (ai[lifeCar].mode == DRIVE_PARKED || lifeTimer <= 0.0f) {
            Vehicle& car = vehicles[lifeCar];
            ai[lifeCar].mode = DRIVE_PARKED;
            int cop = car.driver;
            if (cop >= 0) {
                exitVehicle(cop);
                events.doorSlams++;
                lifePed = cop;
                lifeStep = 0;
            }
            lifeState = 5;
            lifeTimer = 60.0f;
        }
        break;
    case 5: {   // back inside (they disappear past the lobby door)
        if (lifePed < 0) { lifeState = 0; lifeTimer = rng.range(40.0f, 80.0f); break; }
        Vec2 pts[4] = {gateIn, gateOut, doorOut, doorIn};
        if (walk(pts, 4) || lifeTimer <= 0.0f) {
            peds[lifePed].active = false;
            lifePed = -1;
            lifeState = 0;
            lifeTimer = rng.range(40.0f, 80.0f);
        }
        break;
    }
    }
}

// ================================================================== end-of-tour report
void Game::beginShiftStats() {
    shiftStartScore = score; shiftStartArrests = arrests; shiftStartCitations = citations;
    shiftStartWarnings = warnings; shiftStartMistakes = mistakes; shiftStartEscapes = escapes;
    shiftStartMinutes = gameMinutesF();
    shiftCases = shiftBolos = shiftLeads = 0;
    shiftConvictions = shiftDismissed = 0;
    shiftAppealsWon = 0;
    shiftDrawn = shiftTased = shiftForceBad = 0;
}

void Game::openReport() {
    int pts = score - shiftStartScore, arr = arrests - shiftStartArrests, cit = citations - shiftStartCitations;
    int warn = warnings - shiftStartWarnings, bad = mistakes - shiftStartMistakes, esc = escapes - shiftStartEscapes;
    int hours = (int)((gameMinutesF() - shiftStartMinutes) / 60.0f);
    menu.id = MENU_REPORT;
    menu.selected = 0;
    menu.count = 0;
    snprintf(menu.title, sizeof(menu.title), "End of tour report - %s, Unit 27 (%d h)", rankShort(rank), hours);
    char t[64];
    snprintf(t, sizeof(t), "Arrests %d    Citations %d    Warnings %d", arr, cit, warn);
    addMenuItem(t, ACT_REPORT_INFO, false);
    // Night court: the arrests that hold up, and the ones thrown out
    snprintf(t, sizeof(t), "Court: %d case%s held, %d thrown out", arr, arr == 1 ? "" : "s", bad);
    addMenuItem(t, ACT_REPORT_INFO, false);
    snprintf(t, sizeof(t), "BOLO stops %d   Leads %d   Cases closed %d   Lost %d", shiftBolos, shiftLeads, shiftCases, esc);
    addMenuItem(t, ACT_REPORT_INFO, false);
    snprintf(t, sizeof(t), "Points this tour: %+d", pts);
    addMenuItem(t, ACT_REPORT_INFO, false);
    // Use of force: every time a weapon was pointed at someone, every taser hit
    if (shiftDrawn + shiftTased > 0) {
        snprintf(t, sizeof(t), "Use of force: drawn %d, taser %d %s", shiftDrawn % 1000, shiftTased % 1000,
                 shiftForceBad ? "(review)" : "(justified)");
        addMenuItem(t, ACT_REPORT_INFO, false);
    }
    // The lieutenant's word on it
    const char* word;
    int ltLine = -1;
    if (shiftForceBad > 0) word = "Lt.: \"Internal Affairs wants to see you about that taser. Don't make it a habit.\"";
    else if (bad >= 2) { word = "Lt.: \"Too many bad collars. Slow down, get it right.\""; ltLine = VO_LT_BAD; }
    else if (pts >= 800 || shiftCases > 0) { word = "Lt.: \"Outstanding tour. That goes in your file.\""; ltLine = VO_LT_OUTSTANDING; }
    else if (pts >= 300) { word = "Lt.: \"Solid work out there. Keep it up.\""; ltLine = VO_LT_SOLID; }
    else if (pts > 0) word = "Lt.: \"Quiet tour. They can't all be busy.\"";
    else word = "Lt.: \"I need more than that from you, officer.\"";
    addMenuItem(word, ACT_REPORT_INFO, false);
    if (ltLine >= 0) voiceRadio(ltLine);
    if (shiftConvictions + shiftDismissed > 0) {
        if (shiftAppealsWon > 0) snprintf(t, sizeof(t), "Night court: %d convicted (%d on appeal), %d dismissed", shiftConvictions % 1000, shiftAppealsWon % 1000, shiftDismissed % 1000);
        else snprintf(t, sizeof(t), "Night court: %d convicted, %d dismissed", shiftConvictions, shiftDismissed);
        addMenuItem(t, ACT_REPORT_INFO, false);
    }
    if (courtCount > 0 || appealsReady() > 0) {
        if (appealsReady() > 0) snprintf(t, sizeof(t), "Court: %d case%s and %d appeal%s waiting (GPS)", courtCount, courtCount == 1 ? "" : "s", appealsReady(), appealsReady() == 1 ? "" : "s");
        else snprintf(t, sizeof(t), "Court: %d case%s waiting (GPS to the courthouse)", courtCount, courtCount == 1 ? "" : "s");
        addMenuItem(t, ACT_COURT_GO, true);
    }
    if (evidenceHeld() > 0) {
        snprintf(t, sizeof(t), "Evidence not vouchered yet: %d item%s", evidenceHeld(), evidenceHeld() == 1 ? "" : "s");
        addMenuItem(t, ACT_REPORT_INFO, false);
    }
    addMenuItem("File it and keep working (save)", ACT_REPORT_SAVE, true);
    addMenuItem("Sign off and start the next tour", ACT_REPORT_SIGN_OFF, true);
    menu.selected = menu.count - 2;
}

// ================================================================== court
static const char* PC_TEXT[Game::PC_KINDS] = {
    "An open warrant came back on the ID", "Driving on a suspended / no license", "Failed the breath test",
    "A gun found when I searched them", "Drugs found when I searched them", "Stolen property in the search",
    "The plate came back stolen", "A witness statement: assault", "I saw them street racing"};

const char* Game::pcText(int pc) { return pc >= 0 && pc < PC_KINDS ? PC_TEXT[pc] : ""; }

int Game::evidenceHeld() const {
    int n = 0;
    for (int i = 0; i < courtCount; ++i) if (court[i].needsEvidence && !court[i].evidenceIn) n++;
    for (int i = 0; i < appealCount; ++i) if (appeals[i].kind == APPEAL_EVIDENCE && !appeals[i].evidenceIn) n++;
    return n;
}

void Game::startTestimony() {
    courtMiss = false; courtAt = 0; courtQ = 0; courtRight = 0;
    hearingAppeals = false;
    appealAt = 0;
    if (courtCount == 0 && appealsReady() > 0) { hearingAppeals = true; openAppealQuestion(); return; }
    openCourtQuestion();
}

// ================================================================== appeals
void Game::addAppeal(const CourtCase& c, int kind) {
    if (appealCount >= MAX_APPEALS) {   // the oldest one is dropped
        for (int i = 1; i < MAX_APPEALS; ++i) appeals[i - 1] = appeals[i];
        appealCount = MAX_APPEALS - 1;
    }
    Appeal& a = appeals[appealCount++];
    snprintf(a.name, sizeof(a.name), "%s", c.name);
    a.kind = kind;
    a.pc = c.pc;
    a.evidenceIn = false;
    a.ready = false;
    a.timer = kind == APPEAL_WITNESS ? rng.range(240.0f, 480.0f) : 0.0f;
}

int Game::appealsReady() const {
    int n = 0;
    for (int i = 0; i < appealCount; ++i) if (appeals[i].ready) n++;
    return n;
}

// A witness turns up (or doesn't); vouchered evidence makes an evidence appeal ready
void Game::manageAppeals(float dt) {
    for (int i = 0; i < appealCount; ++i) {
        Appeal& a = appeals[i];
        if (a.ready) continue;
        if (a.kind == APPEAL_EVIDENCE && a.evidenceIn) {
            a.ready = true;
            notice(2, "ADA: \"The evidence in People v. %s is logged now. We're appealing. See you in court.\"", a.name);
            addCadLog(1, "Appeal filed: People v. %s (evidence)", a.name);
            continue;
        }
        if (a.kind == APPEAL_WITNESS) {
            a.timer -= dt;
            if (a.timer > 0.0f) continue;
            if (rng.chance(0.6f)) {
                a.ready = true;
                notice(2, "ADA: \"A witness came forward in People v. %s. We're appealing the dismissal.\"", a.name);
                addCadLog(1, "Appeal filed: People v. %s (witness)", a.name);
            } else {
                notice(1, "ADA: \"Nothing new in People v. %s. The dismissal stands.\"", a.name);
                for (int k = i + 1; k < appealCount; ++k) appeals[k - 1] = appeals[k];
                appealCount--;
                --i;
            }
        }
    }
}

// The appeal: one question, what's new? Pick the evidence that's actually there.
void Game::openAppealQuestion() {
    while (appealAt < appealCount && !appeals[appealAt].ready) appealAt++;
    if (appealAt >= appealCount) {
        hearingAppeals = false;
        menu.id = MENU_NONE;
        // Heard appeals leave the list
        int k = 0;
        for (int i = 0; i < appealCount; ++i) if (!appeals[i].ready) appeals[k++] = appeals[i];
        appealCount = k;
        return;
    }
    const Appeal& a = appeals[appealAt];
    menu.id = MENU_COURT;
    menu.count = 0;
    snprintf(menu.title, sizeof(menu.title), "Appeal: The People v. %s", a.name);
    addMenuItem("Judge: \"The dismissal is on appeal. What's new, officer?\"", ACT_REPORT_INFO, false);
    static const char* OPTS[3] = {"The evidence is vouchered now", "A witness came forward", "I'd ask the court for leniency"};
    for (int i = 0; i < 3; ++i) addMenuItem(OPTS[i], ACT_APPEAL_A0 + i, true);
    appealAnswer = a.kind == APPEAL_EVIDENCE ? 0 : 1;
    menu.selected = 1;
}

void Game::appealAnswerPick(int option) {
    if (appealAt >= appealCount) { menu.id = MENU_NONE; return; }
    Appeal& a = appeals[appealAt];
    if (option == appealAnswer) {
        score += 30;
        shiftConvictions++;
        shiftAppealsWon++;
        say("Judge: \"With the new %s, the dismissal is reversed. Guilty.\" +30", a.kind == APPEAL_EVIDENCE ? "evidence" : "testimony");
        voiceRadio(VO_JUDGE_GUILTY);
        addCadLog(1, "Appeal won: People v. %s", a.name);
    } else {
        score -= 10;
        say("Judge: \"That's nothing new. Appeal denied.\" -10");
        addCadLog(2, "Appeal denied: People v. %s", a.name);
    }
    appealAt++;
    openAppealQuestion();
}

void Game::recordCourtCase(const Ped& s) {
    const Profile& p = s.profile;
    int pc = -1;
    if (p.idRan && p.warrant != WARRANT_NONE) pc = PC_WARRANT;
    else if (p.idRan && (p.license == LICENSE_SUSPENDED || p.license == LICENSE_NONE)) pc = PC_LICENSE;
    else if (p.breathTested && p.bac >= 0.08f) pc = PC_DUI;
    else if (p.searched && p.contraband == ITEM_GUN) pc = PC_GUN;
    else if (p.searched && p.contraband == ITEM_DRUGS) pc = PC_DRUGS;
    else if (p.searched && p.contraband == ITEM_STOLEN_GOODS) pc = PC_STOLEN;
    else if (p.plateRan && p.vehicleStolen) pc = PC_STOLEN_CAR;
    else if (p.statementTaken && p.assault) pc = PC_ASSAULT;
    else if (p.racing) pc = PC_RACING;
    else if (p.warrant != WARRANT_NONE) pc = PC_WARRANT;   // booked by the desk on a warrant you didn't run
    if (pc < 0) return;
    if (courtCount >= MAX_COURT) {   // the oldest case got pleaded out
        for (int i = 1; i < MAX_COURT; ++i) court[i - 1] = court[i];
        courtCount = MAX_COURT - 1;
    }
    CourtCase& c = court[courtCount++];
    p.fullName(c.name, sizeof(c.name));
    c.idRan = p.idRan;
    c.pc = pc;
    // Anything seized in a search has to be vouchered at the property window before trial
    c.needsEvidence = p.searched && p.contraband >= ITEM_DRUGS;
    c.evidenceIn = false;
}

// Two questions per case from the defense: did you run the ID, and what was your probable cause?
void Game::openCourtQuestion() {
    if (courtAt >= courtCount) {
        int n = courtCount;
        courtCount = 0;
        menu.id = MENU_NONE;
        notice(2, "Court's adjourned: %d of %d convicted.", courtRight, n);
        if (appealsReady() > 0) { hearingAppeals = true; appealAt = 0; openAppealQuestion(); }   // then the appeals
        return;
    }
    const CourtCase& c = court[courtAt];
    menu.id = MENU_COURT;
    menu.count = 0;
    snprintf(menu.title, sizeof(menu.title), "Court: The People v. %s", c.name);
    if (courtQ == 0) {
        addMenuItem("Defense: \"Did you run my client's ID before the arrest?\"", ACT_REPORT_INFO, false);
        addMenuItem("Yes, dispatch ran it", ACT_COURT_A0, true);
        addMenuItem("No, I didn't run it", ACT_COURT_A1, true);
        courtOpts[0] = 1; courtOpts[1] = 0; courtOpts[2] = -1;
        courtAnswer = c.idRan ? 0 : 1;
    } else {
        addMenuItem("Defense: \"What gave you probable cause to arrest?\"", ACT_REPORT_INFO, false);
        // The true reason and two others, in a shuffled order
        int a = c.pc, b = (a + 1 + (int)(rng.next() % (PC_KINDS - 1))) % PC_KINDS, d;
        do d = (int)(rng.next() % PC_KINDS); while (d == a || d == b);
        int order[3] = {a, b, d};
        for (int i = 2; i > 0; --i) { int j = (int)(rng.next() % (uint32_t)(i + 1)); int t = order[i]; order[i] = order[j]; order[j] = t; }
        for (int i = 0; i < 3; ++i) {
            courtOpts[i] = order[i];
            addMenuItem(PC_TEXT[order[i]], ACT_COURT_A0 + i, true);
            if (order[i] == a) courtAnswer = i;
        }
    }
    menu.selected = 1;
}

void Game::courtAnswerPick(int option) {
    if (courtAt >= courtCount) { menu.id = MENU_NONE; return; }
    const CourtCase& c = court[courtAt];
    bool right = option == courtAnswer;
    if (courtQ == 0) {
        courtQ = 1;
        courtMiss = !right;   // a wrong first answer already sinks it, but you still finish your testimony
        openCourtQuestion();
        return;
    }
    bool convicted = right && !courtMiss;
    courtMiss = false;
    bool noEvidence = convicted && c.needsEvidence && !c.evidenceIn;
    if (noEvidence) convicted = false;
    if (convicted) {
        int pts = c.evidenceIn ? 50 : 40;   // logged evidence makes for a stronger case
        courtRight++;
        shiftConvictions++;
        score += pts;
        say("Judge: \"Guilty. %s, the court thanks you for your testimony.\" +%d", rankShort(rank), pts);
        voiceRadio(VO_JUDGE_GUILTY);
    } else if (noEvidence) {
        shiftDismissed++;
        score -= 20;
        addAppeal(c, APPEAL_EVIDENCE);
        say("Defense: \"The evidence was never vouchered.\" Judge: \"Without the evidence, I have no choice. Case dismissed.\" -20");
        voiceRadio(VO_JUDGE_NOEVID);
    } else {
        shiftDismissed++;
        score -= 20;
        say("Judge: \"Your testimony doesn't match the record. Case dismissed.\" -20");
        addAppeal(c, APPEAL_WITNESS);
        voiceRadio(VO_JUDGE_MISMATCH);
    }
    addCadLog(convicted ? 1 : 2, "Court: People v. %s, %s", c.name, convicted ? "convicted" : "dismissed");
    courtAt++;
    courtQ = 0;
    openCourtQuestion();
}

// ================================================================== reminders
// Walked out of the precinct with seized items still on you: dispatch nudges you a few seconds later.
void Game::manageReminders(float dt) {
    int pr = world.precinctInterior;
    if (pr >= 0 && lastInterior == pr && playerInterior != pr && evidenceHeld() > 0) evidenceRemind = 5.0f;
    lastInterior = playerInterior;
    if (evidenceRemind > 0.0f) {
        evidenceRemind -= dt;
        if (playerInterior == pr || evidenceHeld() == 0) evidenceRemind = 0.0f;
        else if (evidenceRemind <= 0.0f) {
            voiceRadio(VO_DSP_EVIDENCE);
            events.radioChirps++;
            notice(1, "Dispatch: Twenty-seven, reminder: you've got evidence that still needs vouchering (evidence window, precinct).");
        }
    }
}
