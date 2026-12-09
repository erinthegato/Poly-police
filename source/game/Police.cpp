// Police work: traffic stops, questioning, dispatch checks, tickets, arrests,
// pursuits, foot chases, backup, booking and dispatch callouts.
#include "Build.h"
#include "Game.h"
#include <stdio.h>
#include <string.h>

static const float MPH = 2.23694f;  // m/s -> mph

// ================================================================== targeting
int Game::findTargetAhead() const {
    if (!playerInCar()) return -1;
    const Vehicle& cop = vehicles[peds[playerPed].vehicle];
    Vec2 fwd = cop.forward(), rgt = cop.right();
    int best = -1;
    float bestAlong = 1e9f;
    for (int v = 0; v < MAX_VEHICLES; ++v) {
        if (v == peds[playerPed].vehicle || !vehicles[v].active || vehicles[v].driver < 0) continue;
        if (isPoliceModel(vehicles[v].model)) continue;
        Vec2 rel = vehicles[v].pos - cop.pos;
        float along = rel.dot(fwd), lat = rel.dot(rgt);
        if (along < 3.0f || along > 40.0f) continue;
        if (absf(lat) > 3.0f + along * 0.12f) continue;
        if (along < bestAlong) { bestAlong = along; best = v; }
    }
    return best;
}

int Game::stopTargetPed() const { return stopPed; }

Vec2 Game::interactPoint() const {
    if (stopPed < 0) return Vec2(1e9f, 1e9f);
    const Ped& s = peds[stopPed];
    if (s.vehicle >= 0) return vehicles[s.vehicle].driverDoorPos();
    return s.pos;
}

// ================================================================== traffic stop
void Game::beginTrafficStop(int v) {
    Vehicle& car = vehicles[v];
    stopVehicle = v;
    stopPed = car.driver;
    stopStage = STOP_SIGNALING;
    stopTimer = 0.0f;
    Profile& pr = peds[stopPed].profile;
    pr.clocked = car.speed();
    // Some people decide to run.
    fleeTimer = rng.chance(pr.fleeChance) ? rng.range(1.5f, 4.0f) : -1.0f;
    char col[16];
    colorName(car.color, col, sizeof(col));
    if (v != calloutVehicle) {
        incidentNumber++;
        callPriority = 3;
        char where[64];
        world.describeLocation(car.pos, where, sizeof(where));
        snprintf(callNarrative[0], sizeof(callNarrative[0]), "Self-initiated traffic stop, plate %s", car.plate);
        snprintf(callNarrative[1], sizeof(callNarrative[1]), "Radar %d mph in a 25 zone", (int)(pr.clocked * MPH + 0.5f));
        addCadLog(0, "#%d Traffic stop %s, %s", incidentNumber, car.plate, where);
    }
    notice(1, "Dispatch: Copy, Unit 27 on a traffic stop. %s %s, plate %s.", col, modelName(car.model), car.plate);
    if (boloActive && v == boloCar) {
        boloActive = false;
        score += 50;
        notice(2, "Dispatch: 27, that's the BOLO vehicle! Driver is wanted for %s. Use caution. +50", boloReason);
        addCadLog(2, "BOLO vehicle stopped, plate %s", car.plate);
        shiftBolos++;
    }
    if (pr.clocked > SPEED_LIMIT + 1.0f)
        notice(0, "Radar: %d mph in a 25 zone.", (int)(pr.clocked * MPH + 0.5f));
    snprintf(objective, sizeof(objective), "Wait for the vehicle to pull over.");
    if (v == calloutVehicle) calloutSpotted = true;
}

void Game::endStop() {
    stopVehicle = -1;
    stopPed = -1;
    stopStage = STOP_NONE;
    fleeTimer = -1.0f;
    radioWait = 0.0f;
    if (menu.id == MENU_STOP) menu.id = MENU_NONE;
    if (custodyPed < 0 && !pursuit && calloutState != CO_ACTIVE) {
        snprintf(objective, sizeof(objective), "Patrol the streets. Watch for speeders and wait for calls.");
        hasWaypoint = false;
    }
}

void Game::resolveStop(int action) {
    if (stopPed < 0) return;
    Ped& s = peds[stopPed];
    Profile& pr = s.profile;
    if (action == ACT_CITE) {
        addCadLog(pr.hasCitableOffense() ? 1 : 2, "#%d Citation issued", incidentNumber);
        if (pr.hasCitableOffense()) {
            score += 40; citations++;
            notice(2, "Citation issued. +40");
        } else {
            score -= 20; mistakes++;
            notice(3, "No violation on record - the ticket gets thrown out. -20");
        }
        say("%s", s.profile.attitude == ATT_HOSTILE ? "\"This is harassment!\"" : "\"Yeah... thanks, officer.\"");
    } else {
        addCadLog(0, "#%d Released with warning", incidentNumber);
        if (pr.hasProbableCause()) {
            score -= 30; mistakes++;
            notice(3, "You released someone you had cause to arrest. -30");
        } else {
            score += 15; warnings++;
            notice(2, "Driver released with a warning. +15");
        }
        say("\"Thank you, officer. Have a good one.\"");
    }
    // Send them on their way.
    if (s.vehicle >= 0) {
        int v = s.vehicle;
        ai[v].mode = DRIVE_CRUISE;
        ai[v].cruiseSpeed = SPEED_LIMIT;
        ai[v].laneOffset = World::CURB_OFFSET;
    } else if (s.homeCar >= 0) {
        s.state = PED_WALK_TO_CAR;
        s.stateTimer = 0;
    } else if (s.ambient) {
        attachToSidewalk(s);     // pedestrian goes on their way
    } else {
        s.state = PED_STANDING;  // person stop: they just stay around
    }
    bool wasCallout = (stopPed == calloutPed) || (stopVehicle >= 0 && stopVehicle == calloutVehicle);
    endStop();
    if (wasCallout) endCallout("Call handled.");
}

// ================================================================== pursuits
void Game::startPursuit(int v, int pedIdx) {
    pursuit = true;
    pursuitVehicle = v;
    pursuitPed = pedIdx;
    lostTimer = 0.0f;
    stopTimer = 0.0f;
    if (pedIdx >= 0) peds[pedIdx].resisted = true;
    if (menu.id == MENU_STOP) menu.id = MENU_NONE;
    stopStage = STOP_NONE;
    stopVehicle = -1;
    fleeTimer = -1.0f;
    if (v >= 0) {
        AiDriver& d = ai[v];
        d.mode = DRIVE_FLEE;
        d.next = pickNextNode(v, d.from, d.to);
        char col[16];
        colorName(vehicles[v].color, col, sizeof(col));
        addCadLog(2, "#%d PURSUIT plate %s", incidentNumber, vehicles[v].plate);
        {
            char cap[64];
            snprintf(cap, sizeof(cap), "Pursuit: %s, plate %s", modelName(vehicles[v].model), vehicles[v].plate);
            dashcamEvent(v, cap);
        }
        notice(1, "Dispatch: All units, Unit 27 in pursuit of a %s %s, plate %s!", col,
               modelName(vehicles[v].model), vehicles[v].plate);
        snprintf(objective, sizeof(objective), "Stop the fleeing car: PIT it or box it in. (Select: backup)");
        voiceRadio(VO_DSP_PURSUIT);
    } else {
        addCadLog(2, "#%d FOOT PURSUIT", incidentNumber);
        notice(1, "Dispatch: Unit 27 in foot pursuit!");
        snprintf(objective, sizeof(objective), "Chase the suspect! Sprint with R2, tackle with Square.");
    }
    hasWaypoint = false;
}

void Game::endPursuit(bool caught) {
    pursuit = false;
    for (int v = 0; v < MAX_VEHICLES; ++v) {
        if (vehicles[v].active && ai[v].mode == DRIVE_CHASE) {
            ai[v].mode = DRIVE_CRUISE;
            ai[v].chaseTarget = -1;
            vehicles[v].siren = SIREN_OFF;
            vehicles[v].lightsOn = false;
        }
    }
    backupCount = 0;
    bool wasCallout = false;
    if (!caught) {
        escapes++;
        score -= 50;
        addCadLog(2, "#%d Suspect lost", incidentNumber);
        notice(3, "The suspect got away. -50");
        notice(1, "Dispatch: All units, suspect lost. Code 4.");
        voiceRadio(VO_DSP_LOST);
        if (pursuitVehicle >= 0) {
            wasCallout = pursuitVehicle == calloutVehicle;
            ai[pursuitVehicle].mode = DRIVE_CRUISE;
        }
        if (pursuitPed >= 0) {
            wasCallout = wasCallout || pursuitPed == calloutPed;
            if (peds[pursuitPed].vehicle < 0) peds[pursuitPed].active = false;  // vanished into the city
        }
        snprintf(objective, sizeof(objective), "Patrol the streets. Watch for speeders and wait for calls.");
    }
    pursuitVehicle = -1;
    pursuitPed = -1;
    if (wasCallout) endCallout("Suspect escaped.");
}

void Game::spawnBackup() {
    if (!pursuit || backupCount >= 2) return;
    Vec2 target = pursuitVehicle >= 0 ? vehicles[pursuitVehicle].pos : peds[pursuitPed].pos;
    for (int tries = 0; tries < 30; ++tries) {
        Node from, to;
        if (!world.randomNodeNear(rng, target, 110.0f, 260.0f, &from, &to)) continue;
        // Head toward the suspect when that road exists.
        Vec2 toT = target - world.nodePos(from);
        Node t = from;
        if (absf(toT.x) > absf(toT.z)) t.a += toT.x > 0 ? 1 : -1; else t.s += toT.z > 0 ? 1 : -1;
        if (world.linkExists(from, t)) to = t;
        int v = spawnVehicle(backupCount == 0 ? MODEL_POLICE_SUV : MODEL_POLICE, from, to, 12.0f, 0.0f, true);
        if (v < 0) return;
        strcpy(vehicles[v].plate, backupCount == 0 ? "HCPD-14" : "HCPD-31");
        vehicles[v].lightsOn = true;
        vehicles[v].siren = SIREN_WAIL;
        ai[v].mode = DRIVE_CHASE;
        ai[v].role = ROLE_BACKUP;
        ai[v].chaseTarget = pursuitVehicle;
        ai[v].next = pickNextNode(v, ai[v].from, ai[v].to);
        backupCount++;
        notice(1, "Dispatch: Unit %d en route to assist, Code 3.", backupCount == 1 ? 14 : 31);
        addCadLog(0, "Unit %d assigned to #%d", backupCount == 1 ? 14 : 31, incidentNumber);
        return;
    }
    notice(1, "Dispatch: No units available, Unit 27.");
}

void Game::updateFootChase(float dt) {
    Ped& s = peds[pursuitPed];
    Ped& me = peds[playerPed];
    float dist = (s.pos - me.pos).len();
    if (playerInCar()) dist = (s.pos - playerPos()).len();
    if (s.state == PED_FLEEING) {
        lostTimer = (dist > 80.0f && !airHasEyes && !perimeterHolds(s.pos)) ? lostTimer + dt : maxf(0.0f, lostTimer - dt);
        if (lostTimer > 12.0f) { endPursuit(false); return; }
        if (!playerInCar() && dist < 3.0f) {
            snprintf(prompt, sizeof(prompt), "Square: Tackle");
            if (dist < 1.9f && pressed(&Input::square)) {
                s.state = PED_TACKLED;
                s.stateTimer = 0;
                s.vel = Vec2(0, 0);
                s.brawl = false;
                events.tackles++;
                notice(2, "Suspect tackled! Hold Square to handcuff.");
                return;
            }
        }
        // Out of breath and cornered: give up.
        if (s.stamina <= 0.0f && dist < 7.0f && !s.brawl) {
            if (s.profile.attitude == ATT_HOSTILE && rng.chance(0.5f)) {
                s.brawl = true;   // cornered and angry: he squares up instead
                s.punchTimer = 0.8f;
                s.resisted = true;
                say("Suspect: \"You want some? Come on!\"");
                notice(3, "He's fighting you! Tackle him (Square).");
                return;
            }
            s.state = PED_HANDS_UP;
            s.stateTimer = 0;
            say("Suspect: \"Okay, okay! I'm done!\"");
        }
    }
}

