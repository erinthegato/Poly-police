// Main game loop, player controls, camera, and spawning.
#include "Game.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

void Input::clear() {
    lx = ly = rx = ry = r2 = l2 = 0.0f;
    cross = circle = square = triangle = false;
    l1 = r1 = l3 = r3 = false;
    up = down = left = right = start = select = false;
}

const char* modelName(int model) { return vehicleSpec(model).name; }

void colorName(const uint8_t c[3], char* out, int size) {
    int r = c[0], g = c[1], b = c[2];
    int mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    int mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    const char* n = "grey";
    if (mx < 50) n = "black";
    else if (mn > 200) n = "white";
    else if (mx - mn < 30) n = mx > 140 ? "silver" : "grey";
    else if (r >= g && r >= b) n = (g > 150) ? "yellow" : (g > 90 ? "orange" : "red");
    else if (g >= r && g >= b) n = "green";
    else n = (r > 120) ? "purple" : "blue";
    snprintf(out, size, "%s", n);
}

Game::Game() : playerPed(0), playerCar(0), cullFlip(false), inputEaten(false), accumulator(0) {}

void Game::init(uint32_t seed) {
    rng = Rng(seed);
    world.generate(seed * 7u + 3u);
    for (int i = 0; i < MAX_VEHICLES; ++i) { vehicles[i].active = false; memset(&ai[i], 0, sizeof(AiDriver)); }
    for (int i = 0; i < MAX_PEDS; ++i) { peds[i] = Ped(); peds[i].vehicle = -1; }

    // The player: an officer standing next to their cruiser outside the precinct.
    playerPed = spawnPed(world.playerSpawn(), world.playerSpawnHeading(), 0.0f);
    Ped& p = peds[playerPed];
    p.isPlayer = true;
    p.isCop = true;
    p.shirt[0] = 28; p.shirt[1] = 36; p.shirt[2] = 64;   // navy uniform
    p.pants[0] = 22; p.pants[1] = 26; p.pants[2] = 44;

    playerCar = 0;
    Vehicle& car = vehicles[playerCar];
    car.reset(MODEL_POLICE, world.playerSpawn(), world.playerSpawnHeading());
    car.color[0] = car.color[1] = car.color[2] = 235;
    strcpy(car.plate, "HCPD-27");
    ai[playerCar].mode = DRIVE_NONE;
    p.pos = car.driverDoorPos();
    p.heading = car.heading;

    stopVehicle = stopPed = -1; stopStage = STOP_NONE; stopTimer = 0; fleeTimer = -1;
    pursuit = false; pursuitVehicle = pursuitPed = -1; lostTimer = 0;
    custodyPed = -1; backupCount = 0; radioWait = 0; radioPending = 0; cuffProgress = 0;
    calloutState = CO_IDLE; calloutType = CALLOUT_NONE; calloutTimer = 0; nextCalloutIn = 40.0f;
    calloutVehicle = calloutPed = -1; calloutSpotted = false;
    menu.id = MENU_NONE; menu.count = 0;
    cadOpen = false; cadTab = CAD_CALL; incidentNumber = 4810; callPriority = 3;
    callNarrative[0][0] = callNarrative[1][0] = 0;
    cadPerson.valid = false; cadVehicle.valid = false; cadLogCount = 0;
    signals = signalPhase(0.0f);
    chatterTimer = 60.0f; patrolStopsSeen = 0; suspectVisible = true; lastSeen = Vec2();
    for (int i = 0; i < MAX_NOTICES; ++i) notices[i].time = 0;
    objective[0] = prompt[0] = subtitle[0] = 0; subtitleTime = 0;
    hasWaypoint = false; radarSpeed = 0; radarTarget = -1;
    score = arrests = citations = warnings = mistakes = escapes = 0;
    clock = 0;
    camYaw = car.heading - 0.4f; camPitch = 0.0f; camDist = 0.0f; camOrbit = 0; camRoll = 0; headBob = 0;
    camPos = Vec3(p.pos, 1.66f);
    camTarget = camPos + Vec3(headingDir(camYaw), 0);
    events.clear();
    prevInput.clear();
    cur.clear();

    // Fill the streets with traffic, patrols and pedestrians right away.
    for (int i = 0; i < TRAFFIC_TARGET; ++i) manageTraffic(0.0f);
    for (int i = 0; i < PATROL_UNITS; ++i) managePatrols(0.0f);
    for (int i = 0; i < AMBIENT_PEDS * 3; ++i) manageAmbientPeds();

    notice(1, "Dispatch: Unit 27, you are 10-8. Patrol Midtown and stand by for calls.");
    addCadLog(0, "Unit 27 logged on, 10-8 Midtown");
    snprintf(objective, sizeof(objective), "Patrol the streets. Watch for speeders and wait for calls.");
}

