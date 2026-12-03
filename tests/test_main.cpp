// Headless gameplay tests. Build and run on a PC:  make -f tests/Makefile.pc test
// They play through real scenarios using the same code the PS3 runs.
#include "../source/game/Game.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

static int failures = 0, checks = 0;
#define CHECK(cond, msg) do { checks++; if (!(cond)) { failures++; printf("  FAIL: %s  (%s:%d)\n", msg, __FILE__, __LINE__); } } while (0)

static Game* G;
static Input held;  // buttons currently held by the "test player"

static void run(float seconds) {
    int frames = (int)(seconds * 60.0f + 0.5f);
    for (int i = 0; i < frames; ++i) G->update(held, 1.0f / 60.0f);
}
// Press and release a button.
static void tap(bool Input::*b) {
    held.*b = true; run(1.0f / 60.0f);
    held.*b = false; run(1.0f / 60.0f);
}
static void selectAction(int action) {
    for (int i = 0; i < 20 && G->menu.items[G->menu.selected].action != action; ++i) tap(&Input::down);
    tap(&Input::cross);
}
static bool finite2(const Vec2& v) { return isfinite(v.x) && isfinite(v.z); }

// Place a civilian car with a driver right in front of the player's cruiser, on the same lane.
static int placeCarAhead(float dist) {
    Vehicle& cop = G->vehicles[G->playerCar];
    // Clear the area first so nothing interferes.
    for (int v = 0; v < Game::MAX_VEHICLES; ++v) {
        if (v == G->playerCar || !G->vehicles[v].active) continue;
        if ((G->vehicles[v].pos - cop.pos).len() < 140.0f) {
            if (G->vehicles[v].driver >= 0) G->peds[G->vehicles[v].driver].active = false;
            G->vehicles[v].active = false;
        }
    }
    Node from = G->world.nearestNode(cop.pos - cop.forward() * 40.0f);
    Node to = from; to.a += 1;
    int v = -1;
    for (int i = 0; i < Game::MAX_VEHICLES; ++i) if (!G->vehicles[i].active && i != G->playerCar) { v = i; break; }
    Vehicle& car = G->vehicles[v];
    car.reset(MODEL_SEDAN, cop.pos + cop.forward() * dist, cop.heading);
    car.color[0] = 120; car.color[1] = 20; car.color[2] = 24;
    strcpy(car.plate, "TST-001");
    car.vel = cop.forward() * 8.0f;
    G->ai[v].mode = DRIVE_CRUISE;
    G->ai[v].from = from; G->ai[v].to = to;
    Node nx = to; nx.a += 1; G->ai[v].next = nx;
    G->ai[v].laneOffset = G->ai[v].targetOffset = World::LANE_OFFSET;
    G->ai[v].cruiseSpeed = 8.0f;
    G->ai[v].drunk = false;
    G->ai[v].chaseTarget = -1;
    int p = -1;
    for (int i = 0; i < Game::MAX_PEDS; ++i) if (!G->peds[i].active) { p = i; break; }
    Ped& d = G->peds[p];
    d = Ped();
    d.active = true; d.vehicle = v; d.homeCar = v; d.state = PED_IN_VEHICLE; d.stamina = 1.0f;
    Rng r(99);
    d.profile.generate(r, 0.0f);
    car.driver = p;
    return v;
}

static void cleanProfile(Profile& p) {
    p.license = LICENSE_VALID; p.warrant = WARRANT_NONE; p.bac = 0; p.contraband = ITEM_NONE;
    p.vehicleStolen = false; p.registrationExpired = false; p.fleeChance = 0; p.attitude = ATT_CALM;
    p.speeding = 0; p.age = 35;
}

static void walkPlayerTo(const Vec2& p) { G->peds[G->playerPed].pos = p; run(0.1f); }

static void startFresh(uint32_t seed) {
    static Game game;
    G = &game;
    held.clear();
    G->init(seed);
}

