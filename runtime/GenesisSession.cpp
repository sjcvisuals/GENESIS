#include "runtime/GenesisSession.hpp"

#include "runtime/RuntimeScene.hpp"
#include "runtime/ScenePlaybackPipeline.hpp"
#include "renderer/vulkan/ExternalSync.hpp"
#include "scene/Lighting.hpp"
#include "scene/Scene.hpp"

#include <cstdio>
#include <cstdlib>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <spdlog/spdlog.h>

namespace genesis {

GenesisSession::GenesisSession(const OffscreenRendererConfig& config) {
    renderer_ = std::make_unique<OffscreenRenderer>(config);
    scene_ = std::make_unique<SceneRuntime>(renderer_->context());
    width_ = config.width;
    height_ = config.height;
    // PIXERA composites over clips — keep target clear transparent.
    renderer_->setClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    // PIXERA-friendly Rec.709 display by default; cinematic bloom/vignette/grain still apply.
    look_settings_.display = DisplayColorSpace::Rec709;
    applyLookSettings();
    if (const char* env = std::getenv("GENESIS_PERF_ON_OUTPUT");
        env != nullptr && env[0] != '\0' && env[0] != '0') {
        show_perf_on_output_ = true;
    }
}

GenesisSession::~GenesisSession() = default;

void GenesisSession::applyLookSettings() {
    color_mgmt_.settings() = look_settings_;
    renderer_->uploadDisplayLut(color_mgmt_.rebuildDisplayLut());
}

void GenesisSession::resize(std::uint32_t width, std::uint32_t height) {
    width_ = width;
    height_ = height;
    renderer_->resize(width, height);
}

void GenesisSession::loadResolved(const RuntimeSceneResource& resource) {
    if (!tryLoadResolved(resource)) {
        throw std::runtime_error(last_load_error_.empty() ? "Scene load failed" : last_load_error_);
    }
}

bool GenesisSession::tryLoadResolved(const RuntimeSceneResource& resource) {
    auto candidate = std::make_unique<SceneRuntime>(renderer_->context());
    std::optional<GnsPixeraConfig> pixera;

    if (!tryLoadRuntimeScene(*candidate, resource, &last_load_error_)) {
        spdlog::error("GenesisSession scene load failed: {}", last_load_error_);
        return false;
    }

    if (resource.kind == RuntimeSceneKind::Gns) {
        try {
            pixera = GnsPackage::load(resource.path).pixera;
        } catch (const std::exception& ex) {
            last_load_error_ = ex.what();
            spdlog::error("GenesisSession GNS metadata load failed: {}", last_load_error_);
            return false;
        }
    }

    scene_ = std::move(candidate);
    prewarm_pending_ = true;
    last_pixera_config_ = pixera;
    last_load_error_.clear();
    return true;
}

void GenesisSession::updateTransforms() {
    scene_->updateTransforms();
}

GenesisFrameTime GenesisSession::advanceProductionTime(const HostTimingInput& input) {
    current_frame_time_ = production_clock_.advance(input);
    return current_frame_time_;
}

void GenesisSession::tickFrame(const GenesisFrameTime& frame_time) {
    tickScenePlayback(*scene_, frame_time);
    // Hosts sit on stopped timelines and jump around; looping emitters would otherwise show
    // nothing until the timeline has played for a particle lifetime.
    if (prewarm_pending_ || frame_time.is_discontinuity) {
        scene_->prewarmParticles();
        prewarm_pending_ = false;
    }
}

void GenesisSession::prepareFrameUniforms(const glm::dmat4& view, const glm::dmat4& projection,
                                          const GenesisFrameTime& frame_time) {
    const glm::dmat4 view_proj = projection * view;
    glm::mat4 view_proj_f = glm::mat4(view_proj);

    const glm::vec3 camera_pos(glm::inverse(view)[3]);

    frame_uniforms_ = buildFrameUniforms(scene_->scene(), glm::value_ptr(view_proj_f), camera_pos,
                                         &look_settings_,
                                         static_cast<float>(frame_time.production_time_seconds),
                                         true);
}

void GenesisSession::render(const glm::dmat4& view,
                            const glm::dmat4& projection,
                            const GenesisFrameTime& frame_time,
                            bool use_scene_camera) {
    current_frame_time_ = frame_time;
    perf_clock_.beginFrame();

    glm::dmat4 render_view = view;
    glm::dmat4 render_projection = projection;

    if (use_scene_camera) {
        scene_->scene().ensureActiveOutputCamera();
        const float aspect =
            (height_ > 0) ? static_cast<float>(width_) / static_cast<float>(height_) : 1.0f;
        if (const Node* cam_node = scene_->scene().activeOutputCameraNode();
            cam_node && cam_node->camera.has_value()) {
            const glm::mat4 view_f = cam_node->camera->viewMatrix(cam_node->world);
            const glm::mat4 proj_f = cam_node->camera->projectionMatrix(aspect);
            render_view = glm::dmat4(view_f);
            render_projection = glm::dmat4(proj_f);
        }
    }

    prepareFrameUniforms(render_view, render_projection, frame_time);
    renderer_->setFrameUniforms(frame_uniforms_);
    renderer_->beginFrame();

    const float fluid_dt =
        frame_time.delta_time_seconds > 0.0 ? static_cast<float>(frame_time.delta_time_seconds) : 0.0f;
    if (renderer_->canDispatchCompute()) {
        scene_->flushParticleGpuUpdates(renderer_->currentCommandBuffer());
        scene_->simulateFluids(renderer_->currentCommandBuffer(), fluid_dt);
    }
    // Empty / culled scenes used to skip the render pass, leaving PIXERA with an uncleared target.
    // Clear after compute so particle/fluid dispatches still run outside the render pass.
    renderer_->clearFrame();
    perf_clock_.markUpdateEnd();

    draw_commands_.clear();
    SceneRenderStats render_stats{};
    SceneDrawCollectParams collect_params{};
    collect_params.view_proj_col_major = frame_uniforms_.view_proj;
    collect_params.enable_cpu_culling = true;
    collect_params.enable_gpu_culling = false;
    collect_params.game_output = true; // Pixera Renderbridge: honor Hidden in Game
    {
        const glm::mat3 inv = glm::inverse(glm::mat3(glm::mat4(render_view)));
        scene_->setParticleViewBasis(glm::normalize(glm::vec3(inv[0])),
                                     glm::normalize(glm::vec3(inv[1])));
    }
    collectSceneDrawCommands(*scene_, draw_commands_, &render_stats, collect_params);
    buildDrawBatches(draw_commands_, draw_batches_, &render_stats);

    MeshDrawOptions draw_options{};
    draw_options.view_proj_col_major = frame_uniforms_.view_proj;
    draw_options.enable_gpu_cull = false;
    draw_options.enable_depth_prepass = true;
    renderer_->drawMeshBatches(draw_batches_, draw_options);
    perf_clock_.markDrawEnd();

    perf_snap_.draw_calls = render_stats.draw_calls;
    perf_snap_.triangles = render_stats.triangles;
    perf_snap_.visible_mesh_nodes = render_stats.visible_mesh_nodes;
    perf_snap_.scene_nodes = render_stats.scene_nodes;
    perf_snap_.active_lights = render_stats.active_lights;
    fillPerfDebugParticles(perf_snap_, scene_->particleWorld());
    perf_snap_.width = width_;
    perf_snap_.height = height_;
    std::snprintf(perf_snap_.gpu_name, sizeof(perf_snap_.gpu_name), "%s", renderer_->deviceName());
    perf_clock_.endFrame(perf_snap_);

    if (show_perf_on_output_) {
        renderer_->drawPerfHud(perf_snap_);
    }

    renderer_->endFrame(renderer_->sync().hostFinishedSemaphore());
}

} // namespace genesis
