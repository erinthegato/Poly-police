#include "Audio.h"
#include "Game.h"
#include "Adpcm.h"
#include <stdlib.h>
#include <string.h>

// ------------------------------------------------------------------ music tracks
const char* musicFileName(int id) {
    static const char* N[MUS_COUNT] = {"main.adp", "patrol.adp", "pursuit.adp", "tension.adp", "arrest.adp", "indoors.adp"};
    return id >= 0 && id < MUS_COUNT ? N[id] : "";
}

static uint32_t rd32le(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

bool MusicTrack::load(uint8_t* bytes, uint32_t sz) {
    free(data); data = 0;
    if (!bytes || sz < 32 || memcmp(bytes, "PPMU", 4) != 0 || rd32le(bytes + 4) != 1) { free(bytes); return false; }
    rate = (int)rd32le(bytes + 8);
    channels = (int)rd32le(bytes + 12);
    samplesPerBlock = (int)rd32le(bytes + 16);
    frames = (int)rd32le(bytes + 20);
    loop = (rd32le(bytes + 24) & 1u) != 0;
    blocks = (int)rd32le(bytes + 28);
    if (channels != 2 || samplesPerBlock != 2048 || rate <= 0 || frames <= 0 ||
        32u + (uint32_t)blocks * (uint32_t)adpcm::blockBytes(channels, samplesPerBlock) > sz) { free(bytes); return false; }
    data = bytes;
    size = sz;
    return true;
}

// ------------------------------------------------------------------ sound bank
static const char* SOUND_NAMES[SND_COUNT] = {"siren_wail", "siren_yelp", "engine", "skid", "city", "radio",
                                             "crash", "door", "tackle", "cuffs", "horn", "shop_door"};

static uint32_t rd32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

SoundBank::SoundBank() { memset(samples, 0, sizeof(samples)); }
SoundBank::~SoundBank() { for (int i = 0; i < SND_COUNT; ++i) free(samples[i].data); }

int SoundBank::loaded() const {
    int n = 0;
    for (int i = 0; i < SND_COUNT; ++i) if (has(i)) n++;
    return n;
}

bool SoundBank::load(const uint8_t* bytes, uint32_t size) {
    if (!bytes || size < 12 || memcmp(bytes, "PPSB", 4) != 0 || rd32(bytes + 4) != 1) return false;
    uint32_t count = rd32(bytes + 8);
    uint32_t dataStart = 12 + count * 32;
    if (dataStart > size) return false;
    for (uint32_t e = 0; e < count; ++e) {
        const uint8_t* h = bytes + 12 + e * 32;
        char name[17];
        memcpy(name, h, 16);
        name[16] = 0;
        uint32_t rate = rd32(h + 16), off = rd32(h + 20), n = rd32(h + 24), flags = rd32(h + 28);
        if (dataStart + off + n * 2 > size || n == 0) continue;
        for (int id = 0; id < SND_COUNT; ++id) {
            if (strcmp(name, SOUND_NAMES[id]) != 0) continue;
            Sample& s = samples[id];
            free(s.data);
            s.data = (int16_t*)malloc(sizeof(int16_t) * n);
            if (!s.data) { s.count = 0; break; }
            const uint8_t* src = bytes + dataStart + off;
            for (uint32_t i = 0; i < n; ++i) s.data[i] = (int16_t)(uint16_t)(src[i * 2] | (src[i * 2 + 1] << 8));
            s.count = (int)n;
            s.rate = (float)rate;
            s.loop = (flags & 1u) != 0;
        }
    }
    return loaded() > 0;
}

AudioMixer::AudioMixer()
    : enginePitch(40), engineVol(0), engineTarget(40), engineVolTarget(0), sirenVol(0), sirenTarget(0), sirenMode(0),
      skidVol(0), skidTarget(0), hornVol(0), hornTarget(0), rainVol(0), rainTarget(0), rainLP(0), rainHP(0), rainDrop(0),
      rotorVol(0), rotorTarget(0), rotorPhase(0), rotorLP(0), rotorPan(0),
      trainVol(0), trainTarget(0), trainLP(0), squealVol(0), squealTarget(0), squealPhase(0), subT(0),
      ksNext(0), buskVol(0), buskTarget(0), buskPan(0), buskClock(0), buskStep(0),
      voices(0), radioQueued(0), vHP(0), vLPa(0), vLPb(0), vPrev(0), otherSirenVol(0), otherSirenTarget(0), otherSirenPan(0),
      phoneVol(0), phoneTarget(0), phonePan(0), phoneT(0),
      ambienceVol(0.5f), inCar(false), enginePhase(0), engineSub(0), engineLP(0), sirenPhase(0), sirenSweep(0),
      otherPhase(0), otherSweep(0.3f), hornPhase1(0), hornPhase2(0), noiseLP1(0), noiseLP2(0), skidBP1(0), skidBP2(0),
      noise(22222u), crashEnv(0), crashLP(0), gunEnv(0), gunTail(0), gunLP(0), gunPan(0), gunEcho(-1), gunEchoVol(0), thumpEnv(0), thumpPhase(0), chirpTime(-1), clickEnv(0), stepEnv(0),
      stepPhase(0), lastBob(0), radioHiss(0), aiHornEnv(0), aiHornPhase1(0), aiHornPhase2(0), aiHornPitch(1),
      bank(0), sirenSample(SND_SIREN_WAIL), indoor(0), lastArrests(0), duck(1.0f) {
    musicVolume = 0.55f;
    memset(&musicA, 0, sizeof(musicA)); memset(&musicB, 0, sizeof(musicB)); memset(&sting, 0, sizeof(sting));
    musicA.track = musicB.track = sting.track = -1;
    musicA.cachedBlock = musicB.cachedBlock = sting.cachedBlock = -1;
    memset(shots, 0, sizeof(shots));
    Voice none = {0, 0, 0, 0, 0, false};
    engineV = sirenV = otherV = skidV = cityV = none;
    otherV.pos = 1.7f * 22050.0f;   // backup sirens start out of step with ours
    for (int i = 0; i < 32; ++i) doorWasOpen[i] = 0;
    for (int i = 0; i < 3; ++i) { ksLen[i] = ksPos[i] = 0; }
    radioVoice.active = worldVoice.active = false;
    memset(ksBuf, 0, sizeof(ksBuf));
}

bool AudioMixer::startVoice(VoiceChan& c, int line, float vol, float pan, float delay) {
    if (!voices || !voices->has(line)) return false;
    const int spb = voices->samplesPerBlock;
    int frames = voices->frames[line];
    int maxFrames = (int)(sizeof(c.pcm) / sizeof(c.pcm[0]));
    if (frames > maxFrames) frames = maxFrames;
    int blocks = (frames + spb - 1) / spb;
    static int16_t tmp[1024];
    const uint8_t* p = voices->data + voices->offset[line];
    int n = 0;
    for (int b = 0; b < blocks && n < frames; ++b) {
        adpcm::decodeBlock(p + b * adpcm::blockBytes(1, spb), 1, spb, tmp);
        for (int k = 0; k < spb && n < frames; ++k) c.pcm[n++] = tmp[k];
    }
    c.frames = frames;
    c.line = line;
    c.pos = 0.0f;
    c.step = (float)voices->rate / RATE;
    c.vol = vol;
    c.pan = pan;
    c.delay = delay;
    c.active = true;
    return true;
}

void AudioMixer::play(int snd, float vol, float pitch, float pan) {
    if (!bank || !bank->has(snd) || vol < 0.005f) return;
    int slot = 0;
    for (int i = 0; i < MAX_SHOTS; ++i) {
        if (!shots[i].active) { slot = i; break; }
        if (shots[i].vol < shots[slot].vol) slot = i;   // steal the quietest
    }
    Voice& v = shots[slot];
    v.snd = snd; v.pos = 0; v.vol = vol; v.pan = clampf(pan, -1, 1); v.active = true;
    v.step = bank->get(snd).rate / RATE * pitch;
}

int AudioMixer::activeVoices() const {
    int n = 0;
    for (int i = 0; i < MAX_SHOTS; ++i) if (shots[i].active) n++;
    return n;
}

void AudioMixer::startMusic(MusicVoice& v, int track) {
    v.track = track;
    v.frame = 0; v.frac = 0.0f;
    v.cachedBlock = -1;
    v.vol = 0.0f;
    frameAt(v, 0, v.prevL, v.prevR);
    frameAt(v, 1, v.nextL, v.nextR);
}

void AudioMixer::frameAt(MusicVoice& v, int frame, float& l, float& r) {
    const MusicTrack& t = music[v.track];
    if (frame >= t.frames) { if (t.loop) frame %= t.frames; else { l = r = 0.0f; return; } }
    int blk = frame / t.samplesPerBlock;
    if (blk != v.cachedBlock) {
        adpcm::decodeBlock(t.data + 32 + blk * adpcm::blockBytes(t.channels, t.samplesPerBlock), t.channels, t.samplesPerBlock, v.block);
        v.cachedBlock = blk;
    }
    int i = frame - blk * t.samplesPerBlock;
    l = v.block[i * 2] * (1.0f / 32768.0f);
    r = v.block[i * 2 + 1] * (1.0f / 32768.0f);
}

// One output sample of a music voice (linear resampling from the track's rate). False when it has ended.
bool AudioMixer::musicStep(MusicVoice& v, float& L, float& R) {
    if (v.track < 0 || !music[v.track].ok()) return false;
    const MusicTrack& t = music[v.track];
    v.vol += (v.target - v.vol) * 0.00004f;   // ~0.5 s fades
    L += (v.prevL + (v.nextL - v.prevL) * v.frac) * v.vol;
    R += (v.prevR + (v.nextR - v.prevR) * v.frac) * v.vol;
    v.frac += (float)t.rate / RATE;
    while (v.frac >= 1.0f) {
        v.frac -= 1.0f;
        v.frame++;
        if (v.frame >= t.frames) {
            if (!t.loop) { v.track = -1; return false; }
            v.frame = 0;
        }
        v.prevL = v.nextL; v.prevR = v.nextR;
        frameAt(v, v.frame + 1, v.nextL, v.nextR);
    }
    return true;
}

float AudioMixer::sampleAt(const Sample& s, float pos) const {
    int i = (int)pos;
    float f = pos - i;
    int j = i + 1;
    if (j >= s.count) j = s.loop ? 0 : s.count - 1;
    return (s.data[i] * (1.0f - f) + s.data[j] * f) * (1.0f / 32768.0f);
}

// Continuous sound from a looping sample; returns false (so the synth plays) if the bank lacks it.
bool AudioMixer::mixLoop(Voice& v, int snd, float vol, float pitch, float pan, float& L, float& R) {
    if (!bank || !bank->has(snd)) return false;
    if (vol < 0.0005f) return true;
    const Sample& s = bank->get(snd);
    if (v.snd != snd) { v.snd = snd; v.pos = 0; }
    float x = sampleAt(s, v.pos) * vol;
    L += x * (1.0f - pan * 0.6f);
    R += x * (1.0f + pan * 0.6f);
    v.pos += s.rate / RATE * pitch;
    while (v.pos >= s.count) v.pos -= s.count;
    return true;
}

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
    bool below = me.underground;
    rainTarget = g.weather.rain * ((g.world.interiorAt(listener) >= 0 || below) ? 0.03f : 0.22f);
    // Voiced lines: radio calls queue up on the radio channel; people talk out loud where they stand
    for (int k = 0; k < g.events.voiceCount; ++k) {
        int line = g.events.voiceLines[k];
        if (!voices || !voices->has(line)) continue;
        if (voiceOnRadio(line)) {
            if (!radioVoice.active) startVoice(radioVoice, line, inCar ? 0.9f : 0.75f, 0.0f, 0.28f);   // after the chirp
            else if (radioQueued < 4) radioQueue[radioQueued++] = line;
        } else {
            Vec2 rel = g.events.voicePos[k] - listener;
            float d = rel.len();
            float vol = clampf(1.0f - d / 40.0f, 0.0f, 1.0f) * (inCar ? 0.6f : 1.0f);
            float pan = d > 0.5f ? clampf(rel.normalized().dot(headingDir(inCar ? g.vehicles[g.playerCar].heading : g.camYaw).right()), -1.0f, 1.0f) * 0.6f : 0.0f;
            if (vol > 0.05f) startVoice(worldVoice, line, vol, pan, 0.0f);   // the newest line wins
        }
    }
    if (!radioVoice.active && radioQueued > 0) {
        int line = radioQueue[0];
        for (int i = 1; i < radioQueued; ++i) radioQueue[i - 1] = radioQueue[i];
        radioQueued--;
        startVoice(radioVoice, line, inCar ? 0.9f : 0.75f, 0.0f, 0.5f);
    }
    // The desk phone in the precinct
    phoneTarget = 0.0f;
    if (g.phoneRing > 0.0f && g.world.precinctInterior >= 0 && g.playerInterior == g.world.precinctInterior) {
        Vec2 rel = g.phonePos - listener;
        float d = rel.len();
        phoneTarget = clampf(1.0f - d / 30.0f, 0.0f, 1.0f) * 0.12f;
        phonePan = d > 0.5f ? clampf(rel.normalized().dot(headingDir(g.camYaw).right()), -1.0f, 1.0f) * 0.5f : 0.0f;
    }
    // The busker on the platform
    buskTarget = 0.0f;
    if (below) {
        for (int i = 0; i < Game::MAX_PEDS; ++i) {
            const Ped& b = g.peds[i];
            if (!b.active || b.state != PED_COMMUTER || b.pathKind != 3) continue;
            Vec2 rel = b.pos - listener;
            float d = rel.len();
            buskTarget = clampf(1.0f - d / 45.0f, 0.0f, 1.0f) * 0.22f;
            buskPan = d > 0.5f ? clampf(rel.normalized().dot(headingDir(g.camYaw).right()), -1.0f, 1.0f) * 0.5f : 0.0f;
        }
    }
    // The subway: a train rumbling through the tunnel and the brakes squealing as it stops
    trainTarget = squealTarget = 0.0f;
    if (below && g.playerStation >= 0) {
        const Game::Train& t = g.trains[g.playerStation];
        if (t.phase == 1 || t.phase == 3) {
            float near = clampf(1.0f - (absf(t.pos) - 30.0f) / 70.0f, 0.0f, 1.0f);
            trainTarget = 0.35f * near * clampf(t.speed / 10.0f + 0.2f, 0.0f, 1.0f);
            if (t.phase == 1 && t.speed < 7.0f && t.speed > 0.5f) squealTarget = 0.06f;
        }
    }
    hornTarget = car.horn ? 0.3f * carAtt : 0.0f;
    // The helicopter: loud overhead, carries a long way, muffled inside the car or a building
    rotorTarget = 0.0f;
    if (g.airState != AIR_NONE) {
        Vec3 l(listener, 1.6f);
        float d = (g.airPos - l).len();
        rotorTarget = clampf(1.0f - d / 900.0f, 0.0f, 1.0f);
        rotorTarget = rotorTarget * rotorTarget * 0.32f * (inCar ? 0.55f : 1.0f) * (g.world.interiorAt(listener) >= 0 ? 0.3f : 1.0f);
        Vec2 rel = Vec2(g.airPos.x, g.airPos.z) - listener;
        float yaw = inCar ? g.vehicles[g.playerCar].heading : g.camYaw;
        rotorPan = rel.lenSq() > 1.0f ? clampf(rel.normalized().dot(headingDir(yaw).right()), -1.0f, 1.0f) * 0.6f : 0.0f;
    }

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
    // One-shots from game events: recorded sounds when the bank has them, synthesized otherwise
    bool rec = bank != 0;
    if (g.events.crash > 3.0f) {
        // Louder up close, quieter (and a little duller) far away, panned to where it happened
        Vec2 to = g.events.crashPos - listener;
        float dist = to.len();
        float fall = clampf(1.0f - dist / 140.0f, 0.0f, 1.0f);
        fall *= fall;
        float k = clampf(g.events.crash / 18.0f, 0.2f, 1.0f) * maxf(fall, dist < 1.0f ? 1.0f : 0.0f);
        float pan = 0.0f;
        if (dist > 2.0f) pan = clampf(to.normalized().dot(headingDir(g.camYaw).right()), -1.0f, 1.0f);
        if (k > 0.02f) {
            if (rec && bank->has(SND_CRASH)) play(SND_CRASH, 0.35f * fall + k * 0.65f, (0.92f + rnd() * 0.08f) * (1.0f - 0.12f * (1.0f - fall)), pan);
            else crashEnv = maxf(crashEnv, k);
        }
    }
    if (g.events.gunshots > 0) {
        // A sharp crack and a low boom, then the slap back off the buildings
        Vec2 to = g.events.gunshotPos - listener;
        float dist = to.len();
        float vol = clampf(1.0f - dist / 400.0f, 0.15f, 1.0f) * (inCar ? 0.6f : 1.0f);
        gunEnv = vol;
        gunTail = vol * 0.8f;
        gunPan = dist > 2.0f ? clampf(to.normalized().dot(headingDir(g.camYaw).right()), -1.0f, 1.0f) * 0.7f : 0.0f;
        gunEcho = 0.09f + dist / 340.0f * 0.3f;
        gunEchoVol = vol * 0.35f;
    }
    if (g.events.doorSlams > 0) {
        if (rec && bank->has(SND_DOOR)) play(SND_DOOR, inCar ? 0.6f : 0.8f, 0.95f + rnd() * 0.05f);
        else { thumpEnv = 1.0f; thumpPhase = 0; }
    }
    if (g.events.tackles > 0) {
        if (rec && bank->has(SND_TACKLE)) play(SND_TACKLE, 0.9f);
        else { thumpEnv = 1.0f; thumpPhase = 0; }
    }
    if (g.events.radioChirps > 0) {
        if (rec && bank->has(SND_RADIO)) play(SND_RADIO, 0.55f);
        else { chirpTime = 0.0f; radioHiss = 0.6f; }
    }
    if (g.events.tasers > 0) clickEnv = 1.0f;   // the taser's rapid clicking (the synthesized ratchet)
    if (g.events.cuffs > 0) {
        if (rec && bank->has(SND_CUFFS)) play(SND_CUFFS, 0.8f);
        else clickEnv = 1.0f;
    }
    if (g.events.honks > 0) {
        float vol = clampf(1.0f - g.events.honkDistance / 140.0f, 0.0f, 1.0f) * (inCar ? 0.12f : 0.2f);
        if (rec && bank->has(SND_HORN)) play(SND_HORN, vol * 2.6f, 0.88f + rnd() * 0.12f, rnd() * 0.5f);
        else if (vol > 0.01f) { aiHornEnv = maxf(aiHornEnv, vol); aiHornPitch = 0.85f + rnd() * 0.15f; }
    }
    // Shop doors: a bell when one swings open near the officer
    for (int r = 0; r < g.world.interiorCount && r < 32; ++r) {
        float o = g.doorOpen[r];
        if (o > 0.05f && doorWasOpen[r] <= 0.05f && (g.world.interiors[r].doorPos() - listener).len() < 12.0f)
            play(SND_SHOP_DOOR, g.world.interiors[r].type == INT_DELI || g.world.interiors[r].type == INT_DINER || g.world.interiors[r].type == INT_PIZZA ? 0.6f : 0.25f);
        doorWasOpen[r] = o;
    }
    // Indoors the street goes quiet
    indoor = (g.playerInterior >= 0 || me.underground) ? 1.0f : 0.0f;   // (and down in the subway)

    // ---- Soundtrack: follows what's happening
    int want = MUS_PATROL;
    if (g.menu.id == MENU_PAUSE || g.clock < 75.0f) want = MUS_MAIN;   // the theme opens every shift
    else if (g.pursuit) want = MUS_PURSUIT;
    else if (g.stopStage != STOP_NONE || g.calloutState == CO_ACTIVE) want = MUS_TENSION;
    else if (g.playerInterior >= 0) want = MUS_INDOORS;
    if (g.clock < 75.0f && g.pursuit) want = MUS_PURSUIT;
    if (!music[want].ok()) want = -1;
    if (want != musicA.track) {
        musicB = musicA;                       // the old track fades out...
        musicB.target = 0.0f;
        if (want >= 0) startMusic(musicA, want); else musicA.track = -1;   // ...as the new one fades in
    }
    float level = g.musicOn ? musicVolume : 0.0f;
    if (inCar) level *= 0.9f;
    musicA.target = level;
    // A short sting when a suspect is booked
    if (g.arrests > lastArrests && music[MUS_ARREST].ok()) { startMusic(sting, MUS_ARREST); sting.vol = level * 1.2f; }
    lastArrests = g.arrests;
    sting.target = level * 1.2f;
    // Footsteps: one per half walk cycle on foot
    if (!inCar) {
        float spd = me.vel.len();
        float bob = sinf(g.headBob * 2.0f);
        if (spd > 0.5f && lastBob < 0.0f && bob >= 0.0f) { stepEnv = clampf(spd / 6.0f, 0.3f, 1.0f); stepPhase = 0; }
        lastBob = bob;
    }
    ambienceVol = (inCar ? 0.25f : 0.55f) * (1.0f - 0.6f * indoor);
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
        rainVol += (rainTarget - rainVol) * 0.0002f;
        otherSirenVol += (otherSirenTarget - otherSirenVol) * 0.0005f;

        float n = rnd();
        float L = 0.0f, R = 0.0f;

        // ---- Engine: the recorded V8 idle, pitched up with the revs (or a synthesized rumble)
        if (mixLoop(engineV, SND_ENGINE, engineVol * 1.9f, enginePitch / 42.0f, 0.0f, L, R)) {} else {
        enginePhase += enginePitch * dt;
        if (enginePhase > 1.0f) enginePhase -= 1.0f;
        engineSub += enginePitch * 0.5f * dt;
        if (engineSub > 1.0f) engineSub -= 1.0f;
        float saw = enginePhase * 2.0f - 1.0f + n * 0.15f;
        engineLP += (saw - engineLP) * 0.06f;
        float eng = engineLP * 0.8f + sinf(engineSub * TWO_PI) * 0.5f;
        L += eng * engineVol; R += eng * engineVol;
        }

        // ---- Siren: wail sweeps slowly (about 4 s), yelp sweeps fast (about 0.3 s)
        int sirenSnd = sirenMode == SIREN_YELP ? SND_SIREN_YELP : SND_SIREN_WAIL;
        if (mixLoop(sirenV, sirenSnd, sirenVol * 1.2f, 1.0f, 0.0f, L, R)) {}
        else if (sirenVol > 0.001f) {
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
        if (mixLoop(otherV, SND_SIREN_WAIL, otherSirenVol * 1.1f, 0.97f, otherSirenPan, L, R)) {}
        else if (otherSirenVol > 0.001f) {
            otherSweep += dt / 3.8f;
            if (otherSweep > 1.0f) otherSweep -= 1.0f;
            float tri = otherSweep < 0.5f ? otherSweep * 2.0f : 2.0f - otherSweep * 2.0f;
            otherPhase += (600.0f + tri * 760.0f) * dt;
            if (otherPhase > 1.0f) otherPhase -= 1.0f;
            float s = clampf(sinf(otherPhase * TWO_PI) * 2.0f, -1.0f, 1.0f) * otherSirenVol * 0.5f;
            L += s * (1.0f - otherSirenPan * 0.6f); R += s * (1.0f + otherSirenPan * 0.6f);
        }
        // ---- Rain: soft noise outside; muffled with drops drumming on the roof in the car
        if (rainVol > 0.001f) {
            float r = rnd();
            rainLP += (r - rainLP) * (inCar ? 0.05f : 0.35f);
            float drops = 0.0f;
            if (inCar) {
                if (rnd() > 0.9985f) rainDrop = 0.8f + rnd() * 0.2f;   // a fat drop on the roof
                rainDrop *= 0.9965f;
                drops = rainDrop * (rnd() * 0.5f + 0.5f);
            }
            float sl = (rainLP + drops * 0.6f) * rainVol, sr = (rainLP * 0.9f + rnd() * 0.08f + drops * 0.6f) * rainVol;
            L += sl; R += sr;
        }
        // ---- Voices. The radio: band-passed (300 Hz - 3 kHz), a little overdriven, with hiss.
        if (radioVoice.active) {
            VoiceChan& c = radioVoice;
            if (c.delay > 0.0f) c.delay -= dt;
            else {
                int i0 = (int)c.pos;
                if (i0 + 1 >= c.frames) c.active = false;
                else {
                    float fr = c.pos - i0;
                    float v = (c.pcm[i0] * (1.0f - fr) + c.pcm[i0 + 1] * fr) / 32768.0f;
                    vHP += (v - vHP) * 0.039f;            // low cut ~300 Hz
                    float hp = v - vHP;
                    vLPa += (hp - vLPa) * 0.33f;          // high cut ~3 kHz (two poles)
                    vLPb += (vLPa - vLPb) * 0.33f;
                    float s = vLPb * 2.2f;
                    s = s / (1.0f + absf(s));             // the speaker breaks up a little
                    s += (rnd() - 0.5f) * 0.02f;
                    s *= c.vol;
                    L += s; R += s;
                    c.pos += c.step;
                }
            }
        }
        if (worldVoice.active) {
            VoiceChan& c = worldVoice;
            int i0 = (int)c.pos;
            if (i0 + 1 >= c.frames) c.active = false;
            else {
                float fr = c.pos - i0;
                float v = (c.pcm[i0] * (1.0f - fr) + c.pcm[i0 + 1] * fr) / 32768.0f * c.vol;
                L += v * (1.0f - c.pan); R += v * (1.0f + c.pan);
                c.pos += c.step;
            }
        }
        // ---- Desk phone: 440 + 480 Hz chopped at 20 Hz, 1 s on, 0.6 s off
        phoneVol += (phoneTarget - phoneVol) * 0.002f;
        if (phoneVol > 0.0005f) {
            phoneT += dt;
            if (phoneT > 8.0f) phoneT -= 8.0f;   // whole cycles of every tone and the cadence
            bool on = fmodf(phoneT, 1.6f) < 1.0f && fmodf(phoneT * 20.0f, 1.0f) < 0.5f;
            float v = on ? (sinf(phoneT * 440.0f * TWO_PI) + sinf(phoneT * 480.0f * TWO_PI)) * 0.5f * phoneVol : 0.0f;
            L += v * (1.0f - phonePan); R += v * (1.0f + phonePan);
        }
        // ---- Busker: pluck the next note of the arpeggio every 0.21 s; three strings ring together
        buskVol += (buskTarget - buskVol) * 0.0004f;
        if (buskVol > 0.001f) {
            buskClock += dt;
            if (buskClock > 0.21f) {
                buskClock -= 0.21f;
                static const float CH[4][4] = {{110.0f, 164.8f, 220.0f, 261.6f}, {87.3f, 174.6f, 220.0f, 261.6f},
                                              {130.8f, 196.0f, 261.6f, 329.6f}, {98.0f, 146.8f, 196.0f, 246.9f}};
                static const int PAT[8] = {0, 2, 1, 3, 2, 1, 3, 2};
                int chord = (buskStep / 8) % 4;
                float f = CH[chord][PAT[buskStep % 8]];
                int s = ksNext; ksNext = (ksNext + 1) % 3;
                ksLen[s] = clampi((int)(RATE / f), 16, KS_LEN - 1);
                ksPos[s] = 0;
                for (int k = 0; k < ksLen[s]; ++k) ksBuf[s][k] = (rnd() - 0.5f) * (buskStep % 8 == 0 ? 1.0f : 0.7f);
                buskStep++;
            }
            float out = 0.0f;
            for (int s = 0; s < 3; ++s) {
                if (ksLen[s] <= 0) continue;
                int i0 = ksPos[s], i1 = (ksPos[s] + 1) % ksLen[s];
                float v = ksBuf[s][i0];
                ksBuf[s][i0] = 0.5f * (v + ksBuf[s][i1]) * 0.996f;
                ksPos[s] = i1;
                out += v;
            }
            out *= buskVol;
            L += out * (1.0f - buskPan); R += out * (1.0f + buskPan);
        }
        // ---- Subway train: deep filtered rumble with the clack of the rail joints; brake squeal
        trainVol += (trainTarget - trainVol) * 0.0003f;
        squealVol += (squealTarget - squealVol) * 0.0005f;
        if (trainVol > 0.001f || squealVol > 0.001f) {
            trainLP += (rnd() - trainLP) * 0.02f;
            subT += dt;
            if (subT > 1000.0f) subT -= 1000.0f;
            float clack = fmodf(subT * 3.1f, 1.0f) < 0.03f ? 0.6f : 0.0f;
            squealPhase += 3150.0f * dt; if (squealPhase > 1.0f) squealPhase -= 1.0f;
            float s = (trainLP * 3.0f + clack * (rnd() - 0.5f)) * trainVol + sinf(squealPhase * TWO_PI) * squealVol * (0.7f + 0.3f * sinf(subT * 23.0f));
            L += s; R += s;
        }
        // ---- Helicopter: low-passed noise chopped by the blades (about 6 whops a second) and a hum
        rotorVol += (rotorTarget - rotorVol) * 0.0004f;
        if (rotorVol > 0.001f) {
            rotorPhase += 6.2f * dt;
            if (rotorPhase > 1.0f) rotorPhase -= 1.0f;
            rotorLP += (rnd() - rotorLP) * 0.06f;
            float chop = sinf(rotorPhase * PI);
            chop = chop * chop * chop * chop;
            float s = (rotorLP * 2.2f * (0.25f + chop) + sinf(rotorPhase * TWO_PI * 3.0f) * 0.05f) * rotorVol;
            L += s * (1.0f - rotorPan); R += s * (1.0f + rotorPan);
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
        if (mixLoop(skidV, SND_SKID, skidVol * 1.8f, 1.0f, 0.0f, L, R)) {}
        else if (skidVol > 0.001f) {
            skidBP1 += (n - skidBP1) * 0.35f;
            skidBP2 += (skidBP1 - skidBP2) * 0.25f;
            float sk = (skidBP1 - skidBP2) * 3.0f;
            L += sk * skidVol; R += sk * skidVol;
        }
        // ---- City ambience: distant traffic rumble (low-passed noise)
        if (!mixLoop(cityV, SND_CITY, ambienceVol * 0.9f, 1.0f, 0.0f, L, R)) {
            noiseLP1 += (n - noiseLP1) * 0.01f;
            noiseLP2 += (noiseLP1 - noiseLP2) * 0.02f;
            float amb = noiseLP2 * 2.5f * ambienceVol;
            L += amb; R += amb * 0.9f;
        }
        // ---- Recorded one-shots
        for (int k = 0; k < MAX_SHOTS; ++k) {
            Voice& v = shots[k];
            if (!v.active) continue;
            const Sample& s = bank->get(v.snd);
            float x = sampleAt(s, v.pos) * v.vol;
            L += x * (1.0f - v.pan * 0.6f);
            R += x * (1.0f + v.pan * 0.6f);
            v.pos += v.step;
            if (v.pos >= s.count - 1) v.active = false;
        }

        // ---- Crash: noisy thud that decays
        if (crashEnv > 0.001f) {
            crashLP += (n - crashLP) * 0.2f;
            float c = (crashLP * 0.7f + n * 0.3f) * crashEnv * 0.9f;
            L += c; R += c;
            crashEnv *= 0.99985f;
            if (crashEnv < 0.3f) crashEnv *= 0.9995f;
        }
        // ---- Gunshot
        if (gunEcho >= 0.0f) {
            gunEcho -= dt;
            if (gunEcho < 0.0f) { gunEnv = maxf(gunEnv, gunEchoVol); gunTail = maxf(gunTail, gunEchoVol * 0.7f); }
        }
        if (gunEnv > 0.001f || gunTail > 0.001f) {
            gunLP += (n - gunLP) * 0.08f;
            float c = n * gunEnv * 0.9f + gunLP * gunTail * 2.2f;
            L += c * (1.0f - gunPan); R += c * (1.0f + gunPan);
            gunEnv *= 0.9975f;
            gunTail *= 0.99965f;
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

        // ---- Soundtrack (ducked under the arrest sting)
        duck += ((sting.track >= 0 ? 0.25f : (radioVoice.active || worldVoice.active ? 0.45f : 1.0f)) - duck) * 0.0002f;
        {
            float mL = 0.0f, mR = 0.0f;
            musicStep(musicA, mL, mR);
            if (musicB.track >= 0) { musicStep(musicB, mL, mR); if (musicB.vol < 0.001f) musicB.track = -1; }
            L += mL * duck; R += mR * duck;
            musicStep(sting, L, R);
        }

        // Soft clip and write
        out[i * 2] = L / (1.0f + absf(L));
        out[i * 2 + 1] = R / (1.0f + absf(R));
    }
}
