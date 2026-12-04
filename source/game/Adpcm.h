// IMA ADPCM: 4 bits per sample (4:1 vs 16-bit PCM). Used for the soundtrack, which is
// too big to keep as raw PCM. Header-only so the PC packing tool and the game share it.
//
// Music file (.adp, little endian):
//   "PPMU" u32 version(1) u32 rate u32 channels u32 samplesPerBlock u32 totalFrames u32 flags(1=loop) u32 blocks
//   then 'blocks' blocks. Each block, for each channel: i16 predictor, u8 index, u8 0,
//   then for each channel samplesPerBlock/2 bytes of nibbles (low nibble first).
//   The predictor is the block's first sample; the nibbles code the next samplesPerBlock-1... see adpcmBlockBytes.
#pragma once
#include <stdint.h>

namespace adpcm {

static const int16_t STEPS[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623,
    27086, 29794, 32767};
static const int8_t INDEX_ADJ[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};

struct State { int predictor; int index; };

inline int16_t decodeNibble(State& s, int nib) {
    int step = STEPS[s.index];
    int diff = step >> 3;
    if (nib & 4) diff += step;
    if (nib & 2) diff += step >> 1;
    if (nib & 1) diff += step >> 2;
    if (nib & 8) s.predictor -= diff; else s.predictor += diff;
    if (s.predictor > 32767) s.predictor = 32767;
    if (s.predictor < -32768) s.predictor = -32768;
    s.index += INDEX_ADJ[nib];
    if (s.index < 0) s.index = 0;
    if (s.index > 88) s.index = 88;
    return (int16_t)s.predictor;
}

inline int encodeSample(State& s, int sample) {
    int step = STEPS[s.index];
    int diff = sample - s.predictor;
    int nib = 0;
    if (diff < 0) { nib = 8; diff = -diff; }
    if (diff >= step) { nib |= 4; diff -= step; }
    if (diff >= (step >> 1)) { nib |= 2; diff -= step >> 1; }
    if (diff >= (step >> 2)) nib |= 1;
    decodeNibble(s, nib);   // keep the encoder in step with what the decoder will see
    return nib;
}

// Bytes in one block (all channels).
inline int blockBytes(int channels, int samplesPerBlock) { return channels * (4 + samplesPerBlock / 2); }

// Decodes block 'blk' into out (interleaved, samplesPerBlock frames).
inline void decodeBlock(const uint8_t* blk, int channels, int samplesPerBlock, int16_t* out) {
    const uint8_t* data = blk + channels * 4;
    for (int c = 0; c < channels; ++c) {
        State s;
        s.predictor = (int16_t)(uint16_t)(blk[c * 4] | (blk[c * 4 + 1] << 8));
        s.index = blk[c * 4 + 2];
        if (s.index > 88) s.index = 88;
        const uint8_t* d = data + c * (samplesPerBlock / 2);
        for (int i = 0; i < samplesPerBlock; ++i) {
            int byte = d[i >> 1];
            int nib = (i & 1) ? (byte >> 4) : (byte & 15);
            out[i * channels + c] = decodeNibble(s, nib);
        }
    }
}

}  // namespace adpcm
