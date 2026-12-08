// Poly Police - PS3 entry point.
// Reads the controller, runs the game simulation, renders, and streams audio.
#include <stdio.h>
#include <string.h>
#include <malloc.h>
#include <ppu-types.h>
#include <sys/process.h>
#include <sysutil/sysutil.h>
#include <io/pad.h>
#include <audio/audio.h>
#include <lv2/systime.h>
#include <sys/thread.h>
#include <lv2/thread.h>
#include <unistd.h>

#include "../../game/Game.h"
#include "../../game/Build.h"
#include "../../game/Audio.h"
#include "../../render/Scene.h"
#include "Renderer.h"
#include "sounds_bin.h"   // data/sounds.bin, embedded by the Makefile (bin2o)

SYS_PROCESS_PARAM(1001, 0x100000);

static volatile bool running = true;

// Big objects live in static memory, not on the stack.
static Game game;
static MeshLibrary meshes;
static Scene scene;
static Renderer renderer;
static AudioMixer mixer;
static SoundBank sounds;

// ------------------------------------------------------------------ chunk streaming
// A worker thread builds detailed city chunks near the player; the main thread uploads
// them to the RSX and frees the far ones. One job at a time keeps it simple.
static volatile int jobIn = -1, jobDone = -1;
static volatile bool workerRunning = true;
static sys_ppu_thread_t workerId;

extern "C" {
static void chunkWorker(void* arg) {
    (void)arg;
    while (workerRunning) {
        int c = jobIn;
        if (c < 0) { usleep(2000); continue; }
        meshes.buildChunk(game.world, c);
        __sync_synchronize();          // the mesh is complete before we say so
        jobDone = c;
        jobIn = -1;
        while (workerRunning && jobDone >= 0) usleep(1000);   // wait for the main thread to take it
    }
    sysThreadExit(0);
}
}

static void streamChunks() {
    Vec2 p = game.playerPos();
    // Finished chunk: upload, then drop the CPU copy (bounds stay for culling).
    int done = jobDone;
    if (done >= 0) {
        __sync_synchronize();
        int id = MeshLibrary::MESH_CHUNK0 + done;
        if (renderer.uploadMesh(meshes, id)) {
            meshes.releaseChunkCpu(done);
            meshes.chunkState[done] = MeshLibrary::CH_ON_GPU;
        } else {
            meshes.dropChunk(done);    // out of RSX memory: keep showing the far version
        }
        jobDone = -1;
    }
    // Far chunks: stop drawing them and free their memory a few frames later.
    int ev[16];
    int n = meshes.chunksToEvict(game.world, p, ev, 16);
    for (int i = 0; i < n; ++i) {
        renderer.retireMesh(MeshLibrary::MESH_CHUNK0 + ev[i]);
        meshes.dropChunk(ev[i]);
    }
    // Next job: the closest missing chunk
    if (jobIn < 0 && jobDone < 0) {
        Vec2 vel = game.playerInCar() ? game.vehicles[game.playerCar].vel : game.peds[game.playerPed].vel;
        Vec2 ahead = vel * 4.0f;
        if (ahead.len() > 220.0f) ahead = ahead.normalized() * 220.0f;
        int c = meshes.nextChunkToBuild(game.world, p, p + ahead);
        if (c >= 0) {
            meshes.chunkState[c] = MeshLibrary::CH_BUILDING;
            __sync_synchronize();
            jobIn = c;
        }
    }
}

extern "C" {
static void onSysutilEvent(u64 status, u64 param, void* user) {
    (void)param; (void)user;
    if (status == SYSUTIL_EXIT_GAME) running = false;
}
}

// ------------------------------------------------------------------ controller
static float stickAxis(unsigned int raw) {
    float v = ((float)raw - 128.0f) / 127.0f;
    if (v > -0.12f && v < 0.12f) return 0.0f;       // dead zone
    return clampf(v, -1.0f, 1.0f);
}

static padData lastPad;
static bool havePad = false;

static void readInput(Input& in) {
    padInfo info;
    ioPadGetInfo(&info);
    if (info.status[0]) {
        padData d;
        // ioPadGetData only returns new data when something changed; keep the last state otherwise.
        if (ioPadGetData(0, &d) == 0 && d.len > 0) { lastPad = d; havePad = true; }
    } else {
        havePad = false;
    }
    in.clear();
    if (!havePad) return;
    const padData& p = lastPad;
    in.lx = stickAxis(p.ANA_L_H);
    in.ly = stickAxis(p.ANA_L_V);
    in.rx = stickAxis(p.ANA_R_H);
    in.ry = stickAxis(p.ANA_R_V);
    // Pressure-sensitive triggers when available, digital otherwise.
    in.r2 = p.PRE_R2 > 0 ? p.PRE_R2 / 255.0f : (p.BTN_R2 ? 1.0f : 0.0f);
    in.l2 = p.PRE_L2 > 0 ? p.PRE_L2 / 255.0f : (p.BTN_L2 ? 1.0f : 0.0f);
    in.cross = p.BTN_CROSS; in.circle = p.BTN_CIRCLE; in.square = p.BTN_SQUARE; in.triangle = p.BTN_TRIANGLE;
    in.l1 = p.BTN_L1; in.r1 = p.BTN_R1; in.l3 = p.BTN_L3; in.r3 = p.BTN_R3;
    in.up = p.BTN_UP; in.down = p.BTN_DOWN; in.left = p.BTN_LEFT; in.right = p.BTN_RIGHT;
    in.start = p.BTN_START; in.select = p.BTN_SELECT;
}

