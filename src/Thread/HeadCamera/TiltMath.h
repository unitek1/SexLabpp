#pragma once
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
namespace tilt
{
    using V = glm::vec3;
    using M = glm::mat3;
    using glm::cross;
    using glm::dot;
    using glm::transpose;

    inline V unit(V a)
    {
        const float n = std::sqrt(dot(a, a));
        return n > 0.00001f ? a * (1 / n) : V{ 0, 0, 1 };
    }
    using Q = glm::quat;
    inline M axisAngle(V axis, float radians) { return glm::mat3_cast(glm::angleAxis(radians, unit(axis))); }
    inline Q quaternion(M m) { return glm::normalize(glm::quat_cast(m)); }
    inline M matrix(Q q) { return glm::mat3_cast(q); }
    inline float angle(Q q) { return 2.f * std::atan2(glm::length(V{q.x,q.y,q.z}), std::abs(q.w)); }
    struct T
    {
        M rot{ 1.f };
        V pos{};
        float scale{ 1 };
    };
    inline V point(T t, V p) { return t.pos + (t.rot * p) * t.scale; }
    inline V inversePoint(T t, V p) { return (transpose(t.rot) * (p - t.pos)) * (1 / t.scale); }
    inline bool approxEqual(float a, float b) { return std::isfinite(a) && std::isfinite(b) && std::abs(a - b) < 0.0001f; }
    inline bool approxEqual(V a, V b) { return approxEqual(a.x, b.x) && approxEqual(a.y, b.y) && approxEqual(a.z, b.z); }
    inline bool approxEqual(M a, M b)
    {
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                if (!approxEqual(a[j][i], b[j][i]))
                    return false;
        return true;
    }
}

namespace rotationSafety
{
    using namespace tilt;
    inline bool finite(V v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && std::abs(v.x) < 1e7f && std::abs(v.y) < 1e7f && std::abs(v.z) < 1e7f; }
    inline bool rotation(M m)
    {
        const auto x = m[0], y = m[1], z = m[2];
        return finite(x) && finite(y) && finite(z) && std::abs(dot(x, x) - 1) < 0.02f && std::abs(dot(y, y) - 1) < 0.02f && std::abs(dot(z, z) - 1) < 0.02f && std::abs(dot(x, y)) < 0.02f && std::abs(dot(x, z)) < 0.02f && std::abs(dot(y, z)) < 0.02f && dot(cross(x, y), z) > 0.98f;
    }
    inline M clean(M m)
    {
        const auto x = unit(m[0]), z = unit(cross(x, m[1])), y = cross(z, x);
        return M{ x, y, z };
    }
    inline bool transform(T t) { return finite(t.pos) && rotation(t.rot) && std::isfinite(t.scale) && t.scale > 0.0001f && t.scale < 10000; }
    inline T stableAround(T base, V pivot, M q)
    {
        auto r = base;
        r.rot = clean(base.rot * q);
        r.pos = base.pos + (base.rot * pivot - r.rot * pivot) * base.scale;
        return r;
    }
    class MotionWatch
    {
        V last{};
        bool captured = false;

      public:
        void Reset() { captured = false; }
        bool Observe(V p)
        {
            if (!finite(p))
                return false;
            if (captured) {
                const auto d = p - last;
                if (dot(d, d) > 256.f * 256.f)
                    return false;
            }
            last = p;
            captured = true;
            return true;
        }
    };
}
