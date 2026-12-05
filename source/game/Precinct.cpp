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
    // An address a few blocks away: the front door of a building on the street
    Vec2 me = playerPos();
    int best = -1;
    float bestScore = 1e9f;
    for (int i = 0; i < world.buildingCount; ++i) {
        const Building& bd = world.buildings[i];
        if (bd.style == STYLE_PRECINCT) continue;
        Vec2 c((bd.minX + bd.maxX) * 0.5f, (bd.minZ + bd.maxZ) * 0.5f);
        float d = (c - me).len();
        if (d < 220.0f || d > 600.0f) continue;
        float sc = absf(d - 380.0f) + rng.range(0.0f, 150.0f);
        if (sc < bestScore) { bestScore = sc; best = i; }
    }
    if (best < 0) { notice(1, "Detectives: we'll follow that lead up ourselves."); return; }
    const Building& bd = world.buildings[best];
    float mx = (bd.minX + bd.maxX) * 0.5f;
    caseAddr = world.streetSide(bd) < 0 ? Vec2(mx, bd.minZ - 1.2f) : Vec2(mx, bd.maxZ + 1.2f);
    caseType = type;
    caseStage = 1;
    casePed = -1;
    world.describeLocation(caseAddr, caseWhere, sizeof(caseWhere));
    hasWaypoint = true;
    waypoint = caseAddr;
    snprintf(objective, sizeof(objective), "Case: search the address near %.48s (Cross at the door).", caseWhere);
    addCadLog(1, "Case opened: address near %s", caseWhere);
    notice(2, "Lead! +25. Detectives want the address near %s checked. Marked on the GPS.", caseWhere);
}

void Game::searchCaseAddress() {
    // What's behind the door points at the second suspect, a few blocks further on
    Node n, nb;
    if (!world.randomNodeNear(rng, caseAddr, 200.0f, 400.0f, &n, &nb)) n = world.nearestNode(caseAddr);
    Vec2 spot = world.nodePos(n) + Vec2(World::ROAD_HALF + 2.0f, World::ROAD_HALF + 2.0f);
    casePed = spawnPed(spot, rng.range(0.0f, TWO_PI), 1.0f);
    if (casePed < 0) { notice(1, "Nobody home. The case stays open."); return; }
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
        say("You find a spare key and a garage receipt made out to %s. Last seen near %s.", name, caseWhere);
    else if (caseType == CALLOUT_WAREHOUSE)
        say("Packaging and a ledger. The supplier is %s, working the corner near %s.", name, caseWhere);
    else
        say("A burner phone on the table. Last text, from %s: \"Meet me near %s.\"", name, caseWhere);
    caseStage = 2;
    // The GPS gets the area, not the exact spot
    waypoint = spot + Vec2(rng.range(-20.0f, 20.0f), rng.range(-20.0f, 20.0f));
    hasWaypoint = true;
    snprintf(objective, sizeof(objective), "Case: find %.28s near %.44s, bring them in.", name, caseWhere);
    addCadLog(1, "Case: suspect %s, felony warrant, near %s", name, caseWhere);
    score += 10;
}

void Game::closeCase() {
    score += 150;
    caseStage = 0;
    casePed = -1;
    shiftCases++;
    notice(2, "Case closed! Detectives send their thanks. +150");
    addCadLog(1, "Case closed");
}

void Game::manageCase(float dt) {
    (void)dt;
    if (caseStage == 1) {
        Vec2 me = peds[playerPed].pos;
        if (!playerInCar() && (me - caseAddr).len() < 2.5f && menu.id == MENU_NONE && !prompt[0]) {
            snprintf(prompt, sizeof(prompt), "Cross: Search the address");
            if (pressed(&Input::cross) && !inputEaten) { inputEaten = true; searchCaseAddress(); }
        }
    } else if (caseStage == 2) {
        if (casePed < 0 || !peds[casePed].active) {
            caseStage = 0;
            casePed = -1;
            notice(1, "The case went cold.");
            addCadLog(2, "Case gone cold");
        }
    }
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
        if (playerInterior == pr && (peds[playerPed].pos - podium).len() < 5.0f) {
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
    Vec2 mapAt = precinctPoint(world.podiumU - 2.1f, world.podiumD - 1.2f), boloAt = precinctPoint(world.podiumU + 2.1f, world.podiumD - 1.2f);
    if (briefingStage == 1) {
        lt.homeHeading = dirHeading(mapAt - lt.pos);
        lt.waveTimer = 3.5f;
        say("Lt. Moran: \"Alright, listen up. Twenty-seven, you've got %s.\"", SECTORS[rng.next() % 4]);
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
        addCadLog(1, "BOLO %s %s %s (%s)", col, modelName(boloModel), boloPlate, boloReason);
        briefingTimer = 5.5f;
        briefingStage = 3;
    } else {
        lt.homeHeading = dirHeading(room.inward);
        lt.waveTimer = 1.2f;
        say("Lt. Moran: \"That's it. Be safe out there. Dismissed.\"");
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
            static const char* L4[4] = {"Desk Sgt. (phone): \"Twenty-seven, Sergeant Ruiz... No ma'am, that's a 311 call.\"",
                                        "Desk Sgt. (phone): \"Twenty-seven... Yeah, he's here. Hold on.\"",
                                        "Desk Sgt. (phone): \"Precinct... Your car was towed, sir, not stolen.\"",
                                        "Desk Sgt. (phone): \"Twenty-seven. Uh-huh. I'll send a car when one frees up.\""};
            say("%s", L4[rng.next() % 4]);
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
    // The lieutenant's word on it
    const char* word;
    if (bad >= 2) word = "Lt.: \"Too many bad collars. Slow down, get it right.\"";
    else if (pts >= 800 || shiftCases > 0) word = "Lt.: \"Outstanding tour. That goes in your file.\"";
    else if (pts >= 300) word = "Lt.: \"Solid work out there. Keep it up.\"";
    else if (pts > 0) word = "Lt.: \"Quiet tour. They can't all be busy.\"";
    else word = "Lt.: \"I need more than that from you, officer.\"";
    addMenuItem(word, ACT_REPORT_INFO, false);
    addMenuItem("File it and keep working (save)", ACT_REPORT_SAVE, true);
    addMenuItem("Sign off and start the next tour", ACT_REPORT_SIGN_OFF, true);
    menu.selected = menu.count - 2;
}
