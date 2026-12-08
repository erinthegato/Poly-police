#include "Vehicle.h"
#include "World.h"
#include <string.h>

static const VehicleSpec SPECS[MODEL_COUNT] = {
    // name                mass    len    wid    hgt  wbase  engine  top    brake  grip  steer  seat
    {"Police Interceptor", 1850,  5.10f, 2.00f, 1.50f, 2.95f, 10200, 56.0f, 15500, 1.00f, 0.58f, 0.08f},
    {"Sedan",              1550,  4.80f, 1.85f, 1.45f, 2.75f, 6400,  44.0f, 11500, 0.92f, 0.60f, 0.08f},
    {"Taxi",               1750,  5.00f, 1.95f, 1.50f, 2.90f, 7000,  45.0f, 12500, 0.92f, 0.58f, 0.08f},
    {"SUV",                2250,  5.00f, 2.05f, 1.85f, 2.95f, 8600,  46.0f, 15500, 0.86f, 0.55f, 0.10f},
    {"Box Van",            2900,  6.00f, 2.20f, 2.60f, 3.60f, 8200,  36.0f, 17000, 0.78f, 0.52f, 0.25f},
    {"Hatchback",          1200,  4.10f, 1.75f, 1.48f, 2.55f, 5200,  42.0f, 9800,  0.95f, 0.62f, 0.06f},
    {"Pickup",             2300,  5.60f, 2.00f, 1.85f, 3.50f, 8800,  47.0f, 15500, 0.84f, 0.54f, 0.14f},
    {"Muscle Coupe",       1650,  4.75f, 1.90f, 1.32f, 2.75f, 11000, 60.0f, 13500, 0.98f, 0.58f, 0.02f},
    {"Police Utility",     2300,  5.05f, 2.05f, 1.85f, 3.00f, 10200, 53.0f, 16500, 0.92f, 0.56f, 0.10f},
    {"Box Truck",          6500,  7.60f, 2.40f, 3.40f, 4.60f, 17000, 31.0f, 34000, 0.80f, 0.55f, 0.34f},
    {"City Bus",           13000, 12.0f, 2.55f, 3.20f, 6.60f, 30000, 26.0f, 62000, 0.80f, 0.64f, 0.42f},
    {"Ambulance",          4800,  6.90f, 2.36f, 3.00f, 4.10f, 16000, 40.0f, 28000, 0.84f, 0.56f, 0.30f},
    {"Fire Engine",        16000, 10.4f, 2.50f, 3.30f, 5.60f, 42000, 33.0f, 80000, 0.82f, 0.62f, 0.40f},
    {"Tow Truck",          6000,  7.50f, 2.40f, 2.80f, 4.40f, 17000, 33.0f, 32000, 0.82f, 0.55f, 0.32f},
};

const VehicleSpec& vehicleSpec(int model) {
    if (model < 0 || model >= MODEL_COUNT) model = MODEL_SEDAN;
    return SPECS[model];
}

void Vehicle::reset(int model_, const Vec2& p, float heading_) {
    active = true;
    model = model_;
    pos = p;
    heading = heading_;
    vel = Vec2(0, 0);
    yawRate = 0; steerAngle = 0; wheelSpin = 0;
    bodyRoll = bodyPitch = 0;
    rollVel = pitchVel = 0;
    accelLong = accelLat = 0;
    bounce = bounceVel = 0;
    groundY = slopePitch = 0;
    wipers = false;
    wiperPhase = 0.0f;
    carriedBy = -1;
    repair();
    rpm = 0; skid = 0;
    color[0] = color[1] = color[2] = 200;
    strcpy(plate, "-------");
    lightsOn = false;
    siren = SIREN_OFF;
    horn = false;
    driver = -1;
    rearPassenger = -1;
    rearPassenger2 = -1;
    passenger = -1;
    controls = VehicleControls();
    lastImpact = 0;
}

