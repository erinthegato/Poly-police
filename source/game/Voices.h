// Voiced lines: dispatch, Air 3 and the K-9 handler on the radio, the partner and suspects
// out loud. One list (below) drives the game, the voice bank and tools/make_voices.py, which
// splits one ElevenLabs take per speaker into these lines, in this order.
//
// Voice bank (voices.bin, little endian):
//   "PPVO" u32 version(1) u32 rate u32 samplesPerBlock u32 count
//   count x { char name[24]; u32 offset (bytes from the start of the file); u32 frames; u32 blocks }
//   then the clips: mono IMA ADPCM blocks (see Adpcm.h)
#pragma once
#include <stdint.h>
#include <string.h>

enum VoiceSpeaker { SPK_DISPATCH = 0, SPK_AIR, SPK_K9, SPK_KOWALSKI, SPK_REYES, SPK_SUSPECT, SPK_SUSPECT_F, SPK_COUNT };

// VO(id, speaker, text). Keep each speaker's lines together and in recording order.
#define VOICE_LINES \
    VO(DSP_DUI,        SPK_DISPATCH, "Unit twenty-seven, respond to a possible drunk driver.") \
    VO(DSP_STOLEN,     SPK_DISPATCH, "Unit twenty-seven, stolen vehicle sighting in your area.") \
    VO(DSP_WANTED,     SPK_DISPATCH, "Unit twenty-seven, wanted felon spotted near your location.") \
    VO(DSP_SHOTS,      SPK_DISPATCH, "Unit twenty-seven, shots fired, respond code three.") \
    VO(DSP_BURGLARY,   SPK_DISPATCH, "Unit twenty-seven, burglary in progress.") \
    VO(DSP_CRASH,      SPK_DISPATCH, "Unit twenty-seven, two-car crash with injuries.") \
    VO(DSP_DOMESTIC,   SPK_DISPATCH, "Unit twenty-seven, domestic disturbance.") \
    VO(DSP_WAREHOUSE,  SPK_DISPATCH, "Unit twenty-seven, break-in at a Northport warehouse.") \
    VO(DSP_RACING,     SPK_DISPATCH, "Unit twenty-seven, street racers on Vernon Boulevard.") \
    VO(DSP_SMUGGLING,  SPK_DISPATCH, "Unit twenty-seven, suspicious unloading at the Northport docks.") \
    VO(DSP_PURSUIT,    SPK_DISPATCH, "All units, twenty-seven is in pursuit.") \
    VO(DSP_LOST,       SPK_DISPATCH, "All units, suspect lost. Code four.") \
    VO(DSP_BACKUP,     SPK_DISPATCH, "Copy, sending backup to your location.") \
    VO(DSP_STANDBY,    SPK_DISPATCH, "Ten-four, stand by.") \
    VO(DSP_BOOKED,     SPK_DISPATCH, "Copy, prisoner booked. Good work.") \
    VO(DSP_EMS,        SPK_DISPATCH, "EMS is en route.") \
    VO(DSP_SHIFT,      SPK_DISPATCH, "Twenty-seven, you're on. Stay safe out there.") \
    VO(AIR_INBOUND,    SPK_AIR,      "Air Three, copy. Inbound, about fifteen seconds out.") \
    VO(AIR_EYES,       SPK_AIR,      "Air Three, eyes on the suspect. We'll call it from up here.") \
    VO(AIR_CLEAR,      SPK_AIR,      "Air Three, clearing the area. Good work down there.") \
    VO(K9_ENROUTE,     SPK_K9,       "K-9 twelve, me and Rex are on the way.") \
    VO(K9_WARN,        SPK_K9,       "Police K-9! Stop or I'll send the dog!") \
    VO(K9_GOOD,        SPK_K9,       "Good boy! He's down, he's down!") \
    VO(K9_ALERT,       SPK_K9,       "He's alerting on the trunk. That's probable cause.") \
    VO(K_RUNNER,       SPK_KOWALSKI, "Runner! I'm on him!") \
    VO(K_GUN,          SPK_KOWALSKI, "Gun! He's got a gun! Get behind the car!") \
    VO(K_PASSENGER,    SPK_KOWALSKI, "I've got the passenger side.") \
    VO(K_CLEAR,        SPK_KOWALSKI, "Clear. Good job, partner.") \
    VO(K_INCAR,        SPK_KOWALSKI, "I've got him. I'll put him in the car.") \
    VO(K_WARRANT,      SPK_KOWALSKI, "Passenger's got a warrant. He's coming with us.") \
    VO(R_RUNNER,       SPK_REYES,    "Runner! I'm on him!") \
    VO(R_GUN,          SPK_REYES,    "Gun! He's got a gun! Get behind the car!") \
    VO(R_PASSENGER,    SPK_REYES,    "I've got the passenger side.") \
    VO(R_CLEAR,        SPK_REYES,    "Clear. Good job, partner.") \
    VO(R_INCAR,        SPK_REYES,    "I've got him. I'll put him in the car.") \
    VO(R_WARRANT,      SPK_REYES,    "Passenger's got a warrant. He's coming with us.") \
    VO(S_COPS,         SPK_SUSPECT,  "Cops!") \
    VO(S_GETAWAY,      SPK_SUSPECT,  "Get away from me!") \
    VO(S_GIVEUP,       SPK_SUSPECT,  "Don't shoot! I give up!") \
    VO(S_NOTHING,      SPK_SUSPECT,  "I didn't do nothing!") \
    VO(S_GETTINGOUT,   SPK_SUSPECT,  "Okay, okay. I'm getting out.") \
    VO(SF_COPS,        SPK_SUSPECT_F, "Cops!") \
    VO(SF_GETAWAY,     SPK_SUSPECT_F, "Get away from me!") \
    VO(SF_GIVEUP,      SPK_SUSPECT_F, "Don't shoot! I give up!") \
    VO(SF_NOTHING,     SPK_SUSPECT_F, "I didn't do nothing!") \
    VO(SF_GETTINGOUT,  SPK_SUSPECT_F, "Okay, okay. I'm getting out.")