Vec2 Game::playerPos() const {
    const Ped& p = peds[playerPed];
    if (p.vehicle >= 0) return vehicles[p.vehicle].pos;
    return p.pos;
}

void Game::notice(int kind, const char* fmt, ...) {
    // Shift older notices down; newest is at index 0.
    for (int i = MAX_NOTICES - 1; i > 0; --i) notices[i] = notices[i - 1];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(notices[0].text, sizeof(notices[0].text), fmt, ap);
    va_end(ap);
    notices[0].time = 7.0f;
    notices[0].kind = kind;
    if (kind == 1) events.radioChirps++;
}

void Game::say(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(subtitle, sizeof(subtitle), fmt, ap);
    va_end(ap);
    subtitleTime = 4.5f;
}

void Game::update(const Input& in, float dt) {
    events.clear();
    if (dt > 0.1f) dt = 0.1f;  // avoid a huge jump after a hitch
    accumulator += dt + 1e-6f;   // tiny bias so a 1/60 s frame always runs one step
    bool first = true;
    while (accumulator >= STEP) {
        // Button presses are only seen by the first step of a frame.
        cur = in;
        step(STEP);
        if (first) { prevInput = in; first = false; }
        accumulator -= STEP;
    }
    // If no step ran this frame, keep the old previous-input so a new button press
    // is still seen as "pressed" on the next step (otherwise it would be lost).
}

void Game::step(float dt) {
    clock += dt;
    prompt[0] = 0;
    signals = signalPhase(clock);
    inputEaten = false;

    if (menu.id == MENU_PAUSE) {
        handleMenu();
        return;  // world is frozen while paused
    }
    if (pressed(&Input::start) && menu.id == MENU_NONE) { openPauseMenu(); return; }

    if (menu.id != MENU_NONE) handleMenu();
    else if (pressed(&Input::select)) { cadOpen = false; openRadioMenu(); }
    updateCad();

    if (playerInCar()) updatePlayerInCar(dt);
    else updatePlayerOnFoot(dt);

    for (int v = 0; v < MAX_VEHICLES; ++v) {
        if (!vehicles[v].active) continue;
        if (v != playerCar || !playerInCar()) {
            if (ai[v].mode != DRIVE_NONE) updateAi(v, dt);
            else if (vehicles[v].driver < 0 || v == playerCar) {
                // Nobody driving: just roll to a stop.
                vehicles[v].controls = VehicleControls();
                vehicles[v].controls.handbrake = true;
            }
        }
        vehicles[v].update(dt, world);
    }
    for (int a = 0; a < MAX_VEHICLES; ++a) {
        if (!vehicles[a].active) continue;
        for (int b = a + 1; b < MAX_VEHICLES; ++b) {
            if (!vehicles[b].active) continue;
            if ((vehicles[a].pos - vehicles[b].pos).lenSq() > 64.0f) continue;
            float hit = collideVehicles(vehicles[a], vehicles[b]);
            if (hit > events.crash) events.crash = hit;
            if (hit > 6.0f) panicNear((vehicles[a].pos + vehicles[b].pos) * 0.5f, 30.0f);
        }
    }

    updatePeds(dt);
    updatePolice(dt);
    updatePursuitVisibility(dt);
    updateCallouts(dt);
    manageTraffic(dt);
    manageAmbientPeds();
    managePatrols(dt);
    radioChatter(dt);
    updateCamera(dt);
    updateNotices(dt);
}

