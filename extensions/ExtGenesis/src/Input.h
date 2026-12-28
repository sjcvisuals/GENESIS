#pragma once

#include "ActorBindings.h"
#include "runtime/GenesisSession.hpp"
#include "ResourceLoader.h"
#include "rxext_client.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <glm/mat4x4.hpp>

namespace rxext::genesis_ext {

using ParameterMatrix4 = ParameterT<glm::dmat4, ParameterType::Matrix4>;

class Input : public rxext::InputStream {
    friend class ActorBindings;

public:
    Input(std::uint64_t adapter_luid, ValueSet settings);
    ~Input() override;

    bool initialize() noexcept override;
    bool update_settings(ValueSet settings) noexcept override;
    ValueSet get_state() noexcept override;
    string get_property(string_view name) noexcept override;
    bool update() noexcept override;
    SyncDesc before_render() noexcept override;
    RenderResult render() noexcept override;
    SyncDesc after_render() noexcept override;

private:
    enum class CameraSource { Unknown, Host, Scene, WaitingForHost };

    void publishTargetTexture();
    void ensureSession();
    void refreshShowSelector();
    void refreshParameterCatalog();
    void applyLoadedPixeraConfig();
    void applyLoadedSceneOscSettings();
    void applyLoadedSceneRoomTracking();
    void reloadSceneIfNeeded();
    void renderWithActiveCamera(const ::genesis::GenesisFrameTime& frame_time);
    std::string selectedShowPath() const;
    // Scene Path when set, otherwise the Scene dropdown entry.
    std::string requestedScene() const;
    std::vector<std::string> scanShows() const;

    std::uint64_t adapter_luid_ = 0;
    std::uint64_t session_adapter_luid_ = 0;
    ValueSet settings_;
    ParameterTexture* sampler_ = nullptr;
    ParameterValue* time_ = nullptr;
    ParameterMatrix4* view_matrix_ = nullptr;
    ParameterMatrix4* projection_matrix_ = nullptr;
    ParameterInt* show_select_ = nullptr;
    ParameterString* scene_path_ = nullptr;
    ParameterBool* use_scene_camera_ = nullptr;
    ParameterBool* reload_scene_ = nullptr;
    ParameterBool* show_perf_debug_ = nullptr;
    ActorBindings actor_bindings_;
    std::filesystem::path module_dir_;
    std::vector<std::filesystem::path> installed_scene_dirs_;
    std::chrono::steady_clock::time_point next_show_scan_{};
    std::vector<std::string> show_paths_;
    std::string loaded_scene_resource_;
    // Last scene that failed; not retried until the request changes or Reload Scene is used.
    std::string failed_scene_resource_;
    std::unique_ptr<::genesis::GenesisSession> session_;
    std::uint32_t width_ = 1920;
    std::uint32_t height_ = 1080;
    std::uint64_t osc_particle_cursor_ = 0;
    std::uint64_t osc_room_person_cursor_ = 0;
    double osc_time_seconds_ = 0.0;
    bool camera_defaults_set_ = false;
    CameraSource camera_source_ = CameraSource::Unknown;
};

} // namespace rxext::genesis_ext
