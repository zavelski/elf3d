#include "viewer_color.hpp"
#include "viewer_components.hpp"
#include "viewer_document_browser_ui.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace elf3d::viewer {
namespace {
void reveal_button(ViewerFrameContext& frame, const SceneSession& scene, BrowserSelectionKey key,
                   const char* label)
{
    if (ImGui::Button(label)) {
        frame.shell.show_scene_hierarchy = true;
        request_browser_reveal(frame.hierarchy.browser, std::move(key), scene.scene->id());
    }
}

void node_properties(ViewerFrameContext& frame, const SceneSession& scene, DocumentView document,
                     NodeId id)
{
    const auto node = document.node(id);
    if (!node) {
        browser_text(node.error().message());
        return;
    }
    browser_text(node.value().name.empty() ? "Unnamed Node" : node.value().name);
    ImGui::Text("Node ID: %llu; children: %zu", static_cast<unsigned long long>(id.debug_value()),
                node.value().children.size());
    const auto active = scene.scene->entity_for_document_node(id);
    if (active && active.value()) {
        ImGui::Text("Active runtime instance: %llu",
                    static_cast<unsigned long long>(active.value()->debug_value()));
    } else {
        ImGui::TextUnformatted("Active runtime instance: none");
    }
    ImGui::Text("Camera component: %s", node.value().perspective_camera ? "Yes" : "No");
    if (node.value().mesh) {
        const auto mesh = document.mesh(*node.value().mesh).value();
        ImGui::TextUnformatted("Mesh:");
        browser_text(mesh.name.empty() ? "Unnamed Mesh" : mesh.name);
        if (mesh.bounds)
            browser_bounds_properties("Mesh local bounds", *mesh.bounds);
        reveal_button(frame, scene, mesh.id, "Reveal Mesh Resource");
    }
}

void draw_user(ViewerFrameContext& frame, const SceneSession& scene,
               const DocumentHierarchySnapshot& index, NodeId user)
{
    const auto node = index.node(user).value();
    const auto scope = std::to_string(user.debug_value());
    ImGui::PushID(scope.c_str());
    if (ImGui::Selectable("##user", false)) {
        frame.shell.show_scene_hierarchy = true;
        request_browser_reveal(frame.hierarchy.browser, user, scene.scene->id());
    }
    const auto name = node.name.empty() ? std::string_view{"Unnamed Node"} : node.name;
    ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), ImGui::GetItemRectMin(),
                              ImGui::GetItemRectMax(), ImGui::GetItemRectMax().x, name.data(),
                              browser_text_end(name), nullptr);
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        browser_text(name);
        ImGui::TextUnformatted("Reveal this authored object in Objects.");
        ImGui::EndTooltip();
    }
    ImGui::PopID();
}

void mesh_users(ViewerFrameContext& frame, const SceneSession& scene, DocumentView document,
                MeshId mesh)
{
    const auto& state = frame.hierarchy.browser;
    if (!state.index.ready() || !state.index.matches_document(document)) {
        ImGui::TextDisabled("Instance information is loading.");
        return;
    }
    const auto users = state.index.mesh(mesh).value().users;
    ImGui::Text("Document users: %zu", users.size());
    if (state.objects_built) {
        const auto active = state.active_mesh_users.find(mesh);
        ImGui::Text("Active runtime instances: %llu",
                    static_cast<unsigned long long>(
                        active == state.active_mesh_users.end() ? 0 : active->second));
    }
    if (users.empty()) {
        ImGui::TextUnformatted("Unused resource. There is no spatial instance to frame or hide.");
        return;
    }
    if (users.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        ImGui::TextDisabled("Too many users to list.");
        return;
    }
    if (ImGui::BeginChild("##users", {0, 120}, ImGuiChildFlags_Borders)) {
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(users.size()));
        while (clipper.Step()) {
            for (int position = clipper.DisplayStart; position < clipper.DisplayEnd; ++position) {
                draw_user(frame, scene, state.index, users[static_cast<std::size_t>(position)]);
            }
        }
    }
    ImGui::EndChild();
}