// ================================================================== main police update
void Game::updatePolice(float dt) {
    Ped& me = peds[playerPed];

    // Dispatch answers after a short delay, like a real radio check.
    if (radioWait > 0.0f) {
        radioWait -= dt;
        if (radioWait <= 0.0f && stopPed >= 0) {
            Profile& pr = peds[stopPed].profile;
            char name[40];
            pr.fullName(name, sizeof(name));
            if (radioPending == ACT_RUN_ID) {
                pr.idRan = true;
                cadPerson.valid = true;
                snprintf(cadPerson.name, sizeof(cadPerson.name), "%s", name);
                cadPerson.age = pr.age;
                cadPerson.license = pr.license;
                cadPerson.warrant = pr.warrant;
                cadPerson.minutes = gameMinutes();
                addCadLog(pr.warrant != WARRANT_NONE || pr.license >= LICENSE_SUSPENDED ? 2 : 0, "ID %s: %s, %s", name,
                          pr.license == LICENSE_VALID ? "lic valid" : licenseText(pr.license),
                          pr.warrant == WARRANT_NONE ? "no wants" : (pr.warrant == WARRANT_FELONY ? "FELONY WARRANT" : "MISD WARRANT"));
                notice(1, "Dispatch: %s, age %d. License %s. %s.", name, pr.age, licenseText(pr.license),
                       warrantText(pr.warrant));
            } else if (radioPending == ACT_RUN_PLATE && stopVehicle >= 0) {
                cadRunPlate(stopVehicle);
                const Vehicle& car = vehicles[stopVehicle];
                if (pr.vehicleStolen)
                    notice(1, "Dispatch: Plate %s - that vehicle is REPORTED STOLEN. Use caution.", car.plate);
                else
                    notice(1, "Dispatch: Plate %s, registered to %s. Registration %s.", car.plate, name,
                           pr.registrationExpired ? "EXPIRED" : "valid");
            }
            if (menu.id == MENU_STOP) rebuildStopMenu();
        }
    }

    // ---- Traffic stop progress
    if (stopStage == STOP_SIGNALING && stopVehicle >= 0) {
        stopTimer += dt;
        AiDriver& d = ai[stopVehicle];
        if (stopTimer > 1.0f && (d.mode == DRIVE_CRUISE || d.mode == DRIVE_YIELD)) { d.mode = DRIVE_PULL_OVER; d.yieldTimer = 0.0f; }
        if (d.mode == DRIVE_STOPPED) {
            stopStage = STOP_STOPPED;
            snprintf(objective, sizeof(objective), "Get out (Triangle) and talk to the driver (Cross).");
        }
        if ((vehicles[stopVehicle].pos - playerPos()).len() > 120.0f) {
            notice(0, "You lost track of the vehicle. Stop cancelled.");
            ai[stopVehicle].mode = DRIVE_CRUISE;
            endStop();
        }
    }
    if (fleeTimer >= 0.0f && stopVehicle >= 0) {
        fleeTimer -= dt;
        if (fleeTimer < 0.0f && peds[stopPed].vehicle == stopVehicle) {
            say("*Tires screech*");
            startPursuit(stopVehicle, stopPed);
        }
    }

    // Stop and question any pedestrian on the street.
    if (stopStage == STOP_NONE && !pursuit && custodyPed < 0 && !playerInCar() && menu.id == MENU_NONE && !inputEaten) {
        int best = -1;
        float bestD = 2.2f;
        for (int i = 0; i < MAX_PEDS; ++i) {
            const Ped& p = peds[i];
            if (!p.active || !p.ambient) continue;
            if (p.state != PED_WALK && p.state != PED_IDLE && p.state != PED_WAIT_CROSS && p.state != PED_WATCH && p.state != PED_PATH &&
                p.state != PED_COMMUTER) continue;
            float d = (p.pos - me.pos).len();
            // Must be roughly in front of the officer
            if (d < bestD && headingDir(camYaw).dot((p.pos - me.pos).normalized()) > 0.5f) { bestD = d; best = i; }
        }
        if (best >= 0) {
            snprintf(prompt, sizeof(prompt), "Cross: Stop and question");
            if (pressed(&Input::cross)) {
                Ped& p = peds[best];
                if (rng.chance(p.profile.fleeChance * 0.5f)) {
                    p.state = PED_FLEEING;
                    p.stateTimer = 0.0f;
                    say("Pedestrian: \"I didn't do nothing!\"");
                    suspectVoice(best, VO_S_NOTHING);
                    startPursuit(-1, best);
                } else {
                    p.state = PED_STANDING;
                    p.vel = Vec2(0, 0);
                    stopPed = best;
                    stopVehicle = -1;
                    stopStage = STOP_STOPPED;
                    incidentNumber++;
                    callPriority = 3;
                    char where[64];
                    describeAt(p.pos, p.underground, where, sizeof(where));
                    snprintf(callNarrative[0], sizeof(callNarrative[0]), "Self-initiated pedestrian stop");
                    callNarrative[1][0] = 0;
                    addCadLog(0, "#%d Ped stop, %s", incidentNumber, where);
                    say("Officer: \"Excuse me. Got a minute?\"");
                    openStopMenu();
                }
            }
        }
    }

    // Take a statement from the victim / witness of a call.
    if (calloutState == CO_ACTIVE && calloutWitness >= 0 && !witnessTalked && peds[calloutWitness].active && !playerInCar() &&
        menu.id == MENU_NONE && !inputEaten && (peds[calloutWitness].pos - me.pos).len() < 2.4f) {
        snprintf(prompt, sizeof(prompt), "Cross: Take a statement");
        if (pressed(&Input::cross)) {
            inputEaten = true;
            witnessTalked = true;
            Profile& sp = peds[calloutPed].profile;
            sp.statementTaken = true;
            if (calloutType == CALLOUT_DOMESTIC) {
                static const char* HIT[3] = {"Caller: \"He shoved me into the wall. Then he grabbed my arm. Look.\"",
                                             "Caller: \"He slapped me. Right there, by the stoop. My neighbor saw.\"",
                                             "Caller: \"He threw my phone and pushed me down. I want him gone.\""};
                static const char* NOT[3] = {"Caller: \"We were just yelling. He didn't touch me. I want him to cool off.\"",
                                             "Caller: \"It's about money, okay? It got loud. He never laid a hand on me.\"",
                                             "Caller: \"I just want him to go to his brother's tonight. He didn't hurt me.\""};
                say("%s", sp.assault ? HIT[rng.next() % 3] : NOT[rng.next() % 3]);
            } else if (calloutType == CALLOUT_CRASH) {
                sp.ranRedLight = true;   // the hurt driver saw it
                say("Driver: \"He blew right through the red! My neck... I can't turn my head.\"");
            }
            addCadLog(0, "#%d Statement taken", incidentNumber);
        }
    }

    // Talk to the person we stopped.
    if (stopStage == STOP_STOPPED && stopPed >= 0 && !playerInCar() && menu.id == MENU_NONE && !inputEaten) {
        const Ped& s = peds[stopPed];
        bool talkable = s.state == PED_IN_VEHICLE || s.state == PED_STANDING || s.state == PED_LOITER;
        if (talkable && (me.pos - interactPoint()).len() < 2.4f) {
            snprintf(prompt, sizeof(prompt), "Cross: Talk to %s", s.profile.idChecked ? s.profile.firstName : "the driver");
            if (pressed(&Input::cross)) openStopMenu();
        }
    }

    // ---- Vehicle pursuit
    if (pursuit && pursuitVehicle >= 0) {
        Vehicle& car = vehicles[pursuitVehicle];
        if (lostTimer > 18.0f) {
            endPursuit(false);
        } else {
            // Wrecked or boxed in: the driver bails out.
            bool copClose = false;
            for (int v = 0; v < MAX_VEHICLES; ++v)
                if (vehicles[v].active && isPoliceModel(vehicles[v].model) &&
                    (vehicles[v].pos - car.pos).len() < 14.0f) copClose = true;
            if (!playerInCar() && (me.pos - car.pos).len() < 14.0f) copClose = true;
            if (car.disabled() || (car.speed() < 1.5f && copClose)) stopTimer += dt;
            else stopTimer = maxf(0.0f, stopTimer - dt);
            if (stopTimer > 2.0f && car.driver >= 0) {
                int pi = car.driver;
                exitVehicle(pi);
                ai[pursuitVehicle].mode = DRIVE_PARKED;
                Ped& s = peds[pi];
                float surrender = s.profile.attitude == ATT_HOSTILE ? 0.25f : 0.5f;
                if (car.disabled()) surrender += 0.15f;
                if (rng.chance(surrender)) {
                    s.state = PED_HANDS_UP;
                    say("Suspect: \"Don't shoot! I give up!\"");
                    suspectVoice(pi, VO_S_GIVEUP);
                    snprintf(objective, sizeof(objective), "Hold Square next to the suspect to handcuff them.");
                } else {
                    s.state = PED_FLEEING;
                    say("Suspect: \"You'll never take me alive, pig!\"");
                    notice(1, "Dispatch: Suspect is on foot!");
                    snprintf(objective, sizeof(objective), "Chase the suspect! Sprint with R2, tackle with Square.");
                }
                s.stateTimer = 0;
                pursuitVehicle = -1;
                pursuitPed = pi;
                lostTimer = 0;
            }
        }
    } else if (pursuit && pursuitPed >= 0) {
        updateFootChase(dt);
    }

    // ---- Handcuffing anyone who surrendered or was tackled
    if (!playerInCar() && custodyPed < 0) {
        int target = -1;
        float bestD = 1.8f;
        for (int i = 0; i < MAX_PEDS; ++i) {
            const Ped& s = peds[i];
            if (!s.active || (s.state != PED_HANDS_UP && s.state != PED_TACKLED)) continue;
            float d = (s.pos - me.pos).len();
            if (d < bestD) { bestD = d; target = i; }
        }
        // People found in a raid are covered by the warrant: pat them down first (Cross)
        bool occupant = target >= 0 && (target == raidOcc[0] || target == raidOcc[1]);
        if (occupant && menu.id == MENU_NONE && !peds[target].profile.searched && pressed(&Input::cross) && !inputEaten) {
            inputEaten = true;
            Profile& pr = peds[target].profile;
            pr.searched = true;
            if (pr.contraband >= ITEM_DRUGS) say("Search: %s. That's an arrest.", contrabandText(pr.contraband));
            else say("Search: nothing on them. Backup: \"They're clean, we'll cut them loose.\"");
        }
        if (target >= 0 && menu.id == MENU_NONE) {
            if (occupant && !peds[target].profile.searched)
                snprintf(prompt, sizeof(prompt), "Cross: Search   Hold Square: Handcuff  %d%%", (int)(cuffProgress / 1.2f * 100.0f));
            else
            snprintf(prompt, sizeof(prompt), "Hold Square: Handcuff  %d%%", (int)(cuffProgress / 1.2f * 100.0f));
            if (cur.square) cuffProgress += dt;
            else cuffProgress = maxf(0.0f, cuffProgress - dt * 2.0f);
            if (cuffProgress >= 1.2f) {
                cuffProgress = 0;
                Ped& s = peds[target];
                s.arrestJustified = s.resisted || s.profile.hasProbableCause();
                s.state = PED_CUFFED;
                s.stateTimer = 0;
                custodyPed = target;
                events.cuffs++;
                notice(2, "Suspect in custody.");
                // Someone still sitting in the suspect's car: the partner gets them out and runs them
                int hc = s.homeCar;
                if (hc >= 0 && vehicles[hc].active && vehicles[hc].passenger >= 0 && vehicles[hc].passenger != partnerPed &&
                    partnerPed >= 0 && partnerTask == PT_NONE) {
                    partnerTask = PT_PASSENGER;
                    partnerTaskCar = hc;
                    if (hc != playerCar) ai[hc].mode = DRIVE_PARKED;
                }
                addCadLog(1, "#%d Suspect in custody", incidentNumber);
                say("Officer: \"You're under arrest. You have the right to remain silent.\"");
                snprintf(objective, sizeof(objective), "Walk the suspect to your car's rear door and press Triangle.");
                if (pursuit) endPursuit(true);
                if (stopPed == target) {
                    bool cal = stopPed == calloutPed || (stopVehicle >= 0 && stopVehicle == calloutVehicle);
                    if (stopVehicle >= 0) ai[stopVehicle].mode = DRIVE_PARKED;  // car left at the curb

                    stopVehicle = -1; stopPed = -1; stopStage = STOP_NONE;
                    if (menu.id == MENU_STOP) menu.id = MENU_NONE;
                    (void)cal;
                }
            }
        } else {
            cuffProgress = 0;
        }
    }

    // ---- Transport to the precinct
    bool seated = (custodyPed >= 0 && peds[custodyPed].state == PED_IN_CUSTODY) ||
                  (partnerCustodyPed >= 0 && peds[partnerCustodyPed].state == PED_IN_CUSTODY);
    bool walking = (custodyPed >= 0 && peds[custodyPed].state == PED_CUFFED) ||
                   (partnerCustodyPed >= 0 && peds[partnerCustodyPed].state == PED_CUFFED);
    if (seated && !walking && prisonerNeedsMedical() && world.hospitalInterior >= 0) {
        // Hurt in the arrest: Hudson General first (manageMedical takes it from the ER bay)
        hasWaypoint = true;
        waypoint = hospitalBay();
    } else if (seated && !walking) {
        hasWaypoint = true;
        waypoint = world.precinctDropoff();
        if (playerInCar() && peds[playerPed].vehicle == playerCar) {
            const Vehicle& car = vehicles[playerCar];
            if ((car.pos - waypoint).len() < world.precinctRadius()) {
                if (car.speed() < 1.5f) bookSuspect();
                else snprintf(prompt, sizeof(prompt), "Stop the car to book the suspect");
            }
        }
    }
}

