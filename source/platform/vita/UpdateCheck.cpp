// The newest release's commit comes from the release notes ("build <sha>", written by CI) through
// the GitHub API; the VPK itself from the release's download link. Both over HTTPS with the
// Vita's own HTTP library (it follows GitHub's redirect to its file server by itself).
#include "UpdateCheck.h"
#include <psp2/sysmodule.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/net/http.h>
#include <psp2/libssl.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/threadmgr.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

static const char* API_URL = "https://api.github.com/repos/erinthegato/Poly-police/releases/tags/latest";
static const char* VPK_URL = "https://github.com/erinthegato/Poly-police/releases/download/latest/polypolice.vpk";

static volatile int g_check = 0;      // 0 asking, 1 answered, -1 failed
static volatile int g_dl = 0;         // 0 nothing / working, 1 done, -1 failed
static volatile float g_progress = -1.0f;
static char g_sha[48];
static char g_mine[16];
static int g_tmpl = -1;
static char g_netMem[512 * 1024];
static char g_buf[96 * 1024];         // the API answer, then the download chunks

static bool netUp() {
    sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
    SceNetInitParam p;
    p.memory = g_netMem; p.size = sizeof(g_netMem); p.flags = 0;
    sceNetInit(&p);   // fails harmlessly if something already started it
    sceNetCtlInit();
    // Wi-Fi can take a moment after the game starts: wait up to 30 s for it
    for (int i = 0; i < 60; ++i) {
        int state = 0;
        if (sceNetCtlInetGetState(&state) >= 0 && state == SCE_NETCTL_STATE_CONNECTED) break;
        if (i == 59) return false;
        sceKernelDelayThread(500 * 1000);
    }
    sceSysmoduleLoadModule(SCE_SYSMODULE_SSL);
    sceSysmoduleLoadModule(SCE_SYSMODULE_HTTP);
    sceSysmoduleLoadModule(SCE_SYSMODULE_HTTPS);
    sceSslInit(300 * 1024);
    sceHttpInit(256 * 1024);
    // Public, read-only files: don't depend on the Vita's old certificate list. The VPK is still
    // checked before it's installed (a real VPK, for this game, every file unpacked).
    sceHttpsDisableOption(SCE_HTTPS_FLAG_SERVER_VERIFY);
    g_tmpl = sceHttpCreateTemplate("poly-police-vita", SCE_HTTP_VERSION_1_1, SCE_HTTP_PROXY_AUTO);
    if (g_tmpl < 0) return false;
    sceHttpSetAutoRedirect(g_tmpl, 1);
    sceHttpSetConnectTimeOut(g_tmpl, 15 * 1000 * 1000);
    sceHttpSetRecvTimeOut(g_tmpl, 30 * 1000 * 1000);
    return true;
}

// Opens a GET request; returns the request id (status 200) or -1. *conn is for closing.
static int openGet(const char* url, const char* accept, int* conn) {
    *conn = sceHttpCreateConnectionWithURL(g_tmpl, url, 0);
    if (*conn < 0) return -1;
    int req = sceHttpCreateRequestWithURL(*conn, SCE_HTTP_METHOD_GET, url, 0);
    if (req < 0) { sceHttpDeleteConnection(*conn); return -1; }
    if (accept) sceHttpAddRequestHeader(req, "Accept", accept, SCE_HTTP_HEADER_OVERWRITE);
    int status = 0;
    if (sceHttpSendRequest(req, NULL, 0) < 0 || sceHttpGetStatusCode(req, &status) < 0 || status != 200) {
        sceHttpDeleteRequest(req);
        sceHttpDeleteConnection(*conn);
        return -1;
    }
    return req;
}

static void closeGet(int req, int conn) {
    sceHttpDeleteRequest(req);
    sceHttpDeleteConnection(conn);
}

static int ask() {
    int conn;
    int req = openGet(API_URL, "application/vnd.github+json", &conn);
    if (req < 0) return -1;
    int got = 0;
    for (;;) {
        int n = sceHttpReadData(req, g_buf + got, sizeof(g_buf) - 1 - got);
        if (n <= 0) break;
        got += n;
        if (got >= (int)sizeof(g_buf) - 1) break;
    }
    closeGet(req, conn);
    g_buf[got] = 0;
    // "body":"build 0123abc..."
    const char* b = strstr(g_buf, "\"body\"");
    const char* k = b ? strstr(b, "build ") : 0;
    if (!k) return -1;
    k += 6;
    int i = 0;
    while (i < (int)sizeof(g_sha) - 1 && isxdigit((unsigned char)k[i])) { g_sha[i] = k[i]; ++i; }
    g_sha[i] = 0;
    return i >= 7 ? 1 : -1;
}