// ------------------------------------------------------------------ tests
static void testStartAndDrive() {
    printf("[start & drive]\n");
    startFresh(1);
    CHECK(!G->playerInCar(), "player starts on foot");
    int traffic = 0;
    for (int v = 0; v < Game::MAX_VEHICLES; ++v) if (G->vehicles[v].active && v != G->playerCar) traffic++;
    CHECK(traffic >= 12, "traffic spawned");
    tap(&Input::triangle);
    CHECK(G->playerInCar(), "Triangle enters the cruiser");
    Vec2 start = G->vehicles[G->playerCar].pos;
    held.r2 = 1.0f;
    run(3.0f);
    float spd = G->vehicles[G->playerCar].speed();
    printf("  speed after 3s full throttle: %.1f m/s (%.0f mph)\n", spd, spd * 2.237f);
    CHECK(spd > 12.0f && spd < 40.0f, "car accelerates to a sensible speed");
    held.r2 = 0; held.l2 = 1.0f;
    run(3.0f);
    held.l2 = 0;
    CHECK(G->vehicles[G->playerCar].speed() < 1.5f || G->vehicles[G->playerCar].forwardSpeed() < 0.0f, "brakes stop the car");
    float moved = (G->vehicles[G->playerCar].pos - start).len();
    CHECK(moved > 20.0f, "car travelled down the street");
    // Lights and siren
    tap(&Input::circle);
    CHECK(G->vehicles[G->playerCar].lightsOn, "Circle turns on lights");
    tap(&Input::l3);
    CHECK(G->vehicles[G->playerCar].siren == SIREN_WAIL, "L3 turns on siren (wail)");
    tap(&Input::l3);
    CHECK(G->vehicles[G->playerCar].siren == SIREN_YELP, "L3 again = yelp");
}

static void testHandlingAndCrash() {
    printf("[handling & crash]\n");
    startFresh(2);
    tap(&Input::triangle);
    Vehicle& car = G->vehicles[G->playerCar];
    held.r2 = 1.0f; run(2.5f);
    held.lx = 1.0f; held.square = true; run(0.6f);
    CHECK(fabsf(car.yawRate) > 0.4f, "handbrake turn makes the car rotate");
    held.lx = 0; held.square = false; held.r2 = 0; held.l2 = 1; run(3.0f); held.l2 = 0;
    // Drive into a building at speed.
    car.pos = Vec2(G->world.avenueX(1) + 40.0f, G->world.streetZ(3));  // middle of street 3
    car.heading = 0.0f;  // facing north, toward a block
    car.vel = car.forward() * 20.0f;
    car.yawRate = 0;
    float before = car.health;
    held.r2 = 1.0f; run(2.0f); held.r2 = 0;
    CHECK(car.health < before, "crashing into a building damages the car");
    CHECK(car.speed() < 10.0f, "crash stops the car");
    Vec2 p = car.pos;
    bool inside = false;
    for (int i = 0; i < G->world.buildingCount; ++i) {
        const Building& b = G->world.buildings[i];
        if (p.x > b.minX && p.x < b.maxX && p.z > b.minZ && p.z < b.maxZ) inside = true;
    }
    CHECK(!inside, "car did not pass through the building");
}

static void testTrafficSoak() {
    printf("[traffic soak 90s]\n");
    startFresh(3);
    run(90.0f);
    int active = 0, onRoad = 0, moving = 0;
    for (int v = 0; v < Game::MAX_VEHICLES; ++v) {
        const Vehicle& c = G->vehicles[v];
        if (!c.active || v == G->playerCar) continue;
        active++;
        CHECK(finite2(c.pos) && finite2(c.vel), "vehicle state is finite");
        if (G->world.onRoad(c.pos)) onRoad++;
        if (c.speed() > 2.0f) moving++;
    }
    printf("  active=%d onRoad=%d moving=%d\n", active, onRoad, moving);
    CHECK(active >= 12, "traffic population maintained");
    CHECK(onRoad >= active * 85 / 100, "AI cars stay on the roads");
    CHECK(moving >= active / 3, "AI traffic keeps flowing");
}

