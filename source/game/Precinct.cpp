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

// A tip turns into a call: right away if we're free, otherwise as soon as we are.
void Game::giveLead(int type, const char* tip) {
    score += 25;
    addCadLog(1, "Interview lead: %s", tip);
    if (calloutState != CO_IDLE) {
        pendingLead = type;
        notice(2, "Lead noted (+25). Dispatch will send it when you're clear.");
        return;
    }
    offerCallout(type);
    snprintf(callNarrative[0], sizeof(callNarrative[0]), "Prisoner tip: %s", tip);
    notice(2, "Lead! +25. Dispatch has the call ready (Select to respond).");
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
    if (briefingStage == 1) {
        say("Lt. Moran: \"Alright, listen up. Twenty-seven, you've got %s.\"", SECTORS[rng.next() % 4]);
        briefingTimer = 4.5f;
        briefingStage = 2;
    } else if (briefingStage == 2) {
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
