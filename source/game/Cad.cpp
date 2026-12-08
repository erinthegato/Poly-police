// The in-car CAD (Computer Aided Dispatch) terminal: active call, person and
// vehicle query results, and a short incident log. Opened with R1 in the car.
#include "Game.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

int Game::unitStatus() const {
    if (pursuit) return UNIT_PURSUIT;
    if (custodyPed >= 0 && peds[custodyPed].state == PED_IN_CUSTODY) return UNIT_TRANSPORT;
    if (stopStage != STOP_NONE || custodyPed >= 0) return UNIT_ONSCENE;
    if (calloutState == CO_ACTIVE) return calloutSpotted ? UNIT_ONSCENE : UNIT_ENROUTE;
    return UNIT_AVAILABLE;
}

void Game::addCadLog(int kind, const char* fmt, ...) {
    for (int i = CAD_LOG_SIZE - 1; i > 0; --i) cadLog[i] = cadLog[i - 1];
    CadLogEntry& e = cadLog[0];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e.text, sizeof(e.text), fmt, ap);
    va_end(ap);
    e.minutes = gameMinutes();
    e.kind = kind;
    if (cadLogCount < CAD_LOG_SIZE) cadLogCount++;
}

// Look up a plate from the terminal (works on any car you can see, not just stopped ones).
void Game::cadRunPlate(int v) {
    if (v < 0 || !vehicles[v].active) { notice(0, "CAD: no vehicle to query. Get behind one first."); return; }
    const Vehicle& car = vehicles[v];
    CadVehicle& r = cadVehicle;
    r.valid = true;
    snprintf(r.plate, sizeof(r.plate), "%s", car.plate);
    char col[16];
    colorName(car.color, col, sizeof(col));
    if (col[0] >= 'a' && col[0] <= 'z') col[0] = (char)(col[0] - 32);
    snprintf(r.description, sizeof(r.description), "%s %s", col, modelName(car.model));
    r.minutes = gameMinutes();
    r.stolen = false;
    r.registrationExpired = false;
    if (isPoliceModel(car.model)) {
        snprintf(r.owner, sizeof(r.owner), "Hudson City PD (fleet)");
    } else {
        int owner = car.driver;
        // An abandoned car still belongs to whoever we pulled out of it.
        if (owner < 0) for (int i = 0; i < MAX_PEDS; ++i) if (peds[i].active && peds[i].homeCar == v) owner = i;
        if (owner >= 0) {
            Profile& pr = peds[owner].profile;
            if (pr.vehicleStolen) snprintf(r.owner, sizeof(r.owner), "Dana Whitfield (theft victim)");
            else pr.fullName(r.owner, sizeof(r.owner));
            r.stolen = pr.vehicleStolen;
            r.registrationExpired = pr.registrationExpired;
            pr.plateRan = true;
        } else {
            snprintf(r.owner, sizeof(r.owner), "Unknown");
        }
    }
    cadTab = CAD_VEHICLE;
    events.radioChirps++;
    addCadLog(r.stolen ? 2 : 0, "Plate %s: %s%s", r.plate, r.stolen ? "STOLEN" : "clear",
              r.registrationExpired ? ", reg expired" : "");
    if (r.stolen) notice(3, "CAD: plate %s returns STOLEN.", r.plate);
    if (menu.id == MENU_STOP) rebuildStopMenu();
}

void Game::updateCad() {
    if (!playerInCar()) { cadOpen = false; return; }
    if (menu.id != MENU_NONE) return;
    if (pressed(&Input::r1)) {
        inputEaten = true;
        cadOpen = !cadOpen;
        if (cadOpen) {
            // Open on the most useful tab.
            if (calloutState != CO_IDLE) cadTab = CAD_CALL;
            else if (stopStage != STOP_NONE && cadVehicle.valid) cadTab = CAD_VEHICLE;
        }
        return;
    }
    if (!cadOpen) return;
    inputEaten = true;
    if (cur.cadTabPick >= 0 && cur.cadTabPick < CAD_TABS) cadTab = cur.cadTabPick;
    if (pressed(&Input::circle)) { cadOpen = false; return; }
    if (pressed(&Input::right)) cadTab = (cadTab + 1) % CAD_TABS;
    if (pressed(&Input::left)) cadTab = (cadTab + CAD_TABS - 1) % CAD_TABS;
    if (cadTab == CAD_CASES) {   // D-pad up / down: scroll the docket and the appeals
        int total = courtCount + appealCount;
        if (pressed(&Input::down) && caseScroll < total - 1) caseScroll++;
        if (pressed(&Input::up) && caseScroll > 0) caseScroll--;
        caseScroll += cur.cadScroll;   // Vita: a drag on the page
        if (caseScroll < 0) caseScroll = 0;
        if (caseScroll > (total > 0 ? total - 1 : 0)) caseScroll = total > 0 ? total - 1 : 0;
    }
    if (cadTab == CAD_BODYCAM && clipCount > 0) {   // D-pad up / down: older and newer clips
        if (pressed(&Input::down)) clipPick = (clipPick + 1) % clipCount;
        if (pressed(&Input::up)) clipPick = (clipPick + clipCount - 1) % clipCount;
    }
    if (pressed(&Input::cross)) {
        if (cadTab == CAD_CALL && calloutState == CO_OFFERED) {
            startCallout();
        } else if (cadTab == CAD_VEHICLE) {
            cadRunPlate(stopVehicle >= 0 ? stopVehicle : radarTarget);
        } else if (cadTab == CAD_PERSON && stopPed >= 0 && radioWait <= 0.0f) {
            Profile& pr = peds[stopPed].profile;
            if (!pr.idChecked) notice(0, "CAD: get the subject's ID first.");
            else if (!pr.idRan) doAction(ACT_RUN_ID);
        }
    }
}
