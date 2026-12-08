#include "Touch.h"
#include "Mesh.h"

TouchControls::TouchControls()
    : down(false), finger(-1), startX(0), startY(0), lastX(0), lastY(0), frames(0), dragged(false),
      target(T_NONE), targetIndex(-1), targetU(0), targetV(0), glanceTime(0), tapCount(0), scrollAcc(0) {}

TouchControls::Target TouchControls::hitTest(const Scene& s, const Game& g, float x, float y, int* index, float* u, float* v) const {
    *index = -1;
    // Menus are drawn on top of everything
    if (g.menu.id != MENU_NONE) {
        int i = s.menuItemAt(g, x * Scene::HUD_W, y * Scene::HUD_H);
        if (i >= 0) { *index = i; return T_MENU; }
        if (g.menu.id == MENU_PAUSE) return T_NONE;
    }
    if (g.playerInCar()) {
        float cu, cv;
        int ci = s.screenCanvas[cabin::CONSOLE];
        if (s.canvasPoint(ci, x, y, &cu, &cv)) {
            const cabin::Screen& sc = cabin::screen(cabin::CONSOLE);
            int b = Scene::consoleButtonAt((float)sc.canvasW, (float)sc.canvasH, cu, cv);   // 0..6
            if (b >= 0) { *index = b; return T_CONSOLE; }
        }
        // The laptop and the GPS: a little margin around the glass for fat fingers
        const int screens[2] = {cabin::LAPTOP, cabin::GPS};
        for (int k = 0; k < 2; ++k) {
            ci = s.screenCanvas[screens[k]];
            if (!s.canvasPoint(ci, x, y, &cu, &cv)) continue;
            const cabin::Screen& sc = cabin::screen(screens[k]);
            float m = sc.canvasW * 0.06f;
            if (cu < -m || cv < -m || cu > sc.canvasW + m || cv > sc.canvasH + m) continue;
            *u = clampf(cu, 0.0f, (float)sc.canvasW);
            *v = clampf(cv, 0.0f, (float)sc.canvasH);
            return k == 0 ? T_LAPTOP : T_GPS;
        }
    }
    return T_VIEW;
}

void TouchControls::tap(const Scene& s, const Game& g, Input& in) {
    if (target != T_VIEW && target != T_NONE) tapCount++;
    switch (target) {
    case T_MENU:
        in.menuPick = targetIndex;
        break;
    case T_CONSOLE:
        glanceTime = 4.0f;
        switch (targetIndex) {
            case 0: in.circle = true; break;              // LIGHTS
            case 1: in.sirenPick = SIREN_WAIL; break;
            case 2: in.sirenPick = SIREN_YELP; break;
            case 4: in.l1 = true; break;                  // STOP: pull over the car ahead
            case 5: in.select = true; break;              // RADIO
            case 6: in.wiperToggle = true; break;         // WIPER
            default: break;                               // HORN is held, not tapped
        }
        break;
    case T_LAPTOP: {
        glanceTime = 4.0f;
        if (!g.cadOpen) { in.r1 = true; break; }
        const cabin::Screen& sc = cabin::screen(cabin::LAPTOP);
        if (targetV >= 38.0f && targetV < 70.0f) in.cadTabPick = (int)(targetU / (sc.canvasW / (float)CAD_TABS));
        else if (targetV < 38.0f) in.r1 = true;           // the title bar closes it
        else in.cross = true;                             // the page: accept the call / run the check
        break;
    }
    case T_GPS: {
        // Same mapping as Scene::drawGps: north-up, centered on the player, 0.42 px per meter
        const cabin::Screen& sc = cabin::screen(cabin::GPS);
        float mapH = sc.canvasH - 24.0f;
        if (targetV > mapH) break;
        const float scale = 0.42f;
        Vec2 p = g.playerPos() + Vec2((targetU - sc.canvasW * 0.5f) / scale, (targetV - mapH * 0.5f) / scale);
        in.waypointSet = true;
        in.waypointPos = p;
        break;
    }
    case T_VIEW:
        if (g.playerInCar()) {
            if (g.cadOpen) in.circle = true;                        // tap the road to put the laptop away
            else if (startY > 0.5f) glanceTime = 4.0f;               // lower half: look down at the controls
            else glanceTime = 0.0f;                                  // upper half: eyes back on the road
        }
        else if (g.prompt[0]) in.cross = true;                      // do what the prompt says
        break;
    default: break;
    }
    (void)s;
}

void TouchControls::update(const TouchPoint* pts, int count, const Scene& s, const Game& g, Input& in) {
    if (!g.playerInCar()) glanceTime = 0.0f;
    if (glanceTime > 0.0f) { glanceTime -= 1.0f / 60.0f; in.glance = true; }
    // Follow one finger at a time.
    const TouchPoint* p = 0;
    for (int i = 0; i < count; ++i) if (!down || pts[i].id == finger) { p = &pts[i]; break; }

    if (p && !down) {
        down = true;
        finger = p->id;
        startX = lastX = p->x;
        startY = lastY = p->y;
        frames = 0;
        scrollAcc = 0.0f;
        dragged = false;
        target = hitTest(s, g, p->x, p->y, &targetIndex, &targetU, &targetV);
    }
    if (p && down) {
        frames++;
        float dx = p->x - startX, dy = p->y - startY;
        if (dx * dx + dy * dy > 0.03f * 0.03f) dragged = true;
        if (target == T_CONSOLE && targetIndex == 3) in.r3 = true;   // HORN while the finger is on it
        if (target == T_LAPTOP && dragged && g.cadOpen) {
            // Drag the CAD page like a phone: finger up scrolls the list down, a line per ~5% of the screen
            glanceTime = 4.0f;
            scrollAcc += (lastY - p->y) / 0.05f;
            while (scrollAcc >= 1.0f) { in.cadScroll++; scrollAcc -= 1.0f; }
            while (scrollAcc <= -1.0f) { in.cadScroll--; scrollAcc += 1.0f; }
        }
        if (target == T_VIEW && dragged) {
            if (g.playerInCar()) {
                // Turn the head: the further you drag, the further you look
                in.rx = clampf(in.rx + dx * 3.0f, -1.0f, 1.0f);
                in.ry = clampf(in.ry + dy * 3.0f, -1.0f, 1.0f);
            } else {
                // On foot the stick is a turn rate: finger speed becomes stick deflection
                in.rx = clampf(in.rx + (p->x - lastX) * 45.0f, -1.0f, 1.0f);
                in.ry = clampf(in.ry + (p->y - lastY) * 45.0f, -1.0f, 1.0f);
            }
        }
        lastX = p->x;
        lastY = p->y;
        return;
    }
    if (!p && down) {
        // Released: a short touch that didn't move is a tap
        if (!dragged && frames < 40) tap(s, g, in);
        down = false;
        finger = -1;
        target = T_NONE;
    }
}
