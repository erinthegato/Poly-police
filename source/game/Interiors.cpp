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
            bool brokenInto = (calloutState == CO_ACTIVE && calloutType == CALLOUT_BURGLARY && calloutRoom == r) ||   // closed for the night
                              (caseStage == 1 && caseRoom == r && raidStage >= 1);                                    // a warrant being served
            if (brokenInto && pi >= 0 && peds[pi].state == PED_STAFF) { peds[pi].active = false; pi = -1; }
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
                    else if (room.type == INT_COURT) {
                        if (k == 1) makeCop(p);           // court officer
                        else {                            // the judge in a black robe; the attorney in a grey suit
                            p.outfit = p.female ? OUTFIT_F_COAT : OUTFIT_SUIT;
                            uint8_t c = k == 0 ? 22 : 90;
                            p.shirt[0] = p.shirt[1] = c; p.shirt[2] = (uint8_t)(c + 4);
                            p.pants[0] = p.pants[1] = c; p.pants[2] = (uint8_t)(c + 4);
                            if (p.hairStyle == HAIR_CAP) p.hairStyle = HAIR_SHORT;
                        }
                    }
                    else if (room.type == INT_HOSPITAL && k < 2) {   // nurse in blue scrubs, the doctor in green
                        p.outfit = p.female ? OUTFIT_F_TOP : OUTFIT_TEE;
                        if (k == 0) { p.shirt[0] = 70; p.shirt[1] = 120; p.shirt[2] = 190; }
                        else { p.shirt[0] = 90; p.shirt[1] = 150; p.shirt[2] = 130; }
                        p.pants[0] = p.shirt[0]; p.pants[1] = p.shirt[1]; p.pants[2] = p.shirt[2];
                        p.shoes = SHOES_SNEAKER;
                        if (p.hairStyle == HAIR_CAP) p.hairStyle = HAIR_SHORT;
                    }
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

    // The officer's footsteps (on foot): prisoners and the partner follow them around obstacles
    if (onFoot && (trailSeq == 0 || (me - trail[(trailSeq - 1) % TRAIL]).len() > 0.6f)) {
        if (trailSeq > 0 && (me - trail[(trailSeq - 1) % TRAIL]).len() > 8.0f) trailSeq += TRAIL;   // teleported: start over
        trail[trailSeq % TRAIL] = me;
        trailSeq++;
    }
    managePrecinct(dt);

    // Talking to people in a room (and, in the precinct, the rank board and your locker)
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
        } else if (playerInterior >= 0 && playerInterior == world.courtInterior) {
            const Interior& cr = world.interiors[playerInterior];
            if ((me - cr.toWorld(world.witnessU, world.witnessD)).len() < 1.3f) {
                int ready = appealsReady();
                if (courtCount > 0 || ready > 0) {
                    if (ready > 0) snprintf(prompt, sizeof(prompt), "Cross: Take the stand (%d case%s, %d appeal%s)", courtCount, courtCount == 1 ? "" : "s", ready, ready == 1 ? "" : "s");
                    else snprintf(prompt, sizeof(prompt), "Cross: Take the stand (%d case%s)", courtCount, courtCount == 1 ? "" : "s");
                    if (pressed(&Input::cross)) { inputEaten = true; say("Court officer: \"Raise your right hand.\""); startTestimony(); }
                } else snprintf(prompt, sizeof(prompt), "No cases of yours on the docket today");
            }
        } else if (playerInterior == world.precinctInterior) {
            if ((me - precinctPoint(world.evidenceU, world.evidenceD)).len() < 1.5f) {
                int n = evidenceHeld();
                if (n > 0) {
                    snprintf(prompt, sizeof(prompt), "Cross: Voucher %d item%s into evidence", n, n == 1 ? "" : "s");
                    if (pressed(&Input::cross)) {
                        inputEaten = true;
                        for (int i = 0; i < courtCount; ++i) if (court[i].needsEvidence) court[i].evidenceIn = true;
                        for (int i = 0; i < appealCount; ++i) if (appeals[i].kind == APPEAL_EVIDENCE) appeals[i].evidenceIn = true;
                        score += 15 * n;
                        notice(2, "Property clerk: \"Logged and sealed.\" %d item%s vouchered. +%d", n, n == 1 ? "" : "s", 15 * n);
                        addCadLog(1, "%d item(s) vouchered into evidence", n);
                    }
                } else snprintf(prompt, sizeof(prompt), "Property & Evidence: nothing to voucher");
            } else if ((me - precinctPoint(world.rankBoardU, world.rankBoardD)).len() < 2.0f) {
                snprintf(prompt, sizeof(prompt), "Cross: Read the rank board");
                if (pressed(&Input::cross)) {
                    inputEaten = true;
                    int next = rank + 1;
                    if (next >= RANKS) say("Rank board: %s. Top of the board. The precinct is yours.", rankName(rank));
                    else say("Rank board: %s. Next, %s: %d / %d points, %d / %d arrests.", rankName(rank), rankName(next),
                             score, rankPoints(next), arrests, rankArrests(next));
                }
            } else if ((me - precinctPoint(world.interviewU, world.interviewD)).len() < 1.4f && !iaPending) {
                // A prisoner in the cells who hasn't been interviewed yet
                int who = -1;
                for (int c = 0; c < World::CELLS; ++c) {
                    int j = jailPed[c];
                    if (j >= 0 && peds[j].active && peds[j].state == PED_STAFF && !(peds[j].interview & 2)) { who = j; break; }
                }
                if (who >= 0) {
                    snprintf(prompt, sizeof(prompt), "Cross: Bring a prisoner in for an interview");
                    if (pressed(&Input::cross)) { inputEaten = true; openInterview(who); }
                } else snprintf(prompt, sizeof(prompt), "Nobody in the cells to interview");
            } else if ((me - precinctPoint(world.lockerU, world.lockerD)).len() < 1.8f &&
                       (officerHp < OFFICER_MAX - 0.5f || vestHp < VEST_MAX - 0.5f || taserCartridges < TASER_SHOTS)) {
                snprintf(prompt, sizeof(prompt), officerHp < OFFICER_MAX - 0.5f || vestHp < VEST_MAX - 0.5f ? "Cross: First aid and a fresh vest" : "Cross: Fresh taser cartridges");
                if (pressed(&Input::cross)) {
                    inputEaten = true;
                    healOfficer();
                    taserCartridges = TASER_SHOTS;
                    notice(2, "Patched up, and a fresh vest strapped on. Back to full strength.");
                    if (strstr(objective, "fresh vest")) objective[0] = 0;
                }
            } else if ((me - precinctPoint(world.lockerU, world.lockerD)).len() < 1.8f) {
                snprintf(prompt, sizeof(prompt), "Cross: Your locker (end of tour report)");
                if (pressed(&Input::cross)) {
                    inputEaten = true;
                    openReport();
                }
            }
        }
    }
}

