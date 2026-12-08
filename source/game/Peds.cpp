// People on foot: the player officer and suspects (fleeing, surrendering, cuffed).
#include "Game.h"

void Game::movePed(Ped& p, const Vec2& wishDir, float speed, float dt) {
    Vec2 wantVel = wishDir * speed;
    // Accelerate quickly but not instantly, so movement feels weighty.
    float accel = 22.0f * dt;
    Vec2 dv = wantVel - p.vel;
    float l = dv.len();
    if (l > accel) dv = dv * (accel / l);
    p.vel += dv;
    p.pos += p.vel * dt;

    float spd = p.vel.len();
    float oldHeading = p.heading;
    if (spd > 0.3f && !p.isPlayer) {
        float want = dirHeading(p.vel);
        float diff = wrapAngle(want - p.heading);
        p.heading = wrapAngle(p.heading + diff * minf(1.0f, dt * 8.0f));
    }
    p.turnRate = lerpf(p.turnRate, wrapAngle(p.heading - oldHeading) / maxf(dt, 1e-4f), minf(1.0f, dt * 6.0f));
    // One full gait cycle (two steps) per stride length; strides lengthen when running.
    float stride = lerpf(1.45f, 2.6f, clampf((spd - 1.6f) / 4.0f, 0.0f, 1.0f));
    p.animPhase = fmodf(p.animPhase + spd * dt * (TWO_PI / stride), TWO_PI);

    // Subway stairs: going down past the first steps takes you underground, back up to the street
    float stairH;
    if (world.inStair(p.pos, &stairH)) {
        if (stairH < -1.0f) p.underground = true;
        else if (stairH > -0.4f) p.underground = false;
    }
    if (p.underground) { world.collideUnderground(p.pos, 0.3f); return; }   // no buildings or cars down there
    // Bump into buildings and cars.
    world.collideCircle(p.pos, 0.35f, 0);
    for (int v = 0; v < MAX_VEHICLES; ++v) {
        if (!vehicles[v].active || vehicles[v].carriedBy >= 0) continue;
        Vec2 c[Vehicle::MAX_CIRCLES];
        float r;
        int nc = vehicles[v].collisionCircles(c, &r);
        for (int i = 0; i < nc; ++i) {
            Vec2 d = p.pos - c[i];
            float dl = d.len();
            float minD = r + 0.35f;
            if (dl < minD && dl > 1e-4f) {
                Vec2 n = d * (1.0f / dl);
                p.pos += n * (minD - dl);
                // A car driving into someone knocks them down.
                float closing = vehicles[v].vel.dot(n);
                if (closing > 3.5f && p.state != PED_KNOCKED && p.state != PED_IN_VEHICLE) {
                    p.prevState = p.state == PED_TACKLED ? PED_FLEEING : p.state;
                    p.state = PED_KNOCKED;
                    p.stateTimer = 0.0f;
                    p.vel = vehicles[v].vel * 0.75f + n * (1.5f + closing * 0.2f);
                    p.fallDir = p.vel.normalized();
                    if (closing * 0.5f > events.crash) { events.crash = closing * 0.5f; events.crashPos = p.pos; }
                    if (!p.isPlayer && (p.state == PED_CUFFED || p.state == PED_FLEEING || p.state == PED_HANDS_UP)) p.needsMedical = true;
                    if (p.isPlayer) { say("*You're hit by a car!*"); hurtOfficer(closing * 3.2f, HURT_CAR, vehicles[v].pos); }
                }
            }
        }
    }
}

void Game::exitVehicle(int pedIdx) {
    Ped& p = peds[pedIdx];
    if (p.vehicle < 0) return;
    Vehicle& car = vehicles[p.vehicle];
    if (car.driver == pedIdx) car.driver = -1;
    if (car.rearPassenger == pedIdx) car.rearPassenger = -1;
    bool front = car.passenger == pedIdx;
    if (car.passenger == pedIdx) car.passenger = -1;
    if (car.rearPassenger2 == pedIdx) car.rearPassenger2 = -1;
    p.pos = front ? car.passengerDoorPos() : car.driverDoorPos();
    p.heading = car.heading + (front ? PI * 0.5f : -PI * 0.5f);
    p.vel = Vec2(0, 0);
    p.vehicle = -1;
    p.state = PED_STANDING;
    car.controls = VehicleControls();
}

void Game::enterVehicleAsDriver(int pedIdx, int v) {
    Ped& p = peds[pedIdx];
    Vehicle& car = vehicles[v];
    p.underground = false;
    p.vehicle = v;
    p.homeCar = v;
    p.state = PED_IN_VEHICLE;
    car.driver = pedIdx;
}

