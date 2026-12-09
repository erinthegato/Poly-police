// Installs a Poly Police .vpk over the installed game (the same files VitaShell would install).
// Used by the Vita edition at startup to pick up an update sent from an iPhone with VitaDrop.
#pragma once

// Unpacks every file of `vpkPath` into `appDir` (eboot.bin last), after checking that the VPK's
// sce_sys/param.sfo says TITLE_ID == `titleId`. `makeDir` creates one folder (it may exist).
// Returns the number of files written, or -1 with the reason in `msg`.
int applyVpkUpdate(const char* vpkPath, const char* appDir, const char* titleId,
                   int (*makeDir)(const char* path), char* msg, int msgSize);

// TITLE_ID from a param.sfo in memory (empty string if it has none).
void sfoTitleId(const unsigned char* sfo, int size, char* out, int outSize);
