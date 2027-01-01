# Voblox (v1)

**Voblox** — a minimal C++20 Lua script injector for Roblox `0.751.0.7511608` (`version-dad5a61e875c45b3`).

The whole script is compiled into Luau 0.751 bytecode (`op*227`), signed with the 24-byte Roblox signature and injected into the normal game Luau context through a `ModuleScript` source-node patch; it runs when you press **Insert**.

[Русская версия](README.md)

> ⚠️ Voblox modifies the memory of the running Roblox client. Use only on an alt account/private server; it violates Roblox rules and may cause a ban. Not affiliated with Roblox Corporation.
>
> Voblox does not launch or restart the game. Start Roblox and join the game yourself. Inject in the lobby, before the target game module is loaded.

## How to use

1. Start Roblox and join the target game (e.g. VoxelWars); wait for your character in the lobby.
2. Run `Voblox.exe` (or `Voblox.bat`).
3. Click **Choose .lua file…** and pick a script (the newest `.lua` in `scripts/` is suggested by default).
4. Click **Inject**.
5. Wait for `[Voblox] gate ready: press Insert` in the game/log (in VoxelWars this happens at match start), then press **Insert** — the script runs.
6. VoxelWars script keys: `RightShift` ESP, `Q` aimbot toggle, `V` hold aimbot, `F` FOV circle; `B` game shop is untouched.

CLI (no GUI):

```bat
Voblox.exe --build scripts\VoxelWars_78884249003161.lua --out out
Voblox.exe --inject scripts\VoxelWars_78884249003161.lua [--pid N] [--generic]
```

`--generic` forces the universal path (useful for debugging/other games).

## What the Inject button does

1. Compiles the whole Lua file with the built-in **Luau 0.751** (opcodes `* 227`), wrapping it in a gate:
   - the script body is stored in a function and does not execute before **Insert**;
   - the gate prints `[Voblox] gate ready: press Insert` and listens for **Insert** (`InputBegan` + `IsKeyDown`).
2. Signs the bytecode for 0.751 (`tables/` + built-in signer, BLAKE3 + quadratic GF(2) model). For scripts ≥ 280 bytes Roblox's validator requires this 24-byte signature; the old `<280`/chunking limit is gone.
3. Patches the source node via `WriteProcessMemory` (RSB1 = ZSTD + XOR XXH32) — no kernel, no `.text` patches:
   - **VoxelWars / fast path:** one safe module `HeliClient/HeliWreck` (fallback `BomberWreck`); waits for `[Voblox] gate ready` in the log and restores the source node; UI/shop are untouched.
   - **Universal path (other games / `--generic` / no `HeliWreck`):** patches the pool of game `ModuleScript`s (PlayerScripts, StarterPlayerScripts, StarterGui, StarterPack, ReplicatedFirst, ReplicatedStorage with per-group limits; `Character`/`Backpack` excluded because they are recreated on death/respawn) with a signed one-shot trigger. On the first `require` of any candidate the trigger creates placeholders `m`/`o`: the loader substitutes the original module into `o` (the game receives the real result) and puts our signed gate into `m`; then it restores the original source nodes of all candidates and returns the placeholders' original source nodes.
4. After **Insert** the gate runs your script in the normal Roblox game context.

## Building

Requirements: Windows x64, MSVC C++20 (Visual Studio 2022/2026), CMake 3.20+ in `PATH` (or `CMAKE` variable).

```bat
build.bat
```

Output: `Voblox.exe` in the repository root. Tests:

