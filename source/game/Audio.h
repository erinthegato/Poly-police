// Game audio: recorded sound effects (sirens, engine, crashes, the city at night...) played
// from a SoundBank, with synthesized versions as a fallback when no bank is loaded.
// Platform independent: the PS3 layer asks it for stereo float samples.
#pragma once
#include "Voices.h"
#include "../core/Math.h"

class Game;

enum SoundId { SND_SIREN_WAIL = 0, SND_SIREN_YELP, SND_ENGINE, SND_SKID, SND_CITY, SND_RADIO, SND_CRASH,
               SND_DOOR, SND_TACKLE, SND_CUFFS, SND_HORN, SND_SHOP_DOOR, SND_COUNT };

struct Sample {
    int16_t* data;   // mono PCM in host byte order
    int count;
    float rate;      // samples per second
    bool loop;
};

// Sound effects packed by tools/make_sounds.py (data/sounds.bin).
class SoundBank {
public:
    SoundBank();
    ~SoundBank();
    bool load(const uint8_t* bytes, uint32_t size);   // copies what it needs
    bool has(int id) const { return id >= 0 && id < SND_COUNT && samples[id].count > 0; }
    const Sample& get(int id) const { return samples[id]; }
    int loaded() const;
private:
    Sample samples[SND_COUNT];
};

// The soundtrack: compressed tracks (tools/make_music.py) picked by what's happening in the game.
enum MusicId { MUS_MAIN = 0, MUS_PATROL, MUS_PURSUIT, MUS_TENSION, MUS_ARREST, MUS_INDOORS, MUS_COUNT };
const char* musicFileName(int id);   // e.g. "main.adp"

struct MusicTrack {
    uint8_t* data;          // whole .adp file (owned)
    uint32_t size;
    int rate, channels, samplesPerBlock, frames, blocks;
    bool loop;
    MusicTrack() : data(0), size(0), rate(0), channels(0), samplesPerBlock(0), frames(0), blocks(0), loop(false) {}
    // Takes ownership of a malloc'ed buffer. Returns false (and frees it) if it isn't a valid track.
    bool load(uint8_t* bytes, uint32_t size);
    bool ok() const { return data != 0; }
};

class AudioMixer {
public:
    static const int RATE = 48000;
    AudioMixer();
    // Called once per game frame with the latest state (reads events, positions).
    void update(const Game& g);
    // Fills 'frames' stereo frames (interleaved L,R) in the range -1..1.
    void render(float* out, int frames);
    // Use recorded sounds (optional; without a bank everything is synthesized).
    void setBank(const SoundBank* b) { bank = b; }
    // Voiced lines (optional voices.bin): radio voices get the police-radio filter.
    void setVoices(const VoiceBank* v) { voices = v; }
    bool voicePlaying() const { return radioVoice.active || worldVoice.active; }
    int voiceLineNow() const { return radioVoice.active ? radioVoice.line : (worldVoice.active ? worldVoice.line : -1); }
    // A one-shot sound effect. pan: -1 left .. 1 right.
    void play(int snd, float vol, float pitch = 1.0f, float pan = 0.0f);
    int activeVoices() const;
    // Soundtrack (optional): takes ownership of the track.
    void setMusic(int id, const MusicTrack& t) { if (id >= 0 && id < MUS_COUNT) music[id] = t; }
    int currentMusic() const { return musicA.track; }
    float musicVolume;

private:
    // Continuous sounds (targets set by update, smoothed per sample)
    float enginePitch, engineVol, engineTarget, engineVolTarget;
    float sirenVol, sirenTarget;
    int sirenMode;
    float skidVol, skidTarget;
    float hornVol, hornTarget;
    float rainVol, rainTarget, rainLP, rainHP, rainDrop;   // rain: hiss outside, drumming on the roof inside
    float rotorVol, rotorTarget, rotorPhase, rotorLP, rotorPan;   // Air 3 overhead: the blade "whop"
    float trainVol, trainTarget, trainLP, squealVol, squealTarget, squealPhase, subT;
    // The subway busker: plucked strings (Karplus-Strong), an arpeggio around Am-F-C-G
    static const int KS_LEN = 640;
    float ksBuf[3][KS_LEN];
    int ksLen[3], ksPos[3], ksNext;
    float buskVol, buskTarget, buskPan, buskClock;
    int buskStep;
    // Voice playback: each clip is decoded whole when it starts (they're a few seconds long)
    struct VoiceChan {
        bool active; int line; float pos, step, vol, pan, delay; int frames;
        int16_t pcm[16000 * 7];
    };
    const VoiceBank* voices;
    VoiceChan radioVoice, worldVoice;
    int radioQueue[4], radioQueued;
    float vHP, vLPa, vLPb, vPrev;   // radio band-pass state
    bool startVoice(VoiceChan& c, int line, float vol, float pan, float delay);   // subway: rumble, brake squeal
    float otherSirenVol, otherSirenTarget, otherSirenPan;
    float phoneVol, phoneTarget, phonePan, phoneT;   // the precinct desk phone: a two-tone trill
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
    float gunEnv, gunTail, gunLP, gunPan, gunEcho, gunEchoVol;   // gunshot: crack, boom and a street echo
    float thumpEnv, thumpPhase;
    float chirpTime;    // radio beep sequence position (seconds), <0 = idle
    float clickEnv;     // handcuffs
    float stepEnv, stepPhase;
    float lastBob;
    float radioHiss;
    float aiHornEnv, aiHornPhase1, aiHornPhase2, aiHornPitch;  // other drivers honking
    float rnd();

    // Sample playback
    struct Voice { int snd; float pos, step, vol, pan; bool active; };
    const SoundBank* bank;
    static const int MAX_SHOTS = 10;
    Voice shots[MAX_SHOTS];
    Voice engineV, sirenV, otherV, skidV, cityV;
    int sirenSample;
    float doorWasOpen[32];
    float indoor;
    float sampleAt(const Sample& s, float pos) const;

    // Music playback: two voices so one track can fade into the next, plus the arrest sting on top
    struct MusicVoice {
        int track;
        int frame;            // integer frame position
        float frac;           // position between frame and frame + 1
        float vol, target;
        int cachedBlock;
        int16_t block[4096];  // one decoded block (2048 stereo frames)
        float prevL, prevR, nextL, nextR;
    };
    MusicTrack music[MUS_COUNT];
    MusicVoice musicA, musicB, sting;
    int lastArrests;
    float duck;
    void startMusic(MusicVoice& v, int track);
    void frameAt(MusicVoice& v, int frame, float& l, float& r);
    bool musicStep(MusicVoice& v, float& L, float& R);
    bool mixLoop(Voice& v, int snd, float vol, float pitch, float pan, float& L, float& R);
};
