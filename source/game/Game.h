// The whole game simulation. It never touches PS3 hardware directly, so it can be
// tested on a PC (see tests/). The PS3 code only feeds it Input and draws its state.
#pragma once
#include "Voices.h"
#include "../core/Math.h"
#include "World.h"
#include "Vehicle.h"
#include "Profile.h"
#include "Haptics.h"

// ---------------------------------------------------------------- input
struct Input {
    float lx, ly;   // left stick, -1..1 (ly = -1 is pushed up/forward)
    float rx, ry;   // right stick
    float r2, l2;   // analog triggers 0..1
    bool cross, circle, square, triangle;
    bool l1, r1, l3, r3;
    bool up, down, left, right;
    bool start, select;
    // Touchscreen events (Vita): last for one frame, applied by the first step only
    int menuPick;       // choose this menu line (-1 = none)
    int cadTabPick;     // switch the CAD to this tab (-1 = none)
    int cadScroll;      // drag on the CAD page: lines to scroll (+ down, - up, 0 none)
    int sirenPick;      // SIREN_WAIL / SIREN_YELP pressed on the controller (-1 = none)
    bool waypointSet;   // a route was tapped on the GPS
    bool glance;        // touch: the driver looks down at the laptop and light controller
    bool wiperToggle;   // touch: the WIPER button
    Vec2 waypointPos;
    Input() { clear(); }
    void clear();
    void clearTouchEvents() { menuPick = cadTabPick = sirenPick = -1; cadScroll = 0; waypointSet = false; wiperToggle = false; }
};

// ---------------------------------------------------------------- people
enum PedState {
    PED_NONE = 0,
    PED_IN_VEHICLE,
    PED_STANDING,       // waiting next to their car during a stop
    PED_WALK_TO_CAR,    // walking back to their car to leave
    PED_FLEEING,        // running from police
    PED_HANDS_UP,       // surrendering
    PED_TACKLED,        // on the ground after a tackle
    PED_CUFFED,         // handcuffed, follows the officer
    PED_IN_CUSTODY,     // in the back of the police car
    PED_LOITER,         // standing around (callout suspect on foot)
    PED_KNOCKED,        // hit by a car: falls, slides, then gets back up
    PED_STAFF,          // works in (or is a regular at) one of the enterable rooms
    PED_PRISONER,       // booked at the desk, cuffed, walked to a holding cell (pathKind 0 follow, 1 into the cell)
    // Ambient pedestrians
    PED_WALK,           // walking along the sidewalk around a block
    PED_WAIT_CROSS,     // waiting at the corner for the walk signal
    PED_CROSSING,       // crossing the road (on a crosswalk, or jaywalking)
    PED_IDLE,           // stopped: window shopping, on the phone
    PED_PANIC,          // running away from danger (crash, pursuit)
    PED_WATCH,          // gawking at a police scene
    PED_GOTO,           // walking to a point (patrol officers at a stop)
    PED_PATH,           // jogging the park drive / walking the bridge (pathKind, pathPos)
    PED_PARTNER,        // the player's partner officer on foot (moves to target)
    PED_UNIT,           // a K-9 handler or police dog on foot (moves to target at walkSpeed, faces 'danger')
    PED_COMMUTER        // on a subway platform: waits, boards the train, or gets off and heads up the stairs
};

struct Ped {
    bool active;
    bool isPlayer;
    bool isCop;
    Vec2 pos;
    float heading;
    Vec2 vel;
    int state;
    float stateTimer;
    int vehicle;          // vehicle index while inside one
    int homeCar;          // the car this person drives (to walk back to)
    float animPhase;      // walk cycle
    float stamina;        // running from police drains this
    bool resisted;        // fled or fought: arrest is justified
    bool needsMedical;    // tased or hit by a car: Hudson General clears them before booking
    bool arrestJustified; // decided when the cuffs go on
    int prevState;        // state to return to after being knocked down
    Vec2 fallDir;         // direction they were thrown
    float turnRate;       // for leaning into turns
    float lookYaw;        // head turn relative to the body (animation)
    // Ambient walking
    bool ambient;         // a random pedestrian (not part of a scenario)
    int blockA, blockS;   // the block whose sidewalk they walk around
    float loopPos;        // distance along that block's sidewalk loop
    float loopDir;        // +1 clockwise, -1 counter-clockwise
    float loopInset;      // how far from the road center they walk
    float walkSpeed;
    Vec2 target;          // crossing / goto destination
    float timer;          // idle, panic and watch timers
    Vec2 danger;          // what they are running from
    float dodgeTimer;
    Vec2 dodgeDir;
    uint8_t pathKind;     // PED_PATH: 1 = Central Park loop drive, 2 = Kingsbridge walkway
    float pathPos;        // distance along it
    float pathSide;       // which walkway / how far off the drive's center line
    float waveTimer;      // > 0: waving hello (joggers greet the officer)
    bool waved;
    int escortedBy;       // PED_CUFFED: who leads them (0 = the player, k + 1 = ped k)
    bool isDog;           // a police dog (drawn as a dog, not a person)
    bool underground;     // down in a subway station (its own floor, walls and collisions)
    float crouch;         // 0 standing .. 1 crouched behind cover
    // Fighting back
    float shotTimer;      // an armed suspect: time until the next shot
    bool brawl;           // a cornered suspect who fights instead of giving up (swings at the officer)
    float punchTimer;
    // Rooms
    int interior;         // the room this person belongs to (staff / regulars), or -1
    uint8_t pose;         // 0 standing, 1 seated
    uint8_t interview;    // precinct interview: bit 0 asked about the arrest, 1 done, 2 decided if they know something, 3 they do
    float homeHeading;
    // Appearance (picked once, so a person always looks the same)
    uint8_t shirt[3], pants[3], skin[3], hair[3];
    uint8_t outfit;       // Outfit
    uint8_t hairStyle;    // HairStyle
    uint8_t shoes;        // ShoeStyle
    bool female;
    float height;         // body scale, ~0.92 .. 1.06
    Profile profile;
};

