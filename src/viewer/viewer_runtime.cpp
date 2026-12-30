#include "viewer_application.hpp"
#include "viewer_runtime_state.hpp"

#include "viewer_assets.hpp"
#include "viewer_browser.hpp"
#include "viewer_chrome.hpp"
#include "viewer_components.hpp"
#include "viewer_layout.hpp"
#include "viewer_ui.hpp"
#include "viewer_viewport.hpp"
#include "viewer_workflow_execution.hpp"

#include <elf3d/imgui/context.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace elf3d::viewer {

[[noreturn]] void fatal_viewer_allocation_failure() noexcept
{
    fatal_error("Elf3D viewer memory allocation failed");
}

[[noreturn]] void fatal_unexpected_viewer_exception() noexcept
{
    fatal_error("Elf3D viewer encountered an unexpected exception");
}

void initialize_viewer_presentation(ViewerAssembly& runtime,
                                    const std::filesystem::path& asset_root, float dpi_scale)
{
    const std::string font_path = path_to_utf8(asset_root / "font" / "DroidSans.ttf");
    runtime.toolbar_icons = load_toolbar_icons(asset_root);
    runtime.presentation.main_font =
        elf3d::imgui::load_font(font_path, viewer_ui_font_size_pixels, dpi_scale);
    ImGui::GetIO().FontDefault = runtime.presentation.main_font;
    runtime.presentation.panel_title_font =
        elf3d::imgui::load_font(font_path, panel_title_font_size_pixels, dpi_scale);
    runtime.presentation.panel_content_font =
        elf3d::imgui::load_font(font_path, panel_content_font_size_pixels, dpi_scale);
}

[[nodiscard]] bool file_shortcuts_blocked(const InputSnapshot& input) noexcept
{
    return !input.window_focused || input.text_input_owned || !input.modifiers.control ||
           input.modifiers.alt || input.modifiers.super || navigation_blocked_by_modal();
}
void collect_file_shortcuts(const InputSnapshot& input,
                            const ViewerCapabilitySnapshot& capabilities,
                            ViewerCommandDispatcher& commands)
{
    if (file_shortcuts_blocked(input))
        return;
    if (!input.modifiers.shift && input.key(InputKey::o).pressed)
        commands.emit(ShowOpenDialogCommand{});
    if (capabilities.scene_imported && input.key(InputKey::s).pressed)
        commands.emit(ShowSaveDialogCommand{});
}

[[nodiscard]] bool camera_shortcuts_blocked(const InputSnapshot& input) noexcept
{
    return input.text_input_owned || navigation_blocked_by_modal() || input.modifiers.control ||
           input.modifiers.alt || input.modifiers.super;
}
void collect_camera_shortcuts(const InputSnapshot& input,
                              const ViewerCapabilitySnapshot& capabilities,
                              ViewerCommandDispatcher& commands)
{
    if (!capabilities.view_available || !capabilities.visible_content ||
        camera_shortcuts_blocked(input)) {
        return;
    }
    if (input.key(InputKey::f).pressed) {
        if (input.modifiers.shift)
            commands.emit(FrameSelectionCommand{});
        else
            commands.emit(FitViewCommand{});
    }
    if (input.key(InputKey::home).pressed) {
        commands.emit(ResetViewCommand{});
    }
}

[[nodiscard]] bool tool_shortcuts_available(const ViewerAssembly& runtime,
                                            const InputSnapshot& input) noexcept
{
    return input.window_focused && runtime.shell.show_3d_view &&
           has_nonzero_extent(runtime.rendering.view_dimensions) && !input.text_input_owned &&
           !navigation_blocked_by_modal();
}

[[nodiscard]] bool selection_shortcut_pressed(const InputSnapshot& input) noexcept
{
    return !input.button(InputButton::left).down && !input.button(InputButton::right).down &&
           input.modifiers == InputModifiers{.shift = true} && input.key(InputKey::s).pressed;
}

