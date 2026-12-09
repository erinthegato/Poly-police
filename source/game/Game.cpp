// Main game loop, player controls, camera, and spawning.
#include "Game.h"
#include "Ranks.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

void Input::clear() {
    lx = ly = rx = ry = r2 = l2 = 0.0f;
    cross = circle = square = triangle = false;
    l1 = r1 = l3 = r3 = false;
    up = down = left = right = start = select = false;
    clearTouchEvents();
    waypointPos = Vec2(0, 0);
    glance = false;
    wiperToggle = false;
}

const char* modelName(int model) { return vehicleSpec(model).name; }

// Civilian paint: Vice City's 80s colors (teal, hot pink, coral, baby blue, mint...) mixed with
// everyday black, white and silver. No color grading: it's just the paint.
static const struct { const char* name; uint8_t r, g, b; int weight; } CIVIL_PAINT[] = {
    {"teal", 0, 150, 150, 3}, {"pink", 228, 72, 142, 3}, {"coral", 240, 112, 92, 2}, {"baby blue", 120, 180, 232, 3},
    {"mint green", 140, 212, 172, 2}, {"cream", 236, 226, 190, 3}, {"lavender", 172, 142, 212, 2}, {"orange", 240, 140, 40, 2},
    {"yellow", 240, 218, 70, 1}, {"maroon", 118, 22, 40, 2}, {"white", 234, 234, 230, 4}, {"black", 26, 26, 30, 4},
    {"silver", 176, 178, 184, 3}, {"navy", 26, 40, 92, 2}, {"green", 30, 92, 62, 2}, {"tan", 190, 160, 112, 2},
};
static const int CIVIL_PAINTS = sizeof(CIVIL_PAINT) / sizeof(CIVIL_PAINT[0]);

void civilianPaint(uint32_t roll, uint8_t out[3]) {
    int total = 0;
    for (int i = 0; i < CIVIL_PAINTS; ++i) total += CIVIL_PAINT[i].weight;
    int r = (int)(roll % (uint32_t)total);
    for (int i = 0; i < CIVIL_PAINTS; ++i) {
        if (r < CIVIL_PAINT[i].weight) { out[0] = CIVIL_PAINT[i].r; out[1] = CIVIL_PAINT[i].g; out[2] = CIVIL_PAINT[i].b; return; }
        r -= CIVIL_PAINT[i].weight;
    }
    out[0] = out[1] = out[2] = 200;
}