void Game::bookSuspect() {
    bool wasCallout = false;
    // Everyone in custody gets booked: in the back seat, or walked up to the front desk
    int who[2] = {custodyPed, partnerCustodyPed};
    for (int k = 0; k < 2; ++k)
        if (who[k] >= 0 && peds[who[k]].active && (peds[who[k]].state == PED_IN_CUSTODY || peds[who[k]].state == PED_CUFFED))
            bookOne(who[k], &wasCallout, peds[who[k]].state == PED_CUFFED && playerInterior == world.precinctInterior);
    custodyPed = partnerCustodyPed = -1;
    voiceRadio(VO_DSP_BOOKED);
    hasWaypoint = false;
    if (lockupPed >= 0 && peds[lockupPed].state == PED_PRISONER) {
        // The desk sergeant reads the charge off your paperwork (and knows who outranks whom)
        const Profile& pr = peds[lockupPed].profile;
        const char* who = rank >= 2 ? (rank >= 3 ? "Sir" : "Sarge") : "Officer";
        const char* what;
        int line = VO_DESK_BLOTTER;
        if (pr.contraband == ITEM_GUN && pr.searched) { what = "A gun collar. Lab's gonna want that weapon tonight."; line = VO_DESK_GUN; }
        else if (pr.warrant == WARRANT_FELONY) { what = "Felony warrant, huh? Detectives have been looking for this one."; line = VO_DESK_WARRANT; }
        else if (pr.bac >= 0.08f) { what = "DUI. They can sleep it off in here."; line = VO_DESK_DUI; }
        else if (pr.contraband == ITEM_DRUGS && pr.searched) { what = "Narcotics. I'll call the lab for the evidence."; line = VO_DESK_DRUGS; }
        else if (pr.contraband == ITEM_STOLEN_GOODS) { what = "Stolen property. Somebody's gonna be glad to get that back."; line = VO_DESK_STOLEN; }
        else if (peds[lockupPed].resisted) { what = "Fought you, did they? Write it all up."; line = VO_DESK_FOUGHT; }
        else if (pr.warrant == WARRANT_MISDEMEANOR) what = "Bench warrant. Judge sees them in the morning.";
        else what = "Okay, they're on the blotter.";
        voice(line, precinctPoint(world.deskU, world.deskD));
        say("Desk Sgt.: \"%s %s Cell %c, back on the right.\"", who, what, 'A' + lockupCell);
        snprintf(objective, sizeof(objective), "Walk your prisoner to holding cell %c (through the back, on the right).", 'A' + lockupCell);
    } else
    snprintf(objective, sizeof(objective), "Patrol the streets. Watch for speeders and wait for calls.");
    if (wasCallout) endCallout("Call closed with an arrest.");
}

void Game::bookOne(int idx, bool* closesCallout, bool walkIn) {
    Ped& s = peds[idx];
    char name[40];
    s.profile.fullName(name, sizeof(name));
    if (idx == calloutPed || (s.homeCar >= 0 && s.homeCar == calloutVehicle)) *closesCallout = true;
    if (s.arrestJustified) {
        int pts = 100;
        if (s.profile.warrant == WARRANT_FELONY) pts += 50;
        if (s.profile.contraband == ITEM_GUN && s.profile.searched) pts += 30;
        if (s.resisted) pts += 25;
        score += pts;
        arrests++;
        notice(2, "%s booked into the 27th Precinct. +%d", name, pts);
        recordCourtCase(s);
        if (idx == casePed && caseStage == 2) closeCase();
        addCadLog(1, "%s booked, 27th Pct", name);
    } else {
        score -= 150;
        mistakes++;
        notice(3, "Wrongful arrest: you had no probable cause. Charges dropped. -150");
        addCadLog(2, "%s released: no PC for arrest", name);
    }
    if (vehicles[playerCar].rearPassenger == idx) vehicles[playerCar].rearPassenger = -1;
    if (vehicles[playerCar].rearPassenger2 == idx) vehicles[playerCar].rearPassenger2 = -1;
    if (walkIn && s.arrestJustified && world.precinctInterior >= 0) {
        // Booked at the desk: the officer still has to put them in a cell.
        if (lockupPed >= 0 && lockupPed != idx && peds[lockupPed].state == PED_PRISONER) lodgePrisoner(lockupPed, false);
        s.state = PED_PRISONER;
        s.pathKind = 0;
        trail[trailSeq % TRAIL] = peds[playerPed].pos;
        trailSeq++;
        s.pathPos = (float)(trailSeq - 1);
        s.escortedBy = 0;
        s.interior = world.precinctInterior;
        lockupPed = idx;
        // An empty cell if there is one, otherwise the one that has held someone longest
        lockupCell = jailPed[0] < 0 ? 0 : (jailPed[1] < 0 ? 1 : (lockupCell + 1) % World::CELLS);
        return;
    }
    s.active = false;
}

// ================================================================== menus
void Game::addMenuItem(const char* text, int action, bool enabled) {
    if (menu.count >= 16) return;
    MenuItem& it = menu.items[menu.count++];
    snprintf(it.text, sizeof(it.text), "%s", text);
    it.action = action;
    it.enabled = enabled;
}

void Game::openStopMenu() {
    menu.id = MENU_STOP;
    menu.selected = 0;
    rebuildStopMenu();
}

void Game::rebuildStopMenu() {
    if (stopPed < 0) { menu.id = MENU_NONE; return; }
    const Ped& s = peds[stopPed];
    const Profile& pr = s.profile;
    bool inCar = s.vehicle >= 0;
    bool busyRadio = radioWait > 0.0f;
    char name[40];
    if (pr.idChecked) pr.fullName(name, sizeof(name));
    else snprintf(name, sizeof(name), "%s", stopVehicle >= 0 ? "Driver" : "Subject");
    snprintf(menu.title, sizeof(menu.title), "%s - %s", stopVehicle >= 0 ? "Traffic Stop" : "Field Interview", name);
    menu.count = 0;
    addMenuItem("Ask for ID", ACT_ASK_ID, !pr.idChecked);
    addMenuItem(busyRadio ? "Run ID (waiting on dispatch...)" : "Run ID through dispatch", ACT_RUN_ID,
                pr.idChecked && !pr.idRan && !busyRadio);
    if (stopVehicle >= 0) addMenuItem("Run the license plate", ACT_RUN_PLATE, !pr.plateRan && !busyRadio);
    addMenuItem("Breathalyzer test", ACT_BREATH, !pr.breathTested);
    if (inCar) addMenuItem("Order out of the vehicle", ACT_ORDER_OUT, true);
    addMenuItem(stopVehicle >= 0 ? "Search the vehicle" : "Pat down", ACT_SEARCH, !pr.searched && !inCar);
    addMenuItem("Issue a citation", ACT_CITE, true);
    addMenuItem("Place under arrest", ACT_ARREST, true);
    addMenuItem("Release with a warning", ACT_WARN, true);
    addMenuItem("Close", ACT_CLOSE, true);
    if (menu.selected >= menu.count) menu.selected = 0;
    if (!menu.items[menu.selected].enabled) {
        for (int i = 0; i < menu.count; ++i) if (menu.items[i].enabled) { menu.selected = i; break; }
    }
}

const char* calloutTitle(int t) {
    switch (t) {
        case CALLOUT_DUI: return "POSSIBLE DUI";
        case CALLOUT_STOLEN: return "STOLEN VEHICLE";
        case CALLOUT_WANTED: return "WANTED PERSON";
        case CALLOUT_SHOTS: return "SHOTS FIRED";
        case CALLOUT_BURGLARY: return "BURGLARY IN PROGRESS";
        case CALLOUT_CRASH: return "CRASH WITH INJURIES";
        case CALLOUT_DOMESTIC: return "DOMESTIC DISTURBANCE";
        case CALLOUT_WAREHOUSE: return "WAREHOUSE BREAK-IN";
        case CALLOUT_RACING: return "STREET RACING";
        case CALLOUT_SMUGGLING: return "SUSPICIOUS UNLOADING";
        default: return "CALL";
    }
}

static const char* calloutName(int t) {
    switch (t) {
        case CALLOUT_WAREHOUSE: return "warehouse break-in";
        case CALLOUT_RACING: return "street racing";
        case CALLOUT_SMUGGLING: return "suspicious unloading at the docks";
        case CALLOUT_DUI: return "possible drunk driver";
        case CALLOUT_STOLEN: return "stolen vehicle sighting";
        case CALLOUT_WANTED: return "wanted felon spotted";
        case CALLOUT_SHOTS: return "shots fired";
        case CALLOUT_BURGLARY: return "burglary in progress";
        case CALLOUT_CRASH: return "crash with injuries";
        case CALLOUT_DOMESTIC: return "domestic disturbance";
        default: return "call";
    }
}

void Game::openRadioMenu() {
    menu.id = MENU_RADIO;
    menu.selected = 0;
    menu.count = 0;
    snprintf(menu.title, sizeof(menu.title), "Police Radio");
    if (calloutState == CO_OFFERED) {
        char t[64];
        snprintf(t, sizeof(t), "Respond: %s", calloutName(calloutType));
        addMenuItem(t, ACT_ACCEPT_CALLOUT, true);
        addMenuItem("Decline the call", ACT_DECLINE_CALLOUT, true);
    }
    if (stopVehicle >= 0) addMenuItem("Run plate of stopped vehicle", ACT_RUN_PLATE,
                                      stopPed >= 0 && !peds[stopPed].profile.plateRan && radioWait <= 0.0f);
    if (pursuit) addMenuItem("Request backup", ACT_BACKUP, backupCount < 2);
    if (pursuit) addMenuItem(airState == AIR_NONE ? "Request air support (Air 3)" : "Air 3 is up", ACT_REQUEST_AIR, airState == AIR_NONE);
    if ((pursuit && pursuitPed >= 0) || (stopStage == STOP_STOPPED && stopVehicle >= 0))
        addMenuItem(k9State == K9_NONE ? "Request a K-9 unit" : "K-9 unit is on it", ACT_REQUEST_K9, k9State == K9_NONE);
    if (calloutState == CO_ACTIVE && calloutType == CALLOUT_CRASH) addMenuItem("Request EMS", ACT_REQUEST_EMS, !emsRequested);
    if (partnerPed >= 0 && stopVehicle >= 0 && stopPed >= 0) addMenuItem("Partner: run that plate", ACT_PARTNER_PLATE,
                                                                       !peds[stopPed].profile.plateRan && radioWait <= 0.0f);
    if (stopStage != STOP_NONE) addMenuItem("Code 4 - end the stop", ACT_CODE4, true);
    if (rank >= 2) {   // Sergeant: orders for the units on patrol
        bool free = freePatrolUnit(playerPos()) >= 0;
        addMenuItem(unitOnOrder(ORD_BACKUP) >= 0 ? "Sgt: a unit is coming to you" : "Sgt: unit, back me up", ACT_SGT_BACKUP,
                    free && unitOnOrder(ORD_BACKUP) < 0);
        if (calloutState == CO_OFFERED) addMenuItem("Sgt: unit, take this call", ACT_SGT_CALL, free);
        if (pursuit) addMenuItem(unitOnOrder(ORD_PERIMETER) >= 0 ? "Sgt: perimeter is set" : "Sgt: units, set a perimeter", ACT_SGT_PERIMETER,
                                 free && unitOnOrder(ORD_PERIMETER) < 0);
    }
    if (towableNear(playerPos()) >= 0 || towStage != 0)
        addMenuItem(towStage != 0 ? "Tow truck is on the job" : "Request a tow truck", ACT_TOW, towStage == 0);
    {
        const Vehicle& mine = vehicles[playerCar];
        int flats = 0;
        for (int k = 0; k < 4; ++k) flats += (mine.flatTires >> k) & 1;
        if (mine.disabled() || mine.fireTimer > 0.0f || flats >= 2 || mine.health < 25.0f)
            addMenuItem(spareUnit >= 0 ? "Spare car is on the way" : spareCar >= 0 ? "Spare car is waiting" : "Request a spare car",
                        ACT_SPARE_CAR, spareUnit < 0 && spareCar < 0);
    }
    addMenuItem("Close", ACT_CLOSE, true);
}

void Game::openPauseMenu() {
    menu.id = MENU_PAUSE;
    pauseSettings = false;
    pauseUpdates = false;
    menu.selected = 0;
    menu.count = 0;
    snprintf(menu.title, sizeof(menu.title), "Paused - %s, HCPD   (shift %d, %d h on the job)", rankName(rank), shiftsWorked, (int)(careerSeconds / 3600.0f));
    addMenuItem("Resume", ACT_RESUME, true);
    addMenuItem("Respawn at the precinct", ACT_RESPAWN, true);
    addMenuItem("Settings: car, paint, partner, weather, sound, display", ACT_SETTINGS, true);
    {
        char t[64];
        if (updateCheck == 6) snprintf(t, sizeof(t), "Updates: new build %s downloaded - install it", newestBuild);
        else if (updateCheck == 5) snprintf(t, sizeof(t), "Updates: downloading the new build (%d%%)", (int)(updateProgress * 100.0f));
        else if (updateCheck == 3) snprintf(t, sizeof(t), "Updates: a newer build is out!");
        else snprintf(t, sizeof(t), "Updates: your build and the newest");
        addMenuItem(t, ACT_UPDATES, true);
    }
    addMenuItem("Start a day shift (08:00)", ACT_SHIFT_DAY, true);
    addMenuItem("Start a night shift (22:00)", ACT_SHIFT_NIGHT, true);
    addMenuItem("Drive R2/L2  Circle lights  L3 siren  L1 pull over  R1 CAD", ACT_NONE, false);
    addMenuItem("Triangle in/out  Cross talk  Select radio  Square cuff", ACT_NONE, false);
    addMenuItem("Build: " PP_BUILD, ACT_NONE, false);
}

void Game::onUpdateCheck(const char* releaseSha) {
    if (!releaseSha || !releaseSha[0]) { updateCheck = 4; return; }
    snprintf(newestBuild, sizeof(newestBuild), "%.7s", releaseSha);
    // PP_BUILD is "abc1234 2026-12-09" (or "dev build" locally: nothing to compare)
    const char* mine = PP_BUILD;
    bool dev = strncmp(mine, "dev", 3) == 0;
    bool same = !dev && strncmp(mine, newestBuild, 7) == 0;
    updateCheck = same || dev ? 2 : 3;
    // The Vita downloads it by itself next (onUpdateProgress); no notice until it's ready
}

void Game::onUpdateProgress(float done) {
    if (updateCheck != 3 && updateCheck != 5) return;
    updateCheck = 5;
    updateProgress = done < 0.0f ? 0.0f : done > 1.0f ? 1.0f : done;
}

