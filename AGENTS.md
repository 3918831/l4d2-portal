# AGENTS.md

This file provides guidance to Codex (Codex.ai/code) when working with code in this repository.

## Project-wide source-guided policy (updated 2026-12-13)

Read the [current plan](docs/superpowers/plans/2026-12-06-portal-source-guided-rebuild.zh-CN.md#task5) and the unchanged [scope](docs/superpowers/specs/2026-10-10-portal-official-mechanism-scope.zh-CN.md) when working on Portal. R01 through R12 remain required and O01 through O03 remain optional. The [original plan](docs/superpowers/plans/2026-10-10-portal-official-mechanism-rebuild.zh-CN.md) is history.

### Source-first investigation

- For any L4D2-internals-dependent design, implementation, SDK change, debugging, review, test design, performance investigation or version maintenance, proactively consult `Reference Code/left4dead2_src` and the reusable evidence maps first. Do not wait for the user to request it or for reverse engineering to stall. Read the relevant paths, not the entire source tree on every task.
- Use that tree as the primary implementation reference for the L4D2 host. Cross-check its Portal code with `Reference Code/portal-sdk-2013` for Portal mechanisms and migration differences. The older tree remains useful; neither tree is automatically identical to shipped Portal or L4D2.
- Establish the actual VPC target, conditional compilation (`TERROR`, `CSTRIKE_DLL`, `CLIENT_DLL`, `GAME_DLL`, `PORTAL`), inheritance and callers before treating a source path as active. Keep disabled code and same-named legacy copies separate from the active path.
- Use source to recover algorithms, call chains, ownership, parameter semantics and update contracts. Reuse matching verified binary evidence. Use REA only for remaining target-build addresses, ABI/vtables/layouts, wrappers/hidden parameters and material behavior correspondence; do not independently reverse every source fact again.
- Source types and interface strings do not establish retail ABI. Verify native boundaries before using them in the game. Pure value algorithms and source-supported design drafts may proceed offline without waiting for every old capability gate; an unresolved native dependency still blocks the product path that consumes it.
- Track source facts, target-binary facts, runtime observations, design inferences and subjective feedback separately. Resolve disagreements through version/branch/caller evidence rather than silently preferring one source or reducing requirements.
- Maintain concise reusable mechanism/interface maps with source paths, snapshot identity, existing evidence, decisions and remaining gaps. Consult and update these maps during later work; avoid redundant broad scans, generic reports and repeated game captures without a discriminating question.

### SDK prerequisite and evidence limits

- Audit the SDK dependencies of the chosen Portal path, then correct confirmed mismatches before dependent implementation. Classify each item as confirmed error, unresolved version difference, or verified adapter to retain. Do not wholesale replace SDK headers or rewrite unrelated utilities merely to resemble the reference tree.
- In particular, reconcile the stale `IEngineTrace::GetBrushInfo` return declaration with the already-verified bool adapter; investigate `GetBrushesInAABB` separately before claiming its reference signature matches retail. Preserve existing verified native slot adapters unless new evidence invalidates them.
- The assessed reference snapshot is `c6e36f88f0ce10ee115451060d56d3efe0b46c82`; record any later change and its impact. Provenance, missing `src/lib` payload, absent VPhysics/IVP backend implementations and Portal/L4D interface differences are documented in the [source assessment](docs/research/portal-official-rebuild/2026-12-06-l4d2-source-assessment.zh-CN.md). Do not describe it as Valve-certified, retail-identical or build-verified.
- Source availability does not pass runtime gates. Keep C04 player proxy, filtering, contact refresh and lifecycle independent; successful custom-model creation/destruction is not C04 evidence. Preserve ordinary prediction correction and the verified signed-fall/eye-continuity assets.

### Task 5 working agreement (2026-12-13)

- Work inline on `codex/portal-source-guided-rebuild` for one local survivor on a single-player listen server. Use [Task 5 in the main plan](docs/superpowers/plans/2026-12-06-portal-source-guided-rebuild.zh-CN.md#task5) as the sole queue and [the design decisions](docs/research/portal-official-rebuild/source-guided-contracts.zh-CN.md#task5-design) for ownership. User directions on scope, iteration, testing and record keeping take priority over suggested skill workflows. Keep ordinary L4D2 movement, prediction correction and the original BSP intact.
- Start with the smallest playable case and a falsifiable prediction. Use an existing verified interface where possible, build Debug x86 and check only what could invalidate this experiment. When a live result can change the next decision, offer a short, reversible game test promptly. Do not wait for the full matrix, a second movement implementation, packet-by-packet reconstruction or exhaustive fault injection.
- The first question is whether the current player's actual query can distinguish a clear exit from a blocked one before the result is consumed. Capture one relevant action with bounded diagnostics. A returned opaque filter cannot answer this. Do not replay it, infer a decision for an unseen member or treat missing data as clear. If the trial cannot discriminate, change the observation point or the design before requesting another run.
- Keep inactive players and ordinary movement on their original path. On missing evidence during a trial, keep the original result and identify the first missing input. Separate an observed result, a movement change and final acceptance. C04, exit obstruction and a single crossing commit remain acceptance requirements. Unrelated uncertainties do not block an independent experiment.
- Record the build, scenario, outcome and next decision once. Keep a useful failure sample. No routine evidence bundles, full-history rehashing, repeated finalizers, new reports for every small change or progress logs in this file. Add a focused regression for a real failure when it helps. Expand coverage after a working path exists.
- The [old query plan](docs/superpowers/plans/2026-12-11-portal-task5-query-entry.zh-CN.md), lab reports and local `.superpowers/sdd` continuation notes are historical. Their next steps, skill mandates, checklists and deployment restrictions describe those runs. Never rerun a sealed finalizer. Preserve original evidence and the old branch checkpoints. Do not resume a paused goal, deploy, launch, commit or push just because an old note says to.

### Preserved baselines

- As agreed on 2026-12-06, pause the old pending game-capture/verification queue, including C02 preparation diagnostics and outstanding C03/C04 capture instructions. Preserve all existing logs, REA evidence, probes, tests, failures and gate statuses. Historical documents saying “next capture” or “next step” do not override this pause.
- The existing [Task 4 results](docs/research/portal-official-rebuild/task4-static-query-progress.zh-CN.md), [Task 5 capture](docs/research/portal-official-rebuild/task5-participant-capture-analysis.zh-CN.md), [filter finding](docs/research/portal-official-rebuild/task5-movement-filter-progress.zh-CN.md) and [command study](docs/research/portal-official-rebuild/task5-movement-command-progress.zh-CN.md) are available when relevant. Do not request the same broad captures. Preserve poisoned-owner and restart handling.
- The active checkout is `codex/portal-source-guided-rebuild`. Preserve `codex/portal-official-mechanism` at `c10f9a0d06b708b3bedb359b0253d3dc01774b4a` and `codex/bsp-portal-traversal`. Tasks 0–3 are complete for their scoped dependencies. The remaining Task 4 consumer check belongs with Task 5.

## Project-wide research policy (2026-10-24)

Follow the working agreement above for scheduling and the rules below for tooling.

- For L4D2 shipped-binary, ABI, vtable, call-chain or layout questions that require reverse engineering, use the installed **REA** tools and the `reverse-engineer-anything` skill. Reuse existing verified evidence and supported REA entry points. Do not write a new disassembler, binary parser, custom analysis service or replacement REA tooling for these tasks. If a required REA capability is unavailable, report the concrete blocker and use supported recovery; do not silently replace it with custom analysis code.
- This policy concerns reverse-engineering tooling. Implementing the mod, bounded native validation probes, log analysis and regression tests remains part of the approved development work. Such tests must consume verified interfaces, not guess native signatures.
- Preserve existing uncommitted work. Continue on the active development branch. The new path must leave the original BSP unchanged.
- Distinguish offline evidence, game read-only observation, and actual movement replacement. Keep C04 player-proxy/filter/lifecycle validation independent; balanced custom-model create/destroy calls do not close C04.
- Game test instructions must be explicit, separated into start/actions/stop, with every console command ending in `;`. Request testing only after the candidate and expected observations are concrete.

## Project Overview

This is a DLL injection-based game mod for Left 4 Dead 2 that implements a Portal gun feature along with various game modifications (ESP, EnginePrediction, NoSpread). The DLL injects into the L4D2 process and uses function hooking to modify game behavior.

**NEW**: The project now includes an auto-loading launcher program (`L4D2_Portal.exe`) that automatically injects the DLL, eliminating the need for manual injection tools.

## Build Commands

### Prerequisites
- Visual Studio 2022 with v142 platform toolset
- Windows 10 SDK (10.0.26100.0)
- C++17 support

### Building from Command Line

**Step 1: Find MSBuild location** (if not in PATH)
```powershell
# Using vswhere.exe (recommended)
powershell.exe -Command "& 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe' -latest -products * -requires Microsoft.Component.MSBuild -property installationPath"

# Or search directly
powershell.exe -Command "Get-ChildItem 'C:\Program Files*' -Recurse -Filter MSBuild.exe -ErrorAction SilentlyContinue | Select-Object -First 3 FullName"
```

**Step 2: Build**
```powershell
# 32-bit Debug (main development config)
powershell.exe -Command "& 'D:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe' 'g:\Code_Project\Visual Studio 2022 Project\3918831\Github\l4d2-internal-base\src\l4d2_base.sln' /p:Configuration=Debug /p:Platform=x86"

# 32-bit Release
powershell.exe -Command "& 'D:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe' 'g:\Code_Project\Visual Studio 2022 Project\3918831\Github\l4d2-internal-base\src\l4d2_base.sln' /p:Configuration=Release /p:Platform=x86"
```

**Important**:
- Use `/p:Platform=x86` NOT `/p:Platform=Win32` - the solution file defines platforms as `x86`
- Adjust the path to match your actual workspace location

**Output**: `src/Debug/` or `src/Release/`
- `L4D2_Portal.dll` - Mod DLL (390 KB)
- `L4D2_Portal.exe` - Launcher program (58 KB)

### Solution Structure

```
l4d2_base.sln
├── l4d2_base.vcxproj    # Mod DLL project (outputs L4D2_Portal.dll)
└── Launcher.vcxproj      # Launcher project (outputs L4D2_Portal.exe)
```

### Common MSBuild Locations
| Visual Studio Version | MSBuild Path |
|----------------------|--------------|
| VS2022 Community | `D:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe` |
| VS2022 Professional | `C:\Program Files\Microsoft Visual Studio\2022\Professional\MSBuild\Current\Bin\MSBuild.exe` |
| VS2022 Enterprise | `C:\Program Files\Microsoft Visual Studio\2022\Enterprise\MSBuild\Current\Bin\MSBuild.exe` |

### Alternative Build Methods
If MSBuild 12.0 is the only available version, modify `l4d2_base.vcxproj`:
- Change `PlatformToolset` from `v142` to `v120`
- Remove `<LanguageStandard>stdcpp17</LanguageStandard>`
- Remove `<ConformanceMode>true</ConformanceMode>`

## Auto-Loading System

### Overview

The project now includes an auto-loading launcher that:
1. Detects if L4D2 is running
2. Launches the game with custom parameters if not running
3. Automatically injects the mod DLL
4. Supports injecting into already-running game instances

### Launcher Implementation

**Key File**: `Launcher/Launcher.cpp`

**Process Flow**:
```
L4D2_Portal.exe
    │
    ├── Check if L4D2 is running
    │   ├─ Yes → Inject DLL directly
    │   └─ No → Launch L4D2 with args → Wait 10s → Inject DLL
    │
    └── Exit
```

**Game Launch Parameters**:
- `-insecure` - Disable VAC anti-cheat (for testing)
- `-steam` - Enable Steam authentication
- `-novid` - Skip intro video

**DLL Injection Method**:
- Uses `CreateRemoteThread` and `LoadLibrary` technique
- Allocates memory in target process
- Writes DLL path to target memory
- Creates remote thread that calls `LoadLibraryA`

### Modifying Launch Parameters

Edit `Launcher/Launcher.cpp:189`:
```cpp
const char* cmdArgs = "-insecure -steam -novid -console -windowed";
```

### Console Behavior

**Debug Build**:
- Allocates console window for debugging
- Automatically minimizes console to background
- Use `ShowWindow(GetConsoleWindow(), SW_MINIMIZE)` in `Entry/Entry.cpp:291`

**Release Build**:
- No console allocation (cleaner experience)

## Architecture

### Entry Point Flow

`DllMain.cpp` → `Entry/Entry.cpp::CGlobal_ModuleEntry`

The DLL waits for `serverbrowser.dll` to load (ensuring game is fully initialized), then:
1. Initializes SDK interfaces via pattern scanning
2. Sets up all hooks
3. Initializes features
4. Allocates debug console (and minimizes it in Debug builds)

### Hooking System

Three types of hooks are used (defined in `Util/Hook/Hook.h`):

| Hook Type | Usage | Implementation |
|-----------|-------|----------------|
| `CFunction` | Inline function hooks | MinHook library |
| `CVMTable` | Virtual method table hooks | VMT copy + redirection |
| `CTable` | Index-based VMT hooks | Direct index manipulation |

**Key Hook Locations:**

*Client-Side Hooks:*
- `Hooks/BaseClient/` - Level init/shutdown, frame rendering
- `Hooks/ClientMode/` - Input and rendering hooks
- `Hooks/ModelRender/` - Model rendering for visual effects (chams, ESP)
- `Hooks/TerrorPlayer/` - Player-specific function overrides
- `Hooks/C_Weapon/Weapon_Pistol.cpp` - Portal gun fire logic
- `Hooks/CL_Main/` - Main client logic hooks
- `Hooks/ClientPrediction/` - Client prediction system hooks
- `Hooks/GameMovement/` - Movement and player physics hooks
- `Hooks/BasePlayer/` - Base player class hooks
- `Hooks/WndProc/` - Window procedure hooks for input handling

*Rendering and Visual Hooks:*
- `Hooks/RenderView/` - View rendering setup hooks
- `Hooks/ModelRenderSystem/` - Model rendering system hooks
- `Hooks/EngineVGui/` - VGUI system hooks

*Engine Hooks:*
- `Hooks/EngineTrace/` - Ray tracing hooks for portal placement
- `Hooks/EngineServer/` - Server communication hooks
- `Hooks/TerrorGameRules/` - Game rule system hooks
- `Hooks/SequenceTransitioner/` - Animation sequence transition hooks

### SDK Interface System

Game interfaces are accessed via global `I::` namespace (defined in `SDK/SDK.h`). Interfaces are retrieved at runtime using:
- Pattern scanning (`Util/Pattern/Pattern.cpp`)
- Interface name lookup (`Util/Interface/Interface.cpp`)

Key interface locations:
- `SDK/L4D2/Interfaces/` - All game engine interfaces
- `SDK/L4D2/Entities/` - Client-side entity definitions

**Entity System:**
- `C_TerrorPlayer` - Player entity with health, position, team
- `C_TerrorWeapon` - Weapon entity with ammo, fire state
- `C_BaseEntity` - Base entity class (position, model, angles)
- `C_WeaponCSBase` - Base weapon class
- Entity iteration via `I::EntityList->GetHighestEntityIndex()`

### Portal System Architecture

The Portal feature spans multiple directories:

```
Portal/
├── L4D2_Portal.h/cpp      - Main portal manager (singleton)
├── client/weapon_portalgun - Portal gun weapon implementation
├── server/prop_portal      - Portal entity
└── CustomRender.h          - Portal rendering utilities
```

**Portal Mechanics:**
- Uses recursive rendering with stencil buffer for portal masking
- Render targets store portal views (max 5 depth)
- Ray tracing via `I::EngineTrace` for placement
- Custom materials for portal effects
- Placement logic in `Hooks/C_Weapon/Weapon_Pistol.cpp`
- `CWeaponPortalgun` class in `Portal/client/` handles blue/orange portal creation
- `prop_portal` entity in `Portal/server/` handles server-side portal logic and network sync

### Namespace Conventions

| Namespace | Purpose | Examples |
|-----------|---------|----------|
| `G::` | Global singletons | `G::ModuleEntry`, `G::RenderView` |
| `I::` | Game interfaces | `I::EngineClient`, `I::ModelRender` |
| `U::` | Utilities | `U::Interface`, `U::Pattern` |
| `F::` | Features | `F::ESP`, `F::EnginePrediction` |
| `Hooks::` | Hook implementations | `Hooks::CL_Main`, `Hooks::RenderView` |
| `Vars::` | Configuration variables | Feature toggles and settings |

### Core Utility Systems

**DrawManager** (`SDK/DrawManager/`)
- Comprehensive 2D rendering system for all UI elements
- Multiple font types: DEBUG, ESP, ESP_NAME, ESP_WEAPON, MENU variants
- Drawing primitives: lines, rectangles, circles, triangles, gradients
- Text alignment with flags: LEFT, CENTERX, CENTERY, RIGHT, etc.
- Used extensively by ESP, menu, and debug visualizations

**GameUtil** (`SDK/GameUtil/`)
- World-to-screen coordinate conversion
- Movement fixing/prediction algorithms
- Team validation utilities
- Health-based color calculation
- Material creation helpers
- Ray tracing wrapper functions

**NetVarManager** (`Util/NetVarManager/`)
- Network variable management system
- Simplifies accessing networked entity properties
- Critical for ESP and features requiring entity data

**Math Library** (`SDK/Math/`)
- Complete math utilities for vectors (2D, 3D, 4D)
- Matrix operations and transformations
- Essential for aimbot calculations and portal physics

### Critical Patterns

**Pattern Scanning**: Memory addresses are found via byte pattern scanning (`Util/Pattern/Pattern.cpp`). Patterns must be updated when game updates change binary layouts.

**VMT Hooking**: Used extensively for class method interception. Original VMT is preserved for restoration.

**Render Target Management**: Portals require careful render target management to avoid texture corruption. Portal rendering happens in `ModelRender` hooks.

**Local Client/Server Scope**: The Portal rebuild targets the local survivor in a single-player local listen server. Client prediction/rendering and local server movement/physics are separate integration domains; the current scope does not add remote-server support or custom multiplayer synchronization.

### Feature Modules

| Feature | Description | Location |
|---------|-------------|----------|
| **Portal Gun** | Creates linked portals for teleportation | `Portal/` |
| **ESP** | Extra Sensory Perception - shows players through walls | `Features/ESP/` |
| **Aimbot** | Automated aiming with target selection | `Features/Aimbot/` |
| **Melee Aimbot** | Melee-specific aiming with FOV and weapon type checks | `Features/MeleeAimbot/` |
| **EnginePrediction** | Client-side prediction for smooth gameplay | `Features/EnginePrediction/` |
| **NoSpread** | Removes weapon spread randomness | `Features/NoSpread/` |
| **Bunny Hop** | Automatic jumping for faster movement | `Features/BunnyHop/` |
| **Fast Melee** | Speeds up melee attack animations | `Features/FastMelee/` |

## Development Notes

### Adding New Features

1. Create feature class in `Features/` directory
2. Add initialization in `Entry/Entry.cpp::CGlobal_ModuleEntry::Initialize()`
3. Add necessary hooks in `Hooks/Hooks.cpp::Initialize()`
4. Register any required interfaces in `SDK/SDK.cpp::Initialize()`

### Adding New Hooks

1. Create hook directory under `Hooks/`
2. Implement hook class inheriting from appropriate base (`CFunction`, `CVMTable`, `CTable`)
3. Register in `Hooks/Hooks.cpp`
4. Handle cleanup in `Hooks/Hooks.cpp::Unload()`

### Portal Development

The Portal system integrates tightly with the rendering pipeline. When modifying:
- `CustomRender.h` contains stencil buffer operations
- Recursive depth is controlled by `MAX_PORTAL_RECURSION` constant
- Portal pair linking happens through `CPortalPair` class

### Debugging

Debug console is allocated at `Entry/Entry.cpp:286`. It automatically minimizes to keep the view clean. Use `ConsolePrint()` or standard `printf` for output.

**Test Functions** (currently commented out in `Entry/Entry.cpp`):
- `Func_TraceRay_Test()` - Ray tracing validation for portal placement
- `Func_Pistol_Fire_Test()` - Portal gun firing logic testing
- `Func_IPhysicsEnvironment_Test()` - Physics environment checks
- `Func_CServerTools_Test()` - Server tools testing

These can be uncommented for debugging specific systems during development.

## Recent Changes

### 2026-02-11: Aimbot and Melee Improvements
- Added melee aimbot with FOV filtering
- Added weapon type condition checks for aimbot
- General code refactoring

### 2026-01-26: Auto-Loading Implementation

**Problem**: Manual DLL injection using tools like Extreme Injector was not user-friendly.

**Solution**: Implemented an auto-loading launcher program.

**Attempts**:
1. **DLL Proxy Approach (tier0_s.dll)** - Failed
   - L4D2 uses `tier0.dll` not `tier0_s.dll`
   - Replacing `tier0.dll` caused game to not start
   - Too many exported functions to forward correctly
   - High risk of breaking game updates

2. **Launcher Program** - Success
   - Created standalone launcher application
   - Uses `CreateRemoteThread` for DLL injection
   - Automatically detects and launches game
   - Supports injecting into already-running instances

### File Name Changes

| Old Name | New Name | Reason |
|----------|----------|--------|
| `Lak3_l4d2_hack.dll` | `L4D2_Portal.dll` | Better naming consistency |
| `Launcher.exe` | `L4D2_Portal.exe` | Unified naming |

### Console Behavior

**Debug Build**:
- Console allocated but auto-minimized
- Use `ShowWindow(GetConsoleWindow(), SW_MINIMIZE)` at `Entry/Entry.cpp:291`
- Can be restored from taskbar for debugging

### Project Structure Changes

**New Files**:
- `Launcher/Launcher.cpp` - Launcher program source
- `Launcher/Launcher.vcxproj` - Launcher project file
- `docs/dll-auto-loading-implementation.md` - Technical documentation

**Modified Files**:
- `DllMain.cpp` - Simplified (removed proxy logic)
- `Entry/Entry.cpp` - Added console minimization
- `l4d2_base.vcxproj` - Changed output name to `L4D2_Portal`
- `l4d2_base.sln` - Added Launcher project

## Usage Instructions

### For End Users

1. Copy `L4D2_Portal.exe` and `L4D2_Portal.dll` to L4D2 game directory
2. Run `L4D2_Portal.exe`
3. Game will launch automatically
4. Enter any map to use portal features

### For Developers

1. Build the solution using MSBuild
2. Copy outputs from `src/Debug/` to game directory
3. Test by running launcher
4. Debug console is minimized but accessible from taskbar

## Known Issues

### Injection Timing

**Issue**: Injecting during gameplay may cause portal features to not initialize properly.

**Workaround**: Always inject at main menu. The launcher handles this automatically by waiting for full initialization.

### Game Updates

**Issue**: Game updates may break pattern scanning or offset values.

**Solution**: Update patterns in `Util/Pattern/Pattern.cpp` and offsets in `Util/Offsets/Offsets.cpp`.

## Technical Documentation

For detailed technical information about the auto-loading implementation, see:
- `docs/dll-auto-loading-implementation.md` - Complete technical documentation
- `docs/portal-development-summary.md` - Portal feature development
- `docs/portal-injection-timing-fix.md` - Injection timing fixes
