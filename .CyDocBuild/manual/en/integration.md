---
id: integration
title: Link CyASM with CMake
description: Build the examples or link the static library to an existing C++20 target.
section: C++
order: 5
revision: 1
---

CyASM needs CMake 3.24 or newer and CyDSP 0.7.x. The Windows x64 presets use Visual Studio 2022 and the C++ workload. The player runs without Python.

Check the version in CyDSP’s `CMakeLists.txt` before building. Version 0.4.7 lacks `cydsp/synthesis/SoundModel.h`. With an older checkout, you can still [analyze your own WAV files](doc:analysis#takes) and use the Python player.

## Build the example tools {#build}

Place the `CyASM` and `CyDSP` source directories side by side. [Prepare Python](doc:first-note#python) to include analysis tests. Run these commands from `CyASM` with CMake on your PATH.

```powershell
cmake --preset validation
cmake --build --preset validation --parallel
ctest --preset validation -j 6
```

The Release executables are in `build\validation\Release`. Use `cyasm_play_note` to [create a WAV](doc:first-note#recording), then `cyasm_tool check` to inspect a model. The `windows-x64` preset builds the library without the examples or tests.

## Add the sources to your application {#sources}

For an existing target called `my_app`, place the two libraries next to each other under the parent project. Add these lines after defining the target.

```cmake
add_subdirectory(CyASM)
target_link_libraries(my_app PRIVATE CyASM::CyASM)
```

Set `CYASM_CYDSP_SOURCE_DIR` to use a different location. If the parent already provides `CyDSP::CyDSP`, CyASM uses it directly. Supply a compatible 0.7.x build.

## Use installed packages {#packages}

Install both libraries in prefixes visible to CMake. An empty `CYASM_CYDSP_SOURCE_DIR` selects an installed CyDSP when configuring CyASM itself. In the consuming application use

```cmake
find_package(CyASM 0.1.0 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE CyASM::CyASM)
```

Include `<cyasm/CyASM.h>` and [load the bytes](doc:playback#load) from your host.
