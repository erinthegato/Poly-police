// AI drivers: follow lanes on the street grid, yield to sirens, pull over, flee and chase.
#include "Game.h"

static Node stepNode(const Node& n, int dir) {
    Node r = n;
    if (dir == 0) r.a++; else if (dir == 1) r.a--; else if (dir == 2) r.s++; else r.s--;
    return r;
}

static bool sameNode(const Node& a, const Node& b) { return a.a == b.a && a.s == b.s; }

void Game::initAiOnLane(int v, const Node& from, const Node& to) {
    AiDriver& d = ai[v];
    d.mode = DRIVE_CRUISE;
    d.from = from;
    d.to = to;
    d.next = pickNextNode(v, from, to);
    d.laneOffset = d.targetOffset = World::LANE_OFFSET;
    d.cruiseSpeed = SPEED_LIMIT;
    d.timer = d.stuckTimer = d.reverseTimer = d.yieldTimer = d.waitTimer = 0;
    d.chaseTarget = -1;
    d.drunk = false;
    d.weavePhase = rng.range(0, TWO_PI);
}

Node Game::pickNextNode(int v, const Node& from, const Node& to) {
    const AiDriver& d = ai[v];
    Node options[4];
    int count = 0;
    for (int dir = 0; dir < 4; ++dir) {
        Node n = stepNode(to, dir);
        if (!world.validNode(n) || sameNode(n, from)) continue;
        options[count++] = n;
    }
    if (count == 0) return from;  // dead end: U-turn

    if (d.mode == DRIVE_FLEE || d.mode == DRIVE_CHASE) {
        // Flee: go where the police are not. Chase: go toward the target.
        Vec2 ref = d.mode == DRIVE_FLEE ? playerPos()
                                        : (d.chaseTarget >= 0 ? vehicles[d.chaseTarget].pos : playerPos());
        int best = 0;
        float bestScore = -1e9f;
        for (int i = 0; i < count; ++i) {
            float dist = (world.nodePos(options[i]) - ref).len();
            float s = d.mode == DRIVE_FLEE ? dist : -dist;
            s += rng.range(0.0f, d.mode == DRIVE_FLEE ? 60.0f : 10.0f);  // a little unpredictability
            if (s > bestScore) { bestScore = s; best = i; }
        }
        return options[best];
    }
    // Cruise: mostly go straight, sometimes turn.
    Vec2 dirIn = (world.nodePos(to) - world.nodePos(from)).normalized();
    for (int i = 0; i < count; ++i) {
        Vec2 dirOut = (world.nodePos(options[i]) - world.nodePos(to)).normalized();
        if (dirIn.dot(dirOut) > 0.9f && rng.chance(0.6f)) return options[i];
    }
    return options[rng.next() % count];
}

// Low-level driving: steer toward a point and hold a speed.
void Game::steerToward(int v, const Vec2& target, float targetSpeed, float dt) {
    Vehicle& car = vehicles[v];
    AiDriver& d = ai[v];
    VehicleControls c;
    Vec2 to = target - car.pos;
    float angle = wrapAngle(dirHeading(to) - car.heading);
    float vLong = car.forwardSpeed();

    if (d.reverseTimer > 0.0f) {
        // Backing out of a stuck position: reverse with opposite steering.
        d.reverseTimer -= dt;
        c.brake = 1.0f;
        c.steer = -signf(angle);
        car.controls = c;
        return;
    }

    c.steer = clampf(angle * 2.2f, -1.0f, 1.0f);
    // Slow down for sharp steering.
    float sharp = absf(angle);
    if (sharp > 0.5f) targetSpeed = minf(targetSpeed, maxf(4.0f, 14.0f - sharp * 10.0f));
    float err = targetSpeed - vLong;
    if (err > 0.0f) c.throttle = clampf(err * 0.3f, 0.0f, 1.0f);
    else if (targetSpeed < 0.3f && absf(vLong) < 0.6f) c.handbrake = true;  // stopped: hold it there
    else if (vLong < 2.0f) c.handbrake = true;  // gentle stop without engaging reverse
    else c.brake = clampf(-err * 0.18f, 0.0f, 1.0f);
    if (targetSpeed < 0.3f && absf(vLong) < 0.6f) c.throttle = 0.0f;
    car.controls = c;

    // Stuck detection (blocked by a wall or a car).
    if (targetSpeed > 4.0f && car.speed() < 0.8f) {
        d.stuckTimer += dt;
        if (d.stuckTimer > (d.mode == DRIVE_FLEE ? 1.0f : 3.0f)) { d.reverseTimer = 1.3f; d.stuckTimer = 0; }
    } else {
        d.stuckTimer = 0.0f;
    }
}

