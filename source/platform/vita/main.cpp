// Poly Police - PS Vita edition entry point.
// Same game as the PS3 build; differences: PS1-style people, shorter draw distances,
// front touchscreen for the in-car screens and menus, R/L as gas/brake.
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/audioout.h>
#include <psp2/power.h>
#include <psp2/rtc.h>
#include <psp2/io/stat.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/sysmem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../game/Game.h"
#include "../../game/Build.h"
#include "../common/VpkUpdate.h"
#include "UpdateCheck.h"
#include <psp2/appmgr.h>
#include <psp2/io/dirent.h>
#include "../../game/Audio.h"
#include "../../render/Scene.h"
#include "../../render/Touch.h"
#include "Renderer.h"

// Plenty of heap for the city meshes, the people and the soundtrack
int _newlib_heap_size_user = 200 * 1024 * 1024;

static Game game;
static MeshLibrary meshes;
static Scene scene;
static Renderer renderer;
static AudioMixer mixer;
static SoundBank sounds;
static TouchControls touch;

// ------------------------------------------------------------------ chunk streaming
// A worker thread builds detailed city chunks near the player; the main thread uploads
// them (vitaGL calls stay on the main thread) and frees far ones.
static volatile int jobIn = -1, jobDone = -1;

static int chunkWorker(SceSize args, void* argp) {
    (void)args; (void)argp;
    for (;;) {
        int c = jobIn;
        if (c < 0) { sceKernelDelayThread(2000); continue; }
        meshes.buildChunk(game.world, c);
        __sync_synchronize();
        jobDone = c;
        jobIn = -1;
        while (jobDone >= 0) sceKernelDelayThread(1000);
    }
    return 0;
}

static void streamChunks() {
    Vec2 p = game.playerPos();
    int done = jobDone;
    if (done >= 0) {
        __sync_synchronize();
        int id = MeshLibrary::MESH_CHUNK0 + done;
        if (renderer.uploadMesh(meshes, id)) {
            meshes.releaseChunkCpu(done);
            meshes.chunkState[done] = MeshLibrary::CH_ON_GPU;
        } else {
            meshes.dropChunk(done);
        }
        jobDone = -1;
    }
    int ev[16];
    int n = meshes.chunksToEvict(game.world, p, ev, 16);
    for (int i = 0; i < n; ++i) {
        renderer.retireMesh(MeshLibrary::MESH_CHUNK0 + ev[i]);
        meshes.dropChunk(ev[i]);
    }
    if (jobIn < 0 && jobDone < 0) {
        Vec2 vel = game.playerInCar() ? game.vehicles[game.playerCar].vel : game.peds[game.playerPed].vel;
        Vec2 ahead = vel * 4.0f;
        if (ahead.len() > 160.0f) ahead = ahead.normalized() * 160.0f;
        int c = meshes.nextChunkToBuild(game.world, p, p + ahead);
        if (c >= 0) {
            meshes.chunkState[c] = MeshLibrary::CH_BUILDING;
            __sync_synchronize();
            jobIn = c;
        }
    }
}

// ------------------------------------------------------------------ audio
// The mixer runs on its own thread (sceAudioOutOutput blocks until the hardware wants
// more). A lock keeps game updates and mixing from overlapping.
static const int AUDIO_GRAIN = 1024;
static SceUID audioLock;
static int audioPort = -1;

static int audioThread(SceSize args, void* argp) {
    (void)args; (void)argp;
    static float mix[AUDIO_GRAIN * 2];
    static int16_t out[2][AUDIO_GRAIN * 2];
    int buf = 0;
    for (;;) {
        sceKernelLockMutex(audioLock, 1, NULL);
        mixer.render(mix, AUDIO_GRAIN);
        sceKernelUnlockMutex(audioLock, 1);
        for (int i = 0; i < AUDIO_GRAIN * 2; ++i) {
            float v = mix[i] * 32767.0f;
            out[buf][i] = (int16_t)(v > 32767.0f ? 32767 : (v < -32768.0f ? -32768 : v));
        }
        sceAudioOutOutput(audioPort, out[buf]);
        buf ^= 1;
    }
    return 0;
}

