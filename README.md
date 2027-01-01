# DemoLib2
C++20 library for parsing, inspecting, and modifying Source Engine / Team Fortress 2 `.dem` files.

## Building

DemoLib2 uses [CMake](https://cmake.org/) and automatically fetches [snappy](https://github.com/google/snappy) via [CPM.cmake](https://github.com/cpm-cmake/CPM.cmake) (no submodules or system packages required).

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

On Windows with Visual Studio, you can either open the repository directly via CMake support or generate a solution with `cmake -B build`.

## Examples
`DemoLib2_Test` (all platforms) and `TF2PubStats` (Windows) are included as example targets and can be toggled with `-DDEMOLIB2_BUILD_EXAMPLES=OFF`.