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
| **Model Information** | Scene statistics and load diagnostics |
| **Properties** | Selected object/resource details and highlight settings |
| **Rendering** | Background, studio lighting, display transform, and camera evidence |
| **Measurement** | Distance tool, units, and overlay style |
| **Navigation Settings** | Navigation sensitivity and camera state |
| **Status Bar** | Active tool, viewport, and frame information |

Use **Window** to show or hide panels. **Window > Reset Dock Layout** restores
Scene Browser above the other inspector tabs in the right column and preserves
its current width. The 3D viewport tab displays the loaded model filename,
including its extension, and uses **3D View** when the scene is empty.

Settings and docking are session-local until **Window > Save Settings** is used.
That command saves the current appearance, browser options, independent preset
settings and versioned `.layout` file. **Reset Settings**, beside it, restores
application defaults and the default dock arrangement and removes only this
product's saved settings. It does not modify the model or another application's
profile. **Reset Dock Layout** changes only the panel arrangement.

**Window > Graphics** shows the active viewport depth mode. Viewer uses
reversed-Z with a 32-bit floating-point depth buffer when supported and
selects D24 otherwise. To force D24, enable **Force D24 depth buffer**, choose
**Window > Save Settings**, and restart Viewer. Clear the checkbox and save to
restore automatic selection at the next launch.

## Rendering Controls

The main toolbar has one icon per visualization preset; View offers the same
commands. The active icon is highlighted. Detailed controls are in **Rendering**,
so no extra control row occupies the scene canvas. The narrow toolbar keeps
commands available through its overflow and the menus.

| Preset | Inspection purpose |
| --- | --- |
| PBR | Authored glTF materials, calibrated lighting and optical appearance |
| Textured | Base color, textures and vertex colors under simple studio light |
| Unlit | Base-color content without illumination |
| Solid | Opaque matte shape, with selectable color source and normal style |
| Solid + Wireframe | Opaque fill with antialiased triangle edges |
| Wireframe | Triangle edges with foreground surfaces occluding rear edges |
| Normals | World- or view-space geometry normals encoded as RGB |
| Face Orientation | Blue front faces and coral back faces; effectively two-sided |
| UV Checker | Procedural UV0, UV1 or base-color-mapping checker; missing-UV indication |

Each preset has independent options and **Reset This Preset**. Edge width is
specified in logical UI pixels; optional density fading reduces clutter on dense
triangles. **Show Hidden Edges** adds subdued rear edges in Wireframe and costs
an additional pass; it does not enable through-selection. PBR and Textured also
support optional triangle edges. Geometry diagnostics remain opaque and do not
rewrite materials. Picking remains geometric rather than texture-alpha-aware.

The viewport background defaults to white and stays white independently of
exposure and tone mapping. Explicit background colors are preserved per preset.
PBR is the startup preset, VSync is on and render scale is 100%; 50% and 25% are
also available. Idle 3D content reuses its last resolved texture while the UI and
window continue processing events. **Model Information** shows resource counters.

In PBR, choose **Rendering → Lighting → Environment**. **Design Interior** is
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

**Camera Evidence** displays and copies the camera local matrix, perspective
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
| Plain surface click in Select mode | Set a navigation anchor |
| `F` | Fit visible content |
| `Home` | Reset the camera |

Left-drag while holding any movement key to turn about the camera's current
position. Pressing a movement key during an orbit switches to the same mode.
Releasing the key stops movement. The turn continues in place until the drag
ends. The next plain left drag uses the usual orbit center.

During a drag the pointer is captured, so movement can continue beyond the edge
of the 3D panel. Open **Camera > Navigation Settings...** to change orbit, pan,
zoom, and vertical-orbit behavior.

## Selection and Visibility

Activate selection with `Shift+S`, **Tools > Select**, or the Select toolbar button.

| Input or command | Action |
| --- | --- |
| `Ctrl` + left click | Replace selection with visible geometry |
| `Ctrl` + `Shift` + left click | Toggle visible geometry in the selection |
| Browser row click | Replace selection with the authored object or resource |
| `Ctrl` + browser row click | Toggle membership |
| `Shift` + browser row click | Select a range in the current visible list |
| **Select All** / **Clear Selection** | Select the current hierarchy / clear selection |
| `Escape` | Clear selection |
| `Shift` + left click | Hide visible geometry |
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

Search keeps matching ancestors. The Type and Visibility filters precede Search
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

Activate the distance tool with `M`, **Tools > Measure Distance**, or the
Measurement panel.

1. Click the first visible surface.
2. Move the pointer to preview the result.
3. Click the second visible surface.

Use `Escape` to cancel an incomplete measurement and `Delete` to clear the
measurement. The panel provides automatic metric, meter, centimeter,
millimeter, foot, and inch display modes plus overlay style controls.

## Menus

- **File**: Open, Save As, Reload, Close Scene, Exit. Both `Ctrl+S` and
  `Ctrl+Shift+S` open Save As, including after a previous save. Existing targets
  require an explicit Replace confirmation. Hidden/selected subsets do not limit
  the saved canonical Document.
- **View**: nine visualization presets, Rendering Settings and camera controls.
- **Window**: panels, status bar, layout reset, theme, UI scale and fonts.
- **Tools**: Select, Measure Distance and measurement actions/settings.
- **Selection**: select all, clear, hide, show, isolate, show all, settings.
- **Help**: About Elf3D.

Keyboard shortcuts are suspended while a modal dialog or text editor has input
focus.

**Open** presents the local glTF asset browser with favorites, locations,
storage, recent folders, path and search controls, and an explicit selected-file
area. **About Elf3D** shows the viewer version, supported model and graphics
formats, platform, license, and expandable build details.
The last folder of a successfully opened or saved model is remembered in the
current session and included when **Save Settings** is used.

Window > Theme switches between Light and Dark. UI Scale adjusts interface
spacing and fonts together; Fonts > Text Size adjusts text independently. These
settings affect the current session without resetting your docking layout or
changing the model. Use **Save Settings** to retain them for the next launch. Light and 100% are the defaults. Repeated scale changes derive from the
original style, rather than accumulating rounding changes.

Backface Culling is a per-Viewport view override, available through the View
menu and Rendering panel. It defaults to respecting authored material sidedness.
Disabling it displays and picks both faces, including navigation focus depth,
without editing materials or changing Save As output.