void Game::onUpdateDownloaded(bool ok) {
    if (ok) {
        updateCheck = 6;
        updateProgress = 1.0f;
        notice(2, "Poly Police build %s is downloaded. It installs the next time you start the game (or Pause > Updates > Install now).", newestBuild);
    } else {
        updateCheck = 7;
        notice(1, "The new build (%s) couldn't be downloaded. The game tries again at the next start.", newestBuild);
    }
    if (pauseUpdates) openUpdatesMenu();   // the page is open: show it straight away
}

void Game::openUpdatesMenu() {
    menu.id = MENU_PAUSE;
    pauseSettings = false;
    pauseUpdates = true;
    menu.selected = 0;
    menu.count = 0;
    snprintf(menu.title, sizeof(menu.title), "Updates   (Circle: back)");
    char t[64];
    snprintf(t, sizeof(t), "This build: %s", PP_BUILD);
    addMenuItem(t, ACT_NONE, false);
    if (updateCheck == 3) snprintf(t, sizeof(t), "Newest on GitHub: %s  -  newer, getting it", newestBuild);
    else if (updateCheck == 5) snprintf(t, sizeof(t), "Newest on GitHub: %s  -  downloading %d%%", newestBuild, (int)(updateProgress * 100.0f));
    else if (updateCheck == 6) snprintf(t, sizeof(t), "Newest on GitHub: %s  -  downloaded, ready", newestBuild);
    else if (updateCheck == 7) snprintf(t, sizeof(t), "Newest on GitHub: %s  -  download failed", newestBuild);
    else if (updateCheck == 2) snprintf(t, sizeof(t), "Newest on GitHub: %s  -  you're up to date", newestBuild[0] ? newestBuild : "this one");
    else if (updateCheck == 1) snprintf(t, sizeof(t), "Newest on GitHub: checking...");
    else if (updateCheck == 4) snprintf(t, sizeof(t), "Newest on GitHub: couldn't reach GitHub");
    else snprintf(t, sizeof(t), "Newest on GitHub: not checked");
    addMenuItem(t, ACT_NONE, false);
    snprintf(t, sizeof(t), "Last update installed: %s", lastUpdateNote[0] ? lastUpdateNote : "none yet");
    addMenuItem(t, ACT_NONE, false);
    if (updateCheck == 6) addMenuItem("Install now (saves, installs, restarts)", ACT_UPDATE_INSTALL, true);
    addMenuItem("The game checks GitHub by itself over Wi-Fi and downloads", ACT_NONE, false);
    addMenuItem("new builds; they install the next time you start it.", ACT_NONE, false);
    addMenuItem("Back", ACT_SETTINGS_BACK, true);
}

void Game::openSettingsMenu() {
    menu.id = MENU_PAUSE;
    pauseUpdates = false;
    pauseSettings = true;
    menu.selected = 0;
    menu.count = 0;
    snprintf(menu.title, sizeof(menu.title), "Settings   (Circle: back)");
    {
        char t[64];
        snprintf(t, sizeof(t), "Patrol car: %s%s", carChoice ? "Police utility" : "Police sedan", rank < 1 ? "  (more at Senior Officer)" : "");
        addMenuItem(t, ACT_NEXT_CAR, rank >= 1);
        int next = -1;
        for (int l = 0; l < LIVERIES; ++l) if (liveryRank(l) > rank) { next = l; break; }
        if (next >= 0) snprintf(t, sizeof(t), "Paint: %s  (next at %s)", liveryName(livery), rankName(liveryRank(next)));
        else snprintf(t, sizeof(t), "Paint: %s", liveryName(livery));
        addMenuItem(t, ACT_NEXT_LIVERY, rank >= 1);
    }
    addMenuItem(partnerOn ? "Partner: riding with you" : "Partner: riding alone", ACT_TOGGLE_PARTNER, true);
    {
        char wx[48];
        if (weather.mode == 0) snprintf(wx, sizeof(wx), "Weather: changes (now %s)", weatherName(weather.kind));
        else snprintf(wx, sizeof(wx), "Weather: always %s", weatherName(weather.mode - 1));
        addMenuItem(wx, ACT_WEATHER, true);
    }
    addMenuItem(musicOn ? "Music: ON" : "Music: off", ACT_TOGGLE_MUSIC, true);
    addMenuItem(haptics.enabled ? "Vibration: ON" : "Vibration: off", ACT_TOGGLE_VIBRATION, true);
    if (hasPerfOption) addMenuItem(perfMode ? "Display: smoother frame rate" : "Display: best detail", ACT_TOGGLE_PERF, true);
    addMenuItem(cullFlip ? "Graphics fix: inside-out models (ON)" : "Graphics fix: inside-out models (off)", ACT_TOGGLE_CULL, true);
    addMenuItem("Back", ACT_SETTINGS_BACK, true);
}

void Game::selectMenuAction(int action) {
    for (int i = 0; i < menu.count; ++i) if (menu.items[i].action == action) { menu.selected = i; return; }
}

void Game::handleMenu() {
    if (menu.count == 0) { menu.id = MENU_NONE; return; }
    if (cur.menuPick >= 0 && cur.menuPick < menu.count) {   // touch: tapped a line
        inputEaten = true;
        menu.selected = cur.menuPick;
        if (menu.items[cur.menuPick].enabled) doAction(menu.items[cur.menuPick].action);
        return;
    }
    int dir = pressed(&Input::down) ? 1 : (pressed(&Input::up) ? -1 : 0);
    if (dir != 0) {
        int i = menu.selected;
        for (int n = 0; n < menu.count; ++n) {
            i = (i + dir + menu.count) % menu.count;
            if (menu.items[i].enabled) { menu.selected = i; break; }
        }
    }
    if (menu.id == MENU_PAUSE && (pauseSettings || pauseUpdates) && pressed(&Input::circle)) {   // a page: Circle goes back
        inputEaten = true;
        bool fromUpdates = pauseUpdates;
        openPauseMenu();
        selectMenuAction(fromUpdates ? ACT_UPDATES : ACT_SETTINGS);
        return;
    }
    if (pressed(&Input::circle) || (menu.id == MENU_PAUSE && pressed(&Input::start))) {
        inputEaten = true;
        menu.id = MENU_NONE;
        return;
    }
    if (pressed(&Input::cross)) {
        inputEaten = true;   // this press belongs to the menu, nothing else
        const MenuItem& it = menu.items[menu.selected];
        if (it.enabled) doAction(it.action);
    }
}

