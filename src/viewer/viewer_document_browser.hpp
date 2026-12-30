#pragma once

#include "viewer_browser_presentation.h"
#include "viewer_tools.hpp"
#include <elf3d/core/assert.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace elf3d::viewer {
struct ViewerFrameContext;
struct SceneSession;
class ViewerCommandDispatcher;

enum class BrowserRowKind : std::uint8_t {
    scene,
    node,
    outside,
    runtime_group,
    runtime,
    mesh,
    primitive
};
enum class BrowserContentState : std::uint8_t {
    empty,
    loading,
    indexing,
    populated,
    loaded_empty,
    no_matches,
    failed
};
enum class BrowserVisibility : std::uint8_t { unavailable, visible, hidden, mixed };

struct BrowserVisibilityCache {
    enum class Phase { capture, ancestors, complete };
    std::vector<BrowserVisibility> values;
    std::vector<BrowserVisibility> pending;
    std::uint64_t revision = 0;
    std::size_t cursor = 0;
    Phase phase = Phase::capture;
    bool started = false;
};

struct BrowserResourceVisibility {
    BrowserVisibility local = BrowserVisibility::unavailable;
    BrowserVisibility effective = BrowserVisibility::unavailable;
};
struct BrowserResourceVisibilityCache {
    std::vector<BrowserResourceVisibility> values;
    std::vector<BrowserResourceVisibility> pending;
    std::uint64_t scene_revision = 0;
    std::uint64_t view_revision = 0;
    std::uint64_t hierarchy_revision = 0;
    std::size_t row = 0;
    std::size_t user = 0;
    BrowserResourceVisibility accumulated;
    BrowserVisibilityCache::Phase phase = BrowserVisibilityCache::Phase::capture;
    bool started = false;
};

// Presentation coordinates and typed selection keys only; names stay in the
// single owned engine index. Parent is a row coordinate, never a domain ID.
struct BrowserRow {
    BrowserRowKind kind = BrowserRowKind::node;
    std::optional<BrowserSelectionKey> key;
    std::optional<std::size_t> parent;
    std::size_t source_index = 0;
    std::uint64_t occurrence = 0;
    std::uint32_t depth = 0;
    std::uint32_t direct_children = 0;
    bool expandable = false;
    bool expanded = false;
    bool direct_match = false;
    bool included = false;
    bool shown = false;
    std::uint64_t vertices = 0, triangles = 0, primitives = 0;
    std::optional<MaterialId> material;
    std::size_t material_count = 0;
    std::optional<std::size_t> resource_row; // Flat rows reuse canonical tree visibility.
};

template <class Id> [[nodiscard]] Id browser_row_id(const BrowserRow& row) noexcept
{
    const auto* value = row.key ? std::get_if<Id>(&*row.key) : nullptr;
    ELF3D_ASSERT(value != nullptr);
    return *value;
}

struct BrowserFilterSnapshot {
    std::array<char, 256> search{};
    BrowserFilter filter = BrowserFilter::all;
    BrowserVisibilityFilter visibility = BrowserVisibilityFilter::all;
    std::optional<MaterialId> material;
    float scroll = 0;
};

struct BrowserProjection {
    enum class Phase { match, ancestors, visible, sort, clear_ordinals, fill_ordinals, complete };
    std::vector<BrowserRow> rows;
    std::vector<std::size_t> visible;
    std::vector<std::size_t> pending_visible;
    std::vector<std::size_t> matches, pending_matches;
    std::optional<std::size_t> match_index, path_row, top_row;
    std::optional<BrowserFilterSnapshot> previous_filters;
    std::optional<float> restore_scroll;
    float scroll = 0;
    int find_direction = 0;
    std::vector<std::optional<std::size_t>> visible_ordinals, pending_ordinals;
    std::vector<std::size_t> sort_output;
    std::size_t sort_width = 1, sort_begin = 0, sort_left = 0, sort_right = 0, sort_middle = 0,
                sort_end = 0;
    BrowserSort sort = BrowserSort::source;
    std::optional<MaterialId> material_filter;
    bool sort_descending = false, primitive_list = false;
    std::uint32_t column_visibility = 0;
    bool columns_applied = false, columns_restore_pending = false;

    std::array<char, 256> search{};
    BrowserFilter filter = BrowserFilter::all;
    BrowserVisibilityFilter visibility_filter = BrowserVisibilityFilter::all;
    Phase phase = Phase::match;
    std::size_t cursor = 0;
    bool ready = false;
    bool dirty = true;
    std::optional<bool> bulk_expansion;
    std::size_t bulk_cursor = 0;
};