static int doStop(int v) {
    tap(&Input::circle);               // lights
    tap(&Input::l1);                   // pull over
    CHECK(G->stopStage == STOP_SIGNALING && G->stopVehicle == v, "L1 starts a traffic stop on the car ahead");
    held.r2 = 0.35f;
    for (int i = 0; i < 40 && G->stopStage != STOP_STOPPED; ++i) {
        // Follow at a distance.
        float d = (G->vehicles[v].pos - G->vehicles[G->playerCar].pos).len();
        held.r2 = d > 14.0f ? 0.4f : 0.0f;
        held.l2 = d < 9.0f ? 0.6f : 0.0f;
        run(0.5f);
    }
    held.r2 = held.l2 = 0;
    run(2.0f);
    CHECK(G->stopStage == STOP_STOPPED, "suspect car pulls over and stops");
    CHECK(G->ai[v].mode == DRIVE_STOPPED, "AI is in stopped mode");
    printf("  cruiser speed %.2f, gap %.1f m\n", G->vehicles[G->playerCar].speed(),
           (G->vehicles[v].pos - G->vehicles[G->playerCar].pos).len());
    for (int i = 0; i < 300 && G->vehicles[G->playerCar].forwardSpeed() > 0.5f; ++i) { held.l2 = 1.0f; run(1.0f / 60.0f); }
    held.l2 = 0;
    tap(&Input::triangle);
    CHECK(!G->playerInCar(), "player gets out");
    walkPlayerTo(G->vehicles[v].driverDoorPos() + G->vehicles[v].forward() * 0.5f);
    tap(&Input::cross);
    CHECK(G->menu.id == MENU_STOP, "Cross at the window opens the traffic stop menu");
    return G->vehicles[v].driver;
}

static void testTrafficStopCitation() {
    printf("[traffic stop -> citation]\n");
    startFresh(4);
    tap(&Input::triangle);
    int v = placeCarAhead(18.0f);
    Ped& d = G->peds[G->vehicles[v].driver];
    cleanProfile(d.profile);
    d.profile.registrationExpired = true;
    doStop(v);
    selectAction(ACT_ASK_ID);
    CHECK(d.profile.idChecked, "asked for ID");
    selectAction(ACT_RUN_PLATE);
    run(3.5f);
    CHECK(d.profile.plateRan, "dispatch returned plate results");
    int before = G->score;
    if (G->menu.id != MENU_STOP) tap(&Input::cross);
    selectAction(ACT_CITE);
    CHECK(G->score == before + 40, "justified citation (+40)");
    CHECK(G->stopStage == STOP_NONE, "stop ended");
    run(4.0f);
    CHECK(G->vehicles[v].speed() > 1.0f, "driver drives away after the ticket");
}

static void testArrestAndBooking(bool guilty) {
    printf("[arrest -> booking, %s]\n", guilty ? "guilty" : "innocent");
    startFresh(guilty ? 5 : 6);
    tap(&Input::triangle);
    int v = placeCarAhead(18.0f);
    int pi = G->vehicles[v].driver;
    Ped& d = G->peds[pi];
    cleanProfile(d.profile);
    if (guilty) d.profile.warrant = WARRANT_FELONY;
    doStop(v);
    selectAction(ACT_ASK_ID);
    selectAction(ACT_RUN_ID);
    run(3.5f);
    CHECK(d.profile.idRan, "ID ran through dispatch");
    CHECK(d.profile.hasProbableCause() == guilty, "probable cause matches the record");
    selectAction(ACT_ARREST);
    CHECK(d.state == PED_HANDS_UP, "suspect surrenders (fleeChance 0)");
    walkPlayerTo(d.pos + Vec2(1.0f, 0.0f));
    held.square = true; run(1.5f); held.square = false;
    CHECK(d.state == PED_CUFFED && G->custodyPed == pi, "holding Square handcuffs the suspect");
    // Walk to the cruiser's rear door; the suspect follows.
    Vehicle& cop = G->vehicles[G->playerCar];
    for (int i = 0; i < 30; ++i) { walkPlayerTo(G->peds[G->playerPed].pos + (cop.rearDoorPos() - G->peds[G->playerPed].pos) * 0.3f); }
    run(1.0f);
    tap(&Input::triangle);
    CHECK(d.state == PED_IN_CUSTODY && cop.rearPassenger == pi, "suspect placed in the back seat");
    CHECK(G->hasWaypoint, "precinct waypoint set");
    walkPlayerTo(cop.driverDoorPos());
    tap(&Input::triangle);
    CHECK(G->playerInCar(), "back in the car");
    // Drive (teleport) to the precinct and stop.
    cop.pos = G->world.precinctDropoff();
    cop.vel = Vec2(0, 0);
    int before = G->score;
    run(1.0f);
    if (G->custodyPed != -1) printf("  car speed at precinct %.2f, dist %.1f\n", cop.speed(), (cop.pos - G->world.precinctDropoff()).len());
    CHECK(G->custodyPed == -1 && G->arrests + G->mistakes == 1, "suspect booked");
    if (guilty) {
        CHECK(G->score > before && G->arrests == 1, "justified arrest scores points");
    } else {
        CHECK(G->score < before && G->mistakes == 1, "wrongful arrest is penalised");
    }
}

