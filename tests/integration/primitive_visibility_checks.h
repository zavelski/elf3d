#pragma once

#include <elf3d/core/result.h>

namespace elf3d {
class Engine;
namespace test {
[[nodiscard]] Result<void> verify_primitive_visibility_contract(Engine& engine) noexcept;
[[nodiscard]] Result<void> verify_material_edges(Engine& engine) noexcept;
[[nodiscard]] Result<void> verify_edge_density(Engine& engine) noexcept;
[[nodiscard]] Result<void> verify_hidden_edges(Engine& engine) noexcept;
[[nodiscard]] Result<void> verify_occluded_wireframe(Engine& engine) noexcept;
[[nodiscard]] Result<void> verify_triangle_edges(Engine& engine) noexcept;
[[nodiscard]] Result<void> verify_solid_visualization(Engine& engine) noexcept;
[[nodiscard]] Result<void> verify_orientation_visualization(Engine& engine) noexcept;
[[nodiscard]] Result<void> verify_uv_visualization(Engine& engine) noexcept;
[[nodiscard]] Result<void> verify_normal_visualization(Engine& engine) noexcept;
[[nodiscard]] Result<void> verify_unlit_visualization(Engine& engine) noexcept;
[[nodiscard]] Result<void> verify_textured_visualization(Engine& engine) noexcept;
} // namespace test
} // namespace elf3d