void collect_tool_shortcuts(ViewerAssembly& runtime, const InputSnapshot& input,
                            const ViewerCapabilitySnapshot& capabilities,
                            ViewerCommandDispatcher& commands)
{
    if (!capabilities.view_available || !tool_shortcuts_available(runtime, input)) {
        return;
    }
    if (input.key(InputKey::n).pressed && input.modifiers == InputModifiers{} &&
        !input.button(InputButton::left).down && !input.button(InputButton::right).down) {
        commands.emit(ActivateViewerToolCommand{ViewerTool::navigation});
    }
    if (selection_shortcut_pressed(input)) {
        commands.emit(ActivateViewerToolCommand{ViewerTool::selection});
    }
    if (input.key(InputKey::m).pressed) {
        commands.emit(ActivateViewerToolCommand{ViewerTool::distance_measurement});
    }
    if (input.key(InputKey::delete_key).pressed) {
        commands.emit(ClearMeasurementCommand{});
    }
}

void collect_escape_shortcut(ViewerAssembly& runtime, const InputSnapshot& input,
                             const ViewerCapabilitySnapshot& capabilities,
                             ViewerCommandDispatcher& commands)
{
    if (!runtime.shell.show_3d_view || input.text_input_owned || navigation_blocked_by_modal() ||
        !input.key(InputKey::escape).pressed) {
        return;
    }
    if (runtime.interaction.orientation.tracking || runtime.interaction.orientation.animating)
        return;
    if (capabilities.measurement_incomplete) {
        commands.emit(CancelMeasurementCommand{});
    } else {
        commands.emit(ClearSelectionCommand{});
    }
}

void collect_viewer_shortcuts(ViewerAssembly& runtime, const InputSnapshot& input,
                              const ViewerCapabilitySnapshot& capabilities,
                              ViewerCommandDispatcher& commands)
{
    // Releasing Shift or Ctrl before S must not turn a shortcut into a backward step.
    const auto& s = input.key(InputKey::s);
    auto& held = runtime.interaction.s_shortcut_held;
    held = s.down && (s.pressed ? input.modifiers != InputModifiers{} : held);
    if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel) ||
        (ImGui::IsAnyItemActive() && !runtime.interaction.navigation_active))
        return;
    if (runtime.tools.measurement().moving())
        return;
    collect_file_shortcuts(input, capabilities, commands);
    collect_camera_shortcuts(input, capabilities, commands);
    collect_tool_shortcuts(runtime, input, capabilities, commands);
    collect_escape_shortcut(runtime, input, capabilities, commands);
}

[[nodiscard]] Result<void> record_file_completion(ViewerAssembly& runtime,
                                                  const ViewerCommandCompletion& completion)
{
    if (completion.error.has_value()) {
        set_viewport_error(frame_context(runtime), *completion.error);
    }
    if (!runtime.scene.scene || !runtime.viewport) {
        return completion.error.value_or(
            Error{ErrorCode::graphics_context_unavailable, "Viewer session creation failed"});
    }
    return {};
}

ViewerCommandCompletion execute_viewer_file_request(ViewerAssembly& runtime,
                                                    SceneReplacementRequest request)
{
    return execute_scene_workflow(workflow_context(runtime), std::move(request));
}

ViewerCommandCompletion execute_viewer_save_request(ViewerAssembly& runtime,
                                                    ModelSaveRequest request)
{
    return execute_save_workflow(workflow_context(runtime), std::move(request));
}

