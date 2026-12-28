#include "runtime/HostCamera.hpp"

#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace genesis {

namespace {

bool nearlyEqual(const glm::dmat4& a, const glm::dmat4& b) {
    // Hosts may round-trip the values through 32-bit floats.
    constexpr double kEpsilon = 1e-4;
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            if (!(std::abs(a[column][row] - b[column][row]) <= kEpsilon)) {
                return false;
            }
        }
    }
    return true;
}

bool isInvertible(const glm::dmat4& m) {
    const double determinant = glm::determinant(m);
    return std::isfinite(determinant) && determinant != 0.0;
}

glm::dmat4 openGlPerspective(double aspect) {
    return glm::perspectiveRH_NO(glm::radians(45.0), aspect, 0.1, 1000.0);
}

} // namespace

glm::dmat4 openGlProjectionToVulkan(const glm::dmat4& projection) {
    glm::dmat4 clip(1.0);
    clip[1][1] = -1.0;
    clip[2][2] = 0.5;
    clip[3][2] = 0.5;
    return clip * projection;
}

glm::dmat4 hostViewPlaceholder() {
    return glm::lookAtRH(glm::dvec3(0.0, -1.0, -2.0), glm::dvec3(0.0), glm::dvec3(0.0, 1.0, 0.0));
}

glm::dmat4 hostProjectionPlaceholder(double aspect) {
    return openGlPerspective(aspect);
}

HostCamera fallbackHostCamera(double aspect) {
    return {glm::lookAtRH(glm::dvec3(0.0, 1.5, 6.0), glm::dvec3(0.0, 0.5, 0.0),
                          glm::dvec3(0.0, 1.0, 0.0)),
            openGlProjectionToVulkan(openGlPerspective(aspect))};
}

std::optional<HostCamera> resolveHostCamera(const glm::dmat4& view, const glm::dmat4& projection,
                                            double aspect) {
    if (!isInvertible(view) || nearlyEqual(view, hostViewPlaceholder())) {
        return std::nullopt;
    }
    const bool has_projection =
        isInvertible(projection) && !nearlyEqual(projection, glm::dmat4(1.0));
    if (!has_projection && nearlyEqual(view, glm::dmat4(1.0))) {
        return std::nullopt;
    }
    return HostCamera{
        view, openGlProjectionToVulkan(has_projection ? projection : openGlPerspective(aspect))};
}

} // namespace genesis