void Game::doAction(int action) {
    if (action >= ACT_IV_CHARGE && action <= ACT_IV_END) { interviewAction(action); return; }
    if (action == ACT_REPORT_INFO) return;
    if (action == ACT_COURT_GO) {
        // The courthouse goes on the GPS; testimony happens at the witness stand
        menu.id = MENU_NONE;
        if (world.courtInterior >= 0) {
            hasWaypoint = true;
            waypoint = world.interiors[world.courtInterior].doorPos() - world.interiors[world.courtInterior].inward * 1.5f;
            notice(1, "Criminal Court is marked on the GPS. Take the stand in the courtroom.");
        }
        return;
    }
    if (action >= ACT_COURT_A0 && action <= ACT_COURT_A2) { courtAnswerPick(action - ACT_COURT_A0); return; }
    if (action == ACT_IA_HONEST || action == ACT_IA_DEFEND || action == ACT_IA_REP || action == ACT_IA_REP_TALK) { iaAnswer(action); return; }
    if (action >= ACT_APPEAL_A0 && action <= ACT_APPEAL_A2) { appealAnswerPick(action - ACT_APPEAL_A0); return; }
    if (action == ACT_DESK_CASE || action == ACT_DESK_FOOTAGE || action == ACT_DESK_UNIT) { ltDeskAction(action); return; }
    if (action == ACT_REPORT_SAVE) { saveRequested = true; menu.id = MENU_NONE; notice(1, "Report filed. Career saved."); return; }
    if (action == ACT_REPORT_SIGN_OFF) {
        // Sign off and come back for the next tour (day after night, night after day)
        int m = (int)fmodf(gameMinutesF(), 1440.0f);
        bool day = m >= 5 * 60 && m < 20 * 60;
        menu.id = MENU_NONE;
        startShift(day ? 22 * 60 : 8 * 60);
        shiftsWorked++;
        saveRequested = true;
        notice(2, "Signed off. Back on for the %s tour.", day ? "night" : "day");
        return;
    }
    int stopMenu = menu.id == MENU_STOP;
    Ped* s = stopPed >= 0 ? &peds[stopPed] : 0;
    switch (action) {
    case ACT_CLOSE:
    case ACT_RESUME:
        menu.id = MENU_NONE;
        return;

    case ACT_ASK_ID: {
        if (!s) break;
        bool firstTime = !s->profile.idChecked;
        s->profile.idChecked = true;
        char name[40];
        s->profile.fullName(name, sizeof(name));
        if (firstTime && s->profile.twist != TWIST_NONE) {
            static const char* T[6] = {"",
                "\"I'm diabetic... my sugar crashed. There's juice in the glovebox.\" (%s, %d)",
                "\"Stolen? It WAS stolen, in March. Police found it. Here's my license.\" (%s, %d)",
                "\"It was firecrackers, officer! Leftovers from the Fourth. Look, here's the bag.\" (%s, %d)",
                "\"I own the place! I came back for my keys and set off my own alarm.\" (%s, %d)",
                "\"We were yelling, okay? Nobody touched anybody. Here's my ID.\" (%s, %d)"};
            say(T[s->profile.twist], name, s->profile.age);
        } else if (s->profile.license == LICENSE_NONE) {
            say("\"I... left my license at home. Name's %s.\"", name);
        } else if (s->profile.attitude == ATT_HOSTILE) {
            static const char* H[4] = {"\"Why'd you stop me? Fine. Here.\" (%s, %d)", "\"This is harassment. Take it.\" (%s, %d)",
                                       "\"You got nothing better to do? Here.\" (%s, %d)", "\"I know my rights. ...Here.\" (%s, %d)"};
            say(H[rng.next() % 4], name, s->profile.age);
        } else if (s->profile.attitude == ATT_NERVOUS) {
            static const char* N[3] = {"\"S-sure, officer. Here you go.\" (%s, %d)", "\"Is something wrong? Here, here.\" (%s, %d)",
                                       "\"I didn't do anything, I swear. Here.\" (%s, %d)"};
            say(N[rng.next() % 3], name, s->profile.age);
        } else {
            static const char* C[3] = {"\"Of course, officer.\" (%s, %d)", "\"Sure thing. Long night?\" (%s, %d)",
                                       "\"No problem. What's this about?\" (%s, %d)"};
            say(C[rng.next() % 3], name, s->profile.age);
        }
        if (s->profile.bac >= 0.08f) notice(0, "You smell alcohol on their breath.");
        else if (s->profile.contraband == ITEM_DRUGS && rng.chance(0.5f)) notice(0, "You notice a strong smell of cannabis.");
        break;
    }
    case ACT_RUN_ID:
    case ACT_RUN_PLATE:
        if (!s) break;
        radioWait = 3.0f;
        radioPending = action;
        notice(1, action == ACT_RUN_ID ? "Unit 27: Dispatch, run a name for me." : "Unit 27: Dispatch, run a plate for me.");
        voiceRadio(VO_DSP_STANDBY);
        if (menu.id == MENU_RADIO) menu.id = MENU_NONE;
        break;

    case ACT_BREATH:
        if (!s) break;
        s->profile.breathTested = true;
        if (s->profile.bac >= 0.08f)
            notice(3, "Breathalyzer: %.3f BAC - over the legal limit (0.08)!", s->profile.bac);
        else
            notice(2, "Breathalyzer: %.3f BAC - under the limit.", s->profile.bac);
        break;

    case ACT_ORDER_OUT:
        if (!s || s->vehicle < 0) break;
        if (rng.chance(s->profile.fleeChance * 0.4f)) {
            say("*The driver throws it into gear!*");
            startPursuit(s->vehicle, stopPed);
            return;
        }
        {
            int v = s->vehicle;
            exitVehicle(stopPed);
            ai[v].mode = DRIVE_PARKED;
            s->state = PED_STANDING;
            say("%s", s->profile.attitude == ATT_HOSTILE ? "\"Whatever, man.\"" : "\"Okay, okay. I'm getting out.\"");
            if (s->profile.attitude != ATT_HOSTILE) suspectVoice(stopPed, VO_S_GETTINGOUT);
        }
        break;

    case ACT_SEARCH:
        if (!s) break;
        s->profile.searched = true;
        if (s->profile.contraband == ITEM_NONE)
            notice(2, "Search complete: you found %s.", contrabandText(s->profile.contraband));
        else
            notice(3, "Search complete: you found %s!", contrabandText(s->profile.contraband));
        break;

    case ACT_CITE:
    case ACT_WARN:
        resolveStop(action);
        return;

    case ACT_ARREST: {
        if (!s) break;
        if (s->vehicle >= 0) {
            int v = s->vehicle;
            exitVehicle(stopPed);
            ai[v].mode = DRIVE_PARKED;
        }
        menu.id = MENU_NONE;
        float run = s->profile.fleeChance * 0.6f + (s->profile.attitude == ATT_HOSTILE ? 0.15f : 0.0f);
        if (rng.chance(run)) {
            s->state = PED_FLEEING;
            s->stateTimer = 0;
            say("Suspect: \"No way!\"");
            int pi = stopPed;
            startPursuit(-1, pi);
            stopPed = -1;
        } else {
            s->state = PED_HANDS_UP;
            s->stateTimer = 0;
            say("Officer: \"Turn around, hands behind your back.\"");
            snprintf(objective, sizeof(objective), "Hold Square next to the suspect to handcuff them.");
        }
        return;
    }

    case ACT_ACCEPT_CALLOUT:
        startCallout();
        menu.id = MENU_NONE;
        return;
    case ACT_DECLINE_CALLOUT:
        calloutState = CO_IDLE;
        nextCalloutIn = rng.range(40.0f, 70.0f);
        notice(1, "Dispatch: Copy, Unit 27. Another unit will take it.");
        menu.id = MENU_NONE;
        return;
    case ACT_BACKUP:
        spawnBackup();
        voiceRadio(VO_DSP_BACKUP);
        menu.id = MENU_NONE;
        return;
    case ACT_CODE4:
        if (stopVehicle >= 0 && stopPed >= 0 && peds[stopPed].vehicle >= 0) ai[stopVehicle].mode = DRIVE_CRUISE;
        notice(1, "Unit 27: Dispatch, show me Code 4.");
        endStop();
        menu.id = MENU_NONE;
        return;
    case ACT_TOGGLE_CULL:
        cullFlip = !cullFlip;
        openSettingsMenu();
        selectMenuAction(ACT_TOGGLE_CULL);
        lastSettingsAction = ACT_TOGGLE_CULL;
        return;
    case ACT_TOGGLE_VIBRATION:
        haptics.enabled = !haptics.enabled;
        openSettingsMenu();
        selectMenuAction(ACT_TOGGLE_VIBRATION);
        lastSettingsAction = ACT_TOGGLE_VIBRATION;
        return;
    case ACT_TOGGLE_MUSIC:
        musicOn = !musicOn;
        openSettingsMenu();
        selectMenuAction(ACT_TOGGLE_MUSIC);
        lastSettingsAction = ACT_TOGGLE_MUSIC;
        return;
    case ACT_SGT_BACKUP: {
        int v = freePatrolUnit(playerPos());
        if (v >= 0) {
            orderUnit(v, ORD_BACKUP, playerPos());
            notice(1, "Sgt. 27: %s, meet me at my location. %s: Copy, Sarge, on my way.", vehicles[v].plate, vehicles[v].plate);
        }
        menu.id = MENU_NONE;
        return;
    }
    case ACT_SGT_CALL: {
        int v = freePatrolUnit(calloutPos);
        if (v >= 0 && calloutState == CO_OFFERED) {
            orderUnit(v, ORD_CALL, calloutPos);
            notice(1, "Sgt. 27: Dispatch, give the call to %s. %s: Copy, Sarge, responding.", vehicles[v].plate, vehicles[v].plate);
            addCadLog(0, "#%d assigned to %s by Sgt. 27", incidentNumber, vehicles[v].plate);
            calloutState = CO_IDLE;
            nextCalloutIn = rng.range(50.0f, 80.0f);
            score += 5;   // running the squad counts
        }
        menu.id = MENU_NONE;
        return;
    }
    case ACT_SGT_PERIMETER: {
        // Box the area ahead of the suspect: up to two units park on the corners he's heading for
        Vec2 s = suspectPos();
        Vec2 heading = pursuitVehicle >= 0 ? vehicles[pursuitVehicle].vel : (pursuitPed >= 0 ? peds[pursuitPed].vel : Vec2(0, 0));
        Vec2 dir = heading.lenSq() > 0.5f ? heading.normalized() : (s - playerPos()).normalized();
        float reach = pursuitVehicle >= 0 ? 110.0f : 55.0f;
        Vec2 spots[2] = {s + dir * reach, s + dir * (reach * 0.5f) + dir.right() * (reach * 0.7f)};
        int sent = 0;
        for (int k = 0; k < 2; ++k) {
            Vec2 corner = world.nodePos(world.nearestNode(spots[k]));
            int v = freePatrolUnit(corner);
            if (v < 0) break;
            orderUnit(v, ORD_PERIMETER, corner);
            sent++;
        }
        if (sent) {
            notice(1, "Sgt. 27: All units, set up a perimeter ahead of him. %d unit%s moving to the corners.", sent, sent > 1 ? "s" : "");
            addCadLog(0, "#%d perimeter, %d unit%s", incidentNumber, sent, sent > 1 ? "s" : "");
        }
        menu.id = MENU_NONE;
        return;
    }
    case ACT_TOW: {
        int w = towableNear(playerPos());
        events.radioChirps++;
        if (w >= 0 && requestTow(w)) {
            notice(1, "Unit 27: Dispatch, I need a hook at my location. Dispatch: Copy, Hudson Towing is on the way.");
            addCadLog(0, "Tow requested, plate %s", vehicles[w].plate);
        } else notice(0, "Dispatch: No tow trucks free right now, twenty-seven.");
        menu.id = MENU_NONE;
        return;
    }
    case ACT_SPARE_CAR: {
        events.radioChirps++;
        spareUnit = dispatchUnit(carChoice && rank >= 1 ? MODEL_POLICE_SUV : MODEL_POLICE, playerPos());
        if (spareUnit >= 0) {
            Vehicle& s = vehicles[spareUnit];
            strcpy(s.plate, "HCPD-41");
            s.siren = SIREN_OFF;   // lights only, no hurry
            notice(1, "Unit 27: Dispatch, my car's out of service, need a spare. Dispatch: Copy, one's on the way.");
            voiceRadio(VO_DSP_BACKUP);
            addCadLog(0, "Spare car requested for unit 27");
        } else notice(0, "Dispatch: Nothing free right now, twenty-seven. Try again in a minute.");
        menu.id = MENU_NONE;
        return;
    }
    case ACT_REQUEST_EMS: {
        emsRequested = true;
        events.radioChirps++;
        Vec2 scene = calloutVehicle >= 0 ? vehicles[calloutVehicle].pos : playerPos();
        emsUnit = dispatchUnit(MODEL_AMBULANCE, scene);
        fireUnit = dispatchUnit(MODEL_FIRETRUCK, scene + Vec2(0.0f, 0.0f));
        emsTimer = emsUnit >= 0 ? 0.0f : 25.0f;   // no ambulance free: EMS arrives "off screen"
        notice(1, "Unit 27: Dispatch, start EMS and fire to my location, one injured. Dispatch: En route.");
        voiceRadio(VO_DSP_EMS);
        addCadLog(0, "#%d EMS + FD requested", incidentNumber);
        menu.id = MENU_NONE;
        return;
    }
    case ACT_REQUEST_AIR:
        requestAir();
        menu.id = MENU_NONE;
        return;
    case ACT_REQUEST_K9:
        requestK9();
        menu.id = MENU_NONE;
        return;
    case ACT_NEXT_CAR:
    case ACT_NEXT_LIVERY:
        if (playerInCar()) { notice(0, "Park and step out to change the car."); return; }
        if (action == ACT_NEXT_CAR) {
            do carChoice = (carChoice + 1) % PATROL_CARS; while (carRank(carChoice) > rank);
        } else {
            do livery = (livery + 1) % LIVERIES; while (liveryRank(livery) > rank);
        }
        applyPatrolCar();
        openSettingsMenu();
        selectMenuAction(action);
        lastSettingsAction = action;
        return;
    case ACT_TOGGLE_PARTNER:
        partnerOn = !partnerOn;
        if (partnerOn) spawnPartner(); else removePartner();
        openSettingsMenu();
        selectMenuAction(ACT_TOGGLE_PARTNER);
        lastSettingsAction = ACT_TOGGLE_PARTNER;
        return;
    case ACT_PARTNER_PLATE:
        say("%s: \"I'll run it. Give me a sec.\"", partnerPed >= 0 && peds[partnerPed].female ? "Reyes" : "Kowalski");
        doAction(ACT_RUN_PLATE);
        return;
    case ACT_WEATHER:
        weather.mode = (weather.mode + 1) % (WX_KINDS + 1);   // changes, clear, overcast, rain, fog
        if (weather.mode == 0) weather.timer = 300.0f;
        openSettingsMenu();
        selectMenuAction(ACT_WEATHER);
        lastSettingsAction = ACT_WEATHER;
        return;
    case ACT_SETTINGS:
        openSettingsMenu();
        if (lastSettingsAction) selectMenuAction(lastSettingsAction);
        return;
    case ACT_SETTINGS_BACK: {
        bool fromUpdates = pauseUpdates;
        openPauseMenu();
        selectMenuAction(fromUpdates ? ACT_UPDATES : ACT_SETTINGS);
        return;
    }
    case ACT_UPDATE_INSTALL:
        saveRequested = true;
        installRequested = true;
        return;
    case ACT_UPDATES:
        openUpdatesMenu();
        selectMenuAction(ACT_SETTINGS_BACK);
        return;
    case ACT_SHIFT_DAY:
    case ACT_SHIFT_NIGHT:
        startShift(action == ACT_SHIFT_DAY ? 8 * 60 : 22 * 60);
        shiftsWorked++;
        saveRequested = true;
        menu.id = MENU_NONE;
        return;
    case ACT_TOGGLE_PERF:
        perfMode = !perfMode;
        openSettingsMenu();
        selectMenuAction(ACT_TOGGLE_PERF);
        lastSettingsAction = ACT_TOGGLE_PERF;
        return;
    case ACT_RESPAWN: {
        respawnAtPrecinct();
        menu.id = MENU_NONE;
        return;
    }
    default:
        break;
    }
    if (stopMenu && menu.id == MENU_STOP) rebuildStopMenu();
}

// ================================================================== callouts
void Game::updateCallouts(float dt) {
    bool busy = stopStage != STOP_NONE || pursuit || custodyPed >= 0;
    if (calloutState == CO_IDLE) {
        if (!busy) nextCalloutIn -= dt;
        if (nextCalloutIn <= 0.0f) offerCallout();
        return;
    }
    if (calloutState == CO_OFFERED) {
        calloutTimer -= dt;
        if (calloutTimer <= 0.0f) {
            calloutState = CO_IDLE;
            nextCalloutIn = rng.range(40.0f, 80.0f);
            notice(1, "Dispatch: Disregard, Unit 27. Another unit has it.");
        }
        return;
    }
    // Active callout
    calloutTimer += dt;
    if (custodyPed >= 0) return;  // suspect in custody: the call closes when they're booked
    Vec2 me = playerPos();
    if (calloutType == CALLOUT_CRASH && emsRequested && emsTimer > 0.0f) {
        emsTimer -= dt;
        if (emsTimer <= 0.0f) {
            notice(1, "Dispatch: EMS on scene, transporting the injured driver.");
            score += 20;
            if (calloutWitness >= 0 && calloutWitness != stopPed) { peds[calloutWitness].active = false; }
            calloutWitness = witnessTalked ? -1 : calloutWitness;
        }
    }
    if (calloutType == CALLOUT_SHOTS || calloutType == CALLOUT_BURGLARY || calloutType == CALLOUT_CRASH || calloutType == CALLOUT_DOMESTIC) {
        if (calloutPed < 0 || !peds[calloutPed].active) { if (custodyPed != calloutPed) endCallout("Lost the suspect."); return; }
        Ped& s = peds[calloutPed];
        // Shots fired: frightened people run from the corner as you get close
        if (calloutType == CALLOUT_SHOTS && calloutExtra[0] < 0 && (s.pos - me).len() < 90.0f) {
            for (int k = 0; k < 2; ++k) {
                int b = spawnPed(s.pos + Vec2(rng.range(-6.0f, 6.0f), 5.0f + k * 3.0f), rng.range(-PI, PI), 0.0f);
                if (b < 0) continue;
                Ped& by = peds[b];
                by.ambient = true;
                attachToSidewalk(by);
                by.state = PED_PANIC;
                by.stateTimer = 0.0f;
                by.danger = s.pos;
                by.timer = rng.range(8.0f, 12.0f);
                calloutExtra[k] = b;
            }
            panicNear(s.pos, 35.0f);
        }
        if (!calloutSpotted) {
            hasWaypoint = true;
            waypoint = calloutType == CALLOUT_BURGLARY ? world.interiors[calloutRoom].doorPos() : s.pos;
            float near = calloutType == CALLOUT_BURGLARY ? 16.0f : (calloutType == CALLOUT_SHOTS ? 28.0f : 22.0f);
            Vec2 ref = calloutType == CALLOUT_BURGLARY ? world.interiors[calloutRoom].doorPos() : s.pos;
            if ((ref - me).len() < near) {
                calloutSpotted = true;
                if ((calloutType == CALLOUT_SHOTS || calloutType == CALLOUT_BURGLARY) && rng.chance(s.profile.fleeChance)) {
                    say(calloutType == CALLOUT_SHOTS ? "Suspect: \"Get away from me!\"" : "Burglar: \"Cops!\"");
                    suspectVoice(calloutPed, calloutType == CALLOUT_SHOTS ? VO_S_GETAWAY : VO_S_COPS);
                    s.state = PED_FLEEING;
                    s.interior = -1;
                    startPursuit(-1, calloutPed);
                } else {
                    s.state = PED_STANDING;
                    stopPed = calloutPed;
                    stopVehicle = -1;
                    stopStage = STOP_STOPPED;
                    if (calloutType == CALLOUT_BURGLARY) {
                        notice(0, "Someone is hiding inside. Go in and talk to them (Cross).");
                        snprintf(objective, sizeof(objective), "Question the person inside, search them, decide.");
                    } else if (calloutType == CALLOUT_SHOTS) {
                        notice(0, "The suspect stops. Talk to him and search him.");
                        snprintf(objective, sizeof(objective), "Question and search the suspect.");
                    } else if (calloutType == CALLOUT_CRASH) {
                        notice(0, "Check on the hurt driver (Cross), call EMS (Select), then talk to the other driver.");
                    } else {
                        say("\"Get out of my face! This is none of your business!\"");
                        notice(0, "Take a statement from the caller (Cross), then talk to the other party.");
                    }
                }
            }
        }
        return;
    }
    if (isNorthportCallout(calloutType)) { updateNorthportCallout(dt); return; }
    if (calloutType == CALLOUT_WANTED) {
        if (calloutPed < 0 || !peds[calloutPed].active) { if (custodyPed != calloutPed) endCallout("Lost the suspect."); return; }
        Ped& s = peds[calloutPed];
        if (!calloutSpotted) {
            hasWaypoint = true;
            waypoint = s.pos;
            if ((s.pos - me).len() < 20.0f) {
                calloutSpotted = true;
                char name[40];
                s.profile.fullName(name, sizeof(name));
                if (rng.chance(s.profile.fleeChance)) {
                    say("Suspect: \"Cops!\"");
                    suspectVoice(calloutPed, VO_S_COPS);
                    s.state = PED_FLEEING;
                    startPursuit(-1, calloutPed);
                } else {
                    s.state = PED_STANDING;
                    stopPed = calloutPed;
                    stopVehicle = -1;
                    stopStage = STOP_STOPPED;
                    notice(0, "The man matches the description. Talk to him (Cross).");
                    snprintf(objective, sizeof(objective), "Talk to the suspect, confirm his identity, and arrest him.");
                }
            }
        }
        return;
    }
    // Vehicle callouts (drunk driver / stolen car)
    if (calloutVehicle < 0 || !vehicles[calloutVehicle].active) { endCallout("Lost the vehicle."); return; }
    const Vehicle& car = vehicles[calloutVehicle];
    if (!calloutSpotted) {
        // Dispatch gives updated "last seen" locations every few seconds.
        if (fmodf(calloutTimer, 8.0f) < dt) {
            calloutPos = car.pos + Vec2(rng.range(-30.0f, 30.0f), rng.range(-30.0f, 30.0f));
            hasWaypoint = true;
            waypoint = calloutPos;
        }
        if ((car.pos - me).len() < 55.0f && !world.lineBlocked(me, car.pos)) {
            calloutSpotted = true;
            char col[16];
            colorName(car.color, col, sizeof(col));
            notice(0, "Suspect vehicle spotted: %s %s, plate %s. Pull it over (L1).", col, modelName(car.model), car.plate);
        }
    } else if (stopVehicle != calloutVehicle && !pursuit) {
        hasWaypoint = true;
        waypoint = car.pos;
    }
}

