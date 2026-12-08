// Officer health and the people who fight back: armed suspects shoot, cornered ones throw punches,
// cars knock you down and hard crashes hurt. The body and the bulletproof vest have separate bars:
// the vest soaks up shots to the chest until it is spent, and the body only heals so far on its own.
// A fresh vest and the first aid kit are in your locker at the precinct.
#include "Game.h"
#include <stdio.h>
#include <string.h>

// Put the officer back at the precinct with the cruiser (pause menu "Respawn", or after going down).
void Game::respawnAtPrecinct() {
    if (pursuit) endPursuit(false);
    endStop();
    Ped& me = peds[playerPed];
    if (me.vehicle >= 0) exitVehicle(playerPed);
    me.state = PED_STANDING;
    me.vel = Vec2(0, 0);
    me.underground = false;
    Vehicle& car = vehicles[playerCar];
    int passenger = car.rearPassenger;
    car.reset(carModel(carChoice), world.playerSpawn(), world.playerSpawnHeading());
    strcpy(car.plate, "HCPD-27");
    car.rearPassenger = passenger;
    applyPatrolCar();
    enterVehicleAsDriver(playerPed, playerCar);
    camYaw = car.heading;
    lastCarHealth = car.health;
}

// After going down: discharged from Hudson General's emergency room, on foot, with the cruiser
// waiting at the curb (a colleague drove it over). No hospital in this city: the precinct instead.
void Game::respawnAtHospital() {
    if (world.hospitalBuilding < 0) { respawnAtPrecinct(); return; }
    if (pursuit) endPursuit(false);
    endStop();
    Ped& me = peds[playerPed];
    if (me.vehicle >= 0) exitVehicle(playerPed);
    Vec2 out = world.hospitalOut;
    me.pos = world.hospitalDoor - out * 2.0f;   // just inside the ER doors, facing out to the street
    me.state = PED_STANDING;
    me.vel = Vec2(0, 0);
    me.underground = false;
    camYaw = dirHeading(out);
    // Park the cruiser along the curb, its right side to the sidewalk
    float h = dirHeading(Vec2(1.0f, 0.0f));
    if (headingDir(h).right().dot(out * -1.0f) < 0.0f) h = dirHeading(Vec2(-1.0f, 0.0f));
    Vec2 spot = world.hospitalCurb;
    for (int v = 0; v < MAX_VEHICLES; ++v)   // clear the spot
        if (v != playerCar && vehicles[v].active && vehicles[v].carriedBy < 0 && (vehicles[v].pos - spot).len() < 7.0f && !isInvolved(v)) despawnVehicle(v);
    Vehicle& car = vehicles[playerCar];
    int passenger = car.rearPassenger;
    car.reset(carModel(carChoice), spot, h);
    strcpy(car.plate, "HCPD-27");
    car.rearPassenger = passenger;
    applyPatrolCar();
    lastCarHealth = car.health;
}

// ---- Taking a hit
void Game::hurtOfficer(float amount, int kind, const Vec2& from) {
    (void)from;
    if (downTimer > 0.0f || amount <= 0.0f) return;
    float toBody = amount;
    if (kind == HURT_BULLET) {
        // Two shots in three hit the chest: the vest stops the round, you still feel it
        if (vestHp > 0.0f && rng.chance(0.68f)) {
            float soak = minf(vestHp, amount);
            vestHp -= soak;
            toBody = (amount - soak) + soak * 0.12f;
            if (vestHp <= 0.0f) notice(3, "Your vest is shot through. Get a fresh one from your locker.");
        }
    } else if (kind == HURT_BLUNT && vestHp > 0.0f) {
        float soak = minf(vestHp, amount * 0.25f);   // a vest takes the edge off a punch to the ribs
        vestHp -= soak * 0.5f;
        toBody = amount - soak;
    }
    officerHp = maxf(0.0f, officerHp - toBody);
    hurtTimer = 0.0f;
    hitFlash = minf(1.0f, hitFlash + 0.35f + amount * 0.02f);
    events.officerHits++;
    if (officerHp <= 0.0f) officerDown();
}

