// Small, dependency-free 3D math used by the whole game.
// Coordinates: X = east, Y = up, Z = south. Units are meters, angles are radians.
#pragma once
#include <math.h>
#include <stdint.h>

static const float PI = 3.14159265f;
static const float TWO_PI = 6.2831853f;

inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float signf(float v) { return v < 0.0f ? -1.0f : 1.0f; }
inline float absf(float v) { return v < 0.0f ? -v : v; }
inline float minf(float a, float b) { return a < b ? a : b; }
inline float maxf(float a, float b) { return a > b ? a : b; }

// Wraps an angle into the range -PI..PI.
inline float wrapAngle(float a) {
    while (a > PI) a -= TWO_PI;
    while (a < -PI) a += TWO_PI;
    return a;
}

// Moves 'current' toward 'target' by at most 'step'.
inline float approach(float current, float target, float step) {
    if (current < target) return minf(current + step, target);
    return maxf(current - step, target);
}

struct Vec2 {
    float x, z;
    Vec2() : x(0), z(0) {}
    Vec2(float x_, float z_) : x(x_), z(z_) {}
    Vec2 operator+(const Vec2& o) const { return Vec2(x + o.x, z + o.z); }
    Vec2 operator-(const Vec2& o) const { return Vec2(x - o.x, z - o.z); }
    Vec2 operator*(float s) const { return Vec2(x * s, z * s); }
    Vec2& operator+=(const Vec2& o) { x += o.x; z += o.z; return *this; }
    Vec2& operator-=(const Vec2& o) { x -= o.x; z -= o.z; return *this; }
    float dot(const Vec2& o) const { return x * o.x + z * o.z; }
    float len() const { return sqrtf(x * x + z * z); }
    float lenSq() const { return x * x + z * z; }
    Vec2 normalized() const { float l = len(); return l > 1e-6f ? Vec2(x / l, z / l) : Vec2(0, 0); }
    // Perpendicular pointing to the "right" of this direction (when looking along +forward).
    Vec2 right() const { return Vec2(-z, x); }
};

// Heading convention: heading 0 faces north (-Z). Positive heading turns clockwise (toward +X / east).
inline Vec2 headingDir(float heading) { return Vec2(sinf(heading), -cosf(heading)); }
inline float dirHeading(const Vec2& d) { return atan2f(d.x, -d.z); }

struct Vec3 {
    float x, y, z;
    Vec3() : x(0), y(0), z(0) {}
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    Vec3(const Vec2& v, float y_) : x(v.x), y(y_), z(v.z) {}
    Vec3 operator+(const Vec3& o) const { return Vec3(x + o.x, y + o.y, z + o.z); }
    Vec3 operator-(const Vec3& o) const { return Vec3(x - o.x, y - o.y, z - o.z); }
    Vec3 operator*(float s) const { return Vec3(x * s, y * s, z * s); }
    Vec3 operator-() const { return Vec3(-x, -y, -z); }
    float dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    Vec3 cross(const Vec3& o) const { return Vec3(y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x); }
    float len() const { return sqrtf(x * x + y * y + z * z); }
    Vec3 normalized() const { float l = len(); return l > 1e-6f ? Vec3(x / l, y / l, z / l) : Vec3(0, 1, 0); }
    Vec2 xz() const { return Vec2(x, z); }
};

inline Vec3 lerp3(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }

// 4x4 matrix stored row-major: m[row*4 + col]. Vectors are columns: v' = M * v.
// This is uploaded to Cg as-is and used with mul(M, v).
struct Mat4 {
    float m[16];
    Mat4() { setIdentity(); }
    void setIdentity() {
        for (int i = 0; i < 16; ++i) m[i] = 0.0f;
        m[0] = m[5] = m[10] = m[15] = 1.0f;
    }
    float& at(int r, int c) { return m[r * 4 + c]; }
    float at(int r, int c) const { return m[r * 4 + c]; }