static void testPursuit() {
    printf("[pursuit -> bail -> capture]\n");
    startFresh(7);
    tap(&Input::triangle);
    int v = placeCarAhead(18.0f);
    int pi = G->vehicles[v].driver;
    Ped& d = G->peds[pi];
    cleanProfile(d.profile);
    d.profile.vehicleStolen = true;
    d.profile.fleeChance = 1.0f;
    tap(&Input::circle);
    tap(&Input::l1);
    run(5.0f);
    CHECK(G->pursuit && G->pursuitVehicle == v, "suspect flees: pursuit started");
    CHECK(G->ai[v].mode == DRIVE_FLEE, "AI in flee mode");
    tap(&Input::select);
    CHECK(G->menu.id == MENU_RADIO, "Select opens the radio");
    selectAction(ACT_BACKUP);
    int chasers = 0;
    for (int i = 0; i < Game::MAX_VEHICLES; ++i) if (G->vehicles[i].active && G->ai[i].mode == DRIVE_CHASE) chasers++;
    CHECK(chasers == 1, "backup unit dispatched");
    Vec2 start = G->vehicles[v].pos;
    run(8.0f);
    float fled = (G->vehicles[v].pos - start).len();
    printf("  suspect fled %.0f m in 8s\n", fled);
    CHECK(fled > 60.0f, "fleeing car drives away fast");
    // Simulate a successful PIT that wrecks the car.
    G->vehicles[v].health = 0.0f;
    G->vehicles[G->playerCar].pos = G->vehicles[v].pos - G->vehicles[v].forward() * 9.0f;
    G->vehicles[G->playerCar].vel = Vec2(0, 0);
    run(4.0f);
    CHECK(d.vehicle < 0 && (d.state == PED_HANDS_UP || d.state == PED_FLEEING), "driver bails out of the wreck");
    tap(&Input::triangle);  // get out
    if (d.state == PED_FLEEING) {
        printf("  suspect ran - foot chase\n");
        for (int i = 0; i < 40 && d.state == PED_FLEEING; ++i) {
            walkPlayerTo(d.pos - (d.pos - G->peds[G->playerPed].pos).normalized() * 1.2f);
            tap(&Input::square);
        }
        CHECK(d.state == PED_TACKLED, "tackle works");
    }
    walkPlayerTo(d.pos + Vec2(0.8f, 0.0f));
    held.square = true; run(1.5f); held.square = false;
    CHECK(d.state == PED_CUFFED, "suspect cuffed after pursuit");
    CHECK(!G->pursuit, "pursuit over");
    CHECK(d.arrestJustified, "fleeing justifies the arrest");
}

static void testCallout() {
    printf("[callout]\n");
    startFresh(8);
    tap(&Input::triangle);
    G->nextCalloutIn = 0.0f;
    run(0.1f);
    CHECK(G->calloutState == CO_OFFERED, "dispatch offers a call");
    tap(&Input::select);
    selectAction(ACT_ACCEPT_CALLOUT);
    CHECK(G->calloutState == CO_ACTIVE, "call accepted");
    CHECK(G->hasWaypoint, "waypoint to the call");
    CHECK(G->calloutVehicle >= 0 || G->calloutPed >= 0, "callout suspect spawned");
    run(20.0f);
    CHECK(G->calloutState == CO_ACTIVE, "callout stays active while searching");
}

