// Accountability and aftercare: the bodycam (and its replays on the CAD), Internal Affairs,
// hurt prisoners checked at Hudson General before booking, and the night thefts at the impound yard.
#include "Game.h"
#include <stdio.h>
#include <string.h>

// ================================================================== bodycam
// Four frames a second: the officer and the six nearest people (what they are: subject / cop / other).
void Game::updateBodycam(float dt) {
    bodyTimer += dt;
    if (bodyTimer < 0.25f) return;
    bodyTimer -= 0.25f;
    const Ped& me = peds[playerPed];
    BodyFrame& f = bodyRing[bodyHead % BODY_FRAMES];
    f.me = playerPos();
    f.yaw = playerInCar() ? vehicles[playerCar].heading : camYaw;
    f.n = 0;
    float dist[6];
    for (int i = 0; i < MAX_PEDS; ++i) {
        const Ped& p = peds[i];
        if (!p.active || p.isPlayer || p.vehicle >= 0 || p.underground != me.underground) continue;
        float d = (p.pos - f.me).len();
        if (d > 40.0f) continue;
        int slot = f.n < 6 ? f.n++ : -1;
        if (slot < 0) {   // replace the farthest
            int far = 0;
            for (int k = 1; k < 6; ++k) if (dist[k] > dist[far]) far = k;
            if (dist[far] <= d) continue;
            slot = far;
        }
        dist[slot] = d;
        f.p[slot] = p.pos;
        f.id[slot] = i;
        f.kind[slot] = (uint8_t)(p.isCop ? 3 : (i == pursuitPed || i == stopPed || i == calloutPed || i == coverTarget ? 1 : 2));
    }
    bodyHead++;
    // Finish a clip: copy the last frames once the 4 seconds after the event are in
    if (clipPending >= 0 && --clipPending < 0) {
        BodyClip& c = clips[0];
        int n = bodyHead < CLIP_FRAMES ? bodyHead : CLIP_FRAMES;
        for (int k = 0; k < n; ++k) c.f[k] = bodyRing[(bodyHead - n + k) % BODY_FRAMES];
        c.frames = n;
        c.eventFrame = n - 1 - 16;
        if (c.eventFrame < 0) c.eventFrame = 0;
    }
}

void Game::bodycamEvent(int subject, bool taser, bool unjustified, const char* caption) {
    if (clipPending >= 0) {   // already recording one: a taser shot upgrades the clip
        if (taser) { clips[0].taser = true; clips[0].unjustified = clips[0].unjustified || unjustified; snprintf(clips[0].caption, sizeof(clips[0].caption), "%s", caption); }
        return;
    }
    for (int k = BODY_CLIPS - 1; k > 0; --k) clips[k] = clips[k - 1];
    BodyClip& c = clips[0];
    c.frames = 0;
    c.eventFrame = 0;
    c.subject = subject;
    c.taser = taser;
    c.unjustified = unjustified;
    c.minutes = gameMinutes() % 1440;
    snprintf(c.caption, sizeof(c.caption), "%s", caption);
    if (clipCount < BODY_CLIPS) clipCount++;
    clipPick = 0;
    clipPending = 16;   // 4 more seconds
}

