#pragma once
#include "globals.h"
#include <cmath>

#define M_PI         3.14159265358979323846
#define K_ANGRAD     (M_PI / 180)
#define K_RADANG     (180 / M_PI)
#define RAD_ANG(rad) ((rad) * K_RADANG)
#define ANG_RAD(ang) ((ang) * K_ANGRAD)

namespace Math
{
    float DotProduct(app::Vector3 first, app::Vector3 second);
    app::Vector3 Vector3Sub(app::Vector3 lhs, app::Vector3 rhs);
    bool Vector3Eq(app::Vector3 lhs, app::Vector3 rhs);
    app::Matrix4x4 MatrixMult(app::Matrix4x4 lhs, app::Matrix4x4 rhs);
    bool WorldToScreen(const app::Vector3& worldPos, ImVec2& screenPos, float minDepth = 0.0f);

    inline float Vector3AngleDeg(const app::Vector3& a, const app::Vector3& b)
    {
        float denomSq = (a.x * a.x + a.y * a.y + a.z * a.z) * (b.x * b.x + b.y * b.y + b.z * b.z);
        if (denomSq < 1e-15f)
            return 0.0f;
        float dot = (a.x * b.x + a.y * b.y + a.z * b.z) / sqrtf(denomSq);
        if (dot > 1.0f) dot = 1.0f;
        else if (dot < -1.0f) dot = -1.0f;
        return acosf(dot) * 57.29577951308232f;
    }
}