Result<void> handle_pending_model_files(ViewerAssembly& runtime)
{
    if (runtime.pending_files.dropped_path.has_value()) {
        std::string path = std::move(*runtime.pending_files.dropped_path);
        runtime.pending_files.dropped_path.reset();
        const ViewerCommandCompletion completion = execute_viewer_file_request(
            runtime, SceneReplacementRequest{SceneReplacementKind::dropped_file, std::move(path)});
        const Result<void> recorded = record_file_completion(runtime, completion);
        if (!recorded) {
            return recorded.error();
        }
    }
    if (runtime.pending_files.drop_copy_failed) {
        runtime.pending_files.drop_copy_failed = false;
        const Error error{ErrorCode::invalid_argument,
                          "The viewer could not copy the dropped UTF-8 path"};
        runtime.notifications.load_failure = LoadFailure{"Dropped file", error};
        runtime.notifications.request_error_modal = true;
    }

    const FileBrowserFrameInput browser_input{runtime.interaction.escape_pressed,
                                              runtime.interaction.primary_double_clicked,
                                              runtime.interaction.confirmation_down};
    const std::optional<FileDialogResult> open_result =
        build_open_modal(runtime.browser, runtime.preferences, runtime.scene, browser_input,
                         runtime.external_editor_workflow);
    if (open_result.has_value()) {
        const Result<void> recorded = handle_file_dialog_result(runtime, *open_result);
        if (!recorded) {
            return recorded.error();
        }
    }

    const std::optional<FileDialogResult> save_result =
        build_save_modal(runtime.browser, runtime.preferences, runtime.scene, browser_input,
                         runtime.external_editor_workflow);
    execute_external_editor_workflow(runtime.browser, runtime.external_editor_workflow);
    if (!save_result.has_value()) {
        return {};
    }
    return handle_file_dialog_result(runtime, *save_result);
}

Result<void> handle_file_dialog_result(ViewerAssembly& runtime, const FileDialogResult& result)
{
    if (result.action == FileDialogAction::open) {
        const ViewerCommandCompletion completion = execute_viewer_file_request(
            runtime, SceneReplacementRequest{SceneReplacementKind::open_model, result.path});
        return record_file_completion(runtime, completion);
    } else {
        const ViewerCommandCompletion completion = execute_viewer_save_request(
            runtime,
            ModelSaveRequest{result.path, result.write_options, true, result.confirm_replacements});
        return record_file_completion(runtime, completion);
    }
}

void build_viewer_panels(ViewerAssembly& runtime, ApplicationUiContext& application,
                         ImGuiID dockspace_id, ViewerCommandDispatcher& commands)
{
    ViewerFrameContext state = frame_context(runtime);
    SceneSession& scene = runtime.scene;
    if (!runtime.hierarchy.browser.presentation_initialized)
        apply_browser_preferences(runtime.hierarchy.browser,
                                  runtime.preferences.browser_presentation);
    build_workspace_dialogs(state, runtime.preferences);
    ViewPanelContext view{dockspace_id,
                          state,
                          *runtime.viewport,
                          scene,
                          runtime.tools,
                          application,
                          runtime.viewport_interaction_owner,
                          runtime.viewport_interaction_region};
    build_3d_view(view);
    build_scene_hierarchy_panel(state, scene, *runtime.viewport, runtime.tools, commands);
    build_model_information(dockspace_id, state, scene);
    build_selection_panel(dockspace_id,
                          {state, scene, *runtime.viewport, runtime.tools.selection(), commands});
    build_measurement_panel(dockspace_id, state, scene, *runtime.viewport, runtime.tools);
    build_status_bar(state, *runtime.engine, scene, *runtime.viewport, runtime.tools);
    build_about_window(state);
    build_help_window(state, scene, *runtime.viewport);
    build_error_modal(state);
    build_save_error_modal(state);
    synchronize_browser_preferences(runtime);
    synchronize_visualization_preferences(runtime);
    state.shell.apply_dock_layout = false;
}

void begin_viewer_frame(ViewerAssembly& runtime) noexcept
{
    complete_viewer_view_frame(runtime);
    apply_viewer_appearance(runtime);
    runtime.scene_workflow.begin_frame();
    runtime.save_workflow.begin_frame();
    runtime.session_replacement_allowed = true;
    advance_viewer_graphics(runtime);
}