enum VoiceLine {
#define VO(id, spk, text) VO_##id,
    VOICE_LINES
#undef VO
    VO_COUNT
};

inline int voiceSpeaker(int line) {
    static const uint8_t S[VO_COUNT + 1] = {
#define VO(id, spk, text) spk,
        VOICE_LINES
#undef VO
        0};
    return line >= 0 && line < VO_COUNT ? S[line] : 0;
}
inline const char* voiceName(int line) {
    static const char* N[VO_COUNT + 1] = {
#define VO(id, spk, text) #id,
        VOICE_LINES
#undef VO
        ""};
    return line >= 0 && line < VO_COUNT ? N[line] : "";
}
// Radio voices are heard through the car / shoulder radio; the rest out loud where the person is.
inline bool voiceOnRadio(int line) { int s = voiceSpeaker(line); return s == SPK_DISPATCH || s == SPK_AIR || line == VO_K9_ENROUTE || line == VO_K9_ALERT; }

// The bank in memory: clips are looked up by line name, so a bank built from an older list still works.
struct VoiceBank {
    const uint8_t* data;
    int size, rate, samplesPerBlock;
    int offset[VO_COUNT], frames[VO_COUNT];
    VoiceBank() : data(0), size(0), rate(16000), samplesPerBlock(256) { for (int i = 0; i < VO_COUNT; ++i) offset[i] = frames[i] = 0; }
    static uint32_t u32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
    bool load(const uint8_t* d, int n) {
        if (!d || n < 20 || memcmp(d, "PPVO", 4) != 0 || u32(d + 4) != 1) return false;
        data = d; size = n;
        rate = (int)u32(d + 8); samplesPerBlock = (int)u32(d + 12);
        int count = (int)u32(d + 16);
        for (int k = 0; k < count; ++k) {
            const uint8_t* e = d + 20 + k * 36;
            if (e + 36 > d + n) return false;
            char name[25]; memcpy(name, e, 24); name[24] = 0;
            for (int i = 0; i < VO_COUNT; ++i)
                if (strcmp(name, voiceName(i)) == 0) {
                    int off = (int)u32(e + 24), fr = (int)u32(e + 28), bl = (int)u32(e + 32);
                    if (off + bl * (4 + samplesPerBlock / 2) <= n) { offset[i] = off; frames[i] = fr; }
                }
        }
        return true;
    }
    bool has(int line) const { return data && line >= 0 && line < VO_COUNT && frames[line] > 0; }
};
