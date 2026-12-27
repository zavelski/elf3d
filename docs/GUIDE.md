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

Elf3D remembers the last model folder for this session. **Window > Save Settings**
explicitly retains it, appearance, preset options and docking for later launches.
**Reset Settings** restores defaults; ordinary session changes are not autosaved.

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

The main window is a dockable workspace:

- **3D View** displays the scene and supports mouse and keyboard navigation
- **Scene Browser** shows entities, cameras, parent-child relationships, and
  visibility;
- **Model Information** shows geometry, material, image, renderer, and import
  diagnostics;
- **Properties** shows the current selection, hit details, and highlight
  settings;
- **Rendering** controls the background color and lighting;
- **Measurement** controls distance measurement and its overlay;
- **Navigation Settings** controls navigation sensitivity and shows the current
  camera state;
- **Status Bar** shows the active tool, selection, viewport, and
  performance information.

Panels can be shown or hidden from **Window**. Use **Window > Reset Dock Layout** if the
docking arrangement becomes inconvenient.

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
| Plain click on geometry while Select is active | Set that surface point as the navigation anchor. |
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

A small left movement is treated as a click; movement beyond the click threshold
becomes navigation. The threshold can be changed in the **Selection** panel.

Navigation takes priority once a gesture becomes a drag. This allows you to
orbit and pan even while the measurement tool is active.

### Navigation Settings

Open **Camera > Navigation Settings...** to adjust:

- orbit sensitivity;
- pan sensitivity;
- zoom sensitivity;
- inverted vertical orbit;
- navigation enabled or disabled.

The panel also displays the current camera and interaction state.
**Reset Navigation Settings** restores the defaults.

Keyboard shortcuts are suppressed while typing into a text field or while a
modal dialog is open.

## Selecting Objects

Press `Shift+S`, choose **Tools > Select**, or click the Selection toolbar button.

Selection in the 3D view requires:

```text
Ctrl + left click
```

A plain click sets a navigation anchor instead of selecting. This is
intentional.

You can also click an item directly in **Scene Browser**. Hierarchy selection
can select cameras and transform-only entities, while viewport selection only
hits visible rendered geometry.

The **Selection** panel shows:

- selected entity and mesh IDs;
- primitive and triangle indices;
- world-space hit position, normal, and distance;
- highlight color and strength;
- selection diagnostics.

Use `Ctrl` + `Shift` + viewport click, or `Ctrl`/`Shift` + hierarchy row
click, to toggle an entity in the selection. **Select All** selects the current
hierarchy. The tree shows all selected entities, while the primary entity
receives the viewport highlight. Press `Escape` to clear the selection, unless
an incomplete measurement is active.

## Visibility and Isolation

Useful commands are available in the **Selection** menu, toolbar, and Scene
Hierarchy:

- **Hide Selected** persistently hides all selected entities;
- **Show Selected** shows selected entities and any hidden ancestors;
- **Show All** restores persistent visibility for all entities and exits isolation;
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

Press `M`, choose **Tools > Measure Distance**, or select it in the
**Measurement** panel.

Then:

1. Click a visible surface to place the first point.
2. Move the pointer to preview the second point and distance.
3. Click another visible surface to complete the measurement.
4. Click again to begin a new measurement.

The result is a point-to-point distance in world space. The canonical value is
meters, but the display can use:

- automatic metric units;
- meters;
- centimeters;
- millimeters;
- feet;
- inches.

The Measurement panel also controls line and marker colors, thickness, marker
radius, and whether the overlay is depth-tested or always visible.

Shortcuts:

- `Escape` cancels an incomplete measurement;
- `Delete` clears the measurement.

Switching back to Select also cancels an incomplete first point. A completed
measurement remains visible when changing tools.

Measurement points follow their scene geometry. Hidden or isolated
geometry cannot be picked. If an existing anchor becomes hidden or isolated, the
measurement remains stored but its overlay is suppressed.

## Rendering and Model Information

The **Rendering** panel controls:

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
rotate it to reposition highlights. **Camera Evidence** copies the exact camera,
projection, viewport, lighting, and display values for repeatable screenshots.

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
- **View**: show or hide panels and the status bar, open the ImGui demo, and
  reset the layout.
- **Tools**: Select and Measure Distance.
- **Camera**: Fit, Reset, enable navigation, and navigation settings.
- **Selection**: clear, hide, show, isolate, show all, and settings.
- **Measurement**: cancel, clear, and settings.
- **Help**: About Elf3D.

**Close Scene** returns to an empty scene. **Reload** is available only for
imported models.

The main toolbar provides nine visualization icons. Start with **Solid + Wireframe**
for opaque shape and topology inspection; use **Rendering** for independent
preset options. See [the Viewer reference](VIEWER.md#rendering-controls) for
transparency, diagnostics, hidden edges and picking semantics.