enum Outfit { OUTFIT_SHIRT = 0, OUTFIT_JACKET, OUTFIT_HOODIE, OUTFIT_TEE, OUTFIT_SUIT, OUTFIT_COP,
              OUTFIT_F_TOP, OUTFIT_F_COAT, OUTFIT_F_SKIRT, OUTFIT_COUNT };
enum HairStyle { HAIR_SHORT = 0, HAIR_LONG, HAIR_CAP, HAIR_BALD, HAIR_BUZZ, HAIR_BUN, HAIR_CURLY, HAIR_COUNT };
enum ShoeStyle { SHOES_DRESS = 0, SHOES_SNEAKER, SHOES_BOOT, SHOES_FLAT, SHOES_COUNT };

// ---------------------------------------------------------------- AI driving
enum PartnerTask { PT_NONE = 0, PT_PASSENGER, PT_ESCORT };

enum DriveMode {
    DRIVE_NONE = 0,
    DRIVE_CRUISE,     // normal traffic
    DRIVE_YIELD,      // moving to the curb for a siren
    DRIVE_PULL_OVER,  // being pulled over
    DRIVE_STOPPED,    // stopped at the curb, engine idle
    DRIVE_FLEE,       // evading police
    DRIVE_CHASE,      // police backup chasing a suspect
    DRIVE_PARKED,     // abandoned / empty
    DRIVE_COP_STOP,   // AI patrol car conducting its own traffic stop
    DRIVE_RESPOND,    // ambulance / fire engine driving Code 3 to respondPos
    DRIVE_LOT         // precinct lot: crawling along lotPath (out to the street, or in to a bay)
};

enum DriverRole { ROLE_CIVILIAN = 0, ROLE_PATROL, ROLE_BACKUP, ROLE_EMS, ROLE_K9 };
enum AirState { AIR_NONE = 0, AIR_INBOUND, AIR_ON_SCENE, AIR_LEAVING };
enum K9State { K9_NONE = 0, K9_ENROUTE, K9_CHASE, K9_GUARD, K9_SNIFF, K9_RETURN };

// Traffic lights: every intersection runs the same cycle (avenues get the longer green).
enum SignalState { SIGNAL_RED = 0, SIGNAL_YELLOW, SIGNAL_GREEN };
struct SignalPhase { int avenue, street; float avenueLeft, streetLeft; };
SignalPhase signalPhase(float time);

struct AiDriver {
    int mode;
    Node from, to, next;
    float laneOffset;      // current sideways offset from road center (right is positive)
    float targetOffset;
    float cruiseSpeed;
    float timer;
    float stuckTimer;
    float reverseTimer;
    float yieldTimer;
    float waitTimer;
    int chaseTarget;       // vehicle index for DRIVE_CHASE
    bool drunk;
    float weavePhase;
    int role;              // civilian, patrol unit, called-in backup
    bool redRunner;        // ignores red lights
    bool racer;            // street racing: flat out, straight on
    bool overtaking;
    float blockedTimer;
    float honkTimer;
    int stopTarget;        // DRIVE_COP_STOP: the car being stopped
    float stopClock;
    float hideTimer;       // fleeing driver out of sight: blends into traffic
    bool sawRedLightRun;   // set on the car that ran a red in front of the player
    Vec2 respondPos;       // DRIVE_RESPOND: where they're going
    float sceneTimer;      // time spent on scene after arriving
    int stuckCount;        // back-out attempts in a row (a wedged car gives up after a few)
    Vec2 lotPath[4];       // DRIVE_LOT: waypoints, then into traffic (lotExit) or parked
    int lotStep, lotCount;
    bool lotExit;
    Node exitFrom, exitTo;
    bool toHospital;       // an ambulance driving its patient to Hudson General's ER
    int order;             // a sergeant's radio order this unit is on (SgtOrder), 0 = none
    float orderTimer;
};
enum SgtOrder { ORD_NONE = 0, ORD_BACKUP, ORD_CALL, ORD_PERIMETER };

// ---------------------------------------------------------------- UI
enum MenuId { MENU_NONE = 0, MENU_STOP, MENU_RADIO, MENU_PAUSE, MENU_INTERVIEW, MENU_REPORT, MENU_COURT, MENU_IA, MENU_DESK };