void Game::updatePeds(float dt) {
    Ped& player = peds[playerPed];
    for (int i = 0; i < MAX_PEDS; ++i) {
        Ped& p = peds[i];
        if (!p.active) continue;
        if (p.state == PED_KNOCKED) {
            // Thrown: slide along the ground, lie there a moment, then get up.
            p.stateTimer += dt;
            p.pos += p.vel * dt;
            p.vel = p.vel * maxf(0.0f, 1.0f - dt * 3.5f);
            world.collideCircle(p.pos, 0.35f, 0);
            if (p.stateTimer > 2.7f) {
                p.state = p.prevState == PED_KNOCKED ? PED_STANDING : p.prevState;
                if (p.isPlayer) p.state = PED_STANDING;
                p.stateTimer = 0.0f;
                p.vel = Vec2(0, 0);
            }
            continue;
        }
        if (p.isPlayer) continue;
        p.stateTimer += dt;
        if (p.state >= PED_WALK) { updateAmbientPed(i, dt); continue; }

        switch (p.state) {
        case PED_IN_VEHICLE:
        case PED_IN_CUSTODY:
            if (p.vehicle >= 0) { p.pos = vehicles[p.vehicle].pos; p.heading = vehicles[p.vehicle].heading; }
            break;

        case PED_STANDING:
        case PED_LOITER: {
            // Stand still, turn to face the officer when they're close.
            Vec2 toCop = player.pos - p.pos;
            if (toCop.len() < 8.0f) {
                float diff = wrapAngle(dirHeading(toCop) - p.heading);
                p.heading = wrapAngle(p.heading + diff * minf(1.0f, dt * 4.0f));
            }
            movePed(p, Vec2(0, 0), 0.0f, dt);
            break;
        }

        case PED_WALK_TO_CAR: {
            int car = p.homeCar;
            if (car < 0 || !vehicles[car].active || vehicles[car].driver >= 0) { p.state = PED_STANDING; break; }
            Vec2 door = vehicles[car].driverDoorPos();
            Vec2 to = door - p.pos;
            if (to.len() < 0.8f) {
                enterVehicleAsDriver(i, car);
                ai[car].mode = DRIVE_CRUISE;
                ai[car].cruiseSpeed = SPEED_LIMIT;
                events.doorSlams++;
            } else {
                movePed(p, to.normalized(), 1.6f, dt);
            }
            break;
        }

        case PED_FLEEING: {
            if (p.brawl) { updateBrawler(i, dt); break; }
            // Run away from the officer. Try 8 directions and pick the most open one.
            Vec2 away = (p.pos - player.pos).normalized();
            Vec2 best = away;
            float bestScore = -1e9f;
            for (int k = 0; k < 8; ++k) {
                float ang = dirHeading(away) + (k - 3.5f) * (PI / 7.0f);
                Vec2 dirk = headingDir(ang);
                Vec2 probe = p.pos + dirk * 3.0f;
                Vec2 test = probe;
                bool blocked = world.collideCircle(test, 0.5f, 0);
                float s = dirk.dot(away) * 2.0f - (blocked ? 5.0f : 0.0f);
                s += dirk.dot(p.vel.normalized()) * 0.8f;  // prefer to keep running the same way
                if (s > bestScore) { bestScore = s; best = dirk; }
            }
            p.stamina = maxf(0.0f, p.stamina - dt * 0.035f);
            float speed = 4.6f + p.stamina * 1.2f;   // the player can sprint at 6.4
            movePed(p, best, speed, dt);
            break;
        }

        case PED_HANDS_UP:
            movePed(p, Vec2(0, 0), 0.0f, dt);
            break;

        case PED_STAFF: {
            // Stays at their spot (behind the counter, on a stool); turns toward the officer when close.
            if (p.waveTimer > 0.0f) p.waveTimer -= dt;   // pointing at something (the lieutenant at roll call)
            p.pos = p.target;
            p.vel = Vec2(0, 0);
            float want = p.homeHeading;
            Vec2 toCop = player.pos - p.pos;
            if (p.pose == 0 && toCop.len() < 5.0f && player.vehicle < 0) {
                float diff = wrapAngle(dirHeading(toCop) - p.homeHeading);
                want = wrapAngle(p.homeHeading + clampf(diff, -0.9f, 0.9f));
            }
            p.heading = wrapAngle(p.heading + wrapAngle(want - p.heading) * minf(1.0f, dt * 3.0f));
            break;
        }

        case PED_TACKLED:
            p.vel = Vec2(0, 0);
            if (p.stateTimer > 4.0f) {
                // Got back up before being cuffed.
                p.state = PED_FLEEING;
                p.stateTimer = 0;
                say("Suspect: \"Get off me!\"");
            }
            break;

        case PED_PRISONER: {
            if (p.pathKind == 0) {
                // Still on the officer's arm: follow their footsteps to the cells
                int seq = (int)p.pathPos;
                if (seq < trailSeq - TRAIL) seq = trailSeq - TRAIL;
                Vec2 goal = trail[seq % TRAIL];
                while (seq < trailSeq - 1 && (goal - p.pos).len() < 0.45f) { seq++; goal = trail[seq % TRAIL]; }
                p.pathPos = (float)seq;
                Vec2 to = goal - p.pos;
                float d = to.len();
                bool close = (player.pos - p.pos).len() < 1.4f;
                movePed(p, to.normalized(), (close || d < 0.1f) ? 0.0f : minf(5.0f, 1.2f + d * 2.5f), dt);
                break;
            }
            // Into the cell: up to the door, through it, then over to the bench
            int cell = 0;
            for (int k = 0; k < World::CELLS; ++k) if (jailPed[k] == i) cell = k;
            const HoldingCell& c = world.cells[cell];
            float dm = (c.d0 + c.d1) * 0.5f;
            Vec2 pts[3] = {precinctPoint(c.barsU - 0.9f, dm), precinctPoint(c.barsU + 0.9f, dm), precinctPoint(c.benchU - 0.45f, c.benchD)};
            int stage = (int)p.pathPos;
            Vec2 to = pts[stage] - p.pos;
            if (to.len() < 0.35f) {
                if (stage < 2) p.pathPos = (float)(stage + 1);
                else {
                    p.state = PED_STAFF;
                    p.pose = 1;
                    p.target = precinctPoint(c.benchU - 0.25f, c.benchD);
                    p.homeHeading = dirHeading(world.interiors[world.precinctInterior].across * -1.0f);
                    p.heading = p.homeHeading;
                }
                break;
            }
            p.pos = p.pos + to.normalized() * minf(to.len(), 1.3f * dt);   // a shuffle; the bars would stop movePed
            p.heading = dirHeading(to);
            p.vel = to.normalized() * 1.3f;
            break;
        }

        case PED_CUFFED: {
            // Walk behind the officer holding the arm (the player or the partner).
            const Ped& lead = (p.escortedBy > 0 && peds[p.escortedBy - 1].active) ? peds[p.escortedBy - 1] : player;
            Vec2 spot = lead.pos - headingDir(lead.heading) * 1.0f + headingDir(lead.heading).right() * 0.4f;
            spot = levelRoute(p, spot, lead.underground);   // down or up the subway stairs after them
            Vec2 goal = routeVia(p.pos, spot);
            if (p.escortedBy == 0 && p.underground == lead.underground) goal = followVia(p.pos, goal);   // around desks and walls
            Vec2 to = goal - p.pos;
            float d = to.len();
            float speed = d > 0.4f ? minf(6.0f, d * 2.5f) : 0.0f;
            movePed(p, to.normalized(), speed, dt);
            break;
        }
        default:
            break;
        }
    }
}

