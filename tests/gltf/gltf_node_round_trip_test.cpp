#include <elf3d/model.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>

namespace {

[[nodiscard]] bool check_node_edit(elf3d::Document& document)
{
    const auto node = document.node_at(0).value();
    const auto revision = document.revision();
    auto moved = node.local_matrix;
    moved.elements[12] += 0x1p-20;
    return document.set_node_matrix(node.id, moved) && document.revision() != revision &&
           document.node_at(0).value().local_matrix == moved &&
           document.set_node_matrix(node.id, node.local_matrix);
}

[[nodiscard]] bool same_nodes(elf3d::DocumentView original, elf3d::DocumentView reopened)
{
    if (reopened.node_count() != original.node_count())
        return false;
    for (std::size_t i = 0; i < original.node_count(); ++i) {
        if (reopened.node_at(i).value().local_matrix != original.node_at(i).value().local_matrix)
            return false;
    }
    return true;
}

[[nodiscard]] int verify_cycles(const std::filesystem::path& directory, elf3d::DocumentView view)
{
    for (const std::string extension : {".gltf", ".glb"}) {
        auto cloned = elf3d::clone_document(view);
        if (!cloned)
            return 86;
        if (!check_node_edit(cloned.value()))
            return 91;
        for (int cycle = 0; cycle < 5; ++cycle) {
            const auto output = directory / ("cycle" + std::to_string(cycle) + extension);
            if (!elf3d::save_document(output.string(), cloned.value().view()))
                return 87;
            auto reopened = elf3d::load_document(output.string());
            if (!reopened || !same_nodes(view, reopened.value().document.view()))
                return 88;
            cloned.value() = std::move(reopened.value().document);
        }
    }
    return 0;
}

[[nodiscard]] int check_loaded_nodes(const std::filesystem::path& directory,
                                     const std::filesystem::path& source)
{
    const auto original = elf3d::load_document(source.string());
    if (!original || original.value().document.node_count() != 7)
        return 83;
    const auto& issues = original.value().report.diagnostics;
    if (std::none_of(issues.begin(), issues.end(), [](const auto& issue) {
            return issue.code == elf3d::ModelLoadDiagnosticCode::skipped_invalid_transform;
        }))
        return 90;
    const auto view = original.value().document.view();
    constexpr double step = 0x1p-20;
    for (std::size_t i = 0; i < 4; ++i) {
        if (view.node_at(i).value().local_matrix.elements[12] !=
            64.0 + (i % 2 == 0 ? step : 2 * step))
            return 84;
    }
    const auto tiny = view.node_at(4).value().local_matrix;
    if (tiny.elements[0] != 1.0000000000000002 || tiny.elements[12] != 1e-40)
        return 85;
    return verify_cycles(directory, view);
}

} // namespace

int verify_node_precision(const std::filesystem::path& directory, std::string_view model)
{
    std::string fixture{model};
    const auto start = fixture.find(R"("nodes":)");
    fixture.replace(start, fixture.find(R"("scene":0)", start) - start, R"json(
    "nodes":[
      {"scale":[1,0,1]},
      {"mesh":0,"matrix":[1,0,0,0,0,1,0,0,0,0,1,0,64.00000095367431640625,0,0,1]},
      {"mesh":0,"matrix":[1,0,0,0,0,1,0,0,0,0,1,0,64.0000019073486328125,0,0,1]},
      {"mesh":0,"translation":[64.00000095367431640625,0,0]},
      {"mesh":0,"translation":[64.0000019073486328125,0,0]},
      {"matrix":[1.0000000000000002,0,0,0,0,1,0,0,0,0,1,0,1e-40,0,0,1]},
      {"rotation":[0,0,0.6,0.8],"scale":[-2,3,0.5],"children":[7]},
      {"mesh":0,"translation":[4,5,6],"rotation":[0,0,1,0],"scale":[2,1,2]}
    ],"scenes":[{"nodes":[0,1,2,3,4,5,6]}],)json");
    const auto source = directory / "precise.gltf";
    {
        std::ofstream stream{source, std::ios::binary};
        if (!(stream << fixture))
            return 82;
    }
    return check_loaded_nodes(directory, source);
}
