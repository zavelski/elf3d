#include "visualization_fixture.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace elf3d::test {
namespace {
using namespace visualization;
Error failure(const char* message)
{
    return {ErrorCode::invalid_argument, message};
}
Result<std::array<std::uint8_t, 4>> center(Fixture& fixture)
{
    const auto image = pixels(fixture);
    if (!image)
        return image.error();
    return sample(fixture, image.value(), {0, 0, 0});
}
bool near(std::uint8_t actual, int expected)
{
    return std::abs(static_cast<int>(actual) - expected) <= 2;
}
Result<void> colors(Fixture& fixture)
{
    fixture.viewport->set_render_shading_mode(RenderShadingMode::unlit);
    const auto initial = center(fixture);
    if (!initial || !near(initial.value()[0], 170))
        return failure("Unlit failed neutral base-factor/texture/vertex composition");
    fixture.viewport->set_basic_lighting({{1, 0, 0}, {0, 1, 0, 1}, 0, 10});
    fixture.viewport->set_environment_lighting({8, 2});
    const auto relit = center(fixture);
    if (!relit || relit.value() != initial.value())
        return failure("Unlit responded to illumination");
    auto style = fixture.viewport->render_style();
    style.material = {false, false, true}; // Normal mapping has no effect in Unlit.
    if (!fixture.viewport->set_render_style(style))
        return failure("Unlit style rejected");
    const auto factor = center(fixture);
    if (!factor || !near(factor.value()[0], 231) || !near(factor.value()[1], 170) ||
        !near(factor.value()[2], 124))
        return failure("Unlit material toggles lost the factor");
    return {};
}
Result<void> restoration(Engine& engine, bool authored_unlit)
{
    auto made = make_color_fixture(engine, {AlphaMode::opaque, {}, authored_unlit});
    if (!made)
        return made.error();
    auto& fixture = made.value();
    const auto before = pixels(fixture);
    if (!before)
        return before.error();
    const auto lighting = fixture.viewport->basic_lighting();
    const auto environment = fixture.viewport->environment_lighting();
    if (const auto checked = colors(fixture); !checked)
        return checked.error();
    if (fixture.viewport->render_statistics().gpu_buffer_uploads)
        return failure("Unlit mode switching uploaded geometry");
    fixture.viewport->set_basic_lighting(lighting);
    fixture.viewport->set_environment_lighting(environment);
    fixture.viewport->set_render_shading_mode(RenderShadingMode::standard);
    const auto restored = pixels(fixture);
    if (!restored || before.value() != restored.value() ||
        fixture.scene->document()->revision() != fixture.document_revision)
        return failure("Unlit changed PBR, authored-unlit appearance or Document");
    return {};
}
Result<void> alpha(Engine& engine, AlphaMode mode)
{
    auto made = make_color_fixture(engine, {mode});
    if (!made)
        return made.error();
    auto& fixture = made.value();
    fixture.viewport->set_render_shading_mode(RenderShadingMode::unlit);
    const auto value = center(fixture);
    const int expected = mode == AlphaMode::mask ? 0 : 97;
    if (!value || !near(value.value()[0], expected) ||
        fixture.viewport->render_statistics().transmission_scene_copies)
        return failure("Unlit lost authored alpha or performed transmission work");
    return {};
}

Result<void> fixed_background_blend(Engine& engine)
{
    auto made = make_color_fixture(engine, {AlphaMode::blend});
    if (!made)
        return made.error();
    auto& fixture = made.value();
    fixture.viewport->set_render_shading_mode(RenderShadingMode::unlit);
    fixture.viewport->set_clear_color({1, 1, 1, 1});
    fixture.viewport->set_display_transform(
        {0, ToneMappingMode::standard, BackgroundDisplayMode::fixed});
    const auto value = center(fixture);
    // Linear red .4, opacity .75 * (128/255) * .8, Standard foreground
    // transfer, then compositing over display-linear white and one sRGB encode.
    if (!value || !near(value.value()[0], 232) || !near(value.value()[1], 218) ||
        !near(value.value()[2], 218) || value.value()[3] != 255)
        return failure("Fixed background lost BLEND coverage or introduced a gray halo");
    return {};
}

bool matches_baked_red(const std::array<std::uint8_t, 4>& pixel)
{
    // Linear red .8 * .5 * 64 / 65535 * 1600 / pi, encoded once into sRGB.
    return near(pixel[0], 123) && pixel[1] == 0 && pixel[2] == 0;
}

Result<void> prepare_mixed_scene(Engine& engine, Fixture& fixture, std::uint64_t mapped = 1)
{
    if (fixture.scene->statistics().lightmapped_primitives != mapped)
        return failure("Missing UV1 was counted as a lightmapped surface");
    GraphicsPreparationBudget budget;
    budget.work_units = 1;
    budget.driver_calls = 32;
    for (unsigned unit = 0; unit < 10000; ++unit) {
        const auto report = engine.advance_scene_graphics(*fixture.scene, budget);
        if (!report)
            return report.error();
        const auto& status = report.value().status;
        if (status.state != GraphicsPreparationState::ready)
            continue;
        if (status.completed_primitives != mapped + 1)
            return failure("Preparing both material variants changed the primitive count");
        // P95 is full red. log2(pi / (0.2126 * 1600)) rounded to one decimal.
        const auto exposure = status.suggested_lightmap_exposure_ev;
        if (!exposure || std::abs(*exposure + 6.8F) > .01F)
            return failure("Baked exposure did not use linear RGB16 luminance and authored scale");
        return {};
    }
    return failure("Mixed lightmap preparation did not finish");
}

bool prepared_draw(Fixture& fixture)
{
    const auto stats = fixture.viewport->render_statistics();
    return !stats.gpu_texture_uploads && !stats.gpu_buffer_uploads && !stats.draw_packet_rebuilds;
}

Result<void> lightmap_modes(Fixture& fixture)
{
    auto lighting = fixture.viewport->environment_lighting();
    lighting.lightmap_mode = LightmapMode::lightmap_only;
    fixture.viewport->set_environment_lighting(lighting);
    const auto white = center(fixture);
    if (!white || !near(white.value()[0], 187) || !prepared_draw(fixture))
        return failure("Lightmap inspection did not use a white diffuse surface");
    lighting.lightmap_mode = LightmapMode::realtime;
    fixture.viewport->set_environment_lighting(lighting);
    const auto realtime = center(fixture);
    if (!realtime || !near(realtime.value()[0], 170) || !prepared_draw(fixture))
        return failure("Realtime did not restore ambient lighting from cache");
    lighting.lightmap_mode = LightmapMode::automatic;
    fixture.viewport->set_environment_lighting(lighting);
    const auto restored = center(fixture);
    if (!restored || !matches_baked_red(restored.value()) || !prepared_draw(fixture))
        return failure("Auto did not restore the baked UV1 binding from cache");
    return {};
}

Result<void> mixed_lightmap_exposure(Fixture& fixture)
{
    auto lighting = fixture.viewport->environment_lighting();
    lighting.lightmap_exposure_ev = -1;
    fixture.viewport->set_environment_lighting(lighting);
    const auto half = center(fixture);
    if (!half || !near(half.value()[0], 89))
        return failure("Relative baked EV did not halve linear irradiance");
    lighting.lightmap_intensity = 2;
    fixture.viewport->set_environment_lighting(lighting);
    const auto restored = center(fixture);
    if (!restored || !matches_baked_red(restored.value()))
        return failure("Baked intensity did not compensate a one-stop reduction");
    lighting.lightmap_intensity = 0;
    fixture.viewport->set_environment_lighting(lighting);
    const auto image = pixels(fixture);
    if (!image)
        return image.error();
    const auto mapped = sample(fixture, image.value(), {0, 0, 0});
    const auto fallback = sample(fixture, image.value(), {.5F, 0, .1F});
    if (!mapped || mapped.value()[0] != 0 || !fallback || !near(fallback.value()[0], 231))
        return failure("Zero irradiance affected a surface without the required UV set");
    return {};
}

Result<void> invalid_lightmap_settings(Fixture& fixture)
{
    auto lighting = fixture.viewport->environment_lighting();
    lighting.lightmap_mode = static_cast<LightmapMode>(255);
    lighting.lightmap_intensity = std::numeric_limits<float>::quiet_NaN();
    lighting.lightmap_exposure_ev = std::numeric_limits<float>::infinity();
    fixture.viewport->set_environment_lighting(lighting);
    const auto sanitized = fixture.viewport->environment_lighting();
    if (sanitized.lightmap_mode != LightmapMode::automatic || sanitized.lightmap_intensity != 1 ||
        sanitized.lightmap_exposure_ev != 0)
        return failure("Invalid lightmap settings did not restore defaults");
    return {};
}

Result<void> plain_lightmap_overrides(Fixture& fixture, const Pixels& automatic)
{
    auto lighting = fixture.viewport->environment_lighting();
    lighting.lightmap_mode = LightmapMode::lightmap_only;
    lighting.lightmap_intensity = 8;
    lighting.lightmap_exposure_ev = -20;
    fixture.viewport->set_environment_lighting(lighting);
    const auto clamped = fixture.viewport->environment_lighting();
    if (clamped.lightmap_intensity != 4 || clamped.lightmap_exposure_ev != -16)
        return failure("Lightmap settings escaped their supported range");
    const auto after = pixels(fixture);
    if (!after || after.value() != automatic)
        return failure("Lightmap-only inspection darkened a scene without baked lighting");
    lighting.lightmap_mode = LightmapMode::baked_pbr;
    fixture.viewport->set_environment_lighting(lighting);
    const auto pbr = pixels(fixture);
    if (!pbr || pbr.value() != automatic)
        return failure("Baked PBR changed a scene without baked lighting");
    return invalid_lightmap_settings(fixture);
}

Result<void> plain_lightmap_fallback(Engine& engine)
{
    auto made = make_color_fixture(engine);
    if (!made)
        return made.error();
    auto& fixture = made.value();
    const auto before = pixels(fixture);
    if (!before || fixture.scene->statistics().lightmapped_primitives)
        return failure("Ordinary material was classified as baked");
    if (!fixture.viewport->render_statistics().estimated_resident_ao_bytes)
        return failure("Auto bypassed default SSAO on a scene without lightmaps");
    return plain_lightmap_overrides(fixture, before.value());
}

Result<void> check_baked_irradiance(Fixture& fixture)
{
    // Unit ambient lights only the realtime fallback when Auto uses the lightmap.
    fixture.viewport->set_basic_lighting({{0, 0, -1}, {1, 1, 1, 1}, 1, 0});
    fixture.viewport->set_environment_lighting({0, 0, 0});
    const auto dark = center(fixture);
    if (!dark || !matches_baked_red(dark.value()))
        return failure("Baked irradiance lost precision, UV1, or base color");
    if (const auto checked = lightmap_modes(fixture); !checked)
        return checked.error();
    if (const auto checked = mixed_lightmap_exposure(fixture); !checked)
        return checked.error();
    fixture.viewport->set_basic_lighting({{0, 0, -1}, {1, 1, 1, 1}, 1, 10});
    fixture.viewport->set_environment_lighting({4, 0, 1});
    const auto lit = center(fixture);
    if (!lit || lit.value() != dark.value() ||
        fixture.viewport->render_statistics().gpu_texture_uploads)
        return failure("Baked color responded to lighting or reuploaded its texture");
    fixture.viewport->set_render_shading_mode(RenderShadingMode::unlit);
    const auto base = center(fixture);
    if (!base || !near(base.value()[0], 170))
        return failure("Unlit inspection included baked irradiance");
    return {};
}

Result<void> baked_irradiance(Engine& engine)
{
    ColorFixtureOptions options;
    options.baked = true;
    auto made = make_color_fixture(engine, options);
    if (!made)
        return made.error();
    auto& fixture = made.value();
    if (const auto ready = prepare_mixed_scene(engine, fixture); !ready)
        return ready.error();
    return check_baked_irradiance(fixture);
}

Result<Pixels> probe_frame(Fixture& fixture, EnvironmentLighting lighting)
{
    fixture.viewport->set_environment_lighting(lighting);
    auto image = pixels(fixture);
    if (!image)
        return image.error();
    if (!prepared_draw(fixture))
        return failure("Switching baked PBR rebuilt prepared graphics");
    return image;
}

Result<void> baked_diffuse(Fixture& fixture, const Pixels& image)
{
    const auto matte = sample(fixture, image, baked_probe::matte);
    const auto dielectric = sample(fixture, image, baked_probe::dielectric);
    const auto high_ior = sample(fixture, image, baked_probe::high_ior);
    if (!matte || !matches_baked_red(matte.value()))
        return failure("Baked PBR lost the matte UV1 irradiance");
    // Near normal incidence, IOR 1.5 and 3 reserve about 4% and 25% for reflection.
    if (!dielectric || !high_ior || !near(dielectric.value()[0], 121) ||
        !near(high_ior.value()[0], 108))
        return failure("Baked PBR diffuse ignored the dielectric Fresnel term");
    const auto metal = sample(fixture, image, baked_probe::polished);
    if (!metal || metal.value()[0])
        return failure("Baked PBR leaked diffuse onto metal");
    return {};
}

Result<void> baked_extensions(Fixture& fixture, const Pixels& image)
{
    const auto emission = sample(fixture, image, baked_probe::emission);
    if (!emission || !near(emission.value()[2], 137))
        return failure("Baked PBR suppressed emissive light");
    const auto glass = sample(fixture, image, baked_probe::glass);
    if (!glass || glass.value()[0] || glass.value()[1] < 170 ||
        fixture.viewport->render_statistics().transmission_scene_copies != 1)
        return failure("Baked PBR glass did not transmit the green background");
    return {};
}

bool same_probe(Fixture& fixture, Float3 position, const Pixels& a, const Pixels& b)
{
    const auto first = sample(fixture, a, position);
    const auto second = sample(fixture, b, position);
    return first && second && first.value() == second.value();
}

Result<void> baked_reflections(Fixture& fixture, const Pixels& image)
{
    const auto reference = probe_frame(fixture, {1, 0, 0, LightmapMode::realtime});
    if (!reference)
        return reference.error();
    for (const auto point : {baked_probe::polished, baked_probe::rough}) {
        if (!same_probe(fixture, point, image, reference.value()))
            return failure("Baked metal lost the roughness-dependent PBR environment");
    }

    const auto rotated = probe_frame(fixture, {1, 1.57F, 0, LightmapMode::baked_pbr});
    if (!rotated || same_probe(fixture, baked_probe::polished, image, rotated.value()))
        return failure("Baked PBR metal ignored environment rotation");
    return {};
}

Result<void> baked_finishes(Fixture& fixture, const Pixels& image)
{
    const auto polished = sample(fixture, image, baked_probe::polished);
    const auto rough = sample(fixture, image, baked_probe::rough);
    const auto coat = sample(fixture, image, baked_probe::coat);
    if (!polished || !rough || !coat || !coat.value()[1] || polished.value() == rough.value())
        return failure("Baked PBR did not distinguish metal finishes and clearcoat");
    return baked_reflections(fixture, image);
}

Result<void> baked_lighting_isolation(Fixture& fixture, const Pixels& image)
{
    fixture.viewport->set_basic_lighting({{0, 0, -1}, {1, 1, 1, 1}, 1, 10});
    const auto lit = probe_frame(fixture, {1, 0, 1, LightmapMode::automatic});
    if (!lit)
        return lit.error();
    if (!fixture.viewport->render_statistics().estimated_resident_ao_bytes ||
        same_probe(fixture, baked_probe::plain, image, lit.value()))
        return failure("Ordinary foreground patch did not exercise lighting and SSAO");
    for (const auto point : {baked_probe::matte, baked_probe::polished, baked_probe::rough,
                             baked_probe::dielectric, baked_probe::coat}) {
        if (!same_probe(fixture, point, image, lit.value()))
            return failure("Auto double-counted ambient, direct light or SSAO on a baked surface");
    }
    return {};
}

Result<void> automatic_glass(Fixture& fixture, const Pixels& automatic)
{
    const auto glass = sample(fixture, automatic, baked_probe::glass);
    if (!glass || glass.value()[1] < 170 ||
        fixture.viewport->render_statistics().transmission_scene_copies != 1)
        return failure("Auto glass did not transmit the green background");
    return {};
}

Result<void> lightmap_only_glass(Fixture& fixture)
{
    const auto only = probe_frame(fixture, {1, 0, 0, LightmapMode::lightmap_only});
    if (!only || fixture.viewport->render_statistics().transmission_scene_copies)
        return failure("Lightmap Only retained optical transmission");
    const auto irradiance = sample(fixture, only.value(), baked_probe::glass);
    if (!irradiance || !near(irradiance.value()[0], 187) || irradiance.value()[1])
        return failure("Lightmap Only did not isolate irradiance on glass");
    return {};
}

Result<void> baked_mode_switches(Fixture& fixture, const Pixels& original, const Pixels& dark)
{
    const auto image = probe_frame(fixture, {1, 0, 0, LightmapMode::baked_pbr});
    if (!image || !same_probe(fixture, baked_probe::matte, image.value(), dark))
        return failure("Baked PBR added diffuse environment lighting to the lightmap");
    if (image.value() != original)
        return failure("Auto and Baked PBR differed on the mixed material scene");
    if (const auto checked = baked_finishes(fixture, image.value()); !checked)
        return checked.error();
    const auto restored = probe_frame(fixture, {1, 0, 0, LightmapMode::automatic});
    if (!restored || restored.value() != original)
        return failure("Returning from baked PBR changed the original automatic render");
    const auto again = probe_frame(fixture, {1, 0, 0, LightmapMode::baked_pbr});
    if (!again || again.value() != image.value())
        return failure("Switching back to baked PBR did not restore the original render");
    return baked_lighting_isolation(fixture, image.value());
}

Result<void> baked_pbr(Engine& engine)
{
    auto made = make_color_fixture(engine, {.pbr_swatches = true});
    if (!made)
        return made.error();
    auto& fixture = made.value();
    if (const auto ready = prepare_mixed_scene(engine, fixture, 8); !ready)
        return ready.error();
    fixture.viewport->set_clear_color({0, .5F, 0, 1});
    fixture.viewport->set_basic_lighting({{0, 0, -1}, {1, 1, 1, 1}, 0, 0});
    const auto original = probe_frame(fixture, {1, 0, 0, LightmapMode::automatic});
    if (!original)
        return original.error();
    if (const auto checked = automatic_glass(fixture, original.value()); !checked)
        return checked.error();
    if (const auto checked = lightmap_only_glass(fixture); !checked)
        return checked.error();
    const auto dark = probe_frame(fixture, {0, 0, 0, LightmapMode::baked_pbr});
    if (!dark)
        return dark.error();
    if (const auto checked = baked_diffuse(fixture, dark.value()); !checked)
        return checked.error();
    if (const auto checked = baked_extensions(fixture, dark.value()); !checked)
        return checked.error();
    return baked_mode_switches(fixture, original.value(), dark.value());
}

Result<void> fixed_background_opaque(Engine& engine)
{
    auto made = make_color_fixture(engine);
    if (!made)
        return made.error();
    auto& fixture = made.value();
    fixture.viewport->set_clear_color({1, 1, 1, 1});
    fixture.viewport->set_display_transform({0, ToneMappingMode::standard});
    const auto before = center(fixture);
    fixture.viewport->set_display_transform(
        {0, ToneMappingMode::standard, BackgroundDisplayMode::fixed});
    const auto after = center(fixture);
    if (!before || !after || before.value() != after.value())
        return failure("Fixing the background changed opaque PBR shading");
    return fixed_background_blend(engine);
}
} // namespace
Result<void> verify_unlit_visualization(Engine& engine) noexcept
{
    if (const auto result = plain_lightmap_fallback(engine); !result)
        return result.error();
    if (const auto result = baked_irradiance(engine); !result)
        return result.error();
    if (const auto result = baked_pbr(engine); !result)
        return result.error();
    if (const auto result = fixed_background_opaque(engine); !result)
        return result.error();
    if (const auto result = restoration(engine, false); !result)
        return result.error();
    if (const auto result = restoration(engine, true); !result)
        return result.error();
    if (const auto result = alpha(engine, AlphaMode::mask); !result)
        return result.error();
    return alpha(engine, AlphaMode::blend);
}
} // namespace elf3d::test