void Game::offerCallout(int forceType) {
    calloutType = rng.rangeInt(1, CALLOUT_TYPES - 1);
    if (lateNight() && rng.chance(0.4f)) calloutType = rng.chance(0.6f) ? CALLOUT_DUI : CALLOUT_BURGLARY;   // bars let out, shops are dark
    Vec2 me = playerPos();
    {
        Vec2 np((world.avenueX(World::RIVER_COL + 1) + world.avenueX(World::AVENUES - 1)) * 0.5f,
                (world.streetZ(World::NORTH_S0) + world.streetZ(World::NORTH_S1)) * 0.5f);
        bool nearNorthport = (np - me).len() < 1300.0f;
        if (isNorthportCallout(calloutType) && !nearNorthport) calloutType = rng.rangeInt(1, CALLOUT_WAREHOUSE - 1);
        if (nearNorthport && lateNight() && rng.chance(0.3f)) calloutType = CALLOUT_SMUGGLING;   // the docks are busy at night
    }
    if (forceType > 0) calloutType = forceType;
    for (int tries = 0; tries < 40; ++tries) {
        Node n;
        if (world.randomNodeNear(rng, me, 200.0f, 480.0f, &n, 0)) { calloutPos = world.nodePos(n); break; }
    }
    calloutRoom = -1;
    if (isNorthportCallout(calloutType)) {
        // Northport: a warehouse street, Vernon Blvd, or the waterfront road on the north shore
        int a = World::RIVER_COL + 1 + rng.rangeInt(0, 1), s = rng.rangeInt(World::NORTH_S0 + 1, World::NORTH_S1 - 2);
        if (calloutType == CALLOUT_RACING) { a = World::RIVER_COL + 1; s = World::NORTH_S0 + 1; }
        if (calloutType == CALLOUT_SMUGGLING) s = World::NORTH_S1;
        calloutPos = world.nodePos(Node{a, s});
    }
    if (calloutType == CALLOUT_BURGLARY) {
        // A shop (not the precinct) a few blocks away
        int best = -1;
        float bestScore = 1e9f;
        for (int r = 0; r < world.interiorCount; ++r) {
            if (r == world.precinctInterior || r == world.courtInterior) continue;
            float d = (world.interiors[r].doorPos() - me).len();
            float score = absf(d - 320.0f) + rng.range(0.0f, 120.0f);
            if (d > 150.0f && score < bestScore) { bestScore = score; best = r; }
        }
        if (best < 0) calloutType = CALLOUT_WANTED;
        else { calloutRoom = best; calloutPos = world.interiors[best].doorPos(); }
    }
    char where[64];
    world.describeLocation(calloutPos, where, sizeof(where));
    calloutState = CO_OFFERED;
    calloutTimer = 25.0f;
    incidentNumber++;
    callPriority = (calloutType == CALLOUT_DUI || calloutType == CALLOUT_DOMESTIC) ? 2 : 1;
    if (calloutType == CALLOUT_DUI) {
        static const char* A[3] = {"RP reports vehicle swerving across lanes", "Car hit the curb twice, kept going",
                                   "Bartender reports drunk patron drove off"};
        snprintf(callNarrative[0], sizeof(callNarrative[0]), "%s", A[rng.next() % 3]);
        snprintf(callNarrative[1], sizeof(callNarrative[1]), "Possible intoxicated driver");
    } else if (calloutType == CALLOUT_STOLEN) {
        snprintf(callNarrative[0], sizeof(callNarrative[0]), "LPR hit on vehicle reported stolen");
        snprintf(callNarrative[1], sizeof(callNarrative[1]), "Occupant may flee. Use caution");
    } else if (calloutType == CALLOUT_SHOTS) {
        static const char* A[3] = {"Multiple callers report shots fired", "ShotSpotter alert, 3 rounds", "RP heard bangs, saw man running"};
        snprintf(callNarrative[0], sizeof(callNarrative[0]), "%s", A[rng.next() % 3]);
        snprintf(callNarrative[1], sizeof(callNarrative[1]), "Male seen running. Possibly armed");
    } else if (calloutType == CALLOUT_BURGLARY) {
        snprintf(callNarrative[0], sizeof(callNarrative[0]), "Alarm company: break-in at %s", world.interiors[calloutRoom].name);
        snprintf(callNarrative[1], sizeof(callNarrative[1]), "Subject may still be inside");
    } else if (calloutType == CALLOUT_CRASH) {
        snprintf(callNarrative[0], sizeof(callNarrative[0]), "Two-car collision, one driver hurt");
        snprintf(callNarrative[1], sizeof(callNarrative[1]), "Request EMS on arrival");
    } else if (calloutType == CALLOUT_WAREHOUSE) {
        static const char* A[3] = {"Alarm at a Northport warehouse, loading dock", "Security guard sees men loading a van",
                                   "Night watchman reports a forced roll-up door"};
        snprintf(callNarrative[0], sizeof(callNarrative[0]), "%s", A[rng.next() % 3]);
        snprintf(callNarrative[1], sizeof(callNarrative[1]), "Van at the curb, driver may be waiting");
    } else if (calloutType == CALLOUT_RACING) {
        snprintf(callNarrative[0], sizeof(callNarrative[0]), "Two cars racing on Vernon Blvd, running reds");
        snprintf(callNarrative[1], sizeof(callNarrative[1]), "Coupe and a sedan. Expect a pursuit");
    } else if (calloutType == CALLOUT_SMUGGLING) {
        snprintf(callNarrative[0], sizeof(callNarrative[0]), "Harbor unit: crates unloaded from a boat");
        snprintf(callNarrative[1], sizeof(callNarrative[1]), "Box truck on the north shore road");
    } else if (calloutType == CALLOUT_DOMESTIC) {
        static const char* A[3] = {"Neighbor reports couple fighting outside", "RP hears screaming on the street",
                                   "Caller says her ex won't leave"};
        snprintf(callNarrative[0], sizeof(callNarrative[0]), "%s", A[rng.next() % 3]);
        snprintf(callNarrative[1], sizeof(callNarrative[1]), "Separate parties, take statements");
    } else {
        snprintf(callNarrative[0], sizeof(callNarrative[0]), "RP saw subject with open felony warrant");
        snprintf(callNarrative[1], sizeof(callNarrative[1]), "Last seen on the corner, on foot");
    }
    addCadLog(0, "#%d P%d %s pending", incidentNumber, callPriority, calloutName(calloutType));
    notice(1, "Dispatch: Unit 27, %s near %s. Respond? (Select)", calloutName(calloutType), where);
    voiceRadio(VO_DSP_DUI + calloutType - CALLOUT_DUI);
}