[[nodiscard]] Result<void> build_viewer_frame_ui(ViewerAssembly& runtime,
                                                 ApplicationUiContext& application)
{
    ViewerFrameContext state = frame_context(runtime);
    if (runtime.scene.scene)
        runtime.tools.check_hidden(*runtime.scene.scene);
    const ViewerCapabilitySnapshot capabilities = viewer_capabilities(runtime);
    ViewerCommandDispatcher commands;
    commands.begin_frame(capabilities);

    // End all chrome borrows before commands can replace the Viewport.
    {
        const ToolbarBuildContext chrome{
            state,    runtime.toolbar_icons, *runtime.viewport, runtime.tools, capabilities,
            commands, runtime.preferences};
        build_main_menu(chrome);
        build_toolbar(chrome);
    }

    collect_viewer_shortcuts(runtime, application.input(), capabilities, commands);
    const Result<void> dispatched = dispatch_viewer_commands(runtime, commands);
    if (!dispatched) {
        return dispatched.error();
    }

    const ImGuiID dockspace_id = build_main_dockspace(state);
    const Result<void> files = handle_pending_model_files(runtime);
    if (!files) {
        return files.error();
    }

    // Panels may submit Scene/Viewport references. No reset is safe afterward.
    runtime.session_replacement_allowed = false;
    build_viewer_panels(runtime, application, dockspace_id, commands);
    return dispatch_viewer_commands(runtime, commands);
}

void update_input_state(ViewerAssembly& runtime, const ApplicationUpdateContext& context)
{
    runtime.interaction.frame_delta_seconds = context.elapsed_seconds();
    runtime.performance.rate.sample(context.elapsed_seconds());
    runtime.interaction.navigation_active = false;
    runtime.interaction.scene_hovered = false;
    runtime.interaction.control = context.input().modifiers.control;
    runtime.interaction.shift = context.input().modifiers.shift;
    runtime.interaction.application_focused = context.focused();
    runtime.interaction.escape_pressed = context.input().key(InputKey::escape).pressed;
    runtime.interaction.confirmation_down = context.input().key(InputKey::enter).down ||
                                            context.input().key(InputKey::space).down ||
                                            context.input().button(InputButton::left).down;
    const InputTransition& primary = context.input().button(InputButton::left);
    if (primary.click_count == 2) {
        runtime.interaction.primary_double_clicked = true;
    } else if (!primary.down && !primary.released) {
        runtime.interaction.primary_double_clicked = false;
    }
    runtime.notifications.viewport_error.clear();
    if (!context.focused()) {
        runtime.viewport->cancel_interaction();
    }
    if (context.dropped_file_count() != 0) {
        runtime.pending_files.dropped_path = std::string{context.dropped_file(0)};
    }
}

void synchronize_presentation_mode(ViewerAssembly& runtime,
                                   ApplicationUpdateContext& context) noexcept
{
    const bool preparing = !runtime.rendering.graphics_error &&
                           (!viewer_scene_graphics_ready(runtime.rendering, runtime.scene) ||
                            !runtime.rendering.graphics_report.retirement.status.empty());
    const bool synchronized = runtime.rendering.vsync_enabled && !preparing;
    if (synchronized == runtime.rendering.vsync_applied) {
        return;
    }
    context.set_presentation_mode(synchronized ? PresentationMode::synchronized
                                               : PresentationMode::immediate);
    runtime.rendering.vsync_applied = synchronized;
}

class ViewerApplication final : public Application {
  public:
    ViewerApplication(std::filesystem::path asset_root,
                      std::optional<std::string> initial_model_path, bool smoke_mode)
        : asset_root_(std::move(asset_root)), initial_model_path_(std::move(initial_model_path)),
          smoke_mode_(smoke_mode)
    {
    }