enum MenuAction {
    ACT_NONE = 0,
    ACT_ASK_ID, ACT_RUN_ID, ACT_RUN_PLATE, ACT_BREATH, ACT_ORDER_OUT, ACT_SEARCH,
    ACT_CITE, ACT_ARREST, ACT_WARN, ACT_CLOSE,
    ACT_ACCEPT_CALLOUT, ACT_DECLINE_CALLOUT, ACT_BACKUP, ACT_CODE4,
    ACT_RESUME, ACT_RESPAWN, ACT_TOGGLE_CULL, ACT_TOGGLE_VIBRATION, ACT_TOGGLE_MUSIC,
    ACT_TOGGLE_PERF, ACT_WEATHER, ACT_SHIFT_DAY, ACT_SHIFT_NIGHT, ACT_REQUEST_EMS,
    ACT_TOGGLE_PARTNER, ACT_PARTNER_PLATE, ACT_NEXT_CAR, ACT_NEXT_LIVERY, ACT_REQUEST_AIR, ACT_REQUEST_K9,
    ACT_IV_CHARGE, ACT_IV_DEAL, ACT_IV_PRESS, ACT_IV_END, ACT_REPORT_SAVE, ACT_REPORT_SIGN_OFF, ACT_REPORT_INFO,
    ACT_SPARE_CAR, ACT_TOW, ACT_SGT_BACKUP, ACT_SGT_CALL, ACT_SGT_PERIMETER, ACT_COURT_GO, ACT_COURT_A0, ACT_COURT_A1, ACT_COURT_A2,
    ACT_IA_HONEST, ACT_IA_DEFEND, ACT_IA_REP, ACT_IA_REP_TALK, ACT_DESK_CASE, ACT_DESK_FOOTAGE, ACT_DESK_UNIT,
    ACT_APPEAL_A0, ACT_APPEAL_A1, ACT_APPEAL_A2, ACT_SETTINGS, ACT_SETTINGS_BACK, ACT_UPDATES, ACT_UPDATE_INSTALL
};

struct MenuItem { char text[64]; int action; bool enabled; };

struct Menu {
    int id;
    char title[64];
    MenuItem items[16];
    int count;
    int selected;
};

struct Notice {
    char text[112];
    float time;      // seconds left on screen
    int kind;        // 0 = info, 1 = dispatch radio, 2 = good, 3 = bad, 4 = dialogue
};

enum CalloutType { CALLOUT_NONE = 0, CALLOUT_DUI, CALLOUT_STOLEN, CALLOUT_WANTED,
                   CALLOUT_SHOTS, CALLOUT_BURGLARY, CALLOUT_CRASH, CALLOUT_DOMESTIC,
                   CALLOUT_WAREHOUSE, CALLOUT_RACING, CALLOUT_SMUGGLING,      // Northport calls
                   CALLOUT_TYPES };
const char* calloutTitle(int type);   // "WAREHOUSE BREAK-IN" (CAD header)
inline bool isNorthportCallout(int t) { return t == CALLOUT_WAREHOUSE || t == CALLOUT_RACING || t == CALLOUT_SMUGGLING; }
enum CalloutState { CO_IDLE = 0, CO_OFFERED, CO_ACTIVE };

// ---------------------------------------------------------------- CAD (in-car computer)
enum CadTab { CAD_CALL = 0, CAD_PERSON, CAD_VEHICLE, CAD_LOG, CAD_SHIFT, CAD_CASES, CAD_BODYCAM, CAD_TABS };
enum UnitStatus { UNIT_AVAILABLE = 0, UNIT_ENROUTE, UNIT_ONSCENE, UNIT_PURSUIT, UNIT_TRANSPORT };

struct CadPerson {
    bool valid;
    char name[40];
    int age;
    int license;
    int warrant;
    int minutes;      // when the query came back (game clock)
};

struct CadVehicle {
    bool valid;
    char plate[8];
    char description[40];   // "Red Sedan"
    char owner[40];
    bool registrationExpired;
    bool stolen;
    int minutes;
};

struct CadLogEntry {
    int minutes;
    int kind;               // 0 = info, 1 = good, 2 = alert
    char text[60];
};

enum StopStage { STOP_NONE = 0, STOP_SIGNALING, STOP_STOPPED };

// Things the audio code should react to this frame.
struct GameEvents {
    int radioChirps;     // dispatch radio beeps
    int bumps;           // the player's car hit a curb or pothole
    float bumpStrength;
    int doorSlams;
    int cuffs;
    int tackles;
    float crash;         // biggest crash impact this frame
    Vec2 crashPos;       // ...and where it happened (for sound distance)
    int honks;           // AI drivers honking
    float honkDistance;  // distance of the closest honk
    int promotions;      // made rank (a fanfare)
    int gunshots;        // shots fired this frame
    Vec2 gunshotPos;
    int officerHits;     // the officer was hurt this frame
    int tasers;          // a taser fired this frame
    int voiceLines[4];   // voiced lines this frame (Voices.h) and where they were spoken
    Vec2 voicePos[4];
    int voiceCount;
    void clear() { voiceCount = 0; gunshots = officerHits = tasers = 0; gunshotPos = Vec2(0, 0); radioChirps = doorSlams = cuffs = tackles = honks = bumps = promotions = 0; crash = bumpStrength = 0.0f; honkDistance = 1e9f; crashPos = Vec2(0, 0); }
};

// ---------------------------------------------------------------- weather
enum WeatherKind { WX_CLEAR = 0, WX_OVERCAST, WX_RAIN, WX_FOG, WX_KINDS };
struct Weather {
    int kind;          // what the sky is heading toward
    int mode;          // 0 = changes on its own, 1 + kind = held there (pause menu)
    float timer;       // seconds until the next change (auto mode)
    float cloud, rain, fog;   // 0..1, eased toward the kind's targets
    float wetness;     // 0..1: roads get wet in rain and dry slowly afterwards
};
const char* weatherName(int kind);

class Game {
public:
    static const int MAX_VEHICLES = 40;
    static const int MAX_PEDS = 72;
    static const int AMBIENT_PEDS = 30;
    static const int PATROL_UNITS = 2;
    static const int MAX_NOTICES = 6;
    static const int TRAFFIC_TARGET = 18;
    static constexpr float SPEED_LIMIT = 11.2f;  // 25 mph in m/s
    static constexpr float STEP = 1.0f / 60.0f;

    Game();
    void init(uint32_t seed);
    // Advance the game by 'dt' seconds (internally uses fixed 60 Hz steps).
    void update(const Input& in, float dt);

