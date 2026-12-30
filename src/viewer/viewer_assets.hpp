#pragma once

#include <elf3d/elf3d.h>
#include <elf3d/imgui/texture.h>

#include <imgui.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "viewer_scene_session.hpp"

namespace elf3d::viewer {

struct DecodedImage {
    std::vector<unsigned char> rgba;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

class ToolbarTexture final {
  public:
    ToolbarTexture() noexcept = default;
    ~ToolbarTexture();
    ToolbarTexture(const ToolbarTexture&) = delete;
    ToolbarTexture& operator=(const ToolbarTexture&) = delete;
    ToolbarTexture(ToolbarTexture&& other) noexcept;
    ToolbarTexture& operator=(ToolbarTexture&& other) noexcept;
    [[nodiscard]] bool upload(const DecodedImage& image) noexcept;
    void reset() noexcept;
    [[nodiscard]] bool is_valid() const noexcept;
    [[nodiscard]] ImTextureRef texture_ref() const noexcept;

  private:
    std::unique_ptr<imgui::UiTexture> texture_;
};

enum class ToolbarIcon : std::size_t {
    open,
    save_as,
    fit_view,
    reset_camera,
    select,
    select_gray,
    measure,
    measure_gray,
    view_pbr,
    view_pbr_gray,
    view_textured,
    view_textured_gray,
    view_unlit,
    view_unlit_gray,
    view_wireframe,
    view_wireframe_gray,
    view_solid,
    view_solid_gray,
    view_normals,
    view_normals_gray,
    view_orientation,
    view_orientation_gray,
    view_checker,
    view_checker_gray,
    hide_selected,
    show_selected,
    isolate_selected,
    show_all,
    reset_layout,
    count,
};

struct ToolbarIcons {
    std::array<ToolbarTexture, static_cast<std::size_t>(ToolbarIcon::count)> textures;
    [[nodiscard]] const ToolbarTexture& texture(ToolbarIcon icon) const noexcept
    {
        return textures[static_cast<std::size_t>(icon)];
    }
};

[[nodiscard]] std::optional<std::string>
initial_viewer_model_path(int argument_count, char** arguments, bool smoke_mode);
[[nodiscard]] std::filesystem::path viewer_asset_root(int argument_count, char** arguments);
[[nodiscard]] ToolbarIcons load_toolbar_icons(const std::filesystem::path& asset_root);
[[nodiscard]] Result<SceneSession> create_empty_scene(Engine& engine);
[[nodiscard]] Result<EntityId> create_viewer_camera(Scene& scene);
[[nodiscard]] Result<SceneSession>
load_model_scene(Engine& engine, const std::filesystem::path& path, ModelLoadOptions options = {});

} // namespace elf3d::viewer