    Mat4 operator*(const Mat4& o) const {
        Mat4 r;
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j) {
                float s = 0.0f;
                for (int k = 0; k < 4; ++k) s += at(i, k) * o.at(k, j);
                r.at(i, j) = s;
            }
        return r;
    }
    Vec3 transformPoint(const Vec3& v) const {
        return Vec3(at(0, 0) * v.x + at(0, 1) * v.y + at(0, 2) * v.z + at(0, 3),
                    at(1, 0) * v.x + at(1, 1) * v.y + at(1, 2) * v.z + at(1, 3),
                    at(2, 0) * v.x + at(2, 1) * v.y + at(2, 2) * v.z + at(2, 3));
    }
    Vec3 transformDir(const Vec3& v) const {
        return Vec3(at(0, 0) * v.x + at(0, 1) * v.y + at(0, 2) * v.z,
                    at(1, 0) * v.x + at(1, 1) * v.y + at(1, 2) * v.z,
                    at(2, 0) * v.x + at(2, 1) * v.y + at(2, 2) * v.z);
    }

    static Mat4 translation(const Vec3& t) {
        Mat4 r; r.at(0, 3) = t.x; r.at(1, 3) = t.y; r.at(2, 3) = t.z; return r;
    }
    static Mat4 scale(const Vec3& s) {
        Mat4 r; r.at(0, 0) = s.x; r.at(1, 1) = s.y; r.at(2, 2) = s.z; return r;
    }
    // Rotation around the up axis using the game's heading convention.
    static Mat4 rotationY(float heading) {
        Mat4 r;
        float c = cosf(heading), s = sinf(heading);
        // Local -Z (forward) maps to headingDir(heading) = (sin, 0, -cos),
        // local +X (right) maps to (cos, 0, sin).
        r.at(0, 0) = c;  r.at(2, 0) = s;
        r.at(0, 2) = -s; r.at(2, 2) = c;
        return r;
    }
    static Mat4 rotationX(float a) {
        Mat4 r; float c = cosf(a), s = sinf(a);
        r.at(1, 1) = c; r.at(1, 2) = -s; r.at(2, 1) = s; r.at(2, 2) = c; return r;
    }
    static Mat4 rotationZ(float a) {
        Mat4 r; float c = cosf(a), s = sinf(a);
        r.at(0, 0) = c; r.at(0, 1) = -s; r.at(1, 0) = s; r.at(1, 1) = c; return r;
    }
    // Object placed at 'pos', facing 'heading', with optional pitch/roll (body lean).
    static Mat4 trs(const Vec3& pos, float heading, float pitch = 0.0f, float roll = 0.0f) {
        return translation(pos) * rotationY(heading) * rotationX(pitch) * rotationZ(roll);
    }
    static Mat4 perspective(float fovY, float aspect, float zNear, float zFar) {
        Mat4 r;
        float f = 1.0f / tanf(fovY * 0.5f);
        for (int i = 0; i < 16; ++i) r.m[i] = 0.0f;
        r.at(0, 0) = f / aspect;
        r.at(1, 1) = f;
        r.at(2, 2) = (zFar + zNear) / (zNear - zFar);
        r.at(2, 3) = (2.0f * zFar * zNear) / (zNear - zFar);
        r.at(3, 2) = -1.0f;
        return r;
    }
    static Mat4 lookAt(const Vec3& eye, const Vec3& target, const Vec3& up) {
        Vec3 f = (target - eye).normalized();
        Vec3 s = f.cross(up).normalized();
        Vec3 u = s.cross(f);
        Mat4 r;
        r.at(0, 0) = s.x;  r.at(0, 1) = s.y;  r.at(0, 2) = s.z;  r.at(0, 3) = -s.dot(eye);
        r.at(1, 0) = u.x;  r.at(1, 1) = u.y;  r.at(1, 2) = u.z;  r.at(1, 3) = -u.dot(eye);
        r.at(2, 0) = -f.x; r.at(2, 1) = -f.y; r.at(2, 2) = -f.z; r.at(2, 3) = f.dot(eye);
        return r;
    }
};

// Stateless hash of an integer to 0..1 (stable per-object variation).
inline float hash01(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return (x & 0xFFFFFF) / 16777216.0f;
}

// Tiny deterministic random generator (same results on PS3 and PC).
struct Rng {
    uint32_t state;
    explicit Rng(uint32_t seed = 12345u) : state(seed ? seed : 1u) {}
    uint32_t next() {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        return state;
    }
    float unit() { return (next() & 0xFFFFFF) / 16777216.0f; }          // 0..1
    float range(float a, float b) { return a + (b - a) * unit(); }
    int rangeInt(int a, int b) { return a + (int)(next() % (uint32_t)(b - a + 1)); }  // inclusive
    bool chance(float p) { return unit() < p; }
};