void Vehicle::applyCrash(int kind, float severity, uint32_t rnd) {
    float k = clampf(severity, 0.0f, 1.0f);
    switch (kind) {
    case CRASH_HEAD_ON:        // nose caved in, both headlights out, the glass cracked
        dent[DENT_FRONT] = maxf(dent[DENT_FRONT], 0.5f + 0.45f * k);
        brokenLights |= 3;
        if (k > 0.3f) windshieldCracked = true;
        if (rnd & 1) flatTires |= (rnd & 2) ? 1 : 2;
        break;
    case CRASH_REAR_ENDED:     // trunk pushed in, tail lights smashed
        dent[DENT_REAR] = maxf(dent[DENT_REAR], 0.45f + 0.45f * k);
        brokenLights |= 4 | 8;
        if (k > 0.7f && (rnd & 1)) flatTires |= (rnd & 2) ? 4 : 8;
        break;
    case CRASH_T_BONED_LEFT:   // the doors on one side crushed, that side's tires blown
    case CRASH_T_BONED_RIGHT: {
        bool left = kind == CRASH_T_BONED_LEFT;
        dent[left ? DENT_LEFT : DENT_RIGHT] = maxf(dent[left ? DENT_LEFT : DENT_RIGHT], 0.55f + 0.4f * k);
        if (k > 0.4f) flatTires |= left ? 1 : 2;
        if (k > 0.7f) flatTires |= left ? 4 : 8;
        if (k > 0.5f) windshieldCracked = true;
        break;
    }
    case CRASH_ROLLED:         // roof pushed down, scraped all round, glass gone, lights out
        roofCrush = maxf(roofCrush, 0.5f + 0.45f * k);
        for (int z = 0; z < 4; ++z) dent[z] = maxf(dent[z], 0.15f + 0.25f * k * (((rnd >> (z * 3)) & 7) / 7.0f));
        windshieldCracked = true;
        brokenLights |= (uint8_t)(rnd & 15) | 1;
        flatTires |= (uint8_t)((rnd >> 8) & 15);
        break;
    default: break;
    }
    health = minf(health, 25.0f * (1.0f - k));
}

void Vehicle::repair() {
    health = 100.0f;
    for (int k = 0; k < 4; ++k) dent[k] = 0.0f;
    flatTires = brokenLights = 0;
    windshieldCracked = false;
    roofCrush = 0.0f;
    fireTimer = 0.0f;
}

void Vehicle::takeDamage(const Vec2& contact, float impact, uint32_t rnd) {
    if (impact < 3.0f) return;
    const VehicleSpec& s = spec();
    Vec2 d = contact - pos;
    float along = d.dot(forward()), side = d.dot(right());
    float hl = s.length * 0.5f, hw = s.width * 0.5f;
    float ra = absf(along) / hl, rs = absf(side) / hw;
    int zone = ra * 1.15f >= rs ? (along > 0.0f ? DENT_FRONT : DENT_REAR) : (side < 0.0f ? DENT_LEFT : DENT_RIGHT);
    float amount = (impact - 3.0f) * 0.035f;
    dent[zone] = minf(1.0f, dent[zone] + amount);
    float r1 = (rnd & 0xffff) / 65535.0f, r2 = ((rnd >> 16) & 0xffff) / 65535.0f;
    // Lights on the side that took it
    if (zone == DENT_FRONT && dent[DENT_FRONT] > 0.35f) brokenLights |= side < -hw * 0.25f ? 1 : (side > hw * 0.25f ? 2 : (r1 < 0.5f ? 1 : 2));
    if (zone == DENT_FRONT && dent[DENT_FRONT] > 0.7f) brokenLights |= 3;
    if (zone == DENT_REAR && dent[DENT_REAR] > 0.35f) brokenLights |= side < -hw * 0.25f ? 4 : (side > hw * 0.25f ? 8 : (r1 < 0.5f ? 4 : 8));
    if (zone == DENT_REAR && dent[DENT_REAR] > 0.7f) brokenLights |= 12;
    // The windshield goes in a big frontal hit
    if (zone == DENT_FRONT && (dent[DENT_FRONT] > 0.55f || impact > 15.0f)) windshieldCracked = true;
    // A corner hit can take out the tire there
    if (ra > 0.45f && rs > 0.55f && impact > 9.0f && r2 < 0.35f) flatTires |= (along > 0.0f ? 1 : 4) << (side > 0.0f ? 1 : 0);
    // A hard enough hit on a car already finished sets it on fire
    if (health <= 0.0f && impact > 12.0f && fireTimer <= 0.0f && r1 > 0.4f) fireTimer = 25.0f;
}

Vec2 Vehicle::driverDoorPos() const {
    // Driver sits front-left; the door is just outside the left side.
    const VehicleSpec& s = spec();
    return pos + forward() * (s.length * s.seatFwd) - right() * (s.width * 0.5f + 0.7f);
}

Vec2 Vehicle::passengerDoorPos() const {
    const VehicleSpec& s = spec();
    return pos + forward() * (s.length * 0.05f) + right() * (s.width * 0.5f + 0.6f);
}

Vec2 Vehicle::rearDoorPos() const {
    const VehicleSpec& s = spec();
    return pos - forward() * (s.length * 0.15f) + right() * (s.width * 0.5f + 0.7f);
}