void Game::startCallout() {
    calloutState = CO_ACTIVE;
    calloutTimer = 0.0f;
    addCadLog(0, "#%d Unit 27 responding", incidentNumber);
    calloutSpotted = false;
    calloutVehicle = calloutPed = -1;
    calloutWitness = -1; witnessTalked = false; emsRequested = false; emsTimer = 0.0f;
    calloutExtra[0] = calloutExtra[1] = calloutExtra[2] = -1;
    Node n = world.nearestNode(calloutPos);
    Vec2 corner = world.nodePos(n) + Vec2(World::ROAD_HALF + 2.0f, World::ROAD_HALF + 2.0f);
    if (isNorthportCallout(calloutType)) {
        if (!startNorthportCallout(n)) { calloutState = CO_IDLE; return; }
    } else if (calloutType == CALLOUT_SHOTS) {
        // The shooter hangs around the corner; frightened people run from it
        calloutPed = spawnPed(corner, 0.0f, 1.0f);
        if (calloutPed < 0) { calloutState = CO_IDLE; return; }
        Ped& s = peds[calloutPed];
        s.state = PED_LOITER;
        s.profile.contraband = ITEM_GUN;
        s.profile.attitude = ATT_HOSTILE;
        s.profile.fleeChance = 0.85f;
        if (rng.chance(0.25f)) {   // it was fireworks
            s.profile.contraband = rng.chance(0.4f) ? ITEM_OPEN_CONTAINER : ITEM_NONE;
            s.profile.attitude = ATT_NERVOUS;
            s.profile.fleeChance = 0.08f;
            s.profile.warrant = WARRANT_NONE;
            s.profile.twist = TWIST_FIREWORKS;
        }
        notice(1, "Dispatch: Shots fired near %s. Suspect is a male on foot, possibly armed. Code 3.", "the marker");
        snprintf(objective, sizeof(objective), "Find the suspect, stop him and search him.");
    } else if (calloutType == CALLOUT_BURGLARY) {
        const Interior& r = world.interiors[calloutRoom];
        calloutPed = spawnPed(r.toWorld(r.width * 0.5f, r.depth * 0.65f), 0.0f, 0.8f);
        if (calloutPed < 0) { calloutState = CO_IDLE; return; }
        Ped& s = peds[calloutPed];
        s.state = PED_LOITER;
        s.interior = calloutRoom;
        s.profile.contraband = ITEM_STOLEN_GOODS;
        s.profile.attitude = ATT_NERVOUS;
        s.profile.fleeChance = 0.55f;
        if (rng.chance(0.25f)) {   // the owner tripped his own alarm
            s.profile.contraband = ITEM_NONE;
            s.profile.warrant = WARRANT_NONE;
            s.profile.license = LICENSE_VALID;
            s.profile.attitude = ATT_CALM;
            s.profile.fleeChance = 0.0f;
            s.profile.twist = TWIST_OWNER;
        }
        notice(1, "Dispatch: Alarm at %s. Possible burglary in progress. Code 2.", r.name);
        snprintf(objective, sizeof(objective), "Check %s. Find the burglar.", r.name);
    } else if (calloutType == CALLOUT_CRASH) {
        // Two wrecked cars in the intersection; one driver hurt, the other caused it
        Node to = n;
        for (int dir = 0; dir < 4; ++dir) {
            Node t = n;
            if (dir == 0) t.a++; else if (dir == 1) t.a--; else if (dir == 2) t.s++; else t.s--;
            if (world.linkExists(n, t)) { to = t; break; }
        }
        int a = spawnVehicle(rng.chance(0.5f) ? MODEL_SEDAN : MODEL_COMPACT, n, to, 9.0f, 0.0f, true);
        int b = spawnVehicle(rng.chance(0.5f) ? MODEL_SUV : MODEL_TAXI, n, to, 14.5f, 0.7f, true);
        if (a < 0 || b < 0) { if (a >= 0) despawnVehicle(a); if (b >= 0) despawnVehicle(b); calloutState = CO_IDLE; return; }
        vehicles[b].heading += 0.6f;   // knocked sideways
        vehicles[a].health = rng.range(5.0f, 25.0f);
        vehicles[b].health = 0.0f;
        // Three kinds of wreck: a T-bone (caved-in nose into a door side), a rear-end
        // (nose into the trunk) or a rollover (the other car only clipped)
        int scene = forceCrashScene >= 0 ? forceCrashScene : (int)(rng.next() % 3);
        if (scene == 0) {
            vehicles[b].applyCrash(Vehicle::CRASH_HEAD_ON, rng.range(0.4f, 1.0f), rng.next());
            vehicles[a].applyCrash(rng.chance(0.5f) ? Vehicle::CRASH_T_BONED_LEFT : Vehicle::CRASH_T_BONED_RIGHT, rng.range(0.2f, 0.8f), rng.next());
            vehicles[a].dent[Vehicle::DENT_FRONT] = rng.range(0.1f, 0.3f);
        } else if (scene == 1) {
            vehicles[b].applyCrash(Vehicle::CRASH_HEAD_ON, rng.range(0.3f, 0.8f), rng.next());
            vehicles[a].applyCrash(Vehicle::CRASH_REAR_ENDED, rng.range(0.4f, 1.0f), rng.next());
        } else {
            vehicles[b].applyCrash(Vehicle::CRASH_ROLLED, rng.range(0.4f, 1.0f), rng.next());
            vehicles[a].applyCrash(Vehicle::CRASH_HEAD_ON, rng.range(0.0f, 0.3f), rng.next());
            pendingTowWreck = b;          // a car on its roof always gets a hook: dispatch sends one
            pendingTowTimer = 25.0f;
        }
        vehicles[a].health = rng.range(5.0f, 25.0f);
        vehicles[b].health = 0.0f;
        ai[a].mode = ai[b].mode = DRIVE_PARKED;
        int hurt = vehicles[a].driver, other = vehicles[b].driver;
        exitVehicle(hurt);
        exitVehicle(other);
        peds[hurt].state = PED_LOITER;
        peds[hurt].profile = Profile();
        { Rng r2(rng.next()); peds[hurt].profile.generate(r2, 0.0f); }
        Profile& pr = peds[other].profile;
        pr.ranRedLight = false;   // only the witness can tell you
        if (rng.chance(0.45f)) pr.bac = rng.range(0.09f, 0.18f);
        calloutPed = other;
        calloutWitness = hurt;
        calloutVehicle = b;
        calloutExtra[0] = a;
        notice(1, "Dispatch: Two-car crash, one party injured. Request EMS when you get there. Code 3.");
        snprintf(objective, sizeof(objective), "Secure the crash: request EMS (Select), talk to both drivers.");
    } else if (calloutType == CALLOUT_DOMESTIC) {
        Vec2 spot = corner + Vec2(12.0f, 0.0f);
        calloutPed = spawnPed(spot, PI * 0.5f, 0.6f);
        calloutWitness = spawnPed(spot + Vec2(1.4f, 0.0f), -PI * 0.5f, 0.0f);
        if (calloutPed < 0 || calloutWitness < 0) { calloutState = CO_IDLE; return; }
        Ped& s = peds[calloutPed];
        s.state = PED_LOITER;
        s.profile.attitude = ATT_HOSTILE;
        s.profile.assault = rng.chance(0.65f);
        if (!s.profile.assault && rng.chance(0.6f)) s.profile.twist = TWIST_JUST_LOUD;
        s.profile.fleeChance = 0.2f;
        if (rng.chance(0.4f)) s.profile.bac = rng.range(0.05f, 0.14f);
        peds[calloutWitness].state = PED_LOITER;
        peds[calloutWitness].profile.attitude = ATT_NERVOUS;
        notice(1, "Dispatch: Domestic disturbance on the street, two parties. Code 2.");
        snprintf(objective, sizeof(objective), "Separate them. Take a statement, then deal with the other party.");
    } else if (calloutType == CALLOUT_WANTED) {
        // Standing on a sidewalk corner near the reported spot.
        Vec2 spot = world.nodePos(n) + Vec2(World::ROAD_HALF + 1.8f, World::ROAD_HALF + 1.8f);
        if (spot.x > world.maxX() - 3.0f) spot.x -= 2.0f * (World::ROAD_HALF + 1.8f);
        if (spot.z > world.maxZ() - 3.0f) spot.z -= 2.0f * (World::ROAD_HALF + 1.8f);
        calloutPed = spawnPed(spot, 0.0f, 0.9f);
        if (calloutPed < 0) { calloutState = CO_IDLE; return; }
        Ped& s = peds[calloutPed];
        s.state = PED_LOITER;
        s.profile.warrant = WARRANT_FELONY;
        s.profile.fleeChance = 0.5f;
        char name[40];
        s.profile.fullName(name, sizeof(name));
        notice(1, "Dispatch: Suspect is %s, wanted on a felony warrant. Code 3.", name);
        snprintf(objective, sizeof(objective), "Find the wanted suspect at the marked location.");
    } else {
        Node to = n;
        for (int dir = 0; dir < 4; ++dir) {
            Node t = n;
            if (dir == 0) t.a++; else if (dir == 1) t.a--; else if (dir == 2) t.s++; else t.s--;
            if (world.linkExists(n, t)) { to = t; break; }
        }
        int model = rng.chance(0.5f) ? MODEL_SEDAN : MODEL_SUV;
        calloutVehicle = spawnVehicle(model, n, to, 20.0f, 0.5f, true);
        if (calloutVehicle < 0) { calloutState = CO_IDLE; return; }
        Ped& d = peds[vehicles[calloutVehicle].driver];
        if (calloutType == CALLOUT_DUI) {
            d.profile.bac = rng.range(0.11f, 0.2f);
            if (rng.chance(0.5f)) d.profile.contraband = ITEM_OPEN_CONTAINER;
            if (rng.chance(0.22f)) {   // not drunk: a diabetic having a low
                d.profile.bac = 0.0f;
                d.profile.contraband = ITEM_NONE;
                d.profile.twist = TWIST_DIABETIC;
            }
            ai[calloutVehicle].drunk = true;
            notice(1, "Dispatch: Caller reports a vehicle swerving across lanes. Code 2.");
            snprintf(objective, sizeof(objective), "Find the swerving car near the marker and pull it over.");
        } else {
            d.profile.vehicleStolen = true;
            d.profile.fleeChance = 0.6f;
            if (rng.chance(0.2f)) {   // an old report that was never cleared: the car is the owner's
                d.profile.vehicleStolen = false;
                d.profile.fleeChance = 0.0f;
                d.profile.attitude = ATT_NERVOUS;
                d.profile.twist = TWIST_RECOVERED_CAR;
            }
            char col[16];
            colorName(vehicles[calloutVehicle].color, col, sizeof(col));
            notice(1, "Dispatch: Stolen %s %s, plate %s. Approach with caution.", col,
                   modelName(vehicles[calloutVehicle].model), vehicles[calloutVehicle].plate);
            snprintf(objective, sizeof(objective), "Locate the stolen car near the marker and stop it.");
        }
    }
    hasWaypoint = true;
    waypoint = calloutPos;
    notice(1, "Unit 27: Show me responding.");
}

void Game::endCallout(const char* reason) {
    if (calloutState == CO_ACTIVE && reason) {
        notice(1, "Dispatch: %s", reason);
        addCadLog(0, "#%d Closed: %s", incidentNumber, reason);
        if (calloutType == CALLOUT_CRASH && !emsRequested) {
            score -= 30; mistakes++;
            notice(3, "Nobody called EMS for the injured driver. -30");
        }
    }
    calloutWitness = -1; witnessTalked = false; calloutRoom = -1; emsRequested = false; emsTimer = 0.0f;
    calloutState = CO_IDLE;
    calloutType = CALLOUT_NONE;
    calloutVehicle = calloutPed = -1;
    calloutSpotted = false;
    nextCalloutIn = rng.range(50.0f, 100.0f);
    if (custodyPed < 0) hasWaypoint = false;
}

// ================================================================== AI patrol units
void Game::managePatrols(float dt) {
    int count = 0;
    for (int v = 0; v < MAX_VEHICLES; ++v) {
        if (!vehicles[v].active || ai[v].role != ROLE_PATROL) continue;
        count++;
        Vehicle& car = vehicles[v];
        AiDriver& d = ai[v];
        d.stopClock += dt;
        if (d.order != ORD_NONE) { updateOrder(v, dt); continue; }
        // Join a pursuit nearby
        if (pursuit && pursuitVehicle >= 0 && d.mode == DRIVE_CRUISE && car.driver >= 0 &&
            (vehicles[pursuitVehicle].pos - car.pos).len() < 220.0f) {
            d.mode = DRIVE_CHASE;
            d.chaseTarget = pursuitVehicle;
            d.next = pickNextNode(v, d.from, d.to);
            car.lightsOn = true;
            car.siren = SIREN_WAIL;
            notice(1, "Dispatch: %s is joining the pursuit.", car.plate);
            addCadLog(0, "%s joined pursuit #%d", car.plate, incidentNumber);
            continue;
        }
        if (d.mode == DRIVE_CRUISE && car.driver >= 0 && car.lightsOn) { car.lightsOn = false; car.siren = SIREN_OFF; d.stopClock = 0.0f; }
        // Start an ambient traffic stop now and then
        if (d.mode == DRIVE_CRUISE && car.driver >= 0 && d.stopClock > 70.0f && !pursuit && rng.chance(dt * 0.15f)) {
            Vec2 fwd = car.forward();
            for (int o = 0; o < MAX_VEHICLES; ++o) {
                const Vehicle& c = vehicles[o];
                if (o == v || !c.active || c.driver < 0 || isPoliceModel(c.model) || ai[o].mode != DRIVE_CRUISE) continue;
                if (o == stopVehicle || o == calloutVehicle || o == pursuitVehicle) continue;
                Vec2 rel = c.pos - car.pos;
                float along = rel.dot(fwd), lat = rel.dot(car.right());
                if (along > 4.0f && along < 40.0f && absf(lat) < 3.0f) {
                    d.mode = DRIVE_COP_STOP;
                    d.stopTarget = o;
                    d.stopClock = 0.0f;
                    d.waitTimer = 0.0f;
                    d.yieldTimer = rng.range(25.0f, 35.0f);   // how long the officer talks to the driver
                    car.lightsOn = true;
                    ai[o].mode = DRIVE_PULL_OVER;
                    ai[o].yieldTimer = 0.0f;
                    char where[64];
                    world.describeLocation(c.pos, where, sizeof(where));
                    if ((car.pos - playerPos()).len() < 300.0f) notice(1, "%s: Dispatch, show me on a traffic stop, %s.", car.plate, where);
                    patrolStopsSeen++;
                    break;
                }
            }
        }
        // Run the stop: park behind, walk to the window, talk, walk back, release.
        if (d.mode == DRIVE_COP_STOP) {
            int t = d.stopTarget;
            bool targetOk = t >= 0 && vehicles[t].active && vehicles[t].driver >= 0;
            int cop = car.driver >= 0 ? car.driver : -1;
            if (cop < 0) for (int i = 0; i < MAX_PEDS; ++i) if (peds[i].active && peds[i].homeCar == v && peds[i].isCop) cop = i;
            if (!targetOk || pursuit) {
                if (t >= 0 && vehicles[t].active && ai[t].mode == DRIVE_STOPPED) ai[t].mode = DRIVE_CRUISE;
                if (car.driver >= 0) { d.mode = DRIVE_CRUISE; car.lightsOn = false; }
                else if (cop >= 0 && peds[cop].state == PED_GOTO) { peds[cop].state = PED_WALK_TO_CAR; }
                continue;
            }
            bool parked = ai[t].mode == DRIVE_STOPPED && car.speed() < 0.4f && (car.pos - vehicles[t].pos).len() < 16.0f;
            if (parked && car.driver >= 0 && d.waitTimer == 0.0f) {
                // Officer gets out and walks to the driver's window
                int c = car.driver;
                exitVehicle(c);
                peds[c].homeCar = v;
                peds[c].state = PED_GOTO;
                peds[c].target = vehicles[t].driverDoorPos() - vehicles[t].forward() * 0.6f - vehicles[t].right() * 0.3f;
                d.waitTimer = 0.01f;
                events.doorSlams++;
            }
            if (d.waitTimer > 0.0f) {
                d.waitTimer += dt;
                if (d.waitTimer > d.yieldTimer && cop >= 0 && peds[cop].state == PED_GOTO) {
                    // Done: release the driver and head back
                    peds[cop].state = PED_WALK_TO_CAR;
                    ai[t].mode = DRIVE_CRUISE;
                    ai[t].laneOffset = World::CURB_OFFSET;
                }
                if (car.driver >= 0 && d.waitTimer > 5.0f) {
                    // Back in the car (WALK_TO_CAR put the driver in and set cruise)
                    d.mode = DRIVE_CRUISE;
                    car.lightsOn = false;
                    d.stopClock = 0.0f;
                }
            }
        }
    }
    // Keep a couple of units on patrol in the district
    if (count >= PATROL_UNITS + (rank >= 2 ? 1 : 0) + extraUnits) return;   // a sergeant has one more unit on the street
    Vec2 me = playerPos();
    for (int tries = 0; tries < 10; ++tries) {
        Node from, to;
        if (!world.randomNodeNear(rng, me, 140.0f, 340.0f, &from, &to)) continue;
        int v = spawnVehicle(rng.chance(0.45f) ? MODEL_POLICE_SUV : MODEL_POLICE, from, to, 15.0f, 0.0f, true);
        if (v < 0) return;
        static int unitNo = 9;
        snprintf(vehicles[v].plate, sizeof(vehicles[v].plate), "HCPD-%02d", unitNo);
        unitNo = unitNo >= 48 ? 9 : unitNo + 3;
        ai[v].role = ROLE_PATROL;
        ai[v].redRunner = false;
        ai[v].cruiseSpeed = SPEED_LIMIT;
        ai[v].stopClock = rng.range(0.0f, 50.0f);
        return;
    }
}