struct BrowserWalkFrame {
    NodeId node;
    std::size_t parent = 0;
    std::uint64_t occurrence = 0;
    std::uint32_t depth = 0;
    std::size_t child = 0;
    std::optional<std::size_t> row;
};

struct BrowserSelectionSummary {
    struct MaterialLess {
        bool operator()(MaterialId a, MaterialId b) const noexcept
        {
            return a.debug_value() < b.debug_value();
        }
    };
    std::map<MaterialId, bool, MaterialLess> material_set;
    std::vector<MaterialId> materials;
    struct KeyLess {
        bool operator()(const BrowserSelectionKey& a, const BrowserSelectionKey& b) const noexcept
        {
            if (a.index() != b.index())
                return a.index() < b.index();
            const auto ordinal = [](auto id) { return id.debug_value(); };
            return std::visit(ordinal, a) < std::visit(ordinal, b);
        }
    };
    struct Job {
        BrowserSelectionKey key;
        std::size_t link = 0;
        bool entered = false;
    };
    std::map<BrowserSelectionKey, bool, KeyLess> visited;
    std::vector<Job> stack;
    std::uint64_t selection_revision = 0;
    std::uint64_t hierarchy_revision = 0;
    std::size_t next_key = 0;
    std::uint64_t nodes = 0, meshes = 0, primitives = 0;
    std::uint64_t vertices = 0, triangles = 0, active_instances = 0, active_primitive_instances = 0,
                  instantiated_triangles = 0;
    std::optional<MaterialId> material;
    unsigned all_attributes = 31, any_attributes = 0;
    bool mixed_materials = false;
    bool resources = false;
    bool runtime_geometry = false;
    bool ready = false;
};

struct BrowserTransformSummary {
    std::optional<Double4x4> authored_local;
    std::optional<Double4x4> runtime_local;
    std::size_t objects = 0, authored = 0, active = 0, renderable = 0, cameras = 0;
    std::size_t local_visible = 0, effective_visible = 0;
    bool authored_mixed = false, runtime_mixed = false;
};
struct BrowserTransformState {
    BrowserTransformSummary current, pending;
    SceneId scene;
    std::uint64_t selection_revision = 0, entity_revision = 0;
    std::uint64_t source_revision = 0, cycle_revision = 0;
    std::size_t cursor = 0;
    bool collecting = false, ready = false;
};

struct DocumentBrowserState {
    enum class Build { scenes, outside, runtime, meshes, materials, primitive_materials, complete };
    SceneId scene;
    int service_frame = -1;
    std::optional<EntityId> excluded_helper;
    std::size_t runtime_object_count = 0;
    std::uint64_t generation = 0;
    std::uint64_t runtime_revision = 0;
    bool runtime_ready = false;
    bool retained_document = false;
    bool objects_built = false;
    bool meshes_built = false;
    DocumentHierarchySnapshot index;
    SceneHierarchySnapshot runtime_index;
    std::optional<Error> error;
    BrowserProjection objects;
    BrowserProjection meshes;
    BrowserProjection primitives{.primitive_list = true};
    bool primitive_list_selected = false, mesh_tab_selected = false,
         presentation_initialized = false;

    BrowserSelectionSummary inspection;
    BrowserTransformState transforms;
    std::optional<MaterialId> inspected_material;
    std::uint64_t inspected_selection_revision = 0;
    BrowserVisibilityCache visibility;
    BrowserResourceVisibilityCache resource_visibility;
    std::vector<BrowserWalkFrame> walk;
    struct EntityLess {
        bool operator()(EntityId a, EntityId b) const noexcept
        {
            return a.debug_value() < b.debug_value(); // one state.scene owner
        }
    };
    std::map<EntityId, std::size_t, EntityLess> runtime_rows;
    struct MeshLess {
        bool operator()(MeshId a, MeshId b) const noexcept
        {
            return a.debug_value() < b.debug_value();
        }
    };
    std::map<MeshId, std::uint64_t, MeshLess> active_mesh_users;
    std::map<MeshId, std::size_t, MeshLess> mesh_rows;
    struct MaterialLess {
        bool operator()(MaterialId a, MaterialId b) const noexcept
        {
            return a.debug_value() < b.debug_value();
        }
    };
    std::map<MaterialId, std::string, MaterialLess> material_names;
    std::map<MaterialId, ModelMaterialDescription, MaterialLess> material_descriptions;
    struct PrimitiveLess {
        bool operator()(PrimitiveId a, PrimitiveId b) const noexcept
        {
            return a.debug_value() < b.debug_value();
        }
    };
    std::map<PrimitiveId, std::vector<MaterialId>, PrimitiveLess> primitive_material_ids;
    std::vector<MaterialId> materials;
    struct MaterialBindingLess {
        bool operator()(const std::pair<MaterialId, PrimitiveId>& a,
                        const std::pair<MaterialId, PrimitiveId>& b) const noexcept
        {
            if (a.first != b.first)
                return a.first.debug_value() < b.first.debug_value();
            return a.second.debug_value() < b.second.debug_value();
        }
    };
    std::map<std::pair<MaterialId, PrimitiveId>, bool, MaterialBindingLess> material_bindings;
    struct ResourceBuildResume {
        Build build;
        std::size_t cursor, link;
        std::optional<std::size_t> group;
    };
    std::optional<ResourceBuildResume> resource_resume;
    Build build = Build::scenes;
    std::size_t cursor = 0;
    std::size_t link = 0;
    std::optional<std::size_t> group;
    std::optional<std::size_t> runtime_begin;
    std::optional<BrowserSelectionKey> reveal;
    SceneId reveal_scene;
    bool reveal_preserves_selection = false;
    std::string reveal_notice;
    std::optional<BrowserSelectionKey> scroll_to;
    std::optional<std::size_t> scroll_row;
    std::size_t reveal_cursor = 0;
    std::optional<std::size_t> reveal_row;
    std::optional<std::size_t> reveal_parent;
    std::optional<bool> requested_mesh_tab;
};