void Game::updateNotices(float dt) {
    for (int i = 0; i < MAX_NOTICES; ++i)
        if (notices[i].time > 0) notices[i].time -= dt;
    if (subtitleTime > 0) subtitleTime -= dt;
}

// ------------------------------------------------------------------ player in car
void Game::updatePlayerInCar(float dt) {
    (void)dt;
    Ped& p = peds[playerPed];
    Vehicle& car = vehicles[p.vehicle];
    VehicleControls c;
    bool menuOpen = menu.id != MENU_NONE || cadOpen || inputEaten;
    c.throttle = cur.r2;
    c.brake = cur.l2;
    c.steer = cur.lx;
    c.handbrake = cur.square && !menuOpen;
    car.controls = c;
    p.pos = car.pos;
    p.heading = car.heading;

    if (car.model == MODEL_POLICE && !menuOpen) {
        if (pressed(&Input::circle)) {
            car.lightsOn = !car.lightsOn;
            if (!car.lightsOn) car.siren = SIREN_OFF;
        }
        if (pressed(&Input::l3)) {
            // Siren cycles: off -> wail -> yelp -> off. Turning it on also turns on lights.
            car.siren = (car.siren + 1) % 3;
            if (car.siren != SIREN_OFF) car.lightsOn = true;
        }
        car.horn = cur.r3;
    }

    // Radar: show the speed of the car ahead.
    radarTarget = findTargetAhead();
    radarSpeed = radarTarget >= 0 ? vehicles[radarTarget].speed() : 0.0f;

    if (!menuOpen && pressed(&Input::l1)) {
        if (stopStage != STOP_NONE || pursuit) {
            notice(0, "You are already busy. End the current stop first (Select > Code 4).");
        } else if (!car.lightsOn) {
            notice(0, "Turn on your emergency lights first (Circle).");
        } else if (radarTarget < 0) {
            notice(0, "No vehicle ahead to pull over. Get behind it.");
        } else {
            beginTrafficStop(radarTarget);
        }
    }
    if (!menuOpen && pressed(&Input::triangle)) tryEnterOrExit();
}

// ------------------------------------------------------------------ player on foot
void Game::updatePlayerOnFoot(float dt) {
    Ped& p = peds[playerPed];
    bool menuOpen = menu.id != MENU_NONE;
    if (p.state == PED_KNOCKED) { p.heading = camYaw; return; }  // can't move while down
    // First person: the body faces where you look; the left stick moves relative to that.
    Vec2 fwd = headingDir(camYaw);
    Vec2 rgt = fwd.right();
    float sx = menuOpen ? 0.0f : cur.lx, sy = menuOpen ? 0.0f : -cur.ly;
    Vec2 wish = fwd * sy + rgt * sx;
    float mag = minf(1.0f, wish.len());
    float speed = mag * 2.9f;
    if (cur.r2 > 0.5f && mag > 0.3f && sy > 0.2f) speed = 6.4f;  // sprint forward
    movePed(p, wish.normalized(), speed, dt);
    p.heading = camYaw;
    headBob = fmodf(headBob + p.vel.len() * dt * 2.1f, TWO_PI);

    if (!menuOpen && pressed(&Input::triangle)) tryEnterOrExit();
}

