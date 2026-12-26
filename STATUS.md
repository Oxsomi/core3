# OxC3 Status Matrix

Honest, per-feature maturity so nobody designs against something that doesn't exist yet.
Legend: ✅ implemented + tested · 🟡 implemented, caveats · 🚧 in progress · 📄 spec/design only · ❌ not planned near-term

Last updated: 2026-10-24 (v3.2.107). Update this table in the same PR as the feature.

## Core (types_*)

| Feature | Status | Notes |
| --- | --- | --- |
| Base types / Error / Buffer / CharString | ✅ | Two error conventions exist; new code uses `Bool + e_rr` (see ARCHITECTURE.md) |
| Atomics / SpinLock / Thread / Time | ✅ | MSVC-ARM64 cycle counter via .s shim |
| SIMD vectors (SSE / NEON / scalar) | ✅ | `I32x8`/`I32x16` are SSE-only internals |
| Arbitrary float format casts (F16/BF16/TF19/…) | ✅ | Round-to-nearest-even, gradual underflow and single-rounding narrowing conversions |
| Checked numeric casts | ✅ | |
| TList / GenericList / strings / Unicode | ✅ | |
| SHA256 / SHA384/512 / CRC32C / MD5 / CSPRNG | ✅ | Hardware SHA on supporting CPUs |
| AES256/128-GCM | 🟡 | HW paths: AES-NI, VAES/AVX2, AVX512, ARM AESE. **No software fallback**, CPUs without crypto extensions (some budget ARMv8.0) are unsupported |
| BigInt / U128 | ✅ | |
| AllocationBuffer (GPU suballocator) | ✅ | Non-linear alignment supported |
| JobQueue | ✅ | Deterministic single-thread mode |
| Compression (Brotli) | 📄 | oiXX headers reserve flags; implementation is a disabled WIP. Readers must reject compressed files |
| Hash set (THashSet) | ✅ | Robin Hood, seeded, worst case bounded |

## Formats

| Format | Read | Write | Encryption | Notes |
| --- | --- | --- | --- | --- |
| oiCA | ✅ (streaming) | ✅ | ✅ AES-GCM | 14-file test suite; forward-compat extension blocks |
| oiDL | ✅ | ✅ | ✅ | |
| oiSH | ✅ | ✅ | – | v1.2; golden corpus in shader_compiler tests |
| oiSB | ✅ | ✅ | – | |
| oiBC (Chimera) | 📄 | 📄 | – | Spec draft + stub only |
| BMP | 🟡 | 🟡 | – | BGRA8/BGR8 only, ≤2 GiB |
| DDS | 🟡 | 🟡 | – | Modern DXGI subset; no YUV/depth/legacy |
| HDR | ✅ | ✅ | – | RGBE (Radiance); -Y +X orientation; RLE and flat |
| WAV | ✅ | ✅ | – | |
| OBJ | ✅ | ✅ | – | The flat mesh form (`types/mesh`) both ways. See the note below on what it carries |
| PLY | ✅ | ✅ | – | ASCII and binary, little and big endian, read and written. Same flat mesh form as OBJ. `Ply_readParallel` splits a fixed stride binary body across a `JobQueue`; ~4x on Lucy (28M triangles) on a 24 thread desktop, bytes identical to `Ply_read` |

**Known issue, both mesh readers:** a read fills one fixed flat form, which carries a position, one packed
normal, one uv pair and the indices. Every other per-vertex property a file declares is parsed, so the widths
between the wanted ones are known, and then dropped. A gaussian splat is the case that makes this visible: its
62 vertex channels (3 f_dc, 45 f_rest, opacity, scale, rot) read without error and only the position survives.
Carrying arbitrary properties needs a richer in-memory mesh and is not planned. The writers emit this same flat
form rather than reproducing the file they came from, so `write(read(f)) != f` for any file richer than the
form: a splat reads and writes back as bare geometry. Round trips are tested per format, big endian included,
and compare triangles rather than vertices, since a read renumbers vertices into first use order.

## Platforms