// ============================================================================ ambient pedestrians
// Each walker follows a rectangular loop on the sidewalk around one block. At corners they
// may cross to the next block, waiting for the walk signal (or jaywalking).

static void blockRect(const World& w, int a, int s, float inset, float* x0, float* z0, float* x1, float* z1) {
    *x0 = w.avenueX(a) + inset; *x1 = w.avenueX(a + 1) - inset;
    *z0 = w.streetZ(s) + inset; *z1 = w.streetZ(s + 1) - inset;
}

float Game::loopLength(const Ped& p) const {
    float x0, z0, x1, z1;
    blockRect(world, p.blockA, p.blockS, p.loopInset, &x0, &z0, &x1, &z1);
    return 2.0f * ((x1 - x0) + (z1 - z0));
}

// Clockwise from the north-west corner: north edge, east edge, south edge, west edge.
Vec2 Game::loopPoint(const Ped& p, float pos) const {
    float x0, z0, x1, z1;
    blockRect(world, p.blockA, p.blockS, p.loopInset, &x0, &z0, &x1, &z1);
    float w = x1 - x0, h = z1 - z0, L = 2.0f * (w + h);
    pos = fmodf(pos, L);
    if (pos < 0) pos += L;
    if (pos < w) return Vec2(x0 + pos, z0);
    pos -= w;
    if (pos < h) return Vec2(x1, z0 + pos);
    pos -= h;
    if (pos < w) return Vec2(x1 - pos, z1);
    pos -= w;
    return Vec2(x0, z1 - pos);
}

