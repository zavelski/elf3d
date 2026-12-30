# Elf3D 0.22.0

## Explore the model

Viewer starts in **Navigation Mode**. Orbit or walk through the model without
outlining every surface you pass. Press `Shift+S` to see which object is under
the pointer, `M` to measure a distance and `N` to return to navigation.

Right-click a corner of **3D View** to place a view cube, XYZ axes or an
averaged FPS counter there. Each mode remembers its own arrangement during
the session. To adjust the camera for just Selection Mode or Measure Mode,
right-click its icon, open **Navigation Settings** and clear
**Use Navigation Mode settings**.

## Inspect materials and geometry

Five toolbar positions cover eight views. Click **Textured** again to see
**Unlit**, **Wireframe** again for **Solid**, or **Normals** again for
**Face Orientation**. Returning from another view restores the last variant
in that position. Use the small corner arrow or right-click to edit settings
without leaving the active view.

Find mesh, primitive, triangle and vertex counts in **Model Information**
under **Scene Browser**. Open **Properties** or **Measurement** from
**Window** when you need more detail.

## Keep a familiar workspace

Viewer starts with a dark theme. Change it in **Tools > Theme**. Viewer
automatically remembers your theme, whether the window was maximized and
the folder of the last model you opened successfully.

Use **Tools > Customize...** to hide toolbar groups or change the interface
scale. **Tools > Options...** contains graphics settings. Choose
**Window > Save Settings** to keep your layout, preset choices and widgets
for future sessions.

## C++ applications

Rebuild with matching 0.22.0 headers and libraries. The application framework
now supports starting maximized, reading the window state and setting the
application icon and title bar appearance. See [the application API](../../PUBLIC_API.md)
for the image format and platform details.

## Windows package

Extract `elf3d-viewer-0.22.0-windows-x64.zip` and keep `assets` beside
`elf3d_viewer.exe`. The archive contains Viewer, Cmd, `elf3d.dll`, guides
and license notices. Check the archive against `SHA256SUMS.txt`.

Viewer requires Windows x64, OpenGL 4.1 core and a Microsoft Visual C++ v14
x64 Redistributable at least as recent as MSVC 19.52. Source builds use
Visual Studio 2026, v145, Windows SDK 10.0.26100.0 and PowerShell 7.6.5
or newer.

Elf3D source is MIT licensed. Third-party notices are in `THIRD_PARTY.md`
and `third_party_licenses`.
