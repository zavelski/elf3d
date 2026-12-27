#include "gltf_import_test_support.h"

#include <algorithm>
#include <array>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>

namespace {
using namespace elf3d;
using namespace elf3d::gltf::import_tests;

constexpr std::string_view fixture = R"json({
"asset":{"version":"2.0"},
"extensionsUsed":["KHR_materials_transmission","KHR_materials_volume","KHR_materials_clearcoat","KHR_materials_specular","KHR_materials_ior","KHR_texture_transform","EXT_material_note"],
"extensionsRequired":["KHR_materials_transmission","KHR_materials_volume","KHR_materials_clearcoat","KHR_materials_specular","KHR_materials_ior"],
"buffers":[{"uri":"geometry.bin","byteLength":96}],
"bufferViews":[{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":36},{"buffer":0,"byteOffset":72,"byteLength":24}],
"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},{"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},{"bufferView":2,"componentType":5126,"count":3,"type":"VEC2"}],
"images":[{"uri":"image.png"}],"samplers":[{"magFilter":9728,"minFilter":9987,"wrapS":33648,"wrapT":33071}],"textures":[{"source":0,"sampler":0}],
"materials":[{"name":"optical","alphaMode":"OPAQUE","extras":{"note":"retained"},"normalTexture":{"index":0},"extensions":{
"KHR_materials_ior":{"ior":0},
"KHR_materials_specular":{"specularFactor":0.25,"specularColorFactor":[30,2,0.5],"specularTexture":{"index":0,"texCoord":1},"specularColorTexture":{"index":0}},
"KHR_materials_transmission":{"transmissionFactor":0.8,"transmissionTexture":{"index":0,"texCoord":1,"extensions":{"KHR_texture_transform":{"offset":[0.25,0.5],"scale":[-2,3],"rotation":0.5}}}},
"KHR_materials_volume":{"thicknessFactor":1,"thicknessTexture":{"index":0,"texCoord":1},"attenuationDistance":0.3,"attenuationColor":[0.0078431377,0.0078431377,0.0078431377]},
"KHR_materials_clearcoat":{"clearcoatFactor":0.7,"clearcoatRoughnessFactor":0.2,"clearcoatTexture":{"index":0},"clearcoatRoughnessTexture":{"index":0,"texCoord":1},"clearcoatNormalTexture":{"index":0,"texCoord":1,"scale":0.4}},
"EXT_material_note":{"value":9007199254740993}}}],
"meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2,"TEXCOORD_1":2},"material":0}]}],
"nodes":[{"mesh":0,"matrix":[0.3048,0,0,0,0.1,0.3048,0,0,0,0,-0.3048,0,0,0,0,1]}],"scenes":[{"nodes":[0]}],"scene":0
})json";

bool verify_optical_factors(const ModelMaterialDescription& m)
{
    const std::array<bool, 10> equal{m.ior == 0,
                                     m.alpha_mode == AlphaMode::opaque,
                                     m.specular_color_factor.x == 30,
                                     m.specular_factor == .25F,
                                     m.transmission->factor == .8F,
                                     m.volume->thickness_factor == 1,
                                     m.volume->attenuation_distance == .3F,
                                     m.clearcoat->factor == .7F,
                                     m.clearcoat->roughness_factor == .2F,
                                     m.clearcoat->normal_scale == .4F};
    return std::all_of(equal.begin(), equal.end(), [](bool value) { return value; });
}
bool verify_optical_mappings(const ModelMaterialDescription& m)
{
    const auto& mapping = m.transmission->texture_mapping;
    if (mapping.texcoord_set != 1 || mapping.transform.offset != Float2{0.25F, 0.5F} ||
        mapping.transform.scale != Float2{-2, 3} || mapping.transform.rotation_radians != 0.5F ||
        m.specular_texture_mapping.texcoord_set != 1 ||
        m.clearcoat->normal_texture_mapping.texcoord_set != 1)
        return false;
    return true;
}
bool verify_optical_textures(const Document& document, const ModelMaterialDescription& m)
{
    const std::array<TextureId, 7> slots{m.specular_texture,         m.specular_color_texture,
                                         m.transmission->texture,    m.volume->thickness_texture,
                                         m.clearcoat->texture,       m.clearcoat->roughness_texture,
                                         m.clearcoat->normal_texture};
    for (auto texture : slots) {
        if (!texture.is_valid() || texture != m.normal_texture || !document.texture(texture))
            return false;
    }
    return true;
}