void colorName(const uint8_t c[3], char* out, int size) {
    // One of the paints: its own name (so the radio says "teal coupe", "pink sedan")
    for (int i = 0; i < CIVIL_PAINTS; ++i) {
        int dr = c[0] - CIVIL_PAINT[i].r, dg = c[1] - CIVIL_PAINT[i].g, db = c[2] - CIVIL_PAINT[i].b;
        if (dr * dr + dg * dg + db * db < 18 * 18) { snprintf(out, size, "%s", CIVIL_PAINT[i].name); return; }
    }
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

Game::Game() : playerPed(0), playerCar(0), cullFlip(false), musicOn(true), hasPerfOption(false), perfMode(false), inputEaten(false), accumulator(0) {
    partnerOn = true;
    rank = livery = carChoice = 0;
}

// ---- Career
static const char* RANK_SHORT[Game::RANKS] = {"P.O.", "S.P.O.", "Sgt.", "Lt.", "Capt."};
static const int RANK_POINTS[Game::RANKS] = {0, 1500, 4000, 8000, 15000};
static const int RANK_ARRESTS[Game::RANKS] = {0, 5, 15, 30, 60};
static const struct { const char* name; uint8_t r, g, b; int rank; } LIVERY[Game::LIVERIES] = {
    {"Classic white", 235, 235, 235, 0}, {"Highway navy", 34, 44, 84, 1}, {"Ghost grey", 112, 115, 122, 2},
    {"Midnight black", 24, 24, 28, 3}, {"Heritage cream", 222, 212, 182, 4}};
const char* Game::rankName(int r) { return RANK_NAMES[clampi(r, 0, RANKS - 1)]; }
const char* Game::rankShort(int r) { return RANK_SHORT[clampi(r, 0, RANKS - 1)]; }
int Game::rankPoints(int r) { return RANK_POINTS[clampi(r, 0, RANKS - 1)]; }
int Game::rankArrests(int r) { return RANK_ARRESTS[clampi(r, 0, RANKS - 1)]; }
const char* Game::liveryName(int l) { return LIVERY[clampi(l, 0, LIVERIES - 1)].name; }
int Game::liveryRank(int l) { return LIVERY[clampi(l, 0, LIVERIES - 1)].rank; }
void Game::liveryColor(int l, uint8_t out[3]) {
    const auto& L = LIVERY[clampi(l, 0, LIVERIES - 1)];
    out[0] = L.r; out[1] = L.g; out[2] = L.b;
}
int Game::carRank(int c) { return c == 1 ? 1 : 0; }
int Game::carModel(int c) { return c == 1 ? MODEL_POLICE_SUV : MODEL_POLICE; }

int Game::earnedRank() const {
    int r = 0;
    while (r + 1 < RANKS && score >= RANK_POINTS[r + 1] && arrests >= RANK_ARRESTS[r + 1]) r++;
    return r;
}

void Game::checkPromotion() {
    int e = earnedRank();
    if (e <= rank) return;
    rank++;
    const char* unlock = rank == 1 ? "the police utility and the Highway navy paint" :
                         rank == 2 ? "the Ghost grey paint" : rank == 3 ? "the Midnight black paint" : "the Heritage cream paint";
    notice(2, "PROMOTED to %s! Unlocked: %s (pause menu).", rankName(rank), unlock);
    say("Dispatch: \"All units, congratulations to %s on making %s.\"", "Unit 27", rankName(rank));
    addCadLog(1, "Promotion: %s", rankName(rank));
    events.promotions++;
}

void Game::applyPatrolCar() {
    if (carRank(carChoice) > rank) carChoice = 0;
    if (liveryRank(livery) > rank) livery = 0;
    Vehicle& car = vehicles[playerCar];
    if (playerInCar() || car.speed() > 0.5f) return;
    int model = carModel(carChoice);
    if (car.model != model) {
        int pass = car.passenger, r1 = car.rearPassenger, r2 = car.rearPassenger2;
        Vec2 pos = car.pos;
        float h = car.heading;
        car.reset(model, pos, h);
        car.passenger = pass; car.rearPassenger = r1; car.rearPassenger2 = r2;
        strcpy(car.plate, "HCPD-27");
    }
    const auto& L = LIVERY[livery];
    car.color[0] = L.r; car.color[1] = L.g; car.color[2] = L.b;
}

void Game::init(uint32_t seed) {
    rng = Rng(seed);
    world.generate(seed * 7u + 3u);
    for (int i = 0; i < MAX_VEHICLES; ++i) { vehicles[i].active = false; ai[i] = AiDriver(); }
    for (int i = 0; i < MAX_PEDS; ++i) { peds[i] = Ped(); peds[i].vehicle = -1; peds[i].interior = -1; peds[i].height = 1.0f; }
    for (int i = 0; i < World::MAX_INTERIORS; ++i) {
        doorOpen[i] = 0.0f;
        for (int k = 0; k < 3; ++k) staffPed[i][k] = -1;
    }
    for (int c = 0; c < World::CELLS; ++c) { jailPed[c] = -1; cellDoor[c] = 1.0f; }
    nightDrunk = -1; drunkTalk = 0.0f;
    erPatient = -1; erStory = 0; erPatientTimer = 0.0f; erAmbulanceTimer = 60.0f;
    for (int k = 0; k < 3; ++k) erNight[k] = -1;
    lockupPed = -1; lockupCell = 0; trailSeq = 0;
    interviewPed = -1; pendingLead = 0;
    briefingStage = 0; briefingTimer = 0.0f; briefingPed = -1;
    boloActive = false; boloCar = -1; boloModel = 0; boloTimer = 0.0f; boloRadarSeen = false;
    boloPlate[0] = boloReason[0] = 0;
    lotCar[0] = lotCar[1] = -1;
    shiftCases = shiftBolos = shiftLeads = 0;
    shiftStartScore = shiftStartArrests = shiftStartCitations = shiftStartWarnings = shiftStartMistakes = shiftStartEscapes = 0;
    shiftStartMinutes = 0.0f;
    caseStage = 0; caseType = 0; casePed = -1; caseRoom = -1; caseCar = -1; caseAddr = Vec2(0, 0); caseWhere[0] = 0;
    raidStage = 0; raidTimer = 0.0f; raidCop[0] = raidCop[1] = raidOcc[0] = raidOcc[1] = -1; raidCleared = 0;
    stakeAddr = Vec2(0, 0); stakeTimer = stakeNeed = stakeWarn = 0.0f; stakeSuspicion = 0.0f; stakePeekPed = -1; stakePeekTimer = 0.0f; stakePeeked = false;
    courtCount = courtAt = courtQ = courtRight = courtAnswer = 0; courtMiss = false;
    shiftConvictions = shiftDismissed = 0;
    appealCount = appealAt = appealAnswer = 0; hearingAppeals = false; shiftAppealsWon = 0;
    iaRep = 0; iaRepTimer = 0.0f; iaRepPed = -1; iaRepStep = 0; repLeavingPed = -1; repLeaveStep = 0; iaReprimands = 0;
    lifeState = 0; lifeTimer = 20.0f; lifeCar = lifePed = -1; lifeStep = 0;
    phoneRing = 0.0f; phoneTimer = 30.0f; phonePos = Vec2(0, 0);
    playerInterior = -1;
    frontOnRoad = rearOnRoad = true;
    haptics.reset();

    // The player: an officer standing next to their cruiser outside the precinct.
    playerPed = spawnPed(world.playerSpawn(), world.playerSpawnHeading(), 0.0f);
    Ped& p = peds[playerPed];
    p.isPlayer = true;
    makeCop(p);

    playerCar = 0;
    Vehicle& car = vehicles[playerCar];
    car.reset(MODEL_POLICE, world.playerSpawn(), world.playerSpawnHeading());
    car.color[0] = car.color[1] = car.color[2] = 235;
    strcpy(car.plate, "HCPD-27");
    ai[playerCar].mode = DRIVE_NONE;
    applyPatrolCar();
    p.pos = car.driverDoorPos();
    p.heading = car.heading;

    stopVehicle = stopPed = -1; stopStage = STOP_NONE; stopTimer = 0; fleeTimer = -1;
    pursuit = false; pursuitVehicle = pursuitPed = -1; lostTimer = 0;
    custodyPed = -1; backupCount = 0; radioWait = 0; radioPending = 0; cuffProgress = 0;
    calloutState = CO_IDLE; calloutType = CALLOUT_NONE; calloutTimer = 0; nextCalloutIn = 40.0f;
    calloutVehicle = calloutPed = -1; calloutSpotted = false;
    calloutWitness = -1; witnessTalked = false; calloutRoom = -1; emsRequested = false; emsTimer = 0.0f;
    calloutExtra[0] = calloutExtra[1] = calloutExtra[2] = -1;
    emsUnit = fireUnit = spareUnit = spareCar = -1;
    towTruck = towWreck = -1; towStage = 0; towTimer = 0.0f; towTilt = 0.0f;
    towedCount = 0; yardClerk = -1;
    yardOwner = yardOwnerSlot = -1; yardOwnerStage = yardOwnerStep = 0; yardOwnerTimer = 60.0f; yardOwnerBad = yardOwnerChecked = false; yardReleased = 0;
    for (int k = 0; k < 8; ++k) yardCar[k] = -1;
    lastInterior = -1; evidenceRemind = 0.0f;
    aiming = false; pistolDraw = 0.0f; coverTarget = -1; orderCooldown = 0.0f;
    bodyHead = 0; bodyTimer = 0.0f; clipCount = 0; clipPick = 0; clipPending = -1; clipPlay = 0.0f; clipShown = -1;
    iaPending = iaTold = false; iaPed = -1;
    medPed = medGuard = -1; medStage = 0; medTimer = 0.0f;
    yardTheftStage = 0; yardTheftTimer = 480.0f;
    lastDashCrash = 0.0f;
    complaintsDue = thanksDue = 0; citizenPed = -1; citizenKind = 0;
    seenWarnings = seenCitations = seenMistakes = 0;
    extraUnits = 0; deskCaseTimer = 0.0f;
    medEscapeRolled = false;
    lastCovered = -1; weapon = 0; taserCartridges = TASER_SHOTS; taserWire = 0.0f; taserAt = Vec2(0, 0);
    healOfficer(); hitFlash = downTimer = 0.0f; lastCarHealth = 100.0f; timesDown = 0;
    nextAmbientEms = 150.0f;
    partnerPed = -1;
    partnerTimer = 0.0f;
    partnerChatter = 90.0f;
    partnerSaidStop = partnerSaidRun = partnerSaidCover = false;
    partnerTask = PT_NONE; partnerTaskCar = -1; partnerCustodyPed = -1;
    airState = AIR_NONE; airPos = Vec3(0, 0, 0); airVel = Vec2(0, 0); airHeading = airTimer = airOrbit = airLinger = 0.0f;
    airAim = Vec2(0, 0); airSpotlight = airHasEyes = false;
    k9State = K9_NONE; k9Car = k9Handler = k9Dog = k9Target = -1; k9Timer = 0.0f; k9Corner = 0;
    playerStation = -1;
    for (int i = 0; i < World::MAX_STATIONS; ++i) {
        trains[i].pos = 200.0f; trains[i].speed = 0.0f; trains[i].timer = 10.0f + i * 17.0f;
        trains[i].track = i & 1; trains[i].phase = 0; trains[i].doorsOpen = false;
    }
    if (partnerOn) spawnPartner();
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
    shiftsWorked = 1;
    careerSeconds = 0.0f;
    saveRequested = false;
    savedHash = statsHash();
    saveTimer = 0.0f;
    clock = 0;
    timeOffsetMinutes = 0.0f;
    weather.kind = WX_CLEAR; weather.mode = 0; weather.timer = 300.0f;
    weather.cloud = weather.rain = weather.fog = weather.wetness = 0.0f;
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

void Game::voice(int line, const Vec2& at) {
    if (line < 0 || line >= VO_COUNT || events.voiceCount >= 4) return;
    events.voiceLines[events.voiceCount] = line;
    events.voicePos[events.voiceCount] = at;
    events.voiceCount++;
}

int Game::partnerLine(int k) const {
    bool reyes = partnerPed >= 0 && peds[partnerPed].female;
    return reyes ? k + (VO_R_RUNNER - VO_K_RUNNER) : k;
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
    Input frameIn = in;
    while (accumulator >= STEP) {
        // Button presses are only seen by the first step of a frame.
        cur = frameIn;
        step(STEP);
        if (first) { prevInput = in; first = false; frameIn.clearTouchEvents(); }
        accumulator -= STEP;
    }
    // If no step ran this frame, keep the old previous-input so a new button press
    // is still seen as "pressed" on the next step (otherwise it would be lost).
    haptics.update(*this, dt);
}

const char* weatherName(int kind) {
    static const char* n[WX_KINDS] = {"clear", "overcast", "rain", "fog"};
    return kind >= 0 && kind < WX_KINDS ? n[kind] : "?";
}

void Game::startShift(int minutesOfDay) {
    float now = fmodf(gameMinutesF(), 1440.0f);
    float ahead = fmodf((float)minutesOfDay - now + 1440.0f, 1440.0f);
    timeOffsetMinutes += ahead;
    weather.wetness = weather.rain;   // nobody remembers yesterday's puddles
    voiceRadio(VO_DSP_SHIFT);
    briefingStage = 0;          // a new roll call (and a new BOLO) every shift
    boloActive = false;
    beginShiftStats();
    notice(1, "Dispatch: Unit 27, %s shift, %02d:00. Stay safe out there.", minutesOfDay >= 20 * 60 || minutesOfDay < 5 * 60 ? "night" : "day",
           minutesOfDay / 60);
}

// The sky drifts between clear, overcast, rain and fog every few minutes; dispatch warns you.
void Game::updateWeather(float dt) {
    Weather& w = weather;
    if (w.mode > 0) w.kind = w.mode - 1;
    else {
        w.timer -= dt;
        if (w.timer <= 0.0f) {
            float r = rng.unit();
            int next = r < 0.42f ? WX_CLEAR : r < 0.67f ? WX_OVERCAST : r < 0.9f ? WX_RAIN : WX_FOG;
            if (next != w.kind) {
                if (next == WX_RAIN) notice(1, "Dispatch: All units, rain moving in. Roads will be slick.");
                else if (next == WX_FOG) notice(1, "Dispatch: Fog rolling in off the river. Visibility is down.");
                else if (w.kind == WX_RAIN) notice(1, "Dispatch: Rain is letting up.");
            }
            w.kind = next;
            w.timer = rng.range(240.0f, 480.0f);
        }
    }
    float tc = w.kind == WX_OVERCAST ? 0.7f : (w.kind == WX_RAIN ? 1.0f : (w.kind == WX_FOG ? 0.8f : 0.0f));
    float tr = w.kind == WX_RAIN ? 1.0f : 0.0f;
    float tf = w.kind == WX_FOG ? 1.0f : 0.0f;
    float k = minf(1.0f, dt / 25.0f);   // a change takes about a minute
    w.cloud += (tc - w.cloud) * k;
    w.rain += (tr - w.rain) * minf(1.0f, dt / 15.0f);
    w.fog += (tf - w.fog) * k;
    if (w.rain > 0.05f) w.wetness = minf(1.0f, w.wetness + w.rain * dt / 40.0f);
    else w.wetness = maxf(0.0f, w.wetness - dt / 240.0f);
    // Wet roads: less grip for everyone
    Vehicle::surfaceGrip = 1.0f - 0.22f * w.wetness;
}

// ---- saving
static void put32(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static uint32_t get32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

uint32_t Game::statsHash() const {
    uint32_t h = 2166136261u;
    const int v[17] = {score, arrests, citations, warnings, mistakes, escapes, shiftsWorked,
                       haptics.enabled ? 1 : 0, musicOn ? 1 : 0, cullFlip ? 1 : 0, perfMode ? 1 : 0, weather.mode, partnerOn ? 1 : 0,
                       rank, livery, carChoice, iaReprimands};
    for (int i = 0; i < 17; ++i) h = (h ^ (uint32_t)v[i]) * 16777619u;
    return h;
}

void Game::writeSave(uint8_t* out) const {
    memset(out, 0, SAVE_SIZE);
    memcpy(out, "PPSV", 4);
    put32(out + 4, 4);   // version
    const int32_t v[18] = {score, arrests, citations, warnings, mistakes, escapes, shiftsWorked, (int32_t)careerSeconds,
                           haptics.enabled ? 1 : 0, musicOn ? 1 : 0, cullFlip ? 1 : 0, perfMode ? 1 : 0, weather.mode, partnerOn ? 1 : 0,
                           rank, livery, carChoice, iaReprimands};
    for (int i = 0; i < 18; ++i) put32(out + 8 + i * 4, (uint32_t)v[i]);
    uint32_t sum = 0;
    for (int i = 0; i < SAVE_SIZE - 4; ++i) sum = sum * 31u + out[i];
    put32(out + SAVE_SIZE - 4, sum);
}

bool Game::readSave(const uint8_t* in, int size) {
    if (!in || size < SAVE_SIZE || memcmp(in, "PPSV", 4) != 0) return false;
    uint32_t version = get32(in + 4);
    if (version < 2 || version > 4) return false;   // 2: before ranks, 3: before IA reprimands
    uint32_t sum = 0;
    for (int i = 0; i < SAVE_SIZE - 4; ++i) sum = sum * 31u + in[i];
    if (sum != get32(in + SAVE_SIZE - 4)) return false;
    int32_t v[18] = {0};
    for (int i = 0; i < (version >= 4 ? 18 : (version >= 3 ? 17 : 14)); ++i) v[i] = (int32_t)get32(in + 8 + i * 4);
    score = v[0]; arrests = v[1]; citations = v[2]; warnings = v[3]; mistakes = v[4]; escapes = v[5];
    shiftsWorked = v[6] + 1;   // this is a new shift
    careerSeconds = (float)v[7];
    haptics.enabled = v[8] != 0; musicOn = v[9] != 0; cullFlip = v[10] != 0; perfMode = v[11] != 0;
    weather.mode = (v[12] >= 0 && v[12] <= WX_KINDS) ? v[12] : 0;
    rank = clampi(v[14], 0, RANKS - 1);
    livery = clampi(v[15], 0, LIVERIES - 1);
    carChoice = clampi(v[16], 0, PATROL_CARS - 1);
    iaReprimands = v[17] > 0 ? v[17] : 0;
    if (version < 3) rank = earnedRank();   // older saves: rank from the record
    applyPatrolCar();
    bool wantPartner = v[13] != 0;
    if (wantPartner != partnerOn) { partnerOn = wantPartner; if (partnerOn) spawnPartner(); else removePartner(); }
    savedHash = statsHash();
    saveRequested = true;   // record the new shift
    beginShiftStats();      // the report counts from here
    return true;
}

void Game::step(float dt) {
    clock += dt;
    careerSeconds += dt;
    checkPromotion();
    updateWeather(dt);
    // Save a few seconds after anything worth keeping changes (not every frame)
    saveTimer += dt;
    if (saveTimer > 4.0f) {
        saveTimer = 0.0f;
        uint32_t h = statsHash();
        if (h != savedHash) { savedHash = h; saveRequested = true; }
    }
    prompt[0] = 0;
    signals = signalPhase(clock);
    inputEaten = false;

    if (menu.id == MENU_PAUSE) {
        handleMenu();
        return;  // world is frozen while paused
    }
    if (pressed(&Input::start) && menu.id == MENU_NONE) { openPauseMenu(); return; }
    if (cur.waypointSet) {   // touch: route tapped on the GPS
        hasWaypoint = true;
        waypoint = cur.waypointPos;
        char where[64];
        world.describeLocation(waypoint, where, sizeof(where));
        notice(0, "GPS: route to %s.", where);
    }

    if (menu.id != MENU_NONE) handleMenu();
    else if (pressed(&Input::select)) { cadOpen = false; openRadioMenu(); }
    updateCad();
    {   // the CAM tab replay restarts at the event whenever a clip comes up
        int shown = (cadOpen && cadTab == CAD_BODYCAM && clipCount > 0) ? clipPick : -1;
        if (shown >= 0 && clips[clipPick].frames > 1 && clipPending < 0) {
            if (shown != clipShown) { clipShown = shown; clipPlay = 0.0f; }
            clipPlay += dt;
        } else clipShown = -1;
    }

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
        if (vehicles[v].carriedBy < 0) vehicles[v].update(dt, world);
    }
    for (int a = 0; a < MAX_VEHICLES; ++a) {
        if (!vehicles[a].active) continue;
        for (int b = a + 1; b < MAX_VEHICLES; ++b) {
            if (!vehicles[b].active) continue;
            if (vehicles[a].carriedBy >= 0 || vehicles[b].carriedBy >= 0) continue;   // up on a tow truck
            float reach = (vehicles[a].spec().length + vehicles[b].spec().length) * 0.5f + 1.0f;
            if ((vehicles[a].pos - vehicles[b].pos).lenSq() > reach * reach) continue;
            float hit = collideVehicles(vehicles[a], vehicles[b]);
            if (hit > events.crash) { events.crash = hit; events.crashPos = (vehicles[a].pos + vehicles[b].pos) * 0.5f; }
            if (hit > 6.0f) panicNear((vehicles[a].pos + vehicles[b].pos) * 0.5f, 30.0f);
        }
    }

    checkCurbs();
    updatePeds(dt);
    updatePolice(dt);
    updatePursuitVisibility(dt);
    updateAirSupport(dt);
    updateK9(dt);
    updateSubway(dt);
    updateCallouts(dt);
    manageTraffic(dt);
    manageAmbientPeds();
    manageInteriors(dt);
    manageBolo(dt);
    manageLot(dt);
    manageLife(dt);
    manageCase(dt);
    if (pendingLead && calloutState == CO_IDLE) {
        int t = pendingLead;
        pendingLead = 0;
        offerCallout(t);
        snprintf(callNarrative[0], sizeof(callNarrative[0]), "Tip from a prisoner at the 27th");
    }
    managePatrols(dt);
    manageEmergencyUnits(dt);
    manageTow(dt);
    manageYard(dt);
    updateSidearm(dt);
    updateBodycam(dt);
    manageIA(dt);
    manageMedical(dt);
    manageYardTheft(dt);
    manageCitizens(dt);
    manageAppeals(dt);
    updateCombat(dt);
    manageReminders(dt);
    updatePartner(dt);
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

    if (isPoliceModel(car.model) && !menuOpen) {
        if (cur.sirenPick > 0) {   // touch: the WAIL / YELP buttons on the controller
            car.siren = car.siren == cur.sirenPick ? SIREN_OFF : cur.sirenPick;
            if (car.siren != SIREN_OFF) car.lightsOn = true;
        }
        if (cur.wiperToggle || pressed(&Input::up)) car.wipers = !car.wipers;   // D-pad up / WIPER button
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
    if (cur.r2 > 0.5f && mag > 0.3f && sy > 0.2f && !aiming) speed = 6.4f;  // sprint forward (not with the gun up)
    if (aiming) speed = minf(speed, 1.8f);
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
        if ((p.pos - car.rearDoorPos()).len() < 2.6f && (car.rearPassenger < 0 || car.rearPassenger2 < 0)) {
            Ped& s = peds[custodyPed];
            s.state = PED_IN_CUSTODY;
            s.vehicle = playerCar;
            if (car.rearPassenger < 0) car.rearPassenger = custodyPed; else car.rearPassenger2 = custodyPed;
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
        if (best != playerCar && !isPoliceModel(vehicles[best].model)) {
            notice(0, "That's not your car, officer.");
            return;
        }
        if (isLotCar(best) && carRank(vehicles[best].model == MODEL_POLICE_SUV ? 1 : 0) > rank) {
            notice(0, "Sergeant: \"The utility is for %ss and up, officer.\"", rankName(carRank(1)));
            return;
        }
        if (isLotCar(best) && (vehicles[playerCar].rearPassenger >= 0 || vehicles[playerCar].rearPassenger2 >= 0)) {
            notice(0, "Book the prisoner in your back seat first.");
            return;
        }
        if (isLotCar(best)) {
            // Signed out of the lot: this is your patrol car now (the old one goes back to the pool)
            if (playerCar != best && vehicles[playerCar].active) strcpy(vehicles[playerCar].plate, "HCPD-33");
            carChoice = vehicles[best].model == MODEL_POLICE_SUV ? 1 : 0;
            strcpy(vehicles[best].plate, "HCPD-27");
            if (lotCar[0] == best) lotCar[0] = -1;
            if (lotCar[1] == best) lotCar[1] = -1;
            saveRequested = true;
            notice(2, "Signed out a %s from the lot.", carChoice ? "police utility" : "cruiser");
        }
        if (best == spareCar) {
            // The wreck stays for the tow truck; the spare is your patrol car now
            if (playerCar != best && vehicles[playerCar].active) strcpy(vehicles[playerCar].plate, "HCPD-33");
            strcpy(vehicles[best].plate, "HCPD-27");
            uint8_t c[3];
            liveryColor(livery, c);
            vehicles[best].color[0] = c[0]; vehicles[best].color[1] = c[1]; vehicles[best].color[2] = c[2];
            spareCar = -1;
            hasWaypoint = false;
            notice(2, "You're back in service with the spare cruiser. A tow truck will collect the wreck.");
            if (playerCar != best && vehicles[playerCar].active) requestTow(playerCar);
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
        else if (cur.glance) { wantOrbit = 0.70f; wantPitch = -0.48f; }   // touch: look down at the controls
        camOrbit = lerpf(camOrbit, wantOrbit, minf(1.0f, dt * 5.0f));
        camPitch = lerpf(camPitch, wantPitch, minf(1.0f, dt * 5.0f));
        // Body frame includes suspension roll/pitch, so the view leans with the car (GTA IV feel).
        Mat4 body = Mat4::trs(Vec3(car.pos, car.groundY + 0.05f + car.bounce), car.heading, car.slopePitch) *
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
    float ground = pedGround(p);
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
    static const uint8_t skins[6][3] = {{240, 200, 170}, {225, 180, 150}, {210, 160, 120}, {170, 115, 80}, {120, 80, 55}, {90, 60, 40}};
    const uint8_t* s = skins[rng.next() % 6];
    for (int i = 0; i < 3; ++i) p.skin[i] = (uint8_t)clampf(s[i] + rng.range(-8.0f, 8.0f), 30, 255);
    // Real clothing colors: mostly muted, some bright
    static const uint8_t cloth[14][3] = {{30, 30, 34}, {200, 200, 196}, {40, 52, 84}, {120, 24, 30}, {70, 80, 60},
                                         {150, 120, 90}, {90, 90, 95}, {180, 160, 120}, {35, 70, 120}, {200, 90, 40},
                                         {110, 40, 90}, {230, 230, 225}, {60, 40, 30}, {170, 30, 40}};
    static const uint8_t pantsC[8][3] = {{36, 48, 76}, {28, 28, 32}, {60, 64, 70}, {120, 104, 80}, {50, 60, 90},
                                         {80, 70, 60}, {30, 40, 60}, {150, 140, 120}};
    static const uint8_t hairC[7][3] = {{24, 18, 14}, {50, 34, 22}, {90, 60, 36}, {140, 100, 60}, {190, 160, 110}, {120, 118, 114}, {70, 30, 20}};
    const uint8_t* c = cloth[rng.next() % 14];
    const uint8_t* pc = pantsC[rng.next() % 8];
    const uint8_t* hc = hairC[rng.next() % 7];
    for (int i = 0; i < 3; ++i) {
        p.shirt[i] = (uint8_t)clampf(c[i] + rng.range(-12.0f, 12.0f), 0, 255);
        p.pants[i] = (uint8_t)clampf(pc[i] + rng.range(-10.0f, 10.0f), 0, 255);
        p.hair[i] = hc[i];
    }
    p.female = p.profile.female;
    p.height = p.female ? rng.range(0.92f, 0.99f) : rng.range(0.96f, 1.05f);
    if (p.female) {
        static const uint8_t outfits[3] = {OUTFIT_F_TOP, OUTFIT_F_COAT, OUTFIT_F_SKIRT};
        p.outfit = outfits[rng.next() % 3];
        static const uint8_t hairs[5] = {HAIR_LONG, HAIR_LONG, HAIR_BUN, HAIR_CURLY, HAIR_SHORT};
        p.hairStyle = hairs[rng.next() % 5];
        p.shoes = p.outfit == OUTFIT_F_SKIRT ? SHOES_FLAT : (rng.chance(0.5f) ? SHOES_SNEAKER : SHOES_FLAT);
    } else {
        static const uint8_t outfits[5] = {OUTFIT_SHIRT, OUTFIT_JACKET, OUTFIT_HOODIE, OUTFIT_TEE, OUTFIT_SUIT};
        p.outfit = outfits[rng.next() % 5];
        static const uint8_t hairs[6] = {HAIR_SHORT, HAIR_SHORT, HAIR_CAP, HAIR_BALD, HAIR_BUZZ, HAIR_CURLY};
        p.hairStyle = hairs[rng.next() % 6];
        if (p.outfit == OUTFIT_SUIT) {   // dark suit, dress shoes
            uint8_t g = (uint8_t)rng.rangeInt(25, 70);
            p.shirt[0] = g; p.shirt[1] = g; p.shirt[2] = (uint8_t)(g + 8);
            for (int i = 0; i < 3; ++i) p.pants[i] = p.shirt[i];
            if (p.hairStyle == HAIR_CAP) p.hairStyle = HAIR_SHORT;
            p.shoes = SHOES_DRESS;
        } else {
            p.shoes = rng.chance(0.6f) ? SHOES_SNEAKER : (rng.chance(0.5f) ? SHOES_BOOT : SHOES_DRESS);
        }
    }
    if (p.profile.age > 58 && rng.chance(0.6f)) { p.hair[0] = 150; p.hair[1] = 148; p.hair[2] = 144; }
}

void Game::makeCop(Ped& p) {
    p.isCop = true;
    p.outfit = OUTFIT_COP;
    p.shoes = SHOES_BOOT;
    p.hairStyle = p.female ? HAIR_BUN : HAIR_SHORT;
    p.shirt[0] = 28; p.shirt[1] = 36; p.shirt[2] = 64;   // navy uniform
    p.pants[0] = 22; p.pants[1] = 26; p.pants[2] = 44;
}

// ---- Partner officer
void Game::spawnPartner() {
    if (partnerPed >= 0 && peds[partnerPed].active) return;
    Vehicle& car = vehicles[playerCar];
    int i = spawnPed(car.passengerDoorPos(), car.heading, 0.0f);
    if (i < 0) return;
    Ped& p = peds[i];
    makeCop(p);
    p.profile.firstName[0] = 0;
    snprintf(p.profile.firstName, sizeof(p.profile.firstName), "%s", p.female ? "Reyes" : "Kowalski");
    p.vehicle = playerCar;
    p.state = PED_IN_VEHICLE;
    car.passenger = i;
    partnerPed = i;
}

void Game::removePartner() {
    if (partnerPed < 0) return;
    Ped& p = peds[partnerPed];
    if (p.vehicle >= 0 && vehicles[p.vehicle].passenger == partnerPed) vehicles[p.vehicle].passenger = -1;
    p.active = false;
    partnerPed = -1;
}

void Game::updatePartner(float dt) {
    if (!partnerOn || partnerPed < 0) return;
    Ped& p = peds[partnerPed];
    if (!p.active) { partnerPed = -1; spawnPartner(); return; }
    Vehicle& car = vehicles[playerCar];
    Ped& me = peds[playerPed];
    const char* who = p.female ? "Reyes" : "Kowalski";
    bool inCar = p.vehicle >= 0;
    partnerTimer += dt;

    // ---- Things to say
    bool footChase = pursuit && pursuitPed >= 0 && peds[pursuitPed].state == PED_FLEEING;
    if (pursuit && !partnerSaidRun) {
        partnerSaidRun = true;
        if (footChase) { say("%s: \"Runner! I'm on him!\"", who); voice(partnerLine(VO_K_RUNNER), p.pos); }
        else say("%s: \"He's running! Stay on him, I'll call it in.\"", who);
    }
    if (!pursuit) partnerSaidRun = false;
    if (stopStage != STOP_NONE && !partnerSaidStop && !playerInCar()) {
        partnerSaidStop = true;
        say("%s: \"%s\"", who, stopVehicle >= 0 ? "I've got the passenger side." : "I'll hang back and watch his hands.");
        if (stopVehicle >= 0) voice(partnerLine(VO_K_PASSENGER), p.pos);
    }
    if (stopStage == STOP_NONE) partnerSaidStop = false;
    partnerChatter -= dt;
    if (partnerChatter <= 0.0f && playerInCar() && inCar && stopStage == STOP_NONE && !pursuit && menu.id == MENU_NONE) {
        partnerChatter = rng.range(120.0f, 240.0f);
        static const char* L[8] = {"\"You see the game last night? Don't answer that.\"",
                                   "\"Coffee after this call. I'm buying, you're driving.\"",
                                   "\"Sarge says we're short again. Big surprise.\"",
                                   "\"My kid wants to be a cop. I told her to be a dentist.\"",
                                   "\"Watch the bike lane on 9th, they come out of nowhere.\"",
                                   "\"Quiet. Too quiet. I hate when it's quiet.\"",
                                   "\"That bodega on 47th makes the best egg sandwich in the city.\"",
                                   "\"Remember: plates, then person. Every time.\""};
        say("%s: %s", who, L[rng.next() % 8]);
    }

    // ---- In the car: ride along; get out after the officer does
    if (inCar) {
        p.pos = car.pos; p.heading = car.heading;
        if (!playerInCar() && partnerTimer > 0.6f && car.speed() < 2.5f) {
            car.passenger = -1;
            p.vehicle = -1;
            p.pos = car.passengerDoorPos();
            p.heading = car.heading + PI * 0.5f;
            p.state = PED_PARTNER;
            p.target = p.pos;
            partnerTimer = 0.0f;
            events.doorSlams++;
        }
        if (playerInCar()) partnerTimer = 0.0f;
        return;
    }
    // ---- On foot
    p.state = PED_PARTNER;
    p.crouch = maxf(0.0f, p.crouch - dt * 3.0f);
    // Left far behind (out of sight): catch up, a few steps behind the officer
    if (!playerInCar() && (p.pos - me.pos).len() > 150.0f) { p.pos = me.pos - headingDir(camYaw) * 3.0f; p.vel = Vec2(0, 0); p.underground = me.underground; }

    // Armed suspect facing us: get behind the cruiser, on the far side from the gun.
    int threat = armedThreat();
    if (threat >= 0 && (peds[threat].pos - p.pos).len() < 50.0f) {
        const Ped& t = peds[threat];
        if (!partnerSaidCover) {
            partnerSaidCover = true;
            say("%s: \"Gun! He's got a gun! Get behind the car!\"", who);
            voice(partnerLine(VO_K_GUN), p.pos);
            notice(1, "Armed suspect. Your partner is taking cover. Order him to drop it (Cross).");
        }
        Vec2 spot = p.pos;
        if ((car.pos - p.pos).len() < 35.0f) {
            Vec2 away = (car.pos - t.pos).normalized();
            spot = car.pos + away * (car.spec().width * 0.5f + 0.9f) + away.right() * (car.spec().length * 0.25f);
        }
        p.target = spot;
        float dist = (spot - p.pos).len();
        p.walkSpeed = dist > 1.0f ? 5.2f : 0.0f;
        if (dist < 1.2f) p.crouch = minf(0.85f, p.crouch + dt * 6.0f);
        p.heading = dirHeading(t.pos - p.pos);
        return;
    }
    if (partnerSaidCover) { partnerSaidCover = false; say("%s: \"Clear. Good job, partner.\"", who); voice(partnerLine(VO_K_CLEAR), p.pos); }

    // Leading a prisoner to the back seat
    int escort = -1;
    if (partnerCustodyPed >= 0 && peds[partnerCustodyPed].active && peds[partnerCustodyPed].state == PED_CUFFED) escort = partnerCustodyPed;
    else if (custodyPed >= 0 && peds[custodyPed].active && peds[custodyPed].state == PED_CUFFED && !footChase) {
        Ped& s = peds[custodyPed];
        if (s.escortedBy == 0 && (s.pos - p.pos).len() < 30.0f && partnerTask == PT_NONE) {
            s.escortedBy = partnerPed + 1;
            say("%s: \"I've got him. I'll put him in the car.\"", who);
            voice(partnerLine(VO_K_INCAR), p.pos);
        }
        if (s.escortedBy == partnerPed + 1) escort = custodyPed;
    }
    if (escort >= 0 && partnerTask != PT_PASSENGER) {
        Ped& s = peds[escort];
        Vec2 door = car.rearDoorPos();
        bool holding = (s.pos - p.pos).len() < 2.2f;
        p.target = holding ? levelRoute(p, door, false) : levelRoute(p, s.pos, s.underground);
        p.walkSpeed = holding ? 1.7f : 3.5f;
        if (holding && car.speed() < 1.0f && (p.pos - door).len() < 1.6f && (s.pos - door).len() < 2.8f && (car.rearPassenger < 0 || car.rearPassenger2 < 0)) {
            s.state = PED_IN_CUSTODY;
            s.vehicle = playerCar;
            s.escortedBy = 0;
            if (car.rearPassenger < 0) car.rearPassenger = escort; else car.rearPassenger2 = escort;
            events.doorSlams++;
            notice(0, "Your partner put the prisoner in the back seat.");
            snprintf(objective, sizeof(objective), "Transport to the precinct (marked on the map).");
            hasWaypoint = true;
            waypoint = world.precinctDropoff();
        }
        return;
    }

    // The passenger of a car whose driver we just arrested: get them out and run them
    if (partnerTask == PT_PASSENGER) {
        int cv = partnerTaskCar;
        int q = (cv >= 0 && vehicles[cv].active) ? vehicles[cv].passenger : -1;
        if (q < 0 || q == partnerPed) { partnerTask = PT_NONE; return; }
        Vec2 door = vehicles[cv].passengerDoorPos();
        p.target = door + (door - vehicles[cv].pos).normalized() * 0.8f;
        p.walkSpeed = (p.target - p.pos).len() > 6.0f ? 4.6f : 1.6f;
        if ((p.target - p.pos).len() < 1.0f) {
            exitVehicle(q);
            Ped& s = peds[q];
            char name[40];
            s.profile.fullName(name, sizeof(name));
            s.profile.searched = true;
            bool contra = s.profile.contraband == ITEM_DRUGS || s.profile.contraband == ITEM_GUN || s.profile.contraband == ITEM_STOLEN_GOODS;
            if (s.profile.warrant != WARRANT_NONE || contra) {
                s.state = PED_CUFFED;
                s.stateTimer = 0.0f;
                s.escortedBy = partnerPed + 1;
                s.arrestJustified = true;
                partnerCustodyPed = q;
                events.cuffs++;
                if (s.profile.warrant != WARRANT_NONE) {
                    say("%s: \"Passenger %s has a %s warrant. He's coming with us.\"", who, name, warrantText(s.profile.warrant));
                    voice(partnerLine(VO_K_WARRANT), p.pos);
                }
                else say("%s: \"Passenger had %s on him. Cuffing him.\"", who, contrabandText(s.profile.contraband));
                addCadLog(1, "Partner: passenger %s in custody", name);
            } else {
                say("%s: \"Passenger's clean. You're free to go, %s.\"", who, s.female ? "ma'am" : "sir");
                s.ambient = true;
                s.homeCar = -1;
                attachToSidewalk(s);
            }
            partnerTask = PT_NONE;
        }
        return;
    }

    if (playerInCar()) {
        // Back to the passenger door; hop in. If the car pulls away, jump in when close.
        Vec2 door = car.passengerDoorPos();
        p.target = levelRoute(p, door, false);
        p.walkSpeed = (door - p.pos).len() > 8.0f ? 5.0f : 1.8f;
        bool close = (door - p.pos).len() < 1.4f || ((car.pos - p.pos).len() < 30.0f && car.speed() > 3.0f) || (car.pos - p.pos).len() > 150.0f;
        if (close && car.passenger < 0) {
            p.vehicle = playerCar;
            p.underground = false;
            p.state = PED_IN_VEHICLE;
            car.passenger = partnerPed;
            partnerTimer = 0.0f;
            if ((car.pos - p.pos).len() < 30.0f) events.doorSlams++;
        }
        return;
    }
    if (footChase) {
        Ped& s = peds[pursuitPed];
        p.target = s.pos;
        p.walkSpeed = 6.3f;   // nearly as fast as the player's sprint
        if ((s.pos - p.pos).len() < 1.4f) {
            s.state = PED_TACKLED;
            s.brawl = false;
            s.stateTimer = 0.0f;
            s.vel = Vec2(0, 0);
            events.tackles++;
            say("%s: \"Got him! Cuff him, cuff him!\"", who);
            notice(2, "Your partner tackled the suspect. Hold Square to handcuff.");
        }
        return;
    }
    if (stopStage != STOP_NONE && stopVehicle >= 0) {
        // Cover position: passenger side, a step behind the front door
        const Vehicle& sv = vehicles[stopVehicle];
        p.target = sv.pos + sv.right() * (sv.spec().width * 0.5f + 1.2f) + sv.forward() * (-sv.spec().length * 0.12f);
        p.walkSpeed = (p.target - p.pos).len() > 8.0f ? 4.6f : ((p.target - p.pos).len() > 3.0f ? 2.6f : 1.5f);
        return;
    }
    // Follow a couple of steps behind and to the right (down into the subway too)
    Vec2 back = headingDir(camYaw);
    Vec2 spot = me.pos - back * 1.8f + back.right() * 1.4f;
    if (stopStage != STOP_NONE && stopPed >= 0) spot = me.pos + (me.pos - peds[stopPed].pos).normalized() * 1.5f + back.right() * 2.2f;
    if (me.underground) spot = me.pos - back * 1.6f;   // close behind on the platform
    spot = levelRoute(p, spot, me.underground);
    if ((spot - p.pos).len() > 1.2f || p.underground != me.underground) p.target = spot;
    p.walkSpeed = (p.target - p.pos).len() > 6.0f ? 4.5f : 1.6f;
}

// An armed suspect who hasn't surrendered, close to the officers: the shots-fired gunman.
int Game::armedThreat() const {
    if (calloutState != CO_ACTIVE || calloutType != CALLOUT_SHOTS || !calloutSpotted || calloutPed < 0) return -1;
    const Ped& s = peds[calloutPed];
    if (!s.active || s.profile.contraband != ITEM_GUN || s.profile.searched) return -1;
    if (s.state == PED_CUFFED || s.state == PED_IN_CUSTODY || s.state == PED_TACKLED || s.state == PED_HANDS_UP ||
        s.state == PED_FLEEING) return -1;
    if ((s.pos - peds[playerPed].pos).len() > 60.0f) return -1;
    return calloutPed;
}

// ---- Ambulances and fire engines
int Game::dispatchUnit(int model, const Vec2& target) {
    for (int tries = 0; tries < 12; ++tries) {
        Node from, to;
        if (!world.randomNodeNear(rng, target, 220.0f, 420.0f, &from, &to)) continue;
        // Start heading toward the scene when that road exists
        Vec2 toT = target - world.nodePos(from);
        Node t = from;
        if (absf(toT.x) > absf(toT.z)) t.a += toT.x > 0 ? 1 : -1; else t.s += toT.z > 0 ? 1 : -1;
        if (world.linkExists(from, t)) to = t;
        int v = spawnVehicle(model, from, to, 12.0f, 0.0f, true);
        if (v < 0) return -1;
        Vehicle& car = vehicles[v];
        snprintf(car.plate, sizeof(car.plate), model == MODEL_AMBULANCE ? "EMS-%02d" : "HCFD-%d", (int)(rng.next() % 40) + 1);
        car.lightsOn = true;
        car.siren = SIREN_WAIL;
        AiDriver& d = ai[v];
        d.mode = DRIVE_RESPOND;
        d.role = ROLE_EMS;
        d.respondPos = target;
        d.sceneTimer = 0.0f;
        d.redRunner = false;
        d.next = pickNextNode(v, d.from, d.to);
        return v;
    }
    return -1;
}

void Game::manageEmergencyUnits(float dt) {
    for (int v = 0; v < MAX_VEHICLES; ++v) {
        Vehicle& car = vehicles[v];
        AiDriver& d = ai[v];
        if (!car.active || d.role != ROLE_EMS) continue;
        if (v == spareUnit) {   // the spare cruiser: pull up next to the officer, hand it over
            if (d.mode == DRIVE_RESPOND) {
                d.respondPos = playerPos();
                if ((car.pos - playerPos()).len() < 30.0f) { d.mode = DRIVE_STOPPED; d.sceneTimer = 0.0f; }   // pull over and brake
            }
            if (d.mode == DRIVE_STOPPED) d.sceneTimer += dt;
            if (d.mode == DRIVE_STOPPED && (car.speed() < 0.4f || d.sceneTimer > 6.0f)) {
                d.mode = DRIVE_PARKED;
                d.role = ROLE_CIVILIAN;
                car.siren = SIREN_OFF;
                car.lightsOn = false;
                car.controls = VehicleControls();
                car.controls.handbrake = true;
                if (car.driver >= 0) {
                    Ped& o = peds[car.driver];
                    o.vehicle = -1;
                    o.pos = car.driverDoorPos();
                    o.heading = car.heading - PI * 0.5f;
                    o.state = PED_STANDING;
                    o.target = o.pos;
                    car.driver = -1;
                    events.doorSlams++;
                }
                spareUnit = -1;
                spareCar = v;
                notice(1, "Officer: \"Here's your spare, twenty-seven. Keys are in it.\"");
                hasWaypoint = true;
                waypoint = car.pos;
            }
            continue;
        }
        // Ambulance at Hudson General: pull in to the curb at the ER doors, wheel the patient in, leave
        if (d.toHospital && d.mode == DRIVE_RESPOND && (car.pos - d.respondPos).len() < 32.0f) {
            Vec2 bay = hospitalBay(), out = world.hospitalOut;
            float laneZ = bay.z + out.z * (World::CURB_OFFSET - World::LANE_OFFSET);   // the lane next to the curb
            float dirX = car.forward().x >= 0.0f ? 1.0f : -1.0f;
            d.mode = DRIVE_LOT;
            d.lotPath[0] = Vec2(bay.x - dirX * 12.0f, laneZ);
            d.lotPath[1] = Vec2(bay.x - dirX * 4.0f, bay.z + out.z * 0.8f);
            d.lotPath[2] = bay;
            d.lotCount = 3; d.lotStep = (car.pos - d.lotPath[0]).dot(Vec2(dirX, 0.0f)) > 0.0f ? 1 : 0;
            d.lotExit = false;
            car.siren = SIREN_OFF;
            d.sceneTimer = 0.0f;
        }
        if (d.toHospital && d.mode == DRIVE_PARKED) {
            car.lightsOn = false;
            d.sceneTimer += dt;
            if (d.sceneTimer > 18.0f) {   // back in service: into the lane and away
                Node n = world.nearestNode(car.pos);
                Node a = n, b = n;
                float dirX = car.forward().x >= 0.0f ? 1.0f : -1.0f;
                if (world.nodePos(n).x > car.pos.x) a.a--; else b.a++;
                if (dirX < 0.0f) { Node t = a; a = b; b = t; }
                if (world.linkExists(a, b)) initAiOnLane(v, a, b);
                else { d.mode = DRIVE_CRUISE; d.next = pickNextNode(v, d.from, d.to); }
                ai[v].role = ROLE_CIVILIAN;
                ai[v].toHospital = false;
            }
            continue;
        }
        if (d.mode == DRIVE_RESPOND && (car.pos - d.respondPos).len() < (d.toHospital ? 12.0f : 24.0f)) {
            d.mode = DRIVE_STOPPED;     // on scene: lights stay on, siren off
            car.siren = SIREN_OFF;
            d.sceneTimer = 0.0f;
            if (d.toHospital) car.lightsOn = false;   // at the ER doors: the crew wheels the patient in
            if (v == emsUnit) notice(1, "Dispatch: EMS on scene.");
            if (v == fireUnit) notice(1, "Dispatch: Fire department on scene.");
        }
        if (d.mode == DRIVE_STOPPED) {
            d.sceneTimer += dt;
            bool done = d.sceneTimer > 14.0f;
            // On our crash call the ambulance waits for its patient
            if (v == emsUnit && calloutState == CO_ACTIVE && calloutType == CALLOUT_CRASH && calloutWitness >= 0 && d.sceneTimer > 12.0f) {
                notice(1, "EMS: Patient loaded. We're transporting to Hudson General.");
                score += 20;
                if (calloutWitness != stopPed) peds[calloutWitness].active = false;
                calloutWitness = -1;
                emsTimer = 0.0f;
                done = true;
            } else if (v == emsUnit && calloutState == CO_ACTIVE && calloutType == CALLOUT_CRASH) done = false;
            if (v == fireUnit && calloutState == CO_ACTIVE && calloutType == CALLOUT_CRASH) done = d.sceneTimer > 30.0f;
            if (done && car.model == MODEL_AMBULANCE && !d.toHospital && world.hospitalBuilding >= 0 && v == emsUnit) {
                // With a patient on board: to Hudson General, lights on
                d.toHospital = true;
                d.mode = DRIVE_RESPOND;
                d.respondPos = hospitalBay();
                d.sceneTimer = 0.0f;
                d.next = pickNextNode(v, d.from, d.to);
                car.lightsOn = true;
                car.siren = SIREN_WAIL;
                emsUnit = -1;
                done = false;
            }
            if (done) {
                // Back in service: drive off and leave
                d.toHospital = false;
                d.mode = DRIVE_CRUISE;
                d.role = ROLE_CIVILIAN;
                car.lightsOn = v == emsUnit;   // the ambulance runs lights to the hospital
                d.cruiseSpeed = SPEED_LIMIT + 2.0f;
                d.next = pickNextNode(v, d.from, d.to);
                if (v == emsUnit) emsUnit = -1;
                if (v == fireUnit) fireUnit = -1;
            }
        }
    }
    // An ambulance on its way to the ER that has been stuck for a long time just gets there
    for (int v = 0; v < MAX_VEHICLES; ++v) {
        AiDriver& d = ai[v];
        if (!vehicles[v].active || !d.toHospital || d.mode != DRIVE_RESPOND) continue;
        d.sceneTimer += dt;
        if (d.sceneTimer > 240.0f) { d.mode = DRIVE_CRUISE; d.role = ROLE_CIVILIAN; d.toHospital = false; vehicles[v].lightsOn = false; vehicles[v].siren = SIREN_OFF; }
    }
    // Now and then an ambulance or fire engine goes past on another call
    nextAmbientEms -= dt;
    if (nextAmbientEms <= 0.0f) {
        nextAmbientEms = rng.range(180.0f, 360.0f);
        Node n;
        if (world.randomNodeNear(rng, playerPos(), 150.0f, 350.0f, &n, 0))
            dispatchUnit(rng.chance(0.65f) ? MODEL_AMBULANCE : MODEL_FIRETRUCK, world.nodePos(n));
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
        p.interior = -1;
        p.state = PED_STANDING;
        p.stamina = 1.0f;
        p.profile.generate(rng, crimeLevel);
        randomCivilianLook(p);
        return i;
    }
    return -1;
}

void Game::makePlate(char* out) {
    const char* L = "ABCDEFGHJKLMNPRSTUVWXYZ";
    snprintf(out, 8, "%c%c%c-%d%d%d", L[rng.next() % 23], L[rng.next() % 23], L[rng.next() % 23],
             rng.rangeInt(0, 9), rng.rangeInt(0, 9), rng.rangeInt(0, 9));
}

// Midtown traffic mix. Buses and box trucks only start out on the avenues.
int Game::pickTrafficModel(bool onAvenue) {
    static const struct { int model; float weight; } MIX[] = {
        {MODEL_SEDAN, 26}, {MODEL_TAXI, 20}, {MODEL_SUV, 12}, {MODEL_COMPACT, 10}, {MODEL_PICKUP, 6},
        {MODEL_COUPE, 5}, {MODEL_VAN, 7}, {MODEL_BOX_TRUCK, 6}, {MODEL_BUS, 4}};
    const int n = sizeof(MIX) / sizeof(MIX[0]);
    float total = 0.0f;
    for (int i = 0; i < n; ++i) if (onAvenue || !isHeavyModel(MIX[i].model)) total += MIX[i].weight;
    float r = rng.unit() * total;
    for (int i = 0; i < n; ++i) {
        if (!onAvenue && isHeavyModel(MIX[i].model)) continue;
        if (r < MIX[i].weight) return MIX[i].model;
        r -= MIX[i].weight;
    }
    return MODEL_SEDAN;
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
    uint8_t c[3];
    civilianPaint(rng.next(), c);
    if (model == MODEL_TAXI) { car.color[0] = 240; car.color[1] = 190; car.color[2] = 20; }
    else if (isPoliceModel(model) || model == MODEL_BUS || model == MODEL_AMBULANCE) { car.color[0] = car.color[1] = car.color[2] = 235; }
    else if (model == MODEL_FIRETRUCK) { car.color[0] = 185; car.color[1] = 18; car.color[2] = 22; }
    else { car.color[0] = c[0]; car.color[1] = c[1]; car.color[2] = c[2]; }
    makePlate(car.plate);
    car.vel = d * 9.0f;
    initAiOnLane(v, from, to);
    if (withDriver) {
        int pi = spawnPed(pos, car.heading, crimeLevel);
        if (pi < 0) { car.active = false; return -1; }
        enterVehicleAsDriver(pi, v);
        ai[v].cruiseSpeed = SPEED_LIMIT + peds[pi].profile.speeding + rng.range(-1.0f, 1.0f);
        if (isHeavyModel(model)) ai[v].cruiseSpeed = minf(ai[v].cruiseSpeed, SPEED_LIMIT - 1.0f);   // trucks and buses take it easy
        ai[v].drunk = peds[pi].profile.bac >= 0.1f;
        if (isPoliceModel(model)) makeCop(peds[pi]);
        // Some private cars carry a front passenger
        if (!isPoliceModel(model) && !isHeavyModel(model) && model != MODEL_TAXI && !isEmergencyModel(model) && rng.chance(0.18f)) {
            int freeSlots = 0;   // passengers only when there are people to spare (drivers come first)
            for (int k = 0; k < MAX_PEDS; ++k) if (!peds[k].active) freeSlots++;
            if (freeSlots >= 16) {
            int qi = spawnPed(pos, car.heading, crimeLevel);
            if (qi >= 0) { peds[qi].vehicle = v; peds[qi].homeCar = v; peds[qi].state = PED_IN_VEHICLE; car.passenger = qi; }
            }
        }
    }
    return v;
}

void Game::despawnVehicle(int v) {
    Vehicle& car = vehicles[v];
    if (v == spareUnit) spareUnit = -1;
    if (v == spareCar) spareCar = -1;
    if (v == towTruck) {   // the wreck on its bed goes with it
        if (towWreck >= 0 && vehicles[towWreck].carriedBy == v) { int w = towWreck; towWreck = -1; vehicles[w].carriedBy = -1; despawnVehicle(w); }
        towTruck = -1; towStage = 0;
    }
    for (int k = 0; k < 8; ++k) if (yardCar[k] == v) yardCar[k] = -1;
    if (v == towWreck) { towWreck = -1; if (towTruck >= 0 && towStage < 3) towStage = 3; }
    // An officer standing outside this car (AI traffic stop) leaves with it.
    for (int i = 0; i < MAX_PEDS; ++i)
        if (peds[i].active && !peds[i].isPlayer && peds[i].vehicle < 0 && peds[i].homeCar == v && peds[i].isCop) peds[i].active = false;
    if (car.driver >= 0) peds[car.driver].active = false;
    if (car.rearPassenger >= 0) peds[car.rearPassenger].active = false;
    if (car.passenger >= 0 && car.passenger != partnerPed) peds[car.passenger].active = false;
    car.active = false;
    ai[v].mode = DRIVE_NONE;
}

bool Game::isInvolved(int v) const {
    return v == playerCar || v == stopVehicle || v == pursuitVehicle || v == calloutVehicle ||
           (calloutState == CO_ACTIVE && (calloutType == CALLOUT_CRASH || calloutType == CALLOUT_RACING) && v == calloutExtra[0]) ||
           (ai[v].role == ROLE_EMS && (ai[v].mode == DRIVE_RESPOND || ai[v].mode == DRIVE_STOPPED)) ||
           ai[v].mode == DRIVE_CHASE || ai[v].mode == DRIVE_COP_STOP || (v == k9Car && k9State != K9_NONE) ||
           (boloActive && v == boloCar) || (caseStage >= 2 && v == caseCar) || (v == lifeCar && lifeState != 0 && lifeState != 3) || v == spareCar || v == spareUnit || ai[v].order != ORD_NONE || (v == towTruck && towStage < 3) || (v == towWreck && towStage < 3) || vehicles[v].carriedBy >= 0 || isYardCar(v);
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
        // A car wedged for good (or in a jam that won't clear) quietly leaves once you can't see it.
        bool jammed = ai[v].stuckCount >= 4 || ai[v].blockedTimer > 40.0f;
        if (jammed && v != playerCar && !isInvolved(v) && ai[v].role == ROLE_CIVILIAN &&
            (d > 140.0f || (d > 25.0f && world.lineBlocked(pp, vehicles[v].pos)))) { despawnVehicle(v); continue; }
        if (v != playerCar && ai[v].mode == DRIVE_CRUISE && ai[v].role == ROLE_CIVILIAN) count++;
    }
    if (count >= TRAFFIC_TARGET) return;

    // Spawn one car per call on a road segment 90-300 m away from the player.
    for (int tries = 0; tries < 8; ++tries) {
        Node from, to;
        if (!world.randomNodeNear(rng, pp, 40.0f, 340.0f, &from, &to)) continue;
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
        int model = pickTrafficModel(from.a == to.a);
        spawnVehicle(model, from, to, along, 0.0f, true);
        return;
    }
}