[[nodiscard]] Result<bool> advance_document_browser(DocumentBrowserState& state, Scene& scene,
                                                    std::size_t units = 256,
                                                    std::optional<EntityId> excluded_helper = {});
[[nodiscard]] Result<void> adopt_document_browser_index(DocumentBrowserState& state,
                                                        const Scene& scene,
                                                        DocumentHierarchySnapshot&& index);
void advance_browser_projection(BrowserProjection& projection, const DocumentBrowserState& state,
                                const Scene& scene, std::size_t units = 512);
[[nodiscard]] bool advance_browser_sort(BrowserProjection& projection,
                                        const DocumentBrowserState& state, const Scene& scene);
void advance_browser_visibility(DocumentBrowserState& state, const Scene& scene,
                                std::size_t units = 512);
[[nodiscard]] BrowserVisibility browser_subtree_visibility(const DocumentBrowserState& state,
                                                           const Scene& scene,
                                                           std::size_t row_index) noexcept;
[[nodiscard]] std::string_view browser_row_name(const DocumentBrowserState& state,
                                                const BrowserRow& row, const Scene& scene);
[[nodiscard]] const char* browser_row_type(const BrowserRow& row) noexcept;
[[nodiscard]] Result<std::vector<PrimitiveInstance>>
browser_resource_instances(const Scene& scene, const DocumentHierarchySnapshot& index,
                           std::span<const BrowserSelectionKey> keys);
struct BrowserResourceRequest {
    EntityId camera;
    BrowserSelectionKey key;
    BrowserResourceAction action;
};
[[nodiscard]] Result<void> apply_browser_resource_action(Scene& scene, Viewport& viewport,
                                                         const DocumentHierarchySnapshot& index,
                                                         const BrowserResourceRequest& request);
void advance_browser_resource_visibility(DocumentBrowserState& state, const Scene& scene,
                                         const Viewport& viewport, std::size_t units = 512);
[[nodiscard]] BrowserResourceVisibility
browser_resource_visibility(const DocumentBrowserState& state, const Scene& scene,
                            const Viewport& viewport, std::size_t row) noexcept;
void request_browser_reveal(DocumentBrowserState& state, BrowserSelectionKey key, SceneId source,
                            bool preserve_selection = false);
void advance_browser_inspection(DocumentBrowserState& state, const Scene& scene,
                                const SelectionTool& selection, std::size_t units = 128);
void advance_browser_transforms(BrowserTransformState& state, const Scene& scene,
                                const SelectionTool& selection, const Viewport& viewport,
                                std::size_t units = 64);
[[nodiscard]] Result<bool> service_document_browser(DocumentBrowserState& state, Scene& scene,
                                                    const Viewport& viewport,
                                                    const SelectionTool& selection,
                                                    EntityId helper);
[[nodiscard]] bool clear_obstructing_browser_filters(BrowserProjection& projection,
                                                     const DocumentBrowserState& state,
                                                     const Scene& scene, std::size_t row);
void build_document_browser(ViewerFrameContext& frame, SceneSession& scene, Viewport& viewport,
                            ToolCoordinator& tools, ViewerCommandDispatcher& commands);
[[nodiscard]] bool draw_browser_properties(ViewerFrameContext& frame, const SceneSession& scene,
                                           Viewport& viewport, SelectionTool& selection);
} // namespace elf3d::viewer
