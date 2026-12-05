// Every civilian has a hidden "profile". The player uncovers it by questioning,
// running their ID through dispatch, breathalyzing and searching.
#pragma once
#include "../core/Math.h"

enum LicenseStatus { LICENSE_VALID = 0, LICENSE_EXPIRED, LICENSE_SUSPENDED, LICENSE_NONE };
enum WarrantLevel { WARRANT_NONE = 0, WARRANT_MISDEMEANOR, WARRANT_FELONY };
enum Contraband { ITEM_NONE = 0, ITEM_OPEN_CONTAINER, ITEM_DRUGS, ITEM_GUN, ITEM_STOLEN_GOODS };
enum Attitude { ATT_CALM = 0, ATT_NERVOUS, ATT_HOSTILE };
// Callout twists: the call isn't what it sounded like
enum Twist { TWIST_NONE = 0, TWIST_DIABETIC, TWIST_RECOVERED_CAR, TWIST_FIREWORKS, TWIST_OWNER, TWIST_JUST_LOUD };

struct Profile {
    char firstName[16];
    char lastName[16];
    int age;
    bool female;
    int license;
    int warrant;
    float bac;            // blood alcohol, legal limit 0.08
    int contraband;
    bool racing;          // seen street racing by the officer (reckless driving: arrestable)
    bool dogAlert;        // a K-9 alerted on their car
    bool vehicleStolen;
    bool registrationExpired;
    int attitude;
    float fleeChance;     // chance to run when pulled over / arrested
    float speeding;       // how far over the limit they drive (for ambient traffic)
    float clocked;        // speed measured by the officer's radar when the stop began (m/s)
    bool ranRedLight;     // the officer saw them run a red light (or a witness says so)
    bool assault;         // hit someone (domestic calls)
    bool statementTaken;  // a victim / witness told the officer what happened
    int twist;            // Twist: what they say when you first talk to them

    // What the player has discovered so far.
    bool idChecked;       // looked at the license
    bool idRan;           // dispatch returned results
    bool plateRan;
    bool breathTested;
    bool searched;

    void generate(Rng& rng, float crimeLevel);
    void fullName(char* out, int size) const;
    // True if the player has found a legal reason to arrest.
    bool hasProbableCause() const;
    // True if there is ANY real offense (found or not).
    bool isGuilty() const;
    // True if a ticket is justified by what the player discovered.
    bool hasCitableOffense() const;
};

const char* licenseText(int l);
const char* warrantText(int w);
const char* contrabandText(int c);
