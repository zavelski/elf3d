#include "visualization_fixture.h"
#include <algorithm>
#include <cmath>

namespace elf3d::test {
namespace {
using namespace visualization;
Error failure(const char* text)
{
    return {ErrorCode::invalid_argument, text};
}
Result<void> foreground_pick(Fixture& fixture)
{
    const auto picked = fixture.viewport->pick(*fixture.scene, fixture.camera, {64, 64});
    if (!picked || !picked.value())
        return failure("Wireframe lost foreground picking");
    if (picked.value()->primitive_index != 0 || std::abs(picked.value()->world_position.z) > 1e-5F)
        return failure("Wireframe selected hidden rear topology");
    return {};
}
Result<void> hidden_rear(Fixture& fixture)
{
    const auto both = pixels(fixture);
    const std::array rear{PrimitiveInstance{fixture.object, fixture.primitives[1]}};
    if (!fixture.viewport->set_primitive_local_visibility(*fixture.scene, rear, false))
        return failure("Cannot hide rear fixture");
    const auto front = pixels(fixture);
    if (!fixture.viewport->set_primitive_local_visibility(*fixture.scene, rear, true))
        return failure("Cannot restore rear fixture");
    if (!both || !front || both.value() != front.value())
        return failure("Occluded Wireframe leaked rear edges");
    return {};
}
Result<void> background_match(Fixture& fixture, Color4 background)
{
    fixture.viewport->set_clear_color(background);
    for (const auto transform : {DisplayTransform{0, ToneMappingMode::none},
                                 DisplayTransform{1, ToneMappingMode::standard},
                                 DisplayTransform{-.5F, ToneMappingMode::pbr_neutral}}) {
        fixture.viewport->set_display_transform(transform);
        const auto image = pixels(fixture);
        if (!image)
            return image.error();
        const auto face = sample(fixture, image.value(), {.4F, -.3F, 0});
        if (!face || !std::equal(face.value().begin(), face.value().end(), image.value().begin()))
            return failure("Wireframe occluder differs from the resolved background");
    }
    return {};
}
Result<void> selected_edges(Fixture& fixture)
{
    fixture.viewport->set_display_transform({0, ToneMappingMode::none});
    const auto before = pixels(fixture);
    if (!before)
        return before.error();
    const std::array roots{fixture.object};
    if (!fixture.viewport->set_selected_entities(*fixture.scene, roots))
        return failure("Cannot select wire roots");
    ViewportRenderOptions options;
    options.shading_mode = RenderShadingMode::wireframe;
    options.style = fixture.viewport->render_style();
    options.entity_selection_highlight = SelectionHighlight{{1, 0, 0, 1}, 1};
    if (!fixture.viewport->render(*fixture.scene, fixture.camera, options))
        return failure("Cannot render selected edges");
    Pixels after(before.value().size());
    if (!fixture.viewport->read_color_pixels(after))
        return failure("Cannot read selected wire pixels");
    const auto face_before = sample(fixture, before.value(), {.4F, -.3F, 0});
    const auto face_after = sample(fixture, after, {.4F, -.3F, 0});
    const auto edge = sample(fixture, after, {.15F, .15F, 0});
    if (!face_before || !face_after || !edge)
        return failure("Cannot sample selected wireframe");
    if (face_before.value() != face_after.value() || edge.value()[0] <= edge.value()[2] + 30)
        return failure("Wireframe selection filled the occluder or failed to emphasize edges");
    return foreground_pick(fixture);
}
Result<void> masks_and_motion(Fixture& fixture)
{
    for (const float angle : {-.3F, 0.F, .3F}) {
        if (!fixture.scene->set_local_matrix(fixture.camera, orbit_matrix(angle)))
            return failure("Cannot orbit wireframe");
        if (const auto hidden = hidden_rear(fixture); !hidden)
            return hidden.error();
    }
    if (!fixture.scene->set_local_matrix(fixture.camera, orbit_matrix(0)))
        return failure("Cannot restore wire camera");
    const auto original = pixels(fixture);
    const std::array front{PrimitiveInstance{fixture.object, fixture.primitives[0]}};
    if (!fixture.viewport->isolate_primitives(*fixture.scene, front))
        return failure("Cannot isolate foreground");
    const auto isolated = pixels(fixture);
    fixture.viewport->clear_isolation();
    if (!original || !isolated || original.value() != isolated.value())
        return failure("Wireframe isolation changed already-occluded pixels");
    const SectionPlane section{{0, 0, 0}, {1, 0, 0}, PlaneHalfSpace::positive, true};
    if (!fixture.viewport->set_section_plane(section))
        return failure("Cannot clip wireframe");
    auto clipped = hidden_rear(fixture);
    fixture.viewport->clear_clipping();
    return clipped;
}
Result<void> transparent_edge_color(Fixture& fixture)
{
    const auto original = fixture.viewport->render_style();
    auto transparent = original;
    transparent.wireframe.color.alpha = 0;
    if (!fixture.viewport->set_render_style(transparent))
        return failure("Cannot set transparent edge color");
    const auto image = pixels(fixture);
    if (!image)
        return image.error();
    for (std::size_t offset = 0; offset < image.value().size(); offset += 4)
        if (!std::equal(image.value().begin() + offset, image.value().begin() + offset + 4,
                        image.value().begin()))
            return failure("Edge color alpha is not applied independently of edge opacity");
    return fixture.viewport->set_render_style(original);
}
Result<void> wireframe_cases(Fixture& fixture)
{
    if (const auto dark = background_match(fixture, {.03F, .04F, .05F, 1}); !dark)
        return dark.error();
    if (const auto light = background_match(fixture, {.8F, .85F, .9F, 1}); !light)
        return light.error();
    if (const auto alpha = transparent_edge_color(fixture); !alpha)
        return alpha.error();
    if (const auto selected = selected_edges(fixture); !selected)
        return selected.error();
    return masks_and_motion(fixture);
}
Result<void> restore_pbr(Fixture& fixture, const Pixels& reference)
{
    fixture.viewport->set_clear_color({.03F, .04F, .05F, 1});
    fixture.viewport->set_display_transform({});
    fixture.viewport->set_render_shading_mode(RenderShadingMode::standard);
    const auto returned = pixels(fixture);
    if (!returned || returned.value() != reference)
        return failure("Returning from Wireframe changed PBR pixels");
    return {};
}
} // namespace
Result<void> verify_occluded_wireframe(Engine& engine) noexcept
{
    auto created = make_fixture(engine);
    if (!created)
        return created.error();
    auto& fixture = created.value();
    if (!fixture.scene->set_local_matrix(fixture.camera, orbit_matrix(0)))
        return failure("Cannot set wire camera");
    const auto pbr = pixels(fixture);
    if (!pbr)
        return pbr.error();
    const auto residency = fixture.viewport->render_statistics().estimated_resident_geometry_bytes;
    fixture.viewport->set_render_shading_mode(RenderShadingMode::wireframe);
    if (const auto checked = wireframe_cases(fixture); !checked)
        return checked.error();
    // Visibility helpers restore masks after their final capture; submit that restored state.
    if (const auto restored = pixels(fixture); !restored)
        return restored.error();
    const auto& stats = fixture.viewport->render_statistics();
    if (stats.gpu_buffer_uploads || stats.estimated_resident_geometry_bytes != residency ||
        stats.draw_calls != 2)
        return failure(
            "Wireframe duplicated geometry, uploaded it again, or added a visible-line pass");
    return restore_pbr(fixture, pbr.value());
}
} // namespace elf3d::test
