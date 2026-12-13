# Precision Lens

A Geode **6.1.0** mod targeting **Geometry Dash 2.2091**. It scans the level you are playing, builds an offline database of those scans, finds similarly structured levels, and measures **click and release timing consistency** against your own saved full completion.

## What the numbers actually mean

- **Structural demand (0–100):** a disclosed heuristic using hazard density, distinct hazard X-spacing, orb density and portal density. It is not a star/demon rating, a verified difficulty ranking or a physics simulation.
- **Click/release accuracy:** the percentage of edges within your chosen tolerance of the saved completion. Clicks and releases are reported separately, with mean absolute error, signed bias (negative = early) and missing/extra input counts. Missing and extra edges lower the percentage.
- **Similar levels:** up to five other scanned levels ranked by density, spacing, length and structural demand. If both levels have completed-run references, recorded fast-edge cadence is included. Cadence measures input rhythm, **not** a survivable timing window.

**A static object scan cannot establish exact valid input windows for arbitrary Geometry Dash levels.** This mod does not claim otherwise. It does not clone the physics engine, search for a winning route, predict arbitrary move/spawn/rotate triggers, or invent precision values for well-known levels. A different successful route can score poorly against your reference without being incorrect. Completion does not prove a run was cheat-free; disable noclip, macros, replay and other gameplay-altering mods when recording references.

## Use

1. Install a built `.geode` package using Geode's **Install from File**, with GD 2.2091 and Geode 6.1.0 or a compatible newer loader.
2. Play levels. Each level is scanned on entry and added to the database automatically, even before you beat it.
3. Pause: **Timing** shows click/release consistency; **Compare** shows nearest scanned levels; **Database** explains storage and reference management.
4. Complete a classic level from its actual beginning in normal mode. The first eligible completion becomes that layout's reference. The learning run itself is not reported as a measured 100% result.
5. Replay it for live HUD percentages and detailed pause reports. Enable **Replace next reference** in mod settings to train a different completed run. It turns off after an eligible replacement. **Learn completed runs** can disable learning entirely.

Input is observed through `GJBaseGameLayer::handleButton`. All original inputs are always passed through; no automation, input blocking or replay is implemented. Only jump/action edges are tracked. Key-repeat duplicates are ignored. Player 1/2 and all eight game modes are matched independently. Times come from the game's simulation timeline, not a wall-clock timer. Live scores are provisional near an edge and stabilize as the run advances. Death freezes the trace; restarting clears it and retains the previous attempt's report until new input is recorded.

Practice, StartPos, editor test and replay attempts are never used to learn references. Practice timing is at best exploratory: checkpoint restores, alternative paths and different held states can make it incomparable to a from-zero reference. Platformer layouts are scanned and compared only with other platformers; their timing scores/references are intentionally disabled because there is no unique route timeline. Initial geometry, not trigger-resolved geometry, is scanned. Input-device latency and in-frame physical click timestamps are not measured: these are game-delivered edge times.

### Storage / database

The database is a real, persistent, offline database populated by **your played levels**, not an online level catalog. To compare against a named benchmark, open that benchmark in GD; beat it as well to include its input cadence. Until you play other levels, no comparison list is fabricated.

- File: `levels-v1.db` in this mod's Geode save directory (`geode/mods` is for packages, not save data).
- Layout content, level name and ID are fingerprinted with FNV-1a. Editing/reuploading/renaming a layout can create a separate profile and invalidates the old timing reference. This is an identity check, not a cryptographic integrity guarantee.
- At most **512 profiles**, **20,000 edges per reference**, **200,000 total saved edges**. Oldest-used entries are evicted first; rescanning makes an entry recent. Oversize attempts are never learned.
- Save writes a temporary file, rotates the previous database to `.bak`, then renames the temporary file into place. On a corrupt primary, `.bak` is tried. If neither loads, the mod warns and starts an empty in-memory database; the next save can replace the corrupt file. Copy corrupt files before continuing if you need manual recovery.
- Loads reject files over 16 MiB, unknown versions, malformed/duplicate entries, invalid modes/players, and nonmonotonic traces. Failed loads do not partially replace memory.
- Export/share: close GD and copy `levels-v1.db`. Import: back up your own database, then replace the file while GD is closed. Treat imported references as untrusted player data, not verified precision benchmarks. There is no merge/import UI.
- Reset: close GD and remove `levels-v1.db` **and** `levels-v1.db.bak`. No network traffic or telemetry.

## Verified compiled packages