void mesh_properties(ViewerFrameContext& frame, const SceneSession& scene, DocumentView document,
                     MeshId id)
{
    const auto mesh = document.mesh(id);
    if (!mesh) {
        browser_text(mesh.error().message());
        return;
    }
    browser_text(mesh.value().name.empty() ? "Unnamed Mesh" : mesh.value().name);
    ImGui::Text("Mesh ID: %llu; primitives: %zu", static_cast<unsigned long long>(id.debug_value()),
                mesh.value().primitives.size());
    if (mesh.value().bounds)
        browser_bounds_properties("Mesh local bounds", *mesh.value().bounds);
    mesh_users(frame, scene, document, id);
}

void primitive_properties(ViewerFrameContext& frame, const SceneSession& scene,
                          DocumentView document, PrimitiveId id)
{
    const auto source = document.primitive(id);
    if (!source) {
        browser_text(source.error().message());
        return;
    }
    const auto& primitive = source.value();
    ImGui::Text("Primitive ID: %llu", static_cast<unsigned long long>(id.debug_value()));
    browser_bounds_properties("Primitive local bounds", primitive.bounds);
    const auto mesh = document.mesh(primitive.mesh).value();
    ImGui::TextUnformatted("Mesh:");
    browser_text(mesh.name.empty() ? "Unnamed Mesh" : mesh.name);
    ImGui::Text("Vertices: %zu; triangles: %zu", primitive.data.positions.size(),
                primitive.data.indices.size() / 3);
    ImGui::Text("Material ID: %llu",
                static_cast<unsigned long long>(primitive.material.debug_value()));
    reveal_button(frame, scene, primitive.mesh, "Reveal Mesh Resource");
}
struct InspectionContext {
    ViewerFrameContext& frame;
    const SceneSession& scene;
    Viewport& viewport;
    SelectionTool& selection;
};

void selection_heading(DocumentView document, const BrowserSelectionKey& key)
{
    std::string_view name;
    if (const auto* node = std::get_if<NodeId>(&key))
        name = document.node(*node).value().name;
    if (const auto* mesh = std::get_if<MeshId>(&key))
        name = document.mesh(*mesh).value().name;
    if (name.empty())
        return;
    const bool truncated = ImGui::CalcTextSize(name.data(), browser_text_end(name)).x >
                           ImGui::GetContentRegionAvail().x;
    browser_text(name);
    if (truncated && ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30);
        browser_text(name);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

void property_value(const char* label, const char* value)
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextWrapped("%s", label);
    ImGui::TableNextColumn();
    const float offset = ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(value).x;
    if (offset > 0)
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + offset);
    ImGui::PushID(label);
    if (ImGui::Selectable(value))
        ImGui::SetClipboardText(value);
    ImGui::PopID();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
        ImGui::SetTooltip("Click to copy %s", value);
}

void summary_properties(const BrowserSelectionSummary& summary)
{
    if (!ImGui::BeginTable("Geometry", 2, ImGuiTableFlags_RowBg))
        return;
    ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthStretch, 1.55F);
    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 1.F);
    const auto number = [](const char* label, std::uint64_t value) {
        property_value(label, std::to_string(value).c_str());
    };
    number("Meshes", summary.meshes);
    number("Primitives", summary.primitives);
    number("Vertices", summary.vertices);
    number("Triangles", summary.triangles);
    number("Active instances", summary.active_instances);
    number("Primitive instances", summary.active_primitive_instances);
    number("Instanced triangles", summary.instantiated_triangles);
    constexpr std::array names{"Normals", "UV0", "UV1", "Vertex colors", "Tangents"};
    for (std::size_t index = 0; index < names.size(); ++index) {
        const unsigned flag = 1U << index;
        property_value(names[index], summary.primitives == 0           ? "-"
                                     : (summary.all_attributes & flag) ? "+ Present"
                                     : (summary.any_attributes & flag) ? "~ Mixed"
                                                                       : "- Missing");
    }
    ImGui::EndTable();
    ImGui::TextWrapped("Counts include hidden active instances. Shared geometry is counted once.");
    if (summary.runtime_geometry)
        ImGui::TextWrapped("Runtime-only geometry is separate.");
}