// A small text file next to the download says which build it is
static bool alreadyDownloaded() {
    SceIoStat st;
    if (sceIoGetstat(UPDATE_DIR "/polypolice.vpk", &st) < 0) return false;
    FILE* f = fopen(UPDATE_DIR "/build.txt", "r");
    if (!f) return false;
    char have[48] = "";
    size_t n = fread(have, 1, sizeof(have) - 1, f);
    fclose(f);
    have[n] = 0;
    return strncmp(have, g_sha, 7) == 0;
}

static int download() {
    sceIoMkdir("ux0:data/PolyPolice", 0777);
    sceIoMkdir(UPDATE_DIR, 0777);
    if (alreadyDownloaded()) return 1;
    // An older download (or half of one) goes first
    sceIoRemove(UPDATE_DIR "/polypolice.vpk");
    sceIoRemove(UPDATE_DIR "/polypolice.vpk.part");
    sceIoRemove(UPDATE_DIR "/build.txt");
    int conn;
    int req = openGet(VPK_URL, "application/octet-stream", &conn);
    if (req < 0) return -1;
    unsigned long long total = 0;
    if (sceHttpGetResponseContentLength(req, &total) < 0) total = 0;
    SceUID fd = sceIoOpen(UPDATE_DIR "/polypolice.vpk.part", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd < 0) { closeGet(req, conn); return -1; }
    unsigned long long got = 0;
    bool ok = true;
    g_progress = 0.0f;
    for (;;) {
        int n = sceHttpReadData(req, g_buf, sizeof(g_buf));
        if (n < 0) { ok = false; break; }
        if (n == 0) break;
        if (sceIoWrite(fd, g_buf, n) != n) { ok = false; break; }   // memory card full?
        got += (unsigned long long)n;
        if (total > 0) g_progress = (float)((double)got / (double)total);
    }
    sceIoClose(fd);
    closeGet(req, conn);
    if (ok && (got < 1024 || (total > 0 && got != total))) ok = false;   // cut off
    if (!ok) { sceIoRemove(UPDATE_DIR "/polypolice.vpk.part"); return -1; }
    if (sceIoRename(UPDATE_DIR "/polypolice.vpk.part", UPDATE_DIR "/polypolice.vpk") < 0) return -1;
    FILE* f = fopen(UPDATE_DIR "/build.txt", "w");
    if (f) { fprintf(f, "%s", g_sha); fclose(f); }
    return 1;
}

static int checkThread(SceSize args, void* argp) {
    (void)args; (void)argp;
    sceKernelDelayThread(3 * 1000 * 1000);   // let the game get going first
    if (!netUp()) { g_check = -1; return sceKernelExitDeleteThread(0); }
    int r = ask();
    g_check = r;
    // Newer than this build? Get it. (A "dev build" has nothing to compare: leave it alone.)
    bool dev = strncmp(g_mine, "dev", 3) == 0;
    if (r == 1 && !dev && strncmp(g_mine, g_sha, 7) != 0)
        g_dl = download();
    return sceKernelExitDeleteThread(0);
}

void startUpdateCheck(const char* myBuild) {
    snprintf(g_mine, sizeof(g_mine), "%s", myBuild ? myBuild : "dev");
    g_check = 0;
    g_dl = 0;
    g_progress = -1.0f;
    // Low priority: the game's frames come first
    SceUID t = sceKernelCreateThread("update check", checkThread, 0x10000100 + 40, 0x10000, 0, 0, NULL);
    if (t < 0 || sceKernelStartThread(t, 0, NULL) < 0) g_check = -1;
}

int pollUpdateCheck(char* sha, int size) {
    int s = g_check;
    if (s == 1) snprintf(sha, size, "%s", g_sha);
    return s;
}

int pollUpdateDownload(float* progress) {
    if (progress) *progress = g_progress;
    return g_dl;
}