static void initAudio() {
    audioPort = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, AUDIO_GRAIN, AudioMixer::RATE, SCE_AUDIO_OUT_MODE_STEREO);
    if (audioPort < 0) { printf("no audio port\n"); return; }
    audioLock = sceKernelCreateMutex("audio", 0, 0, NULL);
    SceUID t = sceKernelCreateThread("audio", audioThread, 0x10000100 - 10, 0x10000, 0, SCE_KERNEL_CPU_MASK_USER_2, NULL);
    if (t >= 0) sceKernelStartThread(t, 0, NULL);
}

static uint8_t* loadFile(const char* path, uint32_t* size) {
    FILE* f = fopen(path, "rb");
    if (!f) { printf("missing %s\n", path); return 0; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* bytes = (uint8_t*)malloc(n);
    if (bytes && fread(bytes, 1, n, f) != (size_t)n) { free(bytes); bytes = 0; }
    fclose(f);
    *size = (uint32_t)n;
    return bytes;
}

static void loadSounds() {
    uint32_t size;
    uint8_t* bank = loadFile("app0:data/sounds.bin", &size);
    if (bank && sounds.load(bank, size)) mixer.setBank(&sounds);
    free(bank);   // the bank keeps its own copy
    static VoiceBank voiceBank;   // voiced lines (optional); keeps pointing into its file data
    uint8_t* vb = loadFile("app0:voices.bin", &size);
    if (vb && voiceBank.load(vb, (int)size)) mixer.setVoices(&voiceBank);
    for (int id = 0; id < MUS_COUNT; ++id) {
        char path[128];
        snprintf(path, sizeof(path), "app0:music/%s", musicFileName(id));
        uint8_t* bytes = loadFile(path, &size);
        if (!bytes) continue;
        MusicTrack t;
        if (t.load(bytes, size)) mixer.setMusic(id, t);   // takes the bytes
        else free(bytes);
    }
}

// ------------------------------------------------------------------ save file
static const char* SAVE_DIR = "ux0:data/PolyPolice";
static const char* SAVE_FILE = "ux0:data/PolyPolice/save.dat";

static void loadSave() {
    uint32_t size = 0;
    uint8_t* bytes = loadFile(SAVE_FILE, &size);
    if (!bytes) return;
    if (!game.readSave(bytes, (int)size)) printf("save file ignored (damaged)\n");
    free(bytes);
}

static void writeSave() {
    uint8_t buf[Game::SAVE_SIZE];
    game.writeSave(buf);
    sceIoMkdir(SAVE_DIR, 0777);
    FILE* f = fopen(SAVE_FILE, "wb");
    if (!f) return;
    fwrite(buf, 1, sizeof(buf), f);
    fclose(f);
}

// ------------------------------------------------------------------ controls
static float stick(unsigned char raw) {
    float v = ((float)raw - 128.0f) / 127.0f;
    if (v > -0.14f && v < 0.14f) return 0.0f;
    return clampf(v, -1.0f, 1.0f);
}

static bool tvController = false;   // PS TV with a DualShock: it has L2/R2/L3/R3

static void readInput(Input& in) {
    SceCtrlData pad;
    memset(&pad, 0, sizeof(pad));
    sceCtrlPeekBufferPositiveExt2(0, &pad, 1);
    in.clear();
    unsigned int b = pad.buttons;
    if (b & (SCE_CTRL_L2 | SCE_CTRL_R2 | SCE_CTRL_L3 | SCE_CTRL_R3)) tvController = true;
    in.lx = stick(pad.lx); in.ly = stick(pad.ly);
    in.rx = stick(pad.rx); in.ry = stick(pad.ry);
    in.cross = b & SCE_CTRL_CROSS; in.circle = b & SCE_CTRL_CIRCLE;
    in.square = b & SCE_CTRL_SQUARE; in.triangle = b & SCE_CTRL_TRIANGLE;
    in.up = b & SCE_CTRL_UP; in.down = b & SCE_CTRL_DOWN; in.left = b & SCE_CTRL_LEFT; in.right = b & SCE_CTRL_RIGHT;
    in.start = b & SCE_CTRL_START; in.select = b & SCE_CTRL_SELECT;
    if (tvController) {
        // Same layout as the PS3 edition
        in.r2 = (b & SCE_CTRL_R2) ? 1.0f : 0.0f; in.l2 = (b & SCE_CTRL_L2) ? 1.0f : 0.0f;
        in.l1 = b & SCE_CTRL_L1; in.r1 = b & SCE_CTRL_R1; in.l3 = b & SCE_CTRL_L3; in.r3 = b & SCE_CTRL_R3;
    } else {
        // Handheld: R = gas / sprint, L = brake / reverse. Lights, siren, horn, pull over,
        // the CAD and the radio are on the touchscreen (and Circle / Select still work).
        in.r2 = (b & SCE_CTRL_RTRIGGER) ? 1.0f : 0.0f;
        in.l2 = (b & SCE_CTRL_LTRIGGER) ? 1.0f : 0.0f;
    }

    // Front touchscreen: 1920 x 1088 panel
    SceTouchData td;
    memset(&td, 0, sizeof(td));
    sceTouchPeek(SCE_TOUCH_PORT_FRONT, &td, 1);
    TouchPoint pts[6];
    int n = 0;
    for (unsigned i = 0; i < td.reportNum && n < 6; ++i) {
        pts[n].id = td.report[i].id;
        pts[n].x = td.report[i].x / 1920.0f;
        pts[n].y = td.report[i].y / 1088.0f;
        n++;
    }
    touch.update(pts, n, scene, game, in);
}

// Vita budgets: closer streaming and haze than the PS3; the "smoother" mode goes further
// and renders at 720 x 408 (the display scales it up).
static void applyBudgets(bool fast) {
    MeshLibrary::BUILD_RADIUS = fast ? 250.0f : 320.0f;
    MeshLibrary::EVICT_RADIUS = fast ? 380.0f : 460.0f;
    MeshLibrary::DETAIL_DRAW = fast ? 220.0f : 290.0f;
    MeshLibrary::FAR_DRAW = fast ? 650.0f : 900.0f;
    Scene::fogScale = fast ? 0.48f : 0.62f;
    renderer.setPerformance(fast);
}

// ------------------------------------------------------------------ boot log + loading screen
// Each step is appended to ux0:data/PolyPolice/boot_log.txt (opened and closed every time, so
// the lines survive a hang or a crash), and once the shaders are up it's shown on screen too.
static bool screenReady = false;
static void bootStep(const char* step, float progress) {
    SceKernelFreeMemorySizeInfo mem;
    memset(&mem, 0, sizeof(mem));
    mem.size = sizeof(mem);
    sceKernelGetFreeMemorySize(&mem);
    char line[200];
    int n = snprintf(line, sizeof(line), "%8.2f s  %-34s free: user %d KB, cdram %d KB, phycont %d KB\n",
                     sceKernelGetProcessTimeWide() / 1000000.0, step, mem.size_user / 1024, mem.size_cdram / 1024, mem.size_phycont / 1024);
    SceUID f = sceIoOpen("ux0:data/PolyPolice/boot_log.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0777);
    if (f >= 0) { sceIoWrite(f, line, n); sceIoClose(f); }
    if (screenReady) {
        scene.buildLoading(step, progress);
        renderer.draw(scene, false);
        renderer.flip();
    }
}

// ------------------------------------------------------------------ installing updates
// Two ways a new build arrives: the game downloads it from GitHub by itself (UpdateCheck.cpp,
// into UPDATE_DIR), or the iOS Shortcut sends it to VitaDrop (ux0:data/VitaDrop, as
// "polypolice (1).vpk" and so on if older copies are still there). At the next start the game
// unpacks the newest one over itself and restarts into the new build.
static const char* VITADROP_DIR = "ux0:data/VitaDrop";
static int vitaMkdir(const char* path) { return sceIoMkdir(path, 0777); }

static bool isUpdateName(const char* n) {
    size_t l = strlen(n);
    return strncmp(n, "polypolice", 10) == 0 && l > 4 && strcmp(n + l - 4, ".vpk") == 0;
}

// dir: where to look; from: said in the log and on the Updates page. Returns only if nothing
// was installed (a successful install restarts the game).
static void installUpdateFrom(const char* dir, const char* from) {
    SceUID d = sceIoDopen(dir);
    if (d < 0) return;
    char best[256] = "";
    SceDateTime bestTime;
    memset(&bestTime, 0, sizeof(bestTime));
    SceIoDirent e;
    while (sceIoDread(d, &e) > 0) {
        if (SCE_S_ISDIR(e.d_stat.st_mode) || !isUpdateName(e.d_name)) continue;
        const SceDateTime& t = e.d_stat.st_mtime;
        bool newer = false;
        if (t.year != bestTime.year) newer = t.year > bestTime.year;
        else if (t.month != bestTime.month) newer = t.month > bestTime.month;
        else if (t.day != bestTime.day) newer = t.day > bestTime.day;
        else if (t.hour != bestTime.hour) newer = t.hour > bestTime.hour;
        else if (t.minute != bestTime.minute) newer = t.minute > bestTime.minute;
        else if (t.second != bestTime.second) newer = t.second > bestTime.second;
        if (newer || !best[0]) { snprintf(best, sizeof(best), "%s", e.d_name); bestTime = t; }
    }
    sceIoDclose(d);
    if (!best[0]) return;
    char path[320], msg[256], line[400];
    snprintf(path, sizeof(path), "%s/%s", dir, best);
    snprintf(line, sizeof(line), "installing the update %s (%s)", from, best);
    bootStep(line, 0.0f);
    int n = applyVpkUpdate(path, "ux0:app/PPOL00027", "PPOL00027", vitaMkdir, msg, sizeof(msg));
    snprintf(line, sizeof(line), "update: %s", msg);
    bootStep(line, 0.0f);
    if (n > 0) {
        // Done: clear out every copy kept there, then start again in the new build
        d = sceIoDopen(dir);
        if (d >= 0) {
            while (sceIoDread(d, &e) > 0) {
                if (!isUpdateName(e.d_name) && strcmp(e.d_name, "build.txt") != 0) continue;
                char p2[320];
                snprintf(p2, sizeof(p2), "%s/%s", dir, e.d_name);
                sceIoRemove(p2);
            }
            sceIoDclose(d);
        }
        {   // for the pause menu's Updates page
            SceDateTime now;
            sceRtcGetCurrentClockLocalTime(&now);
            static const char* MON[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
            FILE* nf = fopen("ux0:data/PolyPolice/last_update.txt", "w");
            if (nf) { fprintf(nf, "%s, %s %d %02d:%02d", from, MON[(now.month + 11) % 12], now.day, now.hour, now.minute); fclose(nf); }
        }
        bootStep("update installed, restarting into the new build", 0.0f);
        sceAppMgrLoadExec("app0:eboot.bin", NULL, NULL);
        return;   // only if the restart didn't happen: carry on with this build
    }
    // Couldn't install it: keep it out of the way so it isn't tried at every start
    char failed[340];
    snprintf(failed, sizeof(failed), "%s.failed", path);
    sceIoRename(path, failed);
    FILE* f = fopen("ux0:data/PolyPolice/error.txt", "w");
    if (f) {
        fprintf(f, "The update %s couldn't be installed: %s\n"
                   "Install %s.failed with VitaShell instead.\n", from, msg, path);
        fclose(f);
    }
}

// ------------------------------------------------------------------ main
int main() {
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);

    // vitaGL compiles our shaders on the Vita with Sony's shader compiler. Without
    // ur0:data/libshacccg.suprx that crashes the game with an error code, so check first:
    // leave a note and go back to the LiveArea instead of crashing.
    sceIoMkdir("ux0:data/PolyPolice", 0777);
    sceIoRemove("ux0:data/PolyPolice/boot_log.txt");   // a fresh log every start
    bootStep("starting (build " PP_BUILD ")", 0.0f);
    // A new build downloaded by the game itself, or sent from the iPhone? Install it before
    // anything else, so an update can fix a broken build
    installUpdateFrom(UPDATE_DIR, "downloaded by the game");
    installUpdateFrom(VITADROP_DIR, "sent from the iPhone");
    SceIoStat st;
    if (sceIoGetstat("ur0:data/libshacccg.suprx", &st) < 0 && sceIoGetstat("ur0:data/external/libshacccg.suprx", &st) < 0) {
        sceIoMkdir("ux0:data/PolyPolice", 0777);
        FILE* f = fopen("ux0:data/PolyPolice/error.txt", "w");
        if (f) {
            fprintf(f, "Poly Police needs ur0:data/libshacccg.suprx (the shader compiler).\n"
                       "Extract it once with ShaRKF00D, then start the game again.\n");
            fclose(f);
        }
        sceKernelExitProcess(0);
        return 0;
    }
    Renderer::log = [](const char* step) { bootStep(step, 0.03f); };
    bootStep("compiling shaders", 0.02f);
    bool shadersOk = renderer.initGL();
    if (shadersOk) {
        // The HUD shaders are up: our loading screen replaces vitaGL's splash while the big
        // world shader compiles (the first start can take a while)
        screenReady = true;
        bootStep("compiling the world shader (the first start takes longest)", 0.04f);
        shadersOk = renderer.initWorld();
    }
    if (!shadersOk) {
        // Don't crash with an error code: leave a note and go back to the LiveArea
        FILE* f = fopen("ux0:data/PolyPolice/error.txt", "w");
        if (f) {
            fprintf(f, "Poly Police couldn't compile its shaders.\n"
                       "Details: ux0:data/PolyPolice/shader_log.txt (please send it to the developer).\n");
            fclose(f);
        }
        sceKernelExitProcess(0);
        return 0;
    }
    bootStep("shaders ready", 0.05f);
    applyBudgets(false);
    meshes.ps1People = true;
    game.hasPerfOption = true;

    bootStep("loading sounds and music", 0.08f);
    loadSounds();
    bootStep("starting audio", 0.15f);
    initAudio();

    SceDateTime now;
    sceRtcGetCurrentClockLocalTime(&now);
    bootStep("building Hudson City", 0.18f);
    game.init((uint32_t)(now.hour * 3600 + now.minute * 60 + now.second + now.microsecond) | 1u);
    bootStep("loading your save", 0.25f);
    loadSave();
    bootStep("building models", 0.3f);
    meshes.build(game.world);
    meshes.gpuManaged = true;
    bootStep("building the streets around you", 0.45f);
    // Only the nearest blocks in detail now: the streaming thread does the rest once you're playing
    meshes.streamSync(game.world, game.playerPos(), 9);
    // Rooms (half of all the model data) go up after the first frame, a couple per frame,
    // except the one you start in
    for (int i = 0; i < MeshLibrary::MESH_COUNT; ++i) {   // upload, showing progress now and then
        bool room = i >= MeshLibrary::MESH_ROOM0 && i < MeshLibrary::MESH_CHUNK0;
        if (room && i - MeshLibrary::MESH_ROOM0 != game.playerInterior) continue;
        if (i % 96 == 0) {
            char step[64];
            snprintf(step, sizeof(step), "sending models to the GPU (%d/%d)", i, (int)MeshLibrary::MESH_COUNT);
            bootStep(step, 0.55f + 0.4f * i / (float)MeshLibrary::MESH_COUNT);
        }
        renderer.uploadMesh(meshes, i);
        if (!MeshLibrary::isChunkMesh(i)) meshes.releaseMeshCpu(i);
    }
    int roomsLeft = MeshLibrary::MESH_ROOM0;   // next room to send up while playing
    static uint8_t roomLoaded[World::MAX_INTERIORS];
    memset(roomLoaded, 0, sizeof(roomLoaded));
    if (game.playerInterior >= 0) roomLoaded[game.playerInterior] = 1;
    bootStep("models on the GPU", 0.96f);
    for (int c = 0; c < MeshLibrary::CHUNK_COUNT; ++c)
        if (meshes.chunkState[c] == MeshLibrary::CH_READY) { meshes.releaseChunkCpu(c); meshes.chunkState[c] = MeshLibrary::CH_ON_GPU; }
    SceUID w = sceKernelCreateThread("chunks", chunkWorker, 0x10000100 + 10, 0x40000, 0, SCE_KERNEL_CPU_MASK_USER_1, NULL);
    if (w >= 0) sceKernelStartThread(w, 0, NULL);

    {   // the last update installed from the iPhone (Updates page)
        FILE* nf = fopen("ux0:data/PolyPolice/last_update.txt", "r");
        if (nf) {
            size_t n = fread(game.lastUpdateNote, 1, sizeof(game.lastUpdateNote) - 1, nf);
            game.lastUpdateNote[n] = 0;
            fclose(nf);
        }
    }
    startUpdateCheck(PP_BUILD);   // which build is newest on GitHub, and download it if newer (in the background)
    game.updateCheck = 1;
    bootStep("starting the game", 1.0f);
    uint64_t last = sceKernelGetProcessTimeWide();
    Input input;
    int frame = 0;
    for (;;) {
        uint64_t t = sceKernelGetProcessTimeWide();
        float dt = (float)(t - last) / 1000000.0f;
        last = t;

        readInput(input);
        if (game.updateCheck == 1) {
            char sha[48];
            int r = pollUpdateCheck(sha, sizeof(sha));
            if (r != 0) game.onUpdateCheck(r > 0 ? sha : "");
        }
        if (game.updateCheck == 3 || game.updateCheck == 5) {
            float p;
            int r = pollUpdateDownload(&p);
            if (r != 0) game.onUpdateDownloaded(r > 0);
            else if (p >= 0.0f) game.onUpdateProgress(p);
        }
        if (frame < 3) bootStep("frame: update", 1.0f);
        game.update(input, dt);
        if (game.saveRequested) { game.saveRequested = false; writeSave(); }
        if (game.installRequested) {   // Pause > Updates > Install now (the game was just saved)
            game.installRequested = false;
            installUpdateFrom(UPDATE_DIR, "downloaded by the game");   // restarts into the new build
            game.onUpdateDownloaded(false);   // only if it couldn't be installed
        }
        static bool lastPerf = false;
        if (game.perfMode != lastPerf) { applyBudgets(game.perfMode); lastPerf = game.perfMode; }
        Scene::touchHint = touch.taps() < 8 ? 1.0f : 0.0f;
        // PS TV with a DualShock: rumble like the PS3 edition
        if (tvController) {
            static uint8_t lastLarge = 0, lastSmall = 0;
            uint8_t large = game.haptics.largeMotorByte(), small = game.haptics.small ? 255 : 0;
            if (large != lastLarge || small != lastSmall) {
                SceCtrlActuator act;
                memset(&act, 0, sizeof(act));
                act.small = small;
                act.large = large;
                sceCtrlSetActuator(1, &act);
                lastLarge = large; lastSmall = small;
            }
        }
        if (audioPort >= 0) sceKernelLockMutex(audioLock, 1, NULL);
        mixer.update(game);
        if (audioPort >= 0) sceKernelUnlockMutex(audioLock, 1);
        if (frame < 3) bootStep("frame: chunks", 1.0f);
        streamChunks();
        // The rooms, two per frame (about a second for all of them), then their CPU copies go.
        // A room you're in or about to walk into goes first, so it never pops in.
        if (roomsLeft < MeshLibrary::MESH_CHUNK0) {
            int urgent = game.roomNeededSoon(roomLoaded);
            if (urgent >= 0) {
                int id = MeshLibrary::MESH_ROOM0 + urgent;
                if (meshes.get(id).vertices) { renderer.uploadMesh(meshes, id); meshes.releaseMeshCpu(id); }
                roomLoaded[urgent] = 1;
            }
            for (int k = 0; k < 2 && roomsLeft < MeshLibrary::MESH_CHUNK0; ++roomsLeft) {
                int r = roomsLeft - MeshLibrary::MESH_ROOM0;
                if (r < World::MAX_INTERIORS && roomLoaded[r]) continue;
                if (meshes.get(roomsLeft).vertices) { renderer.uploadMesh(meshes, roomsLeft); meshes.releaseMeshCpu(roomsLeft); }
                if (r < World::MAX_INTERIORS) roomLoaded[r] = 1;
                ++k;
            }
        }
        if (frame < 3) bootStep("frame: scene", 1.0f);
        scene.build(game, meshes, renderer.aspect());
        if (frame < 3) { screenReady = false; bootStep("frame: draw", 1.0f); }
        renderer.draw(scene, game.cullFlip);
        renderer.flip();
        if (frame < 3) bootStep("frame: shown", 1.0f);
        ++frame;
    }
    return 0;
}