    // ---- state the renderer and tests read
    World world;
    Vehicle vehicles[MAX_VEHICLES];
    AiDriver ai[MAX_VEHICLES];
    Ped peds[MAX_PEDS];
    int playerPed;
    int playerCar;

    Vec3 camPos, camTarget;
    float camYaw, camPitch, camDist;
    float camOrbit;              // in the car: look offset from straight ahead
    float camRoll;               // head tilt (falls, g-forces)
    float headBob;               // walking bob phase
    Vec3 camUp() const;

    // police work
    int stopVehicle, stopPed, stopStage;
    float stopTimer;
    float fleeTimer;             // >0 means the stopped driver will bolt when it hits 0
    bool pursuit;
    int pursuitVehicle, pursuitPed;
    float lostTimer;
    int custodyPed;              // suspect walking with the player or sitting in the car
    int backupCount;
    float radioWait;             // dispatch is checking something
    int radioPending;            // which check (ACT_RUN_ID / ACT_RUN_PLATE)
    float cuffProgress;

    // world AI
    SignalPhase signals;
    float chatterTimer;
    int patrolStopsSeen;
    Vec2 lastSeen;               // where the fleeing suspect was last seen
    bool suspectVisible;

    // callouts
    int calloutState, calloutType;
    Vec2 calloutPos;
    float calloutTimer, nextCalloutIn;
    int calloutVehicle, calloutPed;
    bool calloutSpotted;
    int calloutWitness;          // victim / witness who can give a statement (-1 none)
    bool witnessTalked;
    int calloutRoom;             // burglary: the shop being broken into
    int calloutExtra[3];         // bystanders, the second wreck, ...
    int emsUnit, fireUnit;       // ambulance / fire engine sent to the call
    // ---- Officer health: the body and the vest have separate bars
    enum HurtKind { HURT_BULLET = 0, HURT_BLUNT, HURT_CAR, HURT_CRASH };
    static constexpr float OFFICER_MAX = 100.0f, VEST_MAX = 100.0f;
    float officerHp;      // 0..100: at 0 the officer is down
    float vestHp;         // 0..100: soaks up shots to the chest; 0 = the vest is spent
    float hurtTimer;      // seconds since the last hit (health creeps back after a while)
    float hitFlash;       // red edge on the screen after a hit
    float downTimer;      // > 0: officer down, waiting to wake up at the precinct
    float lastCarHealth;  // to feel hard crashes from inside the car
    int timesDown;
    bool deskSawHurt;     // the desk sergeant already sent you to the first aid kit
    void hurtOfficer(float amount, int kind, const Vec2& from);
    void updateCombat(float dt);
    void updateBrawler(int pedIdx, float dt);
    bool hasCover(const Vec2& shooter, const Vec2& target) const;
    void suspectShoots(int pedIdx);
    void officerDown();
    void respawnAtPrecinct();
    void respawnAtHospital();
    // ---- Sidearm: hold L2 on foot to draw and aim; Cross orders whoever you cover to drop it / show hands
    bool aiming;
    float pistolDraw;     // 0 holstered .. 1 up and aimed (animation)
    int coverTarget;      // the person in your sights (-1)
    float orderCooldown;
    int weapon;           // 0 the pistol, 1 the taser (D-pad right on foot switches)
    int taserCartridges;  // shots left (2; the locker refills them)
    float taserWire;      // > 0: the probes' wires are out (seconds left to show them)
    Vec2 taserAt;         // where the probes landed
    static const int TASER_SHOTS = 2;
    static constexpr float TASER_RANGE = 7.5f;
    int aimedTarget() const;   // a suspect near the middle of the view within 20 m, or -1
    void updateSidearm(float dt);
    // Dispatch reminds you about seized evidence you walked out of the precinct with
    int lastInterior;
    float evidenceRemind;      // > 0: counting down to the reminder
    void manageReminders(float dt);
    // ---- Sergeant mode: at Sergeant rank you can give patrol units orders over the radio
    int freePatrolUnit(const Vec2& near) const;
    int unitOnOrder(int order) const;
    void orderUnit(int v, int order, const Vec2& where);
    void updateOrder(int v, float dt);
    void releaseUnit(int v);
    bool perimeterHolds(const Vec2& p) const;   // a perimeter car is close enough to keep the suspect in
    void healOfficer() { officerHp = OFFICER_MAX; vestHp = VEST_MAX; hurtTimer = 100.0f; deskSawHurt = false; }
    // ---- Tow trucks: a flatbed comes for a wreck, loads it and drives it away
    int towTruck, towWreck, towStage;   // stage 0 none, 1 en route, 2 loading, 3 leaving
    float towTimer;
    float towTilt;                      // 0 flat .. 1 the flatbed is a ramp (rendering)
    Vec2 towFrom; float towFromHeading;
    bool requestTow(int wreck);         // false: nothing free / already busy
    int towableNear(const Vec2& p) const;   // a wreck within 45 m worth towing, or -1
    void manageTow(float dt);
    // The impound yard keeps the last cars that were towed; they're parked there when you visit
    struct Towed { int model; uint8_t color[3]; char plate[8]; float dent[4]; bool wreck; };
    static const int TOWED_LOG = 4;
    Towed towed[TOWED_LOG];
    int towedCount;
    int yardCar[8];
    int yardClerk;
    // Owners come to collect their cars: walk in to the clerk, show papers (you can check them),
    // then drive out through the gate. Now and then the papers are forged.
    int yardOwner, yardOwnerSlot, yardOwnerStage, yardOwnerStep;
    float yardOwnerTimer;
    bool yardOwnerBad, yardOwnerChecked;
    uint8_t yardReleased;   // slots whose car has gone home this visit
    void manageYard(float dt);
    void manageYardOwner(float dt);
    bool isYardCar(int v) const { for (int k = 0; k < 8; ++k) if (yardCar[k] == v) return true; return false; }
    int spareUnit;               // a spare cruiser on its way after yours was wrecked (-1: none)
    int spareCar;                // the spare, parked and waiting for you (-1: none)
    // ---- Partner officer: rides along, covers stops, chases runners, talks
    bool partnerOn;              // pause menu option (saved)
    int partnerPed;              // -1 when riding alone
    float partnerTimer;          // exits / chatter timing
    float partnerChatter;
    bool partnerSaidStop, partnerSaidRun, partnerSaidCover;
    int partnerTask;             // PT_NONE / PT_PASSENGER (deal with a stopped car's passenger)
    int partnerTaskCar;          // the car whose passenger the partner is handling
    int partnerCustodyPed;       // a second arrestee (the passenger), cuffed by the partner
    int armedThreat() const;     // an armed suspect facing the officers right now, or -1
    void bookOne(int pedIdx, bool* closesCallout, bool walkIn = false);
    // ---- Air support (Air 3) and the K-9 unit
    int airState;
    Vec3 airPos;                 // helicopter position (y = altitude)
    Vec2 airVel;
    float airHeading, airTimer, airOrbit, airLinger;
    Vec2 airAim;                 // where the searchlight points
    bool airSpotlight;           // searchlight on (dark out)
    bool airHasEyes;             // the suspect is under the helicopter
    int k9State, k9Car, k9Handler, k9Dog, k9Target;   // k9Target: car being sniffed or person being chased
    float k9Timer;
    int k9Corner;
    void requestAir();
    void requestK9();
    void updateAirSupport(float dt);
    void updateK9(float dt);
    Vec2 suspectPos() const;     // what the pursuit is chasing (car or person)
    // ---- Subway: trains and the people on the platforms
    struct Train { float pos, speed, timer; int track, phase; bool doorsOpen; };   // pos: along the hall from its middle
    Train trains[World::MAX_STATIONS];
    int playerStation;           // the station the officer is in (-1 on the street)
    void updateSubway(float dt);
    float pedGround(const Ped& p) const;          // floor height under someone (street, bridge, stairs, platform)
    void describeAt(const Vec2& p, bool underground, char* out, int outSize) const;   // "49 St - 7 Av station" below ground
    Vec2 levelRoute(const Ped& p, const Vec2& goal, bool goalUnderground) const;   // via the stairs if needed
    bool startNorthportCallout(const Node& n);
    void updateNorthportCallout(float dt);
    void updatePartner(float dt);
    void spawnPartner();
    void removePartner();
    float nextAmbientEms;        // seconds until an ambulance or fire engine passes by
    bool emsRequested;
    float emsTimer;