// ------------------------------------------------------------------ audio
static u32 audioPort;
static audioPortConfig audioConfig;
static bool audioOk = false;
static u32 audioWriteBlock = 1;
static float mixBuffer[AUDIO_BLOCK_SAMPLES * 2];

static void initAudio() {
    if (audioInit() != 0) return;
    audioPortParam params;
    memset(&params, 0, sizeof(params));
    params.numChannels = AUDIO_PORT_2CH;
    params.numBlocks = AUDIO_BLOCK_16;
    params.attrib = 0;
    params.level = 1.0f;
    if (audioPortOpen(&params, &audioPort) != 0) return;
    if (audioGetPortConfig(audioPort, &audioConfig) != 0) return;
    audioPortStart(audioPort);
    audioOk = true;
}

// Keep a few blocks queued ahead of the hardware read position.
static void pumpAudio() {
    if (!audioOk) return;
    const u32 blocks = (u32)audioConfig.numBlocks;
    u64 readBlock = *(volatile u64*)(u64)audioConfig.readIndex;
    float* start = (float*)(u64)audioConfig.audioDataStart;
    for (int guard = 0; guard < 8; ++guard) {
        u32 ahead = (audioWriteBlock + blocks - (u32)readBlock) % blocks;
        if (ahead >= 6 || audioWriteBlock == readBlock) break;
        mixer.render(mixBuffer, AUDIO_BLOCK_SAMPLES);
        memcpy(start + audioWriteBlock * AUDIO_BLOCK_SAMPLES * 2, mixBuffer, sizeof(mixBuffer));
        audioWriteBlock = (audioWriteBlock + 1) % blocks;
    }
}

static void shutdownAudio() {
    if (!audioOk) return;
    audioPortStop(audioPort);
    audioPortClose(audioPort);
    audioQuit();
}

// ------------------------------------------------------------------ soundtrack
// The music lives next to EBOOT.BIN: /dev_hdd0/game/PPOL00027/USRDIR/music/*.adp
static void loadMusic(const char* exePath) {
    char dir[256] = "/dev_hdd0/game/PPOL00027/USRDIR";
    if (exePath && exePath[0] == '/') {
        strncpy(dir, exePath, sizeof(dir) - 1);
        dir[sizeof(dir) - 1] = 0;
        char* slash = strrchr(dir, '/');
        if (slash) *slash = 0;
    }
    for (int id = 0; id < MUS_COUNT; ++id) {
        char path[320];
        snprintf(path, sizeof(path), "%s/music/%s", dir, musicFileName(id));
        FILE* f = fopen(path, "rb");
        if (!f) { printf("no music: %s\n", path); continue; }
        fseek(f, 0, SEEK_END);
        long size = ftell(f);
        fseek(f, 0, SEEK_SET);
        uint8_t* bytes = (uint8_t*)malloc(size);
        if (bytes && fread(bytes, 1, size, f) == (size_t)size) {
            MusicTrack t;
            if (t.load(bytes, (uint32_t)size)) mixer.setMusic(id, t);
        } else {
            free(bytes);
        }
        fclose(f);
    }
    // Voiced lines (optional): USRDIR/voices.bin
    static VoiceBank voiceBank;
    char vpath[320];
    snprintf(vpath, sizeof(vpath), "%s/voices.bin", dir);
    FILE* vf = fopen(vpath, "rb");
    if (vf) {
        fseek(vf, 0, SEEK_END);
        long size = ftell(vf);
        fseek(vf, 0, SEEK_SET);
        uint8_t* bytes = (uint8_t*)malloc(size);
        if (bytes && fread(bytes, 1, size, vf) == (size_t)size && voiceBank.load(bytes, (int)size)) mixer.setVoices(&voiceBank);
        fclose(vf);
    }
}

// ------------------------------------------------------------------ save file
// Career stats and settings, next to EBOOT.BIN (/dev_hdd0/game/PPOL00027/USRDIR/save.dat)
static char savePath[300] = "/dev_hdd0/game/PPOL00027/USRDIR/save.dat";

static void loadSave(const char* exePath) {
    if (exePath && exePath[0] == '/') {
        strncpy(savePath, exePath, sizeof(savePath) - 20);
        savePath[sizeof(savePath) - 20] = 0;
        char* slash = strrchr(savePath, '/');
        if (slash) strcpy(slash, "/save.dat");
    }
    FILE* f = fopen(savePath, "rb");
    if (!f) return;
    uint8_t buf[Game::SAVE_SIZE];
    int n = (int)fread(buf, 1, sizeof(buf), f);
    fclose(f);
    if (!game.readSave(buf, n)) printf("save file ignored (damaged)\n");
}