void Game::attachToSidewalk(Ped& p) {
    int a = world.avenueIndexAt(p.pos.x);
    if (world.avenueX(a) > p.pos.x) a--;
    int s = (int)floorf(p.pos.z / World::STREET_SPACING);
    if (a < 0) a = 0;
    if (a > World::AVENUES - 2) a = World::AVENUES - 2;
    if (s < 0) s = 0;
    if (s > World::STREETS - 2) s = World::STREETS - 2;
    if (!world.walkableBlock(a, s)) {
        // In the park or by the water: use the closest block that has sidewalks.
        float best = 1e30f; int ba = a, bs = s;
        for (int da = -2; da <= 2; ++da)
            for (int ds = -2; ds <= 2; ++ds) {
                if (!world.walkableBlock(a + da, s + ds)) continue;
                Vec2 c((world.avenueX(a + da) + world.avenueX(a + da + 1)) * 0.5f, (world.streetZ(s + ds) + world.streetZ(s + ds + 1)) * 0.5f);
                float d = (c - p.pos).lenSq();
                if (d < best) { best = d; ba = a + da; bs = s + ds; }
            }
        a = ba; s = bs;
    }
    p.blockA = a; p.blockS = s;
    if (p.loopInset < 8.0f) p.loopInset = rng.range(9.1f, 10.2f);
    float x0, z0, x1, z1;
    blockRect(world, a, s, p.loopInset, &x0, &z0, &x1, &z1);
    float w = x1 - x0, h = z1 - z0;
    float px = clampf(p.pos.x, x0, x1), pz = clampf(p.pos.z, z0, z1);
    float dn = absf(p.pos.z - z0), de = absf(p.pos.x - x1), ds = absf(p.pos.z - z1), dw = absf(p.pos.x - x0);
    float m = minf(minf(dn, de), minf(ds, dw));
    if (m == dn) p.loopPos = px - x0;
    else if (m == de) p.loopPos = w + (pz - z0);
    else if (m == ds) p.loopPos = w + h + (x1 - px);
    else p.loopPos = 2.0f * w + h + (z1 - pz);
    if (p.loopDir == 0.0f) p.loopDir = rng.chance(0.5f) ? 1.0f : -1.0f;
    p.state = PED_WALK;
    p.stateTimer = 0.0f;
}

int Game::spawnAmbientPed(int a, int s) {
    int i = spawnPed(Vec2(world.avenueX(a), world.streetZ(s)), 0.0f, 0.06f);
    if (i < 0) return -1;
    Ped& p = peds[i];
    p.ambient = true;
    p.blockA = a; p.blockS = s;
    p.loopInset = rng.range(9.1f, 10.2f);
    p.loopDir = rng.chance(0.5f) ? 1.0f : -1.0f;
    p.loopPos = rng.range(0.0f, loopLength(p));
    p.walkSpeed = rng.range(1.15f, 1.65f);
    p.pos = loopPoint(p, p.loopPos);
    p.heading = dirHeading(loopPoint(p, p.loopPos + p.loopDir) - p.pos);
    p.state = PED_WALK;
    p.animPhase = rng.range(0.0f, TWO_PI);
    return i;
}

// ---- People on paths: joggers going round the park drive, walkers crossing the bridge
float Game::pathLength(int kind) const {
    if (kind == 1) {
        float L = 0.0f;
        for (int i = 0; i < World::DRIVE_POINTS; ++i) L += (world.parkDrive[(i + 1) % World::DRIVE_POINTS] - world.parkDrive[i]).len();
        return L;
    }
    float edge = World::ROAD_HALF + World::SIDEWALK + 2.0f;
    return (world.avenueX(World::RIVER_COL + 1) - edge) - (world.avenueX(World::RIVER_COL) + edge) + 2.0f * edge;
}

Vec2 Game::pathPoint(int kind, float s, float side) const {
    if (kind == 1) {
        float L = pathLength(1);
        s = fmodf(s, L);
        if (s < 0.0f) s += L;
        for (int i = 0; i < World::DRIVE_POINTS; ++i) {
            Vec2 a = world.parkDrive[i], b = world.parkDrive[(i + 1) % World::DRIVE_POINTS];
            float l = (b - a).len();
            if (s <= l) return a + (b - a) * (s / l) + (b - a).normalized().right() * side;
            s -= l;
        }
        return world.parkDrive[0];
    }
    // Bridge walkway from 1st Ave's sidewalk to Front St's, on the north or south side
    float x0 = world.avenueX(World::RIVER_COL) + World::ROAD_HALF + 1.5f;
    float L = pathLength(2);
    s = clampf(s, 0.0f, L);
    return Vec2(x0 + s, world.streetZ(kind == 3 ? World::BRIDGE2_S : World::BRIDGE_S) + side);
}

int Game::spawnPathPed(int kind) {
    float L = pathLength(kind);
    float s0 = rng.range(0.0f, L);
    float side = kind == 1 ? rng.range(-3.0f, 3.0f) : (rng.chance(0.5f) ? 1.0f : -1.0f) * (World::ROAD_HALF + 1.6f);
    int i = spawnPed(pathPoint(kind, s0, side), 0.0f, 0.03f);
    if (i < 0) return -1;
    Ped& p = peds[i];
    p.ambient = true;
    attachToSidewalk(p);   // somewhere to go if they get scared off the path
    p.state = PED_PATH;
    p.pathKind = (uint8_t)kind;
    p.pathPos = s0;
    p.pathSide = side;
    p.loopDir = rng.chance(0.5f) ? 1.0f : -1.0f;
    p.pos = pathPoint(kind, s0, side);
    p.walkSpeed = kind == 1 ? rng.range(2.6f, 3.3f) : rng.range(1.2f, 1.6f);   // joggers / walkers
    if (kind == 1) {
        // Running clothes: a tee or a hoodie and sneakers
        p.outfit = rng.chance(0.5f) ? OUTFIT_TEE : OUTFIT_HOODIE;
        if (p.female) p.outfit = OUTFIT_F_TOP;
        p.shoes = SHOES_SNEAKER;
    }
    p.heading = dirHeading(pathPoint(kind, s0 + p.loopDir, side) - p.pos);
    return i;
}

