// PS1-style people for the Vita edition: the same body parts, pivots and animation as
// the high-poly people (People.cpp), built from a few faceted prisms with flat shading.
// About 450 triangles per person, so a busy street costs almost nothing on the Vita.
#include "Mesh.h"
#include "Models.h"

namespace {

// Quad that faces away from 'inside' (fixes the winding whichever way the corners come).
void faceQuad(MeshBuilder& b, const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3, const Vec3& inside) {
    Vec3 n = (p1 - p0).cross(p3 - p0);
    Vec3 mid = (p0 + p1 + p2 + p3) * 0.25f;
    if (n.dot(mid - inside) >= 0.0f) b.quad(p0, p1, p2, p3);
    else b.quad(p3, p2, p1, p0);
}

void faceTri(MeshBuilder& b, const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& inside) {
    Vec3 n = (p1 - p0).cross(p2 - p0);
    Vec3 mid = (p0 + p1 + p2) * (1.0f / 3.0f);
    if (n.dot(mid - inside) >= 0.0f) b.tri(p0, p1, p2);
    else b.tri(p0, p2, p1);
}

struct Ring { float y, rx, rz, z; };

// Faceted prism through rings along Y. Flat faces, the classic PS1 look.
void loft(MeshBuilder& b, const Ring* r, int n, int sides, bool capBottom, bool capTop, float phase = 0.0f) {
    for (int i = 0; i + 1 < n; ++i) {
        Vec3 inside(0, (r[i].y + r[i + 1].y) * 0.5f, (r[i].z + r[i + 1].z) * 0.5f);
        for (int k = 0; k < sides; ++k) {
            float a0 = TWO_PI * k / sides + phase, a1 = TWO_PI * (k + 1) / sides + phase;
            Vec3 p0(sinf(a0) * r[i].rx, r[i].y, -cosf(a0) * r[i].rz + r[i].z);
            Vec3 p1(sinf(a1) * r[i].rx, r[i].y, -cosf(a1) * r[i].rz + r[i].z);
            Vec3 p2(sinf(a1) * r[i + 1].rx, r[i + 1].y, -cosf(a1) * r[i + 1].rz + r[i + 1].z);
            Vec3 p3(sinf(a0) * r[i + 1].rx, r[i + 1].y, -cosf(a0) * r[i + 1].rz + r[i + 1].z);
            if ((p1 - p2).len() < 1e-5f) faceTri(b, p0, p1, p3, inside);
            else if ((p0 - p3).len() < 1e-5f) faceTri(b, p0, p1, p2, inside);
            else faceQuad(b, p0, p1, p2, p3, inside);
        }
    }
    for (int end = 0; end < 2; ++end) {
        if ((end == 0 && !capBottom) || (end == 1 && !capTop)) continue;
        const Ring& c = end == 0 ? r[0] : r[n - 1];
        if (c.rx < 1e-5f) continue;
        Vec3 center(0, c.y, c.z);
        Vec3 inside = center + Vec3(0, end == 0 ? 1.0f : -1.0f, 0);
        for (int k = 0; k < sides; ++k) {
            float a0 = TWO_PI * k / sides + phase, a1 = TWO_PI * (k + 1) / sides + phase;
            faceTri(b, center, Vec3(sinf(a0) * c.rx, c.y, -cosf(a0) * c.rz + c.z), Vec3(sinf(a1) * c.rx, c.y, -cosf(a1) * c.rz + c.z), inside);
        }
    }
}

// Flat box with faces pointing outward.
void block(MeshBuilder& b, const Vec3& mn, const Vec3& mx) { b.box(mn, mx, true, true); }

// A small flat panel on the front (-Z) of something: eyes, mouth, badge.
void decal(MeshBuilder& b, float x0, float x1, float y0, float y1, float z) {
    faceQuad(b, Vec3(x0, y0, z), Vec3(x1, y0, z), Vec3(x1, y1, z), Vec3(x0, y1, z), Vec3((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, z + 1.0f));
}

// ---- head: an eight-sided block with a nose wedge, eyes and a mouth (the neck base is y = 0)
void head(MeshBuilder& b, bool female) {
    float w = female ? 0.074f : 0.080f, d = female ? 0.092f : 0.098f;
    b.color(255, 255, 255, MAT_SKIN);
    const Ring neck[3] = {{0.0f, 0.045f, 0.045f, 0.01f}, {0.06f, 0.048f, 0.048f, 0.01f}, {0.08f, 0.05f, 0.05f, 0.01f}};
    loft(b, neck, 3, 5, false, false);
    const Ring hd[5] = {{0.065f, w * 0.65f, d * 0.6f, -0.005f}, {0.10f, w * 0.95f, d * 0.92f, -0.01f},
                        {0.17f, w, d, -0.01f}, {0.225f, w * 0.92f, d * 0.95f, -0.005f}, {0.26f, w * 0.55f, d * 0.6f, 0.0f}};
    loft(b, hd, 5, 8, true, true, PI / 8.0f);
    // Nose wedge
    float zf = -d - 0.01f + 0.004f;
    b.color(235, 235, 235, MAT_SKIN);
    faceTri(b, Vec3(0, 0.155f, zf - 0.022f), Vec3(-0.014f, 0.135f, zf + 0.008f), Vec3(0.014f, 0.135f, zf + 0.008f), Vec3(0, 0.15f, 0));
    faceTri(b, Vec3(0, 0.155f, zf - 0.022f), Vec3(0, 0.185f, zf + 0.012f), Vec3(-0.014f, 0.135f, zf + 0.008f), Vec3(0.02f, 0.15f, 0));
    faceTri(b, Vec3(0, 0.155f, zf - 0.022f), Vec3(0.014f, 0.135f, zf + 0.008f), Vec3(0, 0.185f, zf + 0.012f), Vec3(-0.02f, 0.15f, 0));
    // Eyes, brows (tinted with the hair color) and mouth, painted on as flat panels
    float ez = -d * 0.985f - 0.002f;
    b.color(245, 245, 240);
    decal(b, -0.050f, -0.018f, 0.168f, 0.182f, ez);
    decal(b, 0.018f, 0.050f, 0.168f, 0.182f, ez);
    b.color(30, 24, 20);
    decal(b, -0.040f, -0.028f, 0.168f, 0.182f, ez - 0.001f);
    decal(b, 0.028f, 0.040f, 0.168f, 0.182f, ez - 0.001f);
    b.color(255, 255, 255, MAT_HAIR);
    decal(b, -0.054f, -0.016f, 0.190f, 0.199f, ez - 0.001f);
    decal(b, 0.016f, 0.054f, 0.190f, 0.199f, ez - 0.001f);
    b.color(female ? 160 : 120, female ? 60 : 70, female ? 70 : 64);
    decal(b, -0.022f, 0.022f, 0.112f, 0.121f, ez + 0.006f);
    // Ears
    b.color(230, 230, 230, MAT_SKIN);
    block(b, Vec3(-w - 0.012f, 0.14f, -0.01f), Vec3(-w + 0.004f, 0.18f, 0.012f));
    block(b, Vec3(w - 0.004f, 0.14f, -0.01f), Vec3(w + 0.012f, 0.18f, 0.012f));
}

// ---- hair: a faceted shell over the top and back of the head
void hair(MeshBuilder& b, int style, bool female) {
    float w = (female ? 0.074f : 0.080f) + 0.010f, d = (female ? 0.092f : 0.098f) + 0.010f;
    if (style == PP_COP_CAP || style == PP_HAIR_CAP) {
        bool cop = style == PP_COP_CAP;
        if (cop) b.color(30, 36, 64); else b.color(255, 255, 255, MAT_CLOTH);
        const Ring cap[3] = {{0.20f, w, d, 0.0f}, {0.27f, w * (cop ? 1.12f : 0.9f), d * (cop ? 1.15f : 0.9f), 0.0f}, {0.30f, w * (cop ? 1.05f : 0.3f), d * (cop ? 1.05f : 0.3f), 0.0f}};
        loft(b, cap, 3, 8, false, true, PI / 8.0f);
        b.color(12, 12, 14);   // visor
        block(b, Vec3(-0.07f, 0.198f, -d - 0.07f), Vec3(0.07f, 0.212f, -d + 0.02f));
        if (cop) { b.color(225, 190, 90); decal(b, -0.016f, 0.016f, 0.23f, 0.265f, -d * 1.1f - 0.003f); }
        return;
    }
    b.color(255, 255, 255, MAT_HAIR);
    bool buzz = style == PP_HAIR_BUZZ, curly = style == PP_HAIR_CURLY;
    float puff = curly ? 1.18f : (buzz ? 0.96f : 1.04f);
    float top = curly ? 0.30f : (buzz ? 0.268f : 0.285f);
    // Shell: front edge sits at the hairline, the back reaches down to the nape
    const Ring shell[4] = {{0.185f, w * puff, d * puff, 0.004f}, {0.225f, w * puff * 1.02f, d * puff * 1.02f, 0.0f},
                           {0.262f, w * puff * 0.85f, d * puff * 0.88f, 0.0f}, {top, w * 0.35f, d * 0.4f, 0.006f}};
    loft(b, shell, 4, 8, false, true, PI / 8.0f);
    // Back of the head
    float back0 = style == PP_HAIR_LONG ? -0.08f : 0.08f;
    block(b, Vec3(-w * puff, back0, 0.01f), Vec3(w * puff, 0.20f, d * puff + 0.004f));
    if (style == PP_HAIR_LONG) {   // falls over the shoulders at the sides too
        block(b, Vec3(-w * puff - 0.008f, -0.02f, -0.02f), Vec3(-w + 0.004f, 0.20f, 0.06f));
        block(b, Vec3(w - 0.004f, -0.02f, -0.02f), Vec3(w * puff + 0.008f, 0.20f, 0.06f));
    }
    if (style == PP_HAIR_BUN) {
        const Ring bun[3] = {{0.20f, 0.0f, 0.0f, d + 0.03f}, {0.23f, 0.042f, 0.042f, d + 0.03f}, {0.27f, 0.0f, 0.0f, d + 0.03f}};
        Ring r[3];
        for (int i = 0; i < 3; ++i) r[i] = bun[i];
        r[0].rx = r[0].rz = 0.02f; r[2].rx = r[2].rz = 0.02f;
        loft(b, r, 3, 6, true, true);
    }
    (void)female;
}

// ---- torso: waist (y = 0) to the neck (0.64)
void torso(MeshBuilder& b, int part) {
    bool female = part == PP_TORSO_F_TOP || part == PP_TORSO_F_COAT;
    float pad = (part == PP_TORSO_JACKET || part == PP_TORSO_HOODIE || part == PP_TORSO_F_COAT) ? 0.014f : 0.004f;
    float shoulders = female ? 0.178f : 0.205f;
    float waist = female ? 0.14f : 0.165f;
    float hem = (part == PP_TORSO_F_COAT) ? -0.30f : ((part == PP_TORSO_SUIT) ? -0.12f : -0.07f);
    if (part == PP_TORSO_SHIRT || part == PP_TORSO_COP) hem = 0.0f;
    b.color(255, 255, 255, MAT_CLOTH);
    const Ring r[6] = {{hem, (waist + (hem < -0.1f ? 0.03f : 0.0f)) + pad, 0.11f + pad, 0.0f},
                       {0.08f, waist + pad, 0.104f + pad, 0.0f},
                       {0.36f, (female ? 0.165f : 0.187f) + pad, (female ? 0.122f : 0.121f) + pad, -0.012f},
                       {0.50f, shoulders + pad, 0.115f + pad, -0.006f},
                       {0.585f, shoulders * 0.82f + pad, 0.095f + pad, 0.004f},
                       {0.64f, 0.06f, 0.055f, 0.012f}};
    loft(b, r, 6, 8, true, false, PI / 8.0f);
    // Neck
    b.color(255, 255, 255, MAT_SKIN);
    const Ring neck[2] = {{0.60f, 0.052f, 0.05f, 0.012f}, {0.67f, 0.048f, 0.046f, 0.012f}};
    loft(b, neck, 2, 5, false, true);
    // Details that read at PS1 resolution
    float fz = -0.130f - pad;   // just in front of the chest
    if (part == PP_TORSO_COP) {
        b.color(225, 190, 90);
        decal(b, -0.10f, -0.06f, 0.40f, 0.45f, fz);           // badge
        b.color(20, 20, 22);
        block(b, Vec3(-waist - 0.02f, -0.02f, -0.125f), Vec3(waist + 0.02f, 0.05f, 0.125f));   // duty belt
        block(b, Vec3(waist - 0.01f, -0.08f, -0.04f), Vec3(waist + 0.05f, 0.04f, 0.06f));      // holster
        b.color(200, 200, 205);
        decal(b, 0.05f, 0.11f, 0.42f, 0.435f, fz);              // name plate
        // Outer vest carrier: black front and back panels, POLICE placard, the badge on the front
        b.color(24, 26, 32);
        block(b, Vec3(-0.17f, 0.10f, fz - 0.03f), Vec3(0.17f, 0.47f, fz + 0.01f));
        block(b, Vec3(-0.17f, 0.10f, 0.10f + pad), Vec3(0.17f, 0.47f, 0.14f + pad));
        for (int sd = -1; sd <= 1; sd += 2) block(b, Vec3(sd * 0.12f - 0.025f, 0.46f, fz - 0.02f), Vec3(sd * 0.12f + 0.025f, 0.58f, 0.13f + pad));
        b.color(235, 235, 232);
        decal(b, -0.09f, 0.09f, 0.26f, 0.31f, fz - 0.032f);     // POLICE placard
        b.color(225, 190, 90);
        decal(b, -0.13f, -0.085f, 0.38f, 0.44f, fz - 0.033f);   // badge
    } else if (part == PP_TORSO_SUIT) {
        b.color(235, 235, 235);
        faceTri(b, Vec3(-0.05f, 0.60f, fz + 0.004f), Vec3(0.05f, 0.60f, fz + 0.004f), Vec3(0, 0.40f, fz - 0.002f), Vec3(0, 0.5f, 0));
        b.color(120, 24, 30);
        faceQuad(b, Vec3(-0.014f, 0.58f, fz - 0.004f), Vec3(0.014f, 0.58f, fz - 0.004f), Vec3(0.02f, 0.30f, fz - 0.008f), Vec3(-0.02f, 0.30f, fz - 0.008f), Vec3(0, 0.45f, 0));
    } else if (part == PP_TORSO_TEE) {
        b.color(255, 255, 255, MAT_SKIN);
        faceTri(b, Vec3(-0.06f, 0.61f, fz + 0.012f), Vec3(0.06f, 0.61f, fz + 0.012f), Vec3(0, 0.56f, fz + 0.008f), Vec3(0, 0.58f, 0));
    } else if (part == PP_TORSO_HOODIE) {
        b.color(220, 220, 220, MAT_CLOTH);
        block(b, Vec3(-0.11f, 0.55f, 0.06f), Vec3(0.11f, 0.66f, 0.15f));   // hood bunched at the back
        block(b, Vec3(-0.09f, 0.06f, fz - 0.004f), Vec3(0.09f, 0.18f, fz + 0.02f));   // pocket
    } else if (part == PP_TORSO_JACKET || part == PP_TORSO_F_COAT) {
        b.color(150, 150, 150, MAT_CLOTH);
        decal(b, -0.006f, 0.006f, hem + 0.01f, 0.58f, fz - 0.001f);   // zip / button line
    }
}

void hips(MeshBuilder& b) {
    b.color(255, 255, 255, MAT_CLOTH);
    const Ring r[3] = {{-0.14f, 0.15f, 0.10f, 0.004f}, {-0.04f, 0.176f, 0.118f, 0.004f}, {0.07f, 0.162f, 0.106f, 0.004f}};
    loft(b, r, 3, 8, true, false, PI / 8.0f);
}

void skirt(MeshBuilder& b) {
    b.color(255, 255, 255, MAT_CLOTH);
    const Ring r[3] = {{-0.40f, 0.218f, 0.168f, 0.0f}, {-0.15f, 0.198f, 0.145f, 0.0f}, {0.07f, 0.172f, 0.116f, 0.0f}};
    loft(b, r, 3, 8, true, false, PI / 8.0f);
}

void upperArm(MeshBuilder& b, int part) {
    float pad = part == PP_UPPER_JACKET ? 0.012f : 0.003f;
    bool shortSleeve = part == PP_UPPER_SHORT;
    b.color(255, 255, 255, MAT_CLOTH);
    const Ring top[3] = {{0.035f, 0.03f + pad, 0.032f + pad, 0.0f}, {0.0f, 0.058f + pad, 0.058f + pad, 0.0f},
                         {shortSleeve ? -0.13f : -0.315f, 0.048f + pad, 0.05f + pad, -0.004f}};
    loft(b, top, 3, 6, false, !shortSleeve, 0.0f);
    if (shortSleeve) {
        b.color(255, 255, 255, MAT_SKIN);
        const Ring arm[2] = {{-0.13f, 0.046f, 0.048f, -0.004f}, {-0.315f, 0.041f, 0.042f, 0.0f}};
        loft(b, arm, 2, 6, false, true);
    }
}

// Right forearm with a mitten hand (the left one is mirrored by buildPeople).
void forearm(MeshBuilder& b, int part) {
    bool bare = part == PP_FORE_BARE_R;
    b.color(255, 255, 255, bare ? MAT_SKIN : MAT_CLOTH);
    const Ring r[2] = {{0.0f, 0.044f, 0.045f, 0.0f}, {-0.225f, 0.034f, 0.03f, 0.0f}};
    loft(b, r, 2, 6, true, true);
    b.color(255, 255, 255, MAT_SKIN);
    // Hand: palm faces -X (toward the body), fingers together, thumb forward
    block(b, Vec3(-0.016f, -0.36f, -0.042f), Vec3(0.016f, -0.225f, 0.036f));
    block(b, Vec3(-0.012f, -0.41f, -0.036f), Vec3(0.012f, -0.36f, 0.030f));
    block(b, Vec3(-0.026f, -0.31f, -0.064f), Vec3(-0.002f, -0.25f, -0.036f));   // thumb
}

void thigh(MeshBuilder& b, bool bare) {
    b.color(255, 255, 255, bare ? MAT_SKIN : MAT_CLOTH);
    const Ring r[3] = {{0.04f, 0.085f, 0.09f, 0.0f}, {-0.20f, 0.074f, 0.078f, -0.004f}, {-0.46f, 0.054f, 0.058f, 0.0f}};
    loft(b, r, 3, 6, true, true);
}

// Lower leg (knee at 0) with a blocky shoe at the sole (-0.47).
void shin(MeshBuilder& b, int part) {
    bool bare = part == PP_SHIN_BARE_FLAT;
    b.color(255, 255, 255, bare ? MAT_SKIN : MAT_CLOTH);
    float bottom = part == PP_SHIN_BOOT ? -0.36f : -0.42f;
    const Ring r[3] = {{0.0f, 0.054f, 0.058f, 0.0f}, {-0.14f, 0.052f, 0.06f, 0.008f}, {bottom, 0.040f, 0.042f, 0.0f}};
    loft(b, r, 3, 6, true, false);
    uint8_t up[3] = {22, 20, 18}, sole[3] = {14, 12, 10};
    float top = -0.40f, toe = -0.15f;
    switch (part) {
        case PP_SHIN_SNEAKER: up[0] = 235; up[1] = 235; up[2] = 230; sole[0] = sole[1] = sole[2] = 200; top = -0.41f; break;
        case PP_SHIN_BOOT: up[0] = 30; up[1] = 24; up[2] = 18; top = -0.33f; break;
        case PP_SHIN_FLAT: case PP_SHIN_BARE_FLAT: up[0] = 40; up[1] = 30; up[2] = 34; top = -0.44f; toe = -0.13f; break;
        default: break;
    }
    b.color(up[0], up[1], up[2]);
    block(b, Vec3(-0.048f, top, toe), Vec3(0.048f, -0.448f, 0.055f));
    b.color(sole[0], sole[1], sole[2]);
    block(b, Vec3(-0.05f, -0.47f, toe - 0.005f), Vec3(0.05f, -0.448f, 0.06f));
    if (part == PP_SHIN_BARE_FLAT) {   // ankle skin above the flat
        b.color(255, 255, 255, MAT_SKIN);
        const Ring a[2] = {{-0.42f, 0.040f, 0.042f, 0.0f}, {-0.44f, 0.036f, 0.04f, 0.0f}};
        loft(b, a, 2, 6, false, false);
    }
}

}   // namespace

// Called by buildPeople when MeshLibrary::ps1People is set. Both levels of detail get the
// same mesh (it is already lighter than the far version of the high-poly people).
void buildPs1Part(MeshBuilder& b, int part) {
    switch (part) {
        case PP_HEAD_M: head(b, false); break;
        case PP_HEAD_F: head(b, true); break;
        case PP_HAIR_SHORT: case PP_HAIR_CAP: case PP_HAIR_BUZZ: case PP_HAIR_CURLY: case PP_COP_CAP: hair(b, part, false); break;
        case PP_HAIR_LONG: case PP_HAIR_BUN: hair(b, part, true); break;
        case PP_HIPS: hips(b); break;
        case PP_SKIRT: skirt(b); break;
        case PP_UPPER_SLEEVE: case PP_UPPER_JACKET: case PP_UPPER_SHORT: upperArm(b, part); break;
        case PP_FORE_SLEEVE_R: case PP_FORE_BARE_R: forearm(b, part); break;
        case PP_THIGH_PANTS: thigh(b, false); break;
        case PP_THIGH_BARE: thigh(b, true); break;
        case PP_SHIN_DRESS: case PP_SHIN_SNEAKER: case PP_SHIN_BOOT: case PP_SHIN_FLAT: case PP_SHIN_BARE_FLAT: shin(b, part); break;
        default: torso(b, part); break;
    }
}