int Vehicle::collisionCircles(Vec2 out[MAX_CIRCLES], float* radius) const {
    const VehicleSpec& s = spec();
    float r = s.width * 0.5f;
    float off = s.length * 0.5f - r;
    // Long vehicles need more circles, or a car could slip between two of them.
    int n = s.length <= 6.2f ? 2 : (s.length < 9.0f ? 4 : 6);
    Vec2 f = forward();
    for (int i = 0; i < n; ++i) out[i] = pos + f * (off - 2.0f * off * i / (n - 1));
    *radius = r;
    return n;
}

float Vehicle::surfaceGrip = 1.0f;

void Vehicle::update(float dt, const World& world) {
    const VehicleSpec& s = spec();
    lastImpact = maxf(0.0f, lastImpact - dt * 4.0f);

    // Damage reduces engine power (a crushed front takes the radiator with it); a wrecked or burning car can't drive.
    float power = health > 25.0f ? 1.0f : (health > 0.0f ? 0.45f : 0.0f);
    power *= 1.0f - dent[DENT_FRONT] * 0.35f;
    if (flatTires) power *= 0.7f;
    if (fireTimer > 0.0f) { fireTimer = maxf(0.0f, fireTimer - dt); health = 0.0f; power = 0.0f; }
    float throttle = clampf(controls.throttle, 0, 1) * power;
    float brake = clampf(controls.brake, 0, 1);

    // Wipers sweep about once every 1.3 s, and come to rest at the bottom when switched off
    if (wipers || wiperPhase > 0.0f) {
        wiperPhase += dt / 1.3f;
        if (wiperPhase >= 1.0f) wiperPhase = wipers ? wiperPhase - 1.0f : 0.0f;
    }

    // Gravity on ramps: rolls back uphill, speeds up downhill.
    float slope = world.slopeAlong(pos, forward());
    vel -= forward() * (9.81f * slope * dt);
    groundY = world.groundHeight(pos);
    slopePitch = atanf(slope);

    // Steering: slower at high speed for stability.
    float spd = vel.len();
    float steerLimit = s.steerMax / (1.0f + spd * 0.045f);
    float targetSteer = clampf(controls.steer, -1, 1) * steerLimit;
    if (flatTires) {   // a flat drags the car toward its side
        float pull = ((flatTires & 5) ? -1.0f : 0.0f) + ((flatTires & 10) ? 1.0f : 0.0f);
        targetSteer += pull * 0.05f * clampf(spd / 10.0f, 0.0f, 1.0f);
    }
    steerAngle = approach(steerAngle, targetSteer, dt * 2.6f);

    // ---- GTA IV-style handling: heavy body, weight transfer, soft suspension, tires that let go.
    const int SUBSTEPS = 3;
    float h = dt / SUBSTEPS;
    float L = s.wheelbase;
    float a = L * 0.50f;              // CG to front axle
    float b = L * 0.50f;              // CG to rear axle
    float cgHeight = s.height * 0.42f;
    float inertia = s.mass * (s.length * s.length + s.width * s.width) / 11.0f;
    float g = 9.81f;
    float mu = s.grip * 0.84f * surfaceGrip;   // a bit less grip than real life: cars slide

    float skidAccum = 0.0f;
    Vec2 velBefore = vel;
    for (int step = 0; step < SUBSTEPS; ++step) {
        Vec2 fwd = forward(), rgt = right();
        float vLong = vel.dot(fwd);
        float vLat = vel.dot(rgt);
        float absLong = maxf(absf(vLong), 0.6f);

        // Weight transfer: braking loads the front tires, accelerating loads the rear.
        float transfer = s.mass * accelLong * cgHeight / L;
        float loadF = clampf(s.mass * g * b / L - transfer, s.mass * g * 0.15f, s.mass * g * 0.85f);
        float loadR = clampf(s.mass * g * a / L + transfer, s.mass * g * 0.15f, s.mass * g * 0.85f);

        // Tire slip angles and a simplified "magic formula" curve: grip rises, peaks, then falls off.
        float slipF = atan2f(vLat + yawRate * a, absLong) - steerAngle * signf(vLong);
        float slipR = atan2f(vLat - yawRate * b, absLong);
        float rearMu = controls.handbrake ? mu * 0.45f : mu;
        float frontMu = mu;
        if (flatTires & 3) frontMu *= 0.6f;
        if (flatTires & 12) rearMu *= 0.6f;
        float fLatF = -loadF * frontMu * sinf(1.35f * atanf(9.0f * slipF));
        float fLatR = -loadR * rearMu * sinf(1.35f * atanf(10.0f * slipR));

        // Longitudinal forces.
        float fLong = 0.0f;
        bool reversing = false;
        if (brake > 0.05f && vLong < 1.0f && throttle < 0.05f) {
            reversing = true;  // brake held while (nearly) stopped = reverse gear
            if (vLong > -9.0f) fLong -= s.engineForce * 0.5f * brake * power;
        } else {
            float ratio = clampf(absf(vLong) / s.topSpeed, 0, 1);
            // Rear-wheel drive: too much throttle on a loaded tire breaks traction (power oversteer).
            float drive = throttle * s.engineForce * (1.0f - ratio * ratio);
            float rearLimit = loadR * mu * 1.05f;
            if (drive > rearLimit) { skidAccum += 0.6f; fLatR *= 0.6f; drive = rearLimit + (drive - rearLimit) * 0.3f; }
            fLong += drive;
            // Brakes can't stop the car faster than the tires grip (ABS): longer stops on wet roads
            float brakeF = minf(s.brakeForce * brake, (loadF + loadR) * mu * 1.05f);
            if (brake > 0.0f) fLong -= signf(vLong) * minf(brakeF, absf(vLong) * s.mass / h);
        }
        if (controls.handbrake) fLong -= signf(vLong) * minf(s.brakeForce * 0.3f, absf(vLong) * s.mass / h);
        fLong -= 0.40f * vLong * absf(vLong);     // air drag
        fLong -= 14.0f * vLong;                   // rolling resistance
        if (!reversing && throttle < 0.05f && brake < 0.05f)
            fLong -= signf(vLong) * minf(650.0f, absf(vLong) * s.mass / h * 0.5f);  // engine braking

        // Hard braking at speed locks the fronts a little: less steering (understeer), like GTA IV.
        if (brake > 0.7f && absf(vLong) > 8.0f) fLatF *= 0.75f;

        float accLong = fLong / s.mass;
        float accLat = (fLatF * cosf(steerAngle) + fLatR) / s.mass;
        float torque = fLatF * cosf(steerAngle) * a - fLatR * b;

        vLong += accLong * h;
        vLat += accLat * h;
        yawRate += torque / inertia * h;

        // At very low speed, tire models are unstable: blend toward simple kinematic steering.
        float k = clampf(absf(vLong) / 4.0f, 0.0f, 1.0f);
        float kinYaw = vLong * tanf(steerAngle) / s.wheelbase;
        yawRate = lerpf(kinYaw, yawRate, k);
        vLat *= k;
        yawRate *= (1.0f - 0.25f * h);

        vel = fwd * vLong + rgt * vLat;
        pos += vel * h;
        heading = wrapAngle(heading + yawRate * h);

        skidAccum += clampf((absf(slipR) - 0.10f) * 3.0f, 0, 1) * clampf(absLong / 8.0f, 0, 1);
        skidAccum += clampf((absf(slipF) - 0.14f) * 2.0f, 0, 1) * clampf(absLong / 8.0f, 0, 1) * 0.5f;
        if (controls.handbrake && absLong > 5.0f) skidAccum += 0.5f;
        if (brake > 0.8f && absLong > 10.0f) skidAccum += 0.4f;
    }
    skid = clampf(skidAccum / SUBSTEPS, 0, 1);

    // Measured acceleration in the car's frame (smoothed), drives weight transfer and body motion.
    Vec2 accW = (vel - velBefore) * (1.0f / maxf(dt, 1e-4f));
    accelLong = lerpf(accelLong, accW.dot(forward()), minf(1.0f, dt * 12.0f));
    accelLat = lerpf(accelLat, accW.dot(right()), minf(1.0f, dt * 12.0f));

    // Soft, slightly bouncy suspension (underdamped springs) for roll, pitch and heave.
    {
        float targetRoll = clampf(-accelLat * 0.014f, -0.14f, 0.14f);   // lean away from the turn
        float targetPitch = clampf(accelLong * 0.012f, -0.09f, 0.09f);  // nose dives when braking
        const float kR = 55.0f, cR = 7.0f, kP = 70.0f, cP = 8.0f;
        rollVel += ((targetRoll - bodyRoll) * kR - rollVel * cR) * dt;
        pitchVel += ((targetPitch - bodyPitch) * kP - pitchVel * cP) * dt;
        bodyRoll += rollVel * dt;
        bodyPitch += pitchVel * dt;
        bounceVel += (-bounce * 90.0f - bounceVel * 9.0f) * dt;
        bounce += bounceVel * dt;
    }

    // Wheel spin and engine sound.
    float vLong = vel.dot(forward());
    wheelSpin = fmodf(wheelSpin + vLong * dt / 0.34f, TWO_PI);
    rpm = lerpf(rpm, clampf(0.15f + absf(vLong) / s.topSpeed * 0.75f + controls.throttle * 0.15f, 0, 1), dt * 4.0f);

    // Collide with the city.
    Vec2 circles[MAX_CIRCLES];
    float r;
    int nc = collisionCircles(circles, &r);
    for (int i = 0; i < nc; ++i) {
        Vec2 c = circles[i];
        Vec2 n;
        if (world.collideCircle(c, r, &n)) {
            Vec2 push = c - circles[i];
            pos += push;
            float vn = vel.dot(n);
            if (vn < 0.0f) {
                float impact = -vn;
                // Bounce a little and lose speed along the wall.
                vel -= n * (vn * 1.25f);
                vel = vel * 0.97f;
                // Hitting a wall with the nose or tail makes the car rotate.
                Vec2 arm = circles[i] - pos;
                float cross = arm.x * n.z - arm.z * n.x;
                yawRate += cross * impact * 0.03f;
                bounceVel += impact * 0.05f;
                rollVel += cross * impact * 0.02f;
                if (impact > 4.0f) {
                    health = maxf(0.0f, health - (impact - 4.0f) * 1.6f);
                    lastImpact = maxf(lastImpact, impact);
                    takeDamage(circles[i] - n * r, impact, (uint32_t)(pos.x * 7919.0f) ^ (uint32_t)(pos.z * 104729.0f) ^ (uint32_t)(impact * 977.0f));
                }
            }
            collisionCircles(circles, &r);
        }
    }
}

