# Betta Nano-Aquarium (C++ / raylib / OpenGL 3.3)

A side-by-side procedural 3D **Halfmoon *Betta splendens*** comparison aquarium written in C++17 and **raylib 6.2** (GLSL 3.30). All three fish swim together at equal scale inside one rimless planted nano-aquarium with caustic sand, swaying aquatic plants, spiderwood driftwood, rising air-stone bubbles, day/moonlight lighting, and an aluminum LED light bar.

![Three-fish Betta Nano-Aquarium](screenshots/aquarium_3fish.png)

## The Three Fish

| Label | Source File | Model / Workflow | Highlights |
|---|---|---|---|
| **Sonnet 5.6** | [`main.cpp`](main.cpp) | Original verbatim implementation (Claude Sonnet 5.6) | Pure procedural geometry & single-pass shader with traveling wave motion and translucent rayed fins. |
| **Helium** | [`betta_ai.cpp`](betta_ai.cpp) | Built independently with Helium | Custom halfmoon silhouette, dichotomous procedural branching rays, flare animation, throat beard, and multi-layered eyes. |
| **Helium Critic** | [`betta_realistic.cpp`](betta_realistic.cpp) | Built with Helium + **16 iterations** reviewed by a strict read-only `harsh-fish-critic` agent | CPU-baked `1536×768` mipmapped PBR body/fin atlases (`16×` anisotropic filtering), beveled overlapping scales, matte porous snout, curved operculum, bamboo-jointed lepidotrichia, alpha-cutout scalloped fin margins, Beer-Lambert ruby backlit transmission, `512×512` hyaline pectoral glass fans, fibrous iris + clear cornea dome with LED-bar reflection, and macro DOF/bloom post-processing. |

## Helium Critic — Studio Macro Angles (Iteration 16)

| Hero 3/4 | Side Profile | Head Close-up |
|---|---|---|
| ![Hero 3/4](screenshots/hero_3q.png) | ![Side Profile](screenshots/side_profile.png) | ![Head Close-up](screenshots/head_closeup.png) |

| Top-Down | Backlit Fins |
|---|---|
| ![Top-Down](screenshots/top_down.png) | ![Backlit Fins](screenshots/backlit_fins.png) |

## Honest Harsh-Critic Progress (16 Iterations)

Each iteration was scored strictly out of **10.0** against real National Geographic macro photography by a fresh `harsh-fish-critic` subagent (no score inflation). See the complete breakdown in [`ITERATION_LOG.md`](ITERATION_LOG.md).

- **Baseline (Iter 01):** `2.1 / 10.0`
- **Peak (Iter 13):** `5.6 / 10.0` (`Anatomy 1.3 | Head/Eye/Scales 1.0 | Fins/Rays/Drape 1.0 | PBR/Lighting/SSS 1.1 | Cohesion 1.2`)
- **Final (Iter 16):** `4.4 / 10.0` — visibly more lifelike than the earlier procedural models, while honestly reflecting the ceiling of single-file procedural OpenGL + CPU-baked 2D maps compared to sculpted offline/macro photography.

## Controls

### Combined Aquarium (`aquarium.exe`)
- **Left-drag:** Orbit camera
- **Mouse wheel:** Zoom
- **`C`:** Toggle **Compare Hold** (lines all 3 fish cleanly side-by-side)
- **`F`:** Toggle fin flare (`Helium` & `Helium Critic`)
- **`L`:** Toggle Day / Moonlight mode
- **`G`:** Toggle glass walls
- **`T`:** Toggle floating name tags (`Sonnet 5.6`, `Helium Critic`, `Helium`)
- **`Space`:** Pause / resume
- **`R`:** Reset camera

### Standalone `Helium Critic` Studio (`betta_realistic.exe`)
- **`1`–`5`:** Switch camera presets (Hero 3/4, Side Profile, Head Close-up, Top-Down, Backlit Fins)
- **`F`:** Toggle flare
- **`Space`:** Pause / resume
- **`R`:** Reset view
- CLI capture mode: `betta_realistic.exe --capture <output_dir>`

## Build (Windows / MinGW-w64 + raylib)

Requires `g++` (C++17) and `raylib` (6.x tested on Windows 11 with Intel UHD Graphics 620 / OpenGL 3.30). If you place portable `w64devkit` and `raylib-6.2_win64_mingw-w64` under `deps/`, [`build.ps1`](build.ps1) detects them automatically; otherwise it falls back to system `g++` and `raylib`.

```powershell
# Build all 4 apps
./build.ps1

# Or build just one target: aquarium | sonnet | helium | critic
./build.ps1 -Target aquarium
```

Manual `g++` command example:

```powershell
g++ aquarium.cpp -o aquarium.exe -std=c++17 -O2 -Wall -Wextra -Wno-missing-field-initializers -lraylib -lopengl32 -lgdi32 -lwinmm
```

> **Note:** `aquarium.cpp` embeds `betta_realistic.cpp` via `#define BETTA_REALISTIC_AS_LIB`, so keep both files in the same directory when building.