void Game::officerDown() {
    Ped& me = peds[playerPed];
    downTimer = 5.0f;
    timesDown++;
    if (me.vehicle < 0) {
        me.prevState = PED_STANDING;
        me.state = PED_KNOCKED;
        me.stateTimer = 0.0f;
        me.fallDir = headingDir(camYaw) * -1.0f;
    }
    voiceRadio(VO_DSP_OFFICERDOWN);
    events.radioChirps++;
    notice(3, "Dispatch: 10-13, officer down! All units to twenty-seven's location!");
    addCadLog(2, "10-13 officer down, unit 27");
    score = score > 50 ? score - 50 : 0;
    mistakes++;
    menu.id = MENU_NONE;
    cadOpen = false;
}

// ---- Cover: a car between the shooter and the officer, close to the officer
bool Game::hasCover(const Vec2& shooter, const Vec2& target) const {
    Vec2 seg = target - shooter;
    float len = seg.len();
    if (len < 0.5f) return false;
    Vec2 dir = seg * (1.0f / len);
    for (int v = 0; v < MAX_VEHICLES; ++v) {
        const Vehicle& c = vehicles[v];
        if (!c.active || (c.pos - target).len() > 4.5f) continue;
        float t = (c.pos - shooter).dot(dir);
        if (t < 1.0f || t > len - 0.2f) continue;           // the car has to be in between
        Vec2 closest = shooter + dir * t;
        float side = (c.pos - closest).len();
        if (side < c.spec().width * 0.5f + 0.25f) return true;
    }
    return false;
}

// ---- One shot from an armed suspect at the officer
void Game::suspectShoots(int pedIdx) {
    Ped& s = peds[pedIdx];
    Ped& me = peds[playerPed];
    Vec2 at = playerPos();
    float d = (at - s.pos).len();
    events.gunshots++;
    events.gunshotPos = s.pos;
    s.heading = dirHeading(at - s.pos);
    s.waveTimer = 0.25f;   // arm up
    panicNear(s.pos, 40.0f);
    // Harder to hit far away, on the run, or behind a car; easy in the open up close
    float chance = clampf(0.55f - (d - 5.0f) * 0.018f, 0.08f, 0.55f);
    if (s.state == PED_FLEEING) chance *= 0.6f;              // firing over the shoulder
    float mySpeed = playerInCar() ? vehicles[playerCar].speed() : me.vel.len();
    if (mySpeed > 4.0f) chance *= 0.55f;
    bool covered = hasCover(s.pos, at);
    if (covered) chance *= 0.12f;
    if (playerInCar()) {
        // Rounds hit the car; one in four gets through the glass
        Vehicle& car = vehicles[playerCar];
        if (rng.chance(0.7f)) {
            car.health = maxf(0.0f, car.health - 4.0f);
            if (rng.chance(0.25f)) car.windshieldCracked = true;
        }
        chance *= 0.25f;
    }
    if (rng.chance(chance)) hurtOfficer(rng.range(20.0f, 28.0f), HURT_BULLET, s.pos);
}

// ---- A cornered suspect squaring up: closes in and swings until tackled
void Game::updateBrawler(int i, float dt) {
    Ped& p = peds[i];
    Ped& me = peds[playerPed];
    Vec2 to = me.pos - p.pos;
    float d = to.len();
    p.heading = dirHeading(to);
    if (d > 15.0f || playerInCar()) {   // the officer backed off: he runs again
        p.brawl = false;
        p.stamina = 0.35f;
        return;
    }
    movePed(p, to.normalized(), d > 1.0f ? 3.0f : 0.0f, dt);
    p.punchTimer -= dt;
    if (p.punchTimer <= 0.0f && d < 1.75f && downTimer <= 0.0f && me.state != PED_KNOCKED) {
        p.punchTimer = rng.range(1.0f, 1.6f);
        p.waveTimer = 0.3f;
        events.tackles++;   // a thump
        hurtOfficer(rng.range(7.0f, 11.0f), HURT_BLUNT, p.pos);
        if (officerHp > 0.0f && rng.chance(0.3f)) say("*He catches you with a punch!*");
    }
}

