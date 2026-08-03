# EagerGen3D

EagerGen3D is a small C++20/Vulkan 1.3 procedural voxel terrain demo. It generates an
unbounded X/Z world at runtime from seeded Simplex noise, carves 3D cave networks, extracts
smooth triangular surfaces, and streams a strict square of chunks around a free-flying camera.
It contains no textures, models, fonts, or other external assets.

The world includes plains, forests, deserts, tundra, and extreme alpine ranges; animated
oceans and beaches; procedural broadleaf trees and cacti; and deterministic ruined stone
compounds that remain continuous across chunk borders. Seam-safe drainage erosion cuts gullies
and river-like channels into the surface. Below ground, connected deep chambers and worm
tunnels open through sparse sinkholes into limestone, lush, crystal, and volcanic cave biomes.

## Build

Requirements are CMake 3.20+, a C++20 compiler, the Vulkan SDK (headers, loader, and `glslc`),
and GLFW 3.3+. GLSL is compiled to SPIR-V as part of every normal build.

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
.\build\eagergen3d.exe
```

An optional unsigned integer argument selects the deterministic world seed:

```powershell
.\build\eagergen3d.exe 12345
```

Pass `--no-capture` to keep the system pointer free while profiling or taking screenshots.
It can be combined with a seed in either order.

The default and memory-safe maximum render distance is 20 chunks (320 blocks from the camera).
Lower it from 20 to 1 with `--render-distance N` or `--render-distance=N`:

```powershell
.\build\eagergen3d.exe 12345 --render-distance 12
```

On Linux, install GLFW development headers, the Vulkan loader/headers, validation layers,
`glslc`, CMake, and Ninja through the distribution's package manager.

## Controls

- `W`, `A`, `S`, `D`: move relative to camera yaw
- `Space`: ascend on global Y
- `Left Shift`: descend on global Y
- `Left Control`: move three times faster
- Mouse: yaw and pitch; pitch is clamped to +/-89 degrees
- `/`: open the in-game command bar and release the mouse
- `Up` / `Down`: browse the last 16 commands while the command bar is open
- `Enter`: submit a command
- `Escape`: cancel the command bar, or quit when the bar is closed

### Commands

- `/weather`: show the current weather and whether it is automatic
- `/weather clear`: clear skies
- `/weather rain`: rain, wind, darker lighting, and light fog
- `/weather snow`: procedural snowflakes and cold haze
- `/weather storm`: heavy slanted rain, strong wind, darkness, and lightning
- `/weather fog`: dense visibility-limiting fog
- `/weather auto`: resume deterministic 2-5 minute biome-weighted weather cycles
- `/help`: show the command summary

Weather transitions over 2.5 seconds. Manual weather remains selected until `/weather auto`.
Weather is visual and never mutates the voxel data.

## Architecture

- `window.*`: GLFW lifetime, cursor capture, and allocation-free per-frame input sampling
- `command_console.*`: fixed command/history buffers and slash-command parsing
- `camera.*` / `math.hpp`: vectors, column-major matrices, and spectator camera
- `noise.*`: seeded 2D and 3D Simplex noise plus normalized fBm
- `terrain_generator.*`: biome heightmaps, analytical drainage erosion, deep cave topology,
  cave biomes and entrances, oceans, vegetation, and ruins
- `voxel.hpp` / `world.*`: compact chunks and radius-bounded infinite-world streaming
- `mesher.*`: cross-chunk marching-tetrahedra surfaces near the camera, 2-block triangular
  heightfield LOD in the distance, smooth normals, and flat translucent water
- `mesh_arena.*`: best-fit allocation and coalescing inside the fixed device-local mesh buffer
- `visibility.*`: reusable distance and six-plane AABB frustum culling for chunks and future entities
- `shaders/*`: procedural terrain, water, weather, and UI programs compiled to SPIR-V
- `renderer.*`: Vulkan instance/device selection, swapchain/depth ownership, synchronization,
  fixed buffers, streaming copies, pipelines, culling, and presentation
- `weather.*`: deterministic manual/automatic weather state and lightning scheduling

### Memory limits

The default radius is 20, so at most 1,681 chunks can be resident. Each chunk stores
`16 x 256 x 16` one-byte blocks (64 KiB), giving at most 105.06 MiB of voxel payload. A
render vertex is ten packed bytes and contains three 1/16-block fixed-point coordinates,
material, and a signed normal. The renderer owns one hard-capped 128 MiB device-local vertex arena, an
8 MiB persistently mapped staging ring split across two frames, and no per-chunk Vulkan memory
allocations. The mesher enforces a 300,000-vertex (2.86 MiB) per-build cap and reuses one CPU
scratch mesh.

Chunks within three chunks of the camera use full marching tetrahedra, including cave mouths,
overhangs, trees, and structures. More distant chunks use cached 9 x 9 sample lattices and
128 triangles per terrain chunk. Both LODs meet at the same chunk-edge sample positions. Baked
vegetation and structures inherit chunk frustum culling; no independent entity allocation or
draw loop is required. Cave triangles occupy a separate range inside each chunk allocation but
are submitted for every visible chunk, preserving a watertight surface across cave and chunk
boundaries. Chunk distance and six-plane frustum culling still reject fully invisible ranges.
The near surface is extracted from the unrounded procedural height as a continuous signed-density
field, while deep cave density uses a conservative six-neighbor filter. Vertices retain 1/16-block
precision, producing broad slopes and rounded cave walls without changing the compact voxel store.

Weather uses at most 4,096 rain streaks or 3,072 snowflakes. Both frames share one 0.75 MiB
persistently mapped effects buffer for precipitation and procedural text. Swapchain image count
is capped at three where surface requirements permit, depth is single-sample, and MSAA is off.
On the Windows/NVIDIA validation machine, the radius-20 Release acceptance run measured 267.4
MiB process working set and 184.75 MiB dedicated GPU memory, totaling 452.15 MiB. The driver's
shared-GPU counter is system RAM already represented by the working set and is not counted a
second time. A cave-heavy radius-4 scene measured 42.9 MiB of resident geometry; the radius-20
allocation remains hard-limited by the 128 MiB arena. Radius
20 is the accepted maximum; farther dirty chunks remain queued if pathological geometry reaches
the mesh-arena cap.

Colors are derived in the vertex shader. Every material has procedurally varied color, deep
stone grades to dark gray, upward surfaces are sunlit, cave ceilings are darkened, snow has a
subtle glint, and distance fog uses the sky color. Water uses a separate back-to-front pass with
small procedural waves, Fresnel tint, specular highlights, and alpha blending. No texture
objects are created.

## Next milestone: graphics showcase

The renderer now uses Vulkan 1.3 exclusively with GLFW `NO_API`, two frames in flight, an
explicitly capped device-local mesh arena, per-image presentation semaphores, and debug-only
Khronos validation. The next graphics sequence is stronger atmospheric perspective, a
procedural day/night sky with clouds, memory-budgeted cascaded shadows, and half-resolution
water reflections. The combined RAM + VRAM ceiling remains 0.5 GB.