    bool cullFlip;               // graphics option: flip which triangle side is culled
    Haptics haptics;             // controller rumble, updated once per frame
    bool musicOn;                // pause menu option
    bool hasPerfOption;          // the platform offers a frame-rate mode (Vita)
    bool perfMode;               // Vita: smoother frame rate (lower resolution, shorter view)
    // Enterable rooms
    float doorOpen[World::MAX_INTERIORS];   // 0 closed .. 1 swung open
    int staffPed[World::MAX_INTERIORS][3];  // people spawned in each room (-1 = none)
    int jailPed[World::CELLS];              // prisoner in each holding cell (-1 = empty)
    int erPatient;                          // a hurt person on a bed in Hudson General's ER (-1)
    int erStory;
    float erPatientTimer;
    void manageHospital(float dt);
    Vec2 hospitalBay() const { return Vec2(world.hospitalDoor.x - 1.0f, world.hospitalCurb.z); }   // the curb right at the ER doors
    int erNight[3];                         // the night ER: a guard and two more people waiting
    float erAmbulanceTimer;
    int nightDrunk;                         // late at night a drunk sleeps it off in cell B (-1 = none)
    float drunkTalk;                        // cooldown between his mumbles
    float cellDoor[World::CELLS];           // 0 shut .. 1 swung open
    int lockupPed;                          // booked prisoner the officer is walking to a cell (-1 = none)
    int lockupCell;
    static const int TRAIL = 32;
    Vec2 trail[TRAIL];                      // the officer's footsteps in the precinct (the prisoner follows them)
    int trailSeq;
    Vec2 precinctPoint(float u, float d) const;   // room coordinates of the precinct to world
    void lodgePrisoner(int ped, bool walkIn);     // walk into the cell (or be put there by the desk)
    void managePrecinct(float dt);
    Vec2 followVia(const Vec2& from, const Vec2& goal) const;   // around furniture and walls along the officer's footsteps
    // ---- Precinct extras (Precinct.cpp): interviews, roll call with a BOLO, the lot
    int interviewPed;                       // prisoner across the interview table (-1 = none)
    int pendingLead;                        // callout type a prisoner tipped us about, sent when we're free
    void openInterview(int ped);
    void interviewAction(int action);
    void endInterview();
    void giveLead(int calloutType, const char* tip);
    // A lead becomes a short case: search an address, find the second suspect, book them
    // Stages: 1 serve the search warrant (raid the room), 2 find / stop the suspect, 3 stakeout
    int caseStage;
    int caseType, casePed, caseRoom, caseCar;
    Vec2 caseAddr;
    char caseWhere[64];
    void startCase(int type);
    void searchCaseAddress();
    void closeCase();
    void manageCase(float dt);
    // The raid: knock and announce, backup breaches, clear the room's corners, search it
    int raidStage;                          // 0 not yet, 1 announcing, 2 clearing, 3 cleared (search), 4 searched
    float raidTimer;
    int raidCop[2], raidOcc[2];
    int raidCleared;                        // bit per checkpoint
    Vec2 raidPoint(int k) const;            // the three corners to clear, then the spot to search (k = 3)
    void endRaid();
    // Stakeout: watch a door from the parked car until the suspect comes out
    Vec2 stakeAddr;
    float stakeTimer, stakeNeed, stakeWarn;
    float stakeSuspicion;                   // 0..1: they notice you watching; at 1 they bolt on foot
    int stakePeekPed;                       // someone checking the street from the doorway (-1 = nobody)
    float stakePeekTimer;
    bool stakePeeked;
    void startStakeout();
    // Court: every booked arrest waits for testimony; answers must match what you actually did
    enum { PC_WARRANT = 0, PC_LICENSE, PC_DUI, PC_GUN, PC_DRUGS, PC_STOLEN, PC_STOLEN_CAR, PC_ASSAULT, PC_RACING, PC_KINDS };
    struct CourtCase { char name[32]; bool idRan; int pc; bool needsEvidence, evidenceIn; };
    static const int MAX_COURT = 8;
    CourtCase court[MAX_COURT];
    int courtCount, courtAt, courtQ, courtRight, courtAnswer, courtOpts[3];
    bool courtMiss;                         // got the first question of this case wrong
    int shiftConvictions, shiftDismissed;
    void recordCourtCase(const Ped& s);
    // Appeals: a dismissed case can come back with new evidence. Evidence that was never
    // vouchered: voucher it now. A testimony mix-up: sometimes a witness comes forward.
    enum { APPEAL_EVIDENCE = 0, APPEAL_WITNESS };
    struct Appeal { char name[32]; int kind, pc; bool ready, evidenceIn; float timer; };
    static const int MAX_APPEALS = 4;
    Appeal appeals[MAX_APPEALS];
    int appealCount, appealAt, appealAnswer;
    bool hearingAppeals;
    int shiftAppealsWon;
    void addAppeal(const CourtCase& c, int kind);
    void manageAppeals(float dt);
    int appealsReady() const;
    void openAppealQuestion();
    void appealAnswerPick(int option);
    void startTestimony();                  // at the witness stand in Criminal Court
    int evidenceHeld() const;               // seized items not yet vouchered at the precinct
    static const char* pcText(int pc);
    void openCourtQuestion();
    void courtAnswerPick(int option);
    // ---- The end-of-tour report (your locker): this shift's numbers and the lieutenant's word
    int shiftStartScore, shiftStartArrests, shiftStartCitations, shiftStartWarnings, shiftStartMistakes, shiftStartEscapes;
    float shiftStartMinutes;
    int shiftCases, shiftBolos, shiftLeads;
    // Use of force this tour: weapons pointed at someone, taser hits, the unjustified ones
    int shiftDrawn, shiftTased, shiftForceBad;
    int lastCovered;   // who the drawn weapon was last pointed at (counted once per draw)
    // ---- Bodycam: four frames a second of where everyone was around you; a use of force saves a
    // clip (10 s before, 4 s after) that the CAD's BODYCAM tab replays as an overhead view
    struct BodyFrame { Vec2 me; float yaw; Vec2 p[6]; int id[6]; uint8_t kind[6]; uint8_t n;
                       Vec2 c[6]; float ch[6]; int cid[6]; uint8_t cn; };   // and the nearest cars (dashcam)
    static const int BODY_FRAMES = 64, BODY_CLIPS = 3, CLIP_FRAMES = 56;
    BodyFrame bodyRing[BODY_FRAMES];
    int bodyHead;
    float bodyTimer;
    struct BodyClip { BodyFrame f[CLIP_FRAMES]; int frames, eventFrame, subject; char caption[64]; int minutes; bool taser, unjustified, dash, reviewed; };
    BodyClip clips[BODY_CLIPS];
    float clipPlay;      // seconds since this clip came up on the CAM tab (replay starts at the event)
    int clipShown;       // clip + tab the replay was started for (-1: none)
    int clipCount, clipPick, clipPending;   // clipPending: frames still to record after the event (-1 none)
    void updateBodycam(float dt);
    void bodycamEvent(int subject, bool taser, bool unjustified, const char* caption);
    void dashcamEvent(int vehicle, const char* caption);   // the cruiser's camera: pursuits and crashes
    float lastDashCrash;
    // ---- Citizens at the precinct desk: a complaint or a thank-you after the way you handled them
    int complaintsDue, thanksDue, citizenPed, citizenKind;
    int seenWarnings, seenCitations, seenMistakes;
    void manageCitizens(float dt);
    // Vita loading: which room must be on the GPU right now (the one you're in, or the nearest
    // one whose door is close), given which are loaded (loaded[i] != 0). -1 = none urgent.
    int roomNeededSoon(const uint8_t* loaded) const;
    // Union rep at an IA interview: the PBA delegate comes to the precinct; with him there,
    // a first offense is talked down to counseling (career reprimands are saved)
    int iaRep;            // 0 not asked, 1 on his way, 3 walking in from the lobby, 2 here
    int iaRepStep;
    int repLeavingPed, repLeaveStep;   // after the interview he walks back out the front door
    float iaRepTimer;
    int iaRepPed;
    int iaReprimands;     // career total (saved)
    bool pauseSettings = false;   // the pause menu is showing its settings page
    int lastSettingsAction = 0;   // reopen Settings on the item you last changed
    // Builds: what's newest on GitHub (the Vita edition asks at startup) and the last update
    // installed from the iPhone. Shown on the pause menu's Updates page.
    bool pauseUpdates = false;          // the pause menu is showing its Updates page
    char newestBuild[16] = "";          // newest release's commit (7 chars), "" = not known
    int updateCheck = 0;                // 0 not asked, 1 asking, 2 up to date, 3 newer out, 4 couldn't reach GitHub,
                                        // 5 downloading the newer build, 6 downloaded (installs at the next start), 7 download failed
    float updateProgress = 0.0f;        // 0..1 while downloading
    bool installRequested = false;      // "Install now": the Vita side saves, installs and restarts
    void onUpdateProgress(float done);  // the Vita is downloading the newer build by itself
    void onUpdateDownloaded(bool ok);
    char lastUpdateNote[96] = "";       // "polypolice.vpk, Dec 9 01:12" (from ux0:data/PolyPolice/last_update.txt)
    void onUpdateCheck(const char* releaseSha);   // nullptr / "" = GitHub couldn't be reached
    void openUpdatesMenu();
    int forceCrashScene = -1;     // tests: 0 T-bone, 1 rear-end, 2 rollover (-1 = by chance)
    int pendingTowWreck = -1;     // a rolled car: dispatch sends a tow truck on its own
    float pendingTowTimer = 0.0f;
    int caseScroll = 0;           // CAD CASES tab: first case / appeal shown
    // ---- The Lieutenant's desk (rank 3+): hand cases to detectives, review footage, add a unit
    int extraUnits;
    float deskCaseTimer;
    void openLtDesk();
    void ltDeskAction(int action);
    // ---- A prisoner left at the ER may try to slip out
    bool medEscapeRolled;
    // ---- Internal Affairs: an unjustified use of force means a sit-down at the precinct
    bool iaPending, iaTold;
    int iaPed;
    void manageIA(float dt);
    void openIA();
    void iaAnswer(int action);
    // ---- Hurt prisoners go to Hudson General first; the hospital police watch them on a bed
    int medPed, medGuard, medStage;   // stage 1 being treated, 2 cleared and waiting for you
    float medTimer;
    bool prisonerNeedsMedical() const;
    void manageMedical(float dt);
    // ---- Night theft at the impound yard: an alarm, then a car rams out through the gate
    int yardTheftStage;
    float yardTheftTimer;
    void manageYardTheft(float dt);
    void beginShiftStats();
    void openReport();
    int briefingStage;                      // 0 not yet this shift, 1..3 talking, 4 done
    float briefingTimer;
    int briefingPed;                        // the lieutenant at the podium
    bool boloActive;
    int boloCar, boloModel;
    uint8_t boloColor[3];
    char boloPlate[8];
    char boloReason[24];
    float boloTimer;
    bool boloRadarSeen;
    void manageBriefing(float dt);
    void manageBolo(float dt);
    int lotCar[2];                          // cruisers parked in the precinct lot (-1 = none)
    int spawnParkedCruiser(int model, const Vec2& pos, float heading);
    void manageLot(float dt);
    void beginTrafficStop(int v);
    void doAction(int action);
    // Precinct life: a cruiser leaving or coming back, its officer walking to or from the door; the desk phone
    int lifeState;                          // 0 waiting, 1 officer to the car, 2 driving out, 3 waiting, 4 driving in, 5 officer to the door
    float lifeTimer;
    int lifeCar, lifePed, lifeStep;
    float phoneRing;                        // seconds of ringing left (the mixer plays it at the desk)
    float phoneTimer;
    Vec2 phonePos;
    void manageLife(float dt);
    bool isLotCar(int v) const { return v >= 0 && (v == lotCar[0] || v == lotCar[1]); }
    int playerInterior;                     // room the officer is standing in (-1 outdoors)
    bool frontOnRoad, rearOnRoad;           // for curb bumps under the player's car

