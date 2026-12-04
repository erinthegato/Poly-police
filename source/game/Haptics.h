// Controller rumble (DualShock 3). The game decides how strong each motor should be;
// the PS3 code just sends the two values to the pad.
//   large motor: 0..1, a heavy rumble (engine, crashes, curbs, big trucks passing)
//   small motor: on/off, a sharp buzz (clicks, radio, tire squeal, gravel)
#pragma once
#include "../core/Math.h"

class Game;

class Haptics {
public:
    Haptics();
    void reset();
    // Call once per rendered frame, after Game::update.
    void update(const Game& g, float dt);

    bool enabled;       // pause menu option
    float large;        // 0..1 heavy motor strength this frame
    bool small;         // light motor on/off this frame

    // Value for the DualShock 3 large motor (it doesn't spin below ~60, so low values jump up to that).
    uint8_t largeMotorByte() const;

private:
    float pulseLarge;   // decaying one-shot rumbles
    float smallTime;    // remaining time the small motor stays on
    int smallPattern;   // remaining short buzzes (radio double-buzz)
    float patternGap;
    float lastImpact;   // the player's car's last crash strength (to catch new hits)
    int lastPlayerState;
    float roadPhase;    // road texture under the tires
    float footPhase;    // footsteps when sprinting
    void kick(float strength);
    void buzz(float seconds);
};