void Game::manageAmbientPeds() {
    Vec2 me = playerPos();
    int count = 0;
    for (int i = 0; i < MAX_PEDS; ++i) {
        Ped& p = peds[i];
        if (!p.active || !p.ambient) continue;
        bool involved = i == stopPed || i == pursuitPed || i == custodyPed || i == calloutPed;
        if (!involved && (p.pos - me).len() > 175.0f) { p.active = false; continue; }
        count++;
    }
    // Joggers in Central Park and walkers on the bridge when the player is near them
    {
        int joggers = 0, walkers = 0;
        for (int i = 0; i < MAX_PEDS; ++i)
            if (peds[i].active && peds[i].state == PED_PATH) { if (peds[i].pathKind == 1) joggers++; else walkers++; }
        float parkD = (world.parkDrive[0] - me).len();
        for (int k = 0; k < World::DRIVE_POINTS; k += 4) parkD = minf(parkD, (world.parkDrive[k] - me).len());
        float midX = (world.avenueX(World::RIVER_COL) + world.avenueX(World::RIVER_COL + 1)) * 0.5f;
        float dz1 = absf(me.z - world.streetZ(World::BRIDGE_S)), dz2 = absf(me.z - world.streetZ(World::BRIDGE2_S));
        int bridgeKind = dz1 < dz2 ? 2 : 3;
        float bridgeD = maxf(0.0f, absf(me.x - midX) - 240.0f) + minf(dz1, dz2);
        float fewer = (lateNight() ? 0.3f : 1.0f) * (1.0f - 0.7f * weather.rain);
        if (parkD < 160.0f && joggers < (int)(7 * fewer)) { int j = spawnPathPed(1); if (j >= 0 && (peds[j].pos - me).len() > 175.0f) peds[j].active = false; }
        if (bridgeD < 160.0f && walkers < (int)(4 * fewer)) { int j = spawnPathPed(bridgeKind); if (j >= 0 && (peds[j].pos - me).len() > 175.0f) peds[j].active = false; }
    }
    // Fewer people out late at night or in the rain
    float crowd = (lateNight() ? 0.45f : 1.0f) * (1.0f - 0.5f * weather.rain);
    int target = (int)(AMBIENT_PEDS * crowd + 0.5f);
    if (count > target) {
        // Thin the crowd: someone out of sight heads home
        for (int i = 0; i < MAX_PEDS; ++i) {
            Ped& p = peds[i];
            bool involved = i == stopPed || i == pursuitPed || i == custodyPed || i == calloutPed;
            if (!p.active || !p.ambient || involved || p.state != PED_WALK || (p.pos - me).len() < 60.0f) continue;
            if (world.lineBlocked(me, p.pos) || (p.pos - me).len() > 110.0f) { p.active = false; break; }
        }
    }
    if (count >= target) return;
    // Spawn on a block 40-150 m away (a few per frame at most).
    for (int tries = 0; tries < 6; ++tries) {
        int a = world.avenueIndexAt(me.x) + rng.rangeInt(-2, 1), s = (int)floorf(me.z / World::STREET_SPACING) + rng.rangeInt(-3, 2);
        if (!world.walkableBlock(a, s)) continue;
        Vec2 c((world.avenueX(a) + world.avenueX(a + 1)) * 0.5f, (world.streetZ(s) + world.streetZ(s + 1)) * 0.5f);
        float d = (c - me).len();
        if (d < 40.0f || d > 160.0f) continue;
        int i = spawnAmbientPed(a, s);
        if (i >= 0 && (peds[i].pos - me).len() < 30.0f) peds[i].active = false;  // don't pop in right next to the player
        return;
    }
}

bool Game::crossingAllowed(const Vec2& from, const Vec2& to) const {
    Vec2 d = to - from;
    // Walking north-south crosses a cross street: go with the avenue's green, and vice versa.
    if (absf(d.z) > absf(d.x)) return signals.avenue == SIGNAL_GREEN && signals.avenueLeft > 5.0f;
    return signals.street == SIGNAL_GREEN && signals.streetLeft > 5.0f;
}