bool verify_preserved_optical_metadata(ModelJsonMetadataView metadata)
{
    for (const auto& extension : metadata.extensions)
        if (extension.name == "EXT_material_note" &&
            extension.data.find("9007199254740993") != std::string::npos)
            return true;
    return false;
}

bool verify(const Document& document)
{
    if (validate_document(document.view()).has_errors())
        return false;
    auto view = document.material_at(0);
    if (!view)
        return false;
    const auto& m = view.value().description;
    if (!m.transmission || !m.volume || !m.clearcoat || !view.value().metadata.extras_json)
        return false;
    if (!verify_optical_factors(m))
        return false;
    if (!verify_optical_textures(document, m))
        return false;
    if (!verify_optical_mappings(m))
        return false;
    return verify_preserved_optical_metadata(view.value().metadata);
}
struct SheenCase {
    std::string_view material;
    bool referenced = true;
    bool retained = false;
    bool required = false;
    bool warning = false;
};

[[nodiscard]] bool sheen_case_matches(const std::filesystem::path& path, const SheenCase& test)
{
    const auto loaded =
        elf3d::load_document(path.string(), {.preserve_unreferenced_data = test.retained});
    if (test.required) {
        return !loaded && loaded.error().code() == elf3d::ErrorCode::unsupported_required_extension;
    }
    if (!loaded) {
        return false;
    }
    const auto count =
        std::ranges::count_if(loaded.value().report.diagnostics, [](const auto& diagnostic) {
            return diagnostic.code == elf3d::ModelLoadDiagnosticCode::material_fallback &&
                   diagnostic.source_context == "KHR_materials_sheen";
        });
    return count == (test.warning ? 1 : 0);
}

[[nodiscard]] int test_sheen_diagnostics(const TemporaryDirectory& temporary)
{
    constexpr std::string_view active =
        R"({"extensions":{"KHR_materials_sheen":{"sheenColorFactor":[0,0.5,0]}}})";
    constexpr std::array cases{
        SheenCase{R"({})"},
        SheenCase{R"({"extensions":{"KHR_materials_sheen":{}}})"},
        SheenCase{
            R"({"extensions":{"KHR_materials_sheen":{"sheenColorTexture":{"index":0},"sheenRoughnessFactor":1}}})"},
        SheenCase{
            R"({"extensions":{"KHR_materials_sheen":{"sheenColorFactor":[0,0,0],"sheenColorTexture":{"index":0},"sheenRoughnessTexture":{"index":0}}}})"},
        SheenCase{active, true, false, false, true},
        SheenCase{active, false},
        SheenCase{active, false, true, false, true},
        SheenCase{R"({"extensions":{"KHR_materials_sheen":{}}})", true, false, true},
    };
    const auto path = temporary.path() / "sheen.gltf";
    if (!write_bytes(temporary.path() / "sheen.bin", triangle_positions()) ||
        !write_bytes(temporary.path() / "sheen.png", std::as_bytes(std::span{asymmetric_png}))) {
        return 1;
    }
    for (std::size_t index = 0; index < cases.size(); ++index) {
        const auto& test = cases[index];
        auto json = simple_triangle_json("\"uri\":\"sheen.bin\",\"byteLength\":36");
        json.insert(json.find("\"buffers\""),
                    "\"extensionsUsed\":[\"KHR_materials_sheen\"],\"materials\":[" +
                        std::string{test.material} +
                        R"(],"images":[{"uri":"sheen.png"}],"textures":[{"source":0}],)");
        if (test.referenced) {
            json.insert(json.find("\"attributes\""), "\"material\":0,");
        }
        if (test.required) {
            json.insert(json.find("\"buffers\""),
                        "\"extensionsRequired\":[\"KHR_materials_sheen\"],");
        }
        if (!write_text(path, json)) {
            return 2;
        }
        if (!sheen_case_matches(path, test)) {
            return 10 + static_cast<int>(index);
        }
    }
    return 0;
}

} // namespace

