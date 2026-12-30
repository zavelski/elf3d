#pragma once

#include "viewer_document_browser.hpp"
#include <imgui.h>

struct ImGuiMultiSelectIO;

namespace elf3d::viewer {
enum class BrowserGlyph {
    scene,
    group,
    object_mesh,
    mesh_resource,
    primitive,
    camera,
    light,
    runtime,
    unknown
};
struct BrowserWidgetRect {
    ImVec2 minimum{}, maximum{};
};
struct BrowserObservedRow {
    std::size_t row = 0;
    ImGuiID disclosure_id = 0, name_id = 0, visibility_id = 0, context_id = 0;
    BrowserWidgetRect disclosure, name, visibility;
    BrowserGlyph glyph = BrowserGlyph::unknown;
    bool truncated = false;
};
struct BrowserUiObservation {
    BrowserContentState content = BrowserContentState::indexing;
    std::array<BrowserWidgetRect, 3> filters{}; // type, visibility, search
    std::array<BrowserWidgetRect, 5> actions{}; // expand, collapse, hide, show, show all
    std::array<ImGuiID, 5> action_ids{};
    std::array<BrowserObservedRow, 32> rows{};
    std::size_t row_count = 0;
    bool table = false;
    ImGuiID name_header = 0;
    float name_column_width = 0;
};
// Immediate UI call context; no borrow escapes the current build invocation.
struct BrowserPanelContext {
    ViewerFrameContext& frame;
    SceneSession& scene;
    Viewport& viewport;
    ToolCoordinator& tools;
    ViewerCommandDispatcher& commands;
};
void draw_browser_row(BrowserPanelContext& context, BrowserProjection& projection,
                      std::size_t row_index, float height);
void draw_browser_rows(BrowserPanelContext& context, BrowserProjection& projection, bool resources);
[[nodiscard]] bool begin_browser_table(BrowserPanelContext& context, BrowserProjection& projection,
                                       bool resources);
void finish_browser_table(BrowserProjection& projection, bool resources);
void draw_browser_resource_columns(BrowserPanelContext& context,
                                   const BrowserProjection& projection, const BrowserRow& row);
void draw_browser_resource_filters(BrowserPanelContext& context, BrowserProjection& projection);
void draw_browser_controls(BrowserPanelContext& context, BrowserProjection& projection,
                           bool resources);
void clear_browser_filters(BrowserProjection& projection);
void draw_browser_empty(BrowserPanelContext& context, BrowserContentState content,
                        bool resources = false);
void apply_browser_selection_requests(BrowserPanelContext& context,
                                      const BrowserProjection& projection,
                                      const ImGuiMultiSelectIO& io, bool resources);
[[nodiscard]] const char* browser_text_end(std::string_view text) noexcept;
void browser_text(std::string_view text);
[[nodiscard]] bool browser_tooltip_ready() noexcept;
void draw_browser_eye(BrowserVisibility local, BrowserVisibility effective);
[[nodiscard]] BrowserGlyph browser_row_glyph(const BrowserRow& row,
                                             const DocumentBrowserState& state, const Scene& scene);
void draw_browser_glyph(BrowserGlyph glyph, ImVec2 minimum, float size);
void draw_browser_row_summary(const DocumentBrowserState& state, const BrowserRow& row,
                              const Scene& scene);
void draw_resource_visibility(BrowserPanelContext& context, const BrowserRow& row,
                              std::size_t row_index);
void browser_matrix_properties(const char* label, const Double4x4& matrix);
void browser_bounds_properties(const char* label, const Bounds3& bounds);
void draw_browser_transform_summary(const BrowserTransformState& state);
[[nodiscard]] bool draw_runtime_browser_properties(ViewerFrameContext& frame,
                                                   const SceneSession& scene, Viewport& viewport,
                                                   SelectionTool& selection);
} // namespace elf3d::viewer
