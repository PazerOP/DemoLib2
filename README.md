# DemoLib2
C++20 library for parsing, inspecting, and modifying Source Engine / Team Fortress 2 `.dem` files.

## Building

DemoLib2 uses [CMake](https://cmake.org/) and depends on [snappy](https://github.com/google/snappy) to decode compressed string table updates. CMake automatically builds the `snappy/` submodule if initialized, or falls back to a system-installed `snappy` development package (e.g., `sudo apt-get install libsnappy-dev` on Ubuntu/Debian).

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

On Windows with Visual Studio, you can either open the repository directly via CMake support or generate a solution with `cmake -B build`.

## Examples
`DemoLib2_Test` (all platforms) and `TF2PubStats` (Windows) are included as example targets and can be toggled with `-DDEMOLIB2_BUILD_EXAMPLES=OFF`.