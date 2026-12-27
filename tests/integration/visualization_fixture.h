#pragma once
#include <array>
#include <cstdint>
#include <elf3d/elf3d.h>
#include <memory>
#include <span>
#include <vector>

namespace elf3d::test::visualization {
struct Fixture {
    std::unique_ptr<Scene> scene;
    std::unique_ptr<Viewport> viewport;
    EntityId camera;
    EntityId object;
    std::array<PrimitiveId, 2> primitives;
    std::uint64_t document_revision = 0;
};
using Pixels = std::vector<std::uint8_t>;
[[nodiscard]] PrimitiveData quad(float depth, float size, bool uv);
[[nodiscard]] Result<Fixture> make_fixture(Engine& engine, bool reverse_rear = false);
[[nodiscard]] Result<Fixture> make_procedural_fixture(Engine& engine, bool with_uv = true);
struct ColorFixtureOptions {
    AlphaMode alpha = AlphaMode::opaque;
    TextureMapping mapping;
    bool authored_unlit = false;
    bool authored_tangents = true;
    Float3 geometry_normal{0, 0, 1};
    bool reversed = false;
    bool double_sided = false;
    bool baked = false;
    bool pbr_swatches = false;
};
namespace baked_probe {
inline constexpr Float3 matte{}, dielectric{-.65F, .65F, 0}, high_ior{.65F, .65F, 0};
inline constexpr Float3 polished{-.65F, 0, 0}, rough{.65F, 0, 0}, coat{0, .65F, 0};
inline constexpr Float3 glass{0, -.65F, 0}, emission{-.65F, -.65F, 0}, plain{.18F, 0, .035F};
} // namespace baked_probe
[[nodiscard]] Result<Fixture> make_color_fixture(Engine& engine, ColorFixtureOptions options = {});
struct UvFixtureOptions {
    unsigned uv_mask = 3;
    bool zero = false;
    TextureMapping mapping;
    bool second_material = false;
};
[[nodiscard]] Result<Fixture> make_uv_fixture(Engine& engine, UvFixtureOptions options = {});
[[nodiscard]] Result<Pixels> pixels(Fixture& fixture);
[[nodiscard]] Result<std::array<std::uint8_t, 4>>
sample(Fixture& fixture, std::span<const std::uint8_t> image, Float3 world);
[[nodiscard]] Float4x4 orbit_matrix(float radians);
} // namespace elf3d::test::visualization
