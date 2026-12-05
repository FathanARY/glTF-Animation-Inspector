# glTF Animation Inspector

Find the first sampled time and joint where two exports of the same skeletal
animation diverge. The Windows desktop app evaluates both `.glb` files on a
shared timeline, overlays their skeletons, and reports position and rotation
deltas for each joint.

![Desktop recording of Fox playback and a comparison that finds Root/Hinge at 1.000 s with a 20 mm and 15 degree delta](docs/inspector-demo.gif)

## Run the Windows release

Download the Windows x64 ZIP from [GitHub Releases](https://github.com/FathanARY/glTF-Animation-Inspector/releases/latest),
extract it, and open `gltf-inspector.exe`. The built-in comparison examples
are under `assets/fixtures` in the ZIP.

## Build on Windows

Use Visual Studio 2022 or newer with **Desktop development with C++**, the
MSVC x64 compiler, and the C++ CMake tools. A graphics driver with OpenGL 3.3
core support is required to run the app.

Open the repository folder in Visual Studio, select **Windows x64 Debug**
or **Windows x64 Release**, and run the `gltf-inspector` target. On the first
configure, CMake downloads the pinned dependencies with FetchContent.

The same Debug build and tests can run in an **x64 Native Tools Command
Prompt for Visual Studio**.

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug
ctest --preset windows-debug
.\out\build\windows-debug\gltf-inspector.exe
```

## Inspect an export

1. Open a baseline file in **A** and choose its clip. Play, pause, drag the
   timeline, or step by 1/60 s. Drag the viewport to orbit and scroll to zoom.
2. Open the second export in **B** and confirm that both clip selectors refer
   to the same animation. Matched clips use the same elapsed time from 0 s.
3. Select **Find first difference**. The app jumps to the first sampled time
   outside tolerance and highlights a joint. Click joint rows to inspect them.
   Use **Jump to first** or the amber timeline marker to return to the result.
4. Toggle **Skeleton A** and **Skeleton B**, or switch the visible mesh to
   inspect a specific export in the shared scene.

The app also accepts one or two GLB paths at startup.

```powershell
.\out\build\windows-debug\gltf-inspector.exe .\assets\fixtures\A.glb .\assets\fixtures\B.glb
```

## Reproduce the demo

| Load in A | Load in B | Expected first-difference result |
| --- | --- | --- |
| `A.glb` | `A-copy.glb` | Within tolerance across all sampled times. The files are byte-identical. |
| `A.glb` | `B.glb` | `Root/Hinge` at `1.000 s` with `20.00 mm` and `15.00 deg`. Its descendant moves in the overlay and has a zero local delta. |

The original fixtures are in `assets/fixtures`. Run
`python assets/fixtures/generate.py` to regenerate them. The CTest suites
cover keyframe evaluation, vertex skinning, joint matching, and both
comparison cases. The fixtures pass the [Khronos glTF Validator](https://github.com/KhronosGroup/glTF-Validator).

The `assets/fixtures/blender` directory includes a second controlled A/B pair
made with the Blender glTF exporter. The **Inspect** clip shifts the hinge by
20 mm and rotates it by 15 degrees at frame 30 of a 30 fps scene. The Inspector
should jump to **Root/Hinge** at **1.000 s**. CTest checks this pair directly.

Regenerate the Blender exports from a factory scene using Blender 4.5 LTS.

```powershell
blender --background --factory-startup --python-exit-code 1 --python assets/fixtures/blender/generate.py
```

## What the numbers mean

The importer reads a self-contained glTF 2.0 GLB with one active skin,
triangle geometry, up to four skin influences per vertex, and `STEP` or
`LINEAR` transform channels. The viewport uses base-color factors or embedded
PNG/JPEG textures with simple shading. Morph targets, required extensions, and
cubic-spline interpolation are outside this initial scope.

Joint names form case-sensitive paths from the scene root. Missing or
ambiguous paths block comparison and the app identifies the path. Metrics
express each joint relative to its nearest joint ancestor, or to scene space
for a root joint. The overlay uses global positions. The relative transform
needs a positive uniform scale for the rotation measurement.

The scan uses 60 samples per second plus key times from both clips, through
the shorter clip's end. A change is flagged above **1 mm** or **0.1 degrees**.
An excursion between samples can escape detection. The scan limit is 100
minutes of shared timeline.

The C++17 core reads assets with cgltf, evaluates transforms with GLM, and
performs linear blend skinning on the CPU. The desktop uses GLFW, OpenGL and
GLEW for the viewport, stb_image for embedded textures, and Dear ImGui for
the controls.

## Licenses and sample credits

Source code is [MIT](LICENSE). The original comparison assets are
[CC0 1.0](assets/fixtures/LICENSE.md).

The demo also shows **Fox** from the Khronos glTF Sample Assets collection.
PixelMannen created the model (CC0 1.0), tomkranis created the rig and
animations, and AsoboStudio and scurest converted the model to glTF (rig,
animation, and conversion under CC BY 4.0). The recording shows the asset in
the Inspector with a skeleton overlay. Download it from the upstream
[Fox asset page](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/Fox).
