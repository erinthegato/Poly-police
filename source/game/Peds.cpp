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

    // Bump into buildings and cars.
    world.collideCircle(p.pos, 0.35f, 0);
    for (int v = 0; v < MAX_VEHICLES; ++v) {
        if (!vehicles[v].active) continue;
        Vec2 c[2];
        float r;
        vehicles[v].collisionCircles(c, &r);
        for (int i = 0; i < 2; ++i) {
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
                    events.crash = maxf(events.crash, closing * 0.5f);
                    if (p.isPlayer) say("*You're hit by a car!*");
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
    p.pos = car.driverDoorPos();
    p.heading = car.heading - PI * 0.5f;
    p.vel = Vec2(0, 0);
    p.vehicle = -1;
    p.state = PED_STANDING;
    car.controls = VehicleControls();
}

void Game::enterVehicleAsDriver(int pedIdx, int v) {
    Ped& p = peds[pedIdx];
    Vehicle& car = vehicles[v];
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

        case PED_TACKLED:
            p.vel = Vec2(0, 0);
            if (p.stateTimer > 4.0f) {
                // Got back up before being cuffed.
                p.state = PED_FLEEING;
                p.stateTimer = 0;
                say("Suspect: \"Get off me!\"");
            }
            break;

        case PED_CUFFED: {
            // Walk behind the officer.
            Vec2 spot = player.pos - headingDir(player.heading) * 1.2f + headingDir(player.heading).right() * 0.4f;
            Vec2 to = spot - p.pos;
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
