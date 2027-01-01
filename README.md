# DemoLib2
C++20 library and unified CLI (`dl2`) for parsing, diagnosing, fixing, and rewriting Source Engine / Team Fortress 2 `.dem` files.

## Building

DemoLib2 uses [CMake](https://cmake.org/) and automatically fetches [snappy](https://github.com/google/snappy) via [CPM.cmake](https://github.com/cpm-cmake/CPM.cmake) (no submodules or system packages required).

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

This builds `CommonConsole`, `DemoLib2`, the unified `dl2` CLI (`build/cli/dl2`), example targets (`DemoLib2_Test`, and `TF2PubStats` on Windows), and the automated test suite. On Windows with Visual Studio, open the repository directly via CMake support or generate a solution with `cmake -B build`.

## CLI (`dl2`)

All DemoLib2 command-line operations live in `cli/` under a single `dl2` executable with verb-first subcommands (`parse`, `rewrite`, `list-fixes`, `help`) and a composable `--fix=<fix1>[,<fix2>...]` pipeline.

### Usage
```bash
# Parse a demo, inspect stats, and detect repairable problems (suggests exact --fix= command)
./build/cli/dl2 parse input.dem

# Rewrite a POV demo to fix playback stutter
./build/cli/dl2 rewrite --fix=stutter input.dem output.dem

# Combine multiple fixes in one pass
./build/cli/dl2 rewrite --fix=stutter,eof input.dem output.dem

# Repair a crash-truncated demo (header + dem_stop) without modifying timing/viewpoints
./build/cli/dl2 rewrite --fix=eof crashed.dem repaired.dem

# Analyze stutter repair metrics without writing a file
./build/cli/dl2 rewrite --fix=stutter input.dem --dry-run

# Losslessly trim the end of a demo without modifying timing/viewpoints
./build/cli/dl2 rewrite --end-tick=5000 input.dem clip.dem

# List all available fixes
./build/cli/dl2 list-fixes
```

### Available Fixes (`--fix=...`)
- **`stutter`** — 4-pass repair for playback stutter in Source Engine / TF2 **POV** demos recorded from live Internet games (without modifying raw network payload bytes):
  1. **Packet Timing:** Re-timestamps `dem_packet` commands from each packet's authoritative `NET_Tick` server tick (filtering isolated corrupt ticks and rejecting backwards server clock restarts), eliminating downlink jitter and `CClockDriftMgr` snap-backs.
  2. **`viewOrigin` Resampling:** Deduplicates uplink `m_SequenceOut` (`command_ack`) stalls and resamples camera origin onto the smoothed progression while preserving crisp `FDEMO_NOINTERP` and teleport/respawn hard cuts.
  3. **`viewAngles` & `localViewAngles` Resampling:** Decodes `dem_usercmd` angles, collapses short low-FPS hitch plateaus, unwraps `±180°` boundaries, resamples smoothly, and preserves weapon recoil / view-punch residuals (`viewAngles - localViewAngles`).
  4. **`dem_usercmd` Spacing & Causal Re-interleaving:** Spaces `dem_usercmd`s 1-per-tick and merges the stream with strictly non-decreasing demo ticks while keeping every `dem_usercmd` ahead of any `dem_packet` acknowledging it (`command_number <= m_SequenceOut`).
- **`eof`** — Recovers crash-truncated demos by reconstructing header fields (`playback_ticks`, `playback_time`, `playback_frames`, `signonlength`) and writing a valid 5-byte `dem_stop` trailer.
- **`all`** — Runs all registered fixes in order.

Run `dl2 --help` or `dl2 help rewrite` for all flags (`--start-tick`, `--end-tick`, `--preserve-origin`, `--preserve-angles`, `--preserve-usercmds`, `--smooth-window`, `--teleport-speed`, `--allow-sourcetv`, `--dry-run`, `--quiet`).

## Examples
`DemoLib2_Test` (all platforms) and `TF2PubStats` (Windows) can be toggled with `-DDEMOLIB2_BUILD_EXAMPLES=OFF`.