Native **Win64, macOS and Android64** packages compiled successfully with Geode 6.1.0 / GD 2.2091 in [build run 49061844684](https://github.com/livinginanicebox/hi/actions/runs/49061844684), from source commit `fb227b9`. All core tests passed in that run. Compilation does not replace in-game testing.

- [Windows package](https://github.com/livinginanicebox/hi/actions/runs/49061844684/artifacts/16653709960)
- [macOS package](https://github.com/livinginanicebox/hi/actions/runs/49061844684/artifacts/16654311884)
- [Android64 package](https://github.com/livinginanicebox/hi/actions/runs/49061844684/artifacts/16653779553)

Download the artifact ZIP, extract the `.geode` file, then use Geode's Install from File. GitHub may require sign-in, and Actions artifacts expire according to repository retention settings. Re-run the build workflow if needed. Packages remain in Actions artifact storage, not in this repository, to keep the workspace small.

## Build

The repository contains source, tests and packaging configuration, **not a prebuilt binary**. Native game integration must be compiled with Geode and tested in GD on the target platform. The Linux coding sandbox does not have GD, a Geode SDK, CMake or a Windows/Android game toolchain installed.

Follow the official [CLI installation/profile guide](https://docs.geode-sdk.org/getting-started/geode-cli/) and [creating/building guide](https://docs.geode-sdk.org/getting-started/create-mod/). Install the CLI, confirm `geode --version`, and optionally run `geode config setup` to select a GD installation. Use an external **Geode v6.1.0 SDK** with 2.2091 bindings, then set `GEODE_SDK` to its location. Keep SDK/toolchain/build directories **outside this checkout** to respect the 128 MB workspace limit.

Windows (Visual Studio 2022 C++ tools **MSVC 19.44+**, C++23 support + CMake 3.25+; Clang targets require **Clang 19+**):

```powershell
$env:GEODE_SDK = 'C:/SDKs/geode'
cmake -S . -B C:/Temp/precision-lens-build -A x64
cmake --build C:/Temp/precision-lens-build --config Release
```

Use an SDK checkout at tag `v6.1.0`; CI pins the 2.2091 bindings commit. Android/macOS toolchain setup follows the Geode guide. `.github/workflows/build.yml` builds Win64, macOS and Android64 packages as separate artifacts and runs the standalone core tests. The build action and bindings are commit-pinned. iOS/Android32 metadata targets the same GD version but those targets are not included in the CI matrix.

### Tests without Geode

```sh
# Plain compiler (no dependencies), keep binaries outside the workspace:
g++ -std=c++20 -Wall -Wextra -Wpedantic -Isrc \
  tests/core_tests.cpp src/Analysis.cpp src/Database.cpp -o /tmp/precision-tests
/tmp/precision-tests

# Or use CMake/CTest if installed:
cmake -S . -B /tmp/precision-tests-build -DPRECISION_TESTS_ONLY=ON
cmake --build /tmp/precision-tests-build
ctest --test-dir /tmp/precision-tests-build --output-on-failure
```

Tests cover scanning/classification, deterministic fingerprints, edge alignment, early/late signs, missing/extra events, player/mode isolation, partial runs, comparisons, database roundtrips/recovery/validation and storage caps.

## Implementation references

Read during implementation:
- [Geode CLI](https://docs.geode-sdk.org/getting-started/geode-cli/)
- [Creating and building mods](https://docs.geode-sdk.org/getting-started/create-mod/)
- [Hooking/modifying classes](https://docs.geode-sdk.org/tutorials/modify/)
- [GD 2.2091 bindings](https://github.com/geode-sdk/bindings/tree/5f2cf607ca25459f3b4ddafdea8d825b2362e8a9/bindings/2.2091)

### In-game verification checklist (requires GD)

- Load in 2.2091; verify all three pause buttons are readable and do not overlap other mods.
- Open two classic levels and one platformer; verify platformer isolation and distinct comparison entries.
- Complete a short classic layout; restart; repeat inputs early/late and inspect separate click/release errors.
- Hold a button, pause/resume, die/restart, use practice checkpoints and StartPos; verify no stale held state or reference training from ineligible runs.
- Test dual + two-player input and mode changes; verify player/mode isolation.
- Edit a layout, change its speed, complete it again; verify old references are not reused for changed level data.
- Relaunch, test backup recovery, and verify user-visible warning on unwritable storage.

See [the measurement specification](docs/MEASUREMENT.md) for the exact formulas and edge-alignment rules.