// ---- Per step: shooters, regen, crash injuries, the desk sergeant, going down and waking up
void Game::updateCombat(float dt) {
    Ped& me = peds[playerPed];
    hitFlash = maxf(0.0f, hitFlash - dt * 1.2f);
    hurtTimer += dt;

    // Officer down: lie there a few seconds, then wake up at Hudson General
    if (downTimer > 0.0f) {
        downTimer -= dt;
        if (me.vehicle < 0) { me.state = PED_KNOCKED; me.stateTimer = minf(me.stateTimer, 2.0f); }
        prompt[0] = 0;
        if (downTimer <= 0.0f) {
            downTimer = 0.0f;
            if (calloutState != CO_IDLE) endCallout("Officer down.");
            respawnAtHospital();
            officerHp = 45.0f;     // patched up in the ER, sore
            vestHp = 0.0f;         // the old vest is evidence now
            hurtTimer = 0.0f;
            deskSawHurt = false;
            say("ER nurse: \"You're lucky, officer. Take it easy. Your car's out front.\"");
            notice(1, "Discharged from Hudson General. Your cruiser is at the curb. Get a fresh vest from your locker at the 27th.");
            hasWaypoint = true;
            waypoint = world.precinctDropoff();
            snprintf(objective, sizeof(objective), "Get a fresh vest and first aid at your locker.");
        }
        return;
    }

    // Hard crashes hurt the driver (a sudden drop in the car's health)
    if (playerInCar()) {
        float h = vehicles[playerCar].health;
        float drop = lastCarHealth - h;
        if (drop > 9.0f) hurtOfficer((drop - 9.0f) * 0.9f, HURT_CRASH, vehicles[playerCar].pos);
        lastCarHealth = h;
    } else lastCarHealth = vehicles[playerCar].health;

    // Health creeps back after a while without being hurt, but only to half: the rest needs first aid
    if (hurtTimer > 10.0f && officerHp < 50.0f) officerHp = minf(50.0f, officerHp + dt * 0.6f);

    // Armed suspects shoot back
    for (int i = 0; i < MAX_PEDS; ++i) {
        Ped& s = peds[i];
        if (!s.active || s.isPlayer || s.isCop || s.vehicle >= 0) continue;
        if (s.profile.contraband != ITEM_GUN || s.profile.searched || s.profile.attitude != ATT_HOSTILE) continue;
        bool fleeing = s.state == PED_FLEEING && !s.brawl && s.stamina > 0.05f;
        bool standing = (s.state == PED_STANDING || s.state == PED_LOITER) && calloutSpotted && i == calloutPed;
        if (!fleeing && !standing) { s.shotTimer = 0.0f; continue; }
        float d = (playerPos() - s.pos).len();
        if (s.underground != me.underground || s.interior >= 0) continue;
        if (fleeing) {
            if (d < 5.0f || d > 32.0f) continue;
            if (s.shotTimer <= 0.0f) s.shotTimer = rng.range(1.5f, 3.0f);
            s.shotTimer -= dt;
            if (s.shotTimer <= 0.0f) {
                suspectShoots(i);
                s.shotTimer = rng.range(1.8f, 3.4f);
                if (events.gunshots && !partnerSaidCover && pursuit) {
                    partnerSaidCover = true;
                    notice(3, "He's shooting! Keep a car between you, or back off and let the dog or Air 3 find him.");
                    voiceRadio(VO_DSP_UNDERFIRE);
                    addCadLog(2, "Shots fired at officers, #%d", incidentNumber);
                }
            }
        } else {
            // A standoff: in the open and close, he may panic, fire and run
            if (d > 14.0f || stopStage == STOP_NONE) continue;
            s.shotTimer += dt;
            if (s.shotTimer > 1.0f) {
                s.shotTimer = 0.0f;
                float panic = coverTarget == i ? 0.04f : 0.12f;   // covered by your gun he thinks twice
                if (!hasCover(s.pos, playerPos()) && rng.chance(panic)) {
                    say("Suspect: \"Stay back!\"");
                    suspectShoots(i);
                    suspectShoots(i);
                    voiceRadio(VO_DSP_UNDERFIRE);
                    addCadLog(2, "Shots fired at officers, #%d", incidentNumber);
                    s.state = PED_FLEEING;
                    s.shotTimer = 2.5f;
                    stopStage = STOP_NONE;
                    stopPed = -1;
                    startPursuit(-1, i);
                }
            }
        }
    }

    // Walking into the precinct hurt: the desk sergeant points you to the locker room
    if (!deskSawHurt && officerHp < 50.0f && playerInterior >= 0 && playerInterior == world.precinctInterior) {
        deskSawHurt = true;
        voice(VO_DESK_HURT, precinctPoint(world.deskU, world.deskD));
        say("Desk Sgt.: \"You look like hell. First aid kit's in the locker room.\"");
    }
}

