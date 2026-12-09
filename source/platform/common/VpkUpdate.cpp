// A .vpk is a zip file. This reads its central directory, inflates each file with zlib and writes
// it under the app folder. Only standard C and zlib, so it's tested on a PC too.
#include "VpkUpdate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static unsigned rd16(const unsigned char* p) { return p[0] | (p[1] << 8); }
static unsigned rd32(const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24); }

void sfoTitleId(const unsigned char* sfo, int size, char* out, int outSize) {
    out[0] = 0;
    if (size < 20 || memcmp(sfo, "\0PSF", 4) != 0) return;
    unsigned keyTable = rd32(sfo + 8), dataTable = rd32(sfo + 12), count = rd32(sfo + 16);
    for (unsigned i = 0; i < count; ++i) {
        const unsigned char* e = sfo + 20 + i * 16;
        if (e + 16 > sfo + size) return;
        unsigned keyOff = rd16(e), len = rd32(e + 4), dataOff = rd32(e + 12);
        if (keyTable + keyOff >= (unsigned)size) return;
        if (strcmp((const char*)sfo + keyTable + keyOff, "TITLE_ID") == 0) {
            if (dataTable + dataOff + len > (unsigned)size) return;
            int n = (int)len < outSize - 1 ? (int)len : outSize - 1;
            memcpy(out, sfo + dataTable + dataOff, n);
            out[n] = 0;
            return;
        }
    }
}

struct Entry { char name[256]; unsigned method, csize, usize, local; };

static bool readAt(FILE* f, long off, void* buf, size_t n) {
    return fseek(f, off, SEEK_SET) == 0 && fread(buf, 1, n, f) == n;
}

// One file's bytes, inflated (caller frees)
static unsigned char* extract(FILE* f, const Entry& e, char* msg, int msgSize) {
    unsigned char lh[30];
    if (!readAt(f, (long)e.local, lh, 30) || rd32(lh) != 0x04034b50) { snprintf(msg, msgSize, "damaged VPK (%s)", e.name); return 0; }
    long data = (long)e.local + 30 + rd16(lh + 26) + rd16(lh + 28);
    unsigned char* packed = (unsigned char*)malloc(e.csize ? e.csize : 1);
    unsigned char* out = (unsigned char*)malloc(e.usize ? e.usize : 1);
    if (!packed || !out || !readAt(f, data, packed, e.csize)) { free(packed); free(out); snprintf(msg, msgSize, "couldn't read %s", e.name); return 0; }
    if (e.method == 0) {
        memcpy(out, packed, e.usize);
    } else if (e.method == 8) {
        z_stream z;
        memset(&z, 0, sizeof(z));
        z.next_in = packed; z.avail_in = e.csize;
        z.next_out = out; z.avail_out = e.usize;
        bool ok = inflateInit2(&z, -15) == Z_OK && inflate(&z, Z_FINISH) == Z_STREAM_END && z.total_out == e.usize;
        inflateEnd(&z);
        if (!ok) { free(packed); free(out); snprintf(msg, msgSize, "couldn't unpack %s", e.name); return 0; }
    } else {
        free(packed); free(out); snprintf(msg, msgSize, "%s uses an unknown compression", e.name); return 0;
    }
    free(packed);
    return out;
}

