// The Vita's self-updater (source/platform/common/VpkUpdate.cpp) on a PC:
//   build/pc_vpk good.vpk other.vpk   (made by tests/make_vpk_fixture.py)
#include "../source/platform/common/VpkUpdate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int fails = 0;
#define CHECK(c, what) do { printf("  %s %s\n", (c) ? "ok  " : "FAIL", what); if (!(c)) fails++; } while (0)
static int mk(const char* p) { return mkdir(p, 0777); }
static long fileSize(const char* p) { struct stat s; return stat(p, &s) == 0 ? (long)s.st_size : -1; }

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    printf("[vita self-update from a vpk]\n");
    char dir[] = "/tmp/pc_vpk_XXXXXX";
    if (!mkdtemp(dir)) return 2;
    char msg[256];
    int n = applyVpkUpdate(argv[1], dir, "PPOL00027", mk, msg, sizeof(msg));
    printf("  %s\n", msg);
    CHECK(n == 4, "all four files written (the folder entry skipped)");
    char p[512];
    snprintf(p, sizeof(p), "%s/eboot.bin", dir);
    CHECK(fileSize(p) == 5000, "eboot.bin unpacked (deflated)");
    snprintf(p, sizeof(p), "%s/music/main.adp", dir);
    CHECK(fileSize(p) == 25600, "a file in a folder, folder made");
    snprintf(p, sizeof(p), "%s/sce_sys/param.sfo", dir);
    CHECK(fileSize(p) > 20, "param.sfo (stored)");
    n = applyVpkUpdate(argv[2], dir, "PPOL00027", mk, msg, sizeof(msg));
    printf("  %s\n", msg);
    CHECK(n < 0 && strstr(msg, "OTHR00001"), "another game's VPK is refused");
    n = applyVpkUpdate("/nonexistent.vpk", dir, "PPOL00027", mk, msg, sizeof(msg));
    CHECK(n < 0, "no file: refused");
    printf("%d failures\n", fails);
    return fails ? 1 : 0;
}
