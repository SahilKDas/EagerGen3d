# EagerGen3D

EagerGen3D is a small C++20/OpenGL 3.3 procedural voxel terrain demo. It generates an
unbounded X/Z world at runtime from seeded Simplex noise, carves 3D cave networks, greedily
meshes visible faces, and streams a strict square of chunks around a free-flying camera.
It contains no textures, models, fonts, or other external assets.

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

On Debian-family Linux systems, the development packages are typically `libglfw3-dev`,
`libgl1-mesa-dev`, `cmake`, and `ninja-build`.

## Controls

- `W`, `A`, `S`, `D`: move relative to camera yaw
- `Space`: ascend on global Y
- `Left Shift`: descend on global Y
- `Left Control`: move three times faster
- Mouse: yaw and pitch; pitch is clamped to ±89 degrees
- `Escape`: quit

## Architecture

- `window.*`: GLFW lifetime, cursor capture, and allocation-free per-frame input sampling
- `camera.*` / `math.hpp`: vectors, column-major matrices, and spectator camera
- `noise.*`: seeded 2D and 3D Simplex noise plus normalized fBm
- `terrain_generator.*`: heightmap population, material strata, and cave carving
- `voxel.hpp` / `world.*`: compact chunks and radius-bounded infinite-world streaming
- `mesher.*`: cross-chunk face culling and 3-axis greedy quad merging
- `gl_api.*` / `renderer.*`: minimal GL loader, shaders, GPU ownership, and drawing

### Memory limits

The default radius is four, so at most 81 chunks can be resident. Each chunk stores
`16 × 128 × 16` one-byte blocks (32 KiB), giving exactly 2.53 MiB of voxel payload. A
render vertex is eight packed bytes and contains local integer position, material, normal,
and ambient shade. The renderer enforces a hard 128 MiB combined VBO budget and the mesher
enforces a 300,000-vertex (2.29 MiB) per-build cap. One reusable CPU scratch mesh is kept.

Together, explicitly controlled terrain data remains below roughly 135 MiB. At the default
1280×720 window, framebuffer storage is small enough to retain substantial headroom beneath
the 0.5 GiB total RAM + VRAM requirement, including executable, GLFW/OpenGL driver, container,
and hash-table overhead. If pathological geometry reaches the GPU budget, farther dirty chunks
remain queued rather than exceeding the cap.

Colors are derived in the vertex shader. Grass is green, dirt is brown, deep stone grades to
dark gray, upward surfaces are sunlit, cave ceilings are darkened, and distance fog uses the
procedural sky color. No texture objects are created.