void Game::tryEnterOrExit() {
    Ped& p = peds[playerPed];
    if (p.vehicle >= 0) {
        Vehicle& car = vehicles[p.vehicle];
        if (car.speed() > 3.0f) { notice(0, "Slow down before getting out."); return; }
        float carHeading = car.heading;
        exitVehicle(playerPed);
        camYaw = carHeading - 0.5f;   // step out, looking along the car
        camPitch = 0.0f;
        camOrbit = 0.0f;
        events.doorSlams++;
        return;
    }
    // Placing a cuffed suspect in the back seat takes priority.
    if (custodyPed >= 0 && peds[custodyPed].state == PED_CUFFED) {
        Vehicle& car = vehicles[playerCar];
        if ((p.pos - car.rearDoorPos()).len() < 2.6f && car.rearPassenger < 0) {
            Ped& s = peds[custodyPed];
            s.state = PED_IN_CUSTODY;
            s.vehicle = playerCar;
            car.rearPassenger = custodyPed;
            events.doorSlams++;
            notice(0, "Suspect secured in the back seat.");
            snprintf(objective, sizeof(objective), "Transport the suspect to the precinct (marked on the map).");
            hasWaypoint = true;
            waypoint = world.precinctDropoff();
            return;
        }
    }
    // Get into the nearest free car through its driver door.
    int best = -1;
    float bestD = 3.0f;
    for (int v = 0; v < MAX_VEHICLES; ++v) {
        if (!vehicles[v].active || vehicles[v].driver >= 0) continue;
        float d = (p.pos - vehicles[v].driverDoorPos()).len();
        if (d < bestD) { bestD = d; best = v; }
    }
    if (best >= 0) {
        if (best != playerCar && vehicles[best].model != MODEL_POLICE) {
            notice(0, "That's not your car, officer.");
            return;
        }
        enterVehicleAsDriver(playerPed, best);
        playerCar = best;
        camYaw = vehicles[best].heading;
        camOrbit = 0.0f;
        camPitch = 0.0f;
        events.doorSlams++;
    }
}

// ------------------------------------------------------------------ camera (first person)
// Driver's eye position inside the car (car-local: x right, y up, z toward the back).
static const Vec3 DRIVER_EYE(-0.38f, 1.13f, 0.12f);

Vec3 Game::camUp() const {
    Vec3 fwd = (camTarget - camPos).normalized();
    Vec3 right = fwd.cross(Vec3(0, 1, 0)).normalized();
    Vec3 up = right.cross(fwd);
    return (up * cosf(camRoll) + right * sinf(camRoll)).normalized();
}

void Game::updateCamera(float dt) {
    bool look = menu.id == MENU_NONE || menu.id == MENU_STOP;
    float rx = look ? cur.rx : 0.0f, ry = look ? cur.ry : 0.0f;
    if (absf(rx) < 0.12f) rx = 0.0f;
    if (absf(ry) < 0.12f) ry = 0.0f;

    if (playerInCar()) {
        const Vehicle& car = vehicles[peds[playerPed].vehicle];
        // Look around the cabin; the head drifts back to the road when the stick is released.
        float wantOrbit = rx * 1.9f, wantPitch = -ry * 0.55f;
        if (cadOpen) { wantOrbit = 0.78f; wantPitch = -0.34f; }   // lean over to read the laptop
        camOrbit = lerpf(camOrbit, wantOrbit, minf(1.0f, dt * 5.0f));
        camPitch = lerpf(camPitch, wantPitch, minf(1.0f, dt * 5.0f));
        // Body frame includes suspension roll/pitch, so the view leans with the car (GTA IV feel).
        Mat4 body = Mat4::trs(Vec3(car.pos, 0.05f + car.bounce), car.heading) *
                    Mat4::rotationX(car.bodyPitch) * Mat4::rotationZ(car.bodyRoll);
        // The head sways against g-forces.
        Vec3 sway(clampf(-car.accelLat * 0.006f, -0.06f, 0.06f), 0.0f, clampf(car.accelLong * 0.005f, -0.05f, 0.05f));
        Vec3 eyeLocal = DRIVER_EYE + sway;
        if (cadOpen) eyeLocal = eyeLocal + Vec3(0.12f, -0.04f, -0.05f);
        Vec3 dirLocal(sinf(camOrbit) * cosf(camPitch), sinf(camPitch), -cosf(camOrbit) * cosf(camPitch));
        camPos = body.transformPoint(eyeLocal);
        camTarget = camPos + body.transformDir(dirLocal);
        camYaw = car.heading + camOrbit;
        camRoll = lerpf(camRoll, clampf(car.bodyRoll * 0.6f, -0.08f, 0.08f), minf(1.0f, dt * 6.0f));
        return;
    }

    Ped& p = peds[playerPed];
    // Mouse-like look with a little acceleration.
    camYaw = wrapAngle(camYaw + rx * absf(rx) * 3.0f * dt + rx * 0.8f * dt);
    camPitch = clampf(camPitch - (ry * absf(ry) * 2.2f + ry * 0.5f) * dt, -1.3f, 1.3f);
    float ground = world.onRoad(p.pos) ? 0.0f : 0.15f;
    float spd = p.vel.len();
    float eyeH = 1.66f;
    float bobAmt = clampf(spd / 6.4f, 0.0f, 1.0f);
    float bobY = sinf(headBob * 2.0f) * 0.035f * bobAmt;
    float bobX = sinf(headBob) * 0.025f * bobAmt;
    float roll = sinf(headBob) * 0.012f * bobAmt;
    if (p.state == PED_KNOCKED) {
        // Knocked down: the view drops to the ground and tilts, then recovers.
        float t = p.stateTimer;
        float down = t < 1.6f ? clampf(t / 0.35f, 0.0f, 1.0f) : clampf(1.0f - (t - 1.6f) / 1.1f, 0.0f, 1.0f);
        eyeH = lerpf(1.66f, 0.35f, down);
        roll = down * 0.9f;
    }
    Vec2 side = headingDir(camYaw).right();
    camPos = Vec3(p.pos + side * bobX, ground + eyeH + bobY);
    Vec3 dir(sinf(camYaw) * cosf(camPitch), sinf(camPitch), -cosf(camYaw) * cosf(camPitch));
    camTarget = camPos + dir;
    camRoll = lerpf(camRoll, roll, minf(1.0f, dt * 8.0f));
}

