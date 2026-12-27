#include <elf3d/model_write.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace {
using namespace elf3d;
constexpr std::uint32_t corners = 9003;
[[nodiscard]] Float3 point(std::uint32_t index)
{
    return {static_cast<float>(index / 3) + (index % 3 == 2 ? 1.0F : 0.0F),
            index % 3 == 1 ? 1.0F : 0.0F, 0};
}
[[nodiscard]] Document
fixture(std::optional<ModelImageDescription> image_description = std::nullopt, unsigned variant = 0)
{
    Document document;
    const auto scene = document.create_scene("Writer scene").value();
    const auto mesh = document.create_mesh("Writer mesh").value();
    const auto node = document.create_node("Writer node").value();
    std::array<std::byte, 64 * 32 * 4> pixels;
    for (std::size_t i = 0; i < pixels.size(); ++i)
        pixels[i] = static_cast<std::byte>((i + variant) % 251);
    const auto image = document
                           .create_image(image_description.value_or(
                               ModelImageDescription{64, 32, PixelFormat::rgba8_unorm, pixels}))
                           .value();
    const auto sampler = document.create_sampler().value();
    const auto texture = document.create_texture({image, sampler}).value();
    ModelMaterialDescription description;
    description.base_color_texture = texture;
    const auto material = document.create_material(description).value();
    PrimitiveData data;
    data.positions.resize(corners + 1); // One retained unused vertex.
    data.normals.assign(corners + 1, {0, 0, 1});
    data.texcoord0.assign(corners + 1, {0.25F, 0.75F});
    data.indices.resize(corners);
    for (std::uint32_t i = 0; i <= corners; ++i)
        data.positions[i] = point(i);
    data.positions[corners - 1].z = static_cast<float>(variant);
    for (std::uint32_t i = 0; i < corners; ++i)
        data.indices[i] = i;
    if (!document.create_primitive(mesh, material, std::move(data)) ||
        !document.set_node_mesh(node, mesh) || !document.add_scene_root(scene, node))
        return Document{};
    return document;
}
[[nodiscard]] bool matches_pixels(DocumentView document, unsigned variant = 0)
{
    const auto image = document.image_at(0).value();
    if (image.width != 64 || image.height != 32 || image.pixels.size() != 64 * 32 * 4)
        return false;
    for (std::size_t i = 0; i < image.pixels.size(); ++i) {
        if (image.pixels[i] != static_cast<std::byte>((i + variant) % 251))
            return false;
    }
    return true;
}
[[nodiscard]] bool matches_fixture(DocumentView document)
{
    const auto primitive = document.primitive_at(0).value();
    if (primitive.data.positions.size() != corners + 1 || primitive.data.indices.size() != corners)
        return false;
    for (std::uint32_t i = 0; i < corners; ++i) {
        if (primitive.data.positions[i] != point(i) || primitive.data.indices[i] != i)
            return false;
    }
    return primitive.data.positions.back() == point(corners) && matches_pixels(document);
}
[[nodiscard]] bool step(ModelFileWriter& writer, const ModelWriteSource& source,
                        DocumentView document,
                        std::size_t packet_capacity = model_write_packet_capacity)
{
    if (const auto request = writer.input_request()) {
        std::vector<std::byte> packet(packet_capacity);
        const auto read = source.read(document, *request, packet);
        if (!read) {
            std::fprintf(stderr, "writer source read: %s\n", read.error().message());
            return false;
        }
        const auto provided = writer.provide(std::span{packet}.first(read.value()));
        if (!provided)
            std::fprintf(stderr, "writer provide: %s\n", provided.error().message());
        return provided.has_value();
    }
    return writer.advance().has_value();
}
[[nodiscard]] bool successful(ModelFileWriter& writer)
{
    auto outcome = writer.take_outcome();
    if (!outcome || !outcome.value().committed || outcome.value().cancelled ||
        outcome.value().error || outcome.value().cleanup_error)
        return false;
    return !writer.take_outcome() && !writer.advance() && writer.discard().has_value();
}
[[nodiscard]] bool reload_fixture(const std::filesystem::path& path)
{
    const auto loaded = load_document(path.string());
    return loaded && matches_fixture(loaded.value().document.view());
}
[[nodiscard]] bool write_without_source_during_staging(const std::filesystem::path& path)
{
    auto document = fixture();
    const auto source = ModelWriteSource::create(document.view()).value();
    auto writer = ModelFileWriter::create(path.string(), source).value();
    bool disposed = false;
    unsigned requests = 0;
    for (unsigned steps = 0; steps < 10000 && !writer.ready(); ++steps) {
        if (writer.progress().phase == ModelWritePhase::json) {
            document = Document{};
            disposed = true;
        }
        requests += writer.input_request().has_value() ? 1U : 0U;
        if (!step(writer, source, document.view()))
            return false;
    }
    if (!disposed || requests < 5 || !writer.ready())
        return false;
    return successful(writer) && reload_fixture(path);
}
[[nodiscard]] bool cancelled(ModelFileWriter& writer)
{
    if (!writer.advance({.cancel_requested = true}) || !writer.ready())
        return false;
    const auto outcome = writer.take_outcome();
    return outcome && !outcome.value().committed && outcome.value().cancelled &&
           !outcome.value().error && !outcome.value().cleanup_error;
}
[[nodiscard]] bool stage_document(ModelFileWriter& writer, const std::filesystem::path& path,
                                  DocumentView document, ModelWriteOptions options)
{
    const auto source = ModelWriteSource::create(document).value();
    auto created = ModelFileWriter::create(path.string(), source, options);
    if (!created)
        return false;
    writer = std::move(created).value();
    if (writer.plan_replacements())
        return false;
    for (unsigned i = 0; i < 10000; ++i) {
        if (writer.progress().phase == ModelWritePhase::json)
            return true;
        if (!step(writer, source, document))
            return false;
    }
    return false;
}
[[nodiscard]] bool stage_fixture(ModelFileWriter& writer, const std::filesystem::path& path)
{
    auto document = fixture();
    return stage_document(writer, path, document.view(), {});
}
[[nodiscard]] bool finish_planned(ModelFileWriter& writer)
{
    for (unsigned i = 0; i < 10000 && !writer.ready(); ++i)
        if (!writer.advance())
            return false;
    return writer.ready();
}
[[nodiscard]] bool write_marker(const std::filesystem::path& path)
{
    std::ofstream out{path, std::ios::binary};
    out << "keep";
    out.close();
    return out.good();
}
[[nodiscard]] bool marker_intact(const std::filesystem::path& path)
{
    std::ifstream in{path, std::ios::binary};
    std::string first;
    return (in >> first) && first == "keep" && in.eof();
}
[[nodiscard]] bool new_model(const std::filesystem::path& path)
{
    ModelFileWriter writer;
    if (!stage_fixture(writer, path))
        return false;
    const auto plan = writer.plan_replacements();
    if (!plan || !plan.value().empty() || writer.plan_replacements())
        return false;
    return finish_planned(writer) && successful(writer) && reload_fixture(path);
}
[[nodiscard]] bool fresh_destination(const std::filesystem::path& dir)
{
    const auto path = dir / "shared.GlTf";
    std::error_code error;
    std::filesystem::remove(path, error);
    if (error)
        return false;
    constexpr std::array names{"shared.bin", "shared-1.bin", "shared.image_0.png",
                               "shared.image_0-1.png"};
    for (const auto* name : names)
        if (!write_marker(dir / name))
            return false;
    if (!new_model(path))
        return false;
    for (const auto* name : names)
        if (!marker_intact(dir / name))
            return false;
    return true;
}
[[nodiscard]] bool replacement_list(const std::filesystem::path& dir)
{
    const auto path = dir / "existing.GLTF";
    auto document = fixture();
    if (!save_document(path.string(), document.view()))
        return false;
    ModelFileWriter writer;
    if (!stage_fixture(writer, path))
        return false;
    const auto plan = writer.plan_replacements();
    if (!plan || plan.value().size() != 1 || plan.value().front() != path.string())
        return false;
    return cancelled(writer) && reload_fixture(path);
}
[[nodiscard]] bool prepare_destination(const std::filesystem::path& path,
                                       const std::filesystem::path& buffer, bool existed)
{
    if (existed) {
        auto document = fixture();
        return save_document(path.string(), document.view()).has_value();
    }
    std::error_code error;
    std::filesystem::remove(path, error);
    if (error)
        return false;
    std::filesystem::remove(buffer, error);
    return !error;
}
[[nodiscard]] bool rejected_publication(ModelFileWriter& writer)
{
    if (!finish_planned(writer))
        return false;
    const auto result = writer.take_outcome();
    return result && result.value().error && !result.value().committed;
}
[[nodiscard]] bool destination_changed(const std::filesystem::path& dir, bool existed)
{
    const auto path = dir / "changed.gltf";
    const auto buffer = dir / "changed.bin";
    if (!prepare_destination(path, buffer, existed))
        return false;
    ModelFileWriter writer;
    if (!stage_fixture(writer, path))
        return false;
    const auto plan = writer.plan_replacements();
    if (!plan || plan.value().empty() == existed || !write_marker(buffer))
        return false;
    return rejected_publication(writer) && marker_intact(buffer) &&
           std::filesystem::exists(path) == existed;
}

