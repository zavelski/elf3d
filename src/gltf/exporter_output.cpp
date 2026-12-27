#include <gltf/gltf.h>

#include "exporter_output.hpp"
#include "file_path.hpp"
#include "json_document.h"

#include <elf3d/core/error.h>
#include <elf3d/core/result.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <new>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>
namespace elf3d::gltf::exporter_output {

namespace {

[[nodiscard]] Result<void> write_file(const std::filesystem::path& path,
                                      std::span<const std::byte> bytes)
{
    std::ofstream stream{path, std::ios::binary | std::ios::trunc};
    if (!stream) {
        return Error{ErrorCode::source_file_write_failed, "Could not open output file for writing"};
    }
    const auto written = write_bytes(stream, bytes);
    auto closed = close_file(stream);
    if (!written) {
        return written.error();
    }
    return closed;
}

[[nodiscard]] Result<std::filesystem::path>
find_sibling_path(const std::filesystem::path& final_path, std::string_view purpose)
{
    for (std::uint32_t index = 0; index != 1024U; ++index) {
        auto sibling_name = final_path.filename();
        sibling_name += ".elf3d-" + std::string{purpose} + "-" + std::to_string(index);
        const std::filesystem::path candidate = final_path.parent_path() / sibling_name;
        std::error_code error;
        const bool exists = std::filesystem::exists(candidate, error);
        if (error) {
            return Error{ErrorCode::source_file_write_failed,
                         "Could not inspect a staged glTF output path"};
        }
        if (!exists) {
            return candidate;
        }
    }
    return Error{ErrorCode::source_file_write_failed,
                 "Could not reserve a staged glTF output path"};
}

void remove_file_if_present(const std::filesystem::path& path)
{
    if (!path.empty()) {
        std::error_code error;
        std::filesystem::remove(path, error);
    }
}

[[nodiscard]] bool remove_published_output(OutputArtifact& artifact)
{
    if (!artifact.published) {
        return true;
    }

    std::error_code error;
    std::filesystem::remove(artifact.final_path, error);
    return !error;
}

[[nodiscard]] bool restore_output_backup(OutputArtifact& artifact)
{
    if (!artifact.backed_up) {
        return true;
    }

    std::error_code error;
    // A competing file may have appeared after backup. Preserve both that
    // file and our recovery copy instead of replacing it on rollback.
    if (std::filesystem::symlink_status(artifact.final_path, error).type() !=
        std::filesystem::file_type::not_found)
        return false;
    std::filesystem::rename(artifact.backup_path, artifact.final_path, error);
    if (error) {
        return false;
    }
    artifact.backed_up = false;
    artifact.backup_path.clear();
    return true;
}

[[nodiscard]] bool remove_staged_output(OutputArtifact& artifact)
{
    if (artifact.staged_path.empty()) {
        return true;
    }

    std::error_code error;
    std::filesystem::remove(artifact.staged_path, error);
    return !error;
}

[[nodiscard]] Result<void> rollback_output(std::vector<OutputArtifact>& artifacts)
{
    bool complete = true;
    for (OutputArtifact& artifact : artifacts) {
        const bool removed = remove_published_output(artifact);
        complete = removed && complete;
    }
    for (OutputArtifact& artifact : artifacts) {
        const bool restored = restore_output_backup(artifact);
        const bool removed = remove_staged_output(artifact);
        complete = restored && removed && complete;
    }
    if (!complete) {
        return Error{ErrorCode::source_file_write_failed,
                     "Could not restore every pre-existing glTF output; recovery backups were "
                     "retained"};
    }
    return {};
}

[[nodiscard]] Error rollback_failure(std::vector<OutputArtifact>& artifacts, Error failure)
{
    const Result<void> rolled_back = rollback_output(artifacts);
    return rolled_back ? std::move(failure) : rolled_back.error();
}

[[nodiscard]] Result<OutputTarget> inspect_target(const std::filesystem::path& path)
{
    std::error_code error;
    const auto status = std::filesystem::symlink_status(path, error);
    if (status.type() == std::filesystem::file_type::not_found)
        return OutputTarget{path};
    if (error || !std::filesystem::is_regular_file(status))
        return Error{ErrorCode::source_file_write_failed,
                     "Cannot replace a directory, link or inaccessible output file"};
    const auto size = std::filesystem::file_size(path, error);
    if (!error) {
        const auto modified = std::filesystem::last_write_time(path, error);
        if (!error)
            return OutputTarget{path, true, size, modified};
    }
    return Error{ErrorCode::source_file_write_failed, "Cannot inspect an existing output file"};
}

[[nodiscard]] bool identical_bytes(const OutputArtifact& artifact, const OutputTarget& target)
{
    std::error_code error;
    if (std::filesystem::file_size(artifact.staged_path, error) != target.size || error)
        return false;
    std::ifstream staged{artifact.staged_path, std::ios::binary};
    std::ifstream existing{target.path, std::ios::binary};
    if (!staged || !existing)
        return false;
    std::array<char, 32 * 1024> left, right;
    for (auto remaining = target.size; remaining != 0;) {
        const auto count = std::min<std::uintmax_t>(remaining, left.size());
        const auto bytes = static_cast<std::streamsize>(count);
        if (!staged.read(left.data(), bytes) || !existing.read(right.data(), bytes))
            return false;
        const auto chunk = std::span{left}.first(static_cast<std::size_t>(count));
        if (!std::equal(chunk.begin(), chunk.end(), right.begin()))
            return false;
        remaining -= count;
    }
    return true;
}

// A numbered file can survive deletion of a lower-numbered sibling. Collect
// just the possible suffixes once, without retaining a directory listing or
// probing every missing name for each image.
constexpr std::size_t resource_name_limit = 1024;
using ResourceSuffixes = std::array<bool, resource_name_limit>;

[[nodiscard]] std::size_t resource_suffix(const std::filesystem::path& path)
{
    const auto stem = path.stem().native();
    const auto dash = stem.rfind('-');
    if (dash == stem.npos || stem.size() - dash > 5)
        return 0;
    std::size_t number = 0;
    for (auto i = dash + 1; i < stem.size(); ++i) {
        if (stem[i] < '0' || stem[i] > '9')
            return 0;
        number = number * 10 + static_cast<std::size_t>(stem[i] - '0');
    }
    return number;
}

[[nodiscard]] ResourceSuffixes resource_suffixes(const OutputTarget& model)
{
    ResourceSuffixes suffixes{};
    const auto parent = model.path.parent_path();
    std::error_code error;
    std::filesystem::directory_iterator entry{parent.empty() ? "." : parent, error};
    while (!error && entry != std::filesystem::directory_iterator{}) {
        const auto suffix = resource_suffix(entry->path());
        if (suffix < suffixes.size())
            suffixes[suffix] = true;
        entry.increment(error);
    }
    if (error)
        suffixes.fill(true); // Direct probes still work in some write-only directories.
    return suffixes;
}

[[nodiscard]] std::string resource_name(std::string name, std::size_t index)
{
    if (index)
        name.insert(name.rfind('.'), "-" + std::to_string(index));
    return name;
}

[[nodiscard]] std::optional<OutputTarget> resource_candidate(const OutputTarget& model,
                                                             const OutputArtifact& artifact,
                                                             std::string_view name, bool allow_free)
{
    const auto relative = file_path::from_utf8(name);
    if (!relative)
        return std::nullopt;
    auto target = inspect_target(model.path.parent_path() / relative.value());
    if (!target)
        return std::nullopt;
    if (target.value().exists) {
        if (!model.exists || !identical_bytes(artifact, target.value()))
            return std::nullopt;
    } else if (!allow_free) {
        return std::nullopt;
    }
    return std::move(target).value();
}

struct ResourceSearch {
    ResourceSuffixes suffixes{};
    std::optional<std::vector<std::string>> references;
};

void append_references(const json::Document& document, std::string_view table,
                       std::vector<std::string>& names)
{
    const auto entries = json::member(document, 0, table);
    if (!entries || document.values[*entries].kind != json::Kind::array)
        return;
    for (const auto entry : document.values[*entries].children) {
        const auto uri = json::member(document, entry, "uri");
        if (!uri || document.values[*uri].kind != json::Kind::string)
            continue;
        auto value = json::string_value(document.values[*uri].token);
        if (value)
            names.push_back(std::move(value).value());
    }
}

// Only resolve ties between identical files. Existing JSON strings are hints
// for comparing generated names and are never opened as filesystem paths.
[[nodiscard]] std::vector<std::string> previous_references(const OutputTarget& model)
{
    if (model.size > json::file_limits.bytes)
        return {};
    std::ifstream input{model.path, std::ios::binary};
    if (!input || input.peek() == 'g') // GLB
        return {};
    std::string text(static_cast<std::size_t>(model.size), '\0');
    if (!input.read(text.data(), static_cast<std::streamsize>(text.size())))
        return {};
    const auto document = json::parse(text, json::file_limits);
    if (!document || document.value().values.empty())
        return {};
    std::vector<std::string> names;
    append_references(document.value(), "buffers", names);
    append_references(document.value(), "images", names);
    std::sort(names.begin(), names.end());
    return names;
}

[[nodiscard]] bool referenced(const OutputTarget& model, ResourceSearch& search,
                              std::string_view name)
{
    if (!search.references)
        search.references = previous_references(model);
    const auto& names = *search.references;
    return std::binary_search(names.begin(), names.end(), name);
}

[[nodiscard]] Result<OutputTarget> plan_resource(const OutputTarget& model, std::string& uri,
                                                 const OutputArtifact& artifact,
                                                 ResourceSearch& search)
{
    // Another JSON may refer to any occupied name, including numbered ones.
    std::optional<OutputTarget> selected;
    const auto original = uri;
    for (std::size_t index = 0; index < resource_name_limit; ++index) {
        if (selected && !search.suffixes[index])
            continue;
        auto name = resource_name(original, index);
        auto candidate = resource_candidate(model, artifact, name, !selected);
        if (!candidate)
            continue;
        if (selected && selected->exists && !referenced(model, search, name))
            continue;
        uri = std::move(name);
        selected = std::move(candidate);
        if (!model.exists)
            break;
    }
    if (selected)
        return std::move(*selected);
    return Error{ErrorCode::source_file_write_failed,
                 "No free name for a glTF resource. Choose another model name."};
}

[[nodiscard]] std::string utf8_output_name(const OutputTarget& target)
{
    const auto utf8 = target.path.u8string();
    std::string path;
    path.reserve(utf8.size());
    for (char8_t c : utf8)
        path.push_back(std::bit_cast<char>(c));
    return path;
}

[[nodiscard]] Result<void> verify_plan(std::vector<OutputArtifact>& artifacts,
                                       std::span<const OutputTarget> targets)
{
    if (targets.size() != artifacts.size())
        return Error{ErrorCode::source_file_write_failed, "The planned output set changed"};
    for (std::size_t i = 0; i < artifacts.size(); ++i) {
        auto& artifact = artifacts[i];
        const auto current = inspect_target(artifact.final_path);
        if (!current)
            return current.error();
        if (current.value() != targets[i] ||
            (artifact.reused && !identical_bytes(artifact, targets[i])))
            return Error{
                ErrorCode::source_file_write_failed,
                "A destination changed while saving. Review the files and use Save As again."};
        artifact.has_existing_file = targets[i].exists && !artifact.reused;
    }
    return {};
}

[[nodiscard]] Result<void> inspect_output_paths(std::vector<OutputArtifact>& artifacts)
{
    for (OutputArtifact& artifact : artifacts) {
        std::error_code error;
        const bool exists = std::filesystem::exists(artifact.final_path, error);
        if (error || (exists && !std::filesystem::is_regular_file(artifact.final_path, error))) {
            return Error{ErrorCode::source_file_write_failed,
                         "A glTF output path cannot be replaced transactionally"};
        }
        artifact.has_existing_file = exists;
    }
    return {};
}

[[nodiscard]] Result<void> backup_existing_outputs(std::vector<OutputArtifact>& artifacts)
{
    for (OutputArtifact& artifact : artifacts) {
        if (!artifact.has_existing_file) {
            continue;
        }

        const Result<std::filesystem::path> backup =
            find_sibling_path(artifact.final_path, "backup");
        if (!backup) {
            return backup.error();
        }
        artifact.backup_path = backup.value();
        std::error_code error;
        std::filesystem::rename(artifact.final_path, artifact.backup_path, error);
        if (error) {
            return Error{ErrorCode::source_file_write_failed,
                         "Could not stage an existing glTF output for replacement"};
        }
        artifact.backed_up = true;
    }
    return {};
}

[[nodiscard]] Result<void> publish_staged_outputs(std::vector<OutputArtifact>& artifacts,
                                                  bool reviewed)
{
    for (OutputArtifact& artifact : artifacts) {
        if (artifact.reused)
            continue;
        std::error_code error;
        if (reviewed) {
            // Publish without overwriting a late arrival. A same-directory link
            // exposes the finished bytes atomically. Volumes without hard links
            // use the no-overwrite copy operation. Cleanup owns the staged name.
            std::filesystem::create_hard_link(artifact.staged_path, artifact.final_path, error);
            if (error && error != std::errc::file_exists)
                std::filesystem::copy_file(artifact.staged_path, artifact.final_path,
                                           std::filesystem::copy_options::none, error);
        } else {
            std::filesystem::rename(artifact.staged_path, artifact.final_path, error);
        }
        if (error) {
            return Error{ErrorCode::source_file_write_failed,
                         "Could not publish a complete glTF output set"};
        }
        artifact.published = true;
        if (!reviewed)
            artifact.staged_path.clear();
    }
    return {};
}

void discard_output_backups(std::vector<OutputArtifact>& artifacts)
{
    for (OutputArtifact& artifact : artifacts) {
        if (artifact.backed_up) {
            remove_file_if_present(artifact.backup_path);
            artifact.backed_up = false;
            artifact.backup_path.clear();
        }
    }
}

[[nodiscard]] Result<void> publish_artifacts(std::vector<OutputArtifact>& artifacts,
                                             std::span<const OutputTarget> targets)
{
    const auto inspected =
        targets.empty() ? inspect_output_paths(artifacts) : verify_plan(artifacts, targets);
    if (!inspected) {
        return inspected.error();
    }
    if (const Result<void> backed_up = backup_existing_outputs(artifacts); !backed_up) {
        return rollback_failure(artifacts, backed_up.error());
    }
    if (const Result<void> published = publish_staged_outputs(artifacts, !targets.empty());
        !published) {
        return rollback_failure(artifacts, published.error());
    }

    discard_output_backups(artifacts);
    return {};
}

} // namespace

Result<std::filesystem::path> available_sibling_path(const std::filesystem::path& final_path,
                                                     std::string_view purpose)
{
    return find_sibling_path(final_path, purpose);
}

Result<void> write_bytes(std::ofstream& stream, std::span<const std::byte> bytes)
{
    while (!bytes.empty()) {
        const auto count = std::min(bytes.size(), transfer_chunk_size);
        stream.write(reinterpret_cast<const char*>(bytes.data()),
                     static_cast<std::streamsize>(count));
        if (!stream) {
            return Error{ErrorCode::source_file_write_failed,
                         "Could not write staged output block"};
        }
        bytes = bytes.subspan(count);
    }
    return {};
}

Result<void> close_file(std::ofstream& stream)
{
    stream.flush();
    stream.close();
    return stream ? Result<void>{}
                  : Result<void>{Error{ErrorCode::source_file_write_failed,
                                       "Could not finish staged output file"}};
}

OutputFiles::~OutputFiles() noexcept
{
    (void)discard();
}

Result<std::filesystem::path> OutputFiles::stage(const std::filesystem::path& final_path)
{
    auto path = find_sibling_path(final_path, "stage");
    if (!path) {
        return path.error();
    }
    artifacts_.push_back(OutputArtifact{final_path, path.value()});
    return std::move(path).value();
}

void OutputFiles::adopt(std::filesystem::path final_path, std::filesystem::path staged_path)
{
    artifacts_.push_back(OutputArtifact{std::move(final_path), std::move(staged_path)});
}

Result<void> OutputFiles::stage_bytes(const std::filesystem::path& final_path,
                                      std::span<const std::byte> bytes)
{
    const auto staged = stage(final_path);
    return staged ? write_file(staged.value(), bytes) : Result<void>{staged.error()};
}

Result<void> OutputFiles::plan_resources(const OutputTarget& model, std::string* buffer_uri,
                                         std::span<std::string> image_uris)
{
    // Staging order is external images, optional BIN, then the main file.
    ResourceSearch search;
    if (model.exists && !artifacts_.empty())
        search.suffixes = resource_suffixes(model);
    for (std::size_t i = 0; i < artifacts_.size(); ++i) {
        auto& uri = i < image_uris.size() ? image_uris[i] : *buffer_uri;
        auto& artifact = artifacts_[i];
        auto target = plan_resource(model, uri, artifact, search);
        if (!target)
            return target.error();
        artifact.final_path = target.value().path;
        artifact.reused = target.value().exists;
        targets_.push_back(std::move(target).value());
    }
    return {};
}

Result<std::span<const std::string_view>>
OutputFiles::plan_replacements(const std::filesystem::path& primary, std::string* buffer_uri,
                               std::span<std::string> image_uris)
{
    if (planned() || image_uris.size() + (buffer_uri ? 1U : 0U) != artifacts_.size())
        return Error{ErrorCode::invalid_argument, "Output names are not ready for planning"};
    auto model = inspect_target(primary);
    if (!model)
        return model.error();
    if (const auto resources = plan_resources(model.value(), buffer_uri, image_uris); !resources)
        return resources.error();
    targets_.push_back(std::move(model).value());
    if (!targets_.back().exists)
        return std::span<const std::string_view>{};
    replacement_ = utf8_output_name(targets_.back());
    replacement_path_ = replacement_;
    return std::span<const std::string_view>{&replacement_path_, 1};
}

Result<void> OutputFiles::publish()
{
    return publish_artifacts(artifacts_, targets_);
}

Result<void> OutputFiles::discard() noexcept
{
    try {
        bool complete = true;
        for (auto& artifact : artifacts_) {
            const bool removed = remove_staged_output(artifact);
            complete = removed && complete;
        }
        if (!complete) {
            return Error{ErrorCode::source_file_write_failed,
                         "Could not discard staged glTF outputs; temporary files were retained"};
        }
        artifacts_.clear();
        return {};
    } catch (const std::bad_alloc&) {
        fatal_error("glTF output cleanup allocation failed");
    } catch (...) {
        fatal_error("Unexpected glTF output cleanup exception");
    }
}

} // namespace elf3d::gltf::exporter_output