// Walking between a room and the street goes through its door.
Vec2 Game::routeVia(const Vec2& from, const Vec2& to) const {
    int a = world.interiorAt(from), b = world.interiorAt(to);
    if (a == b) return to;
    const Interior& r = world.interiors[a >= 0 ? a : b];
    Vec2 door = r.doorPos();
    Vec2 outside = door - r.inward * 1.0f, inside = door + r.inward * 1.0f;
    bool leaving = a >= 0;
    Vec2 first = leaving ? inside : outside, second = leaving ? outside : inside;
    // Line up with the door first, then walk through it.
    if ((from - first).len() > 0.6f && (from - door).dot(r.inward) * (leaving ? 1.0f : -1.0f) > 0.9f) return first;
    return second;
}

void Game::panicNear(const Vec2& where, float radius) {
    for (int i = 0; i < MAX_PEDS; ++i) {
        Ped& p = peds[i];
        if (!p.active || !p.ambient) continue;
        if (p.state != PED_WALK && p.state != PED_IDLE && p.state != PED_WAIT_CROSS && p.state != PED_WATCH && p.state != PED_CROSSING && p.state != PED_PATH) continue;
        float d = (p.pos - where).len();
        if (d > radius) continue;
        p.state = PED_PANIC;
        p.danger = where;
        p.timer = rng.range(4.0f, 8.0f);
        p.stateTimer = 0.0f;
        if (d < 15.0f && i % 3 == 0 && (p.pos - playerPos()).len() < 25.0f) say("Bystander: \"Oh my God!\"");
    }
}

