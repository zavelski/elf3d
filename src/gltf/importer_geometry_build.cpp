#include <gltf/gltf.h>

#include <elf3d/core/error.h>
#include <elf3d/core/result.h>
#include <elf3d/model.h>

#include "importer_internal.hpp"

#include <cgltf.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <elf3d/core/diagnostics.h>
#include <math/math.h>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace elf3d::gltf::importer_detail {

struct PrimitiveBuildState {
    ImportState& import_state;
    const cgltf_mesh& mesh;
    const cgltf_primitive& source;
    cgltf_size mesh_index;
    cgltf_size primitive_index;
    std::string context;
    PrimitiveData data;
    std::vector<std::uint32_t> indices;
    const cgltf_accessor* position_accessor = nullptr;
    std::size_t vertex_count = 0;
    TexcoordAvailability available_texcoords{};
    std::vector<std::size_t> unusable_normals;
};

enum class NormalImportOutcome : std::uint8_t {
    authored,
    missing,
    unusable,
};

enum class TangentImportOutcome : std::uint8_t {
    authored,
    missing,
    unusable,
};

[[nodiscard]] Result<bool> normalize_tangent(Float4& tangent, std::string_view context)
{
    const float length_squared =
        tangent.x * tangent.x + tangent.y * tangent.y + tangent.z * tangent.z;
    const bool valid_components = std::isfinite(tangent.x) && std::isfinite(tangent.y) &&
                                  std::isfinite(tangent.z) && std::isfinite(tangent.w);
    if (!valid_components || (tangent.w != -1.0F && tangent.w != 1.0F)) {
        return Error{ErrorCode::invalid_accessor,
                     std::string{context} + " contains an unusable TANGENT value"};
    }
    if (!std::isfinite(length_squared) || length_squared <= 0.000000000001F) {
        return false;
    }

    const float inverse_length = 1.0F / std::sqrt(length_squared);
    tangent.x *= inverse_length;
    tangent.y *= inverse_length;
    tangent.z *= inverse_length;
    return true;
}

[[nodiscard]] Result<std::vector<float>> unpack_tangents(const PrimitiveBuildState& state,
                                                         const cgltf_accessor& accessor)
{
    const std::string context = state.context + " TANGENT";
    if (accessor.count != state.position_accessor->count) {
        return Error{ErrorCode::invalid_accessor, context + " count does not match POSITION"};
    }
    if (accessor.component_type == cgltf_component_type_r_32f) {
        return unpack_float4(accessor, context);
    }
    if (!state.import_state.mesh_quantization || !accessor.normalized ||
        (accessor.component_type != cgltf_component_type_r_8 &&
         accessor.component_type != cgltf_component_type_r_16)) {
        return Error{ErrorCode::invalid_accessor,
                     context + " requires FLOAT or normalized BYTE/SHORT with required "
                               "KHR_mesh_quantization"};
    }

    auto tangents = unpack_float4(accessor, context);
    if (!tangents) {
        return tangents.error();
    }
    // cgltf divides by the positive maximum. The most negative signed code
    // also represents -1, including when it encodes the handedness in W.
    for (float& component : tangents.value()) {
        component = std::max(component, -1.0F);
    }
    return tangents;
}

[[nodiscard]] Result<TangentImportOutcome> import_authored_tangents(PrimitiveBuildState& state)
{
    const cgltf_accessor* accessor =
        cgltf_find_accessor(&state.source, cgltf_attribute_type_tangent, 0);
    if (accessor == nullptr) {
        return TangentImportOutcome::missing;
    }

    auto tangents = unpack_tangents(state, *accessor);
    if (!tangents) {
        return tangents.error();
    }

    std::vector<Float4> imported(state.vertex_count);
    bool usable = true;
    for (std::size_t index = 0; index < state.vertex_count; ++index) {
        Float4 tangent{tangents.value()[index * 4U], tangents.value()[index * 4U + 1U],
                       tangents.value()[index * 4U + 2U], tangents.value()[index * 4U + 3U]};
        const Result<bool> normalized = normalize_tangent(tangent, state.context);
        if (!normalized) {
            return normalized.error();
        }
        usable = usable && normalized.value();
        imported[index] = tangent;
    }
    if (!usable) {
        return TangentImportOutcome::unusable;
    }
    state.data.tangents = std::move(imported);
    return TangentImportOutcome::authored;
}

