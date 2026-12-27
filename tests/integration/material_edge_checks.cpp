#include "visualization_fixture.h"
#include <algorithm>
#include <cmath>
namespace elf3d::test {
namespace {
using namespace visualization;
Error failure(const char* message)
{
    return {ErrorCode::invalid_argument, message};
}
Result<Pixels> edge_pixels(Fixture& fixture, bool enabled, float opacity = 1)
{
    auto style = fixture.viewport->render_style();
    style.wireframe.enabled = enabled;
    style.wireframe.opacity = opacity;
    style.wireframe.color = {0, 1, 1, 1};
    if (!fixture.viewport->set_render_style(style))
        return failure("Cannot configure material edges");
    return pixels(fixture);
}
bool near_pixels(const Pixels& first, const Pixels& second)
{
    if (first.size() != second.size())
        return false;
    for (std::size_t i = 0; i < first.size(); ++i)
        if (std::abs(int(first[i]) - int(second[i])) > 2)
            return false;
    return true;
}
Result<void> overlay_counters(const RenderStatistics& statistics, const RenderStatistics& after)
{
    if (after.transmission_scene_copies != statistics.transmission_scene_copies ||
        after.draw_calls != statistics.draw_calls || after.gpu_buffer_uploads ||
        after.estimated_resident_geometry_bytes != statistics.estimated_resident_geometry_bytes)
        return failure("Material overlay changed optical work or geometry ownership");
    return {};
}
Result<void> overlay_mode(Fixture& fixture, RenderShadingMode mode, bool visible)
{
    fixture.viewport->set_render_shading_mode(mode);
    const auto base = edge_pixels(fixture, false);
    if (!base)
        return base.error();
    const auto statistics = fixture.viewport->render_statistics();
    const auto zero = edge_pixels(fixture, true, 0);
    if (!zero || !near_pixels(base.value(), zero.value()))
        return failure("Zero-opacity edge family changed authored material pixels");
    const auto overlay = edge_pixels(fixture, true);
    if (!overlay)
        return overlay.error();
    if (visible && base.value() == overlay.value())
        return failure("Material edges did not render");
    const auto& after = fixture.viewport->render_statistics();
    if (const auto counts = overlay_counters(statistics, after); !counts)
        return counts.error();
    const auto returned = edge_pixels(fixture, false);
    if (!returned || returned.value() != base.value())
        return failure("Edge toggle changed the ordinary material path");
    return {};
}
Result<void> alpha_modes(Engine& engine)
{
    for (auto alpha : {AlphaMode::opaque, AlphaMode::mask, AlphaMode::blend}) {
        auto created = make_color_fixture(engine, {alpha});
        if (!created)
            return created.error();
        for (auto mode :
             {RenderShadingMode::standard, RenderShadingMode::textured, RenderShadingMode::unlit})
            if (const auto checked = overlay_mode(created.value(), mode, alpha != AlphaMode::mask);
                !checked)
                return checked.error();
    }
    return {};
}
Result<void> diagnostic_pixels(Fixture& fixture, const Pixels& base, const Pixels& highlighted)
{
    const auto face_before = sample(fixture, base, {.4F, -.3F, 0});
    const auto face_after = sample(fixture, highlighted, {.4F, -.3F, 0});
    if (!face_before || !face_after || face_before.value() != face_after.value())
        return failure("Selected edges recolored diagnostic face values");
    if (base == highlighted)
        return failure("Diagnostic selection has no edge feedback");
    return {};
}
Result<void> diagnostic_mode(Fixture& fixture, RenderShadingMode mode)
{
    fixture.viewport->set_render_shading_mode(mode);
    fixture.viewport->clear_selection();
    const auto base = pixels(fixture);
    if (!base)
        return base.error();
    const std::array selected{fixture.object};
    if (!fixture.viewport->set_selected_entities(*fixture.scene, selected))
        return failure("Cannot select diagnostic geometry");
    ViewportRenderOptions options;
    options.shading_mode = mode;
    options.entity_selection_highlight = SelectionHighlight{{1, 1, 0, 1}, .7F};
    if (!fixture.viewport->render(*fixture.scene, fixture.camera, options))
        return failure("Cannot render diagnostic selected edges");
    Pixels highlighted(base.value().size());
    if (!fixture.viewport->read_color_pixels(highlighted))
        return failure("Cannot read diagnostic feedback");
    if (const auto checked = diagnostic_pixels(fixture, base.value(), highlighted); !checked)
        return checked.error();
    fixture.viewport->clear_selection();
    if (!fixture.viewport->render(*fixture.scene, fixture.camera, options))
        return failure("Cannot clear diagnostic edge feedback");
    if (!fixture.viewport->read_color_pixels(highlighted) || highlighted != base.value())
        return failure("Cleared diagnostic selection left edges on unselected geometry");
    return {};
}
Result<void> diagnostic_selection(Engine& engine)
{
    auto created = make_procedural_fixture(engine);
    if (!created)
        return created.error();
    created.value().viewport->set_display_transform({0, ToneMappingMode::none});
    for (auto mode : {RenderShadingMode::normals, RenderShadingMode::face_orientation,
                      RenderShadingMode::uv_checker})
        if (const auto checked = diagnostic_mode(created.value(), mode); !checked)
            return checked.error();
    return {};
}
} // namespace
Result<void> verify_material_edges(Engine& engine) noexcept
{
    if (const auto alpha = alpha_modes(engine); !alpha)
        return alpha.error();
    auto extended = make_fixture(engine);
    if (!extended)
        return extended.error();
    if (const auto checked = overlay_mode(extended.value(), RenderShadingMode::standard, true);
        !checked)
        return checked.error();
    return diagnostic_selection(engine);
}
} // namespace elf3d::test
