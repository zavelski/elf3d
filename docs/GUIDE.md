# Elf3D Viewer Practical User Guide

This is the informal, task-oriented guide to the reference viewer. For the
complete command and control listing, see `VIEWER.md`.

## Starting the Viewer

Run the Release build:

```powershell
.\x64\elf3d_viewer.exe
```

Open a model immediately:

```powershell
.\x64\elf3d_viewer.exe "C:\Models\scene.gltf"
```

The viewer accepts `.gltf` and `.glb` files. You can also:

- choose **File > Open...**;
- click the Open toolbar button;
- drag and drop a model onto the window.

Save a loaded model with **File > Save As...**, `Ctrl+S` or `Ctrl+Shift+S`, or the Save As
toolbar button immediately after Open.

Viewer remembers the last successful Open folder, window maximization and
theme automatically. Use **Window > Save Settings** to keep your preset
choices, mode settings, toolbar groups and panel layout across launches.
**Window > Reset Settings** restores the defaults.

In Save As, double-click an existing file to select it as the save target; the
viewer still asks before replacing it. Right-click a model file in either file
dialog for **Open**, **Copy as path**, **Properties**, and optional editor
commands. **Edit in EmEditor**, **Edit in Notepad**, and **Edit in Notepad++**
are enabled only when the corresponding program is installed.

Without a model, Elf3D starts with an empty 3D view. The initial empty viewport
does not compile the main PBR pipeline or generate studio lighting resources,
and a command-line model is opened only after the first interface frame.
Loading is synchronous, so a large model can still temporarily freeze later
frames. If loading fails, the current scene remains open.

If you copy the viewer elsewhere, keep its `assets` directory beside the
executable; it contains the UI font and toolbar icons.

## The Interface at a Glance

The main window starts with **3D View** on the left. On the right,
**Scene Browser** lists objects, mesh resources and visibility controls.
Below it, **Model Information** shows the key geometry counts first.
Expand the sections below the counts for details.

Open **Window > Properties** to inspect selected items or **Window >
Measurement** to see distances and pins. **Window > Reset Dock Layout**
restores the arrangement. You can show or hide whole groups of toolbar
buttons in **Tools > Customize... > Toolbars**.

Right-click a toolbar button with options or click its lower-right arrow.
For example, right-click PBR to adjust lighting. With options open, move
along the toolbar to inspect other buttons. Open and Save As go straight
to their file dialogs.

## Scene Navigation

Keep the pointer over the **3D View**. You can move with the keyboard alone,
even before your first click.

| Input | Action |
| --- | --- |
| Left drag | Orbit around the current working center. |
| `Space` + left drag | Look around from the current camera position. |
| `X` + left drag | Pan. |
| `Z` + left drag | Dolly forward or backward. |
| Middle drag | Pan. |
| Right drag | Slower pan. |
| Mouse wheel | Dolly forward or backward. |
| `W` / `S` | Move forward or backward along the viewing direction. |
| `A` / `D` | Move left or right relative to the camera. |
| `Q` / `E` | Move downward or upward on the global Y axis. |
| Plain click on geometry in Navigation or Selection Mode | Set that surface point as the navigation anchor. |
| `F` | Fit all currently visible content. |
| `Home` | Reset the camera. |

To walk through a model, hold `W` and drag with the left mouse button to steer.
With any movement key held, the drag turns the camera about its current
position. This also works if you press the key partway through an orbit.
Release the key to stop moving and keep looking around until you release
the mouse button. To look around without taking a step, hold `Space` as you
start the drag.

To inspect an object, click its surface and scroll toward it. A new plain left
drag chooses an orbit center from the visible scene. Use middle drag for small
framing corrections and press `F` to fit the visible scene.

During an active drag, Elf3D hides and captures the pointer. You can therefore
continue dragging beyond the edge of the 3D panel. Switching between held mouse
buttons changes navigation mode without releasing the pointer.

Viewer starts in **Navigation Mode**. Press `Shift+S` to try **Selection
Mode**. Click a window or door in the model and then the top face of the
view cube. The camera turns around the same point at the same zoom. Edges
and corners give diagonal views. Drag the cube to orbit freely, hold `Alt`
to snap or press `Escape` to cancel. Press `N` to return to navigation.

Right-click any corner widget or the small mark in a free corner to choose
a cube, XYZ axes, an averaged FPS counter or Off. Navigation Mode starts
with FPS in the lower right. Selection Mode starts with the cube and
Measure Mode with the axes, both in the upper right.

### Navigation Settings

Right-click the mode button and choose **Navigation Settings** to adjust
orbit, pan, zoom and vertical direction. The modes share these controls by
default. For example, clear **Use Navigation Mode settings** in Measure
Mode to slow down the camera only while measuring.

The **Widgets** tab controls the four corners and the optional orbit
center marker for that mode. Dragging a slider keeps the camera still
even if the pointer leaves the dialog.

Keyboard shortcuts are suppressed while typing into a text field or while a
modal dialog is open.

## Selecting Objects

Use `Shift+S`, **Tools > Selection Mode** or the Selection Mode toolbar button.

Point at a visible surface to find it in **Scene Browser**. A dashed
underline indicates the nearest visible parent. To find an object in the
scene, point at its name instead. Pause on a group or mesh to see all its
visible instances at once. The preview leaves the tree and selection in place.

Use `Ctrl` + left click in the 3D view to select. A plain click sets the
navigation anchor.