[[nodiscard]] Result<void> import_positions(PrimitiveBuildState& state)
{
    state.position_accessor = cgltf_find_accessor(&state.source, cgltf_attribute_type_position, 0);
    if (state.position_accessor == nullptr) {
        return Error{ErrorCode::missing_position_accessor,
                     state.context + " does not contain POSITION"};
    }

    Result<std::vector<float>> positions =
        unpack_float3(*state.position_accessor, ErrorCode::missing_position_accessor,
                      state.context + " POSITION");
    if (!positions) {
        return positions.error();
    }
    state.vertex_count = positions.value().size() / 3;
    state.data.positions.resize(state.vertex_count);
    for (std::size_t index = 0; index < state.vertex_count; ++index) {
        const Float3 position{positions.value()[index * 3], positions.value()[index * 3 + 1],
                              positions.value()[index * 3 + 2]};
        if (!math::is_finite(position)) {
            return Error{ErrorCode::non_finite_position,
                         state.context + " contains a non-finite POSITION value"};
        }
        state.data.positions[index] = position;
    }
    return {};
}

[[nodiscard]] Result<void> import_primitive_indices(PrimitiveBuildState& state)
{
    Result<std::vector<std::uint32_t>> indices =
        import_indices(state.source, state.vertex_count, state.context);
    if (!indices) {
        return indices.error();
    }
    state.indices = std::move(indices).value();
    state.available_texcoords = primitive_texcoord_availability(state.source);
    return {};
}

[[nodiscard]] Result<void> import_texcoords(PrimitiveBuildState& state)
{
    for (cgltf_int set = 0; set < static_cast<cgltf_int>(maximum_texture_coordinate_sets); ++set) {
        const cgltf_accessor* accessor =
            cgltf_find_accessor(&state.source, cgltf_attribute_type_texcoord, set);
        if (accessor == nullptr) {
            continue;
        }

        const std::string semantic = "TEXCOORD_" + std::to_string(set);
        if (accessor->count != state.position_accessor->count) {
            return Error{ErrorCode::mismatched_texcoord_count,
                         state.context + " " + semantic + " count does not match POSITION"};
        }

        Result<std::vector<float>> texcoords =
            unpack_float2(*accessor, state.context + " " + semantic);
        if (!texcoords) {
            return texcoords.error();
        }

        std::vector<Float2>& target = set == 0 ? state.data.texcoord0 : state.data.texcoord1;
        target.resize(state.vertex_count);
        for (std::size_t index = 0; index < state.vertex_count; ++index) {
            const Float2 texcoord{texcoords.value()[index * 2], texcoords.value()[index * 2 + 1]};
            if (!std::isfinite(texcoord.x) || !std::isfinite(texcoord.y)) {
                return Error{ErrorCode::invalid_texcoord,
                             state.context + " contains a non-finite " + semantic + " value"};
            }
            target[index] = texcoord;
        }
    }
    return {};
}

[[nodiscard]] bool supported_attribute(const cgltf_attribute& attribute) noexcept
{
    switch (attribute.type) {
    case cgltf_attribute_type_position:
    case cgltf_attribute_type_normal:
    case cgltf_attribute_type_tangent:
    case cgltf_attribute_type_color:
        return attribute.index == 0;
    case cgltf_attribute_type_texcoord:
        return attribute.index >= 0 &&
               attribute.index < static_cast<cgltf_int>(maximum_texture_coordinate_sets);
    default:
        return false;
    }
}

void diagnose_ignored_attributes(PrimitiveBuildState& state)
{
    for (cgltf_size index = 0; index < state.source.attributes_count; ++index) {
        const cgltf_attribute& attribute = state.source.attributes[index];
        if (supported_attribute(attribute)) {
            continue;
        }
        if (attribute.type == cgltf_attribute_type_texcoord &&
            attribute.index >= static_cast<cgltf_int>(maximum_texture_coordinate_sets)) {
            add_diagnostic(state.import_state.diagnostics, ModelLoadDiagnosticCategory::geometry,
                           ModelLoadDiagnosticCode::material_fallback,
                           "Additional UV sets beyond TEXCOORD_1 are not preserved unless "
                           "referenced, and referenced sets beyond 1 are rejected",
                           state.context);
            continue;
        }
        const std::string name = attribute.name != nullptr ? attribute.name : "<unnamed>";
        add_diagnostic(state.import_state.diagnostics, ModelLoadDiagnosticCategory::geometry,
                       ModelLoadDiagnosticCode::ignored_vertex_attribute,
                       "Vertex attribute " + name + " is not preserved", state.context);
    }
}

[[nodiscard]] bool color_is_finite(const Color4& color) noexcept
{
    return std::isfinite(color.red) && std::isfinite(color.green) && std::isfinite(color.blue) &&
           std::isfinite(color.alpha);
}