int applyVpkUpdate(const char* vpkPath, const char* appDir, const char* titleId,
                   int (*makeDir)(const char*), char* msg, int msgSize) {
    FILE* f = fopen(vpkPath, "rb");
    if (!f) { snprintf(msg, msgSize, "can't open %s", vpkPath); return -1; }
    // The end-of-central-directory record is in the last 64 KB
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    long tail = size < 65557 ? size : 65557;
    unsigned char* buf = (unsigned char*)malloc(tail);
    if (!buf || !readAt(f, size - tail, buf, (size_t)tail)) { free(buf); fclose(f); snprintf(msg, msgSize, "not a VPK"); return -1; }
    long eocd = -1;
    for (long i = tail - 22; i >= 0; --i) if (rd32(buf + i) == 0x06054b50) { eocd = i; break; }
    if (eocd < 0) { free(buf); fclose(f); snprintf(msg, msgSize, "not a VPK (no zip directory)"); return -1; }
    unsigned count = rd16(buf + eocd + 10), cdSize = rd32(buf + eocd + 12), cdOff = rd32(buf + eocd + 16);
    free(buf);
    unsigned char* cd = (unsigned char*)malloc(cdSize ? cdSize : 1);
    if (!cd || !readAt(f, (long)cdOff, cd, cdSize)) { free(cd); fclose(f); snprintf(msg, msgSize, "damaged VPK"); return -1; }
    Entry* entries = (Entry*)calloc(count ? count : 1, sizeof(Entry));
    unsigned n = 0, p = 0;
    for (unsigned i = 0; i < count && p + 46 <= cdSize; ++i) {
        const unsigned char* h = cd + p;
        if (rd32(h) != 0x02014b50) break;
        unsigned nameLen = rd16(h + 28), extra = rd16(h + 30), comment = rd16(h + 32);
        Entry& e = entries[n];
        e.method = rd16(h + 10); e.csize = rd32(h + 20); e.usize = rd32(h + 24); e.local = rd32(h + 42);
        unsigned l = nameLen < sizeof(e.name) - 1 ? nameLen : (unsigned)sizeof(e.name) - 1;
        memcpy(e.name, h + 46, l);
        e.name[l] = 0;
        p += 46 + nameLen + extra + comment;
        bool unsafe = strstr(e.name, "..") || e.name[0] == '/' || strchr(e.name, ':');
        if (l > 0 && e.name[l - 1] != '/' && !unsafe) n++;   // skip folders and odd paths
    }
    free(cd);
    // Is it really this game?
    int sfo = -1;
    for (unsigned i = 0; i < n; ++i) if (strcmp(entries[i].name, "sce_sys/param.sfo") == 0) sfo = (int)i;
    if (sfo < 0) { free(entries); fclose(f); snprintf(msg, msgSize, "not a Vita app (no param.sfo)"); return -1; }
    unsigned char* sfoData = extract(f, entries[sfo], msg, msgSize);
    if (!sfoData) { free(entries); fclose(f); return -1; }
    char tid[16];
    sfoTitleId(sfoData, (int)entries[sfo].usize, tid, sizeof(tid));
    free(sfoData);
    if (strcmp(tid, titleId) != 0) {
        free(entries); fclose(f);
        snprintf(msg, msgSize, "that VPK is %s, not %s", tid[0] ? tid : "something else", titleId);
        return -1;
    }
    // Write everything, eboot.bin last (if something fails part way, the old game still starts)
    int written = 0;
    for (int pass = 0; pass < 2; ++pass) {
        for (unsigned i = 0; i < n; ++i) {
            bool eboot = strcmp(entries[i].name, "eboot.bin") == 0;
            if (eboot != (pass == 1)) continue;
            unsigned char* data = extract(f, entries[i], msg, msgSize);
            if (!data) { free(entries); fclose(f); return -1; }
            char path[512];
            snprintf(path, sizeof(path), "%s/%s", appDir, entries[i].name);
            for (char* s = path + strlen(appDir) + 1; *s; ++s)   // the folders on the way
                if (*s == '/') { *s = 0; makeDir(path); *s = '/'; }
            FILE* o = fopen(path, "wb");
            bool ok = o && fwrite(data, 1, entries[i].usize, o) == entries[i].usize;
            if (o) fclose(o);
            free(data);
            if (!ok) {
                free(entries); fclose(f);
                snprintf(msg, msgSize, "couldn't write %s (is unsafe homebrew enabled in HENkaku settings?)", path);
                return -1;
            }
            written++;
        }
    }
    free(entries);
    fclose(f);
    snprintf(msg, msgSize, "installed %d files", written);
    return written;
}
