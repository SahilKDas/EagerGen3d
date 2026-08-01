# EagerGen3D

EagerGen3D is a small C++20/OpenGL 3.3 procedural voxel terrain demo. It generates an
unbounded X/Z world at runtime from seeded Simplex noise, carves 3D cave networks, greedily
meshes visible faces, and streams a strict square of chunks around a free-flying camera.
It contains no textures, models, fonts, or other external assets.

The world includes plains, forests, deserts, tundra, and extreme alpine ranges; animated
oceans and beaches; procedural broadleaf trees and cacti; and deterministic ruined stone
compounds that remain continuous across chunk borders.

## Build

Requirements are CMake 3.20+, a C++20 compiler, OpenGL 3.3, and GLFW 3.3+.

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

The default render distance is 20 chunks (320 blocks from the camera). Override it from 1 to
24 chunks with `--render-distance N` or `--render-distance=N`:

```powershell
.\build\eagergen3d.exe 12345 --render-distance 24
```

On Debian-family Linux systems, the development packages are typically `libglfw3-dev`,
`libgl1-mesa-dev`, `cmake`, and `ninja-build`.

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
- `terrain_generator.*`: biome heightmaps, oceans, cave carving, vegetation, and ruins
- `voxel.hpp` / `world.*`: compact chunks and radius-bounded infinite-world streaming
- `mesher.*`: cross-chunk face culling and 3-axis greedy quad merging
- `visibility.*`: reusable distance and six-plane AABB frustum culling for chunks and future entities
- `gl_api.*` / `renderer.*`: minimal GL loader, shaders, GPU ownership, and drawing
- `weather.*`: deterministic manual/automatic weather state and lightning scheduling

### Memory limits

The default radius is 20, so at most 1,681 chunks can be resident. Each chunk stores
`16 x 256 x 16` one-byte blocks (64 KiB), giving at most 105.06 MiB of voxel payload. A
render vertex is eight packed bytes and contains local integer position (including 16-bit Y),
material, and normal. The renderer enforces a hard 128 MiB combined VBO budget and the mesher
enforces a 300,000-vertex (2.29 MiB) per-build cap. One reusable CPU scratch mesh is kept.

Weather uses at most 4,096 rain streaks or 3,072 snowflakes. Its reusable CPU/GPU particle
and procedural-text buffers total less than 0.5 MiB. Together, explicitly controlled voxel,
mesh, meshing-scratch, and effects data remains below roughly 236 MiB at the default radius
and 281 MiB at the hard radius-24 maximum. At the default 1280x720 window, framebuffer storage
is small enough to retain substantial headroom beneath the 0.5 GB total RAM + VRAM requirement,
including executable, GLFW/OpenGL driver, container, and hash-table overhead. If pathological
geometry reaches the GPU budget, farther dirty chunks remain queued rather than exceeding the cap.

Colors are derived in the vertex shader. Every material has procedurally varied color, deep
stone grades to dark gray, upward surfaces are sunlit, cave ceilings are darkened, snow has a
subtle glint, and distance fog uses the sky color. Water uses a separate back-to-front pass with
small procedural waves, Fresnel tint, specular highlights, and alpha blending. No texture
objects are created.

## Next milestone: Vulkan graphics showcase

The planned next milestone replaces OpenGL rather than maintaining two backends. It targets
Vulkan 1.3 with GLFW `NO_API`, two frames in flight, an explicitly capped 128 MiB device-local
mesh arena, an 8 MiB staging ring, and debug-only validation layers. After feature parity, the
graphics sequence is distant terrain LOD and atmospheric perspective, a procedural day/night
sky with clouds, memory-budgeted cascaded shadows, and half-resolution water reflections.
The combined RAM + VRAM ceiling remains 0.5 GB, with no MSAA by default.
