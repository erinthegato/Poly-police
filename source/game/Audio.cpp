#include "Audio.h"
#include "Game.h"

AudioMixer::AudioMixer()
    : enginePitch(40), engineVol(0), engineTarget(40), engineVolTarget(0), sirenVol(0), sirenTarget(0), sirenMode(0),
      skidVol(0), skidTarget(0), hornVol(0), hornTarget(0), otherSirenVol(0), otherSirenTarget(0), otherSirenPan(0),
      ambienceVol(0.5f), inCar(false), enginePhase(0), engineSub(0), engineLP(0), sirenPhase(0), sirenSweep(0),
      otherPhase(0), otherSweep(0.3f), hornPhase1(0), hornPhase2(0), noiseLP1(0), noiseLP2(0), skidBP1(0), skidBP2(0),
      noise(22222u), crashEnv(0), crashLP(0), thumpEnv(0), thumpPhase(0), chirpTime(-1), clickEnv(0), stepEnv(0),
      stepPhase(0), lastBob(0), radioHiss(0), aiHornEnv(0), aiHornPhase1(0), aiHornPhase2(0), aiHornPitch(1) {}

float AudioMixer::rnd() {
    noise ^= noise << 13; noise ^= noise >> 17; noise ^= noise << 5;
    return (noise & 0xFFFF) / 32768.0f - 1.0f;
}

void AudioMixer::update(const Game& g) {
    inCar = g.playerInCar();
    const Ped& me = g.peds[g.playerPed];
    Vec2 listener = g.playerPos();
    // The player's own car (heard from inside when driving, from outside otherwise)
    const Vehicle& car = g.vehicles[g.playerCar];
    float dCar = (car.pos - listener).len();
    float carAtt = inCar ? 1.0f : clampf(1.0f - dCar / 60.0f, 0.0f, 1.0f);
    engineTarget = 32.0f + car.rpm * 110.0f;                    // Hz of the firing rhythm
    engineVolTarget = (car.driver >= 0 ? 0.16f + car.controls.throttle * 0.14f : 0.0f) * carAtt * (inCar ? 0.8f : 1.0f);
    sirenMode = car.siren;
    sirenTarget = car.siren != SIREN_OFF ? (inCar ? 0.32f : 0.42f * carAtt) : 0.0f;
    skidTarget = car.skid * 0.35f * carAtt;
    hornTarget = car.horn ? 0.3f * carAtt : 0.0f;

    // Loudest other siren (backup units)
    otherSirenTarget = 0.0f;
    for (int v = 0; v < Game::MAX_VEHICLES; ++v) {
        const Vehicle& o = g.vehicles[v];
        if (!o.active || v == g.playerCar || o.siren == SIREN_OFF) continue;
        Vec2 d = o.pos - listener;
        float vol = clampf(1.0f - d.len() / 300.0f, 0.0f, 1.0f) * 0.3f;
        if (vol > otherSirenTarget) {
            otherSirenTarget = vol;
            otherSirenPan = clampf(d.dot(headingDir(g.camYaw).right()) / maxf(d.len(), 1.0f), -1.0f, 1.0f);
        }
    }
    // One-shots from game events
    if (g.events.crash > 3.0f) crashEnv = maxf(crashEnv, clampf(g.events.crash / 18.0f, 0.2f, 1.0f));
    if (g.events.doorSlams > 0 || g.events.tackles > 0) { thumpEnv = 1.0f; thumpPhase = 0; }
    if (g.events.radioChirps > 0) { chirpTime = 0.0f; radioHiss = 0.6f; }
    if (g.events.cuffs > 0) clickEnv = 1.0f;
    if (g.events.honks > 0) {
        float vol = clampf(1.0f - g.events.honkDistance / 140.0f, 0.0f, 1.0f) * (inCar ? 0.12f : 0.2f);
        if (vol > 0.01f) { aiHornEnv = maxf(aiHornEnv, vol); aiHornPitch = 0.85f + rnd() * 0.15f; }
    }
    // Footsteps: one per half walk cycle on foot
    if (!inCar) {
        float spd = me.vel.len();
        float bob = sinf(g.headBob * 2.0f);
        if (spd > 0.5f && lastBob < 0.0f && bob >= 0.0f) { stepEnv = clampf(spd / 6.0f, 0.3f, 1.0f); stepPhase = 0; }
        lastBob = bob;
    }
    ambienceVol = inCar ? 0.25f : 0.55f;
}

