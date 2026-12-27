#ifndef ELF3D_VIEWER_SELECTION_ACTIONS_HPP
#define ELF3D_VIEWER_SELECTION_ACTIONS_HPP

#include <elf3d/core/result.h>
#include <elf3d/model.h>

namespace elf3d {
class Viewport;
namespace viewer {
struct ViewerFrameContext;
struct SceneSession;
class SelectionTool;
class ViewerCommandDispatcher;

// Immediate application UI context. No reference survives the draw call.
struct SelectionActionContext {
    ViewerFrameContext& frame;
    const SceneSession& scene;
    Viewport& viewport;
    SelectionTool& selection;
    ViewerCommandDispatcher& commands;
};
[[nodiscard]] Result<void> select_authored_users(const SelectionActionContext& context,
                                                 MeshId mesh);
void draw_selection_action_buttons(const SelectionActionContext& context);
void draw_selection_action_menu(const SelectionActionContext& context);
} // namespace viewer
} // namespace elf3d

#endif
