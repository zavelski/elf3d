#include "importer_internal.hpp"
#include "json_document.h"

#include <array>
#include <charconv>
#include <cmath>
#include <math/math.h>
#include <optional>
#include <span>
#include <string_view>

namespace elf3d::gltf::importer_detail {
namespace {

[[nodiscard]] bool read_components(std::string_view source, std::span<double> destination)
{
    json::SourceCursor values{source};
    for (double& component : destination) {
        const auto item = values.next();
        if (!item || !item.value())
            return false;
        const auto token = item.value()->value;
        const auto end = token.data() + token.size();
        const auto number = std::from_chars(token.data(), end, component);
        if (number.ec != std::errc{} || number.ptr != end || !std::isfinite(component))
            return false;
    }
    const auto end = values.next();
    return end && !end.value();
}

struct NodeTrs {
    std::array<double, 3> translation{};
    std::array<double, 4> rotation{0, 0, 0, 1};
    std::array<double, 3> scale{1, 1, 1};

    [[nodiscard]] bool read(const json::SourceItem& field)
    {
        if (field.key == "translation")
            return read_components(field.value, translation);
        if (field.key == "rotation")
            return read_components(field.value, rotation);
        if (field.key == "scale")
            return read_components(field.value, scale);
        return true;
    }
};

} // namespace

Result<std::string_view> node_array(const cgltf_data& data)
{
    if (data.json) {
        json::SourceCursor root{{data.json, data.json_size}};
        for (;;) {
            const auto field = root.next();
            if (!field)
                return field.error();
            if (!field.value())
                break;
            if (field.value()->key == "nodes")
                return field.value()->value;
        }
    }
    return Error{ErrorCode::malformed_gltf, "Missing source JSON for node transforms"};
}

std::optional<Double4x4> source_transform(std::string_view source)
{
    NodeTrs trs;
    json::SourceCursor fields{source};
    for (;;) {
        const auto field = fields.next();
        if (!field)
            return std::nullopt;
        if (!field.value())
            return math::node_matrix(trs.translation, trs.rotation, trs.scale);
        if (field.value()->key == "matrix") {
            Double4x4 result;
            if (!read_components(field.value()->value, result.elements))
                return std::nullopt;
            return result;
        }
        if (!trs.read(*field.value()))
            return std::nullopt;
    }
}

} // namespace elf3d::gltf::importer_detail
