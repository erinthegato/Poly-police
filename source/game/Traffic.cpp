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
    d.role = ROLE_CIVILIAN;
    d.redRunner = rng.chance(lateNight() ? 0.12f : 0.06f);   // more of them after midnight
    d.overtaking = false;
    d.blockedTimer = d.honkTimer = d.stopClock = d.hideTimer = 0.0f;
    d.stopTarget = -1;
    d.sawRedLightRun = false;
    d.racer = false;
    d.stuckCount = 0;
    d.sceneTimer = 0.0f;
    d.order = ORD_NONE;
    d.orderTimer = 0.0f;
    d.toHospital = false;
}

Node Game::pickNextNode(int v, const Node& from, const Node& to) {
    const AiDriver& d = ai[v];
    Node options[4];
    int count = 0;
    for (int dir = 0; dir < 4; ++dir) {
        Node n = stepNode(to, dir);
        if (!world.linkExists(to, n) || sameNode(n, from)) continue;
        options[count++] = n;
    }
    if (count == 0) return from;  // dead end: U-turn

    if (d.mode == DRIVE_FLEE || d.mode == DRIVE_CHASE || d.mode == DRIVE_RESPOND) {
        // Flee: go where the police are not. Chase / respond: go toward the target.
        Vec2 ref = d.mode == DRIVE_FLEE ? playerPos()
                 : d.mode == DRIVE_RESPOND ? d.respondPos
                 : (d.chaseTarget >= 0 ? vehicles[d.chaseTarget].pos : playerPos());
        int best = 0;
        float bestScore = -1e9f;
        for (int i = 0; i < count; ++i) {
            float dist = (world.nodePos(options[i]) - ref).len();
            float s = d.mode == DRIVE_FLEE ? dist : -dist;
            s += rng.range(0.0f, d.mode == DRIVE_FLEE ? 60.0f : (d.mode == DRIVE_RESPOND ? 1.0f : 10.0f));  // a little unpredictability
            if (s > bestScore) { bestScore = s; best = i; }
        }
        return options[best];
    }
    // Cruise: mostly go straight, sometimes turn.
    Vec2 dirIn = (world.nodePos(to) - world.nodePos(from)).normalized();
    for (int i = 0; i < count; ++i) {
        Vec2 dirOut = (world.nodePos(options[i]) - world.nodePos(to)).normalized();
        if (dirIn.dot(dirOut) > 0.9f && rng.chance(d.racer ? 0.92f : 0.6f)) return options[i];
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
    const float wanted = targetSpeed;   // before slowing for the steering angle (for stuck detection)
    // Slow down for sharp steering.
    float sharp = absf(angle);
    if (sharp > 0.5f) targetSpeed = minf(targetSpeed, maxf(4.0f, 14.0f - sharp * 10.0f));
    float err = targetSpeed - vLong;
    if (err > 0.0f) c.throttle = clampf(err * 0.3f, 0.0f, 1.0f);
    else if (targetSpeed < 0.3f && absf(vLong) < 0.6f) c.handbrake = true;  // stopped: hold it there
    else if (vLong < 2.0f) c.handbrake = true;  // gentle stop without engaging reverse
    else c.brake = clampf(-err * 0.18f, 0.0f, 1.0f);
    if (targetSpeed < 0.3f && absf(vLong) < 0.6f) c.throttle = 0.0f;
    // Bridge ramps: more gas going up, cover the brake coming down.
    float slope = world.slopeAlong(car.pos, car.forward());
    if (slope > 0.01f && err > -0.5f) c.throttle = clampf(c.throttle + slope * 4.0f, 0.0f, 1.0f);
    if (slope < -0.01f && err < 1.5f && vLong > 2.0f) { c.throttle = 0.0f; c.brake = maxf(c.brake, clampf(-slope * 3.0f, 0.0f, 0.5f)); }
    car.controls = c;

    // Stuck detection (blocked by a wall or a car).
    if (wanted > 3.0f && car.speed() < 0.8f) {
        d.stuckTimer += dt;
        if (d.stuckTimer > (d.mode == DRIVE_FLEE ? 1.0f : 3.0f)) {
            d.reverseTimer = 1.3f + 0.6f * minf((float)d.stuckCount, 3.0f);   // back out further each try
            d.stuckTimer = 0;
            d.stuckCount++;
        }
    } else {
        d.stuckTimer = 0.0f;
        if (car.speed() > 3.0f) d.stuckCount = 0;
    }
}

// ---------------------------------------------------------------- traffic lights
// One cycle for the whole district: avenues 20 s green, cross streets 18 s green.
SignalPhase signalPhase(float time) {
    const float CYCLE = 46.0f;
    float t = fmodf(time, CYCLE);
    SignalPhase p;
    p.avenue = SIGNAL_RED; p.street = SIGNAL_RED;
    p.avenueLeft = p.streetLeft = 0.0f;
    if (t < 20.0f) { p.avenue = SIGNAL_GREEN; p.avenueLeft = 20.0f - t; }
    else if (t < 23.0f) { p.avenue = SIGNAL_YELLOW; p.avenueLeft = 23.0f - t; }
    else if (t >= 24.0f && t < 42.0f) { p.street = SIGNAL_GREEN; p.streetLeft = 42.0f - t; }
    else if (t >= 42.0f && t < 45.0f) { p.street = SIGNAL_YELLOW; p.streetLeft = 45.0f - t; }
    return p;
}

void Game::honk(int v) {
    AiDriver& d = ai[v];
    if (d.honkTimer > 0.0f) return;
    d.honkTimer = rng.range(3.0f, 6.0f);
    events.honks++;
    events.honkDistance = minf(events.honkDistance, (vehicles[v].pos - playerPos()).len());
}

// Highest speed allowed by the light at the next intersection.
float Game::signalLimit(int v, const Vec2& dir, float remaining, float speed) {
    AiDriver& d = ai[v];
    Vehicle& car = vehicles[v];
    if (d.mode == DRIVE_FLEE || d.mode == DRIVE_CHASE) return 1e9f;
    if (isEmergencyModel(car.model) && car.siren != SIREN_OFF) return 1e9f;
    bool avenue = absf(dir.z) > 0.5f;
    int state = avenue ? signals.avenue : signals.street;
    float stopLine = World::ROAD_HALF + 3.4f;
    // Measured from the front bumper, so a 12 m bus stops at the line just like a sedan.
    float toLine = remaining - stopLine - (car.spec().length * 0.5f - 2.4f);
    if (toLine < -4.0f) return 1e9f;                 // really in the intersection: clear it
    if (state == SIGNAL_GREEN) return 1e9f;
    if (state == SIGNAL_YELLOW && toLine < speed * 1.3f) return 1e9f;   // too close to stop: go
    if (d.redRunner && toLine < speed * 2.5f) {
        // Running the light. If the officer sees it, it's a ticket.
        if (toLine < 1.0f && !d.sawRedLightRun && car.driver >= 0 && state == SIGNAL_RED) {
            float dist = (car.pos - playerPos()).len();
            if (dist < 70.0f && !world.lineBlocked(playerPos(), car.pos)) {
                d.sawRedLightRun = true;
                peds[car.driver].profile.ranRedLight = true;
                char col[16];
                colorName(car.color, col, sizeof(col));
                notice(0, "You saw a %s %s run a red light.", col, modelName(car.model));
            }
        }
        return 1e9f;
    }
    if (toLine < 1.5f) return 0.0f;
    return maxf(0.0f, (toLine - 1.5f) * 0.6f);
}

void Game::updateAi(int v, float dt) {
    Vehicle& car = vehicles[v];
    AiDriver& d = ai[v];
    d.timer += dt;
    if (d.honkTimer > 0.0f) d.honkTimer -= dt;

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
    if (d.mode == DRIVE_COP_STOP) { updatePatrol(v, dt); return; }
    if (d.mode == DRIVE_LOT) {
        // Walking pace through the gate; then off into traffic, or parked in the bay
        Vec2 target = d.lotPath[d.lotStep];
        bool last = d.lotStep == d.lotCount - 1;
        float dist = (target - car.pos).len();
        if (dist < (last ? 0.8f : 2.2f)) {
            if (!last) { d.lotStep++; return; }
            if (d.lotExit) initAiOnLane(v, d.exitFrom, d.exitTo);
            else { d.mode = DRIVE_PARKED; car.controls = VehicleControls(); car.controls.handbrake = true; }
            return;
        }
        // Pulling out of the lot: wait at the sidewalk for a gap in the traffic coming along the lane
        if (d.lotExit && d.lotStep == 2) {
            Vec2 lane = d.lotPath[3], up = (world.nodePos(d.exitTo) - world.nodePos(d.exitFrom)).normalized();
            bool clear = true;
            for (int o = 0; o < MAX_VEHICLES && clear; ++o) {
                const Vehicle& w = vehicles[o];
                if (o == v || !w.active) continue;
                Vec2 rel = w.pos - lane;
                float along = rel.dot(up), lat = absf(rel.dot(up.right()));
                if (lat < 3.5f && along > -40.0f && along < 8.0f && (along > -12.0f || w.vel.dot(up) > 1.0f)) clear = false;
            }
            if (!clear && (car.pos - d.lotPath[2]).len() < 6.0f) {
                car.controls = VehicleControls();
                car.controls.handbrake = true;
                d.waitTimer += dt;
                if (d.waitTimer < 20.0f) return;   // (after a long wait, nose out anyway)
            }
        }
        steerToward(v, target, last ? minf(3.0f, dist) : 3.5f, dt);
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

    float t2 = (car.pos - B).dot(dir2);
    // Long vehicles swing wide on right turns (the near lane is a tight corner): start the turn later.
    bool rightTurn = turning && dir2.dot(dir.right()) > 0.5f;
    float turnIn = World::ROAD_HALF + 4.0f;
    if (rightTurn && car.spec().length > 6.0f) turnIn = World::ROAD_HALF + 4.0f - (car.spec().length - 5.0f) * 0.9f;
    // Left turns cross the oncoming lane: pull well into the intersection first instead of cutting the corner
    bool leftTurn = turning && dir2.dot(dir.right()) < -0.5f;
    if (leftTurn) turnIn = World::ROAD_HALF + 1.5f;
    if (remaining < 2.0f || (turning && t2 > -World::ROAD_HALF + 1.0f && remaining < turnIn)) {
        d.from = d.to;
        d.to = d.next;
        d.next = pickNextNode(v, d.from, d.to);
        d.overtaking = false;
        return;
    }

    float speed = d.cruiseSpeed;
    d.targetOffset = World::LANE_OFFSET;
    Vec2 fwd = car.forward(), rgt = car.right();
    bool emergency = d.mode == DRIVE_FLEE || d.mode == DRIVE_CHASE || d.mode == DRIVE_RESPOND;

    if (d.mode == DRIVE_CRUISE || d.mode == DRIVE_YIELD) {
        // Yield to ANY police car coming up behind with its siren on.
        for (int o = 0; o < MAX_VEHICLES && d.mode != DRIVE_YIELD; ++o) {
            const Vehicle& cop = vehicles[o];
            if (o == v || !cop.active || !isEmergencyModel(cop.model) || cop.siren == SIREN_OFF) continue;
            if (o == playerCar && !playerInCar()) continue;
            Vec2 rel = cop.pos - car.pos;
            float along = rel.dot(fwd), lat = rel.dot(rgt);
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
            d.weavePhase += dt * 0.9f;
            d.targetOffset += sinf(d.weavePhase) * 1.8f;
            speed += sinf(d.weavePhase * 0.7f) * 3.0f;
        }
        // Traffic lights
        speed = minf(speed, signalLimit(v, dir, remaining, car.speed()));
    } else if (d.mode == DRIVE_PULL_OVER) {
        d.targetOffset = World::CURB_OFFSET;
        bool clearSpot = t > World::ROAD_HALF + 10.0f && remaining > World::ROAD_HALF + 14.0f;
        speed = clearSpot ? 0.0f : 5.0f;
        d.yieldTimer += dt;   // time spent pulling over
        bool settled = car.speed() < 0.4f && absf(d.laneOffset - World::CURB_OFFSET) < 0.6f;
        if ((clearSpot && settled) || (d.yieldTimer > 12.0f && car.speed() < 0.6f)) d.mode = DRIVE_STOPPED;
    } else if (d.mode == DRIVE_FLEE) {
        if (d.hideTimer > 3.0f) {
            // Out of sight: blend into traffic at normal speed and keep to the lane.
            speed = SPEED_LIMIT + 3.0f;
            d.targetOffset = World::LANE_OFFSET;
        } else {
            speed = 40.0f;
            d.targetOffset = 0.0f;
            // Hostile drivers try to sideswipe a police car that pulls alongside.
            if (car.driver >= 0 && peds[car.driver].profile.attitude == ATT_HOSTILE) {
                for (int o = 0; o < MAX_VEHICLES; ++o) {
                    const Vehicle& cop = vehicles[o];
                    if (!cop.active || !isPoliceModel(cop.model) || o == v) continue;
                    Vec2 rel = cop.pos - car.pos;
                    float along = rel.dot(fwd), lat = rel.dot(rgt);
                    if (along > -3.0f && along < 4.0f && absf(lat) > 1.8f && absf(lat) < 4.5f && car.speed() > 8.0f) {
                        d.targetOffset = lat > 0 ? 3.5f : -3.5f;
                        d.laneOffset += (lat > 0 ? 1.0f : -1.0f) * dt * 4.0f;
                    }
                }
            }
        }
    } else if (d.mode == DRIVE_CHASE) {
        speed = 42.0f;
        d.targetOffset = 0.0f;
    } else if (d.mode == DRIVE_RESPOND) {
        // Code 3, but heavy: quick, not reckless, slowing at red lights to clear the junction
        speed = 19.0f;
        d.targetOffset = 0.0f;
        if (signalLimit(v, dir, remaining, car.speed()) < 1e8f && remaining < World::ROAD_HALF + 25.0f) speed = minf(speed, 8.0f);
    }

    if (turning) {
        float cornerSpeed = emergency ? 13.0f : 6.5f;
        float allowed = cornerSpeed + maxf(0.0f, remaining - World::ROAD_HALF) * 0.45f;
        speed = minf(speed, allowed);
    }

    // --- Vehicles ahead: follow, overtake stopped ones, honk when stuck
    int blocker = -1;
    float blockerAlong = 1e9f;
    for (int o = 0; o < MAX_VEHICLES; ++o) {
        if (o == v || !vehicles[o].active) continue;
        Vec2 rel = vehicles[o].pos - car.pos;
        if (rel.lenSq() > 40.0f * 40.0f) continue;
        float along = rel.dot(fwd), lat = rel.dot(rgt);
        float laneHalf = emergency ? 1.6f : 2.4f;
        // Oncoming car in our path while we're out of our lane: once we're back in the lane we
        // pass each other, so creep forward and steer over (a stopped car can't steer).
        if (!emergency && along > 0.0f && absf(lat) < laneHalf && vehicles[o].forward().dot(fwd) < -0.5f) {
            float shift = d.targetOffset - (car.pos - A).dot(dir.right());
            float clearance = (car.spec().width + vehicles[o].spec().width) * 0.5f + 0.4f;
            if (absf(lat - shift) > clearance) {
                if (along < 14.0f) speed = minf(speed, 2.5f);
                // Too close to straighten out by creeping (e.g. caught mid-turn across their lane):
                // back up a little first, then come again
                if (along < 8.0f && vehicles[o].speed() < 0.5f && car.speed() < 0.5f && fwd.dot(dir) < 0.92f && d.reverseTimer <= 0.0f)
                    d.reverseTimer = 1.6f;
                continue;
            }
        }
        if (along > 0.0f && absf(lat) < laneHalf) {
            if (emergency) {
                if (along < 25.0f && d.chaseTarget != o) d.targetOffset = lat > 0 ? -3.0f : 3.0f;
            } else {
                float gap = along - vehicles[o].spec().length * 0.5f - car.spec().length * 0.5f;
                float safe = maxf(0.0f, (gap - 3.0f) * 0.9f);
                speed = minf(speed, maxf(vehicles[o].forwardSpeed(), 0.0f) + safe * 0.5f);
                if (gap < 3.0f) speed = 0.0f;
                if (along < blockerAlong) { blockerAlong = along; blocker = o; }
                // Nose to nose with a car that faces us: whoever is off its route backs up.
                float laneErr = absf(d.targetOffset - (car.pos - A).dot(dir.right()));
                if (gap < 4.0f && vehicles[o].forward().dot(fwd) < -0.5f && car.speed() < 0.5f &&
                    d.blockedTimer > 3.0f && (fwd.dot(dir) < 0.6f || laneErr > 1.5f) && d.reverseTimer <= 0.0f) d.reverseTimer = 2.5f;
            }
        }
    }
    if (!emergency && d.mode == DRIVE_CRUISE) {
        bool stuck = false;
        if (blocker >= 0 && vehicles[blocker].speed() < 1.0f && blockerAlong < 18.0f) {
            const AiDriver& bd = ai[blocker];
            // A car that's parked, pulled over, broken down, or simply abandoned in the lane.
            bool parkedType = vehicles[blocker].driver < 0 || bd.mode == DRIVE_PARKED || bd.mode == DRIVE_STOPPED ||
                              bd.mode == DRIVE_COP_STOP || vehicles[blocker].disabled() || blocker == playerCar;
            // Not just queued at a red light
            bool atLight = signalLimit(v, dir, remaining, 0.0f) < 1.0f && remaining < World::ROAD_HALF + 30.0f;
            if (parkedType || (!atLight && d.blockedTimer > 4.0f)) stuck = true;
            if (!atLight) d.blockedTimer += dt;
        } else {
            d.blockedTimer = maxf(0.0f, d.blockedTimer - dt * 2.0f);
        }
        if (stuck && d.blockedTimer > 1.5f && !turning && remaining > 25.0f) {
            // Is the oncoming lane clear?
            bool clear = true;
            for (int o = 0; o < MAX_VEHICLES && clear; ++o) {
                if (o == v || o == blocker || !vehicles[o].active) continue;
                Vec2 rel = vehicles[o].pos - car.pos;
                float along = rel.dot(fwd), lat = rel.dot(rgt);
                if (along > -6.0f && along < 45.0f && lat < -0.5f && lat > -7.0f) clear = false;
            }
            if (clear) d.overtaking = true;
            else {
                const Vehicle& bv = vehicles[blocker];
                bool copScene = isEmergencyModel(bv.model) && bv.lightsOn;
                if (!copScene && d.blockedTimer > 2.5f) honk(v);
            }
        }
        if (d.overtaking) {
            d.targetOffset = -World::LANE_OFFSET;
            speed = minf(speed > 0.5f ? speed : 7.0f, 8.0f);
            if (blocker >= 0 && vehicles[blocker].speed() < 1.5f) speed = 7.0f;   // ignore the blocker we're passing
            // Back into our lane once past it (or abort for oncoming traffic).
            bool past = true;
            for (int o = 0; o < MAX_VEHICLES; ++o) {
                if (o == v || !vehicles[o].active || vehicles[o].speed() > 2.0f) continue;
                Vec2 rel = vehicles[o].pos - car.pos;
                float along = rel.dot(fwd), lat = rel.dot(rgt);
                if (along > -7.0f && along < 10.0f && lat > -1.0f && lat < 6.0f) past = false;
            }
            if (past) { d.overtaking = false; d.blockedTimer = 0.0f; }
        }
    }

    // Steer around steam stacks standing on the center line (chases and overtakes drive there).
    for (int i = 0; i < world.ventCount; ++i) {
        Vec2 rel = world.steamVents[i] - car.pos;
        float along = rel.dot(dir);
        if (along < -2.0f || along > 35.0f) continue;
        float latC = (world.steamVents[i] - A).dot(dir.right());
        if (absf(latC) > World::ROAD_HALF) continue;   // on the cross street
        float clearance = car.spec().width * 0.5f + 1.0f;
        if (absf(latC - d.targetOffset) < clearance)
            d.targetOffset = latC + (d.targetOffset >= latC ? clearance : -clearance);
    }

    // Don't run over people in the road (unless fleeing).
    if (d.mode != DRIVE_FLEE && d.mode != DRIVE_CHASE) {
        float front = car.spec().length * 0.5f;
        for (int i = 0; i < MAX_PEDS; ++i) {
            const Ped& p = peds[i];
            if (!p.active || p.vehicle >= 0 || p.underground) continue;
            if (!world.onRoad(p.pos)) continue;   // people waiting on the corner aren't in the way
            Vec2 rel = p.pos - car.pos;
            if (rel.lenSq() > 400.0f) continue;
            float along = rel.dot(fwd), lat = rel.dot(rgt);
            if (along > front && along < 16.0f && absf(lat) < 1.8f) {
                speed = minf(speed, maxf(0.0f, along - front - 2.5f));
                if (along < 9.0f && car.speed() < 1.0f && p.state == PED_CROSSING && p.ambient && rng.chance(0.004f)) honk(v);
            }
        }
    }

    // Intersection courtesy (in case someone runs the light)
    if (d.mode == DRIVE_CRUISE && remaining < World::ROAD_HALF + 12.0f && remaining > World::ROAD_HALF) {
        bool busy = false;
        for (int o = 0; o < MAX_VEHICLES && !busy; ++o) {
            if (o == v || !vehicles[o].active) continue;
            Vec2 rel = vehicles[o].pos - B;
            if (rel.lenSq() < 9.0f * 9.0f && absf(vehicles[o].forward().dot(dir)) < 0.5f && vehicles[o].speed() > 1.5f) busy = true;
        }
        if (busy && d.waitTimer < 4.0f) { d.waitTimer += dt; speed = 0.0f; }
        else if (!busy) d.waitTimer = 0.0f;
    }

    // --- Chasing: aim for the suspect's rear quarter (PIT), box in when it slows.
    Vec2 target;
    if (d.mode == DRIVE_CHASE && d.chaseTarget >= 0 && vehicles[d.chaseTarget].active) {
        const Vehicle& tgt = vehicles[d.chaseTarget];
        float dist = (tgt.pos - car.pos).len();
        if (dist < 45.0f && !world.lineBlocked(car.pos, tgt.pos)) {
            float side = (car.pos - tgt.pos).dot(tgt.right()) >= 0.0f ? 1.0f : -1.0f;
            if (tgt.speed() > 8.0f) {
                target = tgt.pos - tgt.forward() * 1.6f + tgt.right() * (side * 0.8f) + tgt.vel * 0.3f;
                speed = tgt.speed() + 5.0f;
                // Alongside the rear quarter: turn in to start the spin
                Vec2 rel = car.pos - tgt.pos;
                if (absf(rel.dot(tgt.forward()) + 1.5f) < 1.5f && absf(rel.dot(tgt.right())) < 2.8f)
                    target = tgt.pos - tgt.forward() * 1.2f - tgt.right() * (side * 0.8f);
            } else {
                target = tgt.pos - tgt.forward() * 4.0f + tgt.right() * (side * 2.5f);
                speed = minf(tgt.speed() + 4.0f, maxf(0.0f, dist - 6.0f) * 0.6f);
            }
            steerToward(v, target, speed, dt);
            return;
        }
    }

    // --- Follow the lane
    d.laneOffset = approach(d.laneOffset, d.targetOffset, dt * 2.0f);
    float look = 7.0f + car.speed() * 0.6f;
    if (t + look < segLen) target = A + dir * (t + look) + dir.right() * d.laneOffset;
    else target = B + dir2 * (t + look - segLen) + dir2.right() * d.laneOffset;
    steerToward(v, target, speed, dt);
}
