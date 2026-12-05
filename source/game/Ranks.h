// Career rank names, shared by the game and the precinct rank board.
// (Kept tiny on purpose: the room builder can't include Game.h, whose system headers
// define a 'quad' macro on the PS3 and Vita toolchains.)
#pragma once

static const int RANK_COUNT = 5;
static const char* const RANK_NAMES[RANK_COUNT] = {"Police Officer", "Senior Officer", "Sergeant", "Lieutenant", "Captain"};