// Driving for a patrol car that's pulling someone over.
void Game::updatePatrol(int v, float dt) {
    Vehicle& car = vehicles[v];
    AiDriver& d = ai[v];
    int t = d.stopTarget;
    if (t < 0 || !vehicles[t].active) { car.controls = VehicleControls(); car.controls.handbrake = true; return; }
    const Vehicle& tgt = vehicles[t];
    Vec2 spot = tgt.pos - tgt.forward() * 8.0f;
    float dist = (spot - car.pos).len();
    if (ai[t].mode == DRIVE_STOPPED) {
        // Park right behind the stopped car.
        bool behindUs = (spot - car.pos).dot(car.forward()) < 0.0f;
        if (dist < 1.5f || (behindUs && (tgt.pos - car.pos).len() < 14.0f)) {
            car.controls = VehicleControls(); car.controls.handbrake = true; return;
        }
        steerToward(v, spot, minf(5.0f, dist * 0.7f + 0.5f), dt);
        return;
    }
    // Follow it while it pulls over.
    float speed = tgt.speed() + clampf((dist - 2.0f) * 0.5f, -3.0f, 4.0f);
    steerToward(v, spot + tgt.forward() * minf(dist, 6.0f), maxf(0.0f, speed), dt);
}

// ================================================================== pursuit tracking
void Game::updatePursuitVisibility(float dt) {
    if (!pursuit || pursuitVehicle < 0) return;
    Vec2 s = vehicles[pursuitVehicle].pos;
    bool seen = false;
    // The player (in or out of the car) and every police unit can keep eyes on the suspect.
    Vec2 me = playerPos();
    if ((s - me).len() < 120.0f && !world.lineBlocked(me, s)) seen = true;
    if (airHasEyes) seen = true;   // Air 3 is overhead
    for (int v = 0; v < MAX_VEHICLES && !seen; ++v) {
        const Vehicle& c = vehicles[v];
        if (!c.active || !isPoliceModel(c.model) || v == playerCar || c.driver < 0) continue;
        if ((c.pos - s).len() < 120.0f && !world.lineBlocked(c.pos, s)) seen = true;
    }
    AiDriver& d = ai[pursuitVehicle];
    if (seen) {
        if (!suspectVisible && lostTimer > 4.0f) notice(1, "Dispatch: Units have eyes on the suspect again.");
        suspectVisible = true;
        lastSeen = s;
        d.hideTimer = 0.0f;
        lostTimer = maxf(0.0f, lostTimer - dt * 2.0f);
        hasWaypoint = false;
    } else {
        suspectVisible = false;
        lostTimer += dt;
        d.hideTimer += dt;
        // The GPS shows where the suspect was last seen; dispatch updates every few seconds.
        hasWaypoint = true;
        waypoint = lastSeen;
        if (fmodf(lostTimer, 6.0f) < dt && lostTimer > 3.0f) {
            char where[64], dir[4];
            world.describeLocation(lastSeen, where, sizeof(where));
            Vec2 h = vehicles[pursuitVehicle].vel;
            static const char* names[8] = {"north", "northeast", "east", "southeast", "south", "southwest", "west", "northwest"};
            int idx = ((int)floorf((dirHeading(h) + PI / 8.0f) / (PI / 4.0f)) % 8 + 8) % 8;
            (void)dir;
            notice(1, "Dispatch: Suspect last seen near %s, heading %s.", where, names[idx]);
        }
    }
}

// ================================================================== background radio chatter
void Game::radioChatter(float dt) {
    chatterTimer -= dt;
    if (chatterTimer > 0.0f) return;
    chatterTimer = rng.range(45.0f, 110.0f);
    if (pursuit || menu.id != MENU_NONE) return;
    static const char* lines[] = {
        "Dispatch: Any unit, noise complaint at %s.",
        "Dispatch: Unit 14, 10-52 requested at %s, EMS en route.",
        "Unit 31: Dispatch, show me 10-8 from %s.",
        "Dispatch: Shoplifter detained by store security near %s. Unit 9 responding.",
        "Dispatch: Report of a fender bender at %s, no injuries.",
        "Unit 22: Dispatch, I'll be out on a pedestrian stop at %s.",
        "Dispatch: Units be advised, water main break reported at %s.",
        "Dispatch: Domestic disturbance at %s, Units 12 and 18 responding.",
        "Unit 40: Dispatch, Code 4 at %s.",
        "Dispatch: Suspicious package reported near %s. Bomb squad notified.",
    };
    Node n;
    if (!world.randomNodeNear(rng, playerPos(), 150.0f, 1400.0f, &n, 0)) n = world.nearestNode(playerPos());
    char where[64];
    world.describeLocation(world.nodePos(n), where, sizeof(where));
    int k = rng.rangeInt(0, (int)(sizeof(lines) / sizeof(lines[0])) - 1);
    char buf[112];
    snprintf(buf, sizeof(buf), lines[k], where);
    notice(1, "%s", buf);
}

// ================================================================== Northport callouts
// Warehouse break-in: a van at the curb with the getaway driver inside, a burglar loading it.
// Dock smuggling: a box truck on the waterfront road, a man carrying crates to it.
// Street racing: two cars flat out on Vernon Blvd.
bool Game::startNorthportCallout(const Node& n) {
    Node to = n;
    for (int dir = 0; dir < 4; ++dir) {
        Node t = n;
        if (dir == 0) t.a++; else if (dir == 1) t.a--; else if (dir == 2) t.s++; else t.s--;
        if (world.linkExists(n, t) && World::boroughOf(t.s) == 2) { to = t; if (dir < 2) break; }
    }
    if (calloutType == CALLOUT_RACING) {
        Node r0 = {World::RIVER_COL + 1, World::NORTH_S0}, r1 = {World::RIVER_COL + 1, World::NORTH_S0 + 1};
        int a = spawnVehicle(MODEL_COUPE, r0, r1, 30.0f, 0.6f, true);
        int b = spawnVehicle(rng.chance(0.5f) ? MODEL_SEDAN : MODEL_COMPACT, r0, r1, 14.0f, 0.4f, true);
        if (a < 0 || b < 0) { if (a >= 0) despawnVehicle(a); if (b >= 0) despawnVehicle(b); return false; }
        int racers[2] = {a, b};
        for (int k = 0; k < 2; ++k) {
            AiDriver& d = ai[racers[k]];
            d.racer = true;
            d.redRunner = true;
            d.cruiseSpeed = k == 0 ? 31.0f : 29.0f;
            vehicles[racers[k]].vel = vehicles[racers[k]].forward() * 20.0f;
            Profile& pr = peds[vehicles[racers[k]].driver].profile;
            pr.speeding = 25;
            pr.fleeChance = k == 0 ? 1.0f : 0.0f;
            pr.attitude = k == 0 ? ATT_HOSTILE : ATT_NERVOUS;
            if (rng.chance(0.4f)) pr.license = LICENSE_SUSPENDED;
        }
        calloutVehicle = a;
        calloutExtra[0] = b;
        notice(1, "Dispatch: Two vehicles racing on Vernon Blvd, a coupe and a sedan. Code 3.");
        snprintf(objective, sizeof(objective), "Catch the street racers in Northport.");
        return true;
    }
    bool dock = calloutType == CALLOUT_SMUGGLING;
    int model = dock ? MODEL_BOX_TRUCK : MODEL_VAN;
    int v = spawnVehicle(model, n, to, 34.0f, 0.8f, true);
    if (v < 0) return false;
    Vehicle& car = vehicles[v];
    car.pos = car.pos + car.right() * (World::CURB_OFFSET - World::LANE_OFFSET);   // at the curb
    car.vel = Vec2(0, 0);
    ai[v].mode = DRIVE_PARKED;
    ai[v].laneOffset = ai[v].targetOffset = World::CURB_OFFSET;
    if (car.passenger >= 0) { peds[car.passenger].active = false; car.passenger = -1; }
    int drv = car.driver;
    // The man at the back of the vehicle (on the sidewalk side)
    Vec2 back = car.pos - car.forward() * (car.spec().length * 0.5f + 1.3f) + car.right() * 1.2f;
    int m = spawnPed(back, car.heading, 0.8f);
    if (m < 0) { despawnVehicle(v); return false; }
    Ped& s = peds[m];
    s.state = PED_LOITER;
    s.homeCar = v;
    s.profile.attitude = ATT_NERVOUS;
    s.profile.fleeChance = 0.5f;
    Profile& dp = peds[drv].profile;
    if (dock) {
        s.profile.contraband = rng.chance(0.4f) ? ITEM_GUN : ITEM_DRUGS;
        dp.contraband = s.profile.contraband;           // the cargo
        if (rng.chance(0.5f)) dp.warrant = WARRANT_FELONY;
        notice(1, "Dispatch: Harbor unit reports crates going from a boat into a box truck, north shore. Code 2.");
        snprintf(objective, sizeof(objective), "Check the box truck on the Northport waterfront.");
    } else {
        s.profile.contraband = ITEM_STOLEN_GOODS;
        dp.contraband = ITEM_STOLEN_GOODS;
        if (rng.chance(0.35f)) dp.warrant = WARRANT_MISDEMEANOR;
        notice(1, "Dispatch: Burglary at a Northport warehouse, suspects loading a van. Code 2.");
        snprintf(objective, sizeof(objective), "Stop the warehouse burglars in Northport.");
    }
    calloutVehicle = v;
    calloutPed = m;
    calloutPos = car.pos;
    return true;
}

void Game::updateNorthportCallout(float dt) {
    (void)dt;
    Vec2 me = playerPos();
    if (calloutType == CALLOUT_RACING) {
        int a = calloutVehicle, b = calloutExtra[0];
        if (a < 0 || !vehicles[a].active) { endCallout("Lost the racers."); return; }
        const Vehicle& car = vehicles[a];
        if (!calloutSpotted) {
            if (fmodf(calloutTimer, 5.0f) < dt) { calloutPos = car.pos; hasWaypoint = true; waypoint = calloutPos; }
            bool seen = (car.pos - me).len() < 70.0f && !world.lineBlocked(me, car.pos);
            const Vehicle& cop = vehicles[playerCar];
            if (seen && (cop.lightsOn || (car.pos - me).len() < 30.0f)) {
                calloutSpotted = true;
                if (car.driver >= 0) peds[car.driver].profile.racing = true;
                if (b >= 0 && vehicles[b].active) {
                    ai[b].racer = false;               // the second one gives up the race
                    ai[b].redRunner = false;
                    ai[b].cruiseSpeed = SPEED_LIMIT;
                    if (vehicles[b].driver >= 0) peds[vehicles[b].driver].profile.racing = true;
                }
                ai[a].racer = false;
                say("Dispatch: \"Unit 27, the coupe is not stopping!\"");
                startPursuit(a, -1);
                notice(0, "The coupe runs. The sedan slows down: pull it over after (L1).");
            }
        }
        return;
    }
    // Warehouse / docks
    int v = calloutVehicle;
    if (calloutPed < 0 || !peds[calloutPed].active) { if (custodyPed != calloutPed) endCallout("Lost the suspect."); return; }
    if (v < 0 || !vehicles[v].active) return;
    Ped& s = peds[calloutPed];
    Vehicle& car = vehicles[v];
    if (calloutSpotted) return;
    hasWaypoint = true;
    waypoint = car.pos;
    // The man keeps carrying things to the back of the vehicle
    if (s.state == PED_LOITER) s.heading = car.heading + PI + sinf(calloutTimer * 0.7f) * 0.8f;
    if ((car.pos - me).len() > 34.0f || world.lineBlocked(me, car.pos)) return;
    calloutSpotted = true;
    float r = rng.range(0.0f, 1.0f);
    bool dock = calloutType == CALLOUT_SMUGGLING;
    if (r < 0.4f && car.driver >= 0) {
        // Both jump in and take off
        s.vehicle = v; s.state = PED_IN_VEHICLE; car.passenger = calloutPed;
        say(dock ? "Lookout: \"Go, go, go!\"" : "Driver: \"Cops! Get in!\"");
        ai[v].laneOffset = World::CURB_OFFSET;
        ai[v].targetOffset = World::LANE_OFFSET;
        startPursuit(v, -1);
    } else if (r < 0.7f) {
        // He drops everything and runs; the driver leaves him behind
        say(dock ? "Suspect: \"Harbor cops!\"" : "Burglar: \"Cops! Run!\"");
        s.state = PED_FLEEING;
        s.stateTimer = 0.0f;
        startPursuit(-1, calloutPed);
        if (car.driver >= 0) { ai[v].mode = DRIVE_CRUISE; ai[v].targetOffset = World::LANE_OFFSET; ai[v].cruiseSpeed = SPEED_LIMIT + 6.0f; }
        calloutVehicle = -1;
    } else {
        // They give up: both told to stay put; he sits back in the passenger seat
        s.vehicle = v; s.state = PED_IN_VEHICLE; car.passenger = calloutPed;
        ai[v].mode = DRIVE_STOPPED;
        stopVehicle = v;
        stopPed = car.driver;
        stopStage = STOP_STOPPED;
        say("Officer: \"Police! Both of you, stay in the vehicle!\"");
        notice(0, "They stay put. Talk to the driver (Cross), search, decide. Your partner watches the passenger.");
        snprintf(objective, sizeof(objective), "Talk to the driver. Search for the %s.", dock ? "cargo" : "stolen goods");
    }
}
