#include "rotation.h"
#include <cmath>

Quat qmul(const Quat& a, const Quat& b) {
    return { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
             a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
             a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
             a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
}

Quat qconj(const Quat& q) { return { -q.x, -q.y, -q.z, q.w }; }

Quat qaxis(float ax, float ay, float az, float rad) {
    float s = std::sin(rad * 0.5f);
    return { ax * s, ay * s, az * s, std::cos(rad * 0.5f) };
}

V3 qrot(const Quat& q, const V3& v) {
    float tx = 2 * (q.y * v.z - q.z * v.y), ty = 2 * (q.z * v.x - q.x * v.z), tz = 2 * (q.x * v.y - q.y * v.x);
    return { v.x + q.w * tx + q.y * tz - q.z * ty,
             v.y + q.w * ty + q.z * tx - q.x * tz,
             v.z + q.w * tz + q.x * ty - q.y * tx };
}

float qangleDeg(const Quat& q) {
    float w = std::fabs(q.w);
    if (w > 1.0f) w = 1.0f;
    return 2.0f * std::acos(w) / DEG;
}

Quat quatFromMat3(const float m[3][3]) {
    float tr = m[0][0] + m[1][1] + m[2][2];
    if (tr > 0) {
        float s = std::sqrt(tr + 1.0f) * 2;
        return { (m[2][1] - m[1][2]) / s, (m[0][2] - m[2][0]) / s, (m[1][0] - m[0][1]) / s, 0.25f * s };
    }
    if (m[0][0] > m[1][1] && m[0][0] > m[2][2]) {
        float s = std::sqrt(1.0f + m[0][0] - m[1][1] - m[2][2]) * 2;
        return { 0.25f * s, (m[0][1] + m[1][0]) / s, (m[0][2] + m[2][0]) / s, (m[2][1] - m[1][2]) / s };
    }
    if (m[1][1] > m[2][2]) {
        float s = std::sqrt(1.0f + m[1][1] - m[0][0] - m[2][2]) * 2;
        return { (m[0][1] + m[1][0]) / s, 0.25f * s, (m[1][2] + m[2][1]) / s, (m[0][2] - m[2][0]) / s };
    }
    float s = std::sqrt(1.0f + m[2][2] - m[0][0] - m[1][1]) * 2;
    return { (m[0][2] + m[2][0]) / s, (m[1][2] + m[2][1]) / s, 0.25f * s, (m[1][0] - m[0][1]) / s };
}

void mat3FromQuat(const Quat& q, float m[3][3]) {
    float x = q.x, y = q.y, z = q.z, w = q.w;
    m[0][0] = 1 - 2 * (y * y + z * z); m[0][1] = 2 * (x * y - w * z);     m[0][2] = 2 * (x * z + w * y);
    m[1][0] = 2 * (x * y + w * z);     m[1][1] = 1 - 2 * (x * x + z * z); m[1][2] = 2 * (y * z - w * x);
    m[2][0] = 2 * (x * z - w * y);     m[2][1] = 2 * (y * z + w * x);     m[2][2] = 1 - 2 * (x * x + y * y);
}
