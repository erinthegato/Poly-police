#include "Profile.h"
#include <stdio.h>
#include <string.h>

static const char* FIRST[] = {
    "James", "Maria", "Kevin", "Aisha", "Tony", "Sofia", "Marcus", "Linda", "Danny", "Grace",
    "Luis", "Rachel", "Hector", "Nina", "Patrick", "Keisha", "Victor", "Erin", "Sam", "Yuki",
    "Andre", "Carmen", "Frank", "Priya", "Joey", "Tanya", "Omar", "Megan", "Ray", "Lucia"};
static const char* LAST[] = {
    "Russo", "Okafor", "Kowalski", "Rivera", "Chen", "O'Brien", "Johnson", "Haddad", "Novak",
    "Washington", "Ramirez", "Kim", "Murphy", "Greenberg", "Santos", "Brooks", "Petrov", "Nguyen",
    "Fitzgerald", "Alvarez", "Moretti", "Jackson", "Schultz", "Delgado", "Park"};

void Profile::generate(Rng& rng, float crimeLevel) {
    // FIRST alternates male / female names, so the body matches the name on the license.
    uint32_t fi = rng.next() % (sizeof(FIRST) / sizeof(FIRST[0]));
    female = (fi & 1u) != 0;
    strncpy(firstName, FIRST[fi], sizeof(firstName) - 1);
    firstName[sizeof(firstName) - 1] = 0;
    strncpy(lastName, LAST[rng.next() % (sizeof(LAST) / sizeof(LAST[0]))], sizeof(lastName) - 1);
    lastName[sizeof(lastName) - 1] = 0;
    age = rng.rangeInt(18, 76);

    // crimeLevel 0 = ordinary citizen, 1 = very likely a criminal (callout suspects).
    float c = clampf(crimeLevel, 0.0f, 1.0f);
    float r = rng.unit();
    license = LICENSE_VALID;
    if (r < 0.06f + c * 0.25f) license = LICENSE_SUSPENDED;
    else if (r < 0.12f + c * 0.3f) license = LICENSE_EXPIRED;
    else if (r < 0.14f + c * 0.35f) license = LICENSE_NONE;

    r = rng.unit();
    warrant = WARRANT_NONE;
    if (r < 0.03f + c * 0.35f) warrant = WARRANT_FELONY;
    else if (r < 0.08f + c * 0.5f) warrant = WARRANT_MISDEMEANOR;

    bac = 0.0f;
    if (rng.chance(0.08f + c * 0.25f)) bac = rng.range(0.03f, 0.19f);

    r = rng.unit();
    contraband = ITEM_NONE;
    if (r < 0.02f + c * 0.15f) contraband = ITEM_GUN;
    else if (r < 0.07f + c * 0.3f) contraband = ITEM_DRUGS;
    else if (r < 0.09f + c * 0.35f) contraband = ITEM_STOLEN_GOODS;
    else if (bac > 0.05f && rng.chance(0.5f)) contraband = ITEM_OPEN_CONTAINER;

    vehicleStolen = rng.chance(0.02f + c * 0.3f);
    registrationExpired = rng.chance(0.07f);

    int guilt = (warrant != WARRANT_NONE) + (bac >= 0.08f) + (contraband >= ITEM_DRUGS) + vehicleStolen +
                (license == LICENSE_SUSPENDED);
    float rr = rng.unit();
    attitude = guilt > 0 ? (rr < 0.5f ? ATT_NERVOUS : (rr < 0.8f ? ATT_HOSTILE : ATT_CALM))
                         : (rr < 0.8f ? ATT_CALM : ATT_NERVOUS);

    fleeChance = 0.01f;
    if (warrant == WARRANT_FELONY) fleeChance += 0.35f;
    else if (warrant == WARRANT_MISDEMEANOR) fleeChance += 0.12f;
    if (vehicleStolen) fleeChance += 0.35f;
    if (contraband == ITEM_GUN || contraband == ITEM_DRUGS) fleeChance += 0.12f;
    if (bac >= 0.08f) fleeChance += 0.08f;
    if (attitude == ATT_HOSTILE) fleeChance += 0.1f;
    fleeChance = clampf(fleeChance, 0.0f, 0.85f);

    speeding = rng.chance(0.15f + c * 0.4f) ? rng.range(3.0f, 12.0f) : 0.0f;

    clocked = 0.0f;
    assault = false;
    racing = false;
    dogAlert = false;
    statementTaken = false;
    twist = TWIST_NONE;
    ranRedLight = false;
    idChecked = idRan = plateRan = breathTested = searched = false;
}

void Profile::fullName(char* out, int size) const {
    snprintf(out, size, "%s %s", firstName, lastName);
}

bool Profile::hasProbableCause() const {
    if (idRan && (warrant != WARRANT_NONE || license == LICENSE_SUSPENDED || license == LICENSE_NONE)) return true;
    if (breathTested && bac >= 0.08f) return true;
    if (searched && (contraband == ITEM_DRUGS || contraband == ITEM_GUN || contraband == ITEM_STOLEN_GOODS)) return true;
    if (plateRan && vehicleStolen) return true;
    if (statementTaken && assault) return true;
    if (racing) return true;
    return false;
}

bool Profile::isGuilty() const {
    return warrant != WARRANT_NONE || license == LICENSE_SUSPENDED || license == LICENSE_NONE ||
           bac >= 0.08f || contraband >= ITEM_DRUGS || vehicleStolen || assault;
}

bool Profile::hasCitableOffense() const {
    if (clocked > 11.2f + 2.3f) return true;  // more than 5 mph over the 25 mph limit
    if (ranRedLight) return true;
    if (idRan && license == LICENSE_EXPIRED) return true;
    if (plateRan && registrationExpired) return true;
    if (searched && contraband == ITEM_OPEN_CONTAINER) return true;
    if (breathTested && bac > 0.0f && bac < 0.08f && age < 21) return true;
    return false;
}

const char* licenseText(int l) {
    switch (l) {
        case LICENSE_VALID: return "VALID";
        case LICENSE_EXPIRED: return "EXPIRED";
        case LICENSE_SUSPENDED: return "SUSPENDED";
        default: return "NO LICENSE ON FILE";
    }
}

const char* warrantText(int w) {
    switch (w) {
        case WARRANT_MISDEMEANOR: return "ACTIVE MISDEMEANOR WARRANT";
        case WARRANT_FELONY: return "ACTIVE FELONY WARRANT";
        default: return "NO WARRANTS";
    }
}

const char* contrabandText(int c) {
    switch (c) {
        case ITEM_OPEN_CONTAINER: return "an open beer can";
        case ITEM_DRUGS: return "a bag of narcotics";
        case ITEM_GUN: return "an unregistered handgun";
        case ITEM_STOLEN_GOODS: return "a box of stolen electronics";
        default: return "nothing illegal";
    }
}