// ================================================================== Internal Affairs
// After an unjustified use of force an investigator waits in the interview room. Tell it straight
// (a reprimand), defend it (the bodycam disagrees: suspended for the rest of the tour), or ask for a
// union rep (come back later).
void Game::manageIA(float dt) {
    (void)dt;
    int pr = world.precinctInterior;
    if (pr < 0) return;
    float d = (playerPos() - world.interiors[pr].doorPos()).len();
    if (!iaPending || d > 100.0f) {
        if (iaPed >= 0) { peds[iaPed].active = false; iaPed = -1; }
        if (!iaPending) iaTold = false;
        return;
    }
    if (iaPed >= 0 && !peds[iaPed].active) iaPed = -1;
    if (iaPed < 0) {
        Vec2 at = precinctPoint(world.interviewU, world.interviewD + 1.95f);   // the chair across the table
        int p = spawnPed(at, 0.0f, 0.0f);
        if (p >= 0) {
            Ped& s = peds[p];
            s.state = PED_STAFF;
            s.pose = 1;
            s.interior = pr;
            s.target = at;
            s.homeHeading = s.heading = dirHeading(world.interiors[pr].inward * -1.0f);
            s.outfit = s.female ? OUTFIT_F_COAT : OUTFIT_SUIT;
            s.shirt[0] = 46; s.shirt[1] = 48; s.shirt[2] = 56;
            s.pants[0] = 46; s.pants[1] = 48; s.pants[2] = 56;
            if (s.hairStyle == HAIR_CAP) s.hairStyle = HAIR_SHORT;
            s.interview = 2;   // not a prisoner interview
            iaPed = p;
        }
    }
    if (!iaTold && playerInterior == pr) {
        iaTold = true;
        say("Desk Sgt.: \"Internal Affairs is waiting for you in the interview room. Good luck.\"");
        snprintf(objective, sizeof(objective), "Internal Affairs wants to talk: the interview room, back corridor.");
    }
    if (playerInterior == pr && !playerInCar() && menu.id == MENU_NONE && !prompt[0] && interviewPed < 0 &&
        (peds[playerPed].pos - precinctPoint(world.interviewU, world.interviewD)).len() < 1.4f) {
        snprintf(prompt, sizeof(prompt), "Cross: Sit down with Internal Affairs");
        if (pressed(&Input::cross)) { inputEaten = true; openIA(); }
    }
}

void Game::openIA() {
    menu.id = MENU_IA;
    menu.selected = 0;
    menu.count = 0;
    snprintf(menu.title, sizeof(menu.title), "Internal Affairs - Sgt. Halloran");
    const BodyClip* c = 0;
    for (int k = 0; k < clipCount; ++k) if (clips[k].unjustified) { c = &clips[k]; break; }
    if (c) say("IA: \"We pulled your bodycam, %02d:%02d. %s. Walk me through it.\"", c->minutes / 60, c->minutes % 60, c->caption);
    else say("IA: \"Sit down, officer. Use-of-force complaint. Walk me through it.\"");
    addMenuItem("Tell it straight: he wasn't a threat", ACT_IA_HONEST, true);
    addMenuItem("He was a threat. I had to.", ACT_IA_DEFEND, true);
    addMenuItem("I want my union rep first", ACT_IA_REP, true);
}

void Game::iaAnswer(int action) {
    menu.id = MENU_NONE;
    if (action == ACT_IA_REP) {
        say("IA: \"Your right. We'll be here when you're ready.\"");
        return;
    }
    iaPending = false;
    shiftForceBad = 0;
    objective[0] = 0;
    if (action == ACT_IA_HONEST) {
        score = score > 50 ? score - 50 : 0;
        say("IA: \"I appreciate the honesty. Written reprimand, retraining on the taser. Don't let me see you again.\"");
        notice(1, "Internal Affairs: written reprimand (-50).");
        addCadLog(2, "IA: written reprimand");
    } else {
        score = score > 200 ? score - 200 : 0;
        say("IA: \"That's not what your bodycam shows. You're suspended for the rest of the tour. Badge and gun.\"");
        notice(3, "Internal Affairs: suspended for the rest of the tour (-200).");
        addCadLog(2, "IA: suspended, tour ended");
        // The tour is over: back for the next one
        int m = (int)fmodf(gameMinutesF(), 1440.0f);
        bool day = m >= 5 * 60 && m < 20 * 60;
        startShift(day ? 22 * 60 : 8 * 60);
        shiftsWorked++;
        saveRequested = true;
    }
}

// ================================================================== prisoners at Hudson General
bool Game::prisonerNeedsMedical() const {
    int who[2] = {custodyPed, partnerCustodyPed};
    for (int k = 0; k < 2; ++k)
        if (who[k] >= 0 && peds[who[k]].active && peds[who[k]].needsMedical) return true;
    return false;
}