void AudioMixer::render(float* out, int frames) {
    const float dt = 1.0f / RATE;
    for (int i = 0; i < frames; ++i) {
        // Smooth parameter changes to avoid clicks.
        enginePitch += (engineTarget - enginePitch) * 0.0005f;
        engineVol += (engineVolTarget - engineVol) * 0.001f;
        sirenVol += (sirenTarget - sirenVol) * 0.0008f;
        skidVol += (skidTarget - skidVol) * 0.002f;
        hornVol += (hornTarget - hornVol) * 0.004f;
        otherSirenVol += (otherSirenTarget - otherSirenVol) * 0.0005f;

        float n = rnd();
        float L = 0.0f, R = 0.0f;

        // ---- Engine: low rumble = filtered sawtooth + sub sine with a little roughness
        enginePhase += enginePitch * dt;
        if (enginePhase > 1.0f) enginePhase -= 1.0f;
        engineSub += enginePitch * 0.5f * dt;
        if (engineSub > 1.0f) engineSub -= 1.0f;
        float saw = enginePhase * 2.0f - 1.0f + n * 0.15f;
        engineLP += (saw - engineLP) * 0.06f;
        float eng = engineLP * 0.8f + sinf(engineSub * TWO_PI) * 0.5f;
        L += eng * engineVol; R += eng * engineVol;

        // ---- Siren: wail sweeps slowly (about 4 s), yelp sweeps fast (about 0.3 s)
        if (sirenVol > 0.001f) {
            float period = sirenMode == SIREN_YELP ? 0.32f : 4.2f;
            sirenSweep += dt / period;
            if (sirenSweep > 1.0f) sirenSweep -= 1.0f;
            float tri = sirenSweep < 0.5f ? sirenSweep * 2.0f : 2.0f - sirenSweep * 2.0f;
            float freq = 620.0f + tri * 780.0f;
            sirenPhase += freq * dt;
            if (sirenPhase > 1.0f) sirenPhase -= 1.0f;
            // Square-ish wave softened, like a real siren speaker
            float sq = sinf(sirenPhase * TWO_PI);
            sq = clampf(sq * 2.5f, -1.0f, 1.0f);
            L += sq * sirenVol * 0.6f; R += sq * sirenVol * 0.6f;
        }
        // ---- Other units' sirens, panned
        if (otherSirenVol > 0.001f) {
            otherSweep += dt / 3.8f;
            if (otherSweep > 1.0f) otherSweep -= 1.0f;
            float tri = otherSweep < 0.5f ? otherSweep * 2.0f : 2.0f - otherSweep * 2.0f;
            otherPhase += (600.0f + tri * 760.0f) * dt;
            if (otherPhase > 1.0f) otherPhase -= 1.0f;
            float s = clampf(sinf(otherPhase * TWO_PI) * 2.0f, -1.0f, 1.0f) * otherSirenVol * 0.5f;
            L += s * (1.0f - otherSirenPan * 0.6f); R += s * (1.0f + otherSirenPan * 0.6f);
        }
        // ---- Horn: two detuned tones
        if (hornVol > 0.001f) {
            hornPhase1 += 415.0f * dt; if (hornPhase1 > 1.0f) hornPhase1 -= 1.0f;
            hornPhase2 += 493.0f * dt; if (hornPhase2 > 1.0f) hornPhase2 -= 1.0f;
            float h = (clampf(sinf(hornPhase1 * TWO_PI) * 3.0f, -1, 1) + clampf(sinf(hornPhase2 * TWO_PI) * 3.0f, -1, 1)) * 0.5f;
            L += h * hornVol; R += h * hornVol;
        }
        // ---- Other drivers' horns: a short, slightly random-pitched double tone
        if (aiHornEnv > 0.001f) {
            aiHornPhase1 += 370.0f * aiHornPitch * dt; if (aiHornPhase1 > 1.0f) aiHornPhase1 -= 1.0f;
            aiHornPhase2 += 440.0f * aiHornPitch * dt; if (aiHornPhase2 > 1.0f) aiHornPhase2 -= 1.0f;
            float h = (clampf(sinf(aiHornPhase1 * TWO_PI) * 3.0f, -1, 1) + clampf(sinf(aiHornPhase2 * TWO_PI) * 3.0f, -1, 1)) * 0.5f;
            L += h * aiHornEnv; R += h * aiHornEnv;
            aiHornEnv *= 0.99988f;
            if (aiHornEnv < 0.02f) aiHornEnv *= 0.999f;
        }
        // ---- Tire squeal: band-passed noise
        if (skidVol > 0.001f) {
            skidBP1 += (n - skidBP1) * 0.35f;
            skidBP2 += (skidBP1 - skidBP2) * 0.25f;
            float sk = (skidBP1 - skidBP2) * 3.0f;
            L += sk * skidVol; R += sk * skidVol;
        }
        // ---- City ambience: distant traffic rumble (low-passed noise)
        noiseLP1 += (n - noiseLP1) * 0.01f;
        noiseLP2 += (noiseLP1 - noiseLP2) * 0.02f;
        float amb = noiseLP2 * 2.5f * ambienceVol;
        L += amb; R += amb * 0.9f;

        // ---- Crash: noisy thud that decays
        if (crashEnv > 0.001f) {
            crashLP += (n - crashLP) * 0.2f;
            float c = (crashLP * 0.7f + n * 0.3f) * crashEnv * 0.9f;
            L += c; R += c;
            crashEnv *= 0.99985f;
            if (crashEnv < 0.3f) crashEnv *= 0.9995f;
        }
        // ---- Door slam / tackle thump
        if (thumpEnv > 0.001f) {
            thumpPhase += 70.0f * dt;
            float t = sinf(thumpPhase * TWO_PI) * thumpEnv * 0.6f + n * thumpEnv * 0.1f;
            L += t; R += t;
            thumpEnv *= 0.9993f;
        }
        // ---- Footsteps: short filtered clicks
        if (stepEnv > 0.001f) {
            stepPhase += 1.0f;
            float s = n * stepEnv * 0.18f;
            L += s; R += s;
            stepEnv *= 0.9975f;
        }
        // ---- Handcuffs: metallic ratchet clicks
        if (clickEnv > 0.001f) {
            float t = 1.0f - clickEnv;
            float tick = fmodf(t * 40.0f, 1.0f) < 0.08f ? 1.0f : 0.0f;
            float c = tick * n * 0.5f * clickEnv;
            L += c; R += c;
            clickEnv -= dt * 2.0f;
        }
        // ---- Radio: two-tone chirp + a burst of squelch hiss
        if (chirpTime >= 0.0f) {
            float f = chirpTime < 0.08f ? 1400.0f : (chirpTime < 0.16f ? 1050.0f : 0.0f);
            float c = f > 0.0f ? sinf(chirpTime * f * TWO_PI) * 0.18f : 0.0f;
            L += c * 0.8f; R += c;
            chirpTime += dt;
            if (chirpTime > 0.2f) chirpTime = -1.0f;
        }
        if (radioHiss > 0.001f) {
            float h = n * radioHiss * 0.05f;
            L += h; R += h;
            radioHiss *= 0.99993f;
            if (radioHiss < 0.2f) radioHiss *= 0.9995f;
        }

        // Soft clip and write
        out[i * 2] = L / (1.0f + absf(L));
        out[i * 2 + 1] = R / (1.0f + absf(R));
    }
}
