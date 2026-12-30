# Elf3D Reference Viewer

This document is the complete command and control reference for the desktop
viewer. For a task-oriented walkthrough, see `GUIDE.md`.

## Opening Models

The viewer accepts `.gltf` and `.glb` files through:

- **File > Open...**;
- the Open toolbar button or `Ctrl+O`;
- drag and drop;
- the first command-line argument.

**Reload** opens the current file again. **Close Scene** returns to an empty
scene. A failed load leaves the current scene open and displays an error.
The toolbar file group contains Open followed by Save As; Reload remains in the
File menu.

At launch, the first interface frame uses an empty viewport without creating
the main PBR pipeline or studio environment. A model passed on the command line
is opened only after that first interface frame.

Double-clicking a file in Save As chooses it as the save target and retains the
replacement confirmation. Right-click a file in either model dialog to open it
in Elf3D, copy its quoted full path, inspect its properties, or send it to an
installed EmEditor, Notepad, or Notepad++. Missing editors are shown disabled.

## Workspace

| Area | Purpose |
| --- | --- |
| **3D View** | View the scene and navigate with the mouse or keyboard |
| **Scene Browser** | Authored objects, mesh resources, selection, and visibility |
| **Model Information** | Mesh, primitive, triangle and vertex counts, with expandable details |
| **Properties** | Selected object or resource details |
| **Measurement** | Distance results, axis differences and pins |
| **Status Bar** | Current mode, selection and viewport information |

Scene Browser and Model Information share the right column by default.
Use **Window** to open Properties or Measurement. **Window > Reset Dock
Layout** restores the panel arrangement. The 3D tab shows the loaded
filename, including its extension, or **3D View** when the scene is empty.

**Tools > Theme** switches between Dark (the default) and Light. Viewer
automatically remembers the theme, maximized window state and last folder
used to open a model successfully. In **Tools > Customize...**, use
**Interface** for scale, fonts and the status bar. Use **Toolbars** to
show or hide the File, Camera, Interaction Modes and Visualization groups.

**Window > Save Settings** stores your interface choices, browser options,
preset variants, camera controls, widgets and versioned `.layout` file.
**Window > Reset Settings** restores the defaults and dock arrangement
for this product. Reset keeps the last successful Open folder. These
commands leave model data untouched.

**Tools > Options... > Graphics** shows the active viewport depth mode. Viewer uses
reversed-Z with a 32-bit floating-point depth buffer when supported and
selects D24 otherwise. To force D24, enable **Force D24 depth buffer**, choose
**Window > Save Settings**, and restart Viewer. Clear the checkbox and save to
restore automatic selection at the next launch.

## Rendering Controls

The toolbar gives eight presets five positions. Click a gray icon to use
the preset it shows. Click the active colored icon again to switch between
the two presets in a pair. Switch away and back to recall the last variant.
The **View** menu also offers direct access to presets.

Right-click a preset or click its lower-right arrow to edit it. You can
choose a variant in an inactive group without activating it. Move along
the toolbar to inspect other options. A drag on a control keeps the camera
still. **View > Rendering Settings...** opens the active preset's options.
On narrow windows, use the toolbar overflow menu.

| Position | Inspection purpose |
| --- | --- |
| PBR | Authored glTF materials, lighting and optical appearance |
| Textured / Unlit | Base color, textures and vertex colors with simple lighting or without illumination |
| Wireframe / Solid | Triangle edges over an optional opaque fill, or a matte surface with color and normal controls |
| Normals / Face Orientation | World or view normals as RGB, or blue front faces and coral back faces |
| UV Checker | UV0, UV1 or base-color mapping with a missing-UV indication |

Wireframe starts with **Solid fill** enabled. Clear it to inspect just the edges.

Each preset has independent options and **Reset This Preset**. Edge width is
specified in logical UI pixels; optional density fading reduces clutter on dense
triangles. **Show Hidden Edges** adds subdued rear edges in Wireframe and costs
an additional pass; it does not enable through-selection. PBR and Textured also
support optional triangle edges. Geometry diagnostics remain opaque and do not
rewrite materials. Picking remains geometric rather than texture-alpha-aware.

The default background follows the theme. Each preset can have its own
background color, independent of exposure and tone mapping. PBR is the
startup preset. VSync starts on and render scale starts at 100%. Change
them in **Tools > Options... > Graphics**. The other scales are 50% and 25%.
An idle view reuses the last resolved texture while the UI processes events.

Right-click **PBR** and open **Lighting > Environment**. **Design Interior** is
the default and gives near-neutral daylight with rounded highlights. **Gothic
Palace** gives colorful reflections from stained glass and candlelight.
**Studio** gives calibrated reference lighting with softbox highlights.
The environment lights and reflects in the model. The background has separate
controls.