// ================================================================== the sidearm
int Game::aimedTarget() const {
    const Ped& me = peds[playerPed];
    Vec2 fwd = headingDir(camYaw);
    int best = -1;
    float bestScore = 1e9f;
    for (int i = 0; i < MAX_PEDS; ++i) {
        const Ped& p = peds[i];
        if (!p.active || p.isPlayer || p.isCop || p.isDog || p.vehicle >= 0 || p.underground != me.underground) continue;
        if (p.state == PED_CUFFED || p.state == PED_IN_CUSTODY || p.state == PED_STAFF || p.state == PED_PRISONER || p.state == PED_KNOCKED) continue;
        Vec2 to = p.pos - me.pos;
        float d = to.len();
        if (d < 0.8f || d > 20.0f) continue;
        float off = absf(wrapAngle(dirHeading(to) - camYaw));
        float tol = 0.12f + 0.6f / d;                // wider up close
        if (off > tol || to.dot(fwd) <= 0.0f) continue;
        if (world.lineBlocked(me.pos, p.pos)) continue;
        float score = off * 10.0f + d * 0.05f;
        if (score < bestScore) { bestScore = score; best = i; }
    }
    return best;
}

void Game::updateSidearm(float dt) {
    Ped& me = peds[playerPed];
    bool can = !playerInCar() && menu.id == MENU_NONE && !cadOpen && downTimer <= 0.0f && me.state != PED_KNOCKED &&
               playerInterior < 0 && custodyPed < 0;
    // D-pad right switches between the pistol and the taser
    if (can && pressed(&Input::right)) {
        weapon = 1 - weapon;
        pistolDraw = minf(pistolDraw, 0.3f);   // swap: back down and up again
        if (weapon == 1) notice(0, "Taser (%d cartridge%s). Hold L2 to aim, R2 to fire.", taserCartridges, taserCartridges == 1 ? "" : "s");
        else notice(0, "Sidearm. Hold L2 to aim, Cross to give orders.");
    }
    taserWire = maxf(0.0f, taserWire - dt);
    bool want = can && cur.l2 > 0.5f;
    if (want && !aiming) say(weapon ? "*You draw your taser.*" : "*You draw your sidearm.*");
    aiming = want;
    pistolDraw = approach(pistolDraw, aiming ? 1.0f : 0.0f, dt * (aiming ? 4.5f : 3.0f));
    orderCooldown = maxf(0.0f, orderCooldown - dt);
    coverTarget = aiming && pistolDraw > 0.8f ? aimedTarget() : -1;
    if (!aiming) lastCovered = -1;
    if (coverTarget >= 0 && coverTarget != lastCovered) {   // the use-of-force log: once per person per draw
        lastCovered = coverTarget;
        shiftDrawn++;
        addCadLog(1, "Use of force: %s drawn", weapon ? "taser" : "sidearm");
        bodycamEvent(coverTarget, false, false, weapon ? "Taser drawn on a subject" : "Sidearm drawn on a subject");
    }
    // The taser: R2 fires the probes at whoever is in the sights (7.5 m reach, two cartridges)
    if (weapon == 1 && aiming && pistolDraw > 0.8f && cur.r2 > 0.5f && prevInput.r2 <= 0.5f && orderCooldown <= 0.0f) {
        orderCooldown = 1.0f;
        if (taserCartridges <= 0) { notice(0, "Taser: out of cartridges. Fresh ones are in your locker."); return; }
        taserCartridges--;
        events.tasers++;
        taserWire = 1.2f;
        int t = coverTarget;
        float d = t >= 0 ? (peds[t].pos - me.pos).len() : 99.0f;
        taserAt = t >= 0 ? peds[t].pos : me.pos + headingDir(camYaw) * TASER_RANGE;
        if (t >= 0 && d <= TASER_RANGE && rng.chance(0.92f - d * 0.04f)) {
            Ped& s = peds[t];
            bool justified = s.state == PED_FLEEING || s.brawl || (s.profile.contraband == ITEM_GUN && !s.profile.searched) ||
                             t == pursuitPed || t == calloutPed || (t == stopPed && s.profile.attitude == ATT_HOSTILE);
            s.state = PED_TACKLED;
            s.stateTimer = -3.0f;   // locked up for ~7 s: time to cuff
            s.vel = Vec2(0, 0);
            s.brawl = false;
            events.tackles++;
            say("*Click-click-click* Suspect: \"Aaagh!\"");
            shiftTased++;
            s.needsMedical = true;   // probes in the skin: the ER clears them before booking
            char cap[64];
            snprintf(cap, sizeof(cap), "Taser fired, %.1f m, %s", d, justified ? "subject resisting" : "subject compliant");
            bodycamEvent(t, true, !justified, cap);
            if (!justified) iaPending = true;
            if (justified) {
                s.resisted = true;
                notice(2, "Taser hit. They're down: cuff them (hold Square).");
            } else {
                mistakes++;
                shiftForceBad++;
                score = score > 30 ? score - 30 : 0;
                notice(3, "Unjustified use of force: that person wasn't a threat. -30");
                addCadLog(2, "Use of force review: taser on a compliant subject");
            }
        } else {
            say(d > TASER_RANGE && t >= 0 ? "*The probes fall short.*" : "*The probes miss.*");
        }
        return;
    }
    if (coverTarget < 0) return;
    Ped& s = peds[coverTarget];
    bool armed = s.profile.contraband == ITEM_GUN && !s.profile.searched;
    bool suspect = armed || s.state == PED_FLEEING || coverTarget == calloutPed || coverTarget == pursuitPed || coverTarget == stopPed;
    if (s.state == PED_HANDS_UP || s.state == PED_TACKLED) {
        if (!prompt[0]) snprintf(prompt, sizeof(prompt), "Covering. Holster (release L2) and cuff them (hold Square).");
        return;
    }
    if (!suspect) {
        if (!prompt[0]) snprintf(prompt, sizeof(prompt), "Holster it, officer: they're not a threat.");
        return;
    }
    snprintf(prompt, sizeof(prompt), armed ? "Cross: \"Police! Drop the weapon!\"" : "Cross: \"Police! Show me your hands!\"");
    if (!pressed(&Input::cross) || orderCooldown > 0.0f) return;
    inputEaten = true;
    orderCooldown = 1.2f;
    float d = (s.pos - me.pos).len();
    bool covered = hasCover(s.pos, me.pos);
    float comply = armed ? 0.55f : 0.6f;
    if (s.state == PED_FLEEING) comply = d < 12.0f ? (s.stamina < 0.4f ? 0.7f : 0.35f) : 0.15f;
    if (s.profile.attitude == ATT_HOSTILE) comply -= 0.15f;
    if (covered) comply += 0.1f;
    say(armed ? "Officer: \"Police! Drop the weapon! Drop it now!\"" : "Officer: \"Police! Hands where I can see them!\"");
    if (rng.chance(comply)) {
        s.state = PED_HANDS_UP;
        s.stateTimer = 0.0f;
        s.vel = Vec2(0, 0);
        s.brawl = false;
        if (armed) {
            s.profile.searched = true;   // the gun is on the ground: evidence and probable cause in one
            say("Suspect: \"Okay! Okay! It's on the ground!\"");
            notice(2, "He dropped the gun. Cuff him (hold Square).");
            score += 15;
        } else {
            say("Suspect: \"Alright, alright! Don't shoot!\"");
            notice(2, "Hands up. Cuff them (hold Square).");
        }
        suspectVoice(coverTarget, VO_S_GIVEUP);
        if (stopPed == coverTarget) stopStage = STOP_STOPPED;
    } else if (armed && s.state != PED_FLEEING && !covered && rng.chance(0.5f)) {
        say("Suspect: \"Back off!\"");
        suspectShoots(coverTarget);
        s.state = PED_FLEEING;
        s.shotTimer = 2.0f;
        if (stopPed == coverTarget) { stopStage = STOP_NONE; stopPed = -1; }
        startPursuit(-1, coverTarget);
    } else if (s.state != PED_FLEEING && s.profile.fleeChance > 0.3f) {
        say("Suspect: \"No way!\"");
        s.state = PED_FLEEING;
        if (stopPed == coverTarget) { stopStage = STOP_NONE; stopPed = -1; }
        startPursuit(-1, coverTarget);
    } else say("Suspect: \"I didn't do nothing!\"");
}
