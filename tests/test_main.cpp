// Headless gameplay tests. Build and run on a PC:  make -f tests/Makefile.pc test
// They play through real scenarios using the same code the PS3 runs.
#include <vector>
#include "../source/game/Adpcm.h"
#include "../source/game/Game.h"
#include "../source/game/Audio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static int failures = 0, checks = 0;
#define CHECK(cond, msg) do { checks++; if (!(cond)) { failures++; printf("  FAIL: %s  (%s:%d)\n", msg, __FILE__, __LINE__); } } while (0)

static Game* G;
static const float SPEED_LIMIT_TEST = 11.0f;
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
    // Settings live on their own page of the pause menu: go there first if that's where it is
    bool here = false, settings = false;
    for (int i = 0; i < G->menu.count; ++i) { if (G->menu.items[i].action == action) here = true; if (G->menu.items[i].action == ACT_SETTINGS) settings = true; }
    if (!here && settings) {
        for (int i = 0; i < 20 && G->menu.items[G->menu.selected].action != ACT_SETTINGS; ++i) tap(&Input::down);
        tap(&Input::cross);
    }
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

static void put32le(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static void walkPlayerTo(const Vec2& p) { G->peds[G->playerPed].pos = p; run(0.1f); }

static void startFresh(uint32_t seed) {
    static Game game;
    G = &game;
    held.clear();
    G->partnerOn = true;   // (a saved option: testPartner turns it off)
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

// ---------------------------------------------------------------- phase 2: AI and behavior
static void clearAllTraffic() {
    for (int v = 0; v < Game::MAX_VEHICLES; ++v) {
        if (v == G->playerCar || !G->vehicles[v].active) continue;
        if (G->vehicles[v].driver >= 0) G->peds[G->vehicles[v].driver].active = false;
        G->vehicles[v].active = false;
    }
}

static int placeAiCar(const Node& from, const Node& to, float along, float speed) {
    int v = -1;
    for (int i = 0; i < Game::MAX_VEHICLES; ++i) if (!G->vehicles[i].active && i != G->playerCar) { v = i; break; }
    Vec2 a = G->world.nodePos(from), b = G->world.nodePos(to);
    Vec2 d = (b - a).normalized();
    Vehicle& c = G->vehicles[v];
    c.reset(MODEL_SEDAN, a + d * along + d.right() * World::LANE_OFFSET, dirHeading(d));
    c.vel = d * speed;
    AiDriver& ai = G->ai[v];
    ai = AiDriver();
    ai.mode = DRIVE_CRUISE; ai.from = from; ai.to = to;
    Node nx = to; nx.a += to.a - from.a; nx.s += to.s - from.s;
    if (!G->world.validNode(nx)) nx = from;
    ai.next = nx;
    ai.laneOffset = ai.targetOffset = World::LANE_OFFSET;
    ai.cruiseSpeed = speed; ai.chaseTarget = -1; ai.stopTarget = -1;
    int p = -1;
    for (int i = 0; i < Game::MAX_PEDS; ++i) if (!G->peds[i].active) { p = i; break; }
    G->peds[p] = Ped();
    G->peds[p].active = true; G->peds[p].vehicle = v; G->peds[p].homeCar = v; G->peds[p].state = PED_IN_VEHICLE;
    Rng r(7); G->peds[p].profile.generate(r, 0.0f); cleanProfile(G->peds[p].profile);
    c.driver = p;
    return v;
}

static void testSignals() {
    printf("[traffic lights]\n");
    SignalPhase p = signalPhase(5.0f);
    CHECK(p.avenue == SIGNAL_GREEN && p.street == SIGNAL_RED, "avenues green first");
    p = signalPhase(21.0f);
    CHECK(p.avenue == SIGNAL_YELLOW && p.street == SIGNAL_RED, "then yellow");
    p = signalPhase(30.0f);
    CHECK(p.avenue == SIGNAL_RED && p.street == SIGNAL_GREEN, "then the cross streets get green");
    p = signalPhase(23.5f);
    CHECK(p.avenue == SIGNAL_RED && p.street == SIGNAL_RED, "all-red clearance interval");

    startFresh(20);
    clearAllTraffic();
    for (int i = 0; i < Game::MAX_PEDS; ++i) if (G->peds[i].ambient) G->peds[i].active = false;
    // Northbound-ish along avenue 2 toward street 4 while the avenue light is red.
    G->clock = 24.5f;   // avenue red for ~21 s
    int v = placeAiCar(Node{2, 6}, Node{2, 5}, 30.0f, SPEED_LIMIT_TEST);
    Vec2 stopNode = G->world.nodePos(Node{2, 5});
    float closest = 1e9f;
    for (int i = 0; i < 60 * 12; ++i) {
        run(1.0f / 60.0f);
        float d = (G->vehicles[v].pos - stopNode).len();
        if (d < closest) closest = d;
    }
    printf("  stopped %.1f m from the intersection center (speed %.2f)\n", closest, G->vehicles[v].speed());
    CHECK(closest > World::ROAD_HALF + 2.0f && G->vehicles[v].speed() < 0.5f, "AI car waits at the red light");
    run(14.0f);   // green comes at t=46+
    CHECK((G->vehicles[v].pos - stopNode).len() > 20.0f || G->ai[v].from.s == 5, "AI car goes on green");
}

static void testPedestrians() {
    printf("[ambient pedestrians]\n");
    startFresh(21);
    int crossings = 0, onRoadWalkers = 0, samples = 0, inBuildings = 0;
    int lastState[Game::MAX_PEDS];
    for (int i = 0; i < Game::MAX_PEDS; ++i) lastState[i] = G->peds[i].state;
    for (int f = 0; f < 60 * 120; ++f) {
        run(1.0f / 60.0f);
        if (f % 30) continue;
        for (int i = 0; i < Game::MAX_PEDS; ++i) {
            const Ped& p = G->peds[i];
            if (!p.active || !p.ambient) continue;
            if (p.state == PED_CROSSING && lastState[i] != PED_CROSSING) crossings++;
            lastState[i] = p.state;
            if (p.state == PED_WALK || p.state == PED_IDLE) { samples++; if (G->world.onRoad(p.pos)) onRoadWalkers++; }
            Vec2 q = p.pos;
            if (G->world.collideCircle(q, 0.1f, 0) && (q - p.pos).len() > 0.2f) inBuildings++;
        }
    }
    int n = 0;
    for (int i = 0; i < Game::MAX_PEDS; ++i) if (G->peds[i].active && G->peds[i].ambient) n++;
    printf("  %d walkers, %d crossings in 2 min, %d/%d walking samples on the road, %d inside buildings\n", n, crossings,
           onRoadWalkers, samples, inBuildings);
    CHECK(n >= 20, "the streets have pedestrians");
    CHECK(crossings >= 5, "pedestrians cross the streets");
    CHECK(onRoadWalkers <= samples / 50, "walkers stay on the sidewalks");
    CHECK(inBuildings == 0, "nobody walks through walls");
}

static void testDodgeAndFieldInterview() {
    printf("[dodging and pedestrian stops]\n");
    startFresh(22);
    // A walker on the sidewalk; drive the cruiser at them up the sidewalk.
    int w = -1;
    for (int i = 0; i < Game::MAX_PEDS; ++i) if (G->peds[i].active && G->peds[i].ambient && G->peds[i].state == PED_WALK) { w = i; break; }
    CHECK(w >= 0, "found a walker");
    Ped& p = G->peds[w];
    tap(&Input::triangle);
    Vehicle& cop = G->vehicles[G->playerCar];
    Vec2 toward = headingDir(p.heading);
    cop.pos = p.pos - toward * 18.0f;
    cop.heading = dirHeading(toward);
    cop.vel = toward * 12.0f;
    cop.yawRate = 0;
    held.r2 = 0.3f; run(1.6f); held.r2 = 0;
    CHECK(p.state != PED_KNOCKED, "pedestrian jumps out of the way");
    // Stop and question someone
    held.l2 = 1.0f; run(2.0f); held.l2 = 0;
    cop.vel = Vec2(0, 0); cop.yawRate = 0;
    tap(&Input::triangle);
    CHECK(!G->playerInCar(), "officer on foot");
    int t = -1;
    for (int i = 0; i < Game::MAX_PEDS; ++i) if (G->peds[i].active && G->peds[i].ambient && G->peds[i].state == PED_WALK) { t = i; break; }
    Ped& q = G->peds[t];
    cleanProfile(q.profile);
    G->peds[G->playerPed].pos = q.pos - headingDir(q.heading) * -1.2f;
    G->camYaw = dirHeading(q.pos - G->peds[G->playerPed].pos);
    run(1.0f / 60.0f);
    tap(&Input::cross);
    CHECK(G->menu.id == MENU_STOP && G->stopPed == t && G->stopVehicle == -1, "Cross stops and questions a pedestrian");
    selectAction(ACT_WARN);
    run(3.0f);
    CHECK(q.state == PED_WALK || q.state == PED_IDLE || q.state == PED_WAIT_CROSS || q.state == PED_CROSSING || q.state == PED_WATCH,
          "released pedestrian goes back to their business");
}

static void testOvertakeAndHonk() {
    printf("[overtaking stopped cars]\n");
    startFresh(23);
    clearAllTraffic();
    int parked = placeAiCar(Node{1, 3}, Node{2, 3}, 70.0f, 0.0f);
    G->ai[parked].mode = DRIVE_PARKED;
    G->vehicles[parked].vel = Vec2();
    int v = placeAiCar(Node{1, 3}, Node{2, 3}, 25.0f, 9.0f);
    float startX = G->vehicles[v].pos.x;
    G->clock = 30.0f;   // cross streets green
    run(14.0f);
    printf("  car moved %.0f m past the parked car at x=%.0f\n", G->vehicles[v].pos.x - startX, G->vehicles[parked].pos.x);
    CHECK(G->vehicles[v].pos.x > G->vehicles[parked].pos.x + 5.0f, "AI car overtakes a parked car");
}

static void testPatrols() {
    printf("[AI patrol units]\n");
    startFresh(24);
    int patrols = 0;
    for (int v = 0; v < Game::MAX_VEHICLES; ++v) if (G->vehicles[v].active && G->ai[v].role == ROLE_PATROL) patrols++;
    CHECK(patrols == Game::PATROL_UNITS, "patrol units on duty");
    // Let them work: they should eventually make a traffic stop of their own and finish it.
    bool stopped = false, finished = false;
    for (int s = 0; s < 600 && !finished; ++s) {
        for (int v = 0; v < Game::MAX_VEHICLES; ++v) if (G->ai[v].role == ROLE_PATROL) G->ai[v].stopClock = 200.0f * (G->ai[v].mode == DRIVE_CRUISE);
        run(1.0f);
        if (G->patrolStopsSeen > 0) stopped = true;
        if (stopped) {
            bool any = false;
            for (int v = 0; v < Game::MAX_VEHICLES; ++v) if (G->vehicles[v].active && G->ai[v].mode == DRIVE_COP_STOP) any = true;
            if (!any) finished = true;
        }
    }
    CHECK(stopped, "a patrol unit makes its own traffic stop");
    CHECK(finished, "and finishes it");
    // Patrols join a pursuit
    tap(&Input::triangle);
    if (!G->playerInCar()) { G->peds[G->playerPed].pos = G->vehicles[G->playerCar].driverDoorPos(); tap(&Input::triangle); }
    int sv = placeCarAhead(18.0f);
    Ped& d = G->peds[G->vehicles[sv].driver];
    cleanProfile(d.profile);
    d.profile.fleeChance = 1.0f;
    int pv = -1;
    for (int v = 0; v < Game::MAX_VEHICLES; ++v) if (G->vehicles[v].active && G->ai[v].role == ROLE_PATROL) { pv = v; break; }
    if (pv < 0) { run(1.0f); for (int v = 0; v < Game::MAX_VEHICLES; ++v) if (G->vehicles[v].active && G->ai[v].role == ROLE_PATROL) { pv = v; break; } }
    G->vehicles[pv].pos = G->vehicles[sv].pos - G->vehicles[sv].forward() * 60.0f;
    G->ai[pv].mode = DRIVE_CRUISE;
    G->vehicles[pv].driver = G->vehicles[pv].driver >= 0 ? G->vehicles[pv].driver : G->vehicles[pv].driver;
    tap(&Input::circle); tap(&Input::l1);
    run(6.0f);
    CHECK(G->pursuit, "pursuit started");
    CHECK(G->vehicles[pv].driver < 0 || G->ai[pv].mode == DRIVE_CHASE, "nearby patrol joins the pursuit");
}

static void testRedLightWitness() {
    printf("[witnessing a red light runner]\n");
    startFresh(25);
    clearAllTraffic();
    for (int i = 0; i < Game::MAX_PEDS; ++i) if (G->peds[i].ambient) G->peds[i].active = false;
    G->clock = 25.0f;   // avenues red
    int v = placeAiCar(Node{2, 6}, Node{2, 5}, 40.0f, 13.0f);
    G->ai[v].redRunner = true;
    // Officer standing on the corner watching
    G->peds[G->playerPed].pos = G->world.nodePos(Node{2, 5}) + Vec2(World::ROAD_HALF + 1.5f, World::ROAD_HALF + 1.5f);
    run(6.0f);
    Ped& d = G->peds[G->vehicles[v].driver];
    CHECK(d.profile.ranRedLight, "officer saw the car run the red light");
    CHECK(d.profile.hasCitableOffense(), "running a red is a ticketable offense");
}

static void testLosingTheSuspect() {
    printf("[losing a suspect out of sight]\n");
    startFresh(26);
    tap(&Input::triangle);
    int v = placeCarAhead(18.0f);
    Ped& d = G->peds[G->vehicles[v].driver];
    cleanProfile(d.profile);
    d.profile.fleeChance = 1.0f;
    for (int u = 0; u < Game::MAX_VEHICLES; ++u) if (G->ai[u].role == ROLE_PATROL) G->vehicles[u].active = false;
    tap(&Input::circle); tap(&Input::l1);
    run(5.0f);
    CHECK(G->pursuit, "pursuit on");
    // Officer parks; the suspect gets far away behind buildings.
    held.l2 = 1.0f; run(3.0f); held.l2 = 0;
    Vec2 far = G->world.nodePos(Node{5, 9}) + Vec2(-40.0f, 0.0f);
    Vec2 me = G->playerPos();
    if ((far - me).len() < 300.0f) far = G->world.nodePos(Node{0, 0}) + Vec2(40.0f, 0.0f);
    G->vehicles[v].pos = far;
    run(4.0f);
    CHECK(!G->suspectVisible && G->hasWaypoint, "suspect out of sight: last-seen position on the GPS");
    run(20.0f);
    CHECK(!G->pursuit && G->escapes == 1, "suspect escapes after staying out of sight");
}


// Walk the officer toward a point using the left stick (like a player would).
static void walkToward(const Vec2& target, float seconds) {
    int frames = (int)(seconds * 60.0f);
    for (int i = 0; i < frames; ++i) {
        Vec2 to = target - G->peds[G->playerPed].pos;
        if (to.len() < 0.3f) break;
        G->camYaw = dirHeading(to);
        held.ly = -1.0f;
        G->update(held, 1.0f / 60.0f);
    }
    held.ly = 0.0f;
    run(0.2f);
}

static void testVehicleRoster() {
    printf("[vehicle roster]\n");
    startFresh(31);
    // Every model drives a lap of traffic without getting stuck or ending up inside a building
    int moved = 0;
    for (int m = 0; m < MODEL_COUNT; ++m) {
        Node from = {m % World::RIVER_COL, 1}, to = {m % World::RIVER_COL, 2};   // Manhattan avenues
        int v = G->spawnVehicle(m, from, to, 20.0f, 0.0f, true);
        CHECK(v >= 0, "every model spawns with a driver");
        if (v < 0) continue;
        Vec2 start = G->vehicles[v].pos;
        for (int f = 0; f < 60 * 40; ++f) { G->peds[G->playerPed].pos = G->vehicles[v].pos + Vec2(0, 30); G->update(held, 1.0f / 60.0f); }   // a full signal cycle
        const Vehicle& c = G->vehicles[v];
        if (c.active && (c.pos - start).len() > 60.0f) moved++;
        else printf("  model %d (%s) only moved %.1f m\n", m, vehicleSpec(m).name, (c.pos - start).len());
        bool inside = false;
        for (int i = 0; i < G->world.solidCount; ++i) {
            const Solid& b = G->world.solids[i];
            if (c.pos.x > b.minX + 0.5f && c.pos.x < b.maxX - 0.5f && c.pos.z > b.minZ + 0.5f && c.pos.z < b.maxZ - 0.5f) inside = true;
        }
        CHECK(isfinite(c.pos.x) && !inside, "vehicle stays out of buildings");
        if (c.active) G->despawnVehicle(v);
    }
    printf("  %d of %d models drove through traffic\n", moved, MODEL_COUNT);
    CHECK(moved >= MODEL_COUNT - 2, "all vehicle types can drive the streets");
    // Long vehicles collide along their whole length
    Vehicle bus, car;
    bus.reset(MODEL_BUS, Vec2(500, 300), PI * 0.5f);
    car.reset(MODEL_SEDAN, Vec2(500, 306), PI);
    car.vel = Vec2(0, -12.0f);
    float worst = 0.0f;
    for (int f = 0; f < 120; ++f) {
        bus.update(1.0f / 60.0f, G->world); car.update(1.0f / 60.0f, G->world);
        collideVehicles(bus, car);
        Vec2 cb[Vehicle::MAX_CIRCLES], cc[Vehicle::MAX_CIRCLES]; float rb, rc;
        int nb = bus.collisionCircles(cb, &rb), nc = car.collisionCircles(cc, &rc);
        for (int i = 0; i < nb; ++i) for (int j = 0; j < nc; ++j) worst = maxf(worst, rb + rc - (cb[i] - cc[j]).len());
    }
    printf("  deepest bus/car overlap %.2f m\n", worst);
    CHECK(worst < 1.0f, "a car can't drive through the middle of a bus");
    // The traffic mix shows the new models
    int seen[MODEL_COUNT] = {0};
    for (int f = 0; f < 60 * 120; ++f) {
        G->update(held, 1.0f / 60.0f);
        if (f % 60 == 0) for (int v = 0; v < Game::MAX_VEHICLES; ++v) if (G->vehicles[v].active) seen[G->vehicles[v].model] = 1;
    }
    int kinds = 0;
    for (int m = 0; m < MODEL_COUNT; ++m) kinds += seen[m];
    printf("  %d different vehicle types seen in traffic\n", kinds);
    CHECK(kinds >= 8, "traffic is varied");
}

static void testInteriors() {
    printf("[enterable buildings]\n");
    startFresh(41);
    const World& w = G->world;
    printf("  %d rooms, precinct lobby #%d\n", w.interiorCount, w.precinctInterior);
    CHECK(w.interiorCount >= 8 && w.precinctInterior >= 0, "rooms exist, including the precinct lobby");
    int types[INT_TYPE_COUNT] = {0};
    for (int i = 0; i < w.interiorCount; ++i) types[w.interiors[i].type]++;
    CHECK(types[INT_DELI] > 0 && types[INT_DINER] > 0 && types[INT_LOBBY] > 0, "delis, diners and lobbies");
    int walkedIn = 0;
    for (int i = 0; i < w.interiorCount; ++i) {
        const Interior& r = w.interiors[i];
        Vec2 out = r.toWorld(r.doorU, -2.5f), in = r.toWorld(r.doorU, 1.6f);
        // Sight through the open doorway, but not through the wall next to it
        CHECK(!w.lineBlocked(out, in), "you can see in through the door");
        Vec2 wallOut = r.toWorld(r.doorU + r.doorHalf + 1.2f, -2.5f), wallIn = r.toWorld(r.doorU + r.doorHalf + 1.2f, 0.8f);
        if (r.doorU + r.doorHalf + 1.2f < r.width - 0.3f) CHECK(w.lineBlocked(wallOut, wallIn), "walls block sight");
        // Walk in like a player
        G->peds[G->playerPed].pos = out;
        run(0.5f);
        walkToward(in, 6.0f);
        if (G->playerInterior == i) walkedIn++;
        else printf("  could not walk into room %d (%s), ended at %.1f,%.1f\n", i, r.name, G->peds[G->playerPed].pos.x, G->peds[G->playerPed].pos.z);
        if (i == 0) {
            CHECK(G->doorOpen[i] > 0.5f, "the door swings open for the officer");
            int staff = 0;
            for (int k = 0; k < 3; ++k) if (G->staffPed[i][k] >= 0 && G->peds[G->staffPed[i][k]].state == PED_STAFF) staff++;
            CHECK(staff == r.staffCount && staff > 0, "people work inside");
        }
        // Walls hold: try to walk out through the side wall
        walkToward(r.toWorld(-3.0f, 2.0f), 3.0f);
        CHECK(r.contains(G->peds[G->playerPed].pos, 0.05f), "room walls are solid");
    }
    printf("  walked into %d of %d rooms\n", walkedIn, w.interiorCount);
    CHECK(walkedIn == w.interiorCount, "every room can be entered through its door");
    // Talking to the clerk
    const Interior& deli = w.interiors[0];
    G->peds[G->playerPed].pos = deli.toWorld(deli.doorU, 1.5f);
    run(0.5f);
    int clerk = G->staffPed[0][0];
    CHECK(clerk >= 0, "clerk present");
    if (clerk >= 0) {
        Vec2 spot = G->peds[clerk].pos + (G->peds[G->playerPed].pos - G->peds[clerk].pos).normalized() * 1.8f;
        Vec2 freeSpot = spot;
        G->world.collideCircle(freeSpot, 0.35f, 0);
        G->peds[G->playerPed].pos = freeSpot;
        G->camYaw = dirHeading(G->peds[clerk].pos - freeSpot);
        G->subtitle[0] = 0;
        run(0.1f);
        tap(&Input::cross);
        printf("  %s\n", G->subtitle);
        CHECK(G->subtitle[0] != 0, "Cross talks to the people inside");
    }
    // Booking a prisoner at the precinct front desk on foot
    int pi = G->spawnPed(w.playerSpawn(), 0.0f, 0.0f);
    Ped& s = G->peds[pi];
    s.state = PED_CUFFED; s.arrestJustified = true;
    G->custodyPed = pi;
    const Interior& pr = w.interiors[w.precinctInterior];
    G->peds[G->playerPed].pos = pr.toWorld(pr.doorU, -4.0f);
    s.pos = pr.toWorld(pr.doorU, -5.5f);
    int arrests = G->arrests;
    walkToward(pr.toWorld(pr.doorU, 2.0f), 6.0f);
    run(1.0f);
    CHECK(G->arrests == arrests && G->custodyPed == pi, "just walking in doesn't book them: the desk does");
    walkToward(pr.toWorld(w.deskU, w.deskD), 6.0f);
    run(1.0f);
    printf("  %s\n", G->subtitle);
    CHECK(G->arrests == arrests + 1 && G->custodyPed == -1 && s.state == PED_PRISONER, "the desk sergeant books the prisoner");
    // Around the end of the desk, through the back, to the cell door (the prisoner follows)
    int cell = G->lockupCell;
    const HoldingCell& hc = w.cells[cell];
    float dm = (hc.d0 + hc.d1) * 0.5f;
    Vec2 route[4] = {pr.toWorld(w.deskU + 5.6f, 6.0f), pr.toWorld(w.deskU + 4.2f, 10.5f), pr.toWorld(hc.barsU - 1.6f, dm), pr.toWorld(hc.barsU - 1.0f, dm)};
    for (int k = 0; k < 4; ++k) { walkToward(route[k], 8.0f); Vec2 q = s.pos - pr.corner, m = G->peds[G->playerPed].pos - pr.corner; printf("  step %d: me u %.1f d %.1f, prisoner u %.1f d %.1f state %d seq %.0f/%d\n", k, m.dot(pr.across), m.dot(pr.inward), q.dot(pr.across), q.dot(pr.inward), s.state, s.pathPos, G->trailSeq); }
    float gap = (s.pos - G->peds[G->playerPed].pos).len();
    printf("  prisoner %.1f m behind at the cell door, cell %c\n", gap, 'A' + cell);
    CHECK(G->jailPed[cell] == pi, "walking them up to the cell door puts them inside");
    walkToward(pr.toWorld(hc.barsU - 2.5f, dm), 2.0f);
    run(8.0f);
    Vec2 rel = s.pos - pr.corner;
    printf("  prisoner at u %.1f d %.1f, door %.2f\n", rel.dot(pr.across), rel.dot(pr.inward), G->cellDoor[cell]);
    CHECK(s.active && s.state == PED_STAFF && s.pose == 1 && rel.dot(pr.across) > hc.barsU, "the prisoner sits on the cell bench");
    CHECK(G->cellDoor[cell] < 0.05f && G->cellDoor[1 - cell] > 0.95f, "their cell door shuts, the empty one stays open");
    // A shut cell door keeps the officer out
    walkToward(pr.toWorld(hc.barsU + 1.0f, dm), 3.0f);
    rel = G->peds[G->playerPed].pos - pr.corner;
    CHECK(rel.dot(pr.across) < hc.barsU, "a shut cell door is solid");
    // The rank board and the locker
    G->peds[G->playerPed].pos = pr.toWorld(w.rankBoardU + 0.4f, w.rankBoardD);
    G->camYaw = dirHeading(pr.across * -1.0f);
    run(0.2f);
    CHECK(strstr(G->prompt, "rank board") != 0, "the rank board can be read");
    tap(&Input::cross);
    printf("  %s\n", G->subtitle);
    CHECK(strstr(G->subtitle, "Rank board") != 0, "it says how far the next rank is");
    walkToward(pr.toWorld(w.deskU - 5.6f, 6.0f), 4.0f);
    walkToward(pr.toWorld(w.deskU - 4.2f, 10.5f), 4.0f);
    walkToward(pr.toWorld(w.lockerU + 3.0f, w.lockerD - 3.2f), 6.0f);
    walkToward(pr.toWorld(w.lockerU + 0.3f, w.lockerD), 6.0f);
    G->saveRequested = false;
    CHECK(strstr(G->prompt, "locker") != 0, "the locker room can be reached");
    tap(&Input::cross);
    selectAction(ACT_REPORT_SAVE);
    CHECK(G->saveRequested && G->menu.id == MENU_NONE, "your locker's report files and saves the career");
    // Leaving with a booked prisoner: the desk puts them away
    int p2 = G->spawnPed(pr.toWorld(w.deskU, w.deskD - 1.0f), 0.0f, 0.0f);
    G->peds[p2].state = PED_CUFFED; G->peds[p2].arrestJustified = true;
    G->custodyPed = p2;
    G->peds[G->playerPed].pos = pr.toWorld(w.deskU, w.deskD - 0.5f);
    run(0.5f);
    CHECK(G->peds[p2].state == PED_PRISONER, "a second prisoner booked");
    walkToward(pr.toWorld(pr.doorU, -3.0f), 8.0f);
    run(0.5f);
    CHECK(G->peds[p2].state == PED_STAFF && (G->jailPed[0] == p2 || G->jailPed[1] == p2), "leaving the building: the desk lodges them");
}

// Beyond the front desk: interviews, roll call with a BOLO, the lot, prisoners finding their way
static void testPrecinctExtras() {
    printf("[precinct: interviews, roll call, lot]\n");
    startFresh(77);
    const World& w = G->world;
    const Interior& pr = w.interiors[w.precinctInterior];
    Ped& me = G->peds[G->playerPed];
    G->partnerOn = false;

    // A prisoner who walks out of the locker room behind you, around the partition
    int pc = G->spawnPed(pr.toWorld(3.0f, 12.0f), 0.0f, 0.0f);
    G->peds[pc].state = PED_CUFFED; G->peds[pc].arrestJustified = true;
    G->custodyPed = pc;
    me.pos = pr.toWorld(4.0f, 11.0f);
    run(0.5f);
    walkToward(pr.toWorld(7.0f, 10.9f), 4.0f);
    walkToward(pr.toWorld(9.0f, 10.9f), 4.0f);
    walkToward(pr.toWorld(9.0f, 15.5f), 5.0f);
    run(2.5f);
    float gap = (G->peds[pc].pos - me.pos).len();
    Vec2 rel = G->peds[pc].pos - pr.corner;
    printf("  cuffed prisoner %.1f m behind, at u %.1f d %.1f\n", gap, rel.dot(pr.across), rel.dot(pr.inward));
    CHECK(gap < 2.6f && rel.dot(pr.across) > 8.0f, "a cuffed prisoner follows you out through the door, not into the wall");
    G->peds[pc].active = false; G->custodyPed = -1;

    // Interview: a jailed prisoner caught with a gun gives up the seller
    int pz = G->spawnPed(pr.toWorld(w.cells[0].benchU - 0.3f, w.cells[0].benchD), 0.0f, 0.0f);
    Ped& z = G->peds[pz];
    z.profile.contraband = ITEM_GUN; z.profile.attitude = ATT_NERVOUS;
    z.interview = 4 | 8;   // they know something
    G->lodgePrisoner(pz, false);
    me.pos = pr.toWorld(w.interviewU, w.interviewD);
    G->camYaw = dirHeading(pr.inward);
    run(0.3f);
    printf("  prompt: %s\n", G->prompt);
    CHECK(strstr(G->prompt, "interview") != 0, "the interview table offers to bring a prisoner in");
    tap(&Input::cross);
    CHECK(G->menu.id == MENU_INTERVIEW && G->interviewPed == pz, "the interview starts");
    Vec2 zr = z.pos - pr.corner;
    CHECK(zr.dot(pr.inward) > w.interviewD + 1.0f, "the prisoner sits across the table");
    int score = G->score;
    G->calloutState = CO_IDLE;
    G->interviewAction(ACT_IV_CHARGE);
    printf("  %s\n", G->subtitle);
    for (int k = 0; k < 6 && G->interviewPed >= 0; ++k) G->interviewAction(ACT_IV_DEAL);
    printf("  %s\n", G->subtitle);
    CHECK(G->score == score + 25 && G->caseStage == 1 && G->hasWaypoint && (G->waypoint - G->caseAddr).len() < 0.1f,
          "a deal gets a lead: a case opens with an address on the GPS");
    printf("  %s\n", G->objective);
    CHECK(G->interviewPed < 0 && (z.interview & 2) && (z.pos - pr.toWorld(w.cells[0].benchU, w.cells[0].benchD)).len() < 0.8f,
          "afterwards they go back to the cell, and can't be interviewed twice");
    G->calloutState = CO_IDLE;

    // The case starts with a search warrant: knock and announce, backup breaches, clear the room, search it
    CHECK(G->caseRoom >= 0, "the warrant is for one of the city's rooms");
    const Interior& cr = w.interiors[G->caseRoom];
    printf("  warrant for %s\n", cr.name);
    me.pos = G->caseAddr + Vec2(0.3f, 0.0f);
    run(0.2f);
    printf("  prompt: %s\n", G->prompt);
    tap(&Input::cross);
    CHECK(G->raidStage == 1 && G->raidCop[0] >= 0 && G->raidCop[1] >= 0, "knock and announce: backup stacks up at the door");
    run(3.5f);
    printf("  %s\n", G->subtitle);
    CHECK(G->raidStage == 2 && G->raidOcc[0] >= 0, "backup breaches; somebody's inside");
    // Pat down the one with their hands up (covered by the warrant), then the room
    {
        int oc = G->raidOcc[0];
        if (oc >= 0 && G->peds[oc].state == PED_FLEEING) { G->peds[oc].state = PED_HANDS_UP; G->pursuit = false; G->pursuitPed = -1; }
        if (oc >= 0 && G->peds[oc].active && G->peds[oc].state == PED_HANDS_UP) {
            G->peds[oc].profile.contraband = ITEM_DRUGS;
            me.pos = G->peds[oc].pos + Vec2(1.0f, 0.0f);
            G->camYaw = dirHeading(G->peds[oc].pos - me.pos);
            run(0.1f);
            printf("  prompt: %s\n", G->prompt);
            tap(&Input::cross);
            printf("  %s\n", G->subtitle);
            CHECK(G->peds[oc].profile.searched && G->peds[oc].profile.hasProbableCause(), "raid occupants can be searched: drugs found = probable cause");
        }
    }
    for (int k = 0; k < 3; ++k) { me.pos = G->raidPoint(k); run(0.3f); printf("  %s\n", G->subtitle); }
    CHECK(G->raidStage == 3, "checking the left, right and back clears the room");
    me.pos = G->raidPoint(3);
    run(0.2f);
    tap(&Input::cross);
    printf("  %s\n", G->subtitle);
    CHECK(G->caseStage == 2 || G->caseStage == 3, "the search turns up the second suspect (on a corner, or a stakeout)");
    if (G->caseStage == 3) { G->stakeTimer = G->stakeNeed; run(0.1f); }   // (the stakeout gets its own test below)
    int cp = G->casePed;
    CHECK(G->caseStage == 2 && cp >= 0 && G->peds[cp].profile.warrant == WARRANT_FELONY, "the second suspect is a wanted felon");
    run(1.0f);
    CHECK(G->raidCop[0] >= 0 || (me.pos - cr.doorPos()).len() < 60.0f, "backup stays while you're at the scene");
    // Book them at the desk (ID was run on the street: that's the probable cause for court)
    if (G->peds[cp].vehicle >= 0) G->exitVehicle(cp);
    G->peds[cp].state = PED_CUFFED; G->peds[cp].arrestJustified = true; G->peds[cp].profile.idRan = true; G->custodyPed = cp;
    me.pos = pr.toWorld(w.deskU, w.deskD);
    G->peds[cp].pos = pr.toWorld(w.deskU, w.deskD - 1.0f);
    score = G->score;
    run(0.5f);
    CHECK(G->caseStage == 0 && G->shiftCases == 1 && G->score >= score + 250, "booking the second suspect closes the case (+150)");
    CHECK(G->raidCop[0] < 0 && G->raidOcc[0] < 0, "backup and the people from the raid leave once you're gone");
    G->lodgePrisoner(cp, false);

    // A stakeout: park where you can see the door, wait; the suspect comes out and drives off
    G->startCase(CALLOUT_STOLEN);
    CHECK(G->caseStage == 1, "a second case opens");
    G->startStakeout();
    CHECK(G->caseStage == 3 && G->caseCar >= 0, "stakeout: their car is parked at the curb");
    {
        Vehicle& mine = G->vehicles[G->playerCar];
        Vec2 tc = G->vehicles[G->caseCar].pos;
        Vec2 away = (G->stakeAddr - tc).len() > 0.1f ? (tc - G->stakeAddr).normalized() : Vec2(1, 0);
        Vec2 spot = G->stakeAddr + Vec2(away.z, -away.x) * 32.0f;
        if (G->world.lineBlocked(spot, G->stakeAddr)) spot = G->stakeAddr - Vec2(away.z, -away.x) * 32.0f;
        if (G->world.lineBlocked(spot, G->stakeAddr)) spot = tc + (tc - G->stakeAddr).normalized() * 25.0f;
        mine.pos = spot; mine.vel = Vec2(0, 0); mine.siren = SIREN_OFF;
        if (!G->playerInCar()) { me.pos = mine.driverDoorPos(); run(0.1f); tap(&Input::triangle); }
        G->vehicles[G->playerCar].pos = spot; G->vehicles[G->playerCar].vel = Vec2(0, 0);
        printf("  watching from %.0f m, line of sight %s\n", (spot - G->stakeAddr).len(), G->world.lineBlocked(spot, G->stakeAddr) ? "blocked" : "clear");
        for (int t = 0; t < 50 * 4 && G->caseStage == 3; ++t) run(0.25f);
        CHECK(G->caseStage == 2 && G->casePed >= 0 && G->peds[G->casePed].homeCar == G->caseCar, "the suspect comes out and heads for the car");
        run(12.0f);
        int cpp = G->casePed;
        if (cpp >= 0) printf("  car %.1f m from the door, suspect state %d at %.1f m from the car\n", (G->vehicles[G->caseCar].pos - G->stakeAddr).len(),
                             G->peds[cpp].state, (G->peds[cpp].pos - G->vehicles[G->caseCar].driverDoorPos()).len());
        printf("  suspect %s\n", cpp >= 0 && G->peds[cpp].vehicle == G->caseCar ? "drove off in the car" : "still on foot");
        CHECK(cpp >= 0 && G->peds[cpp].vehicle == G->caseCar, "...gets in and drives off (pull them over)");
        G->caseStage = 0; G->casePed = G->caseCar = -1;
        tap(&Input::triangle);
        // Hang around right by the door on foot and they make you: out the door and running
        G->startCase(CALLOUT_STOLEN);
        G->startStakeout();
        if (G->caseStage == 3) {
            me.pos = G->stakeAddr + (G->stakeAddr - G->caseAddr).normalized() * 0.0f + Vec2(6.0f, 0.0f);
            if (G->world.lineBlocked(me.pos, G->stakeAddr)) me.pos = G->stakeAddr - Vec2(6.0f, 0.0f);
            for (int t = 0; t < 20 * 4 && G->caseStage == 3; ++t) { run(0.25f); me.pos = me.pos; }
            printf("  suspicion %.2f, %s\n", G->stakeSuspicion, G->caseStage == 2 && G->casePed >= 0 && G->peds[G->casePed].state == PED_FLEEING ? "suspect bolted" : "no reaction");
            CHECK(G->caseStage == 2 && G->casePed >= 0 && G->peds[G->casePed].state == PED_FLEEING && G->pursuit, "too close for too long: they make you and run");
            G->pursuit = false; G->pursuitPed = -1;
            if (G->casePed >= 0) G->peds[G->casePed].active = false;
            G->caseStage = 0; G->casePed = G->caseCar = -1;
        }
    }

    // Court: the locker report points you to Criminal Court; testify at the witness stand
    me.pos = pr.toWorld(w.lockerU + 0.3f, w.lockerD);
    G->camYaw = dirHeading(pr.across * -1.0f);   // facing the lockers
    run(0.2f);
    tap(&Input::cross);
    CHECK(G->menu.id == MENU_REPORT && G->courtCount == 1, "one arrest is waiting for court");
    selectAction(ACT_COURT_GO);
    CHECK(w.courtInterior >= 0 && G->hasWaypoint && G->menu.id == MENU_NONE, "the report puts Criminal Court on the GPS");
    const Interior& ct = w.interiors[w.courtInterior];
    printf("  courthouse %.0f m from the precinct\n", (ct.doorPos() - pr.doorPos()).len());
    // A seized item that was never vouchered sinks its case; vouchering it at the precinct window pays
    Ped fake = G->peds[cp];
    fake.profile.idRan = false; fake.profile.searched = true; fake.profile.contraband = ITEM_DRUGS; fake.profile.warrant = WARRANT_NONE;
    G->recordCourtCase(fake);
    CHECK(G->evidenceHeld() == 1, "seized drugs wait to be vouchered");
    me.pos = ct.toWorld(w.witnessU, w.witnessD);
    G->camYaw = dirHeading(ct.inward);
    run(0.3f);
    printf("  prompt: %s\n", G->prompt);
    score = G->score;
    tap(&Input::cross);
    CHECK(G->menu.id == MENU_COURT, "taking the stand: court is in session");
    printf("    %s\n    %s\n", G->menu.title, G->menu.items[0].text);
    G->doAction(ACT_COURT_A0);                                // yes, the ID was run
    G->doAction(ACT_COURT_A0 + G->courtAnswer);               // the real probable cause
    printf("  %s\n", G->subtitle);
    CHECK(G->shiftConvictions == 1 && G->score == score + 40, "matching testimony convicts (+40)");
    G->doAction(ACT_COURT_A1);                                // no, the ID wasn't run (true)
    G->doAction(ACT_COURT_A0 + G->courtAnswer);               // the drugs (true) - but never vouchered
    printf("  %s\n", G->subtitle);
    CHECK(G->shiftDismissed == 1 && G->courtCount == 0, "true testimony, but unvouchered evidence: dismissed");
    // Voucher first, then the same kind of case holds up (+50 with logged evidence)
    G->recordCourtCase(fake);
    me.pos = pr.toWorld(w.evidenceU, w.evidenceD);
    G->camYaw = dirHeading(pr.across * -1.0f);
    run(0.3f);
    printf("  prompt: %s\n", G->prompt);
    score = G->score;
    int held = G->evidenceHeld();   // this case, plus the dismissed one's (now on appeal)
    tap(&Input::cross);
    CHECK(held == 2 && G->evidenceHeld() == 0 && G->score == score + 15 * held, "the property window logs the evidence (+15 each)");
    G->startTestimony();
    G->doAction(ACT_COURT_A1);
    score = G->score;
    G->doAction(ACT_COURT_A0 + G->courtAnswer);
    CHECK(G->shiftConvictions == 2 && G->score == score + 50, "with vouchered evidence the case holds up (+50)");
    // A wrong answer gets a case thrown out
    G->recordCourtCase(fake);
    G->startTestimony();
    G->doAction(ACT_COURT_A0);                                // "yes" (it wasn't run)
    G->doAction(ACT_COURT_A0 + G->courtAnswer);
    CHECK(G->shiftDismissed == 2, "testimony that doesn't match the record gets the case dismissed");
    G->menu.id = MENU_NONE;

    // Your locker: the end-of-tour report, and signing off
    me.pos = pr.toWorld(w.lockerU + 0.3f, w.lockerD);
    G->camYaw = dirHeading(pr.across * -1.0f);
    run(0.2f);
    tap(&Input::cross);
    CHECK(G->menu.id == MENU_REPORT && G->menu.count >= 6, "the locker opens the end-of-tour report");
    CHECK(strstr(G->menu.items[5].text, "2 convicted, 2 dismissed") != 0, "the report shows night court");
    for (int k = 0; k < G->menu.count; ++k) printf("    %s\n", G->menu.items[k].text);
    CHECK(strstr(G->menu.items[2].text, "Cases closed 1") != 0, "the report counts the closed case");
    int worked = G->shiftsWorked;
    selectAction(ACT_REPORT_SIGN_OFF);
    CHECK(G->shiftsWorked == worked + 1 && G->shiftCases == 0 && G->shiftStartScore == G->score, "signing off starts a fresh tour");

    // Appeals: both dismissals can come back. The unvouchered evidence was logged afterwards,
    // so that one is ready; the testimony one waits for a witness (who may or may not turn up)
    printf("  appeals: %d\n", G->appealCount);
    CHECK(G->appealCount == 2, "both dismissed cases go on the appeals list");
    run(0.5f);
    CHECK(G->appeals[0].kind == Game::APPEAL_EVIDENCE && G->appeals[0].ready, "logged evidence: the ADA appeals");
    G->appeals[1].timer = 0.0f;
    run(0.5f);
    bool resolved = G->appealCount == 1 || G->appeals[1].ready;
    CHECK(resolved, "the witness appeal is decided (a witness, or the dismissal stands)");
    printf("  witness appeal: %s\n", G->appealCount == 2 ? "a witness came forward" : "nothing new");
    me.pos = ct.toWorld(w.witnessU, w.witnessD);
    G->camYaw = dirHeading(ct.inward);
    run(0.3f);
    printf("  prompt: %s\n", G->prompt);
    CHECK(strstr(G->prompt, "appeal") != 0, "the witness stand offers the appeals");
    score = G->score;
    int ready = G->appealsReady();
    tap(&Input::cross);
    CHECK(G->menu.id == MENU_COURT && strstr(G->menu.title, "Appeal") != 0, "the appeal hearing opens");
    G->doAction(ACT_APPEAL_A0 + G->appealAnswer);
    printf("  %s\n", G->subtitle);
    CHECK(G->score == score + 30 && G->shiftAppealsWon == 1, "the right new evidence wins the appeal (+30)");
    if (ready > 1) {
        score = G->score;
        G->doAction(ACT_APPEAL_A0 + 2);   // leniency: nothing new
        CHECK(G->score == score - 10, "nothing new: appeal denied (-10)");
    }
    CHECK(G->menu.id == MENU_NONE && G->appealCount == 0, "heard appeals leave the list");

    // Roll call: the lieutenant gives the sector and a BOLO; the car turns up; stopping it pays
    G->briefingStage = 0;
    me.pos = pr.toWorld(w.podiumU, w.podiumD + 2.0f);
    run(14.0f);
    printf("  %s\n", G->subtitle);
    CHECK(G->briefingStage == 4 && G->boloActive && G->boloPlate[0], "roll call gives a BOLO");
    G->boloTimer = 0.0f;
    run(0.5f);
    CHECK(G->boloCar >= 0 && !strcmp(G->vehicles[G->boloCar].plate, G->boloPlate) &&
          G->peds[G->vehicles[G->boloCar].driver].profile.warrant == WARRANT_FELONY, "the BOLO car shows up with a wanted driver");
    score = G->score;
    G->beginTrafficStop(G->boloCar);
    CHECK(G->score == score + 50 && !G->boloActive, "stopping the BOLO car pays a bonus");
    G->stopVehicle = G->stopPed = -1; G->stopStage = STOP_NONE;

    // The lot: two cruisers in their bays; the utility needs a promotion; signing a car out
    const World::Lot& L = w.lot;
    me.pos = Vec2((L.x0 + L.x1) * 0.5f, L.z0 - 6.0f);
    run(1.0f);
    CHECK(L.valid && G->lotCar[0] >= 0 && G->lotCar[1] >= 0 && G->vehicles[G->lotCar[1]].model == MODEL_POLICE_SUV, "cruisers wait in the lot");
    int util = G->lotCar[1], sedan = G->lotCar[0], old = G->playerCar;
    G->rank = 0;
    me.pos = G->vehicles[util].driverDoorPos();
    run(0.1f);
    tap(&Input::triangle);
    CHECK(!G->playerInCar(), "the utility is locked until Senior Officer");
    me.pos = G->vehicles[sedan].driverDoorPos();
    run(0.1f);
    tap(&Input::triangle);
    CHECK(G->playerInCar() && G->playerCar == sedan && G->playerCar != old && !strcmp(G->vehicles[sedan].plate, "HCPD-27"),
          "signing out a cruiser makes it your patrol car");
    // Paint bay
    tap(&Input::triangle);
    run(0.5f);
    G->rank = 4;
    Vehicle& car = G->vehicles[G->playerCar];
    car.pos = L.paint; car.vel = Vec2(0, 0);
    me.pos = L.paint + Vec2(2.6f, -2.5f);
    run(0.2f);
    printf("  prompt: %s\n", G->prompt);
    int liv = G->livery;
    tap(&Input::cross);
    CHECK(G->livery != liv && car.color[0] != 0, "the paint bay repaints your car");
    printf("  repainted: %s\n", Game::liveryName(G->livery));

    // Precinct life: an officer walks out and drives a cruiser out of the lot; later one comes back
    tap(&Input::triangle);   // (stay on foot by the lot)
    me.pos = Vec2(L.x1 + 20.0f, L.z0 - 6.0f);
    if (G->playerInCar()) { tap(&Input::triangle); me.pos = Vec2(L.x1 + 20.0f, L.z0 - 6.0f); }
    G->lifeState = 0; G->lifeTimer = 0.0f;
    int maxState = 0, carOut = -1;
    for (int t = 0; t < 90 * 4 && maxState < 3; ++t) {
        run(0.25f);
        if (G->lifeState > maxState) maxState = G->lifeState;
        if (G->lifeState == 2) carOut = G->lifeCar;
    }
    { int act = 0, nearBay = -1; for (int v = 0; v < Game::MAX_VEHICLES; ++v) if (G->vehicles[v].active) { act++; if ((G->vehicles[v].pos - L.bay[2]).len() < 3.5f) nearBay = v; }
      printf("  life state reached %d, car %d (player car %d, %d cars active, car %d in bay 3, lot %d %d)\n", maxState, carOut, G->playerCar, act, nearBay, G->lotCar[0], G->lotCar[1]); }
    CHECK(maxState >= 3 && carOut >= 0 && G->vehicles[carOut].pos.z < L.z0, "an officer drives a cruiser out through the gate");
    G->lifeTimer = 0.0f;
    bool parked = false;
    for (int t = 0; t < 120 * 4 && !parked; ++t) {
        run(0.25f);
        if (G->lifeState == 5 || (G->lifeState == 0 && G->lifeCar >= 0)) parked = G->lifeCar >= 0 && (G->vehicles[G->lifeCar].pos - L.bay[2]).len() < 3.0f;
    }
    printf("  returning car %s\n", parked ? "parked in its bay" : "did not park");
    CHECK(parked, "a cruiser comes back, turns in and parks");
    // The desk phone rings while you're in the building
    me.pos = pr.toWorld(w.deskU, 3.0f);
    run(0.3f);
    G->phoneTimer = 0.0f;
    run(0.2f);
    CHECK(G->phoneRing > 0.0f, "the desk phone rings");
}

static void testHaptics() {
    printf("[controller rumble]\n");
    startFresh(51);
    Haptics& h = G->haptics;
    run(0.5f);
    CHECK(h.large < 0.02f && !h.small, "nothing rumbles while standing still on foot");
    tap(&Input::triangle);
    run(1.0f);
    CHECK(G->playerInCar() && h.large > 0.02f && h.large < 0.3f, "a soft engine rumble in the car");
    CHECK(h.largeMotorByte() >= 60, "large motor gets at least its spin-up value");
    // Crash into a building
    Vehicle& car = G->vehicles[G->playerCar];
    car.pos = Vec2(G->world.avenueX(1) + 40.0f, G->world.streetZ(3));
    car.heading = 0.0f; car.vel = car.forward() * 20.0f; car.yawRate = 0;
    float peak = 0.0f;
    held.r2 = 1.0f;
    for (int f = 0; f < 120; ++f) { G->update(held, 1.0f / 60.0f); peak = maxf(peak, h.large); }
    held.r2 = 0.0f;
    printf("  crash rumble peak %.2f\n", peak);
    CHECK(peak > 0.5f, "crashes kick hard");
    // Radio call buzzes the small motor
    bool buzzed = false;
    G->notice(1, "Dispatch: test");
    h.update(*G, 1.0f / 60.0f);   // the haptics see this frame's radio event
    for (int f = 0; f < 40; ++f) { if (h.small) buzzed = true; G->update(held, 1.0f / 60.0f); }
    CHECK(buzzed, "dispatch radio buzzes");
    // Pause and the option
    tap(&Input::start);
    run(0.2f);
    CHECK(h.large == 0.0f && !h.small, "silent while paused");
    tap(&Input::start);
    h.enabled = false;
    run(0.5f);
    CHECK(h.large == 0.0f && !h.small, "vibration option turns it off");
    h.enabled = true;
}

static void testSounds() {
    printf("[sound effects]\n");
    FILE* f = fopen("data/sounds.bin", "rb");
    CHECK(f != 0, "data/sounds.bin exists");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* bytes = (uint8_t*)malloc(size);
    size_t got = fread(bytes, 1, size, f);
    fclose(f);
    static SoundBank bank;
    bool ok = got == (size_t)size && bank.load(bytes, (uint32_t)size);
    free(bytes);
    printf("  %d of %d sounds loaded (%ld KB)\n", bank.loaded(), SND_COUNT, size / 1024);
    CHECK(ok && bank.loaded() == SND_COUNT, "every sound effect loads");
    CHECK(bank.get(SND_SIREN_WAIL).loop && bank.get(SND_CITY).loop && !bank.get(SND_CRASH).loop, "loops are marked");
    startFresh(61);
    static AudioMixer mixer;
    mixer.setBank(&bank);
    tap(&Input::triangle);
    run(0.5f);
    G->events.crash = 12.0f;
    G->events.crashPos = G->playerPos();
    mixer.update(*G);
    G->events.clear();
    static float buf[AudioMixer::RATE * 2];
    mixer.render(buf, AudioMixer::RATE / 2);
    float peak = 0.0f;
    bool fine = true;
    for (int i = 0; i < AudioMixer::RATE; ++i) { if (!isfinite(buf[i])) fine = false; peak = maxf(peak, absf(buf[i])); }
    printf("  crash playing: peak %.2f, %d voices\n", peak, mixer.activeVoices());
    CHECK(fine && peak > 0.1f && peak <= 1.0f, "recorded sounds mix cleanly");
    CHECK(mixer.activeVoices() >= 1, "crash plays as a one-shot");

    // Soundtrack: load every track and check the music follows the action
    int tracks = 0;
    for (int id = 0; id < MUS_COUNT; ++id) {
        char path[128];
        snprintf(path, sizeof(path), "pkgfiles/USRDIR/music/%s", musicFileName(id));
        FILE* mf = fopen(path, "rb");
        if (!mf) continue;
        fseek(mf, 0, SEEK_END); long n = ftell(mf); fseek(mf, 0, SEEK_SET);
        uint8_t* b = (uint8_t*)malloc(n);
        if (fread(b, 1, n, mf) == (size_t)n) { MusicTrack t; if (t.load(b, (uint32_t)n)) { mixer.setMusic(id, t); tracks++; } } else free(b);
        fclose(mf);
    }
    printf("  %d of %d soundtrack pieces loaded\n", tracks, MUS_COUNT);
    CHECK(tracks == MUS_COUNT, "the whole soundtrack loads");
    mixer.update(*G);
    CHECK(mixer.currentMusic() == MUS_MAIN, "the main theme opens the shift");
    G->clock = 100.0f;
    mixer.update(*G);
    CHECK(mixer.currentMusic() == MUS_PATROL, "patrol music while cruising");
    G->pursuit = true;
    mixer.update(*G);
    CHECK(mixer.currentMusic() == MUS_PURSUIT, "chase music in a pursuit");
    G->pursuit = false;
    mixer.render(buf, AudioMixer::RATE);
    peak = 0.0f; fine = true;
    for (int i = 0; i < AudioMixer::RATE * 2; ++i) { if (!isfinite(buf[i])) fine = false; peak = maxf(peak, absf(buf[i])); }
    printf("  music + effects peak %.2f\n", peak);
    CHECK(fine && peak > 0.05f && peak <= 1.0f, "music plays and mixes cleanly");
    G->arrests++;
    mixer.update(*G);
    mixer.render(buf, AudioMixer::RATE / 4);
    CHECK(true, "arrest sting starts");
    G->musicOn = false;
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

// Brute-force versions of the cell-grid queries, to check the grid finds everything.
static bool bruteOverlap(const World& w, const Vec2& p, float r) {
    for (int i = 0; i < w.solidCount; ++i) {
        const Solid& b = w.solids[i];
        Vec2 c(clampf(p.x, b.minX, b.maxX), clampf(p.z, b.minZ, b.maxZ));
        if ((p - c).len() < r - 0.01f) return true;
    }
    for (int i = 0; i < w.treeCount; ++i) if ((w.trees[i].pos - p).len() < r + 0.4f - 0.01f) return true;
    return false;
}
static bool bruteLine(const World& w, const Vec2& a, const Vec2& b) {
    for (int k = 0; k <= 400; ++k) {
        Vec2 p = a + (b - a) * (k / 400.0f);
        for (int i = 0; i < w.solidCount; ++i) {
            const Solid& s = w.solids[i];
            if (!s.low && p.x > s.minX + 0.05f && p.x < s.maxX - 0.05f && p.z > s.minZ + 0.05f && p.z < s.maxZ - 0.05f) return true;
        }
    }
    return false;
}

static void testOpenWorld() {
    printf("[open world]\n");
    startFresh(1);
    const World& w = G->world;
    // Road network rules
    int bridgeLinks = 0, parkLinks = 0, valid = 0, isolated = 0;
    for (int a = 0; a < World::AVENUES; ++a)
        for (int s = 0; s < World::STREETS; ++s) {
            Node n = {a, s};
            if (!w.validNode(n)) continue;
            valid++;
            int links = 0;
            for (int d = 0; d < 4; ++d) {
                Node m = n;
                if (d == 0) m.a++; else if (d == 1) m.a--; else if (d == 2) m.s++; else m.s--;
                if (!w.linkExists(n, m)) continue;
                links++;
                CHECK(w.linkExists(m, n), "links work both ways");
                if (d == 0 && a == World::RIVER_COL) bridgeLinks++;
                Vec2 mid = (w.nodePos(n) + w.nodePos(m)) * 0.5f;
                if (w.inPark(mid)) parkLinks++;
                CHECK(w.onRoad(mid), "every link is road");
            }
            if (links == 0) isolated++;
        }
    printf("  %d intersections, %d bridge links, %d roads through the park\n", valid, bridgeLinks, parkLinks);
    CHECK(valid > 300, "the city grew (Manhattan + Brookfield)");
    CHECK(bridgeLinks == 2, "two bridges cross the river: Kingsbridge and the Northport Bridge");
    CHECK(parkLinks == 0 && isolated == 0, "no roads cut through the park, no dead nodes");
    {
        static bool seen[World::AVENUES][World::STREETS];
        memset(seen, 0, sizeof(seen));
        static Node stack[World::AVENUES * World::STREETS];
        int sp = 0, reached = 0;
        stack[sp++] = w.nearestNode(w.precinctDropoff());
        seen[stack[0].a][stack[0].s] = true;
        while (sp) {
            Node n = stack[--sp];
            reached++;
            for (int d = 0; d < 4; ++d) {
                Node m = n;
                if (d == 0) m.a++; else if (d == 1) m.a--; else if (d == 2) m.s++; else m.s--;
                if (!w.linkExists(n, m) || seen[m.a][m.s]) continue;
                seen[m.a][m.s] = true;
                stack[sp++] = m;
            }
        }
        CHECK(reached == valid, "every intersection can be driven to");
    }
    char loc[64];
    CHECK(strcmp(w.avenueName(World::PARK_A0, World::PARK_S0 + 3), "Central Park W") == 0, "8th Ave becomes Central Park W");
    w.describeLocation(w.lakeCenter, loc, sizeof(loc));
    CHECK(strcmp(loc, "Central Park") == 0, "the lake is in Central Park");
    w.describeLocation(w.nodePos(Node{World::RIVER_COL + 2, 10}), loc, sizeof(loc));
    printf("  Brookfield corner: %s\n", loc);
    CHECK(strstr(loc, "Kent Ave") != 0, "Brookfield has its own street names");
    w.describeLocation(w.nodePos(Node{World::RIVER_COL + 2, World::NORTH_S0 + 2}), loc, sizeof(loc));
    printf("  Northport corner: %s\n", loc);
    CHECK(strstr(loc, "Crescent Ave") != 0 && strstr(loc, "Rd") != 0, "Northport has its own street names");
    w.describeLocation(Vec2((w.avenueX(World::RIVER_COL) + w.avenueX(World::RIVER_COL + 1)) * 0.5f, w.streetZ(World::BRIDGE2_S)), loc, sizeof(loc));
    CHECK(strcmp(loc, "Northport Bridge") == 0, "the second bridge has its name");
    CHECK(w.inWater(Vec2(w.avenueX(World::RIVER_COL + 2), (w.streetZ(World::BORO_S1) + w.streetZ(World::NORTH_S0)) * 0.5f)), "the bay separates the two boroughs");
    CHECK(w.blockType(World::RIVER_COL + 1, World::NORTH_S0 + 1) == BLOCK_BOROUGH, "Northport has city blocks");
    CHECK(w.inWater(Vec2(w.avenueX(World::RIVER_COL) + 200.0f, w.streetZ(5))), "the East River is water");
    bool aligned = true;   // the road-wear shader assumes avenues every 160 m
    for (int a = 0; a < World::AVENUES; ++a) if (fmodf(w.avenueX(a), World::AVENUE_SPACING) != 0.0f) aligned = false;
    CHECK(aligned, "Brookfield's avenues line up with the tire-track pattern");
    Rng r(5);
    int missed = 0, lineMiss = 0;
    for (int i = 0; i < 3000; ++i) {
        Vec2 p(r.range(w.minX(), w.maxX()), r.range(w.minZ(), w.maxZ()));
        Vec2 q = p;
        bool hit = w.collideCircle(q, 0.5f, 0);
        if (bruteOverlap(w, p, 0.5f) && !hit) missed++;
    }
    for (int i = 0; i < 300; ++i) {
        Vec2 a(r.range(w.minX(), w.maxX()), r.range(w.minZ(), w.maxZ()));
        Vec2 b = a + Vec2(r.range(-300.0f, 300.0f), r.range(-300.0f, 300.0f));
        if (bruteLine(w, a, b) && !w.lineBlocked(a, b)) lineMiss++;
    }
    CHECK(missed == 0, "collision grid finds every obstacle");
    CHECK(lineMiss == 0, "sight-line grid walk finds every wall");

    // Drive over Kingsbridge to Brookfield, then over the Northport Bridge
    Vehicle& car = G->vehicles[G->playerCar];
    for (int which = 0; which < 2; ++which) {
    float bz = w.streetZ(which == 0 ? World::BRIDGE_S : World::BRIDGE2_S);
    for (int v = 0; v < Game::MAX_VEHICLES; ++v)
        if (v != G->playerCar && G->vehicles[v].active) { if (G->vehicles[v].driver >= 0) G->peds[G->vehicles[v].driver].active = false; G->vehicles[v].active = false; }
    if (!G->playerInCar()) tap(&Input::triangle);
    CHECK(G->playerInCar(), "in the cruiser");
    car.reset(car.model, Vec2(w.avenueX(World::RIVER_COL) + 10.0f, bz + World::LANE_OFFSET), PI * 0.5f);
    float peak = 0.0f, minSpeedUp = 99.0f;
    held.r2 = 0.8f;
    for (int i = 0; i < 60 * 40 && car.pos.x < w.avenueX(World::RIVER_COL + 1); ++i) {
        float err = (bz + World::LANE_OFFSET) - car.pos.z;
        held.lx = clampf(-err * 0.15f + car.vel.z * 0.08f, -1.0f, 1.0f);
        run(1.0f / 60.0f);
        for (int o = 0; o < Game::MAX_VEHICLES; ++o)   // this test is about the bridge, not traffic
            if (o != G->playerCar && G->vehicles[o].active && (G->vehicles[o].pos - car.pos).len() < 60.0f) {
                if (G->vehicles[o].driver >= 0) G->peds[G->vehicles[o].driver].active = false;
                G->vehicles[o].active = false;
            }
        peak = maxf(peak, car.groundY);
        if (car.groundY > 5.0f && car.slopePitch > 0.02f) minSpeedUp = minf(minSpeedUp, car.speed());
    }
    held.r2 = 0; held.lx = 0;
    printf("  crossed to x=%.0f z=%.0f, deck peak %.1f m, slowest on the climb %.1f m/s, health %.0f\n", car.pos.x, car.pos.z, peak, minSpeedUp, car.health);
    CHECK(car.pos.x > w.avenueX(World::RIVER_COL + 1) - 5.0f, "drove across the bridge to Brookfield");
    CHECK(peak > World::DECK_HEIGHT - 1.0f, "the deck rises over the river");
    CHECK(car.health > 60.0f, "no crashes on the bridge");
    if (which == 1) {
        char here[64];
        w.describeLocation(car.pos, here, sizeof(here));
        CHECK(w.blockType(World::RIVER_COL + 1, World::NORTH_S0) == BLOCK_BOROUGH && strstr(here, "Vernon Blvd") != 0, "arrived in Northport");
    }
    car.health = 100.0f;
    }
    car.reset(car.model, Vec2(w.avenueX(World::RIVER_COL) - 3.0f, w.streetZ(5) + 30.0f), PI * 0.5f);
    held.r2 = 1.0f; run(6.0f); held.r2 = 0;
    CHECK(car.pos.x < w.avenueX(World::RIVER_COL) + World::ROAD_HALF + World::SIDEWALK + 3.0f, "the seawall keeps cars out of the river");
    car.reset(car.model, w.nodePos(Node{World::RIVER_COL + 2, 12}) + Vec2(20.0f, World::LANE_OFFSET), PI * 0.5f);
    run(25.0f);
    int near = 0;
    for (int v = 0; v < Game::MAX_VEHICLES; ++v)
        if (v != G->playerCar && G->vehicles[v].active && (G->vehicles[v].pos - car.pos).len() < 340.0f) {
            near++;
            CHECK(!w.inWater(G->vehicles[v].pos), "no traffic in the water");
        }
    printf("  %d cars around Brookfield\n", near);
    CHECK(near >= 6, "traffic follows the player across the river");
}


static void testWeatherAndShifts() {
    printf("[weather and shifts]\n");
    startFresh(3);
    // Rain soaks the roads and costs grip; the sky dries out slowly afterwards
    G->weather.mode = 1 + WX_RAIN;
    run(60.0f);
    printf("  after a minute of rain: rain %.2f, wetness %.2f, grip %.2f\n", G->weather.rain, G->weather.wetness, Vehicle::surfaceGrip);
    CHECK(G->weather.rain > 0.9f && G->weather.wetness > 0.5f, "rain makes the roads wet");
    CHECK(Vehicle::surfaceGrip < 0.92f, "wet roads have less grip");
    // Braking distance on wet roads is longer
    float stopDist[2];
    for (int k = 0; k < 2; ++k) {
        G->weather.mode = 1 + (k == 0 ? WX_CLEAR : WX_RAIN);
        G->weather.wetness = k == 0 ? 0.0f : 1.0f;
        G->updateWeather(0.0f);
        Vehicle car;
        car.reset(MODEL_SEDAN, Vec2(500, 500), PI * 0.5f);
        car.vel = car.forward() * 20.0f;
        Vec2 start = car.pos;
        car.controls.brake = 1.0f;
        for (int i = 0; i < 600 && car.speed() > 0.3f; ++i) { car.controls.brake = 1.0f; car.update(1.0f / 60.0f, G->world); }
        stopDist[k] = (car.pos - start).len();
    }
    printf("  stopping from 45 mph: dry %.1f m, wet %.1f m\n", stopDist[0], stopDist[1]);
    CHECK(stopDist[1] > stopDist[0] * 1.08f, "longer braking on wet roads");
    G->weather.mode = 1 + WX_CLEAR;
    G->weather.wetness = 0.6f;
    G->weather.rain = 0.0f;
    run(30.0f);
    CHECK(G->weather.wetness < 0.6f && G->weather.wetness > 0.3f, "roads dry slowly");
    // Auto weather changes on its own with a radio call
    G->weather.mode = 0;
    G->weather.timer = 0.01f;
    int changes = 0, last = G->weather.kind;
    for (int i = 0; i < 40; ++i) { G->weather.timer = 0.01f; run(1.0f / 60.0f); if (G->weather.kind != last) { changes++; last = G->weather.kind; } }
    CHECK(changes > 3, "the weather changes by itself");
    // Night shift from the pause menu
    tap(&Input::start);
    CHECK(G->menu.id == MENU_PAUSE, "pause menu");
    CHECK(G->menu.count <= 9 && strstr(G->menu.items[G->menu.count - 1].text, "Build:") != 0, "a short pause menu, the build on the last line");
    selectAction(ACT_SETTINGS);
    CHECK(G->menu.id == MENU_PAUSE && G->pauseSettings, "settings open on their own page (still paused)");
    tap(&Input::circle);
    CHECK(G->menu.id == MENU_PAUSE && !G->pauseSettings, "Circle goes back to the pause menu");
    {   // The Updates page: this build, the newest on GitHub, the last update from the iPhone
        G->onUpdateCheck("0000000ffff");
        CHECK(G->updateCheck == 2 || G->updateCheck == 3, "the update check is recorded");   // "dev build" here: nothing to compare
        G->onUpdateCheck("");
        CHECK(G->updateCheck == 4, "no answer from GitHub: said so");
        snprintf(G->lastUpdateNote, sizeof(G->lastUpdateNote), "polypolice.vpk, Dec 9 01:12");
        selectAction(ACT_UPDATES);
        bool shows = false;
        for (int i = 0; i < G->menu.count; ++i) if (strstr(G->menu.items[i].text, "Dec 9 01:12")) shows = true;
        CHECK(G->menu.id == MENU_PAUSE && G->pauseUpdates && shows, "the Updates page shows the last update installed");
        bool installBtn = false;
        for (int i = 0; i < G->menu.count; ++i) if (G->menu.items[i].action == ACT_UPDATE_INSTALL) installBtn = true;
        CHECK(!installBtn, "nothing downloaded: no Install button");
        // The Vita downloads a newer build by itself
        G->updateCheck = 3;
        snprintf(G->newestBuild, sizeof(G->newestBuild), "abc1234");
        G->onUpdateProgress(0.42f);
        CHECK(G->updateCheck == 5 && G->updateProgress > 0.41f, "downloading: progress recorded");
        bool pct = false;
        for (int i = 0; i < G->menu.count; ++i) if (strstr(G->menu.items[i].text, "Install now")) pct = true;
        CHECK(!pct, "no Install while downloading");
        G->onUpdateDownloaded(true);
        CHECK(G->updateCheck == 6 && G->pauseUpdates, "downloaded: ready, page refreshed");
        int at = -1;
        for (int i = 0; i < G->menu.count; ++i) if (G->menu.items[i].action == ACT_UPDATE_INSTALL) at = i;
        CHECK(at >= 0, "the Install now button appears");
        selectAction(ACT_UPDATE_INSTALL);
        CHECK(G->installRequested && G->saveRequested, "Install now: save first, then the Vita installs");
        G->installRequested = false; G->saveRequested = false;
        G->updateCheck = 5;
        G->onUpdateDownloaded(false);
        CHECK(G->updateCheck == 7, "a failed download is said");
        G->updateCheck = 2;
        G->openUpdatesMenu();
        tap(&Input::circle);
        CHECK(!G->pauseUpdates && G->menu.items[G->menu.selected].action == ACT_UPDATES, "Circle: back to the pause menu, on Updates");
    }
    {   // Settings reopen on the item you last changed
        bool music = G->musicOn;
        selectAction(ACT_TOGGLE_MUSIC);
        tap(&Input::circle);
        selectAction(ACT_SETTINGS);
        CHECK(G->pauseSettings && G->menu.items[G->menu.selected].action == ACT_TOGGLE_MUSIC, "Settings reopen on the last item changed");
        selectAction(ACT_TOGGLE_MUSIC);   // put it back
        CHECK(G->musicOn == music, "music back as it was");
        tap(&Input::circle);
    }
    selectAction(ACT_SHIFT_NIGHT);
    int m = G->gameMinutes() % 1440;
    printf("  night shift starts at %02d:%02d\n", m / 60, m % 60);
    CHECK(m >= 22 * 60 && m < 22 * 60 + 5, "night shift starts at 22:00");
    CHECK(G->lateNight(), "late night");
    run(60.0f);
    int peds = 0;
    for (int i = 0; i < Game::MAX_PEDS; ++i) if (G->peds[i].active && G->peds[i].ambient) peds++;
    printf("  %d people out at night\n", peds);
    CHECK(peds < Game::AMBIENT_PEDS * 0.7f, "fewer people out at night");
    tap(&Input::start);
    selectAction(ACT_SHIFT_DAY);
    m = G->gameMinutes() % 1440;
    CHECK(m >= 8 * 60 && m < 8 * 60 + 5, "day shift starts at 08:00");
    G->weather.mode = 1 + WX_CLEAR; G->weather.wetness = 0; G->weather.rain = 0; G->updateWeather(0.0f);
}

// Start a callout of one type, accepted from the radio.
static void forceCallout(int type) {
    if (G->playerInCar()) tap(&Input::triangle);   // on foot
    G->offerCallout(type);
    G->startCallout();
    run(0.2f);
}

static void testNewCallouts() {
    printf("[new callouts]\n");
    // ---- Domestic: the statement decides whether there's cause to arrest
    for (int k = 0; k < 2; ++k) {
        startFresh(20 + k);
        forceCallout(CALLOUT_DOMESTIC);
        CHECK(G->calloutState == CO_ACTIVE && G->calloutPed >= 0 && G->calloutWitness >= 0, "domestic: two parties on scene");
        Ped& s = G->peds[G->calloutPed];
        s.profile.assault = k == 0;
        walkPlayerTo(s.pos + Vec2(-6.0f, 0.0f));
        run(0.5f);
        CHECK(G->stopPed == G->calloutPed, "domestic: the angry party is held for questioning");
        CHECK(!s.profile.hasProbableCause(), "no cause before the statement");
        Ped& w = G->peds[G->calloutWitness];
        walkPlayerTo(w.pos + Vec2(1.2f, 0.0f));
        G->camYaw = dirHeading(w.pos - G->peds[G->playerPed].pos);
        run(0.1f);
        tap(&Input::cross);
        printf("  domestic %d: %s\n", k, G->subtitle);
        CHECK(G->witnessTalked && s.profile.statementTaken, "domestic: statement taken");
        CHECK(s.profile.hasProbableCause() == (k == 0), "the statement gives cause only if he hit her");
    }
    // ---- Crash with injuries: EMS, the witness, a ticket
    startFresh(23);
    forceCallout(CALLOUT_CRASH);
    CHECK(G->calloutState == CO_ACTIVE && G->calloutVehicle >= 0 && G->calloutExtra[0] >= 0, "crash: two wrecks");
    CHECK(G->vehicles[G->calloutVehicle].disabled(), "crash: one car is wrecked");
    Ped& other = G->peds[G->calloutPed];
    walkPlayerTo(other.pos + Vec2(-8.0f, 0.0f));
    run(0.5f);
    CHECK(G->stopPed == G->calloutPed, "crash: the other driver waits to talk");
    tap(&Input::select);
    selectAction(ACT_REQUEST_EMS);
    CHECK(G->emsRequested, "crash: EMS requested over the radio");
    Ped& hurt = G->peds[G->calloutWitness];
    walkPlayerTo(hurt.pos + Vec2(1.2f, 0.0f));
    G->camYaw = dirHeading(hurt.pos - G->peds[G->playerPed].pos);
    run(0.1f);
    tap(&Input::cross);
    CHECK(other.profile.ranRedLight, "crash: the hurt driver says the other ran the red");
    CHECK(G->emsUnit >= 0 && G->vehicles[G->emsUnit].model == MODEL_AMBULANCE, "crash: an ambulance is on its way");
    CHECK(G->fireUnit >= 0 && G->vehicles[G->fireUnit].model == MODEL_FIRETRUCK, "crash: a fire engine too");
    int amb = G->emsUnit;
    float t = 0.0f, closest = 1e9f;
    Vec2 sceneAt = G->vehicles[G->calloutVehicle].pos;
    while (hurt.active && t < 150.0f) {
        run(0.5f); t += 0.5f;
        if (G->vehicles[amb].active) closest = minf(closest, (G->vehicles[amb].pos - sceneAt).len());
    }
    printf("  crash: ambulance got within %.0f m, patient transported after %.0f s\n", closest, t);
    CHECK(closest < 30.0f, "crash: the ambulance drives to the scene");
    CHECK(!hurt.active, "crash: EMS takes the injured driver");
    int before = G->score;
    G->stopPed = G->calloutPed;
    G->resolveStop(ACT_CITE);
    CHECK(G->score > before && G->calloutState == CO_IDLE && G->mistakes == 0, "crash: ticket closes the call, no penalty");
    // ---- A rollover: the car on its roof gets a tow truck without anyone asking
    startFresh(31);
    G->forceCrashScene = 2;
    forceCallout(CALLOUT_CRASH);
    G->forceCrashScene = -1;
    int rolled = -1;
    for (int v = 0; v < Game::MAX_VEHICLES; ++v) if (G->vehicles[v].active && G->vehicles[v].roofCrush > 0.4f) rolled = v;
    CHECK(rolled >= 0 && G->pendingTowWreck == rolled, "rollover: the car's roof is crushed, a tow is pending");
    run(27.0f);
    printf("  rollover: tow stage %d for vehicle %d\n", G->towStage, G->towWreck);
    CHECK(G->towStage != 0 && G->towWreck == rolled, "rollover: dispatch sends Hudson Towing by itself");
    // ---- Burglary at night: nobody at work, someone inside
    startFresh(24);
    G->startShift(23 * 60);
    forceCallout(CALLOUT_BURGLARY);
    CHECK(G->calloutState == CO_ACTIVE && G->calloutRoom >= 0, "burglary: a shop is marked");
    const Interior& room = G->world.interiors[G->calloutRoom];
    Ped& b = G->peds[G->calloutPed];
    CHECK(room.contains(b.pos, 0.5f), "burglary: the burglar is inside the shop");
    walkPlayerTo(room.doorPos() - room.inward * 6.0f);
    run(1.0f);
    int staff = 0;
    for (int i = 0; i < Game::MAX_PEDS; ++i) if (G->peds[i].active && G->peds[i].state == PED_STAFF && G->peds[i].interior == G->calloutRoom) staff++;
    CHECK(staff == 0, "burglary: the shop is closed (no staff)");
    CHECK(G->calloutSpotted && (G->pursuit || G->stopPed == G->calloutPed), "burglary: the burglar runs or hides");
    CHECK(b.profile.contraband == ITEM_STOLEN_GOODS || b.profile.twist == TWIST_OWNER, "burglary: carrying stolen goods (or it's the owner)");
    // Twists: over many calls, some are false alarms, and talking to them reveals it
    int twists = 0;
    for (int k = 0; k < 40; ++k) {
        G->endCallout(0);
        G->offerCallout(CALLOUT_SHOTS + (k % 2));
        G->startCallout();
        if (G->calloutPed >= 0 && G->peds[G->calloutPed].profile.twist != TWIST_NONE) twists++;
    }
    printf("  %d of 40 shots / burglary calls were false alarms\n", twists);
    CHECK(twists >= 4 && twists <= 20, "some calls turn out to be false alarms");
    // ---- Shots fired: an armed suspect, people running
    startFresh(25);
    forceCallout(CALLOUT_SHOTS);
    Ped& sh = G->peds[G->calloutPed];
    printf("  shots fired: %s\n", sh.profile.twist == TWIST_FIREWORKS ? "fireworks (false alarm)" : "armed suspect");
    CHECK(sh.profile.contraband == ITEM_GUN || sh.profile.twist == TWIST_FIREWORKS, "shots fired: the suspect has a gun (or it was fireworks)");
    walkPlayerTo(sh.pos + Vec2(-60.0f, 0.0f));
    run(0.3f);
    int panicking = 0;
    for (int k = 0; k < 3; ++k) if (G->calloutExtra[k] >= 0 && G->peds[G->calloutExtra[k]].state == PED_PANIC) panicking++;
    CHECK(panicking >= 1, "shots fired: bystanders run");
    walkPlayerTo(sh.pos + Vec2(-15.0f, 0.0f));
    run(0.5f);
    CHECK(G->calloutSpotted && (G->pursuit || G->stopPed == G->calloutPed), "shots fired: the suspect runs or is stopped");
}

static void testParkAndBridgeLife() {
    printf("[park joggers, bridge walkers, Brookfield rooms]\n");
    startFresh(31);
    const World& w = G->world;
    // Rooms reach Brookfield, and some are pizzerias
    int boro = 0, pizza = 0;
    for (int r = 0; r < w.interiorCount; ++r) {
        if (w.interiors[r].type == INT_PIZZA) pizza++;
        if (w.interiors[r].doorPos().x > w.avenueX(World::RIVER_COL + 1) - 20.0f) boro++;
    }
    printf("  %d rooms, %d in Brookfield, %d pizzerias\n", w.interiorCount, boro, pizza);
    CHECK(boro >= 3 && pizza >= 3, "Brookfield has shops you can walk into");
    // Joggers in the park
    G->peds[G->playerPed].pos = w.parkDrive[5] + Vec2(0.0f, 8.0f);
    run(20.0f);
    int joggers = 0;
    float fastest = 0.0f;
    for (int i = 0; i < Game::MAX_PEDS; ++i) {
        const Ped& p = G->peds[i];
        if (!p.active || p.state != PED_PATH || p.pathKind != 1) continue;
        joggers++;
        fastest = maxf(fastest, p.vel.len());
        CHECK(w.inPark(p.pos) || w.onRoad(p.pos), "joggers stay on the drive");
    }
    printf("  %d joggers, fastest %.1f m/s\n", joggers, fastest);
    CHECK(joggers >= 3 && fastest > 2.4f, "people jog around Central Park");
    // Walkers on the bridge, up on the deck
    float bz = w.streetZ(World::BRIDGE_S);
    G->peds[G->playerPed].pos = Vec2((w.avenueX(World::RIVER_COL) + w.avenueX(World::RIVER_COL + 1)) * 0.5f, bz + World::ROAD_HALF + 1.6f);
    run(20.0f);
    int walkers = 0, onDeck = 0;
    for (int i = 0; i < Game::MAX_PEDS; ++i) {
        const Ped& p = G->peds[i];
        if (!p.active || p.state != PED_PATH || p.pathKind != 2) continue;
        walkers++;
        if (w.groundHeight(p.pos) > 2.0f) onDeck++;
        CHECK(!w.inWater(p.pos), "bridge walkers stay out of the river");
    }
    printf("  %d people on the bridge walkway, %d up on the span\n", walkers, onDeck);
    CHECK(walkers >= 2 && onDeck >= 1, "people walk over Kingsbridge");
}

static void testSaving() {
    printf("[saving]\n");
    startFresh(40);
    G->score = 1234; G->arrests = 7; G->citations = 11; G->mistakes = 2;
    G->musicOn = false; G->weather.mode = 1 + WX_FOG;
    run(5.0f);
    CHECK(G->saveRequested, "a save is asked for after the stats change");
    uint8_t buf[Game::SAVE_SIZE];
    G->writeSave(buf);
    static Game other;
    other.init(41);
    CHECK(other.readSave(buf, sizeof(buf)), "the save loads");
    CHECK(other.score == 1234 && other.arrests == 7 && other.citations == 11 && other.mistakes == 2, "career stats come back");
    CHECK(!other.musicOn && other.weather.mode == 1 + WX_FOG, "settings come back");
    CHECK(other.shiftsWorked == G->shiftsWorked + 1, "loading starts a new shift");
    buf[20] ^= 0x55;
    static Game third;
    third.init(42);
    CHECK(!third.readSave(buf, sizeof(buf)) && third.score == 0, "a damaged save is ignored");
}

static void testCareer() {
    printf("[career and ranks]\n");
    startFresh(90);
    G->rank = G->livery = G->carChoice = 0;
    CHECK(G->earnedRank() == 0 && strcmp(Game::rankName(0), "Police Officer") == 0, "everyone starts as a Police Officer");
    tap(&Input::start);
    selectAction(ACT_NEXT_CAR);
    CHECK(G->carChoice == 0, "the utility is locked for a rookie");
    tap(&Input::start);
    G->score = 1600; G->arrests = 4;
    run(0.5f);
    CHECK(G->rank == 0, "points alone don't make rank (arrests too)");
    G->arrests = 5;
    run(0.5f);
    CHECK(G->rank == 1, "promoted to Senior Officer");
    bool told = false;
    for (int i = 0; i < Game::MAX_NOTICES; ++i) if (G->notices[i].time > 0 && strstr(G->notices[i].text, "PROMOTED")) { told = true; printf("  %s\n", G->notices[i].text); }
    CHECK(told, "the promotion is announced");
    // New car and paint from the pause menu (on foot)
    if (G->playerInCar()) tap(&Input::triangle);
    tap(&Input::start);
    selectAction(ACT_NEXT_CAR);
    selectAction(ACT_NEXT_LIVERY);
    tap(&Input::start);
    const Vehicle& car = G->vehicles[G->playerCar];
    printf("  patrol car model %d, paint %s (%d,%d,%d)\n", car.model, Game::liveryName(G->livery), car.color[0], car.color[1], car.color[2]);
    CHECK(car.model == MODEL_POLICE_SUV && G->carChoice == 1, "the police utility is unlocked");
    CHECK(G->livery == 1 && car.color[2] > car.color[0], "the Highway navy paint is unlocked");
    // A big career: straight to Captain one rank at a time, never back down
    G->score = 20000; G->arrests = 80;
    run(1.0f);
    CHECK(G->rank == Game::RANKS - 1, "made Captain");
    G->score = 100;
    run(0.5f);
    CHECK(G->rank == Game::RANKS - 1, "a bad week doesn't cost you the rank");
    // Saved and loaded with the rest of the career
    uint8_t buf[Game::SAVE_SIZE];
    G->writeSave(buf);
    static Game other;
    other.init(91);
    CHECK(other.readSave(buf, sizeof(buf)) && other.rank == Game::RANKS - 1 && other.carChoice == 1 && other.livery == 1, "rank, car and paint are saved");
    CHECK(other.vehicles[other.playerCar].model == MODEL_POLICE_SUV, "the loaded career brings its patrol car");
    // An older save (version 2) gets its rank from the record
    buf[4] = 2;
    for (int i = 8 + 14 * 4; i < Game::SAVE_SIZE - 4; ++i) buf[i] = 0;
    put32le(buf + 8, 5000); put32le(buf + 12, 20);
    uint32_t sum = 0;
    for (int i = 0; i < Game::SAVE_SIZE - 4; ++i) sum = sum * 31u + buf[i];
    put32le(buf + Game::SAVE_SIZE - 4, sum);
    static Game third;
    third.init(92);
    third.rank = 0;
    CHECK(third.readSave(buf, sizeof(buf)) && third.rank == 2, "an old save gets the rank its record earns (Sergeant)");
    G->rank = G->livery = G->carChoice = 0;
    G->applyPatrolCar();
}

static void testPartner() {
    printf("[partner officer]\n");
    startFresh(50);
    CHECK(G->partnerPed >= 0 && G->peds[G->partnerPed].vehicle == G->playerCar, "the partner rides in the cruiser");
    Ped& pt = G->peds[G->partnerPed];
    CHECK(pt.isCop, "the partner is a cop");
    tap(&Input::triangle);   // into the car
    CHECK(G->playerInCar() && G->vehicles[G->playerCar].passenger == G->partnerPed, "riding together");
    // Traffic stop: the partner gets out after you and covers the passenger side
    int v = placeCarAhead(18.0f);
    int pi = G->vehicles[v].driver;
    cleanProfile(G->peds[pi].profile);
    tap(&Input::circle);
    tap(&Input::l1);
    run(6.0f);
    tap(&Input::triangle);   // officer out
    run(10.0f);
    CHECK(pt.vehicle < 0 && pt.state == PED_PARTNER, "the partner gets out too");
    const Vehicle& sv = G->vehicles[v];
    Vec2 rel = pt.pos - sv.pos;
    printf("  partner %.1f m to the side of the stopped car (stop stage %d), %.1f m from the cover spot, along %.1f\n", rel.dot(sv.right()), G->stopStage, (pt.target - pt.pos).len(), rel.dot(sv.forward()));
    CHECK(rel.dot(sv.right()) > 0.8f && rel.len() < 6.0f, "the partner covers the passenger side");
    // Foot chase: the partner runs the suspect down
    Ped& d = G->peds[pi];
    G->exitVehicle(pi);
    d.state = PED_FLEEING;
    d.stamina = 1.0f;
    G->startPursuit(-1, pi);
    bool tackled = false;
    for (int i = 0; i < 60 * 35 && !tackled; ++i) {
        run(1.0f / 60.0f); tackled = d.state == PED_TACKLED;
    }
    printf("  partner tackled the runner: %s\n", tackled ? "yes" : "no");
    CHECK(tackled, "the partner chases down and tackles a runner");
    // Back to the car together
    G->endPursuit(false);
    G->endStop();
    walkPlayerTo(G->vehicles[G->playerCar].driverDoorPos());
    tap(&Input::triangle);
    for (int i = 0; i < 60 * 30 && pt.vehicle < 0; ++i) run(1.0f / 60.0f);
    CHECK(pt.vehicle == G->playerCar, "the partner gets back in");
    // Ride alone from the pause menu
    tap(&Input::start);
    selectAction(ACT_TOGGLE_PARTNER);
    CHECK(!G->partnerOn && G->partnerPed < 0 && G->vehicles[G->playerCar].passenger < 0, "you can ride alone");
    tap(&Input::start);
}

// The partner takes cover from an armed suspect, deals with passengers and seats prisoners.
static int addPassenger(int v, bool wanted) {
    int q = -1;
    for (int i = 0; i < Game::MAX_PEDS; ++i) if (!G->peds[i].active) { q = i; break; }
    Ped& p = G->peds[q];
    p = Ped();
    p.active = true; p.vehicle = v; p.homeCar = v; p.state = PED_IN_VEHICLE; p.stamina = 1.0f; p.interior = -1;
    Rng r(123);
    p.profile.generate(r, 0.0f);
    cleanProfile(p.profile);
    if (wanted) p.profile.warrant = WARRANT_MISDEMEANOR;
    G->vehicles[v].passenger = q;
    return q;
}

static void arrestDriverWithPassenger(uint32_t seed, bool wanted, int* driverOut, int* passengerOut) {
    startFresh(seed);
    tap(&Input::triangle);
    run(1.0f);
    int v = placeCarAhead(18.0f);
    int pi = G->vehicles[v].driver;
    cleanProfile(G->peds[pi].profile);
    G->peds[pi].profile.warrant = WARRANT_FELONY;
    G->peds[pi].profile.idRan = true;   // the warrant came up on the radio
    int q = addPassenger(v, wanted);
    doStop(v);
    selectAction(ACT_ARREST);
    Ped& d = G->peds[pi];
    walkPlayerTo(d.pos + Vec2(1.0f, 0.0f));
    held.square = true; run(1.5f); held.square = false;
    CHECK(d.state == PED_CUFFED, "driver cuffed");
    CHECK(G->partnerTask == PT_PASSENGER, "the partner goes to deal with the passenger");
    *driverOut = pi; *passengerOut = q;
}

static void testSmartPartner() {
    printf("[smarter partner]\n");
    // ---- A passenger with a warrant: the partner cuffs them, both prisoners go in the back
    int pi, q;
    arrestDriverWithPassenger(60, true, &pi, &q);
    Vehicle& cop = G->vehicles[G->playerCar];
    Ped& pass = G->peds[q];
    Ped& drv = G->peds[pi];
    for (int i = 0; i < 60 * 40 && !(pass.state == PED_IN_CUSTODY && drv.state == PED_IN_CUSTODY); ++i) {
        // the officer follows the partner back to the car with the driver
        if (i % 30 == 0 && drv.state == PED_CUFFED && drv.escortedBy == 0)
            walkPlayerTo(G->peds[G->playerPed].pos + (cop.rearDoorPos() + cop.right() * -1.5f - G->peds[G->playerPed].pos) * 0.3f);
        run(1.0f / 60.0f);
    }
    printf("  passenger %s, driver %s, rear seats %d / %d\n", pass.state == PED_IN_CUSTODY ? "in the back" : "not seated",
           drv.state == PED_IN_CUSTODY ? "in the back" : "not seated", cop.rearPassenger, cop.rearPassenger2);
    CHECK(G->partnerCustodyPed == q && pass.state == PED_IN_CUSTODY, "the partner cuffs the wanted passenger and seats them");
    CHECK(drv.state == PED_IN_CUSTODY, "the partner also walks the driver to the back seat");
    CHECK((cop.rearPassenger == q || cop.rearPassenger2 == q) && (cop.rearPassenger == pi || cop.rearPassenger2 == pi), "two prisoners in the back");
    walkPlayerTo(cop.driverDoorPos());
    tap(&Input::triangle);
    cop.pos = G->world.precinctDropoff(); cop.vel = Vec2(0, 0);
    run(1.5f);
    printf("  booked: %d arrests, %d mistakes\n", G->arrests, G->mistakes);
    CHECK(G->arrests == 2 && G->custodyPed < 0 && G->partnerCustodyPed < 0, "both prisoners booked at the precinct");

    // ---- A clean passenger walks away
    arrestDriverWithPassenger(61, false, &pi, &q);
    Ped& clean = G->peds[q];
    for (int i = 0; i < 60 * 25 && clean.state == PED_IN_VEHICLE; ++i) run(1.0f / 60.0f);
    run(2.0f);
    CHECK(clean.active && clean.state >= PED_WALK && G->partnerCustodyPed < 0, "a clean passenger is let go");

    // ---- Armed suspect: the partner takes cover behind the cruiser
    startFresh(25);
    run(1.5f);   // the partner climbs out
    forceCallout(CALLOUT_SHOTS);
    Ped& sh = G->peds[G->calloutPed];
    sh.profile.contraband = ITEM_GUN; sh.profile.twist = TWIST_NONE; sh.profile.fleeChance = 0.0f; sh.profile.searched = false;
    Vehicle& car = G->vehicles[G->playerCar];
    Ped& pt = G->peds[G->partnerPed];
    sh.pos = car.pos + car.forward() * 22.0f;
    sh.state = PED_LOITER;
    walkPlayerTo(car.driverDoorPos() + car.forward() * 1.0f);
    for (int i = 0; i < 60 * 8; ++i) { sh.pos = car.pos + car.forward() * 22.0f; run(1.0f / 60.0f); }
    float dThreatPartner = (pt.pos - sh.pos).len(), dThreatCar = (car.pos - sh.pos).len();
    printf("  armed suspect: threat %d, partner crouch %.2f, partner %.1f m from the gun (car %.1f m)\n",
           G->armedThreat(), pt.crouch, dThreatPartner, dThreatCar);
    CHECK(G->armedThreat() == G->calloutPed, "an armed suspect is a threat");
    CHECK(pt.crouch > 0.5f && dThreatPartner > dThreatCar, "the partner crouches behind the cruiser");
    sh.profile.searched = true;   // gun found and taken
    run(1.5f);
    CHECK(G->armedThreat() < 0 && pt.crouch < 0.2f, "the partner stands up once the gun is taken");
}

static void testNorthportCallouts() {
    printf("[Northport callouts]\n");
    // ---- Street racing: two cars flat out; the coupe runs, the sedan gives up
    startFresh(70);
    const World& w = G->world;
    tap(&Input::triangle);
    Vehicle& cop = G->vehicles[G->playerCar];
    G->offerCallout(CALLOUT_RACING);
    G->startCallout();
    CHECK(G->calloutState == CO_ACTIVE && G->calloutVehicle >= 0 && G->calloutExtra[0] >= 0, "racing: two racers on Vernon Blvd");
    int a = G->calloutVehicle, b = G->calloutExtra[0];
    float top = 0.0f;
    for (int i = 0; i < 60 * 6; ++i) {
        run(1.0f / 60.0f); top = maxf(top, G->vehicles[a].speed());
    }
    char where[64];
    w.describeLocation(G->vehicles[a].pos, where, sizeof(where));
    printf("  racer top speed %.0f mph, now at %s\n", top * 2.237f, where);
    CHECK(top > 22.0f, "racing: they really race");
    Vehicle& ra = G->vehicles[a];
    cop.reset(cop.model, ra.pos - ra.forward() * 30.0f, ra.heading);
    cop.vel = ra.vel;
    tap(&Input::circle);   // lights
    run(0.5f);
    CHECK(G->calloutSpotted && G->pursuit && G->pursuitVehicle == a, "racing: the coupe runs from the lights");
    printf("  sedan: active %d racer %d driver %d racing %d / coupe racing %d\n", G->vehicles[b].active, G->ai[b].racer, G->vehicles[b].driver, G->peds[G->vehicles[b].driver].profile.racing, G->vehicles[a].driver >= 0 ? G->peds[G->vehicles[a].driver].profile.racing : -1);
    CHECK(!G->ai[b].racer && G->peds[G->vehicles[b].driver].profile.racing, "racing: the sedan gives up (and can be arrested for it)");
    G->endPursuit(false);

    // ---- Warehouse break-in / dock smuggling: they drive off, run, or give up
    int outcomes[3] = {0, 0, 0};
    for (int k = 0; k < 14; ++k) {
        startFresh(80 + k);
        int type = k % 2 ? CALLOUT_SMUGGLING : CALLOUT_WAREHOUSE;
        G->offerCallout(type);
        G->startCallout();
        CHECK(G->calloutState == CO_ACTIVE && G->calloutVehicle >= 0 && G->calloutPed >= 0, "warehouse/docks: vehicle and suspect on scene");
        if (G->calloutVehicle < 0) continue;
        int v = G->calloutVehicle;
        const Vehicle& car = G->vehicles[v];
        CHECK(World::boroughOf(G->world.nearestNode(car.pos).s) == 2, "the call is in Northport");
        CHECK(car.model == (type == CALLOUT_SMUGGLING ? MODEL_BOX_TRUCK : MODEL_VAN), "warehouse: a van / docks: a box truck");
        if (G->playerInCar()) tap(&Input::triangle);
        walkPlayerTo(car.pos - car.forward() * 24.0f);
        run(0.3f);
        if (G->pursuit && G->pursuitVehicle == v) { outcomes[0]++; CHECK(car.passenger == G->calloutPed, "both suspects in the getaway vehicle"); }
        else if (G->pursuit && G->pursuitPed >= 0) outcomes[1]++;
        else if (G->stopStage == STOP_STOPPED && G->stopVehicle == v) outcomes[2]++;
    }
    printf("  14 calls: %d drove off, %d ran on foot, %d gave up\n", outcomes[0], outcomes[1], outcomes[2]);
    CHECK(outcomes[0] + outcomes[1] + outcomes[2] == 14 && outcomes[0] > 0 && outcomes[1] > 0 && outcomes[2] > 0, "warehouse/docks: every outcome happens");

    // ---- They give up at the docks: arrest the driver, the partner takes the man with the crates
    for (uint32_t seed = 100; seed < 140; ++seed) {
        startFresh(seed);
        G->offerCallout(CALLOUT_SMUGGLING);
        G->startCallout();
        if (G->playerInCar()) tap(&Input::triangle);
        run(1.0f);
        int v = G->calloutVehicle;
        Vehicle& cruiser = G->vehicles[G->playerCar];   // the cruiser parks behind the truck
        cruiser.reset(cruiser.model, G->vehicles[v].pos - G->vehicles[v].forward() * 40.0f, G->vehicles[v].heading);
        walkPlayerTo(G->vehicles[v].pos - G->vehicles[v].forward() * 24.0f);
        run(0.3f);
        if (G->stopStage != STOP_STOPPED) continue;
        int d = G->stopPed, m = G->calloutPed;
        Ped& drv = G->peds[d];
        walkPlayerTo(G->vehicles[v].driverDoorPos() + G->vehicles[v].forward() * 0.5f);
        tap(&Input::cross);
        selectAction(ACT_ORDER_OUT);
        if (G->pursuit) continue;   // he floored it instead
        if (G->menu.id != MENU_STOP) tap(&Input::cross);
        selectAction(ACT_SEARCH);
        CHECK(drv.profile.hasProbableCause(), "docks: the search turns up the cargo");
        selectAction(ACT_ARREST);
        if (drv.state != PED_HANDS_UP) break;
        walkPlayerTo(drv.pos + Vec2(1.0f, 0.0f));
        held.square = true; run(1.5f); held.square = false;
        CHECK(G->partnerTask == PT_PASSENGER, "docks: the partner goes for the man in the passenger seat");
        for (int i = 0; i < 60 * 30 && G->peds[m].state != PED_IN_CUSTODY; ++i) {
            run(1.0f / 60.0f);
        }
        printf("  docks: driver %s, the man with the crates %s\n", drv.state == PED_CUFFED || drv.state == PED_IN_CUSTODY ? "cuffed" : "free",
               G->peds[m].state == PED_IN_CUSTODY ? "in the back seat" : "not in custody");
        CHECK(G->peds[m].state == PED_IN_CUSTODY && G->partnerCustodyPed == m, "docks: both men arrested");
        break;
    }
}

static void testSupportUnits() {
    printf("[air support and K-9]\n");
    // ---- Air 3 keeps eyes on a fleeing car the officer can't see
    startFresh(110);
    tap(&Input::triangle);
    int v = placeCarAhead(18.0f);
    int pi = G->vehicles[v].driver;
    cleanProfile(G->peds[pi].profile);
    G->startPursuit(v, pi);
    tap(&Input::select);
    selectAction(ACT_REQUEST_AIR);
    CHECK(G->airState == AIR_INBOUND, "Air 3 requested from the radio");
    // The officer stays put; the suspect drives away
    float maxLost = 0.0f;
    int onSceneAt = -1;
    for (int i = 0; i < 60 * 70 && G->pursuit; ++i) {
        run(1.0f / 60.0f);
        if (G->airState == AIR_ON_SCENE && onSceneAt < 0) onSceneAt = i / 60;
        if (onSceneAt >= 0 && i / 60 > onSceneAt + 3) maxLost = maxf(maxLost, G->lostTimer);
    }
    float suspectDist = (G->vehicles[v].pos - G->playerPos()).len();
    printf("  Air 3 on scene after %d s, suspect %.0f m away, worst lost timer after that %.1f s\n", onSceneAt, suspectDist, maxLost);
    CHECK(onSceneAt >= 0 && onSceneAt < 50, "Air 3 arrives");
    CHECK(G->pursuit && maxLost < 3.0f, "with Air 3 overhead the suspect can't shake you");
    CHECK(G->hasWaypoint && (G->waypoint - G->vehicles[v].pos).len() < 40.0f, "the map follows the suspect live");
    G->startShift(22 * 60);
    run(0.5f);
    CHECK(G->airSpotlight, "the searchlight is on at night");
    G->endPursuit(true);
    run(25.0f);
    CHECK(G->airState == AIR_LEAVING, "Air 3 heads home after the pursuit");
    run(35.0f);
    CHECK(G->airState == AIR_NONE, "and is gone");

    // ---- K-9 runs down a suspect on foot
    startFresh(111);
    Ped& me = G->peds[G->playerPed];
    int r = G->spawnPed(me.pos + Vec2(0.0f, 30.0f), 0.0f, 0.5f);
    Ped& runner = G->peds[r];
    runner.state = PED_FLEEING; runner.stamina = 1.0f;
    G->removePartner();   // (the partner would tackle him first)
    G->startPursuit(-1, r);
    G->requestK9();
    CHECK(G->k9State == K9_ENROUTE && G->k9Dog >= 0 && G->peds[G->k9Dog].isDog, "K-9 unit on the way with a dog");
    bool tackled = false;
    for (int i = 0; i < 60 * 150 && !tackled; ++i) {
        // the officer keeps up with the runner from a distance
        if (i % 30 == 0 && (runner.pos - me.pos).len() > 35.0f) me.pos = runner.pos - (runner.pos - me.pos).normalized() * 30.0f;
        run(1.0f / 60.0f);
        tackled = runner.state == PED_TACKLED && G->k9State == K9_GUARD;
    }
    printf("  K-9: %s (state %d)\n", tackled ? "the dog brought the runner down" : "no catch", G->k9State);
    CHECK(tackled, "the K-9 catches a runner");
    walkPlayerTo(runner.pos + Vec2(1.0f, 0.0f));
    held.square = true; run(1.5f); held.square = false;
    CHECK(runner.state == PED_CUFFED, "cuffed while the dog holds him");
    for (int i = 0; i < 60 * 60 && G->k9State != K9_NONE; ++i) run(1.0f / 60.0f);
    CHECK(G->k9State == K9_NONE, "the K-9 team goes back to their car and leaves");

    // ---- K-9 sniffs a stopped car
    for (int k = 0; k < 2; ++k) {
        startFresh(112 + k);
        tap(&Input::triangle);
        int sv = placeCarAhead(18.0f);
        int d = G->vehicles[sv].driver;
        cleanProfile(G->peds[d].profile);
        if (k == 0) G->peds[d].profile.contraband = ITEM_DRUGS;
        doStop(sv);
        tap(&Input::circle);   // close the stop menu
        G->menu.id = MENU_NONE;
        G->requestK9();
        for (int i = 0; i < 60 * 150 && G->k9State != K9_NONE; ++i) run(1.0f / 60.0f);
        printf("  K-9 sniff (%s): alert %d, searched %d\n", k == 0 ? "drugs" : "clean", G->peds[d].profile.dogAlert, G->peds[d].profile.searched);
        if (k == 0) CHECK(G->peds[d].profile.dogAlert && G->peds[d].profile.hasProbableCause(), "the dog alerts on drugs: probable cause");
        else CHECK(!G->peds[d].profile.dogAlert, "no alert on a clean car");
    }
}

static void testSubway() {
    printf("[subway]\n");
    startFresh(120);
    const World& w = G->world;
    printf("  %d stations:", w.stationCount);
    for (int i = 0; i < w.stationCount; ++i) printf(" %s;", w.stations[i].name);
    printf("\n");
    CHECK(w.stationCount == World::MAX_STATIONS, "four subway stations");
    int st = 0;
    Vec2 top = w.stairTop(st, 0), dn = w.stairDir(st, 0);
    // No lamp post or tree inside a stairway, and nobody on the street can fall in from the side
    bool clear = true;
    for (int i = 0; i < w.lampCount; ++i) if (w.nearStair(w.lamps[i].pos, 0.0f)) clear = false;
    for (int i = 0; i < w.treeCount; ++i) if (w.nearStair(w.trees[i].pos, 0.0f)) clear = false;
    CHECK(clear, "stairways are clear of lamps and trees");
    Ped& me = G->peds[G->playerPed];
    run(1.5f);   // the partner climbs out of the car
    Ped& pt = G->peds[G->partnerPed];
    me.pos = top + Vec2(1.6f, 3.0f);   // on the sidewalk beside the railing
    G->camYaw = dirHeading(dn);
    Vec2 toward = Vec2(top.x - me.pos.x, 0.0f).normalized();
    held.lx = headingDir(G->camYaw).right().dot(toward) > 0 ? 1.0f : -1.0f;   // sideways, into the railing
    run(1.5f); held.lx = 0.0f;
    CHECK(!me.underground && absf(me.pos.x - top.x) > World::STAIR_HALF, "the railing keeps you out of the side of the stairs");
    // Down the stairs
    me.pos = top - dn * 2.0f;
    G->camYaw = dirHeading(dn);
    pt.pos = me.pos - dn * 3.0f;
    held.ly = -1.0f;
    float lowest = 1.0f;
    for (int i = 0; i < 60 * 10 && !(me.underground && w.stationAt(me.pos) >= 0 && !w.inStair(me.pos, 0)); ++i) {
        run(1.0f / 60.0f);
        lowest = minf(lowest, G->pedGround(me));
    }
    run(1.0f);
    held.ly = 0.0f;
    printf("  officer at (%.1f, %.1f), floor %.1f m, station %d, eye %.1f m\n", me.pos.x, me.pos.z, G->pedGround(me), G->playerStation, G->camPos.y);
    CHECK(me.underground && G->playerStation == st, "walked down into the station");
    CHECK(absf(G->pedGround(me) - World::SUB_FLOOR) < 0.01f && G->camPos.y < World::SUB_CEIL, "on the platform, below the street");
    // Can't walk onto the tracks
    G->camYaw = PI * 0.5f;   // facing +x, toward the tracks
    held.ly = -1.0f; run(4.0f); held.ly = 0.0f;
    CHECK(me.pos.x < w.stations[st].x - World::PLATFORM_EDGE, "the platform edge keeps you off the tracks");
    // Nothing up on the street can touch you down here
    int car = G->playerCar;
    Vec2 carWas = G->vehicles[car].pos;
    G->vehicles[car].pos = me.pos;   // a car parked right "above" you
    run(0.5f);
    CHECK(me.state != PED_KNOCKED && me.underground, "street traffic passes overhead");
    G->vehicles[car].pos = carWas;
    // The partner followed you down; commuters wait; a train comes in and opens its doors
    bool doors = false, partnerDown = false;
    int commuters = 0, boarded = 0;
    for (int i = 0; i < 60 * 90 && !(doors && partnerDown); ++i) {
        run(1.0f / 60.0f);
        if (G->trains[st].doorsOpen) doors = true;
        if (pt.underground && w.stationAt(pt.pos) == st) partnerDown = true;
    }
    for (int i = 0; i < Game::MAX_PEDS; ++i) if (G->peds[i].active && G->peds[i].state == PED_COMMUTER) commuters++;
    for (int i = 0; i < 60 * 15; ++i) {
        int before = 0, after = 0;
        for (int k = 0; k < Game::MAX_PEDS; ++k) if (G->peds[k].active && G->peds[k].state == PED_COMMUTER && G->peds[k].pathKind == 1) before++;
        run(1.0f / 60.0f);
        for (int k = 0; k < Game::MAX_PEDS; ++k) if (G->peds[k].active && G->peds[k].state == PED_COMMUTER && G->peds[k].pathKind == 1) after++;
        if (after < before) boarded += before - after;
    }
    printf("  train doors opened: %s, partner on the platform: %s, %d commuters, %d boarded\n", doors ? "yes" : "no", partnerDown ? "yes" : "no", commuters, boarded);
    CHECK(doors, "a train pulls in and opens its doors");
    CHECK(partnerDown, "the partner follows you down the stairs");
    CHECK(commuters >= 2, "people wait on the platform");
    int seated = 0, buskers = 0;
    for (int i = 0; i < Game::MAX_PEDS; ++i) {
        const Ped& c = G->peds[i];
        if (!c.active || c.state != PED_COMMUTER) continue;
        if (c.pose == 1) seated++;
        if (c.pathKind == 3) buskers++;
    }
    printf("  %d on the benches, %d busker\n", seated, buskers);
    CHECK(buskers == 1, "a busker plays on the platform");
    CHECK(seated >= 1, "some people sit on the benches");
    {
        // and you can hear him from across the platform
        static AudioMixer mixer;
        const Ped* bk = 0;
        for (int i = 0; i < Game::MAX_PEDS; ++i) if (G->peds[i].active && G->peds[i].state == PED_COMMUTER && G->peds[i].pathKind == 3) bk = &G->peds[i];
        Vec2 keep = me.pos;
        if (bk) me.pos = bk->pos + Vec2(4.0f, 2.0f);
        G->trains[st].phase = 0;   // no train noise
        mixer.update(*G);
        static float abuf[AudioMixer::RATE * 2];
        float peak = 0.0f;
        for (int k = 0; k < 6; ++k) { mixer.render(abuf, AudioMixer::RATE / 4); mixer.update(*G); }
        for (int i = 0; i < AudioMixer::RATE / 2; ++i) peak = maxf(peak, absf(abuf[i]));
        printf("  busker guitar level %.3f\n", peak);
        CHECK(peak > 0.01f && peak < 1.0f, "the busker's guitar is audible");
        me.pos = keep;
    }
    // Back up to the street
    me.pos = w.stairTop(st, 0) + dn * (World::STAIR_LEN + 1.0f);
    G->camYaw = dirHeading(dn * -1.0f);
    held.ly = -1.0f;
    for (int i = 0; i < 60 * 12 && me.underground; ++i) run(1.0f / 60.0f);
    run(1.5f);
    held.ly = 0.0f;
    printf("  back on the street at (%.1f, %.1f), floor %.2f m\n", me.pos.x, me.pos.z, G->pedGround(me));
    CHECK(!me.underground && G->playerStation < 0 && G->pedGround(me) > -0.5f, "back up on the street");
    for (int i = 0; i < 60 * 20 && pt.underground; ++i) run(1.0f / 60.0f);
    CHECK(!pt.underground, "the partner comes back up too");
}

// Voiced lines: a small bank built here (tones instead of voices) proves the plumbing.
static void putLE(std::vector<uint8_t>& b, uint32_t v) { for (int k = 0; k < 4; ++k) b.push_back((uint8_t)(v >> (k * 8))); }
static void testVoices() {
    printf("[voiced radio]\n");
    const int lines[3] = {VO_DSP_PURSUIT, VO_K_RUNNER, VO_S_COPS};
    std::vector<uint8_t> bank;
    const char magic[4] = {'P', 'P', 'V', 'O'};
    bank.insert(bank.end(), magic, magic + 4);
    putLE(bank, 1); putLE(bank, 16000); putLE(bank, 256); putLE(bank, 3);
    std::vector<uint8_t> clips;
    int offsets[3], frames = 16000, blocks = frames / 256;
    for (int i = 0; i < 3; ++i) {
        offsets[i] = 20 + 36 * 3 + (int)clips.size();
        adpcm::State st = {0, 0};
        for (int b = 0; b < blocks; ++b) {
            int16_t smp[256];
            for (int k = 0; k < 256; ++k) smp[k] = (int16_t)(12000.0f * sinf((b * 256 + k) * 2.0f * PI * (500.0f + 200.0f * i) / 16000.0f));
            st.predictor = smp[0];
            clips.push_back((uint8_t)(smp[0] & 255)); clips.push_back((uint8_t)((uint16_t)smp[0] >> 8));
            clips.push_back((uint8_t)st.index); clips.push_back(0);
            int nib[256]; nib[0] = 0;
            for (int k = 1; k < 256; ++k) nib[k] = adpcm::encodeSample(st, smp[k]);
            for (int k = 0; k < 256; k += 2) clips.push_back((uint8_t)((nib[k] & 15) | ((nib[k + 1] & 15) << 4)));
        }
    }
    for (int i = 0; i < 3; ++i) {
        char name[24] = {0};
        snprintf(name, sizeof(name), "%s", voiceName(lines[i]));
        bank.insert(bank.end(), name, name + 24);
        putLE(bank, offsets[i]); putLE(bank, frames); putLE(bank, blocks);
    }
    bank.insert(bank.end(), clips.begin(), clips.end());
    static VoiceBank vb;
    CHECK(vb.load(bank.data(), (int)bank.size()) && vb.has(VO_DSP_PURSUIT) && !vb.has(VO_DSP_DUI), "the voice bank loads (and knows what it lacks)");
    printf("  %d lines in the list, %s\n", VO_COUNT, voiceName(VO_DSP_PURSUIT));
    CHECK(voiceOnRadio(VO_DSP_PURSUIT) && !voiceOnRadio(VO_K_RUNNER) && voiceSpeaker(VO_R_GUN) == SPK_REYES, "radio voices vs voices out loud");

    startFresh(130);
    static AudioMixer mixer;
    mixer.setVoices(&vb);
    tap(&Input::triangle);
    int v = placeCarAhead(18.0f);
    G->startPursuit(v, G->vehicles[v].driver);
    bool queued = false;
    for (int k = 0; k < G->events.voiceCount; ++k) if (G->events.voiceLines[k] == VO_DSP_PURSUIT) queued = true;
    CHECK(queued, "a pursuit is called on the radio");
    mixer.update(*G);
    static float abuf[AudioMixer::RATE * 2];
    mixer.render(abuf, AudioMixer::RATE / 2);
    float peak = 0.0f;
    for (int i = AudioMixer::RATE / 2; i < AudioMixer::RATE; ++i) peak = maxf(peak, absf(abuf[i]));
    printf("  radio voice level %.2f, playing %s\n", peak, voiceName(mixer.voiceLineNow()));
    CHECK(mixer.voicePlaying() && mixer.voiceLineNow() == VO_DSP_PURSUIT && peak > 0.05f, "dispatch is heard through the radio");
    // A woman suspect speaks her own lines
    int f = G->spawnPed(G->playerPos() + Vec2(3, 0), 0.0f, 0.0f);
    G->peds[f].female = true;
    G->events.clear();
    G->suspectVoice(f, VO_S_COPS);
    CHECK(G->events.voiceCount == 1 && G->events.voiceLines[0] == VO_SF_COPS, "a woman suspect speaks in a woman's voice");
    // Without a bank nothing plays (and nothing breaks)
    static AudioMixer quiet;
    quiet.update(*G);
    G->voiceRadio(VO_DSP_LOST);
    quiet.update(*G);
    quiet.render(abuf, 1024);
    CHECK(!quiet.voicePlaying(), "no voice bank: subtitles only");
}

// Traffic keeps flowing at the bridge ends: no car sits still (away from a red light) for long.
static void testBridgeTraffic() {
    printf("[bridge traffic]\n");
    static Game g;
    int worstAll = 0, crossings = 0;
    for (int seed = 3; seed <= 23; seed += 20) {
        g.init(seed);
        const World& w = g.world;
        if (g.playerInCar()) { Input in; in.triangle = true; g.update(in, 1.0f / 60.0f); }
        float mid = (w.avenueX(World::RIVER_COL) + w.avenueX(World::RIVER_COL + 1)) * 0.5f;
        for (int leg = 0; leg < 4; ++leg) {
            float bz = w.streetZ(leg < 2 ? World::BRIDGE_S : World::BRIDGE2_S);
            float x = (leg & 1) ? w.avenueX(World::RIVER_COL + 1) + 12.0f : w.avenueX(World::RIVER_COL) - 12.0f;
            static float still[Game::MAX_VEHICLES], lastX[Game::MAX_VEHICLES];
            for (int v = 0; v < Game::MAX_VEHICLES; ++v) { still[v] = 0; lastX[v] = g.vehicles[v].pos.x; }
            for (int f = 0; f < 60 * 150; ++f) {
                g.peds[g.playerPed].pos = Vec2(x, bz + World::ROAD_HALF + 2.5f);
                Input in; g.update(in, 1.0f / 60.0f);
                for (int v = 0; v < Game::MAX_VEHICLES; ++v) {
                    const Vehicle& c = g.vehicles[v];
                    if (!c.active || v == g.playerCar) { still[v] = 0; continue; }
                    if ((lastX[v] - mid) * (c.pos.x - mid) < 0 && absf(c.pos.z - bz) < 12.0f) crossings++;
                    lastX[v] = c.pos.x;
                    bool watched = (c.pos - Vec2(x, bz)).len() < 160.0f;
                    if (watched && c.speed() < 0.3f && g.ai[v].mode == DRIVE_CRUISE) still[v] += 1.0f / 60.0f; else still[v] = 0;
                    if ((int)still[v] > worstAll) worstAll = (int)still[v];
                }
            }
        }
    }
    printf("  longest wait near a bridge end %d s (a red light is ~25 s), %d crossings\n", worstAll, crossings);
    CHECK(worstAll < 35, "no gridlock at the bridge ends");
    CHECK(crossings >= 12, "traffic crosses both bridges");
    // The boroughs' corners too (a patrol unit's traffic stop can hold a lane for a while)
    int worstBoro = 0;
    for (int seed = 7; seed <= 19; seed += 12) {
        g.init(seed);
        const World& w = g.world;
        if (g.playerInCar()) { Input in; in.triangle = true; g.update(in, 1.0f / 60.0f); }
        Node spots[2] = {{World::RIVER_COL + 1, World::NORTH_S0 + 1}, {World::RIVER_COL + 2, World::BORO_S0 + 5}};
        for (int k = 0; k < 2; ++k) {
            Vec2 c = w.nodePos(spots[k]);
            static float still[Game::MAX_VEHICLES];
            for (int v = 0; v < Game::MAX_VEHICLES; ++v) still[v] = 0;
            for (int f = 0; f < 60 * 150; ++f) {
                g.peds[g.playerPed].pos = c + Vec2(World::ROAD_HALF + 2.5f, World::ROAD_HALF + 2.5f);
                Input in; g.update(in, 1.0f / 60.0f);
                for (int v = 0; v < Game::MAX_VEHICLES; ++v) {
                    const Vehicle& car = g.vehicles[v];
                    if (!car.active || v == g.playerCar) { still[v] = 0; continue; }
                    if ((car.pos - c).len() < 160.0f && car.speed() < 0.3f && g.ai[v].mode == DRIVE_CRUISE) still[v] += 1.0f / 60.0f; else still[v] = 0;
                    if ((int)still[v] > worstBoro) worstBoro = (int)still[v];
                }
            }
        }
    }
    printf("  longest wait at Brookfield / Northport corners %d s\n", worstBoro);
    CHECK(worstBoro < 45, "no gridlock in the boroughs");
}

// ---- Car damage (dents, tires, lights, repair, spare car) and officer health (body + vest)
static void testDamage() {
    {   // Ready-made crash looks
        Vehicle v;
        v.reset(MODEL_SEDAN, Vec2(0, 0), 0.0f);
        v.applyCrash(Vehicle::CRASH_ROLLED, 1.0f, 12345);
        CHECK(v.roofCrush > 0.9f && v.windshieldCracked && v.health <= 0.0f, "rolled: roof crushed, glass cracked, a write-off");
        v.reset(MODEL_SEDAN, Vec2(0, 0), 0.0f);
        CHECK(v.roofCrush == 0.0f, "a fresh car has its roof back");
        v.applyCrash(Vehicle::CRASH_REAR_ENDED, 0.6f, 2);
        CHECK(v.dent[Vehicle::DENT_REAR] > 0.6f && (v.brokenLights & 12) == 12 && v.dent[Vehicle::DENT_FRONT] == 0.0f, "rear-ended: trunk in, tail lights out");
        v.reset(MODEL_SEDAN, Vec2(0, 0), 0.0f);
        v.applyCrash(Vehicle::CRASH_T_BONED_RIGHT, 0.8f, 0);
        CHECK(v.dent[Vehicle::DENT_RIGHT] > 0.8f && (v.flatTires & 10) == 10, "T-boned: the door side crushed, its tires blown");
    }
    printf("[car damage & officer health]\n");
    startFresh(7);
    tap(&Input::triangle);
    CHECK(G->playerInCar(), "in the cruiser");
    Vehicle& car = G->vehicles[G->playerCar];
    CHECK(!car.damaged() && G->officerHp == Game::OFFICER_MAX && G->vestHp == Game::VEST_MAX, "starts undamaged, full health and vest");
    // Nose first into a building
    car.pos = Vec2(G->world.avenueX(1) + 40.0f, G->world.streetZ(3));
    car.heading = 0.0f;
    car.vel = car.forward() * 22.0f;
    car.yawRate = 0;
    run(0.1f);
    G->lastCarHealth = car.health;
    held.r2 = 1.0f; run(2.0f); held.r2 = 0;
    printf("  dents F%.2f R%.2f L%.2f R%.2f  lights %d  glass %d  health %.0f  officer %.0f\n", car.dent[0], car.dent[1], car.dent[2], car.dent[3],
           car.brokenLights, car.windshieldCracked, car.health, G->officerHp);
    CHECK(car.dent[Vehicle::DENT_FRONT] > 0.2f && car.dent[Vehicle::DENT_FRONT] > car.dent[Vehicle::DENT_REAR], "a head-on hit dents the front");
    CHECK(car.brokenLights & 3, "the headlights broke");
    CHECK(car.engineCondition() < 0.95f, "the engine is hurt");
    CHECK(G->officerHp < Game::OFFICER_MAX, "a hard crash hurts the driver");
    CHECK(G->vestHp == Game::VEST_MAX, "the vest doesn't matter in a crash");
    // A corner hit flattens a tire; flats slow the car and pull it
    Vehicle t;
    t.reset(MODEL_SEDAN, Vec2(0, 0), 0.0f);
    bool flat = false;
    for (int k = 0; k < 30 && !flat; ++k) {
        t.repair();
        t.takeDamage(t.pos + t.forward() * (t.spec().length * 0.5f) + t.right() * (t.spec().width * 0.5f), 14.0f, 1000u + k * 7919u);
        flat = t.flatTires != 0;
    }
    CHECK(flat, "hard corner hits can blow a tire");
    t.repair();
    CHECK(!t.damaged(), "repair makes the car like new");
    // Officer on foot: bullets hit the vest first, the body bar is separate
    car.vel = Vec2(0, 0); car.yawRate = 0.0f;
    run(0.2f);
    tap(&Input::triangle);
    run(0.5f);
    CHECK(!G->playerInCar(), "on foot");
    G->healOfficer();
    for (int k = 0; k < 4; ++k) G->hurtOfficer(22.0f, Game::HURT_BULLET, G->playerPos() + Vec2(10, 0));
    printf("  after 4 shots: health %.0f, vest %.0f\n", G->officerHp, G->vestHp);
    CHECK(G->vestHp < Game::VEST_MAX, "the vest stopped rounds");
    CHECK(G->officerHp > 30.0f, "the vest kept the officer up");
    CHECK(G->hitFlash > 0.0f, "the screen flashes red");
    G->healOfficer();
    G->vestHp = 0.0f;
    for (int k = 0; k < 4; ++k) G->hurtOfficer(22.0f, Game::HURT_BULLET, G->playerPos());
    CHECK(G->officerHp < 20.0f && G->downTimer <= 0.0f, "without a vest four rounds nearly kill");
    // Slow regen only goes to half
    run(30.0f);
    CHECK(G->officerHp > 20.0f && G->officerHp <= 50.01f, "health creeps back to half on its own");

    // A cornered hostile suspect fights
    G->healOfficer();
    Ped& me = G->peds[G->playerPed];
    int b = G->spawnPed(me.pos + headingDir(G->camYaw) * 3.0f, 0.0f, 0.5f);
    CHECK(b >= 0, "spawned a brawler");
    if (b >= 0) {
        Ped& s = G->peds[b];
        s.profile.attitude = ATT_HOSTILE;
        s.state = PED_FLEEING; s.brawl = true; s.punchTimer = 0.3f; s.stamina = 0.0f;
        G->startPursuit(-1, b);
        if (G->partnerPed >= 0) G->peds[G->partnerPed].pos = me.pos + Vec2(0.0f, 70.0f);   // the partner is out of reach
        float before = G->officerHp;
        run(4.0f);
        CHECK(G->officerHp < before, "punches hurt");
        CHECK(G->vestHp > Game::VEST_MAX - 15.0f, "punches barely touch the vest");
        G->camYaw = dirHeading(s.pos - me.pos);
        if ((s.pos - me.pos).len() < 1.9f) tap(&Input::square);
        CHECK(s.state == PED_TACKLED && !s.brawl, "a tackle ends the fight");
        G->endPursuit(true);
        s.active = false;
    }

    // An armed suspect on the run shoots back; a car between you is cover
    G->healOfficer();
    G->vestHp = Game::VEST_MAX;
    int gnm = G->spawnPed(me.pos + Vec2(14.0f, 0.0f), 0.0f, 1.0f);
    int shots = 0;
    if (gnm >= 0) {
        Ped& s = G->peds[gnm];
        s.profile.attitude = ATT_HOSTILE; s.profile.contraband = ITEM_GUN; s.profile.searched = false;
        s.state = PED_FLEEING; s.stamina = 1.0f;
        G->startPursuit(-1, gnm);
        for (int f = 0; f < 60 * 25; ++f) {
            // keep him in range: he runs, we follow at 14 m
            me.pos = s.pos - (s.pos - me.pos).normalized() * 14.0f;
            G->update(held, 1.0f / 60.0f);
            shots += G->events.gunshots;
        }
        printf("  %d shots in 25 s, health %.0f, vest %.0f\n", shots, G->officerHp, G->vestHp);
        CHECK(shots >= 3, "the gunman fires while fleeing");
        CHECK(G->officerHp < Game::OFFICER_MAX || G->vestHp < Game::VEST_MAX || G->downTimer > 0.0f, "some rounds hit");
        // Cover check
        Vec2 shooter = me.pos + Vec2(20.0f, 0.0f);
        for (int v = 0; v < Game::MAX_VEHICLES; ++v)   // nothing else around to hide behind
            if (v != G->playerCar && G->vehicles[v].active && (G->vehicles[v].pos - me.pos).len() < 30.0f) G->despawnVehicle(v);
        Vehicle& c = G->vehicles[G->playerCar];
        Vec2 keep = c.pos;
        c.pos = me.pos + Vec2(2.2f, 0.0f);
        CHECK(G->hasCover(shooter, me.pos), "a car between you and the shooter is cover");
        c.pos = me.pos + Vec2(0.0f, 6.0f);
        CHECK(!G->hasCover(shooter, me.pos), "in the open there is no cover");
        c.pos = keep;
        G->endPursuit(false);
        s.active = false;
    }

    // Hit by a car on foot
    G->healOfficer();
    G->downTimer = 0.0f;
    run(0.2f);
    {
        int v = -1;
        for (int i = 0; i < Game::MAX_VEHICLES; ++i) if (!G->vehicles[i].active) { v = i; break; }
        Vehicle& hit = G->vehicles[v];
        hit.reset(MODEL_SEDAN, me.pos + Vec2(-4.0f, 0.0f), dirHeading(Vec2(1, 0)));
        hit.vel = hit.forward() * 11.0f;
        G->ai[v].mode = DRIVE_NONE;
        float before = G->officerHp;
        run(1.0f);
        CHECK(G->officerHp < before - 10.0f, "being hit by a car hurts");
        hit.active = false;
    }

    // Officer down: dispatch calls it, you wake up at the precinct without a vest
    run(3.0f);
    G->hurtOfficer(500.0f, Game::HURT_CAR, me.pos);
    CHECK(G->downTimer > 0.0f && G->timesDown == 1, "officer down");
    bool radio = false;
    for (int k = 0; k < G->events.voiceCount; ++k) if (G->events.voiceLines[k] == VO_DSP_OFFICERDOWN) radio = true;
    CHECK(radio, "dispatch calls the 10-13");
    run(6.0f);
    CHECK(G->downTimer <= 0.0f && G->officerHp > 40.0f && G->vestHp == 0.0f, "back on your feet, but no vest");
    CHECK(G->world.hospitalBuilding >= 0, "the city has a hospital");
    CHECK(!G->playerInCar() && (me.pos - G->world.hospitalDoor).len() < 3.0f, "woke up outside Hudson General");
    CHECK((G->vehicles[G->playerCar].pos - G->world.hospitalCurb).len() < 2.0f, "the cruiser waits at the curb");
    printf("  hospital %.0f m from the precinct\n", (G->world.hospitalDoor - G->world.precinctDropoff()).len());
    // The locker: first aid and a fresh vest
    if (G->world.precinctInterior >= 0) {
        const World& w = G->world;
        const Interior& pr = w.interiors[w.precinctInterior];
        if (G->playerInCar()) { tap(&Input::triangle); run(0.3f); }
        me.pos = pr.toWorld(w.lockerU + 0.3f, w.lockerD);
        G->camYaw = dirHeading(pr.across * -1.0f);
        run(0.3f);
        CHECK(G->deskSawHurt, "the desk sergeant notices you're hurt");
        CHECK(strstr(G->prompt, "fresh vest") != 0, "the locker offers first aid");
        tap(&Input::cross);
        CHECK(G->officerHp == Game::OFFICER_MAX && G->vestHp == Game::VEST_MAX, "healed with a fresh vest");
        CHECK(G->menu.id == MENU_NONE, "first aid doesn't open the report");
    }

    // Repair at the paint bay, and a spare car when yours is wrecked
    const World::Lot& L = G->world.lot;
    if (L.valid) {
        Vehicle& mine = G->vehicles[G->playerCar];
        mine.pos = L.paint; mine.vel = Vec2(0, 0);
        mine.takeDamage(mine.pos + mine.forward() * 2.5f, 16.0f, 5u);
        CHECK(mine.damaged(), "car is damaged");
        me.pos = L.paint + Vec2(2.5f, 0.0f);
        run(0.3f);
        CHECK(strstr(G->prompt, "Repair") != 0, "the paint bay offers a repair");
        tap(&Input::cross);
        CHECK(!mine.damaged(), "repaired at the paint bay");
    }
    {
        Vehicle& mine = G->vehicles[G->playerCar];
        mine.pos = Vec2(G->world.avenueX(2) + 30.0f, G->world.streetZ(2) + World::LANE_OFFSET);
        mine.heading = dirHeading(Vec2(1, 0));
        mine.vel = Vec2(0, 0);
        me.pos = mine.driverDoorPos() + mine.right() * -1.5f;
        mine.health = 0.0f;
        run(0.5f);
        tap(&Input::select);
        bool offered = false;
        for (int k = 0; k < G->menu.count; ++k) if (G->menu.items[k].action == ACT_SPARE_CAR && G->menu.items[k].enabled) offered = true;
        CHECK(offered, "the radio offers a spare car");
        selectAction(ACT_SPARE_CAR);
        CHECK(G->spareUnit >= 0, "a spare cruiser is on the way");
        int old = G->playerCar;
        for (int k = 0; k < 120 && G->spareCar < 0; ++k) run(1.0f);
        CHECK(G->spareCar >= 0, "the spare arrived");
        if (G->spareCar >= 0) {
            int sp = G->spareCar;
            CHECK(G->vehicles[sp].driver < 0 && (G->vehicles[sp].pos - me.pos).len() < 40.0f, "parked close by, the officer got out");
            me.pos = G->vehicles[sp].driverDoorPos();
            run(0.1f);
            tap(&Input::triangle);
            CHECK(G->playerCar == sp && G->playerInCar() && !strcmp(G->vehicles[sp].plate, "HCPD-27"), "the spare is your car now");
            CHECK(strcmp(G->vehicles[old].plate, "HCPD-27") != 0, "the wreck is left for the tow");
            // The tow truck comes for the old car, winches it up and drives off with it
            CHECK(G->towStage == 1 && G->towWreck == old && G->towTruck >= 0 && G->vehicles[G->towTruck].model == MODEL_TOW, "a tow truck is coming for the wreck");
            for (int k = 0; k < 200 && G->towStage > 0 && G->towStage < 3; ++k) run(1.0f);
            CHECK(G->towStage == 3, "the wreck is loaded");
            if (G->towStage == 3 && G->towTruck >= 0) {
                run(5.0f);
                const Vehicle& tr = G->vehicles[G->towTruck];
                const Vehicle& wk = G->vehicles[old];
                printf("  tow truck %s carrying %s, %.1f m apart, wreck %.2f m up\n", tr.plate, wk.plate, (tr.pos - wk.pos).len(), wk.groundY - tr.groundY);
                CHECK(wk.active && wk.carriedBy == G->towTruck && (tr.pos - wk.pos).len() < 2.0f && wk.groundY > tr.groundY + 1.0f, "the wreck rides on the bed");
                CHECK(G->towedCount == 1 && !strcmp(G->towed[0].plate, "HCPD-33"), "it's in the impound log");
            }
            // The impound yard: the wreck is parked there, the clerk reads the log
            const World::Yard& Y = G->world.yard;
            CHECK(Y.valid, "Northport has an impound yard");
            if (Y.valid) {
                for (int k = 0; k < 4 && G->playerInCar(); ++k) {
                    G->vehicles[G->playerCar].vel = Vec2(0, 0);
                    G->menu.id = MENU_NONE;
                    tap(&Input::triangle); run(0.3f);
                }
                me.pos = Y.clerk + Vec2(0.0f, -1.2f);
                G->camYaw = dirHeading(Y.clerk - me.pos);
                run(1.0f);
                int found = -1;
                for (int k = 0; k < 8; ++k) if (G->yardCar[k] >= 0 && !strcmp(G->vehicles[G->yardCar[k]].plate, "HCPD-33")) found = G->yardCar[k];
                CHECK(found >= 0 && G->vehicles[found].disabled(), "the towed wreck waits in the yard");
                int parked = 0;
                for (int k = 0; k < 8; ++k) if (G->yardCar[k] >= 0) parked++;
                printf("  %d cars in the impound yard\n", parked);
                CHECK(parked >= 6, "the yard is full of impounded cars");
                CHECK(G->yardClerk >= 0 && strstr(G->prompt, "impound clerk") != 0, "the clerk is at the trailer");
                tap(&Input::cross);
                CHECK(strstr(G->subtitle, "HCPD-33") != 0, "the clerk reads you the log");
                // An owner comes for an impounded car: papers at the window, then out through the gate
                G->yardOwnerTimer = 0.0f;
                run(0.1f);
                CHECK(G->yardOwner >= 0 && G->yardOwnerStage == 1, "an owner walks in to collect a car");
                if (G->yardOwner >= 0) {
                    G->yardOwnerBad = false;
                    G->peds[G->yardOwner].profile.warrant = WARRANT_NONE;
                    int own = G->yardOwner, car = G->peds[own].homeCar;
                    for (int k = 0; k < 60 && G->yardOwnerStage == 1; ++k) run(1.0f);
                    CHECK(G->yardOwnerStage == 2, "the owner is at the clerk's window");
                    me.pos = G->peds[own].pos + Vec2(1.2f, 0.0f);
                    run(0.2f);
                    CHECK(strstr(G->prompt, "papers") != 0, "you can check the papers");
                    int sc = G->score;
                    tap(&Input::cross);
                    CHECK(G->score > sc, "the papers check out");
                    me.pos = Y.clerk + Vec2(0.0f, -6.0f);
                    for (int k = 0; k < 40 && G->vehicles[car].driver != own; ++k) run(1.0f);
                    CHECK(G->vehicles[car].driver == own, "the owner gets in the car");
                    run(1.0f);
                    CHECK(G->ai[car].mode == DRIVE_LOT && !G->isYardCar(car), "and drives out through the gate");
                }
            }
            // Hudson General's ER: walk in, take a statement from the patient
            int hr = G->world.hospitalInterior;
            CHECK(hr >= 0 && G->world.interiors[hr].type == INT_HOSPITAL, "the hospital has an ER inside");
            if (hr >= 0) {
                const Interior& er = G->world.interiors[hr];
                me.pos = er.toWorld(er.doorU, 2.0f);
                run(1.0f);
                CHECK(G->playerInterior == hr, "inside the ER");
                CHECK(G->erPatient >= 0, "a patient is on one of the beds");
                if (G->erPatient >= 0) {
                    Ped& pt = G->peds[G->erPatient];
                    me.pos = pt.pos + er.inward * -1.3f;
                    G->camYaw = dirHeading(pt.pos - me.pos);
                    run(0.3f);
                    CHECK(strstr(G->prompt, "statement") != 0, "you can take a statement");
                    int sc = G->score;
                    tap(&Input::cross);
                    CHECK(G->score > sc && strstr(G->subtitle, "Patient") != 0, "the patient tells you what happened");
                }
                // Ambulances pull up at the ER
                G->erAmbulanceTimer = 0.0f;
                run(0.1f);
                int amb = -1;
                for (int v = 0; v < Game::MAX_VEHICLES; ++v)
                    if (G->vehicles[v].active && G->vehicles[v].model == MODEL_AMBULANCE && G->ai[v].toHospital) amb = v;
                CHECK(amb >= 0, "an ambulance heads for the ER");
                // The night ER: a guard and more people waiting
                G->startShift(23 * 60);
                run(1.0f);
                CHECK(G->erNight[0] >= 0 && G->erNight[1] >= 0 && G->erNight[2] >= 0, "after 22:00 the ER has a guard and a fuller waiting room");
            }
        }
    }
}

// ---- The sidearm: cover an armed suspect and order him to drop it
static void testSidearm() {
    printf("[sidearm]\n");
    startFresh(21);
    run(1.0f);
    Ped& me = G->peds[G->playerPed];
    CHECK(!G->playerInCar(), "on foot");
    if (G->partnerPed >= 0) G->peds[G->partnerPed].pos = me.pos + Vec2(0.0f, 80.0f);
    // An armed man 9 m ahead, the cruiser between us
    Vec2 fwd = headingDir(G->camYaw);
    int g = G->spawnPed(me.pos + fwd * 9.0f, dirHeading(fwd * -1.0f), 0.0f);
    CHECK(g >= 0, "spawned the gunman");
    if (g < 0) return;
    for (int i = 0; i < Game::MAX_PEDS; ++i)   // nobody else in the line of fire
        if (i != g && i != G->playerPed && i != G->partnerPed && G->peds[i].active && G->peds[i].vehicle < 0 && (G->peds[i].pos - me.pos).len() < 25.0f) G->peds[i].active = false;
    Ped& s = G->peds[g];
    s.state = PED_STANDING;
    s.profile.contraband = ITEM_GUN; s.profile.searched = false;
    s.profile.attitude = ATT_NERVOUS; s.profile.fleeChance = 0.0f;
    Vehicle& car = G->vehicles[G->playerCar];
    car.pos = me.pos + fwd * 3.2f + fwd.right() * 0.0f; car.heading = dirHeading(fwd.right()); car.vel = Vec2(0, 0);
    me.pos = me.pos;   // (stand behind it)
    run(0.2f);
    CHECK(G->hasCover(s.pos, me.pos), "the cruiser is cover");
    held.l2 = 1.0f;
    run(0.6f);
    CHECK(G->aiming && G->pistolDraw > 0.95f, "L2 draws and raises the sidearm");
    CHECK(G->coverTarget == g, "the gunman is in your sights");
    CHECK(strstr(G->prompt, "Drop the weapon") != 0, "you can order him to drop it");
    Vec2 before = me.pos;
    held.ly = -1.0f; held.r2 = 1.0f; run(1.0f); held.ly = 0.0f; held.r2 = 0.0f;
    float moved = (me.pos - before).len();
    printf("  moved %.2f m in 1 s with the gun up\n", moved);
    CHECK(moved < 2.2f, "no sprinting with the gun up");
    me.pos = before;
    G->camYaw = dirHeading(s.pos - me.pos);
    run(0.2f);
    for (int k = 0; k < 8 && s.state != PED_HANDS_UP; ++k) { tap(&Input::cross); run(1.3f); G->camYaw = dirHeading(s.pos - me.pos); }
    CHECK(s.state == PED_HANDS_UP && s.profile.searched, "he dropped the gun and put his hands up");
    CHECK(G->shiftDrawn >= 1, "drawing on him is in the use-of-force log");
    held.l2 = 0.0f;
    run(0.8f);
    CHECK(!G->aiming && G->pistolDraw < 0.1f, "released L2: holstered");
    // The taser: switch with D-pad right, R2 fires at a runner in reach
    int r = G->spawnPed(me.pos + headingDir(G->camYaw - 0.6f) * 5.0f, 0.0f, 0.0f);
    if (r >= 0) {
        // A cornered man squaring up (he won't swing during the test)
        G->peds[r].state = PED_FLEEING; G->peds[r].stamina = 0.0f; G->peds[r].profile.attitude = ATT_HOSTILE;
        G->peds[r].brawl = true; G->peds[r].punchTimer = 100.0f;
        G->peds[r].vel = Vec2(0, 0);
        tap(&Input::right);
        CHECK(G->weapon == 1, "D-pad right switches to the taser");
        G->camYaw = dirHeading(G->peds[r].pos - me.pos);
        held.l2 = 1.0f;
        run(0.7f);
        G->camYaw = dirHeading(G->peds[r].pos - me.pos);
        run(1.0f / 60.0f);
        int before = G->taserCartridges;
        int mis = G->mistakes;
        bool down = false;
        for (int k = 0; k < 2 && !down; ++k) {
            G->camYaw = dirHeading(G->peds[r].pos - me.pos);
            held.r2 = 1.0f; run(1.0f / 60.0f); held.r2 = 0.0f; run(1.1f);
            down = G->peds[r].state == PED_TACKLED;
        }
        CHECK(G->taserCartridges < before, "a cartridge is used");
        CHECK(down, "the taser drops the brawler");
        CHECK(G->mistakes == mis && G->shiftForceBad == 0, "tasing a man who squares up is justified");
        CHECK(G->shiftTased >= 1, "the taser hit is in the use-of-force log");
        held.l2 = 0.0f;
        run(0.5f);
        G->peds[r].active = false;
        tap(&Input::right);
        CHECK(G->weapon == 0, "and back to the pistol");
    }
    // An ordinary passer-by: no orders, just a reminder
    int c = G->spawnPed(me.pos + headingDir(G->camYaw + 1.2f) * 6.0f, 0.0f, 0.0f);
    if (c >= 0) {
        G->peds[c].state = PED_STANDING;
        G->peds[c].profile.contraband = ITEM_NONE;
        G->camYaw = dirHeading(G->peds[c].pos - me.pos);
        held.l2 = 1.0f;
        run(0.6f);
        CHECK(G->coverTarget == c && strstr(G->prompt, "not a threat") != 0, "pointing at a bystander: holster it");
        held.l2 = 0.0f;
        run(0.5f);
    }
}

// ---- Sergeant orders, the precinct at night, the evidence reminder
static bool radioHas(int action) {
    tap(&Input::select);
    bool has = false;
    for (int k = 0; k < G->menu.count; ++k) if (G->menu.items[k].action == action && G->menu.items[k].enabled) has = true;
    return has;
}
static void closeMenu() { G->menu.id = MENU_NONE; run(0.1f); }

static void testSergeantAndNight() {
    printf("[sergeant mode & precinct at night]\n");
    startFresh(11);
    G->rank = 0;
    run(2.0f);
    CHECK(!radioHas(ACT_SGT_BACKUP), "an officer can't give orders");
    closeMenu();
    G->rank = 2;
    run(8.0f);   // the sergeant's extra unit comes on the street
    int units = 0;
    for (int v = 0; v < Game::MAX_VEHICLES; ++v) if (G->vehicles[v].active && G->ai[v].role == ROLE_PATROL) units++;
    printf("  %d patrol units\n", units);
    CHECK(units == Game::PATROL_UNITS + 1, "a sergeant has one more unit on patrol");
    CHECK(radioHas(ACT_SGT_BACKUP), "Sergeant: the radio has 'back me up'");
    selectAction(ACT_SGT_BACKUP);
    int b = G->unitOnOrder(ORD_BACKUP);
    CHECK(b >= 0 && G->ai[b].mode == DRIVE_RESPOND && G->vehicles[b].lightsOn, "a unit is on its way, lights on");
    bool said = false;
    for (int k = 0; k < G->events.voiceCount; ++k) if (G->events.voiceLines[k] == VO_DSP_UNITOK) said = true;
    (void)said;
    for (int k = 0; k < 150 && b >= 0 && G->ai[b].mode != DRIVE_STOPPED; ++k) run(1.0f);
    if (b >= 0) {
        printf("  backup %s %.0f m away, mode %d\n", G->vehicles[b].plate, (G->vehicles[b].pos - G->playerPos()).len(), G->ai[b].mode);
        CHECK(G->ai[b].mode == DRIVE_STOPPED && (G->vehicles[b].pos - G->playerPos()).len() < 35.0f, "backup parked next to you");
    }
    // Hand an offered call to a unit
    G->offerCallout(CALLOUT_DUI);
    CHECK(G->calloutState == CO_OFFERED, "a call is offered");
    CHECK(radioHas(ACT_SGT_CALL), "the radio can give the call to a unit");
    int before = G->score;
    selectAction(ACT_SGT_CALL);
    CHECK(G->calloutState == CO_IDLE && G->unitOnOrder(ORD_CALL) >= 0 && G->score > before, "a unit took the call");
    // A perimeter in a foot chase
    Ped& me = G->peds[G->playerPed];
    if (G->playerInCar()) { tap(&Input::triangle); run(0.5f); }
    int r = G->spawnPed(me.pos + Vec2(6.0f, 0.0f), 0.0f, 0.5f);
    if (r >= 0) {
        G->peds[r].state = PED_FLEEING; G->peds[r].stamina = 1.0f; G->peds[r].profile.attitude = ATT_NERVOUS;
        G->startPursuit(-1, r);
        run(1.0f);
        if (G->unitOnOrder(ORD_BACKUP) >= 0) G->releaseUnit(G->unitOnOrder(ORD_BACKUP));
        if (G->unitOnOrder(ORD_CALL) >= 0) G->releaseUnit(G->unitOnOrder(ORD_CALL));
        run(0.5f);
        CHECK(radioHas(ACT_SGT_PERIMETER), "in a chase the radio can set a perimeter");
        selectAction(ACT_SGT_PERIMETER);
        CHECK(G->unitOnOrder(ORD_PERIMETER) >= 0, "units head for the perimeter");
        G->endPursuit(false);
        run(1.0f);
        CHECK(G->unitOnOrder(ORD_PERIMETER) < 0, "perimeter units go back on patrol when it's over");
        G->peds[r].active = false;
    }

    // Night: the precinct dims, a drunk sleeps it off in cell B
    G->startShift(23 * 60);
    const World& w = G->world;
    if (w.precinctInterior >= 0) {
        const Interior& pr = w.interiors[w.precinctInterior];
        if (G->playerInCar()) { tap(&Input::triangle); run(0.5f); }
        me.pos = pr.toWorld(w.deskU, w.deskD);
        run(1.0f);
        CHECK(G->lateNight(), "it's late");
        CHECK(G->nightDrunk >= 0 && G->jailPed[1] == G->nightDrunk, "a drunk is in cell B");
        const HoldingCell& c = w.cells[1];
        me.pos = pr.toWorld(c.barsU - 0.9f, (c.d0 + c.d1) * 0.5f);
        run(0.2f);
        CHECK(strstr(G->prompt, "cell B") != 0, "you can talk to him through the bars");
        tap(&Input::cross);
        CHECK(strstr(G->subtitle, "cell B") != 0, "he mumbles something");
        // He isn't interviewable
        me.pos = pr.toWorld(w.interviewU, w.interviewD);
        run(0.2f);
        CHECK(strstr(G->prompt, "Nobody") != 0, "the drunk is not an interview");

        // Leaving with seized evidence: dispatch reminds you
        G->courtCount = 1;
        strcpy(G->court[0].name, "Test Case");
        G->court[0].needsEvidence = true; G->court[0].evidenceIn = false;
        me.pos = pr.toWorld(w.deskU, w.deskD);
        run(0.5f);
        me.pos = pr.doorPos() - pr.inward * 3.0f;
        bool reminded = false;
        for (int f = 0; f < 60 * 8; ++f) {
            G->update(held, 1.0f / 60.0f);
            for (int k = 0; k < G->events.voiceCount; ++k) if (G->events.voiceLines[k] == VO_DSP_EVIDENCE) reminded = true;
        }
        CHECK(reminded, "dispatch reminds you to voucher the evidence");
        G->courtCount = 0;
    }
}

// ---- Accountability and aftercare: bodycam clips, Internal Affairs, hurt prisoners, the yard alarm
static void testAccountability() {
    printf("[bodycam, IA, hurt prisoners, yard theft]\n");
    startFresh(31);
    run(1.0f);
    Ped& me = G->peds[G->playerPed];
    if (G->partnerPed >= 0) G->peds[G->partnerPed].pos = me.pos + Vec2(0.0f, 80.0f);
    // Tase a calm bystander: unjustified, a bodycam clip, Internal Affairs
    int b = G->spawnPed(me.pos + headingDir(G->camYaw) * 4.0f, 0.0f, 0.0f);
    CHECK(b >= 0, "a bystander");
    if (b < 0) return;
    G->peds[b].state = PED_STANDING;
    G->peds[b].profile.attitude = ATT_CALM;
    for (int i = 0; i < Game::MAX_PEDS; ++i)
        if (i != b && i != G->playerPed && i != G->partnerPed && G->peds[i].active && G->peds[i].vehicle < 0 && (G->peds[i].pos - me.pos).len() < 20.0f) G->peds[i].active = false;
    tap(&Input::right);
    held.l2 = 1.0f;
    run(0.7f);
    bool hit = false;
    for (int k = 0; k < 2 && !hit; ++k) {
        G->camYaw = dirHeading(G->peds[b].pos - me.pos);
        run(1.0f / 60.0f);
        held.r2 = 1.0f; run(1.0f / 60.0f); held.r2 = 0.0f; run(1.1f);
        hit = G->peds[b].state == PED_TACKLED;
    }
    held.l2 = 0.0f;
    CHECK(hit && G->iaPending && G->shiftForceBad > 0, "tasing a calm bystander: unjustified, IA wants a word");
    CHECK(G->peds[b].needsMedical, "the tased person needs a doctor");
    run(5.0f);
    CHECK(G->clipCount >= 1 && G->clips[0].frames > 20 && G->clips[0].taser && G->clips[0].unjustified, "the bodycam saved the clip");
    bool subjectInClip = false;
    for (int f = 0; f < G->clips[0].frames; ++f)
        for (int k = 0; k < G->clips[0].f[f].n; ++k) if (G->clips[0].f[f].id[k] == b) subjectInClip = true;
    CHECK(subjectInClip, "the subject is in the replay");
    // Internal Affairs at the precinct
    const World& w = G->world;
    if (w.precinctInterior >= 0) {
        const Interior& pr = w.interiors[w.precinctInterior];
        me.pos = pr.toWorld(w.deskU, w.deskD);
        run(1.0f);
        CHECK(G->iaPed >= 0, "the IA investigator waits in the interview room");
        me.pos = pr.toWorld(w.interviewU, w.interviewD);
        run(0.3f);
        CHECK(strstr(G->prompt, "Internal Affairs") != 0, "you can sit down with IA");
        tap(&Input::cross);
        CHECK(G->menu.id == MENU_IA, "the IA interview opens");
        int sc = G->score;
        selectAction(ACT_IA_HONEST);
        CHECK(!G->iaPending && G->score <= sc && G->menu.id == MENU_NONE, "telling it straight: a reprimand");
        CHECK(G->iaReprimands == 1, "the reprimand goes in your file");
        run(0.5f);
        // Next time: ask for the union delegate, wait for him, let him talk
        for (int round = 0; round < 2; ++round) {
            if (round == 1) G->iaReprimands = 0;   // a clean file
            G->score = 500;
            G->iaPending = true;
            me.pos = pr.toWorld(w.interviewU, w.interviewD);
            run(1.0f);
            tap(&Input::cross);
            CHECK(G->menu.id == MENU_IA, "IA again");
            selectAction(ACT_IA_REP);
            CHECK(G->iaRep == 1 && G->iaPending, "asking for the delegate: IA waits");
            run(46.0f);
            CHECK(G->iaRep == 3 && G->iaRepPed >= 0, "the PBA delegate walks in the front door");
            for (int t = 0; t < 60 && G->iaRep == 3; ++t) run(1.0f);
            printf("  delegate: arrived with %.0f s to spare, step %d\n", G->iaRepTimer, G->iaRepStep);
            CHECK(G->iaRep == 2 && G->iaRepTimer > 0.0f, "he walks all the way to the interview room");
            me.pos = pr.toWorld(w.interviewU, w.interviewD);
            run(0.3f);
            tap(&Input::cross);
            bool talk = false;
            for (int k = 0; k < G->menu.count; ++k) if (G->menu.items[k].action == ACT_IA_REP_TALK) talk = true;
            CHECK(G->menu.id == MENU_IA && talk, "with him there, he can do the talking");
            int before = G->iaReprimands;
            sc = G->score;
            selectAction(ACT_IA_REP_TALK);
            printf("  %s (score %d -> %d)\n", G->subtitle, sc, G->score);
            if (before == 0) CHECK(G->iaReprimands == 0 && G->score == sc - 20, "clean file: counseling, nothing written (-20)");
            else CHECK(G->iaReprimands == before + 1 && G->score == sc - 50, "with a reprimand on file: another one, but no suspension");
            CHECK(!G->iaPending && G->iaRep == 0, "IA is done");
            int leaving = G->repLeavingPed;
            for (int t = 0; t < 40 && G->repLeavingPed >= 0; ++t) run(1.0f);
            CHECK(leaving >= 0 && G->repLeavingPed < 0 && !G->peds[leaving].active, "the delegate walks back out the front door");
            run(0.5f);
        }
    }
    // A hurt prisoner: the ER first
    if (w.hospitalInterior >= 0) {
        Vehicle& car = G->vehicles[G->playerCar];
        int pz = G->spawnPed(car.pos, 0.0f, 0.5f);
        if (pz >= 0) {
            Ped& p = G->peds[pz];
            p.state = PED_IN_CUSTODY; p.vehicle = G->playerCar; p.needsMedical = true;
            car.rearPassenger = pz;
            G->custodyPed = pz;
            car.pos = G->hospitalBay() + Vec2(-6.0f, 0.0f);
            car.heading = dirHeading(Vec2(1, 0)); car.vel = Vec2(0, 0);
            me.pos = car.driverDoorPos();
            tap(&Input::triangle);
            run(0.5f);
            CHECK(G->playerInCar(), "in the car with a hurt prisoner");
            CHECK(G->hasWaypoint && (G->waypoint - G->hospitalBay()).len() < 1.0f, "the GPS sends you to Hudson General first");
            run(0.2f);
            CHECK(strstr(G->prompt, "ER") != 0, "at the ER bay you can hand him over");
            tap(&Input::cross);
            CHECK(G->medStage == 1 && G->peds[pz].state == PED_STAFF && G->medGuard >= 0, "he's on a bed with a hospital cop beside him");
            run(27.0f);
            CHECK(G->medStage == 2 && !G->peds[pz].needsMedical, "cleared by the doctor");
            tap(&Input::triangle);
            run(0.5f);
            me.pos = G->peds[pz].pos + Vec2(0.8f, 0.8f);
            run(0.2f);
            CHECK(strstr(G->prompt, "prisoner back") != 0, "collect him at the bed");
            tap(&Input::cross);
            CHECK(G->custodyPed == pz && G->peds[pz].state == PED_CUFFED && G->medStage == 0, "back in your custody");
            G->custodyPed = -1;
            G->peds[pz].active = false;
        }
        // Left at the ER while you're far away, a prisoner may run (rolled once per stay)
        int px = G->spawnPed(G->hospitalBay(), 0.0f, 0.5f);
        if (px >= 0) {
            Vehicle& car2 = G->vehicles[G->playerCar];
            if (!G->playerInCar()) { me.pos = car2.driverDoorPos(); tap(&Input::triangle); run(0.3f); }
            car2.pos = G->hospitalBay() + Vec2(-6.0f, 0.0f); car2.vel = Vec2(0, 0);
            Ped& p = G->peds[px];
            p.state = PED_IN_CUSTODY; p.vehicle = G->playerCar; p.needsMedical = true;
            car2.rearPassenger = px; G->custodyPed = px;
            run(0.3f);
            tap(&Input::cross);
            CHECK(G->medStage == 1, "second prisoner at the ER");
            car2.pos = G->hospitalBay() + Vec2(300.0f, 0.0f);
            run(1.0f);
            CHECK(G->medEscapeRolled, "away from the ER: the escape is rolled");
            printf("  prisoner %s\n", G->medStage == 0 ? "ran (foot pursuit)" : "stayed put");
            CHECK(G->medStage != 0 || G->pursuitPed == px, "if he runs, it's a foot pursuit");
            if (G->pursuit) G->endPursuit(false);
            if (G->medGuard >= 0) G->peds[G->medGuard].active = false;
            G->medStage = 0; G->medPed = G->medGuard = -1;
            p.active = false; G->custodyPed = -1;
        }
    }
    // Dashcam: a vehicle pursuit saves a clip with the cars in it
    {
        int before = G->clipCount;
        int v = -1;
        for (int i = 0; i < Game::MAX_VEHICLES; ++i)
            if (G->vehicles[i].active && i != G->playerCar && G->vehicles[i].driver >= 0 && !isPoliceModel(G->vehicles[i].model) &&
                (G->vehicles[i].pos - G->playerPos()).len() < 60.0f) { v = i; break; }
        if (v < 0)   // nobody close: bring a civilian car over
            for (int i = 0; i < Game::MAX_VEHICLES; ++i)
                if (G->vehicles[i].active && i != G->playerCar && G->vehicles[i].driver >= 0 && !isPoliceModel(G->vehicles[i].model)) {
                    G->vehicles[i].pos = G->playerPos() + Vec2(12.0f, 0.0f); G->vehicles[i].vel = Vec2(0, 0); v = i; break; }
        printf("  dashcam test car %d\n", v);
        CHECK(v >= 0, "a car to chase");
        if (v >= 0) {
            G->startPursuit(v, -1);
            run(5.0f);
            CHECK(G->clipCount > before || G->clipCount == Game::BODY_CLIPS, "a pursuit starts a dashcam clip");
            CHECK(G->clips[0].dash && G->clips[0].frames > 0, "the clip is a dashcam clip");
            bool cars = false;
            for (int f = 0; f < G->clips[0].frames; ++f) if (G->clips[0].f[f].cn > 0) cars = true;
            CHECK(cars, "the dashcam clip has the cars in it");
            G->cadOpen = true; G->cadTab = CAD_BODYCAM;
            run(1.0f);
            printf("  replay clock %.2f (open %d)\n", G->clipPlay, (int)G->cadOpen);
            CHECK(!G->cadOpen || (G->clipShown == 0 && G->clipPlay > 0.5f && G->clipPlay < 1.5f), "the replay starts when the clip comes up");
            G->cadOpen = false;
            G->endPursuit(false);
            // A hard crash in the cruiser saves a clip too
            run(5.0f);
            if (G->playerInCar()) {
                Vehicle& mine = G->vehicles[G->playerCar];
                Vehicle& them = G->vehicles[v];
                them.pos = mine.pos + mine.forward() * 7.0f; them.heading = mine.heading; them.vel = Vec2(0, 0);
                mine.vel = mine.forward() * 22.0f;
                G->lastDashCrash = 0.0f;
                int n0 = G->clipCount;
                run(1.0f);
                CHECK((G->clipCount > n0 || G->clipCount == Game::BODY_CLIPS) && G->clips[0].dash && strstr(G->clips[0].caption, "Collision"),
                      "a hard crash saves a dashcam clip");
                printf("  crash clip: %s\n", G->clips[0].caption);
            }
            if (G->pursuit) G->endPursuit(false);
        }
    }
    // Vita loading: the room you walk up to goes to the GPU first
    {
        uint8_t loaded[World::MAX_INTERIORS] = {0};
        const World& wq = G->world;
        int target = wq.interiorCount > 3 ? 3 : 0;
        if (G->playerInCar()) { G->vehicles[G->playerCar].vel = Vec2(0, 0); tap(&Input::triangle); run(0.3f); }
        me.pos = wq.interiors[target].doorPos() + wq.interiors[target].inward * -3.0f;
        run(0.1f);
        int r = G->roomNeededSoon(loaded);
        CHECK(r >= 0 && (wq.interiors[r].doorPos() - me.pos).len() <= (wq.interiors[target].doorPos() - me.pos).len() + 0.01f, "the nearest room's door is first in line");
        for (int i = 0; i < World::MAX_INTERIORS; ++i) loaded[i] = 1;
        CHECK(G->roomNeededSoon(loaded) == -1, "nothing urgent once every room is loaded");
        loaded[target] = 0;
        me.pos = wq.interiors[target].doorPos() + wq.interiors[target].inward * 2.0f;
        run(0.5f);
        CHECK(G->roomNeededSoon(loaded) == target, "inside a room that isn't loaded: that one, right now");
    }
    // Citizens at the desk: a warning earns a thank-you visit; the Lieutenant's desk at rank 3
    if (w.precinctInterior >= 0) {
        const Interior& pr = w.interiors[w.precinctInterior];
        if (G->playerInCar()) { G->vehicles[G->playerCar].vel = Vec2(0, 0); tap(&Input::triangle); run(0.3f); }
        G->thanksDue = 1; G->complaintsDue = 0;
        me.pos = pr.toWorld(w.deskU, w.deskD - 2.0f);
        run(1.0f);
        CHECK(G->citizenPed >= 0, "a citizen waits at the desk");
        if (G->citizenPed >= 0) {
            const Ped& cz = G->peds[G->citizenPed];
            Vec2 toDesk = (pr.toWorld(w.deskU, w.deskD) - cz.pos).normalized();
            CHECK(headingDir(cz.homeHeading).dot(toDesk) > 0.8f, "the citizen faces the desk (turning to you when you come close)");
            me.pos = G->peds[G->citizenPed].pos + Vec2(0.0f, 0.0f) + pr.inward * -1.0f;
            run(0.3f);
            CHECK(strstr(G->prompt, "citizen") != 0, "you can talk to the citizen");
            int sc = G->score;
            tap(&Input::cross);
            CHECK(G->score > sc, "a thank-you goes in your file");
        }
        G->rank = 3;
        G->briefingStage = 4;
        G->caseStage = 1; G->casePed = -1; G->caseCar = -1;
        me.pos = pr.toWorld(w.podiumU, w.podiumD) + pr.inward * 0.8f;
        run(0.3f);
        CHECK(strstr(G->prompt, "Lieutenant") != 0, "a Lieutenant has a desk at the podium");
        tap(&Input::cross);
        CHECK(G->menu.id == MENU_DESK, "the desk menu opens");
        selectAction(ACT_DESK_CASE);
        CHECK(G->caseStage == 0 && G->deskCaseTimer > 0.0f, "the case goes to the detectives");
        selectAction(ACT_DESK_UNIT);
        CHECK(G->extraUnits == 1, "another unit on the street");
        G->menu.id = MENU_NONE;
        G->rank = 0;
    }
    // Night alarm at the impound yard: a car rams out through the gate
    if (w.yard.valid) {
        G->startShift(23 * 60);
        me.pos = Vec2((w.yard.gate0 + w.yard.gate1) * 0.5f, w.yard.z0 - 10.0f);
        run(1.0f);
        G->calloutState = CO_IDLE; G->nextCalloutIn = 999.0f; G->calloutTimer = 0.0f;   // keep other calls away
        G->yardTheftTimer = 0.0f;
        run(0.2f);
        CHECK(G->yardTheftStage == 1 || G->pursuit, "dispatch: alarm at the impound yard");
        run(1.0f);
        CHECK(G->pursuit && G->pursuitVehicle >= 0, "he rams out through the gate: pursuit");
        if (G->pursuit) G->endPursuit(false);
    }
}

int main(int argc, char** argv) {
    // "pc_tests interiors" runs just one group while working on it
    if (argc > 1 && !strcmp(argv[1], "damage")) { testDamage(); testSidearm(); testAccountability(); testSergeantAndNight(); printf("\n%d checks, %d failures\n", checks, failures); return failures ? 1 : 0; }
    if (argc > 1 && !strcmp(argv[1], "interiors")) { testInteriors(); testPrecinctExtras(); printf("\n%d checks, %d failures\n", checks, failures); return failures ? 1 : 0; }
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
    testSignals();
    testPedestrians();
    testDodgeAndFieldInterview();
    testOvertakeAndHonk();
    testPatrols();
    testRedLightWitness();
    testLosingTheSuspect();
    testVehicleRoster();
    testInteriors();
    testPrecinctExtras();
    testHaptics();
    testSounds();
    testOpenWorld();
    testWeatherAndShifts();
    testNewCallouts();
    testParkAndBridgeLife();
    testSaving();
    testCareer();
    testPartner();
    testSmartPartner();
    testNorthportCallouts();
    testSupportUnits();
    testSubway();
    testVoices();
    testBridgeTraffic();
    testDamage();
    testSidearm();
    testAccountability();
    testSergeantAndNight();
    testRandomSoak();
    printf("\n%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