// ------------------------------------------------------------------ spawning
void Game::randomCivilianLook(Ped& p) {
    static const uint8_t skins[5][3] = {{240, 200, 170}, {210, 160, 120}, {170, 115, 80}, {120, 80, 55}, {90, 60, 40}};
    const uint8_t* s = skins[rng.next() % 5];
    p.skin[0] = s[0]; p.skin[1] = s[1]; p.skin[2] = s[2];
    for (int i = 0; i < 3; ++i) {
        p.shirt[i] = (uint8_t)rng.rangeInt(30, 220);
        p.pants[i] = (uint8_t)rng.rangeInt(20, 110);
    }
}

int Game::spawnPed(const Vec2& pos, float heading, float crimeLevel) {
    for (int i = 0; i < MAX_PEDS; ++i) {
        if (peds[i].active) continue;
        Ped& p = peds[i];
        p = Ped();
        p.active = true;
        p.pos = pos;
        p.heading = heading;
        p.vehicle = -1;
        p.homeCar = -1;
        p.state = PED_STANDING;
        p.stamina = 1.0f;
        randomCivilianLook(p);
        p.profile.generate(rng, crimeLevel);
        return i;
    }
    return -1;
}

void Game::makePlate(char* out) {
    const char* L = "ABCDEFGHJKLMNPRSTUVWXYZ";
    snprintf(out, 8, "%c%c%c-%d%d%d", L[rng.next() % 23], L[rng.next() % 23], L[rng.next() % 23],
             rng.rangeInt(0, 9), rng.rangeInt(0, 9), rng.rangeInt(0, 9));
}

int Game::spawnVehicle(int model, const Node& from, const Node& to, float along, float crimeLevel, bool withDriver) {
    int v = -1;
    for (int i = 0; i < MAX_VEHICLES; ++i)
        if (!vehicles[i].active && i != playerCar) { v = i; break; }
    if (v < 0) return -1;
    Vec2 a = world.nodePos(from), b = world.nodePos(to);
    Vec2 d = (b - a).normalized();
    Vec2 pos = a + d * along + d.right() * World::LANE_OFFSET;
    Vehicle& car = vehicles[v];
    car.reset(model, pos, dirHeading(d));
    static const uint8_t paints[8][3] = {{30, 30, 34}, {200, 200, 205}, {120, 20, 24}, {24, 46, 96},
                                         {140, 140, 145}, {60, 70, 60}, {230, 230, 228}, {90, 60, 30}};
    const uint8_t* c = paints[rng.next() % 8];
    if (model == MODEL_TAXI) { car.color[0] = 240; car.color[1] = 190; car.color[2] = 20; }
    else if (model == MODEL_POLICE) { car.color[0] = car.color[1] = car.color[2] = 235; }
    else { car.color[0] = c[0]; car.color[1] = c[1]; car.color[2] = c[2]; }
    makePlate(car.plate);
    car.vel = d * 9.0f;
    initAiOnLane(v, from, to);
    if (withDriver) {
        int pi = spawnPed(pos, car.heading, crimeLevel);
        if (pi < 0) { car.active = false; return -1; }
        enterVehicleAsDriver(pi, v);
        ai[v].cruiseSpeed = SPEED_LIMIT + peds[pi].profile.speeding + rng.range(-1.0f, 1.0f);
        ai[v].drunk = peds[pi].profile.bac >= 0.1f;
        if (model == MODEL_POLICE) {
            peds[pi].isCop = true;
            peds[pi].shirt[0] = 28; peds[pi].shirt[1] = 36; peds[pi].shirt[2] = 64;
        }
    }
    return v;
}