void texture_sample(const ImageView& image)
{
    // Bounded point samples from an already resident image. Never decode or retain document data
    // here.
    if (image.format != PixelFormat::rgba8_unorm || !image.width || !image.height ||
        image.pixels.size() / 4 / image.width < image.height)
        return;
    const auto pos = ImGui::GetCursorScreenPos();
    constexpr unsigned samples = 24;
    const float extent = ImGui::GetFontSize() * 3;
    const float scale = extent / static_cast<float>(std::max(image.width, image.height));
    const ImVec2 size{image.width * scale, image.height * scale};
    ImGui::Dummy(size);
    if (!ImGui::IsItemVisible())
        return;
    auto* draw = ImGui::GetWindowDrawList();
    for (unsigned y = 0; y < samples; ++y) {
        const auto row = static_cast<std::size_t>(image.height) * y / samples;
        for (unsigned x = 0; x < samples; ++x) {
            const auto col = static_cast<std::size_t>(image.width) * x / samples;
            const auto pixel = image.pixels.subspan(4 * (image.width * row + col), 4);
            draw->AddRectFilled(
                {pos.x + size.x * x / samples, pos.y + size.y * y / samples},
                {pos.x + (x + 1) * size.x / samples, pos.y + (y + 1) * size.y / samples},
                IM_COL32(std::to_integer<unsigned>(pixel[0]), std::to_integer<unsigned>(pixel[1]),
                         std::to_integer<unsigned>(pixel[2]), 255));
        }
    }
}

void texture_properties(DocumentView document, const char* role, TextureId id,
                        const TextureMapping& mapping)
{
    if (!id.is_valid())
        return;
    const auto texture = document.texture(id);
    if (!texture)
        return;
    ImGui::Text("%s: texture %llu, UV%u", role, static_cast<unsigned long long>(id.debug_value()),
                mapping.texcoord_set);
    const auto image = document.image(texture.value().description.image);
    if (image) {
        texture_sample(image.value());
        ImGui::Text("Image %llu: %u x %u",
                    static_cast<unsigned long long>(image.value().id.debug_value()),
                    image.value().width, image.value().height);
    }
    const auto& t = mapping.transform;
    ImGui::TextWrapped("Offset %.3g, %.3g; scale %.3g, %.3g; rotation %.3g rad", t.offset.x,
                       t.offset.y, t.scale.x, t.scale.y, t.rotation_radians);
}

void select_material_primitives(const InspectionContext& context, MaterialId material)
{
    std::vector<BrowserSelectionKey> keys;
    const auto& state = context.frame.hierarchy.browser;
    const auto document = context.scene.scene->document();
    if (!document || state.build != DocumentBrowserState::Build::complete ||
        !state.index.matches_document(*document))
        return;
    const auto& bindings = state.material_bindings;
    for (auto it = bindings.lower_bound({material, PrimitiveId{}});
         it != bindings.end() && it->first.first == material; ++it)
        keys.emplace_back(it->first.second);
    const auto selected =
        context.selection.set_browser_selection(*context.scene.scene, context.viewport, keys);
    if (!selected)
        context.frame.notifications.viewport_error = selected.error().message();
}

void material_selection_button(const InspectionContext& context, DocumentView document,
                               MaterialId id)
{
    const auto& browser = context.frame.hierarchy.browser;
    const bool ready = browser.build == DocumentBrowserState::Build::complete &&
                       browser.index.matches_document(document);
    ImGui::BeginDisabled(!ready);
    if (ImGui::Button("Select Primitives", {ImGui::GetContentRegionAvail().x, 0}))
        select_material_primitives(context, id);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Select all canonical primitives using this material. Spatial actions "
                          "affect All Active Instances.");
    if (!ready)
        ImGui::TextDisabled("Material relationships are loading.");
}