// Stop at the ER bay with a hurt prisoner in the back: hand them over (Cross). The hospital police
// keep them on a bed while the doctor looks at them; once they're cleared, collect them inside.
void Game::manageMedical(float dt) {
    int hr = world.hospitalInterior;
    if (hr < 0) return;
    const Interior& er = world.interiors[hr];
    if (medStage == 0) {
        if (!playerInCar() || menu.id != MENU_NONE || prompt[0]) return;
        Vehicle& car = vehicles[playerCar];
        if ((car.pos - hospitalBay()).len() > 25.0f || car.speed() > 1.5f) return;
        int who = -1;
        if (custodyPed >= 0 && peds[custodyPed].state == PED_IN_CUSTODY && peds[custodyPed].needsMedical) who = custodyPed;
        else if (partnerCustodyPed >= 0 && peds[partnerCustodyPed].state == PED_IN_CUSTODY && peds[partnerCustodyPed].needsMedical) who = partnerCustodyPed;
        if (who < 0) return;
        snprintf(prompt, sizeof(prompt), "Cross: Hand your hurt prisoner to the ER");
        if (!pressed(&Input::cross)) return;
        inputEaten = true;
        if (car.rearPassenger == who) car.rearPassenger = -1;
        if (car.rearPassenger2 == who) car.rearPassenger2 = -1;
        if (custodyPed == who) custodyPed = -1;
        if (partnerCustodyPed == who) partnerCustodyPed = -1;
        // On the free bed nearest the station, with a hospital cop beside it
        int bed = 1;
        if (erPatient >= 0) for (int k = 0; k < 3; ++k) if ((peds[erPatient].pos - er.toWorld(world.bedU[k], world.bedD[k])).len() > 1.5f) { bed = k; break; }
        Ped& p = peds[who];
        p.vehicle = -1;
        p.state = PED_STAFF;
        p.pose = 1;
        p.interior = hr;
        p.target = p.pos = er.toWorld(world.bedU[bed] + 0.1f, world.bedD[bed]);
        p.homeHeading = p.heading = dirHeading(er.inward * -1.0f);
        p.interview = 2;
        medPed = who;
        int g = spawnPed(er.toWorld(world.bedU[bed] + 1.0f, world.bedD[bed] - 1.0f), 0.0f, 0.0f);
        if (g >= 0) {
            Ped& s = peds[g];
            makeCop(s);
            s.state = PED_STAFF;
            s.interior = hr;
            s.target = s.pos;
            s.homeHeading = s.heading = dirHeading(er.across * -1.0f);
            s.interview = 2;
            medGuard = g;
        }
        medStage = 1;
        medTimer = 25.0f;
        say("Hospital police: \"We've got him, officer. Give the doc a few minutes.\"");
        notice(1, "Your prisoner is being treated at Hudson General. Collect him in the ER when he's cleared.");
        snprintf(objective, sizeof(objective), "Wait for your prisoner to be cleared, then collect him in the ER.");
        hasWaypoint = false;
        return;
    }
    if (medPed < 0 || !peds[medPed].active) { medStage = 0; medPed = -1; if (medGuard >= 0) { peds[medGuard].active = false; medGuard = -1; } return; }
    if (medStage == 1) {
        medTimer -= dt;
        if (medTimer <= 0.0f) {
            medStage = 2;
            peds[medPed].needsMedical = false;
            notice(2, "Hudson General: your prisoner is cleared. Pick him up in the ER.");
            snprintf(objective, sizeof(objective), "Collect your cleared prisoner in Hudson General's ER.");
            hasWaypoint = true;
            waypoint = world.hospitalDoor;
        }
        return;
    }
    // Stage 2: walk up to the bed and take him back
    if (playerInCar() || menu.id != MENU_NONE || prompt[0] || custodyPed >= 0) return;
    Ped& p = peds[medPed];
    if ((peds[playerPed].pos - p.pos).len() > 2.0f) return;
    snprintf(prompt, sizeof(prompt), "Cross: Take your prisoner back (cleared)");
    if (!pressed(&Input::cross)) return;
    inputEaten = true;
    p.state = PED_CUFFED;
    p.pose = 0;
    p.interior = -1;
    p.escortedBy = 0;
    custodyPed = medPed;
    medPed = -1;
    medStage = 0;
    if (medGuard >= 0) { peds[medGuard].active = false; medGuard = -1; }
    events.cuffs++;
    say("Hospital police: \"He's all yours. Watch his left arm.\"");
    snprintf(objective, sizeof(objective), "Put your prisoner in the car and take him to the precinct.");
    hasWaypoint = true;
    waypoint = world.precinctDropoff();
}