[[nodiscard]] std::string fixture_bytes(const std::filesystem::path& path)
{
    std::ifstream input{path, std::ios::binary};
    return {std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
}

[[nodiscard]] bool move_resource(const std::filesystem::path& dir, std::string& json,
                                 const std::string& suffix)
{
    const auto offset = json.find("other" + suffix);
    if (offset == std::string::npos)
        return false;
    json.replace(offset, 5, "room");
    std::error_code error;
    std::filesystem::rename(dir / ("other" + suffix), dir / ("room" + suffix), error);
    return !error;
}

[[nodiscard]] bool create_neighbor(const std::filesystem::path& dir, bool bin, bool png)
{
    std::error_code error;
    const auto path = dir / "other.gltf";
    auto other = fixture();
    if (!std::filesystem::create_directory(dir, error) ||
        !save_document(path.string(), other.view()))
        return false;
    auto json = fixture_bytes(path);
    if (bin && !move_resource(dir, json, ".bin"))
        return false;
    if (png && !move_resource(dir, json, ".image_0.png"))
        return false;
    std::ofstream output{path, std::ios::binary};
    output << json;
    output.close();
    return output.good() && reload_fixture(path);
}

using FileSnapshot = std::vector<std::pair<std::filesystem::path, std::string>>;
[[nodiscard]] FileSnapshot snapshot(const std::filesystem::path& dir)
{
    FileSnapshot files;
    for (const auto& entry : std::filesystem::directory_iterator{dir})
        files.emplace_back(entry.path(), fixture_bytes(entry.path()));
    return files;
}

[[nodiscard]] bool preserved(const FileSnapshot& files)
{
    for (const auto& [path, bytes] : files)
        if (bytes.empty() || fixture_bytes(path) != bytes)
            return false;
    return true;
}

[[nodiscard]] std::size_t file_count(const std::filesystem::path& dir)
{
    const std::filesystem::directory_iterator end;
    return static_cast<std::size_t>(std::distance(std::filesystem::directory_iterator{dir}, end));
}

[[nodiscard]] bool same_stamp_edit(const std::filesystem::path& dir)
{
    const auto path = dir / "existing.GLTF";
    const auto buffer = dir / "existing.bin";
    ModelFileWriter writer;
    if (!stage_fixture(writer, path) || !writer.plan_replacements())
        return false;
    const auto stamp = std::filesystem::last_write_time(buffer);
    auto bytes = fixture_bytes(buffer);
    if (bytes.empty())
        return false;
    bytes.back() ^= 1;
    std::ofstream out{buffer, std::ios::binary};
    out << bytes;
    out.close();
    std::error_code error;
    std::filesystem::last_write_time(buffer, stamp, error);
    return out.good() && !error && rejected_publication(writer) && fixture_bytes(buffer) == bytes;
}

[[nodiscard]] bool planned_save(const std::filesystem::path& path, DocumentView document,
                                ModelWriteOptions options, bool cancel)
{
    const bool replacing = std::filesystem::exists(path);
    ModelFileWriter writer;
    if (!stage_document(writer, path, document, options))
        return false;
    const auto plan = writer.plan_replacements();
    if (!plan || plan.value().size() != (replacing ? 1U : 0U))
        return false;
    if (replacing && plan.value().front() != path.string())
        return false;
    return cancel ? cancelled(writer) : finish_planned(writer) && successful(writer);
}

[[nodiscard]] bool sparse_names(const std::filesystem::path& dir)
{
    // fresh_destination reserved the standard names and suffix 1.
    std::error_code error;
    if (!std::filesystem::remove(dir / "shared-1.bin", error) ||
        !std::filesystem::remove(dir / "shared.image_0-1.png", error))
        return false;
    const auto path = dir / "shared.GlTf";
    auto document = fixture();
    const auto original = fixture_bytes(path);
    if (!planned_save(path, document.view(), {}, false) || fixture_bytes(path) != original)
        return false;
    // Both earlier slots now have identical bytes. Keep the existing links
    // so the two packages can still be moved independently.
    if (!std::filesystem::copy_file(dir / "shared-2.bin", dir / "shared-1.bin", error) ||
        !std::filesystem::copy_file(dir / "shared.image_0-2.png", dir / "shared.image_0-1.png",
                                    error))
        return false;
    return planned_save(path, document.view(), {}, false) && fixture_bytes(path) == original &&
           reload_fixture(path);
}

[[nodiscard]] bool matches_variant(DocumentView view, unsigned variant)
{
    const auto data = view.primitive_at(0).value().data;
    if (data.indices.size() != corners || !matches_pixels(view, variant))
        return false;
    for (std::uint32_t i = 0; i < corners; ++i) {
        auto expected = point(i);
        if (i == corners - 1)
            expected.z = static_cast<float>(variant);
        if (data.positions[data.indices[i]] != expected)
            return false;
    }
    return true;
}

[[nodiscard]] bool verify_pair(const std::filesystem::path& dir, const FileSnapshot& neighbor,
                               unsigned variant)
{
    const auto room = load_document((dir / "room.gltf").string());
    return room && matches_variant(room.value().document.view(), variant) && preserved(neighbor) &&
           reload_fixture(dir / "other.gltf") && file_count(dir) == (variant == 1 ? 6U : 8U);
}

[[nodiscard]] bool review_and_save(const std::filesystem::path& path, DocumentView document,
                                   ModelWriteOptions options)
{
    auto before = snapshot(path.parent_path());
    if (!planned_save(path, document, options, true) || !preserved(before) ||
        file_count(path.parent_path()) != before.size())
        return false;
    std::erase_if(before, [&](const auto& file) { return file.first == path; });
    return planned_save(path, document, options, false) && preserved(before);
}

[[nodiscard]] bool repeat_save(const std::filesystem::path& dir, const FileSnapshot& neighbor,
                               ModelWriteOptions options, unsigned variant)
{
    const auto path = dir / "room.gltf";
    auto document = fixture(std::nullopt, variant);
    for (unsigned attempt = 0; attempt < 2; ++attempt) {
        if (!review_and_save(path, document.view(), options) ||
            !verify_pair(dir, neighbor, variant))
            return false;
    }
    const auto reopened = load_document(path.string());
    return reopened && review_and_save(path, reopened.value().document.view(), options) &&
           verify_pair(dir, neighbor, variant);
}

[[nodiscard]] bool neighboring_models(const std::filesystem::path& owned)
{
    for (unsigned collision = 0; collision < 4; ++collision) {
        const auto prefix = "round-trip-";
        const auto dir = owned / (prefix + std::to_string(collision));
        if (!create_neighbor(dir, (collision & 1U) != 0, (collision & 2U) != 0))
            return false;
        const auto neighbor = snapshot(dir);
        ModelWriteOptions options;
        for (unsigned variant : {1U, 2U}) {
            if (!repeat_save(dir, neighbor, options, variant)) {
                std::fprintf(stderr, "FAIL %s%u save variant %u\n", prefix, collision, variant);
                return false;
            }
        }
    }
    return true;
}

[[nodiscard]] bool output_planning(const std::filesystem::path& owned)
{
    return neighboring_models(owned) && fresh_destination(owned) && sparse_names(owned) &&
           replacement_list(owned) && same_stamp_edit(owned) && destination_changed(owned, false) &&
           destination_changed(owned, true) &&
           write_without_source_during_staging(owned / "mixed.GlB");
}

[[nodiscard]] bool cancel_before_commit(const std::filesystem::path& path, bool during_staging)
{
    auto document = fixture();
    const auto source = ModelWriteSource::create(document.view()).value();
    auto writer = ModelFileWriter::create(path.string(), source).value();
    if (during_staging) {
        for (unsigned steps = 0;
             steps < 10000 && writer.progress().phase != ModelWritePhase::staging; ++steps) {
            if (!step(writer, source, document.view()))
                return false;
        }
        if (!writer.advance())
            return false;
    }
    if (!cancelled(writer))
        return false;
    const auto loaded = load_document(path.string());
    return loaded && matches_fixture(loaded.value().document.view());
}
[[nodiscard]] bool late_cancel(const std::filesystem::path& path)
{
    auto document = fixture();
    const auto source = ModelWriteSource::create(document.view()).value();
    auto writer = ModelFileWriter::create(path.string(), source).value();
    for (unsigned steps = 0; steps < 10000 && writer.progress().phase != ModelWritePhase::commit;
         ++steps) {
        if (!step(writer, source, document.view()))
            return false;
    }
    return writer.advance().has_value() && writer.advance({.cancel_requested = true}).has_value() &&
           writer.ready() && successful(writer);
}
[[nodiscard]] bool invalid_packets(const std::filesystem::path& path)
{
    auto document = fixture();
    const auto source = ModelWriteSource::create(document.view()).value();
    auto writer = ModelFileWriter::create(path.string(), source).value();
    const auto request = *writer.input_request();
    std::array<std::byte, model_write_packet_capacity> bytes;
    if (source.read(document.view(), request, std::span{bytes}.first(16)))
        return false;
    const auto read = source.read(document.view(), request, bytes);
    if (!read || writer.provide(std::span{bytes}.first(16)))
        return false;
    if (!writer.provide(std::span{bytes}.first(read.value())) ||
        writer.provide(std::span{bytes}.first(read.value())))
        return false;
    return cancelled(writer);
}
[[nodiscard]] bool failed_input(ModelFileWriter& writer, Error error)
{
    if (!writer.reject_input(error) || !writer.advance() || !writer.ready())
        return false;
    const auto outcome = writer.take_outcome();
    return outcome && outcome.value().error && !outcome.value().committed &&
           !outcome.value().cancelled;
}
[[nodiscard]] bool stale_source(const std::filesystem::path& path)
{
    auto document = fixture();
    const auto source = ModelWriteSource::create(document.view()).value();
    auto writer = ModelFileWriter::create(path.string(), source).value();
    const auto request = *writer.input_request();
    const auto node = document.node_at(0).value().id;
    Float4x4 matrix;
    matrix.elements[12] = 1;
    if (!document.set_node_matrix(node, matrix) || source.matches_document(document.view()))
        return false;
    std::array<std::byte, model_write_packet_capacity> bytes;
    bytes.fill(std::byte{0x55});
    const auto read = source.read(document.view(), request, bytes);
    if (read ||
        !std::all_of(bytes.begin(), bytes.end(), [](auto b) { return b == std::byte{0x55}; }))
        return false;
    return failed_input(writer, read.error());
}
[[nodiscard]] bool no_staging(const std::filesystem::path& directory)
{
    for (const auto& file : std::filesystem::directory_iterator{directory}) {
        if (file.path().filename().string().find(".elf3d-") != std::string::npos) {
            std::fprintf(stderr, "FAIL remaining file staging: %s\n",
                         file.path().filename().string().c_str());
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool image_output_matches(const std::filesystem::path& path,
                                        std::span<const std::byte> pixels,
                                        std::span<const std::byte> original_stream,
                                        bool preserve_stream)
{
    const auto reloaded = load_document(path.string());
    if (!reloaded)
        return false;
    const auto actual = reloaded.value().document.view().image_at(0).value();
    if (actual.width != 256 || actual.height != 192 ||
        !std::equal(pixels.begin(), pixels.end(), actual.pixels.begin(), actual.pixels.end()))
        return false;
    return !preserve_stream || std::equal(original_stream.begin(), original_stream.end(),
                                          actual.source_bytes.begin(), actual.source_bytes.end());
}

[[nodiscard]] bool changed_image_pixels(const std::filesystem::path& path,
                                        ModelWriteOptions options, std::size_t changed_byte)
{
    constexpr std::uint32_t width = 256, height = 192;
    std::vector<std::byte> pixels(width * height * 4);
    for (std::size_t i = 0; i < pixels.size(); ++i)
        pixels[i] = static_cast<std::byte>(i % 251);
    auto original = fixture(ModelImageDescription{width, height, PixelFormat::rgba8_unorm, pixels});
    auto seed = path;
    seed += ".source.glb";
    if (!save_document(seed.string(), original.view()))
        return false;
    original = Document{};
    auto loaded = load_document(seed.string());
    if (!loaded)
        return false;
    std::vector<std::byte> original_stream;
    Document changed;
    {
        const auto image = loaded.value().document.view().image_at(0).value();
        original_stream.assign(image.source_bytes.begin(), image.source_bytes.end());
        if (changed_byte < pixels.size())
            pixels[changed_byte] ^= std::byte{1};
        changed = fixture(ModelImageDescription{width, height, image.format, pixels,
                                                image.source_mime_type, image.source_bytes});
    }
    loaded.value().document = Document{};
    const auto source = ModelWriteSource::create(changed.view()).value();
    auto writer = ModelFileWriter::create(path.string(), source, options).value();
    for (unsigned steps = 0; steps < 10000 && !writer.ready(); ++steps) {
        if (!step(writer, source, changed.view(), model_write_packet_limit))
            return false;
    }
    if (!writer.ready() || !successful(writer))
        return false;
    return image_output_matches(path, pixels, original_stream, changed_byte == pixels.size());
}

struct WindowQueue {
    std::array<std::vector<std::byte>, 4> packets;
    std::array<std::size_t, 4> sizes{};
    std::optional<ModelWriteInputRequest> next;
    std::size_t queued = 0, first = 0;
};
[[nodiscard]] bool fill_windows(WindowQueue& queue, const ModelWriteSource& source,
                                DocumentView document)
{
    while (queue.next && queue.queued < queue.packets.size()) {
        const auto index = (queue.first + queue.queued) % queue.packets.size();
        const auto batch = source.read_window(document, *queue.next, queue.packets[index]);
        if (!batch)
            return false;
        queue.sizes[index] = batch.value().bytes;
        queue.next = batch.value().continuation;
        ++queue.queued;
    }
    return true;
}
[[nodiscard]] bool consume_window(WindowQueue& queue, ModelFileWriter& writer)
{
    if (!queue.queued)
        return false;
    const auto provided = writer.provide_window(
        std::span{queue.packets[queue.first]}.first(queue.sizes[queue.first]));
    if (!provided)
        return false;
    queue.first = (queue.first + 1) % queue.packets.size();
    --queue.queued;
    if (provided.value() == ModelWriteInputDisposition::restart) {
        queue.queued = 0;
        queue.next.reset();
    }
    return true;
}
[[nodiscard]] bool drive_windows(ModelFileWriter& writer, const ModelWriteSource& source,
                                 DocumentView document)
{
    WindowQueue queue;
    for (auto& packet : queue.packets)
        packet.resize(model_write_packet_limit);
    for (unsigned steps = 0; steps < 100000 && !writer.ready(); ++steps) {
        if (!queue.queued && !queue.next) {
            if (!writer.input_request()) {
                if (!writer.advance())
                    return false;
                continue;
            }
            queue.next = writer.input_request();
        }
        if (!fill_windows(queue, source, document))
            return false;
        if (!consume_window(queue, writer))
            return false;
    }
    return writer.ready() && successful(writer);
}
[[nodiscard]] bool window_output_matches(const std::filesystem::path& baseline,
                                         const std::filesystem::path& target)
{
    const auto expected = load_document(baseline.string());
    const auto actual = load_document(target.string());
    if (!expected || !actual || actual.value().document.primitive_count() != 3 ||
        !matches_pixels(actual.value().document.view()))
        return false;
    for (std::size_t index = 0; index < 3; ++index) {
        const auto a = expected.value().document.primitive_at(index).value().data;
        const auto b = actual.value().document.primitive_at(index).value().data;
        if (!std::equal(a.positions.begin(), a.positions.end(), b.positions.begin(),
                        b.positions.end()) ||
            !std::equal(a.indices.begin(), a.indices.end(), b.indices.begin(), b.indices.end()))
            return false;
    }
    return !validate_document(actual.value().document.view()).has_errors();
}
[[nodiscard]] bool window_packets(const std::filesystem::path& directory)
{
    auto document = fixture();
    const auto mesh = document.mesh_at(0).value().id;
    const auto material = document.material_at(0).value().id;
    for (unsigned index = 0; index < 2; ++index) {
        PrimitiveData data;
        data.positions = index == 0 ? std::vector<Float3>(3, {0, 0, 0})
                                    : std::vector<Float3>{{0, 0, 0}, {0, 1, 0}, {1, 0, 0}};
        data.indices = {0, 1, 2};
        if (!document.create_primitive(mesh, material, std::move(data)))
            return false;
    }
    ModelWriteOptions options;
    const auto source = ModelWriteSource::create(document.view()).value();
    for (const auto* extension : {".glb", ".gltf"}) {
        const auto baseline = directory / (std::string{"window-baseline"} + extension);
        const auto target = directory / (std::string{"window-prefetched"} + extension);
        if (!save_document(baseline.string(), document.view(), options))
            return false;
        auto writer = ModelFileWriter::create(target.string(), source, options).value();
        if (!drive_windows(writer, source, document.view()) ||
            !window_output_matches(baseline, target))
            return false;
    }
    return true;
}

[[nodiscard]] bool image_fallback_packets(const std::filesystem::path& directory,
                                          ModelWriteOptions options)
{
    for (const auto* extension : {".glb", ".gltf"}) {
        // Early/middle/last mismatch and an unchanged retained PNG. Three
        // pixel frames fit in one source packet, exercising read-ahead.
        for (const std::size_t offset : {0U, 65540U, 196607U, 196608U}) {
            const auto path = directory / (std::string{"image-packets"} + extension);
            if (!changed_image_pixels(path, options, offset)) {
                std::fprintf(stderr, "FAIL image fallback packet %s offset %zu\n", extension,
                             offset);
                return false;
            }
        }
    }
    return true;
}
} // namespace
bool elf3d_image_fallback_packet_tests(const std::filesystem::path& directory,
                                       ModelWriteOptions options)
{
    return image_fallback_packets(directory, options);
}

bool elf3d_writer_operation_tests(const std::filesystem::path& directory)
{
    const auto owned = directory / "writer-operation-cases";
    std::error_code error;
    std::filesystem::create_directories(owned, error);
    if (error)
        return false;
    if (!output_planning(owned)) {
        std::fprintf(stderr, "FAIL output planning, replacement guard or mixed-case extensions\n");
        return false;
    }
    if (!image_fallback_packets(owned, {}))
        return false;
    if (!window_packets(owned)) {
        std::fprintf(stderr, "FAIL bounded write windows/repeat invalidation\n");
        return false;
    }
    for (const auto* extension : {".glb", ".gltf"}) {
        const auto path = owned / (std::string{"writer-operation"} + extension);
        const std::array cases{write_without_source_during_staging(path),
                               cancel_before_commit(path, false),
                               cancel_before_commit(path, true),
                               late_cancel(path),
                               invalid_packets(path),
                               stale_source(path)};
        for (std::size_t i = 0; i < cases.size(); ++i) {
            if (!cases[i]) {
                std::fprintf(stderr, "FAIL explicit file writer operation %s case %zu\n", extension,
                             i);
                return false;
            }
        }
    }
    return no_staging(owned);
}