static void testCad() {
    printf("[CAD terminal]\n");
    startFresh(10);
    tap(&Input::triangle);
    int v = placeCarAhead(15.0f);
    Ped& d = G->peds[G->vehicles[v].driver];
    cleanProfile(d.profile);
    d.profile.vehicleStolen = true;
    run(0.2f);
    tap(&Input::r1);
    CHECK(G->cadOpen, "R1 opens the CAD in the car");
    tap(&Input::right); tap(&Input::right);
    CHECK(G->cadTab == CAD_VEHICLE, "D-pad right switches tabs");
    tap(&Input::cross);
    CHECK(G->cadVehicle.valid && G->cadVehicle.stolen, "CAD plate query on the car ahead returns STOLEN");
    CHECK(d.profile.plateRan, "plate query counts as probable cause info");
    CHECK(G->cadLogCount >= 2, "query logged");
    tap(&Input::circle);
    CHECK(!G->cadOpen && !G->vehicles[G->playerCar].lightsOn, "Circle closes CAD without toggling lights");
    G->nextCalloutIn = 0; run(0.1f);
    CHECK(G->calloutState == CO_OFFERED, "call pending");
    tap(&Input::r1);
    CHECK(G->cadTab == CAD_CALL, "CAD opens on the call tab when a call is pending");
    tap(&Input::cross);
    CHECK(G->calloutState == CO_ACTIVE, "call accepted from the CAD");
    CHECK(G->unitStatus() == UNIT_ENROUTE, "unit status en route");
    for (int i = 0; i < G->cadLogCount; ++i) printf("    %02d:%02d %s\n", G->cadLog[i].minutes / 60, G->cadLog[i].minutes % 60, G->cadLog[i].text);
}

static void testKnockdown() {
    printf("[pedestrian knockdown]\n");
    startFresh(11);
    tap(&Input::triangle);
    int v = placeCarAhead(25.0f);
    Ped& d = G->peds[G->vehicles[v].driver];
    cleanProfile(d.profile);
    // Put the driver on foot in the road ahead of a fast car.
    G->vehicles[v].driver = -1; d.vehicle = -1; G->ai[v].mode = DRIVE_PARKED;
    d.state = PED_STANDING;
    Vehicle& cop = G->vehicles[G->playerCar];
    d.pos = cop.pos + cop.forward() * 12.0f;
    cop.vel = cop.forward() * 12.0f;
    for (int i = 0; i < 90 && d.state != PED_KNOCKED; ++i) { held.r2 = 0.3f; run(1.0f / 60.0f); }
    held.r2 = 0;
    CHECK(d.state == PED_KNOCKED, "a car knocks the pedestrian down");
    run(3.2f);
    CHECK(d.state == PED_STANDING, "they get back up");
}

static void testRandomSoak() {
    printf("[random input soak, 6 minutes]\n");
    startFresh(9);
    Rng r(4242);
    for (int sec = 0; sec < 360; ++sec) {
        held.clear();
        held.lx = r.range(-1, 1); held.ly = r.range(-1, 1);
        held.r2 = r.unit(); held.l2 = r.chance(0.2f) ? r.unit() : 0;
        held.square = r.chance(0.1f);
        held.rx = r.range(-0.5f, 0.5f);
        run(0.5f);
        if (r.chance(0.15f)) tap(&Input::triangle);
        if (r.chance(0.1f)) tap(&Input::circle);
        if (r.chance(0.1f)) tap(&Input::l1);
        if (r.chance(0.1f)) tap(&Input::cross);
        if (r.chance(0.05f)) tap(&Input::select);
        if (r.chance(0.08f)) tap(&Input::r1);
        if (r.chance(0.05f)) tap(&Input::right);
        if (r.chance(0.1f)) tap(&Input::down);
        if (r.chance(0.08f)) tap(&Input::circle);
        if (r.chance(0.02f)) { tap(&Input::start); tap(&Input::start); }
        run(0.5f);
    }
    bool ok = true;
    for (int v = 0; v < Game::MAX_VEHICLES; ++v)
        if (G->vehicles[v].active && (!finite2(G->vehicles[v].pos) || !isfinite(G->vehicles[v].heading))) ok = false;
    for (int i = 0; i < Game::MAX_PEDS; ++i)
        if (G->peds[i].active && !finite2(G->peds[i].pos)) ok = false;
    CHECK(ok, "no NaNs after random play");
    CHECK(isfinite(G->camPos.x) && isfinite(G->camPos.y), "camera finite");
    printf("  score=%d arrests=%d citations=%d mistakes=%d escapes=%d\n", G->score, G->arrests, G->citations,
           G->mistakes, G->escapes);
}

int main() {
    testStartAndDrive();
    testHandlingAndCrash();
    testTrafficSoak();
    testTrafficStopCitation();
    testArrestAndBooking(true);
    testArrestAndBooking(false);
    testPursuit();
    testCallout();
    testCad();
    testKnockdown();
    testRandomSoak();
    printf("\n%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
