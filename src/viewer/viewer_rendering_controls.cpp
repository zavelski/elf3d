#include "viewer_rendering_controls.hpp"
#include "viewer_color.hpp"
#include "viewer_ui.hpp"
#include "viewer_viewport.hpp"

#include <imgui.h>

#include <array>
#include <iomanip>
#include <sstream>
#include <string>

namespace elf3d::viewer {
namespace {

void slider_tooltip(const char* text)
{
    if (!ImGui::IsItemActive() && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
        ImGui::SetTooltip("%s", text);
}

[[nodiscard]] const char* tone_mapping_name(ToneMappingMode mode) noexcept
{
    if (mode == ToneMappingMode::none) {
        return "none";
    }
    return mode == ToneMappingMode::pbr_neutral ? "pbr_neutral" : "standard";
}

void build_tone_mapping_control(DisplayTransform& display)
{
    constexpr std::array<const char*, 3> modes{{"Standard", "PBR Neutral", "None (diagnostic)"}};
    int selected = 0;
    if (display.tone_mapping == ToneMappingMode::pbr_neutral) {
        selected = 1;
    } else if (display.tone_mapping == ToneMappingMode::none) {
        selected = 2;
    }
    if (!parameter_combo("Tone mapping", &selected, modes.data(), static_cast<int>(modes.size()))) {
        return;
    }
    if (selected == 1) {
        display.tone_mapping = ToneMappingMode::pbr_neutral;
    } else if (selected == 2) {
        display.tone_mapping = ToneMappingMode::none;
    } else {
        display.tone_mapping = ToneMappingMode::standard;
    }
}

[[nodiscard]] std::string camera_evidence_text(const ViewerFrameContext& state,
                                               const SceneSession& session,
                                               const Viewport& viewport)
{
    std::ostringstream stream;
    stream << std::fixed << std::setprecision(6);
    const Result<Float4x4> matrix = session.scene->local_matrix(session.camera);
    const Result<PerspectiveCameraDescription> camera =
        session.scene->perspective_camera_description(session.camera);
    stream << "camera_local_matrix_column_major=";
    if (matrix) {
        for (std::size_t index = 0; index < matrix.value().elements.size(); ++index) {
            stream << (index == 0 ? "[" : ",") << matrix.value().elements[index];
        }
        stream << "]\n";
    } else {
        stream << "unavailable\n";
    }
    if (camera) {
        stream << "vertical_fov_radians=" << camera.value().vertical_field_of_view_radians << '\n'
               << "near_plane=" << camera.value().near_plane << '\n'
               << "far_plane=" << camera.value().far_plane << '\n';
    }

    const Extent2D extent = viewport.extent();
    const auto environment =
        effective_view_environment(state.rendering, state.lightmapped_primitives);
    stream << "viewport_extent=" << extent.width << 'x' << extent.height << '\n'
           << "light_direction=" << state.rendering.lighting.direction.x << ','
           << state.rendering.lighting.direction.y << ',' << state.rendering.lighting.direction.z
           << '\n'
           << "directional_intensity=" << state.rendering.lighting.diffuse_intensity << '\n'
           << "legacy_ambient=" << state.rendering.lighting.ambient_intensity << '\n'
           << "environment_preset="
           << environment_preset_names[static_cast<std::size_t>(state.rendering.environment_preset)]
           << '\n'
           << "environment_intensity=" << state.rendering.environment_lighting.intensity << '\n'
           << "screen_space_ao_strength="
           << state.rendering.environment_lighting.screen_space_ao_strength << '\n'
           << "environment_rotation_radians="
           << state.rendering.environment_lighting.rotation_radians << '\n'
           << "lightmapped_primitives=" << state.lightmapped_primitives << '\n'
           << "lightmap_mode="
           << lightmap_mode_names[static_cast<std::size_t>(environment.lightmap_mode)] << '\n'
           << "lightmap_intensity=" << environment.lightmap_intensity << '\n'
           << "lightmap_exposure_offset_ev=" << environment.lightmap_exposure_ev << '\n'
           << "exposure_ev=" << state.rendering.display_transform.exposure_ev << '\n'
           << "tone_mapping=" << tone_mapping_name(state.rendering.display_transform.tone_mapping);
    return stream.str();
}

} // namespace

namespace {
void solid_surface_controls(VisualizationSettings& current)
{
    auto& surface = current.style.surface;
    constexpr std::array<const char*, 5> colors{"Uniform", "Material factor", "Object", "Mesh",
                                                "Material"};
    int color = static_cast<int>(surface.color_source);
    if (parameter_combo("Color source", &color, colors.data(), static_cast<int>(colors.size())))
        surface.color_source = static_cast<SurfaceColorSource>(color);
    if (surface.color_source == SurfaceColorSource::uniform) {
        std::array<float, 4> value{surface.color.red, surface.color.green, surface.color.blue, 1};
        if (color_control("Surface", value))
            surface.color = {value[0], value[1], value[2], 1};
    }
    bool faceted = surface.normals == SurfaceNormals::face;
    if (ImGui::Checkbox("Face normals", &faceted))
        surface.normals = faceted ? SurfaceNormals::face : SurfaceNormals::smooth;
}
void inspection_light_controls(VisualizationSettings& current)
{
    ImGui::Checkbox("Camera-relative light", &current.style.surface.camera_relative_light);
    parameter_slider("Ambient", current.lighting.ambient_intensity, {0, 1, .35F});
    parameter_slider("Directional", current.lighting.diffuse_intensity, {0, 2, .65F});
    std::array direction{current.lighting.direction.x, current.lighting.direction.y,
                         current.lighting.direction.z};
    ImGui::TextUnformatted("Light direction");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::DragFloat3("##direction", direction.data(), .01F, -1, 1)) {
        const float length =
            direction[0] * direction[0] + direction[1] * direction[1] + direction[2] * direction[2];
        if (length > 1e-8F)
            current.lighting.direction = {direction[0], direction[1], direction[2]};
    }
}
void unlit_controls(VisualizationSettings& current)
{
    ImGui::Checkbox("Base-color texture", &current.style.material.textures);
    ImGui::Checkbox("Vertex colors", &current.style.material.vertex_colors);
    if (!ImGui::TreeNode("Display adjustment"))
        return;
    ImGui::TextWrapped(
        "Neutral displays base color directly. Imported custom exposure/tone is retained here.");
    parameter_slider("Exposure", current.display.exposure_ev, {-4, 4, 0}, "%.2f EV");
    build_tone_mapping_control(current.display);
    if (ImGui::Button("Reset Neutral Display"))
        current.display = {0, ToneMappingMode::none};
    ImGui::TreePop();
}
void orientation_color(const char* label, Color4& color)
{
    std::array<float, 4> value{color.red, color.green, color.blue, 1};
    if (color_control(label, value))
        color = {value[0], value[1], value[2], 1};
}
void edge_controls(VisualizationSettings& current)
{
    auto& edge = current.style.wireframe;
    const auto before = edge.color;
    orientation_color("Edge color", edge.color);
    if (edge.color != before)
        current.custom_edge = true;
    parameter_slider("Edge width", current.edge_width_logical, {.5F, 4.F, 1.25F}, "%.2f UI px");
    parameter_slider("Edge opacity", edge.opacity,
                     {0.F, 1.F, VisualizationSettings{}.style.wireframe.opacity});
    ImGui::Checkbox("Fade dense triangles", &edge.density_fading);
}
void wire_controls(VisualizationSettings& current, VisualizationPreset preset)
{
    const bool topology = is_wireframe(preset);
    if (!topology && preset <= VisualizationPreset::solid)
        ImGui::Checkbox("Triangle edges", &current.style.wireframe.enabled);
    if (topology || current.style.wireframe.enabled)
        edge_controls(current);
    if (preset == VisualizationPreset::wireframe) {
        ImGui::Checkbox("Show hidden edges", &current.style.wireframe.show_hidden_edges);
        if (current.style.wireframe.show_hidden_edges)
            parameter_slider("Hidden edge opacity", current.style.wireframe.hidden_opacity,
                             {0, 1, .15F});
    }
}
void orientation_controls(VisualizationSettings& current)
{
    orientation_color("Front faces", current.style.orientation.front);
    orientation_color("Back faces", current.style.orientation.back);
    ImGui::Checkbox("Show legend", &current.show_legend);
    if (current.show_legend)
        ImGui::TextWrapped("The Front faces and Back faces swatches above define the legend. Both "
                           "sides render and "
                           "can be picked; the stored culling preference is preserved.");
}
void normal_controls(VisualizationSettings& current)
{
    int space = static_cast<int>(current.style.normal_space);
    constexpr std::array<const char*, 2> names{"World space", "View space"};
    if (parameter_combo("Normal space", &space, names.data(), 2))
        current.style.normal_space = static_cast<NormalSpace>(space);
    bool face = current.style.surface.normals == SurfaceNormals::face;
    if (ImGui::Checkbox("Face normals", &face))
        current.style.surface.normals = face ? SurfaceNormals::face : SurfaceNormals::smooth;
    ImGui::Checkbox("Show legend", &current.show_legend);
    if (current.show_legend)
        ImGui::TextWrapped(
            "Geometry normals: RGB = (XYZ + 1) / 2. Mid-gray is zero; normal maps are ignored.");
}
void checker_controls(VisualizationSettings& current)
{
    auto& checker = current.style.checker;
    int coordinates = static_cast<int>(checker.coordinates);
    constexpr std::array<const char*, 3> names{"UV0", "UV1", "Base-color authored mapping"};
    if (parameter_combo("Coordinates", &coordinates, names.data(), 3))
        checker.coordinates = static_cast<CheckerCoordinates>(coordinates);
    parameter_slider("Cells per UV unit", checker.frequency,
                     {.01F, 4096.F, VisualizationSettings{}.style.checker.frequency}, "%.2f", .1F);
    orientation_color("Light cells", checker.light);
    orientation_color("Dark cells", checker.dark);
    orientation_color("Missing UV", checker.missing);
    ImGui::Checkbox("Axes and tiles", &checker.axes);
    ImGui::Checkbox("Show legend", &current.show_legend);
    if (current.show_legend)
        ImGui::TextWrapped(
            "Missing coordinates use the Missing UV color. Mapping includes authored UV set and "
            "transform, never internal atlas placement. Red: U axis; green: V axis.");
}
bool uses_baked_reflections(LightmapMode mode) noexcept
{
    return mode == LightmapMode::automatic || mode == LightmapMode::baked_pbr;
}
void lightmap_controls(VisualizationSettings& current, const ViewerFrameContext& state)
{
    auto& environment = current.environment;
    constexpr std::array<const char*, 4> modes{"Auto", "Realtime", "Lightmap Only", "Baked PBR"};
    static_assert(modes.size() == lightmap_mode_names.size());
    int selected = static_cast<int>(environment.lightmap_mode);
    if (parameter_combo("Lightmaps", &selected, modes.data(), static_cast<int>(modes.size())))
        environment.lightmap_mode = static_cast<LightmapMode>(selected);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
        ImGui::SetTooltip(
            "Auto uses Baked PBR where lightmaps are available and Realtime elsewhere.\n"
            "Realtime ignores lightmaps.\n"
            "Lightmap Only shows baked lighting on a white surface.\n"
            "Baked PBR adds reflections and the material's optical properties.");
    if (!state.lightmapped_primitives) {
        ImGui::TextWrapped("No usable lightmap. Using realtime lighting.");
        return;
    }
    if (environment.lightmap_mode == LightmapMode::realtime) {
        ImGui::TextWrapped("Ignoring baked lighting.");
        return;
    }
    ImGui::TextWrapped("Baked lighting on %llu primitives. Only realtime surfaces use SSAO.",
                       static_cast<unsigned long long>(state.lightmapped_primitives));
    const auto suggested = state.rendering.graphics_report.status.suggested_lightmap_exposure_ev;
    if (ImGui::Checkbox("Auto baked exposure", &current.auto_baked_exposure) &&
        !current.auto_baked_exposure)
        current.baked_exposure_ev = suggested.value_or(0.F);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
        ImGui::SetTooltip(
            "Estimate once from bright lightmap texels. The camera does not affect it.");
    if (current.auto_baked_exposure)
        ImGui::Text("Baked exposure  %.1f EV", suggested.value_or(0.F));
    else
        parameter_slider("Baked exposure", current.baked_exposure_ev, {-8.F, 8.F, 0}, "%.2f EV");
    parameter_slider("Lightmap intensity", environment.lightmap_intensity, {0.F, 4.F, 1}, "%.2f");
    if (uses_baked_reflections(environment.lightmap_mode)) {
        ImGui::SeparatorText("Environment reflections");
        ImGui::TextWrapped("Mapped surfaces reflect the selected environment. Other surfaces also "
                           "use it for diffuse light.");
    } else {
        ImGui::SeparatorText("Realtime lighting");
    }
}
void preset_controls(VisualizationSettings& current, VisualizationPreset preset,
                     const ViewerFrameContext& state)
{
    if (preset == VisualizationPreset::wireframe)
        return;
    if (preset == VisualizationPreset::solid || preset == VisualizationPreset::solid_wireframe) {
        solid_surface_controls(current);
        inspection_light_controls(current);
    } else if (preset == VisualizationPreset::textured) {
        ImGui::Checkbox("Base-color texture", &current.style.material.textures);
        ImGui::Checkbox("Vertex colors", &current.style.material.vertex_colors);
        ImGui::Checkbox("Normal mapping", &current.style.material.normal_mapping);
        inspection_light_controls(current);
    } else if (preset == VisualizationPreset::pbr)
        build_lighting_controls(current, state);
    else if (preset == VisualizationPreset::uv_checker)
        checker_controls(current);
    else if (preset == VisualizationPreset::face_orientation)
        orientation_controls(current);
    else if (preset == VisualizationPreset::normals)
        normal_controls(current);
    else
        unlit_controls(current);
}
VisualizationPreset wireframe_controls(ViewerRenderingState& rendering, VisualizationPreset preset)
{
    auto& view = rendering.visualization;
    bool fill = preset == VisualizationPreset::solid_wireframe;
    if (ImGui::Checkbox("Solid fill", &fill)) {
        view.wireframe_solid_fill = fill;
        if (is_wireframe(view.active))
            apply_visualization_preset(rendering, view.wireframe_preset());
        return view.wireframe_preset();
    }
    return preset;
}

void reset_preset(ViewerRenderingState& rendering, VisualizationPreset preset)
{
    auto& view = rendering.visualization;
    view.presets[static_cast<std::size_t>(preset)] = default_visualization_settings(preset);
    if (!is_wireframe(preset))
        return;

    const auto other = preset == VisualizationPreset::wireframe
                           ? VisualizationPreset::solid_wireframe
                           : VisualizationPreset::wireframe;
    view.presets[static_cast<std::size_t>(other)] = default_visualization_settings(other);
    view.wireframe_solid_fill = true;
    if (is_wireframe(view.active))
        view.select(view.wireframe_preset());
}
VisualizationPreset choose_variant(ViewerFrameContext& state, VisualizationPreset preset)
{
    auto& view = state.rendering.visualization;
    const auto variants = view.variants(preset);
    if (variants[0] == variants[1]) {
        ImGui::TextUnformatted(visualization_catalog[static_cast<std::size_t>(preset)].name.data());
    } else {
        for (const auto variant : variants) {
            if (variant != variants.front())
                ImGui::SameLine();
            const auto label = visualization_catalog[static_cast<std::size_t>(variant)].name;
            if (ImGui::RadioButton(label.data(), preset == variant) && preset != variant) {
                if (visualization_slot(view.active) == visualization_slot(variant))
                    apply_visualization_preset(state.rendering, variant);
                else
                    view.remember(variant);
                preset = variant;
            }
        }
    }
    return preset;
}
} // namespace
void build_mode_options(ViewerFrameContext& state, VisualizationPreset preset)
{
    if (!valid_visualization_preset(preset))
        return;
    capture_visualization_settings(state.rendering);
    preset = choose_variant(state, preset);
    if (is_wireframe(preset))
        preset = wireframe_controls(state.rendering, preset);
    const auto index = static_cast<std::size_t>(preset);
    auto& current = state.rendering.visualization.presets[index];
    ImGui::TextWrapped("%s", visualization_catalog[index].description.data());
    if (preset != state.rendering.visualization.active)
        ImGui::TextWrapped("Editing this preset without changing the active view.");
    if (color_control("Background", current.background))
        current.custom_background = true;
    preset_controls(current, preset, state);
    wire_controls(current, preset);
    const bool active = preset == state.rendering.visualization.active;
    if (ImGui::Button("Reset This Preset"))
        reset_preset(state.rendering, preset);
    resolve_visualization_theme(
        state.rendering, state.presentation.applied_appearance.value_or(ViewerAppearance{}).theme);
    if (active)
        restore_visualization_settings(state.rendering);
}

void build_lighting_controls(VisualizationSettings& current, const ViewerFrameContext& state)
{
    if (!ImGui::CollapsingHeader("Lighting", ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }

    lightmap_controls(current, state);
    int environment = static_cast<int>(current.environment_preset);
    constexpr const char* names[] = {"Gothic Palace", "Studio", "Design Interior"};
    if (parameter_combo("Environment", &environment, names, IM_ARRAYSIZE(names)))
        current.environment_preset = static_cast<EnvironmentPreset>(environment);

    parameter_slider("Environment intensity", current.environment.intensity,
                     {0.0F, 4.0F, EnvironmentLighting{}.intensity}, "%.2f");
    slider_tooltip("Controls reflections on baked surfaces and both fill\n"
                   "and reflections on realtime surfaces.");
    float rotation_degrees = current.environment.rotation_radians * 57.2957795131F;
    if (parameter_slider("Environment rotation", rotation_degrees, {-180.0F, 180.0F, 0},
                         "%.1f deg")) {
        current.environment.rotation_radians = rotation_degrees * 0.01745329252F;
    }
    if (uses_baked_reflections(current.environment.lightmap_mode) && state.lightmapped_primitives)
        ImGui::SeparatorText("Realtime lighting");
    std::array<float, 3> direction{current.lighting.direction.x, current.lighting.direction.y,
                                   current.lighting.direction.z};
    ImGui::TextUnformatted("Light direction");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::DragFloat3("##direction", direction.data(), 0.01F, -1.0F, 1.0F)) {
        current.lighting.direction = {direction[0], direction[1], direction[2]};
    }
    parameter_slider("Light intensity", current.lighting.diffuse_intensity, {0.0F, 10.0F, 3},
                     "%.2f");
    parameter_slider("Legacy ambient", current.lighting.ambient_intensity, {0.0F, 2.0F, 0}, "%.2f");
    parameter_slider("Ambient Occlusion", current.environment.screen_space_ao_strength,
                     {0.0F, 1.0F, EnvironmentLighting{}.screen_space_ao_strength}, "%.2f");
    slider_tooltip("Soft contact shadows on realtime surfaces.\n"
                   "Baked lighting already includes occlusion.");
    parameter_slider("Realtime exposure", current.display.exposure_ev, {-8.0F, 8.0F, 0}, "%.2f EV");
    ImGui::Separator();
    build_tone_mapping_control(current.display);
    if (ImGui::Button("Reset Lighting")) {
        current.auto_baked_exposure = true;
        current.baked_exposure_ev = 0;
        current.lighting = BasicLighting{};
        current.environment = EnvironmentLighting{};
        current.environment_preset = default_environment_preset;
        current.display = DisplayTransform{};
    }
}

void build_camera_evidence(const ViewerFrameContext& state, const SceneSession& scene,
                           const Viewport& viewport)
{
    if (!ImGui::CollapsingHeader("Camera Evidence")) {
        return;
    }

    const std::string evidence = camera_evidence_text(state, scene, viewport);
    ImGui::TextWrapped("%s", evidence.c_str());
    if (ImGui::Button("Copy Camera Evidence")) {
        ImGui::SetClipboardText(evidence.c_str());
    }
}

} // namespace elf3d::viewer
