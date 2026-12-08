// Accountability and aftercare: the bodycam (and its replays on the CAD), Internal Affairs,
// hurt prisoners checked at Hudson General before booking, and the night thefts at the impound yard.
#include "Game.h"
#include <stdio.h>
#include <string.h>

// ================================================================== bodycam
// Four frames a second: the officer and the six nearest people (what they are: subject / cop / other).
void Game::updateBodycam(float dt) {
    // A hard hit in the cruiser starts a dashcam clip (checked every frame: a crash lasts one frame)
    lastDashCrash = maxf(0.0f, lastDashCrash - dt);
    if (playerInCar() && events.crash > 10.0f && lastDashCrash <= 0.0f && (events.crashPos - vehicles[playerCar].pos).len() < 6.0f) {
        lastDashCrash = 20.0f;
        int other = -1;
        float best = 8.0f;
        for (int v = 0; v < MAX_VEHICLES; ++v)
            if (vehicles[v].active && v != playerCar && (vehicles[v].pos - events.crashPos).len() < best) { best = (vehicles[v].pos - events.crashPos).len(); other = v; }
        dashcamEvent(other, other >= 0 ? "Collision with another vehicle" : "Collision");
    }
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
    // The nearest cars (for the dashcam view)
    f.cn = 0;
    float cd[6];
    for (int v = 0; v < MAX_VEHICLES; ++v) {
        const Vehicle& c = vehicles[v];
        if (!c.active || (playerInCar() && v == playerCar) || c.carriedBy >= 0) continue;
        float d = (c.pos - f.me).len();
        if (d > 60.0f) continue;
        int slot = f.cn < 6 ? f.cn++ : -1;
        if (slot < 0) {
            int far = 0;
            for (int k = 1; k < 6; ++k) if (cd[k] > cd[far]) far = k;
            if (cd[far] <= d) continue;
            slot = far;
        }
        cd[slot] = d;
        f.c[slot] = c.pos; f.ch[slot] = c.heading; f.cid[slot] = v;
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

void Game::dashcamEvent(int vehicle, const char* caption) {
    if (clipPending >= 0) return;   // already recording
    bodycamEvent(vehicle, false, false, caption);
    clips[0].dash = true;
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
    c.dash = false;
    c.reviewed = false;
    c.minutes = gameMinutes() % 1440;
    snprintf(c.caption, sizeof(c.caption), "%s", caption);
    if (clipCount < BODY_CLIPS) clipCount++;
    clipPick = 0; clipShown = -1;
    clipPending = 16;   // 4 more seconds
}

// ================================================================== Internal Affairs
// After an unjustified use of force an investigator waits in the interview room. Tell it straight
// (a reprimand), defend it (the bodycam disagrees: suspended for the rest of the tour), or ask for a
// union rep (come back later).
void Game::manageIA(float dt) {
    int pr = world.precinctInterior;
    if (pr < 0) return;
    float d = (playerPos() - world.interiors[pr].doorPos()).len();
    // The union delegate's way in: the front door, around the desk, through the squad room
    // to the interview room (he walks it backwards to leave)
    const Interior& room = world.interiors[pr];
    float dc = room.width * 0.5f, id0 = room.depth - 4.6f;
    const Vec2 route[8] = {
        precinctPoint(room.doorU, 1.2f), precinctPoint(dc + 5.7f, 5.0f), precinctPoint(dc + 5.7f, 8.6f),
        precinctPoint(dc + 4.2f, 8.8f), precinctPoint(dc + 4.2f, 10.6f), precinctPoint(dc + 0.6f, 11.3f),
        precinctPoint(dc, id0 + 0.6f), precinctPoint(world.interviewU + 1.1f, world.interviewD + 0.6f)};
    if (repLeavingPed >= 0) {
        Ped& s = peds[repLeavingPed];
        if (!s.active) repLeavingPed = -1;
        else {
            if ((s.pos - route[repLeaveStep]).len() < 0.5f) repLeaveStep--;
            if (repLeaveStep < 0 || d > 100.0f) { s.active = false; repLeavingPed = -1; }   // out the door
            else { s.state = PED_GOTO; s.target = route[repLeaveStep]; }
        }
    }
    if (!iaPending || d > 100.0f) {
        if (iaPed >= 0) { peds[iaPed].active = false; iaPed = -1; }
        if (iaRepPed >= 0) { peds[iaRepPed].active = false; iaRepPed = -1; }
        if (!iaPending) { iaTold = false; iaRep = 0; }
        else if (iaRep >= 2) { iaRep = 1; iaRepTimer = 5.0f; }   // he comes back when you do
        return;
    }
    // The union delegate: on his way after you ask for him, walks in through the front door,
    // then waits by the table
    if (iaRep == 1) {
        iaRepTimer -= dt;
        if (iaRepTimer <= 0.0f && playerInterior == pr) {
            int p = spawnPed(route[0], dirHeading(room.inward), 0.0f);
            if (p >= 0) {
                Ped& s = peds[p];
                s.state = PED_GOTO;
                s.interior = pr;
                s.target = route[1];
                s.outfit = OUTFIT_SUIT;
                s.shirt[0] = 92; s.shirt[1] = 70; s.shirt[2] = 50;   // brown suit
                s.pants[0] = 92; s.pants[1] = 70; s.pants[2] = 50;
                if (s.hairStyle == HAIR_CAP) s.hairStyle = HAIR_SHORT;
                s.interview = 2;
                iaRepPed = p;
                iaRep = 3;
                iaRepStep = 1;
                iaRepTimer = 40.0f;   // if he gets stuck on the way, he's simply there
                say("Desk Sgt.: \"Your PBA delegate just walked in. Russo. He's headed back to the interview room.\"");
            }
        }
    }
    if (iaRep == 3 && iaRepPed >= 0) {
        Ped& s = peds[iaRepPed];
        iaRepTimer -= dt;
        if ((s.pos - route[iaRepStep]).len() < 0.5f && iaRepStep < 7) iaRepStep++;
        s.state = PED_GOTO;
        s.target = route[iaRepStep];
        if ((iaRepStep == 7 && (s.pos - route[7]).len() < 0.5f) || iaRepTimer <= 0.0f) {
            s.pos = s.target = route[7];
            s.state = PED_STAFF;
            s.pose = 0;
            s.vel = Vec2(0, 0);
            s.homeHeading = s.heading = dirHeading((precinctPoint(world.interviewU, world.interviewD) - route[7]).normalized());
            iaRep = 2;
        }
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
    if (playerInterior == pr && !playerInCar() && menu.id == MENU_NONE && !prompt[0] && interviewPed < 0 && !inputEaten &&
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
    if (iaRep == 2) {
        say("Delegate Russo: \"Don't say a word you don't have to. Let me handle this.\"");
        addMenuItem("Let the delegate do the talking", ACT_IA_REP_TALK, true);
    }
    addMenuItem("Tell it straight: he wasn't a threat", ACT_IA_HONEST, true);
    addMenuItem("He was a threat. I had to.", ACT_IA_DEFEND, true);
    if (iaRep == 0) addMenuItem("I want my union rep first", ACT_IA_REP, true);
}

void Game::iaAnswer(int action) {
    menu.id = MENU_NONE;
    inputEaten = true;   // the Cross that picked this mustn't sit you straight back down
    if (action == ACT_IA_REP) {
        say("IA: \"Your right. We'll wait.\" Desk Sgt.: \"I'll call the PBA. Give him a minute.\"");
        iaRep = 1;
        iaRepTimer = 45.0f;
        snprintf(objective, sizeof(objective), "Wait for your union delegate, then sit down with IA again.");
        return;
    }
    iaPending = false;
    shiftForceBad = 0;
    objective[0] = 0;
    if (iaRepPed >= 0) {   // he walks back out
        if (repLeavingPed >= 0) peds[repLeavingPed].active = false;
        repLeavingPed = iaRepPed;
        repLeaveStep = 6;
        peds[iaRepPed].state = PED_GOTO;
        iaRepPed = -1;
    }
    bool withRep = iaRep == 2;
    iaRep = 0;
    if (action == ACT_IA_REP_TALK && withRep) {
        if (iaReprimands == 0) {
            score = score > 20 ? score - 20 : 0;
            say("Delegate Russo: \"Clean jacket, split-second call, he owns it.\" IA: \"Fine. Verbal counseling, nothing in the file.\"");
            notice(1, "Internal Affairs: counseling, nothing in your file (-20).");
            addCadLog(2, "IA: verbal counseling (PBA delegate present)");
        } else {
            iaReprimands++;
            score = score > 50 ? score - 50 : 0;
            say("Delegate Russo: \"With what's already in your file, this is the best I could get.\" IA: \"Written reprimand.\"");
            notice(1, "Internal Affairs: written reprimand (-50). Your delegate kept it from going further.");
            addCadLog(2, "IA: written reprimand (PBA delegate present)");
        }
        return;
    }
    if (action == ACT_IA_HONEST) {
        iaReprimands++;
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
        medEscapeRolled = false;
        say("Hospital police: \"We've got him, officer. Give the doc a few minutes.\"");
        notice(1, "Your prisoner is being treated at Hudson General. Collect him in the ER when he's cleared.");
        snprintf(objective, sizeof(objective), "Wait for your prisoner to be cleared, then collect him in the ER.");
        hasWaypoint = false;
        return;
    }
    if (medPed < 0 || !peds[medPed].active) { medStage = 0; medPed = -1; if (medGuard >= 0) { peds[medGuard].active = false; medGuard = -1; } return; }
    // Left alone at the ER for long, a prisoner may slip past the hospital cop
    if (!medEscapeRolled && (playerPos() - world.hospitalDoor).len() > 90.0f) {
        medEscapeRolled = true;
        if (rng.chance(0.3f)) {
            Ped& p = peds[medPed];
            p.state = PED_FLEEING;
            p.pose = 0;
            p.interior = -1;
            p.pos = world.hospitalDoor + world.hospitalOut * 2.0f;
            p.stamina = 1.0f;
            p.resisted = true;
            p.needsMedical = false;
            p.profile.warrant = WARRANT_FELONY;   // escape from custody
            if (medGuard >= 0) { peds[medGuard].active = false; medGuard = -1; }
            medPed = -1;
            medStage = 0;
            events.radioChirps++;
            notice(3, "Hospital police: \"Twenty-seven, your prisoner just ran out of the ER! Heading for the street!\"");
            addCadLog(2, "Prisoner escaped from Hudson General ER");
            objective[0] = 0;
            int idx = -1;
            for (int i = 0; i < MAX_PEDS; ++i) if (&peds[i] == &p) idx = i;
            if (idx >= 0) { startPursuit(-1, idx); hasWaypoint = true; waypoint = world.hospitalDoor; }
            return;
        }
    }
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

// ================================================================== citizens at the desk
// How you treated people comes back: a warning instead of a ticket now and then earns a thank-you,
// a ticket sometimes a complaint, a bad arrest or an unjustified use of force always a complaint.
int Game::roomNeededSoon(const uint8_t* loaded) const {
    if (playerInterior >= 0 && playerInterior < world.interiorCount && !loaded[playerInterior]) return playerInterior;
    Vec2 p = playerPos();
    int best = -1;
    float bestD = 35.0f;   // a few seconds' walk, or a second or two in the car
    for (int i = 0; i < world.interiorCount; ++i) {
        if (loaded[i]) continue;
        float d = (world.interiors[i].doorPos() - p).len();
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

void Game::manageCitizens(float dt) {
    (void)dt;
    if (warnings > seenWarnings) { for (int k = seenWarnings; k < warnings; ++k) if (rng.chance(0.3f)) thanksDue++; seenWarnings = warnings; }
    if (citations > seenCitations) { for (int k = seenCitations; k < citations; ++k) if (rng.chance(0.12f)) complaintsDue++; seenCitations = citations; }
    if (mistakes > seenMistakes) { for (int k = seenMistakes; k < mistakes; ++k) if (rng.chance(0.5f)) complaintsDue++; seenMistakes = mistakes; }
    if (thanksDue > 3) thanksDue = 3;
    if (complaintsDue > 3) complaintsDue = 3;
    int pr = world.precinctInterior;
    if (pr < 0) return;
    const Interior& room = world.interiors[pr];
    float d = (playerPos() - room.doorPos()).len();
    if (citizenPed >= 0 && !peds[citizenPed].active) citizenPed = -1;
    if (citizenPed >= 0 && d > 110.0f) { peds[citizenPed].active = false; citizenPed = -1; }
    if (citizenPed < 0 && d < 60.0f && (complaintsDue + thanksDue) > 0) {
        Vec2 at = precinctPoint(world.deskU - 2.6f, world.deskD - 0.6f);   // waiting at the front of the desk
        int p = spawnPed(at, 0.0f, 0.0f);
        if (p >= 0) {
            Ped& s = peds[p];
            s.state = PED_STAFF;
            s.interior = pr;
            s.target = at;
            s.pose = 0;
            s.interview = 2;
            {   // facing the desk sergeant, not the street
                Vec2 desk = precinctPoint(world.deskU, world.deskD);
                s.homeHeading = s.heading = dirHeading((desk - at).normalized());
            }
            citizenKind = complaintsDue > 0 ? 1 : 2;
            if (citizenKind == 1) complaintsDue--; else thanksDue--;
            citizenPed = p;
        }
    }
    if (citizenPed >= 0 && playerInterior == pr && !playerInCar() && menu.id == MENU_NONE && !prompt[0] &&
        (peds[playerPed].pos - peds[citizenPed].pos).len() < 2.2f) {
        snprintf(prompt, sizeof(prompt), "Cross: Talk to the citizen at the desk");
        if (pressed(&Input::cross)) {
            inputEaten = true;
            if (citizenKind == 1) {
                static const char* L[3] = {"Citizen: \"You're the one who stopped me. I'm filing a complaint, officer. Badge number?\"",
                                           "Citizen: \"I want to talk to a supervisor about how I was treated out there.\"",
                                           "Citizen: \"Unbelievable. I'm calling my councilman.\""};
                say("%s", L[rng.next() % 3]);
                score = score > 15 ? score - 15 : 0;
                notice(3, "A civilian complaint was filed against you (-15).");
                addCadLog(2, "Civilian complaint filed");
            } else {
                static const char* L[3] = {"Citizen: \"You let me off with a warning last night. Thank you. I wrote to your lieutenant.\"",
                                           "Citizen: \"I just wanted to say thanks. You were decent to me.\"",
                                           "Citizen: \"My son says you were kind to him. I brought you guys some coffee.\""};
                say("%s", L[rng.next() % 3]);
                score += 20;
                notice(2, "A citizen's thank-you letter goes in your file (+20).");
                addCadLog(1, "Citizen commendation");
            }
            peds[citizenPed].state = PED_STANDING;   // done: leaves when you go
            peds[citizenPed].interior = -1;
            int c = citizenPed;
            citizenPed = -1;
            peds[c].active = false;
        }
    }
    // ---- The Lieutenant's desk at the podium (after roll call, rank 3+)
    if (rank >= 3 && briefingStage >= 4 && playerInterior == pr && !playerInCar() && menu.id == MENU_NONE && !prompt[0] &&
        (peds[playerPed].pos - precinctPoint(world.podiumU, world.podiumD)).len() < 2.0f) {
        snprintf(prompt, sizeof(prompt), "Cross: Lieutenant's desk (cases, footage, the squad)");
        if (pressed(&Input::cross)) { inputEaten = true; openLtDesk(); }
    }
    if (deskCaseTimer > 0.0f) {
        deskCaseTimer -= dt;
        if (deskCaseTimer <= 0.0f) {
            if (rng.chance(0.7f)) {
                score += 100;
                shiftCases++;
                notice(2, "Detectives: the case you handed us is closed. Arrest made. +100");
                addCadLog(1, "Detectives closed the case");
            } else {
                notice(1, "Detectives: the case went cold. We'll keep the file open.");
                addCadLog(1, "Case went cold (detectives)");
            }
        }
    }
}

void Game::openLtDesk() {
    menu.id = MENU_DESK;
    menu.selected = 0;
    menu.count = 0;
    snprintf(menu.title, sizeof(menu.title), "Lieutenant's desk - 27th Precinct");
    addMenuItem(caseStage != 0 ? "Hand the open case to the detectives" : (deskCaseTimer > 0.0f ? "Detectives are working your case" : "No open case"),
                ACT_DESK_CASE, caseStage != 0 && deskCaseTimer <= 0.0f);
    int pending = 0;
    for (int k = 0; k < clipCount; ++k) if (!clips[k].reviewed && clips[k].frames > 0) pending++;
    char t[64];
    snprintf(t, sizeof(t), "Review the tour's footage (%d clip%s)", pending, pending == 1 ? "" : "s");
    addMenuItem(t, ACT_DESK_FOOTAGE, pending > 0);
    snprintf(t, sizeof(t), "Put another unit on the street (%d extra)", extraUnits);
    addMenuItem(t, ACT_DESK_UNIT, extraUnits < 2);
    addMenuItem("Close", ACT_CLOSE, true);
}

void Game::ltDeskAction(int action) {
    if (action == ACT_DESK_CASE && caseStage != 0) {
        if (casePed >= 0 && peds[casePed].active && peds[casePed].state != PED_CUFFED && peds[casePed].state != PED_IN_CUSTODY) peds[casePed].active = false;
        caseStage = 0;
        casePed = caseCar = -1;
        hasWaypoint = false;
        objective[0] = 0;
        deskCaseTimer = 90.0f;
        say("You: \"Detective Ramos, it's yours. Keep me posted.\"");
        notice(1, "Case handed to the detectives. They'll report back.");
    } else if (action == ACT_DESK_FOOTAGE) {
        int ok = 0, bad = 0;
        for (int k = 0; k < clipCount; ++k) {
            if (clips[k].reviewed || clips[k].frames == 0) continue;
            clips[k].reviewed = true;
            if (clips[k].unjustified) bad++; else ok++;
        }
        score += ok * 10;
        say("You review %d clip%s: %d by the book%s", ok + bad, ok + bad == 1 ? "" : "s", ok, bad ? ", and one that goes to Internal Affairs." : ".");
        addCadLog(1, "Footage reviewed: %d justified, %d to IA", ok, bad);
        if (bad) iaPending = true;
    } else if (action == ACT_DESK_UNIT && extraUnits < 2) {
        extraUnits++;
        notice(1, "Another unit goes out on patrol in your district.");
    }
    openLtDesk();
}
