#pragma once
// Small rotation helpers. Quaternions are stored (x, y, z, w) like the game's camera object.
// 3x3 matrices are indexed m[row][col]; the game's glm matrices are column-major in memory.

struct V3 { float x, y, z; };
struct Quat { float x, y, z, w; };

constexpr float PI_F = 3.14159265f;
constexpr float DEG = PI_F / 180.0f;   // degrees -> radians

Quat qmul(const Quat& a, const Quat& b);   // a then b, as matrices: M(a) * M(b)
Quat qconj(const Quat& q);
Quat qaxis(float ax, float ay, float az, float rad);
V3   qrot(const Quat& q, const V3& v);
float qangleDeg(const Quat& q);            // rotation angle of q in degrees (0..180)

Quat quatFromMat3(const float m[3][3]);
void mat3FromQuat(const Quat& q, float m[3][3]);
