#pragma once
#include "camera.hpp"

// Pass the normal, hysteresis-stabilized geometry level and a separate history
// of the final submitted level. Both eyes always render the same index range.
inline unsigned peripheralLevel(const Camera& camera, V3 center, float radius,
                                float d, float q, unsigned level,
                                unsigned previous, bool eligible) {
    // d is measured from the binocular midpoint. Allow 10 cm per eye for
    // stereo offsets and rounding, including at the near protection boundary.
    constexpr float eyeMargin = .10f;
    if (!eligible || camera.full || level >= 3 || !(radius >= 0.f) ||
        !(d > radius + 40.f + eyeMargin) || !(q > 0.f)) return level;

    constexpr float bounds[] = {300.f, 120.f, 45.f};
    // Require a stronger bias to coarsen than to remain coarse. Skip all
    // angular work when even the maximum reduction cannot cross the threshold.
    const bool held = previous == level + 1;
    const float threshold = bounds[level] * (held ? 1.08f : .92f);
    if (.5f * q >= threshold) return level;

    // Camera::project writes each eye's unit forward plane to the W row.
    // Use the closer-to-axis eye even for canted or asymmetric projections.
    auto depth = [&](const float* m) {
        return m[3]*center.x + m[7]*center.y + m[11]*center.z + m[15];
    };
    const float w = std::max(depth(camera.vp), depth(camera.vp + 16));
    // For a sphere touching a cone of half-angle a, axial depth is
    // cos(a)*sqrt(distance^2-radius^2) - sin(a)*radius. A lower bound on
    // either eye's distance guarantees protection of the entire inner cone.
    const float nearD = d - eyeMargin;
    const float tangent = std::sqrt((nearD - radius) * (nearD + radius));
    const float inner = .91354546f*tangent - .40673664f*radius; // 24 deg
    if (!(w < inner)) return level;
    const float outer = .76604444f*tangent - .64278761f*radius; // 40 deg
    const float angular = (inner - w) / (inner - outer);
    const float distance = (nearD - radius - 40.f) * .1f;
    const float t = std::min(1.f, std::min(angular, distance));
    const float weight = t*t*(3.f - 2.f*t);
    // Fade in over the first ten metres beyond the protected near region.
    // Use the unmodified q and base level every frame to prevent LOD ratcheting.
    return q * (1.f - .5f*weight) < threshold ? level + 1 : level;
}