Vec2 Game::precinctPoint(float u, float d) const {
    if (world.precinctInterior < 0) return Vec2(0, 0);
    return world.interiors[world.precinctInterior].toWorld(u, d);
}

// Into a holding cell: walked in by the officer, or taken there by the desk if the officer leaves.
void Game::lodgePrisoner(int idx, bool walkIn) {
    Ped& p = peds[idx];
    int cell = idx == lockupPed ? lockupCell : 0;
    if (jailPed[cell] >= 0 && jailPed[cell] != idx && peds[jailPed[cell]].active) peds[jailPed[cell]].active = false;   // transferred to Central Booking
    jailPed[cell] = idx;
    if (idx == lockupPed) lockupPed = -1;
    p.pathKind = 1;
    p.pathPos = 0.0f;
    snprintf(objective, sizeof(objective), "Patrol the streets. Watch for speeders and wait for calls.");
    if (walkIn) {
        notice(2, "Prisoner lodged in cell %c. +10", 'A' + cell);
        score += 10;
        return;
    }
    // Put there by the station staff: straight onto the bench
    const HoldingCell& c = world.cells[cell];
    p.state = PED_STAFF;
    p.pose = 1;
    p.target = p.pos = precinctPoint(c.benchU - 0.25f, c.benchD);
    p.homeHeading = p.heading = dirHeading(world.interiors[world.precinctInterior].across * -1.0f);
    p.vel = Vec2(0, 0);
}

