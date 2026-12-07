// Sergeant mode: from Sergeant rank the patrol units in the district take orders over the radio.
//   back me up   - the nearest free unit drives to you, parks and stays a while
//   take a call  - hand the offered call to a unit instead of declining it
//   perimeter    - in a pursuit, units park on the corners ahead of the suspect; a perimeter car
//                  close to a runner keeps him from slipping away
#include "Game.h"
#include <stdio.h>
#include <string.h>

int Game::freePatrolUnit(const Vec2& near) const {
    int best = -1;
    float bestD = 1e9f;
    for (int v = 0; v < MAX_VEHICLES; ++v) {
        const Vehicle& c = vehicles[v];
        const AiDriver& d = ai[v];
        if (!c.active || d.role != ROLE_PATROL || d.order != ORD_NONE || c.driver < 0) continue;
        if (d.mode != DRIVE_CRUISE) continue;   // busy with a stop or a chase
        float dist = (c.pos - near).len();
        if (dist < bestD) { bestD = dist; best = v; }
    }
    return best;
}

int Game::unitOnOrder(int order) const {
    for (int v = 0; v < MAX_VEHICLES; ++v)
        if (vehicles[v].active && ai[v].role == ROLE_PATROL && ai[v].order == order) return v;
    return -1;
}

void Game::orderUnit(int v, int order, const Vec2& where) {
    Vehicle& car = vehicles[v];
    AiDriver& d = ai[v];
    d.order = order;
    d.orderTimer = 0.0f;
    d.mode = DRIVE_RESPOND;
    d.respondPos = where;
    d.sceneTimer = 0.0f;
    d.redRunner = false;
    d.next = pickNextNode(v, d.from, d.to);
    car.lightsOn = true;
    car.siren = order == ORD_CALL ? SIREN_OFF : SIREN_WAIL;
    voiceRadio(VO_DSP_UNITOK);
    events.radioChirps++;
}

void Game::releaseUnit(int v) {
    Vehicle& car = vehicles[v];
    AiDriver& d = ai[v];
    d.order = ORD_NONE;
    d.orderTimer = 0.0f;
    d.mode = DRIVE_CRUISE;
    d.cruiseSpeed = SPEED_LIMIT;
    d.stopClock = 0.0f;
    d.next = pickNextNode(v, d.from, d.to);
    car.lightsOn = false;
    car.siren = SIREN_OFF;
}

void Game::updateOrder(int v, float dt) {
    Vehicle& car = vehicles[v];
    AiDriver& d = ai[v];
    d.orderTimer += dt;
    if (car.driver < 0 || car.disabled()) { releaseUnit(v); return; }
    if (d.mode == DRIVE_RESPOND) {
        // Backup follows you if you move on before it gets there
        if (d.order == ORD_BACKUP && (d.respondPos - playerPos()).len() > 40.0f) d.respondPos = playerPos();
        if (d.order == ORD_PERIMETER && !pursuit) { releaseUnit(v); return; }
        if ((car.pos - d.respondPos).len() < 22.0f) {
            d.mode = DRIVE_STOPPED;
            d.sceneTimer = 0.0f;
            car.siren = SIREN_OFF;   // lights stay on at the scene
            if (d.order == ORD_BACKUP) notice(1, "%s: On scene with you, Sarge.", car.plate);
            if (d.order == ORD_PERIMETER) notice(1, "%s: In position on the perimeter.", car.plate);
            if (d.order == ORD_CALL) notice(1, "%s: On scene at the call.", car.plate);
        } else if (d.orderTimer > 150.0f) {
            releaseUnit(v);   // never got there (stuck in traffic): back to patrol
        }
        return;
    }
    if (d.mode == DRIVE_STOPPED) {
        d.sceneTimer += dt;
        bool done = false;
        if (d.order == ORD_BACKUP) done = (d.sceneTimer > 60.0f && (car.pos - playerPos()).len() > 60.0f) || d.sceneTimer > 180.0f;
        if (d.order == ORD_CALL) {
            done = d.sceneTimer > 40.0f;
            if (done) notice(1, "%s: Dispatch, code 4 on that call. Back in service.", car.plate);
        }
        if (d.order == ORD_PERIMETER) done = !pursuit;
        if (done) releaseUnit(v);
        return;
    }
    // Pulled into something else (a pursuit, a stop): the order is over
    releaseUnit(v);
}

bool Game::perimeterHolds(const Vec2& p) const {
    for (int v = 0; v < MAX_VEHICLES; ++v)
        if (vehicles[v].active && ai[v].order == ORD_PERIMETER && ai[v].mode == DRIVE_STOPPED && (vehicles[v].pos - p).len() < 60.0f)
            return true;
    return false;
}
