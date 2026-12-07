#include "Haptics.h"
#include "Game.h"

Haptics::Haptics() : enabled(true) { reset(); }

void Haptics::reset() {
    large = 0.0f;
    small = false;
    pulseLarge = 0.0f;
    smallTime = 0.0f;
    smallPattern = 0;
    patternGap = 0.0f;
    lastImpact = 0.0f;
    lastPlayerState = PED_NONE;
    roadPhase = 0.0f;
    footPhase = 0.0f;
}

void Haptics::kick(float strength) { pulseLarge = maxf(pulseLarge, clampf(strength, 0.0f, 1.0f)); }
void Haptics::buzz(float seconds) { smallTime = maxf(smallTime, seconds); }

uint8_t Haptics::largeMotorByte() const {
    if (large < 0.02f) return 0;
    return (uint8_t)clampf(60.0f + large * 195.0f, 0.0f, 255.0f);
}

void Haptics::update(const Game& g, float dt) {
    if (!enabled || g.menu.id == MENU_PAUSE) {
        large = 0.0f; small = false;
        pulseLarge = 0.0f; smallTime = 0.0f; smallPattern = 0;
        return;
    }
    const GameEvents& ev = g.events;
    const Ped& me = g.peds[g.playerPed];
    float steady = 0.0f;   // continuous rumble (engine, road)

    // ---- Things you feel anywhere
    if (ev.radioChirps > 0) { smallPattern = 2; patternGap = 0.0f; }     // the radio on your vest buzzes twice
    if (ev.cuffs > 0) buzz(0.12f);                                       // cuffs ratchet
    if (ev.tackles > 0) kick(0.85f);
    if (ev.officerHits > 0) { kick(0.9f); buzz(0.15f); }
    if (ev.gunshots > 0) buzz(0.05f);
    if (ev.doorSlams > 0) kick(0.35f);
    if (me.state == PED_KNOCKED && lastPlayerState != PED_KNOCKED) { kick(1.0f); buzz(0.25f); }
    lastPlayerState = me.state;
    // A crash nearby shakes the ground a little
    if (ev.crash > 6.0f && !g.playerInCar()) kick(0.25f);

    if (g.playerInCar()) {
        const Vehicle& car = g.vehicles[me.vehicle];
        float spd = car.speed();
        // Engine: a low idle shiver that grows with revs
        steady = maxf(steady, 0.05f + car.rpm * 0.12f);
        // Road texture: expansion joints and patches go by faster with speed
        roadPhase += spd * dt / 6.5f;
        if (roadPhase > 1.0f) { roadPhase -= 1.0f; if (spd > 6.0f) kick(0.08f + minf(spd, 30.0f) * 0.004f); }
        // Tires losing grip
        if (car.skid > 0.35f) { steady = maxf(steady, car.skid * 0.35f); if (car.skid > 0.6f) buzz(dt * 2.0f); }
        // Crashes: anything that adds to the car's last impact
        if (car.lastImpact > lastImpact + 1.5f) {
            float hit = car.lastImpact;
            kick(clampf(0.3f + hit / 20.0f, 0.3f, 1.0f));
            if (hit > 10.0f) buzz(0.3f);
        }
        lastImpact = car.lastImpact;
        if (ev.bumps > 0) { kick(0.25f + ev.bumpStrength * 0.5f); buzz(0.06f); }
        if (car.disabled()) steady = 0.0f;
        // The siren's wail is felt through the steering wheel, faintly
        if (car.siren != SIREN_OFF) steady += 0.03f;
    } else {
        lastImpact = 0.0f;
        // Heavy footsteps while sprinting
        float spd = me.vel.len();
        if (spd > 4.5f) {
            footPhase += spd * dt / 1.3f;
            if (footPhase > 1.0f) { footPhase -= 1.0f; kick(0.12f); }
        }
        // Buses and trucks rumble the sidewalk as they pass
        for (int v = 0; v < Game::MAX_VEHICLES; ++v) {
            const Vehicle& c = g.vehicles[v];
            if (!c.active || !isHeavyModel(c.model)) continue;
            float d = (c.pos - me.pos).len();
            if (d < 14.0f) steady = maxf(steady, (1.0f - d / 14.0f) * (0.08f + minf(c.speed(), 12.0f) * 0.012f));
        }
    }

    // ---- Mix
    pulseLarge = maxf(0.0f, pulseLarge - dt * 3.2f);
    large = clampf(maxf(steady, pulseLarge), 0.0f, 1.0f);
    if (smallPattern > 0 && smallTime <= 0.0f) {
        patternGap -= dt;
        if (patternGap <= 0.0f) { buzz(0.09f); smallPattern--; patternGap = 0.22f; }
    }
    small = smallTime > 0.0f;
    smallTime = maxf(0.0f, smallTime - dt);
}