void Game::managePrecinct(float dt) {
    int pr = world.precinctInterior;
    if (pr < 0) return;
    manageBriefing(dt);
    // Walking out of the interview ends it
    if (interviewPed >= 0 && ((peds[playerPed].pos - precinctPoint(world.interviewU, world.interviewD)).len() > 3.0f || menu.id != MENU_INTERVIEW))
        endInterview();
    const Interior& room = world.interiors[pr];
    Vec2 me = peds[playerPed].pos;
    bool onFoot = !playerInCar();

    // Booking on foot: walk the cuffed suspect up to the sergeant's desk.
    if (onFoot && playerInterior == pr && custodyPed >= 0 && peds[custodyPed].state == PED_CUFFED &&
        world.interiorAt(peds[custodyPed].pos) == pr) {
        if ((me - precinctPoint(world.deskU, world.deskD)).len() < 3.0f) {
            if (peds[custodyPed].needsMedical && world.hospitalInterior >= 0) {
                if (!prompt[0]) snprintf(prompt, sizeof(prompt), "Desk Sgt.: \"He's hurt. Hudson General clears him first.\"");
            } else bookSuspect();
        }
        else if (!prompt[0]) snprintf(prompt, sizeof(prompt), "Take your prisoner to the sergeant's desk");
    }

    // Walking the booked prisoner back to the cell
    if (lockupPed >= 0) {
        Ped& p = peds[lockupPed];
        if (!p.active || p.state != PED_PRISONER) lockupPed = -1;
        else if (playerInterior != pr) {
            say("Desk Sgt.: \"Don't worry about it, I'll have somebody put 'em inside.\"");
            voiceRadio(VO_DESK_LODGE);   // over the radio: you've already left
            lodgePrisoner(lockupPed, false);
        } else {
            const HoldingCell& c = world.cells[lockupCell];
            Vec2 door = precinctPoint(c.barsU - 0.9f, (c.d0 + c.d1) * 0.5f);
            if ((me - door).len() < 2.2f && (p.pos - door).len() < 3.0f) lodgePrisoner(lockupPed, true);
        }
    }

    manageHospital(dt);

    // Late at night a drunk sleeps it off in cell B; he's gone in the morning
    float near = (playerPos() - room.doorPos()).len();
    if (nightDrunk >= 0 && (!peds[nightDrunk].active || jailPed[1] != nightDrunk)) nightDrunk = -1;
    if (nightDrunk < 0 && lateNight() && near < 100.0f && jailPed[1] < 0 && lockupPed < 0) {
        const HoldingCell& c = world.cells[1];
        int d = spawnPed(precinctPoint(c.benchU - 0.25f, c.benchD), 0.0f, 0.0f);
        if (d >= 0) {
            Ped& p = peds[d];
            p.profile.bac = 0.19f;
            p.interview = 2;   // nothing to ask him: he doesn't know what day it is
            p.state = PED_STAFF;
            p.pose = 1;
            p.target = p.pos;
            p.homeHeading = p.heading = dirHeading(room.across * -1.0f);
            p.shirt[0] = 120; p.shirt[1] = 104; p.shirt[2] = 84;   // a rumpled tan jacket
            p.outfit = p.female ? OUTFIT_F_COAT : OUTFIT_JACKET;
            jailPed[1] = d;
            nightDrunk = d;
            cellDoor[1] = 0.0f;
        }
    }
    if (nightDrunk >= 0 && !lateNight() && near > 60.0f) {   // sobered up and released
        peds[nightDrunk].active = false;
        jailPed[1] = -1;
        nightDrunk = -1;
    }
    if (nightDrunk >= 0 && onFoot && playerInterior == pr && !prompt[0]) {
        const HoldingCell& c = world.cells[1];
        drunkTalk -= dt;
        if ((me - precinctPoint(c.barsU - 0.9f, (c.d0 + c.d1) * 0.5f)).len() < 2.4f) {
            snprintf(prompt, sizeof(prompt), "Cross: Talk to the man in cell B");
            if (pressed(&Input::cross) && drunkTalk <= 0.0f) {
                inputEaten = true;
                drunkTalk = 1.5f;
                static const char* L[5] = {"*snores*", "\"Officer... is it Tuesday? Tell my wife it's Tuesday.\"",
                                           "\"I want my phone call. To my bartender.\"", "\"I wasn't driving. The car was driving. I was supervising.\"",
                                           "\"Can somebody turn down the floor? It's spinning.\""};
                say("Man in cell B: %s", L[rng.next() % 5]);
            }
        }
    }

    // Cell doors: open while a cell is empty or someone is walking in, shut once they sit down.
    // Prisoners go when the officer is far away (back to Central Booking).
    float dist = (playerPos() - room.doorPos()).len();
    for (int c = 0; c < World::CELLS; ++c) {
        int& j = jailPed[c];
        if (j >= 0 && (!peds[j].active || (peds[j].state != PED_STAFF && peds[j].state != PED_PRISONER))) j = -1;
        if (j >= 0 && dist > 110.0f) { peds[j].active = false; j = -1; }
        bool shut = j >= 0 && peds[j].state == PED_STAFF;
        cellDoor[c] = approach(cellDoor[c], shut ? 0.0f : 1.0f, dt * 1.6f);
        if (cellDoor[c] < 0.3f && onFoot && playerInterior == pr) {
            // A shut door is solid: keep the officer on the side they are on.
            const HoldingCell& h = world.cells[c];
            Vec2 rel = me - room.corner;
            float u = rel.dot(room.across), d = rel.dot(room.inward);
            if (d > h.d0 && d < h.d1 && absf(u - h.barsU) < 0.35f) {
                u = u < h.barsU ? h.barsU - 0.35f : h.barsU + 0.35f;
                peds[playerPed].pos = room.toWorld(u, d);
            }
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
    case INT_COURT:
        if (k == 0) {
            bool docket = courtCount > 0 || appealsReady() > 0;
            say("%s", docket ? "Judge: \"Officer, you're up. Take the stand when you're ready.\""
                             : "Judge: \"Nothing of yours on my docket tonight, officer.\"");
            voice(docket ? VO_JUDGE_YOUREUP : VO_JUDGE_EMPTY, p.pos);
        }
        else if (k == 1) say("Court officer: \"Witness stand's to the right of the bench.\"");
        else say("%s", v < 2 ? "Defense attorney: \"I hope your paperwork's in order, officer.\""
                             : "Defense attorney: \"Did you voucher the evidence? We'll see.\"");
        break;
    case INT_HOSPITAL:
        if (k == 0) {
            static const char* L[4] = {"Nurse: \"Officer. If you're here for a statement, bay two's awake.\"",
                                       "Nurse: \"Full moon tonight. We're slammed.\"",
                                       "Nurse: \"You brought us a customer? Take a number.\"",
                                       "Nurse: \"Coffee's in the break room. Don't tell anyone I said so.\""};
            say("%s", L[v]);
        } else if (k == 1) {
            say("%s", v < 2 ? "Dr. Okoye: \"Five minutes with the patient, officer. He's had a rough night.\""
                            : "Dr. Okoye: \"Second gunshot this week from the same corner. You might look into that.\"");
        } else say("%s", v < 2 ? "Patient: \"Three hours I've been waiting. Three hours!\"" : "Patient: \"Slipped on the ice. Don't laugh.\"");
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
                if (rank >= 3 && v < 2) say("Desk Sgt.: \"Evening, %s. Anything you need, just say the word.\"", rankName(rank));
                else if (rank == 2 && v < 2) say("Desk Sgt.: \"Sarge. Your squad's been asking for you.\"");
                else if (arrests >= 10 && v == 2) say("Desk Sgt.: \"%d collars and counting. People are noticing, %s.\"", arrests, rankShort(rank));
                else if (briefingStage < 4 && v == 3) { say("Desk Sgt.: \"Roll call's in the back. The lieutenant's got a BOLO for you.\""); voice(VO_DESK_ROLLCALL, p.pos); }
                else { say("%s", L[v]); if (v == 1) voice(VO_DESK_COFFEE, p.pos); }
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
    // The precinct lot's driveway has a curb cut: rolling in and out is smooth
    const World::Lot& L = world.lot;
    if (L.valid && car.pos.x > L.gate0 - 1.5f && car.pos.x < L.gate1 + 1.5f &&
        car.pos.z > L.laneZ - World::LANE_OFFSET && car.pos.z < L.z0 + 4.0f) { frontOnRoad = f; rearOnRoad = r; return; }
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

// Straight there if nothing is in the way; otherwise to the newest of the officer's footsteps
// that can be walked to directly (they got past whatever is in the way, so we can too).
Vec2 Game::followVia(const Vec2& from, const Vec2& goal) const {
    if (!world.walkBlocked(from, goal, 0.3f)) return goal;
    for (int k = 1; k <= TRAIL && k <= trailSeq; ++k) {
        const Vec2& c = trail[(trailSeq - k) % TRAIL];
        if ((c - from).len() > 30.0f) break;
        if ((c - from).len() > 0.3f && !world.walkBlocked(from, c, 0.3f)) return c;
    }
    return goal;
}

// ================================================================== Hudson General ER
// A hurt person sits on the edge of a bed in one of the bays: the victim of a shooting or a
// beating, or the driver from a crash. Talk to them (Cross); some of them know who did it, and
// that's a lead (a case with a search warrant), the same as a good interview at the precinct.
void Game::manageHospital(float dt) {
    (void)dt;
    int hr = world.hospitalInterior;
    if (hr < 0) return;
    const Interior& room = world.interiors[hr];
    float d = (playerPos() - room.doorPos()).len();
    if (erPatient >= 0 && (!peds[erPatient].active || peds[erPatient].state != PED_STAFF)) erPatient = -1;
    if (erPatient < 0 && d < 60.0f && erPatientTimer <= 0.0f) {
        int bay = (int)(rng.next() % 3);
        Vec2 at = room.toWorld(world.bedU[bay] - 0.1f, world.bedD[bay]);
        int p = spawnPed(at, 0.0f, 0.3f);
        if (p >= 0) {
            Ped& s = peds[p];
            s.state = PED_STAFF;
            s.pose = 1;   // sitting on the edge of the bed
            s.interior = hr;
            s.target = at;
            s.homeHeading = s.heading = dirHeading(room.inward * -1.0f);
            s.interview = (uint8_t)(rng.chance(0.4f) ? 4 | 8 : 4);   // bit 2: decided, bit 3: knows something
            s.waved = false;
            erPatient = p;
            erStory = (int)(rng.next() % 3);
        }
    }
    if (erPatient >= 0 && d > 110.0f) { peds[erPatient].active = false; erPatient = -1; }
    // Ambulances pull up at the ER now and then (more often at night)
    erAmbulanceTimer -= dt;
    if (erAmbulanceTimer <= 0.0f) {
        erAmbulanceTimer = lateNight() ? rng.range(60.0f, 110.0f) : rng.range(120.0f, 200.0f);
        if (d < 180.0f) {
            int v = dispatchUnit(MODEL_AMBULANCE, hospitalBay());
            if (v >= 0) { ai[v].toHospital = true; vehicles[v].siren = rng.chance(0.5f) ? SIREN_WAIL : SIREN_OFF; }
        }
    }
    // The night ER: after 22:00 a security guard by the door and more people waiting (seated)
    bool night = lateNight() && d < 70.0f;
    for (int k = 0; k < 3; ++k) {
        int& e = erNight[k];
        if (e >= 0 && (!peds[e].active || peds[e].state != PED_STAFF)) e = -1;
        if (!night && e >= 0) { peds[e].active = false; e = -1; continue; }
        if (night && e < 0) {
            // Seat centers of the waiting chairs (World::furnish / Rooms.cpp waitingChairs)
            static const float U[3] = {-1.6f, 0.0f, 0.0f}, Dd[3] = {1.3f, 1.6f + 0.35f + 0.8f, 1.6f + 0.35f};
            float u = k == 0 ? room.doorU + U[0] : (k == 1 ? 0.8f + 0.25f + 0.5f * 6 : room.width - 4.6f + 0.25f + 0.5f * 4);
            Vec2 at = room.toWorld(u, Dd[k]);
            int p = spawnPed(at, 0.0f, 0.2f);
            if (p < 0) continue;
            Ped& s = peds[p];
            s.state = PED_STAFF;
            s.interior = hr;
            s.target = at;
            s.pose = k == 0 ? 0 : 1;
            s.homeHeading = s.heading = dirHeading(k == 0 ? room.across : room.inward);
            s.interview = 2;
            if (k == 0) {   // hospital security: dark uniform
                s.outfit = s.female ? OUTFIT_F_COAT : OUTFIT_JACKET;
                s.shirt[0] = 26; s.shirt[1] = 28; s.shirt[2] = 36;
                s.pants[0] = 26; s.pants[1] = 28; s.pants[2] = 36;
                if (s.hairStyle == HAIR_CAP) s.hairStyle = HAIR_SHORT;
            }
            e = p;
        }
    }
    if (erPatientTimer > 0.0f) erPatientTimer -= dt;
    if (erPatient < 0 || playerInCar() || playerInterior != hr || menu.id != MENU_NONE || prompt[0]) return;
    Ped& s = peds[erPatient];
    if ((peds[playerPed].pos - s.pos).len() > 2.2f) return;
    if (s.waved) { snprintf(prompt, sizeof(prompt), "The patient has said all they're going to say."); return; }
    snprintf(prompt, sizeof(prompt), "Cross: Take a statement from the patient");
    if (!pressed(&Input::cross)) return;
    inputEaten = true;
    s.waved = true;   // (one statement per patient)
    static const char* WHAT[3] = {"Patient (gunshot wound): \"Guy on the corner just started shooting. I was walking home.\"",
                                  "Patient (beaten): \"Three of them jumped me outside a bar. Took my wallet.\"",
                                  "Patient (crash): \"Some idiot ran the light and T-boned me. Didn't even stop.\""};
    say("%s", WHAT[erStory]);
    score += 10;
    if (s.interview & 8) {
        static const char* TIP[3] = {"the shooter works out of a building on the east side",
                                     "one of them bragged about a stash spot",
                                     "the driver's car is parked at his place, front end smashed"};
        char tip[96];
        snprintf(tip, sizeof(tip), "ER patient: %s", TIP[erStory]);
        notice(2, "The patient knows more. +10, and a lead: %s.", TIP[erStory]);
        giveLead(erStory == 1 ? CALLOUT_STOLEN : (erStory == 0 ? CALLOUT_WANTED : CALLOUT_WAREHOUSE), tip);
    } else notice(1, "Statement taken (+10). They didn't see much.");
    erPatientTimer = 240.0f;   // a new patient comes in a few minutes later
}
