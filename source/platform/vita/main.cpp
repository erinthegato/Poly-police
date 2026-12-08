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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../game/Game.h"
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
    if (!renderer.init()) {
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
    applyBudgets(false);
    meshes.ps1People = true;
    game.hasPerfOption = true;

    loadSounds();
    initAudio();

    SceDateTime now;
    sceRtcGetCurrentClockLocalTime(&now);
    game.init((uint32_t)(now.hour * 3600 + now.minute * 60 + now.second + now.microsecond) | 1u);
    loadSave();
    meshes.build(game.world);
    meshes.gpuManaged = true;
    meshes.streamSync(game.world, game.playerPos(), 30);
    renderer.upload(meshes);
    for (int c = 0; c < MeshLibrary::CHUNK_COUNT; ++c)
        if (meshes.chunkState[c] == MeshLibrary::CH_READY) { meshes.releaseChunkCpu(c); meshes.chunkState[c] = MeshLibrary::CH_ON_GPU; }
    meshes.releaseGeometry();
    SceUID w = sceKernelCreateThread("chunks", chunkWorker, 0x10000100 + 10, 0x40000, 0, SCE_KERNEL_CPU_MASK_USER_1, NULL);
    if (w >= 0) sceKernelStartThread(w, 0, NULL);

    uint64_t last = sceKernelGetProcessTimeWide();
    Input input;
    for (;;) {
        uint64_t t = sceKernelGetProcessTimeWide();
        float dt = (float)(t - last) / 1000000.0f;
        last = t;

        readInput(input);
        game.update(input, dt);
        if (game.saveRequested) { game.saveRequested = false; writeSave(); }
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
        streamChunks();
        scene.build(game, meshes, renderer.aspect());
        renderer.draw(scene, game.cullFlip);
        renderer.flip();
    }
    return 0;
}