| Area | Windows | Linux | OS X | Android | Web (wasm64) |
| --- | --- | --- | --- | --- | --- |
| Platform init / CPU topology | ✅ | ✅ | ✅ | ✅ | ✅ |
| Tracked allocator + leak report | ✅ | ✅ | ✅ | ✅ | ✅ (aligned_alloc, wasm max_align_t is 8) |
| Sandboxed file IO + FileStream | ✅ | ✅ | ✅ | ✅ (assets read-only via AAsset) | 🟡 read-only, NODERAWFS |
| Virtual FS (embedded oiCA) | ✅ | ✅ | ✅ | ✅ (apk `section_*` workaround) | ✅ (packaged oiCA) |
| Window + monitors | ✅ | 🟡 Wayland only (no X11) | ❌ yet | ✅ | 🟡 canvas per window, CPU blit only |
| Keyboard/mouse (multi-device) | ✅ | ✅ | ❌ yet | 🟡 touch story undocumented | ❌ yet |
| Dynamic libraries | ✅ | ✅ | ✅ | ✅ | ❌ needs MAIN_MODULE |
| SIMD | ✅ SSE | ✅ SSE | ✅ SSE/NEON | ✅ NEON | 🟡 SIMD_WASM for vector math, crypto scalar |
| Hardware crypto | ✅ AES-NI/SHA | ✅ AES-NI/SHA | ✅ | ✅ | 🟡 routed to host, needs a Worker + COOP/COEP |

## Text

| Feature | Status | Notes |
| --- | --- | --- |
| TrueType parser (sfnt, cmap 4/12, hmtx, glyf, kern 0) | 🟡 | `cmap` formats 4 and 12; simple and composite glyf glyphs (point-attachment refused); kern format 0 horizontal pairs. CFF flavored fonts are refused, not parsed. See [text.md](docs/text.md) |
| Rasterizer (quadratic, exact coverage) | ✅ | 16.16 fixed point, integer conic DDA to 1/64 px, non-zero winding, bit-identical across platforms; no hinting |
| Glyph atlas (R8 pages) | 🟡 | Shelf packing with padding, key -> placement map; no eviction (reset or grow) |

## Graphics

| Feature | Vulkan | D3D12 | Notes |
| --- | --- | --- | --- |
| Instance/device/swapchain | ✅ | ✅ | Side-by-side APIs via dynamic linking (desktop) |
| Capability exclusions | ✅ | ✅ | Query masks and OXC3_DISABLE_CAPABILITIES; dependencies and experimental subsets stay consistent |
| Virtual command lists + auto transitions | ✅ | ✅ | API-independent recorder (unit tests wanted) |
| Buffers/textures + suballocation | ✅ | ✅ | |
| Descriptor heap/layout/table + bindless | ✅ | ✅ | Vulkan push descriptors emulate through frame-owned descriptor sets when native support is unavailable or disabled |
| Compute/graphics pipelines | ✅ | ✅ | Android: render passes missing |
| Raytracing (pipeline + query, BLAS/TLAS) | ✅ | ✅ | Micromap/reorder behind extension flags; Vulkan micromaps need VK_KHR_opacity_micromap; ray queries reach them from every stage whose entry names `OXC_ENABLE_OPACITY_MICROMAP()` |
| Mesh shaders / VRS | 🟡 | 🟡 | Capabilities exposed, nothing exercised: no `dispatchMesh` runtime path on either backend, no VRS test (see roadmap) |
| Metal | 📄 | — | Enum reserved; needs SPIRV-Cross MSL path |
| WebGPU | 📄 | — | |
| Android swapchain pre-rotation | ✅ | — |  |

## Shader compiler & CLI

| Feature | Status | Notes |
| --- | --- | --- |
| HLSL → DXIL | ✅ | DXC statically linked |
| HLSL → SPIR-V | ✅ | + SPIRV-Tools strip/optimize/disasm, SPIRV-Reflect |
| `[[oxc::...]]` annotations | ✅ | stage/model/vendor/extension/uniforms/binary masks; parsed via DXC reflection |
| Multithreaded batch compile | ✅ | JobQueue, per-thread Compiler |
| Include tracking / sourceHash | ✅ | Hot-reload & incremental-build ready |
| Lib specialization + link (RT) | ✅ | |
| GLSL / Slang input | ❌ | HLSL-only by design (state in docs) |
| MSL output | 📄 | Blocked on SPIRV-Cross/Shader translator integration |
| CLI: convert/encrypt/hash/inspect/rand/profile/devices/package | ✅ | `-aes` key via argv only, stdin/env/file input wanted |
| CI | ✅ | Passing on all platforms and compilers |