    void load_startup_preferences(ApplicationOptions& options)
    {
        options.title = viewer_product(runtime_).name;
        options.window_icon = viewer_window_icon(frame_context(runtime_));
        runtime_.shell.window_title = options.title;
        load_viewer_preferences(runtime_.preferences);
        options.force_d24_depth_buffer = runtime_.preferences.force_d24_depth_buffer;
        if (smoke_mode_)
            return;
        initial_window_ = restore_window_state(runtime_.preferences);
        options.initially_maximized = initial_window_->maximized;
        options.dark_title_bar = runtime_.preferences.appearance.theme == ViewerTheme::dark;
    }

    void save_window_state() const
    {
        if (!initial_window_)
            return;
        const auto stored =
            store_window_state(runtime_.preferences, *initial_window_, maximized_on_exit_);
        if (!stored)
            std::cerr << stored.error().message() << '\n';
    }

    [[nodiscard]] Result<void> start(ApplicationContext& context) noexcept override
    {
        try {
            return start_impl(context);
        } catch (const std::bad_alloc&) {
            fatal_viewer_allocation_failure();
        } catch (...) {
            fatal_unexpected_viewer_exception();
        }
    }

    [[nodiscard]] Result<void> update(ApplicationUpdateContext& context) noexcept override
    {
        try {
            return update_impl(context);
        } catch (const std::bad_alloc&) {
            fatal_viewer_allocation_failure();
        } catch (...) {
            fatal_unexpected_viewer_exception();
        }
    }

    [[nodiscard]] Result<void> build_ui(ApplicationUiContext& context) noexcept override
    {
        try {
            Result<void> built = build_viewer_frame_ui(runtime_, context);
            initial_ui_frame_built_ = true;
            return built;
        } catch (const std::bad_alloc&) {
            fatal_viewer_allocation_failure();
        } catch (...) {
            fatal_unexpected_viewer_exception();
        }
    }

    void stop(ApplicationContext& context) noexcept override
    {
        maximized_on_exit_ = context.window_maximized();
        if (runtime_.viewport_interaction_owner.is_valid()) {
            context.interaction_arbiter().destroy_owner(runtime_.viewport_interaction_owner);
        }
        runtime_.toolbar_icons = {};
        runtime_.presentation = {};
        runtime_.viewport.reset();
        runtime_.scene = {};
        runtime_.engine = nullptr;
        runtime_.interaction_arbiter = nullptr;
    }

  private:
    [[nodiscard]] Result<void> start_impl(ApplicationContext& context)
    {
        runtime_.interaction_arbiter = &context.interaction_arbiter();
        const Result<void> initialized = initialize_viewer_engine(runtime_, context.engine());
        if (!initialized) {
            return initialized.error();
        }

        if (const auto restored = apply_viewer_workspace(runtime_); !restored)
            return restored.error();
        if (!smoke_mode_) {
            const auto layout = load_viewer_layout(runtime_.shell, runtime_.preferences);
            if (!layout) {
                std::cerr << layout.error().message() << '\n';
            }
        }
        capture_context_diagnostics(context.graphics_context(), runtime_.diagnostics);
        initialize_viewer_presentation(runtime_, asset_root_, context.dpi_scale());
        const Result<InteractionOwnerId> owner =
            context.interaction_arbiter().create_owner(InteractionPriority::normal);
        if (!owner) {
            return owner.error();
        }
        runtime_.viewport_interaction_owner = owner.value();
        return {};
    }

    [[nodiscard]] Result<void> complete_deferred_startup()
    {
        if (!initial_ui_frame_built_) {
            return {};
        }
        if (!initial_model_path_.has_value()) {
            return {};
        }

        std::string path = std::move(*initial_model_path_);
        initial_model_path_.reset();
        const ViewerCommandCompletion completion = execute_viewer_file_request(
            runtime_, SceneReplacementRequest{SceneReplacementKind::open_model, std::move(path)});
        return record_file_completion(runtime_, completion);
    }