void material_properties(const InspectionContext& context, DocumentView document, MaterialId id)
{
    const auto& cache = context.frame.hierarchy.browser.material_descriptions;
    const auto material = cache.find(id);
    if (material == cache.end()) {
        ImGui::TextDisabled("Material metadata is still loading.");
        return;
    }
    const auto& value = material->second;
    browser_text(value.name.empty() ? std::string_view{"Unnamed Material"} : value.name);
    ImGui::TextDisabled("Material %llu (read only)",
                        static_cast<unsigned long long>(id.debug_value()));
    const auto swatch = display_color(value.base_color);
    ImGui::ColorButton("Base Color", {swatch.red, swatch.green, swatch.blue, swatch.alpha},
                       ImGuiColorEditFlags_NoPicker);
    ImGui::SameLine();
    ImGui::Text("RGBA %.3g, %.3g, %.3g, %.3g", value.base_color.red, value.base_color.green,
                value.base_color.blue, value.base_color.alpha);
    const char* alpha = value.alpha_mode == AlphaMode::opaque ? "Opaque"
                        : value.alpha_mode == AlphaMode::mask ? "Mask"
                                                              : "Blend";
    ImGui::Text("Alpha: %s; cutoff %.3g", alpha, value.alpha_cutoff);
    ImGui::Text("Double sided: %s; authored unlit: %s", value.double_sided ? "Yes" : "No",
                value.unlit ? "Yes" : "No");
    ImGui::Text("Metallic %.3g; roughness %.3g; IOR %.3g", value.metallic_factor,
                value.roughness_factor, value.ior);
    ImGui::Text("Normal scale %.3g; occlusion %.3g", value.normal_scale, value.occlusion_strength);
    ImGui::Text("Emissive %.3g, %.3g, %.3g; strength %.3g", value.emissive_factor.x,
                value.emissive_factor.y, value.emissive_factor.z, value.emissive_strength);
    if (value.transmission)
        ImGui::Text("Transmission %.3g", value.transmission->factor);
    if (value.clearcoat)
        ImGui::Text("Clearcoat %.3g; roughness %.3g", value.clearcoat->factor,
                    value.clearcoat->roughness_factor);
    texture_properties(document, "Base Color", value.base_color_texture,
                       value.base_color_texture_mapping);
    texture_properties(document, "Metallic/Roughness", value.metallic_roughness_texture,
                       value.metallic_roughness_texture_mapping);
    texture_properties(document, "Normal", value.normal_texture, value.normal_texture_mapping);
    texture_properties(document, "Occlusion", value.occlusion_texture,
                       value.occlusion_texture_mapping);
    texture_properties(document, "Emissive", value.emissive_texture,
                       value.emissive_texture_mapping);
    material_selection_button(context, document, id);
}

void transform_properties(const InspectionContext& context, DocumentView document,
                          const BrowserSelectionKey& key)
{
    if (const auto* node = std::get_if<NodeId>(&key)) {
        const auto source = document.node(*node).value();
        browser_matrix_properties("Authored local matrix", source.local_matrix);
        const auto entity = context.scene.scene->entity_for_document_node(*node);
        if (entity && entity.value()) {
            const auto runtime = context.scene.scene->precise_local_matrix(*entity.value());
            if (runtime)
                browser_matrix_properties("Runtime local matrix", runtime.value());
        }
    } else {
        ImGui::TextDisabled("Transforms belong to object instances; this is a resource selection.");
    }
}

void geometry_group(const BrowserSelectionSummary& summary)
{
    if (ImGui::CollapsingHeader("Geometry and Instances", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (summary.ready)
            summary_properties(summary);
        else
            ImGui::TextDisabled("Calculating selection summary...");
    }
}

void relationships_group(const InspectionContext& context, DocumentView document,
                         const BrowserSelectionKey& primary, bool single)
{
    auto& frame = context.frame;
    const auto& scene = context.scene;
    if (single && ImGui::CollapsingHeader("Relationships", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (const auto* node = std::get_if<NodeId>(&primary)) {
            node_properties(frame, scene, document, *node);
            const auto parent = document.node(*node).value().parent;
            if (parent)
                reveal_button(frame, scene, *parent, "Reveal Parent");
        }
        if (const auto* mesh = std::get_if<MeshId>(&primary))
            mesh_properties(frame, scene, document, *mesh);
        if (const auto* primitive = std::get_if<PrimitiveId>(&primary))
            primitive_properties(frame, scene, document, *primitive);
    }
}

void mixed_material_list(const InspectionContext& context)
{
    auto& state = context.frame.hierarchy.browser;
    const auto& materials = state.inspection.materials;
    ImGui::Text("%zu materials (all selected geometry)", materials.size());
    if (ImGui::BeginChild("##selection-materials", {0, ImGui::GetFrameHeightWithSpacing() * 5},
                          ImGuiChildFlags_Borders)) {
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(
            std::min(materials.size(), static_cast<std::size_t>(std::numeric_limits<int>::max()))));
        while (clipper.Step()) {
            for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; ++index) {
                const auto id = materials[static_cast<std::size_t>(index)];
                const auto name = state.material_names.find(id);
                const std::string label =
                    name != state.material_names.end() && !name->second.empty()
                        ? name->second
                        : "Unnamed Material";
                ImGui::PushID(std::to_string(id.debug_value()).c_str());
                if (ImGui::Selectable(label.c_str()))
                    state.inspected_material = id;
                ImGui::PopID();
            }
        }
    }
    ImGui::EndChild();
}

