// Procedural sound: every sound is synthesized in code (no audio files).
// Platform independent: the PS3 layer asks it for stereo float samples.
#pragma once
#include "../core/Math.h"

class Game;

class AudioMixer {
public:
    static const int RATE = 48000;
    AudioMixer();
    // Called once per game frame with the latest state (reads events, positions).
    void update(const Game& g);
    // Fills 'frames' stereo frames (interleaved L,R) in the range -1..1.
    void render(float* out, int frames);

private:
    // Continuous sounds (targets set by update, smoothed per sample)
    float enginePitch, engineVol, engineTarget, engineVolTarget;
    float sirenVol, sirenTarget;
    int sirenMode;
    float skidVol, skidTarget;
    float hornVol, hornTarget;
    float otherSirenVol, otherSirenTarget, otherSirenPan;
    float ambienceVol;
    bool inCar;
    // Phases / filters
    float enginePhase, engineSub, engineLP;
    float sirenPhase, sirenSweep, otherPhase, otherSweep;
    float hornPhase1, hornPhase2;
    float noiseLP1, noiseLP2, skidBP1, skidBP2;
    uint32_t noise;
    // One-shot sounds
    float crashEnv, crashLP;
    float thumpEnv, thumpPhase;
    float chirpTime;    // radio beep sequence position (seconds), <0 = idle
    float clickEnv;     // handcuffs
    float stepEnv, stepPhase;
    float lastBob;
    float radioHiss;
    float aiHornEnv, aiHornPhase1, aiHornPhase2, aiHornPitch;  // other drivers honking
    float rnd();
};
