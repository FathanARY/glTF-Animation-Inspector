# glTF Animation Inspector

A Windows desktop project for inspecting skeletal animation in glTF binary (.glb) exports.

## Build on Windows

Install Visual Studio with the **Desktop development with C++** workload, including the
MSVC x64 compiler and C++ CMake tools. Open the repository folder in Visual Studio, select
**Windows x64 Debug**, and build the `gltf-inspector` target.

From an **x64 Native Tools Command Prompt for Visual Studio**, the equivalent commands are:

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug
.\out\build\windows-debug\gltf-inspector.exe
```