// ================================================================== the impound yard at night
void Game::manageYardTheft(float dt) {
    const World::Yard& Y = world.yard;
    if (!Y.valid) return;
    Vec2 mid((Y.x0 + Y.x1) * 0.5f, (Y.z0 + Y.z1) * 0.5f);
    float gx = (Y.gate0 + Y.gate1) * 0.5f;
    if (yardTheftStage == 0) {
        yardTheftTimer -= dt;
        if (yardTheftTimer > 0.0f) return;
        yardTheftTimer = rng.range(420.0f, 720.0f);
        if (!lateNight() || calloutState != CO_IDLE || pursuit || stopStage != STOP_NONE || custodyPed >= 0) return;
        yardTheftStage = 1;
        events.radioChirps++;
        notice(1, "Dispatch: Unit 27, alarm at the Hudson Towing impound yard, Northport. Possible break-in. Code 2.");
        addCadLog(1, "Alarm: Hudson Towing impound yard");
        hasWaypoint = true;
        waypoint = Vec2(gx, Y.z0 - 3.0f);
        yardTheftTimer = 600.0f;   // gives up if you never go
        return;
    }
    if (yardTheftStage == 1) {
        yardTheftTimer -= dt;
        if (yardTheftTimer <= 0.0f) { yardTheftStage = 0; yardTheftTimer = 600.0f; return; }
        if ((playerPos() - mid).len() > 75.0f) return;
        // He's in one of the impounded cars and rams out through the gate as you arrive
        int slot = -1;
        for (int k = 7; k >= towedCount; --k) if (yardCar[k] >= 0 && vehicles[yardCar[k]].driver < 0 && !vehicles[yardCar[k]].disabled()) { slot = k; break; }
        if (slot < 0) return;
        int v = yardCar[slot];
        yardCar[slot] = -1;
        yardReleased |= (uint8_t)(1 << slot);
        Vehicle& car = vehicles[v];
        float laneZ = Y.z0 - World::ROAD_HALF - World::SIDEWALK + World::LANE_OFFSET;
        car.pos = Vec2(gx + 3.0f, laneZ);
        car.heading = dirHeading(Vec2(1.0f, 0.0f));
        car.vel = car.forward() * 8.0f;
        car.dent[Vehicle::DENT_FRONT] = maxf(car.dent[Vehicle::DENT_FRONT], 0.25f);   // through the gate
        int p = spawnPed(car.pos, car.heading, 0.9f);
        if (p < 0) return;
        Ped& t = peds[p];
        t.profile.vehicleStolen = false;
        t.profile.warrant = WARRANT_FELONY;
        t.profile.attitude = ATT_HOSTILE;
        t.profile.fleeChance = 1.0f;
        enterVehicleAsDriver(p, v);
        int s = (int)floorf(laneZ / World::STREET_SPACING + 0.5f), a = World::RIVER_COL + 2;
        initAiOnLane(v, Node{a, s}, Node{a + 1, s});
        events.crash = maxf(events.crash, 9.0f);
        events.crashPos = car.pos;
        say("*A car smashes out through the impound gate!*");
        notice(1, "Dispatch: Twenty-seven, he's taking a car out of the yard!");
        startPursuit(v, -1);
        yardTheftStage = 0;
    }
}