[[nodiscard]] Result<void> import_colors(PrimitiveBuildState& state)
{
    const cgltf_accessor* accessor =
        cgltf_find_accessor(&state.source, cgltf_attribute_type_color, 0);
    if (accessor == nullptr) {
        return {};
    }
    if (accessor->count != state.position_accessor->count) {
        return Error{ErrorCode::invalid_accessor,
                     state.context + " COLOR_0 count does not match POSITION"};
    }

    Result<std::vector<float>> colors = unpack_color(*accessor, state.context + " COLOR_0");
    if (!colors) {
        return colors.error();
    }

    const std::size_t components = accessor->type == cgltf_type_vec3 ? 3U : 4U;
    state.data.colors.resize(state.vertex_count);
    for (std::size_t index = 0; index < state.vertex_count; ++index) {
        const Color4 color{colors.value()[index * components],
                           colors.value()[index * components + 1],
                           colors.value()[index * components + 2],
                           components == 4U ? colors.value()[index * components + 3] : 1.0F};
        if (!color_is_finite(color)) {
            return Error{ErrorCode::invalid_accessor,
                         state.context + " contains a non-finite COLOR_0 value"};
        }
        state.data.colors[index] = color;
    }
    return {};
}

[[nodiscard]] Result<NormalImportOutcome> import_authored_normals(PrimitiveBuildState& state)
{
    const cgltf_accessor* accessor =
        cgltf_find_accessor(&state.source, cgltf_attribute_type_normal, 0);
    if (accessor == nullptr) {
        return NormalImportOutcome::missing;
    }
    if (accessor->count != state.position_accessor->count) {
        return Error{ErrorCode::mismatched_normal_count,
                     state.context + " NORMAL count does not match POSITION"};
    }

    Result<std::vector<float>> normals =
        unpack_float3(*accessor, ErrorCode::invalid_accessor, state.context + " NORMAL");
    if (!normals) {
        return normals.error();
    }

    state.data.normals.resize(state.vertex_count);
    for (std::size_t index = 0; index < state.vertex_count; ++index) {
        const Float3 normal{normals.value()[index * 3], normals.value()[index * 3 + 1],
                            normals.value()[index * 3 + 2]};
        const float length_squared =
            normal.x * normal.x + normal.y * normal.y + normal.z * normal.z;
        if (!math::is_finite(normal) || !std::isfinite(length_squared) ||
            length_squared <= 0.000000000001F) {
            if (!state.import_state.options.generate_missing_normals) {
                return Error{ErrorCode::invalid_accessor,
                             state.context + " contains an unusable NORMAL value"};
            }
            state.unusable_normals.push_back(index);
            continue;
        }

        const float inverse_length = 1.0F / std::sqrt(length_squared);
        state.data.normals[index] =
            Float3{normal.x * inverse_length, normal.y * inverse_length, normal.z * inverse_length};
    }
    return state.unusable_normals.empty() ? NormalImportOutcome::authored
                                          : NormalImportOutcome::unusable;
}

void generate_or_repair_normals(PrimitiveBuildState& state, NormalImportOutcome outcome,
                                std::uint64_t& degenerate_count, std::uint64_t& fallback_count)
{
    if (outcome == NormalImportOutcome::missing) {
        generate_normals(state.data.positions, state.data.normals, state.indices, degenerate_count,
                         fallback_count);
        return;
    }
    std::vector<Float3> generated;
    generate_normals(state.data.positions, generated, state.indices, degenerate_count,
                     fallback_count);
    for (const auto index : state.unusable_normals) {
        state.data.normals[index] = generated[index];
    }
}

[[nodiscard]] Result<void> generate_normal_fallback(PrimitiveBuildState& state,
                                                    NormalImportOutcome outcome)
{
    if (outcome == NormalImportOutcome::authored) {
        return {};
    }
    if (!state.import_state.options.generate_missing_normals) {
        return Error{ErrorCode::missing_normals,
                     state.context + " has no NORMAL accessor and generation is disabled"};
    }

    std::uint64_t degenerate_count = 0;
    std::uint64_t fallback_count = 0;
    generate_or_repair_normals(state, outcome, degenerate_count, fallback_count);
    const std::string prefix =
        outcome == NormalImportOutcome::unusable
            ? "Repaired unusable authored normals; valid authored normals were retained"
            : "Generated missing vertex normals";
    if (degenerate_count != 0 || fallback_count != 0) {
        add_diagnostic(state.import_state.diagnostics, ModelLoadDiagnosticCategory::geometry,
                       ModelLoadDiagnosticCode::degenerate_geometry,
                       prefix + "; ignored " + std::to_string(degenerate_count) +
                           " degenerate triangles and used +Y fallback normals for " +
                           std::to_string(fallback_count) + " vertices",
                       state.context);
    } else {
        add_diagnostic(state.import_state.diagnostics, ModelLoadDiagnosticCategory::geometry,
                       ModelLoadDiagnosticCode::generated_normals, prefix, state.context);
    }
    return {};
}