    // CAD
    bool cadOpen;
    int cadTab;
    int incidentNumber;         // current/last incident number
    int callPriority;           // 1 = emergency, 2 = urgent, 3 = routine
    char callNarrative[2][60];  // what the caller reported
    CadPerson cadPerson;
    CadVehicle cadVehicle;
    static const int CAD_LOG_SIZE = 9;
    CadLogEntry cadLog[CAD_LOG_SIZE];   // newest first
    int cadLogCount;
    int unitStatus() const;
    // Time of day: the shift starts at 4:30 PM unless a day or night shift was chosen; 1 real min = 2 game min
    float gameMinutesF() const { return 16.0f * 60.0f + 30.0f + timeOffsetMinutes + clock / 30.0f; }
    int gameMinutes() const { return (int)gameMinutesF(); }
    bool lateNight() const { int m = gameMinutes() % 1440; return m >= 22 * 60 || m < 5 * 60; }
    void startShift(int minutesOfDay);   // jump the clock to a shift start (e.g. 22:00)
    void updateWeather(float dt);
    void offerCallout(int forceType = 0);   // 0 = pick by chance
    void startCallout();
    void endCallout(const char* reason);
    void exitVehicle(int pedIdx);
    void startPursuit(int v, int pedIdx);
    void endPursuit(bool caught);
    void endStop();
    void resolveStop(int action);
    float timeOffsetMinutes;
    Weather weather;
    void addCadLog(int kind, const char* fmt, ...);

