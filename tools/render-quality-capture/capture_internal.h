#pragma once

#include <array>
#include <elf3d/app/application.h>
#include <elf3d/elf3d.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace elf3d::capture_tool {

inline constexpr std::string_view procedural_model = "procedural-material";

enum class CameraMode { authored_first, authored_opposite, fit_front, fit_back, matrix };

struct Options final {
    std::filesystem::path model;
    elf3d::Extent2D extent;
    CameraMode camera_mode = CameraMode::authored_first;
    std::string camera_name;
    std::optional<elf3d::Float4x4> camera_matrix;
    std::optional<float> vertical_fov;
    std::optional<float> near_plane;
    std::optional<float> far_plane;
    Color4 background{213.0F / 255.0F, 227.0F / 255.0F, 240.0F / 255.0F, 1.0F};
    std::filesystem::path output;
    std::filesystem::path metadata;
    elf3d::RenderShadingMode shading = elf3d::RenderShadingMode::standard;
    elf3d::RenderStyleOptions style;
    elf3d::BasicLighting lighting;
    elf3d::EnvironmentLighting environment;
    EnvironmentPreset environment_preset = default_environment_preset;
    elf3d::DisplayTransform display;
    bool validate_material = false;
    bool verify_selection = false;
};

struct CaptureScene final {
    std::unique_ptr<elf3d::Scene> scene;
    std::unique_ptr<elf3d::Viewport> viewport;
    elf3d::EntityId camera;
    elf3d::PerspectiveCameraDescription projection;
    elf3d::Float4x4 camera_matrix;
    std::string model_alias;
    std::string model_hash;
};

[[nodiscard]] std::string path_to_utf8(const std::filesystem::path& path);
[[nodiscard]] std::string_view lightmap_mode_name(LightmapMode mode) noexcept;
[[nodiscard]] std::optional<Options> parse_options(int count, char** values);
void print_usage();
[[nodiscard]] elf3d::Float4x4
fitted_camera_matrix(const elf3d::Bounds3& bounds, elf3d::Extent2D extent,
                     const elf3d::PerspectiveCameraDescription& projection, bool opposite) noexcept;
struct MaterialCaptureImages final {
    std::array<std::vector<unsigned char>, 4> frames;
};

[[nodiscard]] elf3d::Result<void> validate_material_capture(const Options& options,
                                                            const MaterialCaptureImages& images);

} // namespace elf3d::capture_tool