void Game::updateAi(int v, float dt) {
    Vehicle& car = vehicles[v];
    AiDriver& d = ai[v];
    d.timer += dt;

    if (car.driver < 0 || car.disabled() || d.mode == DRIVE_PARKED) {
        car.controls = VehicleControls();
        car.controls.handbrake = true;  // (brake at a standstill would mean reverse)
        return;
    }

    if (d.mode == DRIVE_STOPPED) {
        car.controls = VehicleControls();
        car.controls.handbrake = true;
        return;
    }

    // --- Lane geometry
    Vec2 A = world.nodePos(d.from), B = world.nodePos(d.to);
    Vec2 seg = B - A;
    float segLen = seg.len();
    Vec2 dir = seg * (1.0f / segLen);
    float t = (car.pos - A).dot(dir);
    float remaining = segLen - t;

    Vec2 Bn = world.nodePos(d.next);
    Vec2 dir2 = (Bn - B).normalized();
    bool turning = dir.dot(dir2) < 0.5f;

    // Advance to the next road segment once we're through the intersection.
    float t2 = (car.pos - B).dot(dir2);
    if (remaining < 2.0f || (turning && t2 > -World::ROAD_HALF + 1.0f && remaining < World::ROAD_HALF + 4.0f)) {
        d.from = d.to;
        d.to = d.next;
        d.next = pickNextNode(v, d.from, d.to);
        return;  // recompute next frame with the new segment
    }

    // --- Decide speed and lane offset for the current mode.
    float speed = d.cruiseSpeed;
    d.targetOffset = World::LANE_OFFSET;
    Vec2 fwd = car.forward();

    if (d.mode == DRIVE_CRUISE || d.mode == DRIVE_YIELD) {
        // Yield to a police car with its siren on coming from behind.
        const Vehicle& cop = vehicles[playerCar];
        if (playerInCar() && cop.siren != SIREN_OFF && v != playerCar) {
            Vec2 rel = cop.pos - car.pos;
            float along = rel.dot(fwd), lat = rel.dot(car.right());
            if (along < 0.0f && along > -45.0f && absf(lat) < 7.0f && cop.forward().dot(fwd) > 0.5f) {
                d.mode = DRIVE_YIELD;
                d.yieldTimer = 3.0f;
            }
        }
        if (d.mode == DRIVE_YIELD) {
            d.yieldTimer -= dt;
            d.targetOffset = World::CURB_OFFSET;
            speed = 2.5f;
            if (d.yieldTimer <= 0.0f) d.mode = DRIVE_CRUISE;
        }
        if (d.drunk) {
            // Drunk drivers drift around their lane and change speed.
            d.weavePhase += dt * 0.9f;
            d.targetOffset += sinf(d.weavePhase) * 1.8f;
            speed += sinf(d.weavePhase * 0.7f) * 3.0f;
        }
    } else if (d.mode == DRIVE_PULL_OVER) {
        d.targetOffset = World::CURB_OFFSET;
        // Don't stop inside an intersection.
        bool clearSpot = t > World::ROAD_HALF + 10.0f && remaining > World::ROAD_HALF + 14.0f;
        speed = clearSpot ? 0.0f : 5.0f;
        if (clearSpot && car.speed() < 0.4f && absf(d.laneOffset - World::CURB_OFFSET) < 0.6f) d.mode = DRIVE_STOPPED;
    } else if (d.mode == DRIVE_FLEE) {
        speed = 40.0f;
        d.targetOffset = 0.0f;  // drive down the middle, using both lanes
    } else if (d.mode == DRIVE_CHASE) {
        speed = 42.0f;
        d.targetOffset = 0.0f;
    }

    // Slow before turns (fleeing drivers take them faster).
    if (turning) {
        float cornerSpeed = (d.mode == DRIVE_FLEE || d.mode == DRIVE_CHASE) ? 13.0f : 6.5f;
        float allowed = cornerSpeed + maxf(0.0f, remaining - World::ROAD_HALF) * 0.45f;
        speed = minf(speed, allowed);
    }

    // Brake for anything in front of us.
    for (int o = 0; o < MAX_VEHICLES; ++o) {
        if (o == v || !vehicles[o].active) continue;
        Vec2 rel = vehicles[o].pos - car.pos;
        if (rel.lenSq() > 40.0f * 40.0f) continue;
        float along = rel.dot(fwd), lat = rel.dot(car.right());
        float lane = d.mode == DRIVE_FLEE ? 1.6f : 2.4f;
        if (along > 0.0f && absf(lat) < lane) {
            if (d.mode == DRIVE_FLEE || d.mode == DRIVE_CHASE) {
                // Swerve around instead of stopping.
                if (along < 25.0f && d.chaseTarget != o) d.targetOffset = lat > 0 ? -3.0f : 3.0f;
            } else {
                float gap = along - vehicles[o].spec().length * 0.5f - car.spec().length * 0.5f;
                float safe = maxf(0.0f, (gap - 3.0f) * 0.9f);
                speed = minf(speed, maxf(vehicles[o].forwardSpeed(), 0.0f) + safe * 0.5f);
                if (gap < 3.0f) speed = 0.0f;
            }
        }
    }
    // Don't run over people standing in the road (unless fleeing).
    if (d.mode != DRIVE_FLEE && d.mode != DRIVE_CHASE) {
        for (int i = 0; i < MAX_PEDS; ++i) {
            const Ped& p = peds[i];
            if (!p.active || p.vehicle >= 0) continue;
            Vec2 rel = p.pos - car.pos;
            float along = rel.dot(fwd), lat = rel.dot(car.right());
            // Only people actually in front of the bumper (not someone standing at the window).
            float front = car.spec().length * 0.5f;
            if (along > front && along < 16.0f && absf(lat) < 1.6f) speed = minf(speed, maxf(0.0f, along - front - 2.5f));
        }
    }

    // Simple intersection courtesy: wait if someone is crossing in front of us.
    if (d.mode == DRIVE_CRUISE && remaining < World::ROAD_HALF + 12.0f && remaining > World::ROAD_HALF) {
        bool busy = false;
        for (int o = 0; o < MAX_VEHICLES && !busy; ++o) {
            if (o == v || !vehicles[o].active) continue;
            Vec2 rel = vehicles[o].pos - B;
            if (rel.lenSq() < 9.0f * 9.0f && absf(vehicles[o].forward().dot(dir)) < 0.5f &&
                vehicles[o].speed() > 1.5f)
                busy = true;
        }
        if (busy && d.waitTimer < 4.0f) { d.waitTimer += dt; speed = 0.0f; }
        else if (!busy) d.waitTimer = 0.0f;
    }

    // --- Chasing: aim straight at the suspect when close.
    Vec2 target;
    if (d.mode == DRIVE_CHASE && d.chaseTarget >= 0 && vehicles[d.chaseTarget].active) {
        const Vehicle& tgt = vehicles[d.chaseTarget];
        float dist = (tgt.pos - car.pos).len();
        if (dist < 45.0f && !world.lineBlocked(car.pos, tgt.pos)) {
            target = tgt.pos + tgt.vel * 0.4f;
            speed = tgt.speed() + 6.0f;
            if (tgt.speed() < 2.0f) speed = minf(speed, maxf(0.0f, dist - 8.0f) * 0.6f);  // box in, don't ram a stopped car
            steerToward(v, target, speed, dt);
            return;
        }
    }

    // --- Follow the lane: aim at a point ahead of us.
    d.laneOffset = approach(d.laneOffset, d.targetOffset, dt * 2.0f);
    float look = 7.0f + car.speed() * 0.6f;
    if (t + look < segLen) {
        target = A + dir * (t + look) + dir.right() * d.laneOffset;
    } else {
        float extra = t + look - segLen;
        target = B + dir2 * extra + dir2.right() * d.laneOffset;
    }
    steerToward(v, target, speed, dt);
}
