# Elf3D 0.21.0

## Find an object in a crowded scene

In Select mode, point at a surface. Viewer outlines the object and
underlines its name in Scene Browser. A dashed line marks the nearest
visible parent when the object's row is unavailable. The tree keeps its
position and your selection stays intact.

Move the pointer back to the browser. Pause on a group or a mesh name
to see all its visible instances. Use Enter and Shift+Enter to step
through search results.

## Change the viewing direction

Click a face, edge or corner of the view cube to turn the camera without
losing the point you were inspecting. Drag for a free orbit, hold Alt
to snap, or press Escape to cancel. Right-click the cube to switch to
XYZ axes or hide the widget. You can also use
**View > Camera > Standard Views**. Use **Window > Save Settings** to
keep your choice.

## Adjust the workspace and measure distances

- Right-click a toolbar icon to adjust settings without switching tools.
  Dragging a slider over the scene keeps the camera still.
- Drag either endpoint of a completed measurement. Use **Pin measurement**
  to compare up to eight distances in the current scene. Pins last until
  you remove them or close the scene.
- Use **Selection > Restore Last Hidden** to recover an object hidden by
  accident while keeping other objects hidden.

## C++ applications

Rebuild with matching 0.21.0 headers and libraries. The layouts of
`NavigationInput` and `ViewportRenderOptions` have changed. Use
`OrbitOrientation` for an absolute camera direction in radians and
`ViewportOutline` for temporary feedback on visible objects or resources.

## Windows package

Extract `elf3d-viewer-0.21.0-windows-x64.zip` and keep `assets` beside
`elf3d_viewer.exe`. The archive contains Viewer, Cmd, `elf3d.dll`, guides
and license notices. Check the archive against `SHA256SUMS.txt`.

Viewer requires Windows x64, OpenGL 4.1 core and a Microsoft Visual C++ v14
x64 Redistributable at least as recent as MSVC 19.52. Source builds use
Visual Studio 2026, v145, Windows SDK 10.0.26100.0 and PowerShell 7.6.5
or newer.

Elf3D source is MIT licensed. Third-party notices are in `THIRD_PARTY.md`
and `third_party_licenses`.
