// Touchscreen controls (Vita front touch). Touches become the same inputs the buttons
// make, so the game logic doesn't care where they came from:
//   in the car: tap the light controller (LIGHTS, WAIL, YELP, hold HORN, STOP = pull over,
//   RADIO, WIPER), tap the laptop to open the CAD and its tabs, tap the GPS map to set a route;
//   anywhere: tap a menu line to choose it; drag on the view to look around;
//   on foot: tap the view to do what the on-screen prompt says (talk, cuff, get in...).
#pragma once
#include "Scene.h"
#include "../game/Game.h"

struct TouchPoint { int id; float x, y; };   // x, y in 0..1 of the screen, y down

class TouchControls {
public:
    TouchControls();
    // Call once per frame before game.update, with the scene of the previous frame.
    void update(const TouchPoint* points, int count, const Scene& scene, const Game& game, Input& in);
    int taps() const { return tapCount; }   // how many times the player has tapped a control

private:
    enum Target { T_NONE = 0, T_MENU, T_CONSOLE, T_LAPTOP, T_GPS, T_VIEW };
    bool down;
    int finger;
    float startX, startY, lastX, lastY;
    int frames;
    bool dragged;
    Target target;
    int targetIndex;      // menu line / console button
    float targetU, targetV;
    float glanceTime;     // seconds left looking down at the controls
    int tapCount;
    float scrollAcc;      // drag on the CAD page, not yet turned into whole lines
    Target hitTest(const Scene& s, const Game& g, float x, float y, int* index, float* u, float* v) const;
    void tap(const Scene& s, const Game& g, Input& in);
};