int verify_missing_optical_uv(const std::filesystem::path& input)
{
    // Both primitives share the source material. Only the second lacks UV1.
    std::string missing{fixture};
    constexpr std::string_view primitive = "{\"attributes\":{\"POSITION\":0,\"NORMAL\":1,"
                                           "\"TEXCOORD_0\":2,\"TEXCOORD_1\":2},\"material\":0}";
    std::string fallback_primitive{primitive};
    constexpr std::string_view uv1 = ",\"TEXCOORD_1\":2";
    fallback_primitive.erase(fallback_primitive.find(uv1), uv1.size());
    missing.replace(missing.find(primitive), primitive.size(),
                    std::string{primitive} + "," + fallback_primitive);
    if (!write_text(input, missing))
        return 6;
    auto fallback = load_document(input.string());
    if (!fallback)
        return 7;
    if (!verify(fallback.value().document))
        return 7;
    const auto fallback_material = fallback.value().document.material_at(1);
    if (!fallback_material)
        return 7;
    const auto material = fallback_material.value().description;
    if (material.transmission->texture.is_valid() ||
        material.volume->thickness_texture.is_valid() || material.specular_texture.is_valid() ||
        material.clearcoat->normal_texture.is_valid() ||
        !material.specular_color_texture.is_valid())
        return 8;
    return 0;
}
int verify_optical_roundtrips(const Document& document, const std::filesystem::path& directory)
{
    for (auto suffix : {".gltf", ".glb"}) {
        auto output = directory / (std::string{"roundtrip"} + suffix);
        if (!save_document(output.string(), document.view()))
            return 4;
        auto reimported = load_document(output.string());
        if (!reimported || !verify(reimported.value().document))
            return 5;
    }
    return 0;
}

int verify_optical_defaults(const std::filesystem::path& input)
{
    std::string source{fixture};
    constexpr std::string_view normal =
        ",\"clearcoatNormalTexture\":{\"index\":0,\"texCoord\":1,\"scale\":0.4}";
    source.erase(source.find(normal), normal.size());
    if (!write_text(input, source))
        return 9;
    auto loaded = load_document(input.string());
    if (!loaded)
        return 9;
    const auto material = loaded.value().document.material_at(0);
    if (!material || !material.value().description.clearcoat)
        return 9;
    return material.value().description.clearcoat->normal_scale == 1.0F ? 0 : 9;
}

bool has_no_material_fallbacks(const ModelLoadReport& report)
{
    for (const auto& diagnostic : report.diagnostics)
        if (diagnostic.code == ModelLoadDiagnosticCode::material_fallback)
            return false;
    return true;
}

bool verify_coat_presence(DocumentView document, bool present, float roughness)
{
    const auto coat = document.material_at(0).value().description.clearcoat;
    if (!coat)
        return !present;
    return present && coat->factor == 0 && coat->roughness_factor == roughness &&
           coat->normal_scale == 1 && !coat->texture.is_valid() &&
           !coat->roughness_texture.is_valid() && !coat->normal_texture.is_valid();
}

bool verify_coat_json_case(std::string_view path, std::string_view replacement, bool present,
                           float roughness)
{
    std::string source{fixture};
    constexpr std::string_view key = "\"KHR_materials_clearcoat\":";
    const auto first = source.find(key);
    const auto last = source.find(",\n\"EXT_material_note\"", first);
    if (present)
        source.replace(first + key.size(), last - first - key.size(), replacement);
    else
        source.erase(first, last - first + 1);
    if (!write_text(std::string{path}, source))
        return false;
    const auto loaded = load_document(path);
    if (!loaded || !verify_coat_presence(loaded.value().document.view(), present, roughness))
        return false;
    for (auto suffix : {".glb", ".gltf"}) {
        const auto output = std::string{path} + "-coat" + suffix;
        if (!save_document(output, loaded.value().document.view()))
            return false;
        const auto reopened = load_document(output);
        if (!reopened ||
            !verify_coat_presence(reopened.value().document.view(), present, roughness))
            return false;
    }
    return true;
}

bool verify_coat_json_presence(std::string_view path)
{
    return verify_coat_json_case(path, "", false, 0) &&
           verify_coat_json_case(path, "{}", true, 0) &&
           verify_coat_json_case(path, R"({"clearcoatFactor":0,"clearcoatRoughnessFactor":0})",
                                 true, 0) &&
           verify_coat_json_case(path, R"({"clearcoatFactor":0,"clearcoatRoughnessFactor":1})",
                                 true, 1);
}

int verify_optical_fallbacks(std::string_view path)
{
    if (const auto defaults = verify_optical_defaults(std::string{path}))
        return defaults;
    if (const auto missing = verify_missing_optical_uv(std::string{path}))
        return missing;
    return verify_coat_json_presence(path) ? 0 : 10;
}

bool imported_base_color_matches(const LoadedDocument& loaded, bool repaired)
{
    const auto material = loaded.document.material_at(0);
    return verify(loaded.document) && material &&
           material.value().description.base_color == Color4{1, 0, 0.5F, 1} &&
           has_no_material_fallbacks(loaded.report) != repaired;
}