    // UI
    Menu menu;
    Notice notices[MAX_NOTICES];
    char objective[112];
    char prompt[80];
    char subtitle[112];
    float subtitleTime;
    bool hasWaypoint;
    Vec2 waypoint;
    float radarSpeed;            // speed of the car ahead (shown when locking on)
    int radarTarget;

    // stats
    int score, arrests, citations, warnings, mistakes, escapes;
    // ---- Saving: career stats and settings survive between sessions. The platform code
    // writes the bytes to a file whenever saveRequested is set, then clears it.
    static const int SAVE_SIZE = 96;
    void writeSave(uint8_t* out) const;          // SAVE_SIZE bytes
    bool readSave(const uint8_t* in, int size);  // false if it isn't a valid save
    bool saveRequested;
    int shiftsWorked;
    float careerSeconds;
    uint32_t savedHash;
    float saveTimer;
    uint32_t statsHash() const;
    // ---- Career: ranks earned with points and arrests unlock patrol cars and paint schemes
    static const int RANKS = 5, LIVERIES = 5, PATROL_CARS = 2;
    int rank;                    // highest rank reached (never goes down)
    int livery, carChoice;       // chosen paint scheme and patrol car (saved)
    static const char* rankName(int r);
    static const char* rankShort(int r);        // "Sgt."
    static int rankPoints(int r);
    static int rankArrests(int r);
    static const char* liveryName(int l);
    static void liveryColor(int l, uint8_t out[3]);
    static int liveryRank(int l);
    static int carRank(int c);
    static int carModel(int c);
    int earnedRank() const;
    void checkPromotion();
    void applyPatrolCar();       // the cruiser takes the chosen model and paint (while parked)
    float clock;                 // seconds since start
    GameEvents events;
    Rng rng;

