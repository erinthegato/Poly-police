// Keeps the game up to date by itself over Wi-Fi: asks GitHub which build is newest and, when
// it's newer than this one, downloads it into UPDATE_DIR on a thread of its own (the game keeps
// running). The download is installed at the next start (or "Install now" in Pause > Updates).
#pragma once
#define UPDATE_DIR "ux0:data/PolyPolice/update"

void startUpdateCheck(const char* myBuild);   // PP_BUILD ("abc1234 2026-12-09" or "dev build")
// The check: 0 still asking; 1 answered (sha = the newest release's commit); -1 couldn't reach GitHub
int pollUpdateCheck(char* sha, int size);
// The download: 0 nothing yet / working (progress 0..1, -1 when it hasn't started); 1 downloaded; -1 failed
int pollUpdateDownload(float* progress);