PBR lighting defaults to directional intensity `3.0`, environment intensity `1.35`,
environment rotation `0 degrees`, exposure `0 EV`, Standard tone mapping and
legacy ambient `0.0`. **Reset Lighting** restores these settings and selects
Design Interior. **PBR Neutral** and **None** remain available. Other presets
retain their independent display transform. **Save Settings** stores the
environment choice and the other PBR settings across launches. A saved pair
of intensities, including `2.0` and `2.0`, takes precedence over the defaults.

**Lightmaps** defaults to **Auto**. Surfaces with a usable material lightmap
and matching UVs use **Baked PBR**. Baked light and shadows combine with
reflections, emission and glass transmission. Other surfaces keep realtime
PBR. Select **Realtime** to ignore the maps or **Lightmap Only** to inspect
the baked lighting on white.

**Auto baked exposure** estimates exposure from the maps during loading.
Turn it off to set **Baked exposure** manually. **Lightmap intensity** scales
the authored irradiance. **Realtime exposure** affects realtime lighting,
reflections and emission. **Reset Lighting** restores Auto, automatic baked
exposure and an intensity multiplier of 1.

**Ambient Occlusion** adjusts soft contact shadows on realtime surfaces from
`0` (off) to `1`. The default is `0.35`. Move the slider to zero for a
comparison without changing the environment or exposure. **Reset Lighting**
restores the default. **Save Settings** remembers an explicit zero too.

Under **Help > Diagnostics**, **Camera Evidence** displays and copies the camera local matrix, perspective
field of view and depth range, viewport extent, and all current lighting,
environment, and display-transform settings for repeatable comparisons.

**Navigation Settings** includes the default-on focus-depth orbit anchor. Turn
it off only to compare orbit-entry behavior; ordinary navigation retains the
anchored behavior.

## Navigation Controls

Keep the pointer over **3D View**. Movement keys work without a mouse button.

| Input | Action |
| --- | --- |
| Left drag | Orbit |
| `Space` + left drag | Look around from current position |
| `X` + left drag | Pan |
| `Z` + left drag | Dolly |
| Middle drag | Pan |
| Right drag | Slower pan |
| Mouse wheel | Dolly |
| `W` / `S` | Move forward or backward along the viewing direction |
| `A` / `D` | Move left or right relative to the camera |
| `Q` / `E` | Move down or up along global Y |
| Plain surface click in Navigation or Selection Mode | Set a navigation anchor |
| `F` | Fit visible content |
| `Home` | Reset the camera |

Left-drag while holding any movement key to turn about the camera's current
position. Pressing a movement key during an orbit switches to the same mode.
Releasing the key stops movement. The turn continues in place until the drag
ends. The next plain left drag uses the usual orbit center.

During a drag the pointer is captured, so movement can continue beyond the edge
of the 3D panel. Use **View > Camera > Navigation Settings...** or right-click
the mode button and open **Navigation Settings**. By default, Selection
and Measure share the navigation controls. Clear **Use Navigation Mode
settings** in either mode to tune its orbit, pan, zoom and vertical direction
independently.

### Corner widgets

Viewer starts in **Navigation Mode** (`N`), with an averaged FPS counter in
the lower right and no object hover outlines. **Selection Mode** starts
with a view cube in the upper right. **Measure Mode** starts with XYZ axes
there. The FPS reading updates at most three times per second.

Right-click any widget or a small mark in a free corner to choose the cube,
axes, FPS or Off. You can also edit all four corners on the mode button's
**Widgets** tab. **Show orbit center** displays a marker during an orbit.
It starts hidden. Use **Window > Save Settings** to keep your choices.

Click a face, edge or corner of the cube for one of 26 directions, or click
an axis endpoint for its principal view. Drag to orbit, hold `Alt` to snap
or press `Escape` to cancel. A turn preserves the camera distance and the
orbit center's position in the image. **View > Camera > Standard Views**
also offers six principal directions and an isometric view.

## Selection and Visibility

Use `Shift+S`, **Tools > Selection Mode** or the Selection Mode toolbar button.