[[nodiscard]] Result<void> import_normals(PrimitiveBuildState& state)
{
    Result<NormalImportOutcome> outcome = import_authored_normals(state);
    if (!outcome) {
        return outcome.error();
    }
    return generate_normal_fallback(state, outcome.value());
}

[[nodiscard]] Result<void> import_tangents(PrimitiveBuildState& state)
{
    const Result<TangentImportOutcome> authored = import_authored_tangents(state);
    if (!authored) {
        return authored.error();
    }
    if (authored.value() == TangentImportOutcome::unusable) {
        add_diagnostic(
            state.import_state.diagnostics, ModelLoadDiagnosticCategory::geometry,
            ModelLoadDiagnosticCode::normal_map_fallback,
            "Ignored unusable authored tangents; runtime preparation can generate replacements "
            "when the material requires tangent-space normal mapping",
            state.context);
    }
    state.data.indices = state.indices;
    // Material import validates each texture mapping and reports a disabled
    // normal slot when its UV set is absent. Do not duplicate that diagnostic.
    return {};
}

[[nodiscard]] Result<void> account_converted_vertices(PrimitiveBuildState& state)
{
    if (!checked_add(state.import_state.converted_vertices,
                     static_cast<std::uint64_t>(state.data.positions.size()),
                     maximum_imported_vertices)) {
        return Error{ErrorCode::resource_limit_exceeded,
                     "Converted geometry exceeds the document vertex limit"};
    }
    return {};
}

[[nodiscard]] Result<void> store_primitive(PrimitiveBuildState& state, ImportedMesh& result)
{
    if (!result.mesh.has_value()) {
        const Result<MeshId> created = state.import_state.builder.create_mesh(
            state.mesh.name != nullptr ? std::string_view{state.mesh.name} : std::string_view{});
        if (!created) {
            return created.error();
        }
        result.mesh = created.value();
    }

    const Result<MaterialId> material =
        material_for(state.import_state, state.source.material, state.available_texcoords);
    if (!material) {
        return material.error();
    }

    const Result<PrimitiveId> primitive = state.import_state.builder.create_primitive(
        *result.mesh, material.value(), std::move(state.data));
    if (!primitive) {
        return primitive.error();
    }
    result.primitives[state.primitive_index] = primitive.value();
    ++result.primitive_count;
    return {};
}

[[nodiscard]] Result<void> import_primitive(ImportState& import_state, const cgltf_mesh& mesh,
                                            cgltf_size mesh_index, cgltf_size primitive_index,
                                            ImportedMesh& result)
{
    const cgltf_primitive& source = mesh.primitives[primitive_index];
    const std::string context = mesh_context(mesh, mesh_index, primitive_index);
    if (!supported_primitive_type(source.type)) {
        add_diagnostic(import_state.diagnostics, ModelLoadDiagnosticCategory::geometry,
                       ModelLoadDiagnosticCode::skipped_unsupported_primitive,
                       context + " uses unsupported points or lines geometry and was skipped",
                       context);
        return {};
    }
    PrimitiveBuildState state{import_state, mesh, source, mesh_index, primitive_index, context};
    if (const Result<void> positions = import_positions(state); !positions) {
        return positions.error();
    }
    if (const Result<void> indices = import_primitive_indices(state); !indices) {
        return indices.error();
    }
    if (const Result<void> texcoords = import_texcoords(state); !texcoords) {
        return texcoords.error();
    }

    diagnose_ignored_attributes(state);
    if (const Result<void> colors = import_colors(state); !colors) {
        return colors.error();
    }
    if (const Result<void> normals = import_normals(state); !normals) {
        return normals.error();
    }
    state.data.indices = state.indices;
    if (const Result<void> tangents = import_tangents(state); !tangents) {
        return tangents.error();
    }
    if (const Result<void> vertices = account_converted_vertices(state); !vertices) {
        return vertices.error();
    }
    return store_primitive(state, result);
}

[[nodiscard]] Result<ImportedMesh> import_mesh(ImportState& state, const cgltf_mesh& mesh,
                                               cgltf_size mesh_index)
{
    ImportedMesh result;
    result.primitives.resize(mesh.primitives_count);
    for (cgltf_size primitive_index = 0; primitive_index < mesh.primitives_count;
         ++primitive_index) {
        const Result<void> imported =
            import_primitive(state, mesh, mesh_index, primitive_index, result);
        if (!imported) {
            return imported.error();
        }
    }
    return result;
}

} // namespace elf3d::gltf::importer_detail
