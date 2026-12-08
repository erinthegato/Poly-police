// Car physics: a "bicycle model" with tire slip, so cars grip, slide and spin realistically.
#pragma once
#include "../core/Math.h"

class World;

enum VehicleModel {
    MODEL_POLICE = 0,   // police interceptor sedan
    MODEL_SEDAN,
    MODEL_TAXI,
    MODEL_SUV,
    MODEL_VAN,
    MODEL_COMPACT,      // small hatchback
    MODEL_PICKUP,       // full-size pickup truck
    MODEL_COUPE,        // two-door muscle coupe
    MODEL_POLICE_SUV,   // police utility vehicle (patrol units)
    MODEL_BOX_TRUCK,    // delivery box truck
    MODEL_BUS,          // city bus
    MODEL_AMBULANCE,    // box ambulance (EMS)
    MODEL_FIRETRUCK,    // fire engine with a ladder
    MODEL_TOW,          // flatbed tow truck (carries wrecks away)
    MODEL_COUNT
};

inline bool isPoliceModel(int m) { return m == MODEL_POLICE || m == MODEL_POLICE_SUV; }
// Anything with lights and a siren that traffic must yield to
inline bool isEmergencyModel(int m) { return isPoliceModel(m) || m == MODEL_AMBULANCE || m == MODEL_FIRETRUCK; }
inline bool isHeavyModel(int m) { return m == MODEL_BOX_TRUCK || m == MODEL_BUS || m == MODEL_AMBULANCE || m == MODEL_FIRETRUCK || m == MODEL_TOW; }

struct VehicleSpec {
    const char* name;
    float mass;          // kg
    float length, width, height;
    float wheelbase;
    float engineForce;   // N at standstill
    float topSpeed;      // m/s
    float brakeForce;    // N
    float grip;          // tire friction multiplier
    float steerMax;      // radians
    float seatFwd;       // driver seat position along the body (fraction of length, + = toward the front)
};

const VehicleSpec& vehicleSpec(int model);

enum SirenMode { SIREN_OFF = 0, SIREN_WAIL, SIREN_YELP };

struct VehicleControls {
    float throttle;   // 0..1
    float brake;      // 0..1 (also reverse when nearly stopped)
    float steer;      // -1 (left) .. 1 (right)
    bool handbrake;
    VehicleControls() : throttle(0), brake(0), steer(0), handbrake(false) {}
};

struct Vehicle {
    bool active;
    int model;
    Vec2 pos;
    float heading;
    Vec2 vel;          // world velocity
    float yawRate;     // radians/s, positive = turning right
    float steerAngle;  // current front wheel angle
    float wheelSpin;   // for rendering wheel rotation
    float bodyRoll, bodyPitch;  // body lean from the suspension (radians)
    float rollVel, pitchVel;    // suspension spring velocities
    float accelLong, accelLat;  // measured g-forces (m/s^2), used for weight transfer and camera sway
    float bounce, bounceVel;    // vertical body motion
    float groundY, slopePitch;  // height of the road under the car and its uphill tilt (bridge ramps)
    float health;      // 0..100, at 0 the car is disabled
    // Crash damage by zone (0..1): front, rear, left, right. The vertex shader pushes the body in.
    enum { DENT_FRONT = 0, DENT_REAR, DENT_LEFT, DENT_RIGHT };
    float dent[4];
    uint8_t flatTires;      // bits: 1 front-left, 2 front-right, 4 rear-left, 8 rear-right
    uint8_t brokenLights;   // bits: 1 left headlight, 2 right headlight, 4 left taillight, 8 right taillight
    bool windshieldCracked;
    float roofCrush;        // 0..1: the roof pushed down (a rolled car)
    // Ready-made crash looks for scenes (callouts, previews): severity 0..1
    enum { CRASH_HEAD_ON = 0, CRASH_REAR_ENDED, CRASH_T_BONED_LEFT, CRASH_T_BONED_RIGHT, CRASH_ROLLED, CRASH_KINDS };
    void applyCrash(int kind, float severity, uint32_t rnd);
    float fireTimer;        // > 0: the wreck is burning
    int carriedBy;          // on a tow truck's bed (that truck's index): no physics, no collisions; -1 = on the road
    float rpm;         // 0..1 engine sound
    float skid;        // 0..1 tire screech amount
    uint8_t color[3];
    char plate[8];

    // Police equipment
    bool lightsOn;
    int siren;
    bool horn;
    bool wipers;            // windshield wipers running
    float wiperPhase;       // 0..1 per back-and-forth sweep

    // Who is inside (ped indices, -1 = empty)
    int driver;
    int rearPassenger;
    int passenger;          // front passenger (the partner officer, or a civilian)
    int rearPassenger2;     // second prisoner seat

    VehicleControls controls;
    float lastImpact;  // strength of the last crash (for sounds / effects)

    void reset(int model_, const Vec2& p, float heading_);
    const VehicleSpec& spec() const { return vehicleSpec(model); }
    Vec2 forward() const { return headingDir(heading); }
    Vec2 right() const { return headingDir(heading).right(); }
    float forwardSpeed() const { return vel.dot(forward()); }
    float speed() const { return vel.len(); }
    bool disabled() const { return health <= 0.0f; }
    // A hit at a world point: dents that side, can break lights, the windshield or a tire
    void takeDamage(const Vec2& contact, float impact, uint32_t rnd);
    void repair();
    bool damaged() const { return health < 99.0f || flatTires || brokenLights || windshieldCracked || dent[0] + dent[1] + dent[2] + dent[3] > 0.05f; }
    float engineCondition() const { return fireTimer > 0.0f ? 0.0f : clampf(health / 100.0f, 0.0f, 1.0f) * (1.0f - dent[DENT_FRONT] * 0.35f); }
    // Door positions for getting in and out.
    Vec2 driverDoorPos() const;
    Vec2 rearDoorPos() const;
    Vec2 passengerDoorPos() const;

    void update(float dt, const World& world);
    static float surfaceGrip;   // 1 dry, less on wet roads (set from the weather)
    // A row of circles approximates the body for collisions (2 for cars, up to 6 for a bus).
    static const int MAX_CIRCLES = 6;
    int collisionCircles(Vec2 out[MAX_CIRCLES], float* radius) const;
};

// Pushes two cars apart and applies crash impulses (makes PIT maneuvers possible).
// Returns impact speed (m/s) or 0 if no contact.
float collideVehicles(Vehicle& a, Vehicle& b);