void Game::updateAmbientPed(int i, float dt) {
    Ped& p = peds[i];
    const Ped& me = peds[playerPed];

    // ---- Get out of the way of cars bearing down on them
    if (p.dodgeTimer > 0.0f) {
        p.dodgeTimer -= dt;
        movePed(p, p.dodgeDir, 5.0f, dt);
        return;
    }
    for (int v = 0; v < MAX_VEHICLES && p.ambient; ++v) {
        const Vehicle& car = vehicles[v];
        if (!car.active || car.speed() < 4.0f) continue;
        Vec2 rel = p.pos - car.pos;
        if (rel.lenSq() > 400.0f) continue;
        Vec2 fwd = car.vel.normalized();
        float along = rel.dot(fwd), lat = rel.dot(fwd.right());
        if (along > 0.0f && along < 3.0f + car.speed() * 0.6f && absf(lat) < 1.9f) {
            // Jump to the side away from the car's path, unless there's a wall there
            Vec2 side = fwd.right() * (lat >= 0.0f ? 1.0f : -1.0f);
            if (world.lineBlocked(p.pos, p.pos + side * 2.6f)) side = side * -1.0f;
            p.dodgeDir = side;
            p.dodgeTimer = 0.6f;
            p.state = PED_PANIC;
            p.danger = car.pos;
            p.timer = rng.range(2.5f, 4.0f);
            return;
        }
    }
    // ---- React to fleeing suspects tearing past
    if (pursuit && pursuitVehicle >= 0 && p.state != PED_PANIC) {
        if ((vehicles[pursuitVehicle].pos - p.pos).len() < 28.0f) {
            p.state = PED_PANIC; p.danger = vehicles[pursuitVehicle].pos; p.timer = rng.range(3.0f, 6.0f);
        }
    }
    // ---- Bumped by the officer
    if (me.vehicle < 0 && (me.pos - p.pos).len() < 0.75f && me.vel.len() > 2.5f && p.state == PED_WALK) {
        p.dodgeDir = (p.pos - me.pos).normalized();
        p.dodgeTimer = 0.25f;
        if (rng.chance(0.5f)) say("Pedestrian: \"Hey, watch it!\"");
    }
    // ---- Keep a little personal space
    for (int j = 0; j < MAX_PEDS; ++j) {
        if (j == i || !peds[j].active || peds[j].vehicle >= 0) continue;
        Vec2 d = p.pos - peds[j].pos;
        float l = d.len();
        if (l < 0.6f && l > 1e-3f) p.pos += d * ((0.6f - l) * 0.5f / l);
    }

    switch (p.state) {
    case PED_PATH: {
        // Joggers and walkers say hello to the officer once as they pass
        if (p.waveTimer > 0.0f) p.waveTimer -= dt;
        else if (!p.waved && !playerInCar() && (me.pos - p.pos).len() < 9.0f &&
                 headingDir(p.heading).dot((me.pos - p.pos).normalized()) > 0.4f && rng.chance(dt * 2.0f)) {
            p.waved = true;
            p.waveTimer = 1.6f;
            int m = gameMinutes() % 1440;
            const char* when = m < 12 * 60 ? "Morning" : (m < 18 * 60 ? "Afternoon" : "Evening");
            if (p.pathKind == 1) say("Jogger: \"%s, officer!\"", when);
            else say("Pedestrian: \"%s. Nice night for a walk, huh?\"", when);
        }
        // Follow the path; bridge walkers turn around at the ends
        p.pathPos += p.loopDir * p.walkSpeed * dt;
        if (p.pathKind >= 2) {
            float L = pathLength(2);
            if (p.pathPos < 0.0f || p.pathPos > L) { p.loopDir = -p.loopDir; p.pathPos = clampf(p.pathPos, 0.0f, L); }
        }
        Vec2 ahead = pathPoint(p.pathKind, p.pathPos + p.loopDir * 2.0f, p.pathSide);
        Vec2 d = ahead - p.pos;
        if (d.len() > 0.05f) movePed(p, d.normalized(), p.walkSpeed, dt);
        break;
    }
    case PED_WALK: {
        // Gawk at police scenes nearby (the player's, or an AI unit's)
        if (p.stateTimer > 3.0f && fmodf(p.stateTimer, 2.0f) < dt) {
            for (int v = 0; v < MAX_VEHICLES; ++v) {
                const Vehicle& c = vehicles[v];
                if (!c.active || !isPoliceModel(c.model) || !c.lightsOn || c.speed() > 1.0f) continue;
                float d = (c.pos - p.pos).len();
                if (d < 22.0f && rng.chance(0.35f)) {
                    p.state = PED_WATCH; p.danger = c.pos; p.timer = rng.range(5.0f, 12.0f); p.stateTimer = 0.0f;
                    return;
                }
            }
            if (rng.chance(0.06f)) { p.state = PED_IDLE; p.timer = rng.range(3.0f, 8.0f); p.stateTimer = 0.0f; return; }
        }
        float L = loopLength(p);
        float x0, z0, x1, z1;
        blockRect(world, p.blockA, p.blockS, p.loopInset, &x0, &z0, &x1, &z1);
        float w = x1 - x0, h = z1 - z0;
        const float corners[4] = {0.0f, w, w + h, 2.0f * w + h};
        float before = p.loopPos;
        Vec2 onPath = loopPoint(p, p.loopPos);
        if ((onPath - p.pos).len() < 1.5f) p.loopPos += p.loopDir * p.walkSpeed * dt;
        if (p.loopPos < 0.0f) { p.loopPos += L; before += L; }
        if (p.loopPos >= L) { p.loopPos -= L; before -= L; }
        // Reached a corner? Maybe cross to the next block.
        for (int c = 0; c < 4; ++c) {
            float cp = corners[c];
            bool passed = p.loopDir > 0 ? (before < cp && p.loopPos >= cp) : (before > cp && p.loopPos <= cp);
            if (!passed || !rng.chance(0.4f)) continue;
            Vec2 corner = loopPoint(p, cp);
            // Options: across the street (north/south) or across the avenue (east/west)
            int na = p.blockA, ns = p.blockS;
            bool north = c == 0 || c == 1, west = c == 0 || c == 3;
            bool crossStreet = rng.chance(0.5f);
            Vec2 dest = corner;
            float gapZ = 2.0f * p.loopInset, gapX = 2.0f * p.loopInset;
            if (crossStreet) { ns += north ? -1 : 1; dest.z += north ? -gapZ : gapZ; }
            else { na += west ? -1 : 1; dest.x += west ? -gapX : gapX; }
            if (!world.walkableBlock(na, ns)) continue;
            p.target = dest;
            p.state = PED_WAIT_CROSS;
            p.stateTimer = 0.0f;
            p.timer = (float)(na * 100 + ns);   // remember the destination block
            p.pos = corner;
            return;
        }
        Vec2 ahead = loopPoint(p, p.loopPos + p.loopDir * 1.5f);
        movePed(p, (ahead - p.pos).normalized(), p.walkSpeed, dt);
        break;
    }
    case PED_WAIT_CROSS: {
        Vec2 d = p.target - p.pos;
        p.heading = dirHeading(d);
        bool jaywalker = (i % 7) == 0;
        bool roadClear = true;
        for (int v = 0; v < MAX_VEHICLES && roadClear; ++v)
            if (vehicles[v].active && vehicles[v].speed() > 2.0f && (vehicles[v].pos - (p.pos + d * 0.5f)).len() < 30.0f) roadClear = false;
        if (crossingAllowed(p.pos, p.target) || (jaywalker && roadClear && p.stateTimer > 1.0f)) {
            p.state = PED_CROSSING;
            p.stateTimer = 0.0f;
        } else if (p.stateTimer > 50.0f) {
            p.loopDir = -p.loopDir;
            attachToSidewalk(p);
        } else {
            movePed(p, Vec2(0, 0), 0.0f, dt);
        }
        break;
    }
    case PED_CROSSING: {
        Vec2 d = p.target - p.pos;
        if (d.len() < 0.5f) {
            int code = (int)(p.timer + 0.5f);
            p.blockA = code / 100; p.blockS = code % 100;
            float keepDir = p.loopDir;
            attachToSidewalk(p);
            p.loopDir = keepDir;
            break;
        }
        // Hurry when the light is about to change or a car is close
        float spd = p.walkSpeed * 1.15f;
        if (!crossingAllowed(p.pos - d, p.target)) spd = 2.6f;
        movePed(p, d.normalized(), spd, dt);
        if (p.stateTimer > 25.0f) attachToSidewalk(p);
        break;
    }
    case PED_IDLE:
        p.timer -= dt;
        movePed(p, Vec2(0, 0), 0.0f, dt);
        if (p.timer <= 0.0f) attachToSidewalk(p);
        break;
    case PED_WATCH: {
        p.timer -= dt;
        Vec2 d = p.danger - p.pos;
        p.heading = wrapAngle(p.heading + wrapAngle(dirHeading(d) - p.heading) * minf(1.0f, dt * 3.0f));
        movePed(p, Vec2(0, 0), 0.0f, dt);
        if (p.timer <= 0.0f) attachToSidewalk(p);
        break;
    }
    case PED_PANIC: {
        p.timer -= dt;
        // Run along the sidewalk, in whichever direction takes them away from the danger
        if (p.stateTimer < dt * 1.5f) {
            Vec2 fwdPt = loopPoint(p, p.loopPos + 3.0f), backPt = loopPoint(p, p.loopPos - 3.0f);
            p.loopDir = (fwdPt - p.danger).len() > (backPt - p.danger).len() ? 1.0f : -1.0f;
        }
        Vec2 away = p.pos - p.danger;
        if (away.len() < 6.0f || world.onRoad(p.pos)) {
            movePed(p, away.normalized(), 4.8f, dt);
        } else {
            p.loopPos += p.loopDir * 4.8f * dt;
            Vec2 ahead = loopPoint(p, p.loopPos + p.loopDir * 1.5f);
            movePed(p, (ahead - p.pos).normalized(), 4.8f, dt);
        }
        if (p.timer <= 0.0f) {
            float keep = p.loopDir;
            attachToSidewalk(p);
            p.loopDir = keep;
        }
        break;
    }
    case PED_COMMUTER: {
        Vec2 goal = p.target;
        if (p.pathKind == 2) {
            // Off the train: up the nearest stairs and back into the city
            int st = world.stationAt(p.pos, 3.0f);
            if (!p.underground && !world.inStair(p.pos, 0)) { p.ambient = true; attachToSidewalk(p); break; }
            if (st < 0) st = 0;
            float best = 1e30f;
            Vec2 exitPt = p.pos;
            for (int i = 0; i < 2; ++i) {
                Vec2 t = world.stairTop(st, i);
                if ((t - p.pos).lenSq() < best) { best = (t - p.pos).lenSq(); exitPt = t - world.stairDir(st, i) * 3.0f; }
            }
            goal = levelRoute(p, exitPt, false);
        }
        Vec2 d = goal - p.pos;
        if (d.len() > 0.35f) movePed(p, d.normalized(), p.walkSpeed, dt);
        else {
            movePed(p, Vec2(0, 0), 0.0f, dt);
            if (p.pathKind == 1) { p.active = false; break; }   // stepped onto the train
            if (p.pathKind == 0) {
                Vec2 look = p.danger - p.pos;
                if (look.len() > 0.1f) p.heading = wrapAngle(p.heading + wrapAngle(dirHeading(look) - p.heading) * minf(1.0f, dt * 2.0f));
            }
        }
        break;
    }
    case PED_UNIT: {
        // K-9 handler and dog: go to the target, then face what they're watching
        Vec2 d = p.target - p.pos;
        if (d.len() > 0.4f) movePed(p, d.normalized(), p.walkSpeed, dt);
        else {
            movePed(p, Vec2(0, 0), 0.0f, dt);
            Vec2 look = p.danger - p.pos;
            if (look.len() > 0.1f) p.heading = wrapAngle(p.heading + wrapAngle(dirHeading(look) - p.heading) * minf(1.0f, dt * 4.0f));
        }
        break;
    }
    case PED_PARTNER: {
        Vec2 goal = p.target;
        // Following the officer on foot: take the way they took around obstacles
        if (!p.underground && (p.target - peds[playerPed].pos).len() < 4.0f && (p.target - p.pos).len() > 1.0f) goal = followVia(p.pos, p.target);
        Vec2 d = goal - p.pos;
        if (d.len() > 0.5f) movePed(p, d.normalized(), p.walkSpeed, dt);
        else {
            movePed(p, Vec2(0, 0), 0.0f, dt);
            // Idle: face what matters (the stopped car / person, or where the officer looks)
            Vec2 look = stopPed >= 0 ? peds[stopPed].pos - p.pos : headingDir(camYaw);
            if (look.len() > 0.1f) p.heading = wrapAngle(p.heading + wrapAngle(dirHeading(look) - p.heading) * minf(1.0f, dt * 3.0f));
        }
        break;
    }
    case PED_GOTO: {
        Vec2 d = p.target - p.pos;
        if (d.len() > 0.4f) movePed(p, d.normalized(), 1.5f, dt);
        else movePed(p, Vec2(0, 0), 0.0f, dt);
        break;
    }
    default:
        break;
    }
}