int verify_imported_base_color_range(const std::filesystem::path& input)
{
    constexpr std::array values{std::string_view{"[524947,-2,0.5,1.5]"},
                                std::string_view{"[1,0,0.5,1]"},
                                std::string_view{"[1e1000,0,0.5,1]"}};
    for (const auto value : values) {
        std::string source{fixture};
        constexpr std::string_view marker = "\"name\":\"optical\"";
        source.insert(source.find(marker) + marker.size(),
                      ",\"pbrMetallicRoughness\":{\"baseColorFactor\":" + std::string{value} + "}");
        if (!write_text(input, source))
            return 11;
        const auto loaded = load_document(input.string());
        if (value == values.back()) {
            if (loaded)
                return 12;
            continue;
        }
        if (!loaded || !imported_base_color_matches(loaded.value(), value == values.front()))
            return 13;
        const auto output = input.string() + "-color.glb";
        if (!save_document(output, loaded.value().document.view()))
            return 14;
        const auto reopened = load_document(output);
        if (!reopened || !imported_base_color_matches(reopened.value(), false))
            return 15;
    }
    return 0;
}

namespace {
bool write_optical_fixture(const std::filesystem::path& input)
{
    return write_text(input, fixture) &&
           write_bytes(input.parent_path() / "geometry.bin", textured_geometry()) &&
           write_bytes(input.parent_path() / "image.png", std::as_bytes(std::span{asymmetric_png}));
}

bool has_baked_binding(const Document& document)
{
    const auto material = document.material_at(0);
    if (!material)
        return false;
    const auto& binding = material.value().description.lightmap;
    if (!binding || binding->intensity != 1600 || binding->texcoord_set != 1 ||
        binding->texture != material.value().description.normal_texture ||
        !document.texture(binding->texture))
        return false;
    return std::ranges::none_of(material.value().metadata.extensions, [](const auto& extension) {
        return extension.name == "KHR_lightmap";
    });
}

int verify_invalid_lightmaps(const std::filesystem::path& input, const std::string& source)
{
    const auto start = source.find("\"lightmapTexture\":");
    for (const auto& [key, bad] : std::array{std::pair{"\"index\":0", "\"index\":1"},
                                             std::pair{"\"texCoord\":1", "\"texCoord\":2"},
                                             std::pair{"\"intensity\":1600", "\"intensity\":-1"}}) {
        auto malformed = source;
        malformed.replace(source.find(key, start), std::string_view{key}.size(), bad);
        if (!write_text(input, malformed) || load_document(input.string()))
            return 45;
    }
    return 0;
}

int verify_lightmap(const std::filesystem::path& input)
{
    std::string source{fixture};
    source.insert(source.find("\"extensionsUsed\":[") +
                      std::string_view{"\"extensionsUsed\":["}.size(),
                  "\"KHR_lightmap\",");
    source.insert(
        source.find("\"KHR_materials_ior\":{"),
        R"("KHR_lightmap":{"lightmapTexture":{"index":0,"texCoord":1},"intensity":1600},)");
    if (!write_text(input, source))
        return 40;
    const auto loaded = load_document(input.string());
    if (!loaded || !has_baked_binding(loaded.value().document))
        return 41;
    const auto cloned = snapshot_document(loaded.value().document.view());
    if (!cloned || !has_baked_binding(cloned.value()))
        return 42;
    const auto output = input.string() + "-baked.glb";
    if (!save_document(output, cloned.value().view()))
        return 43;
    const auto saved = load_document(output);
    if (!saved || !has_baked_binding(saved.value().document))
        return 44;

    return verify_invalid_lightmaps(input, source);
}
} // namespace

int elf3d_gltf_optical_material_test()
{
    TemporaryDirectory temporary;
    auto input = temporary.path() / "optical.gltf";
    if (!write_optical_fixture(input))
        return 1;
    auto loaded = load_document(input.string());
    if (!loaded || !verify(loaded.value().document))
        return 2;
    if (!has_no_material_fallbacks(loaded.value().report))
        return 3;
    if (const auto roundtrip = verify_optical_roundtrips(loaded.value().document, temporary.path()))
        return roundtrip;
    if (const auto fallbacks = verify_optical_fallbacks(input.string()))
        return fallbacks;
    if (const auto lightmap = verify_lightmap(input))
        return lightmap;
    if (const auto color = verify_imported_base_color_range(input))
        return color;
    std::cout << "Optical material glTF/GLB persistence, required extensions, metadata and UV "
                 "fallback passed\n";
    return test_sheen_diagnostics(temporary);
}
