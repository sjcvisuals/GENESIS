// Smoke for host (PIXERA) camera handling: matrix conversion, fallbacks and particle prewarm.
#include "particles/ParticleWorld.hpp"
#include "runtime/HostCamera.hpp"
#include "scene/Scene.hpp"

#include <cmath>
#include <cstdio>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/vec4.hpp>

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::fprintf(stderr, "host_camera_smoke: FAIL %s\n", msg);
        ++g_failures;
    }
}

glm::dvec3 toNdc(const genesis::HostCamera& camera, const glm::dvec3& world) {
    const glm::dvec4 clip = camera.projection * camera.view * glm::dvec4(world, 1.0);
    return glm::dvec3(clip) / clip.w;
}

void checkCamera() {
    constexpr double kAspect = 16.0 / 9.0;
    constexpr double kNear = 0.5;
    constexpr double kFar = 50.0;
    const glm::dmat4 view = glm::lookAtRH(glm::dvec3(0.0, 1.0, 5.0), glm::dvec3(0.0, 1.0, 0.0),
                                          glm::dvec3(0.0, 1.0, 0.0));
    const glm::dmat4 projection = glm::perspectiveRH_NO(glm::radians(40.0), kAspect, kNear, kFar);

    const auto camera = genesis::resolveHostCamera(view, projection, kAspect);
    expect(camera.has_value(), "host camera accepted");
    if (camera) {
        expect(toNdc(*camera, {0.0, 2.0, 0.0}).y < 0.0, "world up is the top of the image");
        expect(toNdc(*camera, {1.0, 1.0, 0.0}).x > 0.0, "world right stays right");
        expect(std::abs(toNdc(*camera, {0.0, 1.0, 5.0 - kNear}).z) < 1e-9, "near plane at depth 0");
        expect(std::abs(toNdc(*camera, {0.0, 1.0, 5.0 - kFar}).z - 1.0) < 1e-9,
               "far plane at depth 1");
    }

    const glm::dmat4 unset_view = genesis::hostViewPlaceholder();
    const glm::dmat4 unset_projection = genesis::hostProjectionPlaceholder(kAspect);
    expect(!genesis::resolveHostCamera(unset_view, unset_projection, kAspect),
           "placeholder is not a host camera");
    expect(!genesis::resolveHostCamera(glm::dmat4(glm::mat4(unset_view)), projection, kAspect),
           "placeholder recognised after a float round trip");
    expect(!genesis::resolveHostCamera(glm::dmat4(1.0), glm::dmat4(1.0), kAspect),
           "identity matrices are not a host camera");
    expect(!genesis::resolveHostCamera(glm::dmat4(0.0), projection, kAspect),
           "singular view rejected");
    expect(genesis::resolveHostCamera(glm::dmat4(1.0), projection, kAspect).has_value(),
           "host camera at the origin accepted");
}

void checkPrewarm() {
    genesis::Scene scene;
    genesis::ParticleEmitter ambient = genesis::makeBubbleRingEmitter();
    ambient.looping = true;
    ambient.start_delay_seconds = 0.0f;
    ambient.rate_per_second = 10.0f;
    ambient.burst_count = 0;
    ambient.burst_entries = 0;
    const genesis::NodeId ring = scene.createParticleEmitterNode("Ring", std::nullopt, ambient);

    genesis::ParticleEmitter one_shot = ambient;
    one_shot.looping = false;
    one_shot.duration_seconds = 1.0f;
    const genesis::NodeId shot = scene.createParticleEmitterNode("Shot", std::nullopt, one_shot);
    scene.updateWorldTransforms();

    genesis::ParticleWorld world;
    world.setSceneSeed(42);
    world.prewarm(scene);
    const std::uint64_t first = world.stateHash();
    expect(world.emitterLiveStats(ring, scene).alive > 10, "looping emitter starts populated");
    expect(world.emitterLiveStats(shot, scene).alive == 0, "one-shot emitter has not fired yet");

    world.simulate(scene, 50, 0.01f);
    expect(world.emitterLiveStats(shot, scene).alive > 0, "one-shot emitter fires at its own time");
    world.prewarm(scene);
    expect(world.stateHash() == first, "prewarm is repeatable");
}

} // namespace

int main() {
    checkCamera();
    checkPrewarm();
    if (g_failures == 0) {
        std::puts("host_camera_smoke: OK");
    }
    return g_failures == 0 ? 0 : 1;
}