You can also click an item directly in **Scene Browser**. Hierarchy selection
can select cameras and transform-only entities, while viewport selection only
hits visible rendered geometry.

Open **Properties** to inspect the following details.

- selected entity and mesh IDs;
- primitive and triangle indices;
- world-space hit position, normal, and distance;
- highlight color and strength;
- selection diagnostics.

Use `Ctrl` + `Shift` + viewport click or `Ctrl` + browser click to toggle
membership. A `Shift` + browser click selects a range. Use `Enter` and
`Shift+Enter` to move through search matches. Press `Shift+F` to frame
the selection. Press `Escape` to cancel an active gesture or clear the
selection when idle.

## Visibility and Isolation

Use **Selection** or the context menu in **Scene Browser** to manage visibility.

- **Hide Selected** persistently hides all selected entities;
- **Show Selected** shows selected entities and any hidden ancestors;
- **Restore Last Hidden** restores the last object hidden with a Shift-click.
- **Show All** restores persistent visibility for all entities and exits isolation.
- **Isolate Selected** temporarily displays the union of selected hierarchy branches;
- **Exit Isolation** returns to ordinary visibility.

You can also:

- `Shift` + left-click a visible object to hide it immediately;
- use each hierarchy row's **Hide/Show** button;
- right-click a hierarchy row for Select, Hide, Show, and Isolate commands.

Isolation is separate from scene visibility. **Show All** resets both states.
Selection and view hiding do not remove geometry from **Save As** output.

The hierarchy distinguishes:

- `local hidden`: the entity itself was hidden;
- `inherited hidden`: an ancestor is hidden;
- `isolated`: the current isolation root.

## Measuring Distance

Use `M`, **Tools > Measure Mode** or the Measure Mode toolbar button.
Open **Window > Measurement** to review and pin results.

1. Click a visible surface to place the first point.
2. Move the pointer to preview the second point and distance.
3. Click another visible surface to complete the measurement.
4. Drag either endpoint to refine it. Press `Escape` to undo that drag.
5. In **Measurement**, choose **Pin measurement** to keep the result while
   you measure another distance. You can keep eight pins per scene.

The result is a point-to-point distance in world space. The canonical value is
meters, but the display can use:

- automatic metric units;
- meters;
- centimeters;
- millimeters;
- feet;
- inches.

Right-click **Measure Mode** and open its **Measurement** tab to set units,
line and marker colors, thickness, marker radius and depth testing.

Shortcuts:

- `Escape` cancels an incomplete measurement;
- `Delete` clears the measurement.

Switching back to Selection Mode cancels an incomplete first point. A completed
measurement remains visible when changing tools.

Measurement points follow their scene geometry. Hidden or isolated
geometry cannot be picked. If an existing anchor becomes hidden or isolated, the
measurement remains stored but its overlay is suppressed.

## Rendering and Model Information

Right-click the **PBR** toolbar button to adjust these settings.

- viewport clear color;
- light direction;
- directional light intensity;
- environment intensity and rotation;
- **Lightmaps** with Auto, Realtime, Lightmap Only and Baked PBR modes;
- automatic or manual baked exposure and lightmap intensity;
- **Ambient Occlusion** on realtime surfaces (default `0.35`, off at `0`);
- realtime exposure and Standard, PBR Neutral, or diagnostic-none tone mapping;
- compatibility-only legacy ambient intensity;
- lighting reset.

PBR starts with Design Interior, directional intensity `3.0` and environment
intensity `1.35`. The stronger directional light makes changes in surface
orientation easier to see. **Reset Lighting** restores these defaults if a
saved profile uses different values.
Use environment intensity for ordinary brightness/reflection adjustment, and
rotate it to reposition highlights. In **Help > Diagnostics**, expand
**Camera Evidence** to copy camera, projection, viewport, lighting and
display values for repeatable screenshots.

The **Model Information** panel is the first place to check when a model looks
incomplete. It reports:

- entity, mesh, material, image, and texture counts;
- decoded image memory;
- primitives, vertices, indices, and triangles;
- model bounds;
- draw calls and GPU texture activity;
- import compatibility diagnostics.

A model can load successfully while still producing compatibility or
resource-limit diagnostics.

## Menu Reference

- **File**: Open, Save As, Reload, Close Scene, and Exit. Save As exports the
  loaded model as `.gltf` or `.glb` and asks before replacing an existing file.
- **View** provides rendering presets, backface culling and **Camera**
  controls for framing, standard views and navigation settings.
- **Tools** switches modes and contains **Measurement** actions, **Theme**,
  **Customize...** for interface scale and toolbars, and **Options...** for
  graphics and settings information.
- **Selection** controls visibility, isolation and selection settings.
- **Window** controls panel visibility, layout and saved settings.
- **Help** offers shortcuts, model limitations, diagnostics and About Elf3D Viewer.

**Close Scene** returns to an empty scene. **Reload** is available only for
imported models.

The active visualization icon is colored. Click a gray icon to use its
displayed view. Click an active **Textured**, **Wireframe** or **Normals**
icon again to switch to **Unlit**, **Solid** or **Face Orientation**.
Another click switches back. PBR and UV Checker each have a dedicated
button. For triangle edges over an opaque shape, use **Wireframe** with
**Solid fill** enabled. See [the Viewer reference](VIEWER.md#rendering-controls)
for preset options and picking behavior.