| Input or command | Action |
| --- | --- |
| `Ctrl` + left click | Replace selection with visible geometry |
| `Ctrl` + `Shift` + left click | Toggle visible geometry in the selection |
| Browser row click | Replace selection with the authored object or resource |
| `Ctrl` + browser row click | Toggle membership |
| `Shift` + browser row click | Select a range in the current visible list |
| **Select All** / **Clear Selection** | Select the current hierarchy / clear selection |
| `Escape` | Cancel a gesture or clear selection when idle |
| `Shift` + left click | Hide visible geometry |
| **Restore Last Hidden** | Restore the last object hidden by Shift-click |
| **Hide Selected** | Hide all selected entities |
| **Show Selected** | Show selected entities and required ancestors |
| **Show All** | Restore scene visibility and exit isolation |
| **Isolate Selected** | Display the union of selected hierarchy branches |
| **Exit Isolation** | Return to normal scene visibility |

**Objects** shows authored scenes, detached forests under **Outside Scenes**,
and **Runtime Objects** such as the application camera. **Meshes** shows the
retained Document mesh table and its primitives, including unused resources.
The viewer retains its existing default import policy, so this tab covers the
supported resources retained by that policy. A Scene without a Document keeps
its runtime tree and explains why resource data is unavailable.

In Selection Mode, hover over a surface to outline the visible object. A solid
underline marks the matching row in Scene Browser. A dashed underline marks
its nearest visible ancestor. Hover keeps the current selection, filters,
expansion and scroll position. Point at a name to preview the corresponding
geometry. Groups, meshes and primitives show all matching visible instances
after a 200 ms pause. The eye and expansion controls act independently.

Use `Enter` and `Shift+Enter` to step through direct search matches.
**Restore filters** returns to the previous filters and scroll position
after Reveal. Search keeps matching ancestors. The Type and Visibility filters precede Search
in one row. Expand/Collapse and compact Hide/Show/Show All actions follow. Empty
scenes show a short empty state instead of a blank resource table. Meshes offers
Mesh Tree and a sortable Primitive List with material filtering. Shift selection
follows the visible, filtered and sorted order. Explicit Reveal operations expand
ancestors and scroll to an object, mesh, primitive or material relationship.
Names are compact, with ellipsis and complete tooltips; names never identify an
object. Resource selection highlights its active primitive instances while
remaining separate from object selection. Resource context actions explicitly
frame, hide, show or isolate all active instances of the clicked row in the
current view. Unused resources remain inspectable without spatial actions.
Switching tabs preserves the semantic selection domain.

Selection stores validated typed IDs. All selected object subtrees receive
viewport feedback, including runtime-only objects. Properties is read-only and
shows geometry, material, transform and relationship details; multi-selection
uses aggregate counts and Mixed values. Shared resource actions state their scope
as all active instances. Visibility eye glyphs distinguish local, inherited and
mixed states. Isolation is
independent of object visibility, and **Show All** also exits isolation and
clears view-local primitive masks.
Selection and view hiding do not remove geometry from **Save As** output.

## Measurement

Use `M`, **Tools > Measure Mode** or the Measure Mode toolbar button.
Open **Window > Measurement** to inspect and pin results.

1. Click the first visible surface.
2. Move the pointer to preview the result.
3. Click the second visible surface.

Drag either endpoint of a completed measurement. Press `Escape` or release
away from a surface to restore its previous position. **Pin measurement**
keeps up to eight distances in this scene. The panel shows signed axis
differences and a copy action. Pins are temporary and stay out of model files.

Use `Escape` to cancel an incomplete measurement and `Delete` to clear the
working distance. Right-click **Measure Mode** and open **Measurement**
to choose automatic metric, meter, centimeter, millimeter, foot or inch
display and adjust the overlay style.

## Menus

- **File**: Open, Save As, Reload, Close Scene, Exit. Both `Ctrl+S` and
  `Ctrl+Shift+S` open Save As, including after a previous save. Existing targets
  require an explicit Replace confirmation. Hidden/selected subsets do not limit
  the saved canonical Document.
- **View** offers visualization presets, Rendering Settings and camera controls.
- **Window** shows panels, resets docking and saves or resets settings.
- **Tools** switches modes and opens measurement, theme, interface and graphics settings.
- **Selection** controls selection, visibility and isolation.
- **Help** includes shortcuts, model limitations, diagnostics and About Elf3D Viewer.

Keyboard shortcuts are suspended while a modal dialog or text editor has input
focus.

**Open** presents the local glTF asset browser with favorites, locations,
storage, recent folders, path and search controls, and an explicit selected-file
area. Opening a model successfully changes the folder used next time.
Canceling the dialog or a failed load keeps the previous folder.
**About Elf3D Viewer** shows the version, supported model and graphics
formats, platform, license and expandable build details.

**View > Backface Culling** is a per-viewport override. By default Viewer
respects authored material sidedness.
Disabling it displays and picks both faces, including navigation focus depth,
without editing materials or changing Save As output.