    // helpers used by tests and renderer
    bool playerInCar() const { return peds[playerPed].vehicle >= 0; }
    Vec2 playerPos() const;
    void notice(int kind, const char* fmt, ...);
    void say(const char* fmt, ...);  // dialogue subtitle
    void voice(int line, const Vec2& at);         // play a voiced line (if the voice bank has it)
    void voiceRadio(int line) { voice(line, playerPos()); }
    int partnerLine(int kowalskiLine) const;      // the same line in the partner's own voice
    // Suspects speak in a man's or a woman's voice (the women's lines follow the men's in the same order)
    void suspectVoice(int pedIdx, int line) {
        if (pedIdx < 0) return;
        voice(peds[pedIdx].female ? line - VO_S_COPS + VO_SF_COPS : line, peds[pedIdx].pos);
    }

    // Spawning (also used by tests and the preview renderer)
    int spawnPed(const Vec2& pos, float heading, float crimeLevel);
    int spawnPathPed(int kind);         // a jogger in the park or someone walking the bridge
    int dispatchUnit(int model, const Vec2& target);   // ambulance / fire engine, Code 3 to target
    void manageEmergencyUnits(float dt);
    Vec2 pathPoint(int kind, float s, float side) const;
    float pathLength(int kind) const;
    int spawnVehicle(int model, const Node& from, const Node& to, float along, float crimeLevel, bool withDriver);
    void despawnVehicle(int v);

private:
    Input prevInput, cur;
    bool inputEaten;   // a UI used this frame's button press
    float accumulator;

    bool pressed(bool Input::*b) const { return (cur.*b) && !(prevInput.*b); }
    void step(float dt);

    // Game.cpp
    void updatePlayerOnFoot(float dt);
    void updatePlayerInCar(float dt);
    void updateCamera(float dt);
    void updateNotices(float dt);
    void tryEnterOrExit();
    int pickTrafficModel(bool onAvenue);
    void makeCop(Ped& p);
    void manageTraffic(float dt);
    bool isInvolved(int v) const;
    void randomCivilianLook(Ped& p);
    void makePlate(char* out);

    // Traffic.cpp
    void initAiOnLane(int v, const Node& from, const Node& to);
    Node pickNextNode(int v, const Node& from, const Node& to);
    void updateAi(int v, float dt);
    void steerToward(int v, const Vec2& target, float targetSpeed, float dt);
    float signalLimit(int v, const Vec2& dir, float remaining, float speed);
    void honk(int v);

    // Peds.cpp
    void updatePeds(float dt);
    void manageAmbientPeds();
    int spawnAmbientPed(int a, int s);
    void attachToSidewalk(Ped& p);
    Vec2 loopPoint(const Ped& p, float pos) const;
    float loopLength(const Ped& p) const;
    void updateAmbientPed(int i, float dt);
    void panicNear(const Vec2& where, float radius);
    bool crossingAllowed(const Vec2& from, const Vec2& to) const;
    void movePed(Ped& p, const Vec2& wish, float speed, float dt);
    void enterVehicleAsDriver(int pedIdx, int v);

    // Police.cpp
    void updatePolice(float dt);
    void openStopMenu();
    void openRadioMenu();
    void openPauseMenu();
    void openSettingsMenu();      // the pause menu's settings page (still MENU_PAUSE: the game stays paused)
    void selectMenuAction(int action);   // highlight the menu line with this action
    void rebuildStopMenu();
    void handleMenu();
    void bookSuspect();
    void updateFootChase(float dt);
    void updateCallouts(float dt);
    int findTargetAhead() const;
    int stopTargetPed() const;
    Vec2 interactPoint() const;
    void addMenuItem(const char* text, int action, bool enabled);
    void spawnBackup();
    void managePatrols(float dt);
    void updatePatrol(int v, float dt);
    void updatePursuitVisibility(float dt);
    void radioChatter(float dt);
    void manageInteriors(float dt);
    void staffTalk(int ped);
    void checkCurbs();
    Vec2 routeVia(const Vec2& from, const Vec2& to) const;
    void updateCad();
    void cadRunPlate(int v);
};

const char* modelName(int model);
void colorName(const uint8_t c[3], char* out, int size);
void civilianPaint(uint32_t roll, uint8_t out[3]);   // an 80s Vice City paint (or an everyday one)