void material_group(const InspectionContext& context, DocumentView document,
                    const BrowserSelectionKey& primary)
{
    auto& state = context.frame.hierarchy.browser;
    if (ImGui::CollapsingHeader("Material", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (!state.inspection.ready) {
            ImGui::TextDisabled("Calculating material scope...");
        } else if (state.inspection.mixed_materials) {
            mixed_material_list(context);
            if (const auto* primitive = std::get_if<PrimitiveId>(&primary)) {
                if (ImGui::Button("Inspect Primary Material"))
                    state.inspected_material = document.primitive(*primitive).value().material;
            }
        } else if (state.inspection.material) {
            material_properties(context, document, *state.inspection.material);
        } else {
            ImGui::TextDisabled("No material binding.");
        }
    }
}

void transform_group(const InspectionContext& context, DocumentView document,
                     const BrowserSelectionKey& primary, bool single)
{
    if (ImGui::CollapsingHeader("Transform")) {
        if (single)
            transform_properties(context, document, primary);
        else
            draw_browser_transform_summary(context.frame.hierarchy.browser.transforms);
    }
}

} // namespace

bool draw_browser_properties(ViewerFrameContext& frame, const SceneSession& scene,
                             Viewport& viewport, SelectionTool& selection)
{
    auto& browser = frame.hierarchy.browser;
    if (const auto serviced =
            service_document_browser(browser, *scene.scene, viewport, selection, scene.camera);
        !serviced) {
        browser_text(serviced.error().message());
        return true;
    }
    if (browser.inspected_selection_revision != selection.browser_revision()) {
        browser.inspected_material.reset();
        browser.inspected_selection_revision = selection.browser_revision();
    }
    const auto primary = selection.browser_primary();
    const auto document = scene.scene->document();
    if (!primary || !document || std::holds_alternative<EntityId>(*primary))
        return draw_runtime_browser_properties(frame, scene, viewport, selection);
    InspectionContext context{frame, scene, viewport, selection};
    auto& state = frame.hierarchy.browser;
    advance_browser_inspection(state, *scene.scene, selection, 0);
    advance_browser_transforms(state.transforms, *scene.scene, selection, viewport, 0);
    const auto scope = std::to_string(scene.scene->id().debug_value());
    ImGui::PushID(scope.c_str());
    const auto count = selection.browser_selection().size();
    ImGui::TextWrapped("%zu selected %s", count,
                       selection.browser_domain() == BrowserSelectionDomain::resources
                           ? "resources - all active instances"
                           : "objects");
    ImGui::TextUnformatted("Read-only inspection");
    if (count == 1)
        selection_heading(*document, *primary);
    if (state.inspected_material) {
        const auto material = *state.inspected_material;
        if (ImGui::SmallButton("Back to Selection"))
            state.inspected_material.reset();
        material_properties(context, *document, material);
        ImGui::PopID();
        return true;
    }
    geometry_group(state.inspection);
    relationships_group(context, *document, *primary, count == 1);
    material_group(context, *document, *primary);
    transform_group(context, *document, *primary, count == 1);
    ImGui::PopID();
    return true;
}
} // namespace elf3d::viewer