static void writeSave() {
    uint8_t buf[Game::SAVE_SIZE];
    game.writeSave(buf);
    FILE* f = fopen(savePath, "wb");
    if (!f) return;
    fwrite(buf, 1, sizeof(buf), f);
    fclose(f);
}

// ------------------------------------------------------------------ boot log
// Each loading step goes to boot_log.txt next to EBOOT.BIN (opened and closed every time, so it
// survives a hang); the PS3 installer copies it to ps3_logs/ on the PC.
static char bootLogPath[300] = "/dev_hdd0/game/PPOL00027/USRDIR/boot_log.txt";
static void bootStep(const char* step) {
    printf("%s\n", step);
    FILE* f = fopen(bootLogPath, "a");
    if (!f) return;
    fprintf(f, "%8.2f s  %s\n", sysGetSystemTime() / 1000000.0, step);
    fclose(f);
}

// ------------------------------------------------------------------ main
int main(int argc, const char* argv[]) {
    if (argc > 0 && argv[0] && argv[0][0] == '/') {   // the log lives next to EBOOT.BIN
        strncpy(bootLogPath, argv[0], sizeof(bootLogPath) - 20);
        bootLogPath[sizeof(bootLogPath) - 20] = 0;
        char* slash = strrchr(bootLogPath, '/');
        if (slash) strcpy(slash, "/boot_log.txt");
    }
    remove(bootLogPath);   // a fresh log every start
    bootStep("starting (build " PP_BUILD ")");
    if (!renderer.init()) { bootStep("renderer failed to start"); return 1; }
    bootStep("renderer ready");
    ioPadInit(7);
    ioPadSetPortSetting(0, PAD_SETTINGS_PRESS_ON);   // pressure-sensitive R2/L2 throttle
    sysUtilRegisterCallback(0, onSysutilEvent, NULL);
    bootStep("starting audio");
    initAudio();
    if (sounds.load(sounds_bin, sounds_bin_size)) mixer.setBank(&sounds);
    bootStep("loading music and voices");
    loadMusic(argc > 0 ? argv[0] : 0);

    bootStep("building Hudson City");
    game.init((uint32_t)(sysGetSystemTime() & 0xFFFFFFFF) | 1u);
    bootStep("loading your save");
    loadSave(argc > 0 ? argv[0] : 0);
    bootStep("building models");
    meshes.build(game.world);
    meshes.gpuManaged = true;
    // Build the neighbourhood around the precinct before the first frame (loading time).
    bootStep("building the streets around you");
    meshes.streamSync(game.world, game.playerPos(), 40);
    bootStep("sending models to the GPU");
    renderer.upload(meshes);
    for (int c = 0; c < MeshLibrary::CHUNK_COUNT; ++c)
        if (meshes.chunkState[c] == MeshLibrary::CH_READY) { meshes.releaseChunkCpu(c); meshes.chunkState[c] = MeshLibrary::CH_ON_GPU; }
    meshes.releaseGeometry();   // the GPU has its own copy now
    sysThreadCreate(&workerId, chunkWorker, NULL, 1500, 256 * 1024, THREAD_JOINABLE, (char*)"chunks");

    bootStep("starting the game");
    s64 last = sysGetSystemTime();
    Input input;
    int frame = 0;
    while (running) {
        sysUtilCheckCallback();
        s64 now = sysGetSystemTime();
        float dt = (float)(now - last) / 1000000.0f;
        last = now;

        readInput(input);
        game.update(input, dt);
        // Controller rumble: only talk to the pad when the values change
        static u8 lastLarge = 0, lastSmall = 0;
        u8 large = game.haptics.largeMotorByte(), small = game.haptics.small ? 1 : 0;
        if (havePad && (large != lastLarge || small != lastSmall)) {
            padActParam act;
            memset(&act, 0, sizeof(act));
            act.small_motor = small;
            act.large_motor = large;
            ioPadSetActDirect(0, &act);
            lastLarge = large; lastSmall = small;
        }
        mixer.update(game);
        if (game.saveRequested) { game.saveRequested = false; writeSave(); }
        streamChunks();
        scene.build(game, meshes, renderer.aspect());
        renderer.draw(scene, game.cullFlip);
        pumpAudio();
        renderer.flip();
        pumpAudio();
        if (frame < 3) bootStep("frame shown");
        ++frame;
    }
    writeSave();
    workerRunning = false;
    { u64 ret; sysThreadJoin(workerId, &ret); }
    shutdownAudio();
    { padActParam act; memset(&act, 0, sizeof(act)); ioPadSetActDirect(0, &act); }   // stop rumbling on exit
    renderer.shutdown();
    ioPadEnd();
    return 0;
}
