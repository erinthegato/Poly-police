// Encodes raw 16-bit little-endian interleaved PCM into the game's .adp music format.
//   adpcm_encode in.raw out.adp rate channels loop(0/1)
// Built and run by tools/make_music.py.
#include "../source/game/Adpcm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put32(FILE* f, uint32_t v) { for (int i = 0; i < 4; ++i) fputc((v >> (i * 8)) & 255, f); }

int main(int argc, char** argv) {
    if (argc < 6) { fprintf(stderr, "usage: adpcm_encode in.raw out.adp rate channels loop\n"); return 1; }
    FILE* in = fopen(argv[1], "rb");
    if (!in) return 1;
    fseek(in, 0, SEEK_END);
    long bytes = ftell(in);
    fseek(in, 0, SEEK_SET);
    int16_t* pcm = (int16_t*)malloc(bytes);
    if (fread(pcm, 1, bytes, in) != (size_t)bytes) return 1;
    fclose(in);
    int rate = atoi(argv[3]), ch = atoi(argv[4]), loop = atoi(argv[5]);
    const int spb = 2048;
    long frames = bytes / 2 / ch;
    long blocks = (frames + spb - 1) / spb;
    FILE* out = fopen(argv[2], "wb");
    fwrite("PPMU", 1, 4, out);
    put32(out, 1); put32(out, rate); put32(out, ch); put32(out, spb); put32(out, (uint32_t)frames); put32(out, loop); put32(out, (uint32_t)blocks);
    adpcm::State st[8];
    for (int c = 0; c < ch; ++c) { st[c].predictor = 0; st[c].index = 0; }
    uint8_t* nib = (uint8_t*)malloc(spb / 2);
    for (long b = 0; b < blocks; ++b) {
        for (int c = 0; c < ch; ++c) {
            int p = st[c].predictor;
            fputc(p & 255, out); fputc((p >> 8) & 255, out); fputc(st[c].index, out); fputc(0, out);
        }
        adpcm::State saved[8];
        for (int c = 0; c < ch; ++c) saved[c] = st[c];
        for (int c = 0; c < ch; ++c) {
            memset(nib, 0, spb / 2);
            for (int i = 0; i < spb; ++i) {
                long fi = b * spb + i;
                int sample = fi < frames ? pcm[fi * ch + c] : 0;
                int n = adpcm::encodeSample(st[c], sample);
                nib[i >> 1] |= (uint8_t)((i & 1) ? (n << 4) : n);
            }
            fwrite(nib, 1, spb / 2, out);
        }
        (void)saved;
    }
    fclose(out);
    free(nib); free(pcm);
    return 0;
}