```bat
cmake -S . -B build -A x64 -DBUILD_TESTING=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Lua script rules

- Scripts run in the normal Roblox game Luau context; executor APIs are not available.
- There is no `<280` byte or chunking limit: the file is compiled and signed as a whole.
- Execution happens on **Insert**; top-level code does not run until you press Insert.
- Do not use infinite loops without `task.wait`.
- You can `require` game modules (`ReplicatedStorage.Voxel`, etc.) and wrap their functions, as in `scripts/VoxelWars_78884249003161.lua`.

## Alternative: chunks < 280 bytes (no signature)

Besides the signed payload there is a second, independent path: split the script into small modules `<280` bytes, which do not require a Roblox signature.

### Why it works

In the 0.751 validator (`sub_646740`) with `flag == 0` the threshold is `size < 0x118` (280 bytes): if the bytecode is smaller than 280 bytes, the signature check is skipped completely and the bytecode executes as-is without the 24-byte trailer and `Evaluate`/BLAKE3 tables. So the script can be split into chunks, each compiled to `<280` bytes, and loaded as separate `ModuleScript`s sharing one environment.

### How it works

1. The compiler splits the Lua file by top-level blocks (`function/if/for/while ... end`), wraps each block in `return function() ... end` and compiles with `opcode *= 227` (Luau 0.751; use `optimizationLevel=2, debugLevel=0` to keep bytecode small).
2. Blocks larger than 280 bytes must be split into smaller functions; adjacent small blocks are greedily merged while total size is `<280`.
3. All chunks share one **environment** (globals instead of top-level `local`): the loader builds a module chain `bootA` → `bootB` → `chunks/1..N.bin`, passes the environment via `getfenv`/`setfenv`, then runs each chunk.
4. Insert gate remains: the first module/trigger raises the gate (also `<280` bytes, or signed), waits for Insert and starts the chain.
5. `RSB1` packing (ZSTD + XOR) and source-node patching are the same; the chunks themselves are **raw bytecode without the 24-byte trailer**.

### What must be changed to enable this mode

1. **`src/compiler.cpp` / `src/compiler.h`**: add a `chunks` build mode (`--chunks` or `BuildMode::Chunks`); implement top-level splitting, `return function() ... end` wrapping, `<280` size checks and greedy merging; write `out/chunks/1..N.bin`, `out/chunks/count.txt`, `out/bootA.bin`, `out/bootB.bin`, `out/vw_trig.bin`, `out/empty.bin`, `out/prefix.txt`; print `TOO BIG block lines ...` for blocks that must be split; warn about top-level `local` (invisible to other chunks).
2. **`src/memory.cpp` / `src/memory.h`**: load the chunk chain instead of the single signed payload.

### Pros and cons

- Pros: no signature tables/patching of 24-byte trailer; each chunk is tiny and easy to verify.
- Cons: splitting is manual/limited by `<280` byte blocks; shared state must use globals; more moving parts than a single signed payload.

## Offsets and signature

See [`docs/OFFSETS.md`](docs/OFFSETS.md) for offsets, 0.751 bytecode profile (`op*227`), signature tables and source-node (RSB1) details.

## Structure

```text
Voblox/
├─ Voblox.exe             — Win32 GUI/CLI injector
├─ Voblox.bat             — launcher wrapper
├─ src/
│  ├─ main.cpp            — CLI/GUI entry point
│  ├─ compiler.cpp/.h     — Luau 0.751 compiler wrapper
│  ├─ signer.cpp/.h, solver.cpp/.h, bits.cpp, profile.h — bytecode signer
│  ├─ memory.cpp/.h       — memory, Instance tree, target patch, gate wait
│  ├─ launcher.cpp/.h     — Roblox PID lookup
│  ├─ document.h          — safe UTF-8 Lua file reading
├─ tables/                — signature tables for 0.751 (4 files)
├─ scripts/               — example scripts
├─ third_party/           — Luau 0.751, Dear ImGui, BLAKE3
├─ lib/                   — xxhash.dll, zstd.dll
├─ docs/                  — ARCHITECTURE.md, OFFSETS.md, LLM_PROMPT.md
├─ tests/                 — document.cpp
├─ build.bat, Voblox.bat, CMakeLists.txt
```

## Documentation

- [Architecture and loader](docs/ARCHITECTURE.md)
- [Offsets, signing and profiles](docs/OFFSETS.md)
- [LLM prompt and Lua rules](docs/LLM_PROMPT.md)

## License

Project code is [MIT](LICENSE). Third-party components are listed in [NOTICE.md](NOTICE.md).

## VoxelWars script (ESP + nearest aimbot + silent aim)

Script: `scripts/VoxelWars_78884249003161.lua` (placeId `78884249003161`). Port of the Rocore rage script to the VoxelWars engine: hooks `GunRecoil.spreadDir`, `Ballistics.trace`, `HitPredict.fly`.

- **ESP:** box, HP bar, name + distance, target line, head dot; bots orange; all live/respawned targets shown (spawn protection does not hide them).
- **Aimbot:** `Q` toggle, `V` hold — always the nearest visible target by 3D distance, instant snap (`Smooth = 1.0`), velocity/ping prediction.
- **Silent aim / no-spread:** direction is redirected to the nearest visible target with zero spread.
- **Wall check:** `WallCheck = true`, `workspace:Raycast`; opaque walls block shots even when `CanCollide = false`.
- **TEAM / FFA:** auto-detection from player/bot teams; bots from `BotRigs`, allies ignored.
- **Keys:** `RightShift` ESP, `Q` aimbot toggle, `V` aimbot hold, `F` FOV circle; `B` shop untouched.
- Config in `CFG`: `Fov`, `Smooth`, `MaxDist`, `BulletSpeed`, `Prediction`, `WallCheck`, `SilentAim`, `NoSpread`, `UseRmb`, `ForceFfa`, `IncludeBots`.

## Rocore script (ESP + aimbot + FFA)

Script: `scripts/Rocore_124079485347539.lua` (placeId `124079485347539`).

- **ESP:** box, HP bar, name + distance, target line, head dot.
- **Aimbot:** hold `V` or RMB — always the nearest visible target by 3D distance, instant camera snap, prediction.
- **Silent aim / no-spread:** hooks `WeaponControlService.muzzleCFrame` and `Ballistics.spread`; bullet goes to the target without spread.
- **Wall check:** `WallCheck = true` by default — no shooting through walls, no wall penetration.
- **TEAM / FFA:** matches game logic (`Neutral`, no `Team`, `GunGame`, fewer than two teams → FFA); respawned/teamless players are included.
- **Keys:** `RightShift` ESP, `V`/RMB aimbot (hold), `F` FOV circle.
- Config in `CFG`: `Fov`, `Smooth`, `MaxDist`, `Prediction`, `BulletSpeed`, `WallCheck`, `SilentAim`, `SilentAimFov`, `NoSpread`, `ForceFfa`, `AimKey`.
