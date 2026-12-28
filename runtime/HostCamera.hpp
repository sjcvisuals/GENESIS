#pragma once

#include <glm/mat4x4.hpp>
#include <optional>

namespace genesis {

// View / projection in GENESIS render convention: right-handed, Vulkan clip space.
struct HostCamera {
    glm::dmat4 view{1.0};
    glm::dmat4 projection{1.0};
};

// RenderBridge hosts supply OpenGL projections (Y up, depth -1..1; see the SDK's ExtSampleVK).
// GENESIS renders top-down images with depth 0..1.
glm::dmat4 openGlProjectionToVulkan(const glm::dmat4& projection);

// Values a stream publishes before the host has written its own camera.
glm::dmat4 hostViewPlaceholder();
glm::dmat4 hostProjectionPlaceholder(double aspect);

// Framing for scenes without a camera when the host supplies none either.
HostCamera fallbackHostCamera(double aspect);

// The host's camera, or nullopt while the host has not supplied a usable view.
std::optional<HostCamera> resolveHostCamera(const glm::dmat4& view, const glm::dmat4& projection,
                                            double aspect);

} // namespace genesis