float collideVehicles(Vehicle& A, Vehicle& B) {
    Vec2 ca[Vehicle::MAX_CIRCLES], cb[Vehicle::MAX_CIRCLES];
    float ra, rb;
    int na = A.collisionCircles(ca, &ra);
    int nb = B.collisionCircles(cb, &rb);
    float maxImpact = 0.0f;
    for (int i = 0; i < na; ++i) {
        for (int j = 0; j < nb; ++j) {
            Vec2 d = ca[i] - cb[j];
            float dist = d.len();
            float minD = ra + rb;
            if (dist >= minD || dist < 1e-4f) continue;
            Vec2 n = d * (1.0f / dist);  // from B to A
            float pen = minD - dist;
            float ma = A.spec().mass, mb = B.spec().mass;
            float wa = mb / (ma + mb), wb = ma / (ma + mb);
            A.pos += n * (pen * wa);
            B.pos -= n * (pen * wb);

            Vec2 contact = cb[j] + n * rb;
            Vec2 armA = contact - A.pos, armB = contact - B.pos;
            // Velocity of each car at the contact point (includes spin).
            Vec2 va = A.vel + Vec2(-armA.z, armA.x) * A.yawRate;
            Vec2 vb = B.vel + Vec2(-armB.z, armB.x) * B.yawRate;
            float relN = (va - vb).dot(n);
            if (relN >= 0.0f) continue;  // already separating
            float impact = -relN;
            float invMa = 1.0f / ma, invMb = 1.0f / mb;
            float Ia = ma * A.spec().length * A.spec().length / 12.0f;
            float Ib = mb * B.spec().length * B.spec().length / 12.0f;
            float crA = armA.x * n.z - armA.z * n.x;
            float crB = armB.x * n.z - armB.z * n.x;
            float restitution = 0.25f;
            float jImp = -(1.0f + restitution) * relN /
                         (invMa + invMb + crA * crA / Ia + crB * crB / Ib);
            A.vel += n * (jImp * invMa);
            B.vel -= n * (jImp * invMb);
            A.yawRate += crA * jImp / Ia;
            B.yawRate -= crB * jImp / Ib;

            if (impact > 3.0f) {
                float dmg = (impact - 3.0f) * 1.3f;
                A.health = maxf(0.0f, A.health - dmg * wa * 2.0f);
                B.health = maxf(0.0f, B.health - dmg * wb * 2.0f);
                uint32_t rnd = (uint32_t)(contact.x * 7919.0f) ^ (uint32_t)(contact.z * 104729.0f) ^ (uint32_t)(impact * 977.0f);
                A.takeDamage(contact, impact * wa * 2.0f, rnd);
                B.takeDamage(contact, impact * wb * 2.0f, rnd * 2654435761u);
            }
            A.bounceVel += impact * 0.04f; B.bounceVel += impact * 0.04f;
            A.rollVel += crA * impact * 0.015f; B.rollVel -= crB * impact * 0.015f;
            A.lastImpact = maxf(A.lastImpact, impact);
            B.lastImpact = maxf(B.lastImpact, impact);
            maxImpact = maxf(maxImpact, impact);
        }
    }
    return maxImpact;
}
