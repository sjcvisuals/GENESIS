#include "Input.h"

#include "ModulePaths.h"
#include "ResourceLoader.h"
#include "SceneSelectors.h"
#include "platform/Paths.hpp"
#include "platform/Version.hpp"
#include "runtime/HostCamera.hpp"
#include "runtime/HostTimingAdapter.hpp"
#include "runtime/RuntimePaths.hpp"
#include "protocol/OscProtocol.hpp"
#include "common/string.h"
#include "renderer/vulkan/ExternalRenderTarget.hpp"
#include "renderer/vulkan/ExternalSync.hpp"

#include <format>
#include <algorithm>
#include <volk.h>

namespace rxext::genesis_ext {

namespace {
#if defined(_WIN32)
constexpr auto kHandleType = HandleType::OPAQUE_WIN32;
#else
constexpr auto kHandleType = HandleType::OPAQUE_FD;
#endif

double aspectRatio(std::uint32_t width, std::uint32_t height) {
    return (height > 0) ? static_cast<double>(width) / static_cast<double>(height) : 1.0;
}

std::string formatMatrix(const glm::dmat4& m) {
    std::string text;
    for (int column = 0; column < 4; ++column) {
        text += std::format("{}{:.4g} {:.4g} {:.4g} {:.4g}", column > 0 ? " | " : "", m[column][0],
                            m[column][1], m[column][2], m[column][3]);
    }
    return text;
}

} // namespace

Input::Input(std::uint64_t adapter_luid, ValueSet settings)
    : adapter_luid_(adapter_luid), settings_(std::move(settings)), module_dir_(extensionModuleDirectory()) {
    // Projects may reference a copy of the DLL without its folders; the GENESIS install on
    // this machine then still provides the packaged scenes.
    ::genesis::InstalledGenesis installed = ::genesis::findInstalledGenesis();
    installed_scene_dirs_ = std::move(installed.scene_directories);
    ::genesis::setRuntimeAssetRoots(module_dir_, installed.asset_roots);

    sampler_ = add_output_parameter<ParameterTexture>(ParameterNames::sampler);

    // Notch-like clip: Scene picker plus a manual path. Background Remover is a separate product/DLL.
    ParameterVector3* position_param = nullptr;
    actor_bindings_.registerSceneParameters(*this, show_select_, scene_path_, use_scene_camera_,
                                            reload_scene_, position_param);

    show_perf_debug_ = add_parameter<ParameterBool>("show_perf_debug", false);
    show_perf_debug_->set_property(PropertyNames::name, "Show Perf Debug");
    show_perf_debug_->set_property(PropertyNames::group_name, "Debug");

    view_matrix_ = add_parameter<ParameterMatrix4>("view_matrix");
    view_matrix_->set_property(PropertyNames::purpose, PurposeNames::ViewMatrix);
    view_matrix_->set_property(PropertyNames::name, "View Matrix");
    view_matrix_->set_property(PropertyNames::group_name, "Camera");

    projection_matrix_ = add_parameter<ParameterMatrix4>("projection_matrix");
    projection_matrix_->set_property(PropertyNames::purpose, PurposeNames::ProjectionMatrix);
    projection_matrix_->set_property(PropertyNames::name, "Projection Matrix");
    projection_matrix_->set_property(PropertyNames::group_name, "Camera");

    time_ = add_parameter<ParameterValue>("time");
    time_->set_property(PropertyNames::purpose, PurposeNames::TimelineTime);

    refreshShowSelector();
}

Input::~Input() = default;

bool Input::initialize() noexcept try {
    host().log_info(std::format("initializing GENESIS stream '{}' (v{} from {}, {} scenes)",
                                settings_.get(SettingNames::handle), GENESIS_VERSION_STRING,
                                ::genesis::pathToUtf8(module_dir_), show_paths_.size()));
    for (const std::string& show : show_paths_) {
        host().log_info(std::format("GENESIS scene available: {}", show));
    }
    if (!update_settings(std::move(settings_))) {
        return false;
    }
    return true;
} catch (const std::exception& ex) {
    host().log_error(std::format("initializing GENESIS input failed: {}", ex.what()));
    return false;
}

bool Input::update_settings(ValueSet settings) noexcept try {
    settings_ = std::move(settings);
    width_ = settings_.get<std::uint32_t>(SettingNames::resolution_x, 1920);
    height_ = settings_.get<std::uint32_t>(SettingNames::resolution_y, 1080);

    if (const string stream_luid = settings_.get(SettingNames::adapter_luid, string{}); !stream_luid.empty()) {
        adapter_luid_ = common::from_hex_string<std::uint64_t>(stream_luid);
    }

    if (session_ && session_adapter_luid_ != adapter_luid_) {
        session_.reset();
        loaded_scene_resource_.clear();
        failed_scene_resource_.clear();
    }

    ensureSession();
    session_->resize(width_, height_);
    publishTargetTexture();
    // Publish placeholder host cameras once. Later PIXERA tracking matrices must survive settings updates.
    if (!camera_defaults_set_ && view_matrix_ && projection_matrix_) {
        view_matrix_->set_value(::genesis::hostViewPlaceholder());
        projection_matrix_->set_value(
            ::genesis::hostProjectionPlaceholder(aspectRatio(width_, height_)));
        camera_defaults_set_ = true;
    }
    reloadSceneIfNeeded();
    return true;
} catch (const std::exception& ex) {
    host().log_error(std::format("updating GENESIS stream settings failed: {}", ex.what()));
    return false;
}

void Input::ensureSession() {
    if (session_) {
        return;
    }

    ::genesis::OffscreenRendererConfig config{};
    config.adapter_luid = adapter_luid_;
    config.width = width_;
    config.height = height_;
    config.enable_validation = false;

    session_ = std::make_unique<::genesis::GenesisSession>(config);
    session_adapter_luid_ = adapter_luid_;
}

std::vector<std::string> Input::scanShows() const {
    return ::genesis::scanRuntimeShowResources(module_dir_, installed_scene_dirs_);
}

void Input::refreshShowSelector() {
    const std::vector<std::string> scanned = scanShows();
    const std::int32_t previous_index = show_select_ ? show_select_->value() : 0;
    const std::string previous_resource = show_paths_.empty() ? "demo" : selectedShowPath();

    show_paths_ = scanned;
    const std::int32_t restored_index =
        findSelectorIndex(show_paths_, previous_resource, previous_index);
    setShowEnumOptions(show_select_, show_paths_, restored_index);
}

void Input::refreshParameterCatalog() {
    // Pick up added/removed shows, without walking the folders every frame.
    const auto now = std::chrono::steady_clock::now();
    if (now < next_show_scan_) {
        return;
    }
    next_show_scan_ = now + std::chrono::seconds(1);
    if (scanShows() == show_paths_) {
        return;
    }
    refreshShowSelector();
}

std::string Input::selectedShowPath() const {
    if (show_paths_.empty()) {
        return "demo";
    }
    const std::int32_t index = show_select_ ? show_select_->value() : 0;
    const std::int32_t clamped =
        std::clamp(index, std::int32_t{0}, static_cast<std::int32_t>(show_paths_.size() - 1));
    return show_paths_[static_cast<std::size_t>(clamped)];
}

std::string Input::requestedScene() const {
    if (scene_path_) {
        if (std::string path = ::genesis::normalizeScenePath(scene_path_->value()); !path.empty()) {
            return path;
        }
    }
    return selectedShowPath();
}

void Input::applyLoadedPixeraConfig() {
    if (!session_) {
        return;
    }

    // The clip owns Use Scene Camera: writing it here would fight the value stored in the
    // host project. The package's use_scene_camera is not consulted either: the PIXERA camera
    // drives the view unless the operator opts out on the clip.
    const bool has_camera = session_->sceneRuntime().scene().ensureActiveOutputCamera();
    camera_source_ = CameraSource::Unknown;
    host().log_info(std::format("GENESIS use_scene_camera={} (scene camera {})",
                                use_scene_camera_ && use_scene_camera_->value() ? "on" : "off",
                                has_camera ? "yes" : "none"));

    const std::optional<::genesis::GnsPixeraConfig>& pixera = session_->pixeraConfig();
    if (!pixera.has_value()) {
        return;
    }

    if (!pixera->bindings.target_node.empty()) {
        host().log_info(std::format("GENESIS target_node (deferred expose): {}",
                                    pixera->bindings.target_node));
    }
    if (!pixera->bindings.light_node.empty()) {
        host().log_info(std::format("GENESIS light_node (deferred expose): {}",
                                    pixera->bindings.light_node));
    }
}

void Input::applyLoadedSceneOscSettings() {
    if (!session_) {
        return;
    }

    const std::optional<::genesis::SceneOscSettings>& scene_osc =
        session_->sceneRuntime().oscSettings();
    if (!scene_osc.has_value()) {
        return;
    }

    ::genesis::OscProtocol& osc = ::genesis::sharedOscProtocol();
    std::string error;
    if (!osc.applySceneOscSettings(*scene_osc, &error)) {
        host().log_error(std::format("GENESIS scene OSC listen failed ({}:{}): {}",
                                     scene_osc->bind_ip, scene_osc->port, error));
        return;
    }
    host().log_info(std::format("GENESIS scene OSC {}:{} (listening={})", scene_osc->bind_ip,
                                scene_osc->port, scene_osc->listening ? "yes" : "no"));
}

void Input::reloadSceneIfNeeded() {
    if (!session_) {
        return;
    }

    const std::string resource = requestedScene();
    if (resource == loaded_scene_resource_) {
        failed_scene_resource_.clear();
        return;
    }
    if (resource == failed_scene_resource_) {
        return;
    }

    const std::optional<ResolvedSceneResource> resolved =
        resolveSceneResource(host(), resource, module_dir_);
    if (!resolved || !session_->tryLoadResolved(toGenesisRuntimeResource(*resolved))) {
        failed_scene_resource_ = resource;
        host().log_error(std::format(
            "GENESIS failed to load scene '{}': {}. Keeping the current scene; fix the path or "
            "toggle Reload Scene to retry.",
            resource, resolved ? session_->lastLoadError() : "file not found"));
        return;
    }

    loaded_scene_resource_ = resource;
    failed_scene_resource_.clear();
    applyLoadedPixeraConfig();
    applyLoadedSceneOscSettings();
    applyLoadedSceneRoomTracking();
    // Fresh per-stream cursors so dual-GPU consumers replay from the shared OSC hub.
    osc_particle_cursor_ = 0;
    osc_room_person_cursor_ = 0;
    host().log_info(std::format("GENESIS loaded show '{}'", resource));
}

void Input::applyLoadedSceneRoomTracking() {
    if (!session_) {
        return;
    }

    ::genesis::OscProtocol& osc = ::genesis::sharedOscProtocol();
    const std::optional<::genesis::SceneRoomTrackingSettings>& scene_rt =
        session_->sceneRuntime().roomTrackingSettings();
    if (!scene_rt.has_value()) {
        // No authored tracking block — leave people tracking off (no filename magic).
        ::genesis::OscRoomPersonSettings room = osc.roomPersonSettings();
        room.enabled = false;
        room.tuio_enabled = false;
        room.debug_draw_wall_ray = false;
        osc.setRoomPersonSettings(room);
        return;
    }

    ::genesis::OscRoomPersonSettings room = ::genesis::roomTrackingFromScene(*scene_rt);
    // Renderbridge: keep wall-ray math, skip editor line-trace overlay.
    room.debug_draw_wall_ray = false;
    osc.setRoomPersonSettings(room);

    ::genesis::OscParticleEmitSettings emit = osc.particleEmitSettings();
    emit.emitter_path = room.feet_emitter_path;
    emit.track_emitter_position = true;
    emit.burst_on_message = false;
    osc.setParticleEmitSettings(emit);

    host().log_info(std::format(
        "GENESIS scene room tracking (enabled={} tuio={} wall_ray={} plane={})",
        room.enabled ? "yes" : "no", room.tuio_enabled ? "yes" : "no",
        ::genesis::wallRayModeToString(room.wall_ray_mode), room.wall_plane_path));
}

void Input::publishTargetTexture() {
    if (!session_) {
        return;
    }

    const ::genesis::ExternalImageExport& export_info = session_->renderer().target().colorExport();
    const std::uint32_t w = session_->renderer().target().extent().width;
    const std::uint32_t h = session_->renderer().target().extent().height;

    TextureDesc desc{};
    desc.width = w;
    desc.height = h;
    desc.format = Format::R8G8B8A8_UNORM;
    desc.is_target = true;
    desc.share_handle = {
        kHandleType,
        reinterpret_cast<Handle>(export_info.win32_handle),
        0,
        export_info.memory_size,
        0,
        export_info.dedicated,
    };

    sampler_->set_texture(host().create_texture(desc));
}

ValueSet Input::get_state() noexcept {
    ValueSet state;
    const auto desc = sampler_->texture().desc();
    state.set(StateNames::resolution_x, desc.width);
    state.set(StateNames::resolution_y, desc.height);
    state.set(StateNames::format, get_format_name(desc.format));
    state.set(StateNames::scale_y, 1);
    return state;
}

string Input::get_property(string_view name) noexcept {
    if (name == PropertyNames::applies_alpha) {
        return string("true");
    }
    return {};
}

bool Input::update() noexcept try {
    if (!session_) {
        return false;
    }
    if (reload_scene_ && reload_scene_->value()) {
        loaded_scene_resource_.clear();
        failed_scene_resource_.clear();
        reload_scene_->set_value(false);
        host().log_info("GENESIS manual scene reload requested");
    }

    refreshParameterCatalog();
    reloadSceneIfNeeded();
    return true;
} catch (const std::exception& ex) {
    host().log_error(std::format("GENESIS update failed: {}", ex.what()));
    return false;
}

SyncDesc Input::before_render() noexcept {
    if (!session_) {
        return {};
    }
    return {
        SyncStrategy::BinarySemaphore,
        ShareHandle{
            kHandleType,
            reinterpret_cast<Handle>(session_->renderer().sync().hostFinishedHandle()),
        },
    };
}

RenderResult Input::render() noexcept try {
    if (!session_) {
        host().log_error("GENESIS render skipped: session is not initialized");
        return RenderResult::Failed;
    }
    // Shared OSC hub: one UDP listen per process, per-stream cursor for dual-GPU.
    ::genesis::OscProtocol& osc = ::genesis::sharedOscProtocol();
    if (osc.settings().listening || osc.isListening()) {
        osc_time_seconds_ = time_ ? time_->value() : osc_time_seconds_;
        osc.poll(osc_time_seconds_);
        osc.applyBindings(session_->sceneRuntime());
        osc.applyParticleEmits(session_->sceneRuntime(), osc_particle_cursor_);
        osc.applyRoomPerson(session_->sceneRuntime(), osc_room_person_cursor_);
    }

    if (show_perf_debug_) {
        session_->setShowPerfOnOutput(show_perf_debug_->value());
    }

    const double timeline_time = time_ ? time_->value() : osc_time_seconds_;
    const ::genesis::HostTimingInput timing =
        ::genesis::hostTimingFromPixeraTimeline(timeline_time);
    const ::genesis::GenesisFrameTime frame_time = session_->advanceProductionTime(timing);
    session_->tickFrame(frame_time);
    renderWithActiveCamera(frame_time);
    return RenderResult::Succeeded;
} catch (const std::exception& ex) {
    host().log_error(std::format("GENESIS render failed: {}", ex.what()));
    return RenderResult::Failed;
}

void Input::renderWithActiveCamera(const ::genesis::GenesisFrameTime& frame_time) {
    const double aspect = aspectRatio(width_, height_);
    const glm::dmat4 host_view = view_matrix_->value();
    const glm::dmat4 host_projection = projection_matrix_->value();
    const std::optional<::genesis::HostCamera> host_camera =
        ::genesis::resolveHostCamera(host_view, host_projection, aspect);

    // Until PIXERA supplies a camera, the scene's own framing beats an arbitrary viewpoint.
    const bool use_scene_camera = use_scene_camera_->value() || !host_camera;
    const CameraSource source = use_scene_camera_->value() ? CameraSource::Scene
                                : host_camera              ? CameraSource::Host
                                                           : CameraSource::WaitingForHost;
    if (source != camera_source_) {
        camera_source_ = source;
        host().log_info(std::format(
            "GENESIS camera: {} (host view [{}], host projection [{}])",
            source == CameraSource::Scene  ? "scene camera, Use Scene Camera is on"
            : source == CameraSource::Host ? "PIXERA camera"
                                           : "scene camera, PIXERA has not supplied a camera",
            formatMatrix(host_view), formatMatrix(host_projection)));
    }

    const ::genesis::HostCamera camera =
        host_camera.value_or(::genesis::fallbackHostCamera(aspect));
    session_->render(camera.view, camera.projection, frame_time, use_scene_camera);
}

SyncDesc Input::after_render() noexcept {
    if (!session_) {
        return {};
    }
    return {
        SyncStrategy::BinarySemaphore,
        ShareHandle{
            kHandleType,
            reinterpret_cast<Handle>(session_->renderer().sync().renderFinishedHandle()),
        },
    };
}

} // namespace rxext::genesis_ext