    [[nodiscard]] Result<void> validate_smoke_frame() const
    {
        if (smoke_mode_ && (runtime_.presentation.main_font == nullptr ||
                            ImGui::GetIO().FontDefault != runtime_.presentation.main_font ||
                            std::string_view{runtime_.presentation.main_font->GetDebugName()} !=
                                "DroidSans.ttf")) {
            return Error{ErrorCode::graphics_initialization_failed,
                         "Viewer DroidSans.ttf asset is not the default presentation font"};
        }
        if (smoke_mode_ && update_count_ >= 4 && !runtime_.notifications.viewport_error.empty()) {
            return Error{ErrorCode::invalid_interaction_region,
                         runtime_.notifications.viewport_error};
        }
        return {};
    }

    void advance_smoke_frame(ApplicationUpdateContext& context)
    {
        if (!smoke_mode_) {
            return;
        }
        if (update_count_ == 2) {
            runtime_.shell.show_3d_view = false;
        } else if (update_count_ == 3) {
            runtime_.shell.show_3d_view = true;
        }
        if (update_count_ >= 4) {
            context.request_exit();
        }
    }

    [[nodiscard]] Result<void> update_impl(ApplicationUpdateContext& context)
    {
        // Observe the completed render before a controller can retire its Scene.
        begin_viewer_frame(runtime_);
        ++update_count_;
        const Result<void> smoke_frame = validate_smoke_frame();
        if (!smoke_frame) {
            return smoke_frame.error();
        }

        update_input_state(runtime_, context);
        synchronize_presentation_mode(runtime_, context);
        const Result<void> startup = complete_deferred_startup();
        if (!startup) {
            return startup.error();
        }
        advance_smoke_frame(context);
        if (runtime_.exit_requested) {
            context.request_exit();
        }
        return synchronize_window_title(runtime_, context);
    }

    std::filesystem::path asset_root_;
    std::optional<std::string> initial_model_path_;
    bool smoke_mode_ = false;
    std::optional<ViewerWindowState> initial_window_;
    bool maximized_on_exit_ = false;
    bool initial_ui_frame_built_ = false;
    std::uint32_t update_count_ = 0;
    ViewerAssembly runtime_;
};

[[nodiscard]] bool environment_cannot_create_context(ErrorCode code) noexcept
{
    return code == ErrorCode::graphics_initialization_failed ||
           code == ErrorCode::graphics_context_unavailable ||
           code == ErrorCode::unsupported_graphics_version;
}

[[nodiscard]] bool viewer_smoke_mode(int argument_count, char** arguments) noexcept
{
    return argument_count >= 2 && arguments && arguments[1] &&
           std::string_view{arguments[1]} == "--smoke";
}

int run_viewer_entry(int argument_count, char** arguments)
{
    try {
        const bool smoke_mode = viewer_smoke_mode(argument_count, arguments);
        ViewerApplication application{
            viewer_asset_root(argument_count, arguments),
            initial_viewer_model_path(argument_count, arguments, smoke_mode), smoke_mode};
        ApplicationOptions options;
        application.load_startup_preferences(options);
        options.initial_window_extent = {1600, 900};
        options.presentation_mode = PresentationMode::synchronized;
        options.initial_visibility =
            smoke_mode ? ApplicationWindowVisibility::hidden : ApplicationWindowVisibility::visible;
        const Result<int> result = run_application(options, application);
        if (result) {
            application.save_window_state();
            return result.value();
        }
        if (smoke_mode && environment_cannot_create_context(result.error().code())) {
            return 77;
        }
        std::cerr << options.title << " failed [" << error_category(result.error().code())
                  << "]: " << result.error().message() << '\n';
        return 1;
    } catch (const std::bad_alloc&) {
        fatal_viewer_allocation_failure();
    } catch (...) {
        fatal_unexpected_viewer_exception();
    }
}

} // namespace elf3d::viewer