void Game::despawnVehicle(int v) {
    Vehicle& car = vehicles[v];
    // An officer standing outside this car (AI traffic stop) leaves with it.
    for (int i = 0; i < MAX_PEDS; ++i)
        if (peds[i].active && !peds[i].isPlayer && peds[i].vehicle < 0 && peds[i].homeCar == v && peds[i].isCop) peds[i].active = false;
    if (car.driver >= 0) peds[car.driver].active = false;
    if (car.rearPassenger >= 0) peds[car.rearPassenger].active = false;
    car.active = false;
    ai[v].mode = DRIVE_NONE;
}

bool Game::isInvolved(int v) const {
    return v == playerCar || v == stopVehicle || v == pursuitVehicle || v == calloutVehicle ||
           ai[v].mode == DRIVE_CHASE || ai[v].mode == DRIVE_COP_STOP;
}

void Game::manageTraffic(float dt) {
    (void)dt;
    Vec2 pp = playerPos();
    int count = 0;
    for (int v = 0; v < MAX_VEHICLES; ++v) {
        if (!vehicles[v].active) continue;
        float d = (vehicles[v].pos - pp).len();
        if (d > 380.0f && !isInvolved(v)) { despawnVehicle(v); continue; }
        // Remove wrecks that nobody cares about once they're out of sight.
        if (vehicles[v].disabled() && d > 150.0f && !isInvolved(v)) { despawnVehicle(v); continue; }
        if (v != playerCar && ai[v].mode == DRIVE_CRUISE && ai[v].role == ROLE_CIVILIAN) count++;
    }
    if (count >= TRAFFIC_TARGET) return;

    // Spawn one car per call on a road segment 90-300 m away from the player.
    for (int tries = 0; tries < 8; ++tries) {
        Node from;
        from.a = rng.rangeInt(0, World::AVENUES - 1);
        from.s = rng.rangeInt(0, World::STREETS - 1);
        Node to = from;
        int dir = rng.rangeInt(0, 3);
        if (dir == 0) to.a++; else if (dir == 1) to.a--; else if (dir == 2) to.s++; else to.s--;
        if (!world.validNode(to)) continue;
        Vec2 mid = (world.nodePos(from) + world.nodePos(to)) * 0.5f;
        float d = (mid - pp).len();
        if (d < 90.0f || d > 300.0f) continue;
        float segLen = (world.nodePos(to) - world.nodePos(from)).len();
        float along = rng.range(18.0f, segLen - 18.0f);
        // Don't spawn on top of another car.
        Vec2 a = world.nodePos(from), b = world.nodePos(to);
        Vec2 pos = a + (b - a).normalized() * along;
        bool clear = true;
        for (int v = 0; v < MAX_VEHICLES; ++v)
            if (vehicles[v].active && (vehicles[v].pos - pos).lenSq() < 144.0f) { clear = false; break; }
        if (!clear) continue;
        float r = rng.unit();
        int model = r < 0.5f ? MODEL_SEDAN : (r < 0.72f ? MODEL_TAXI : (r < 0.9f ? MODEL_SUV : MODEL_VAN));
        spawnVehicle(model, from, to, along, 0.0f, true);
        return;
    }
}
