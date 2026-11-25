# Proposal: lane kernels for SoA ray triangle intersection and shading

Status: design proposal (2026-11-13). Built so far: the BRDF of section 6 (F32 and F32x4 lanes, shared with HLSL), P0's build
flags, the I32x4 mask compares and `I32x4_selectMask`, `F32x4_round` and `F32x4_fromI32x4Unsigned`.
Decisions already taken are marked **decided**; the ones still open are in section 9. File and line references are from
the working tree on 2026-11-13 and will drift; function and file names are the stable anchor.

## Problem

The only ray triangle helper is a scalar twin pair: `F32x4_intersectRayTriangle` / `...Edges` in
`include/types/math/intersect.h` and `intersectRayTriangle` in `include/shader_compiler/shaders/intersect.hlsli`.

- It is AoS: one ray against one triangle, xyz in an `F32x4`, with `F32x4_dot3` (`_mm_dp_ps` on SSE,
  `vec4f_sse.inc.h`) and `F32x4_cross3`, both of which work across lanes.
- It is Moller-Trumbore, which isn't watertight: a ray through a shared edge can miss both triangles.
- The CPU and GPU sides agree within a documented tolerance, not bit for bit, because t and the barycentrics go
  through a reciprocal.

What is wanted: versions that run on wider vectors (4, 8, 16 lanes) in SoA form, callable from C as well as C++, with
an HLSL twin, using an algorithm with no dot products, and the same treatment for the shading functions (the BRDF).

Constraints: C11 first with hand-written C++ wrappers; CLAUDE.md's rule that CPU twins of shader helpers are added
as a pair, bit-identical where their arithmetic is exact either way and otherwise within a stated tolerance; mobile
(NEON, including in-order little cores), WASM and the scalar fallback all have to work.

Scope: an audit of the tree (section 10) found no per frame CPU AoS hot path to convert. The graphics CPU layer does
no per element float math, and the rest is load time work (mesh derivation, the HDR codec, the octahedral packs) or
tool only (the CLI's tonemapping). The value of these kernels is the new ray and BRDF code; converting existing code is
secondary and optional (phase 7).

## 1. Mechanism: generated lane kernels

Each kernel is written once in a lane source (`.lane.hlsli`): HLSL cut down to kernels over `T`, a float lane, and `V`, a
color or direction, with operators, locals and a return. `src/tools/lane_gen.py` makes a C form per width and the two HLSL
forms of it, every operation a call of that form's own function in the order the source writes it, so every form rounds
alike. The forms are committed next to their source; the build makes them again when a source changes, and
`check_style.py` refuses one that is not what the generator makes of it.

```c
//types/math/intersect_watertight.h
static inline M32x8 F32x8_intersectWatertight(
	const RayWatertight *ray, const F32 *rows, U64 rowStride, F32 tMin, F32 tMax, F32x8_RayTriangleLanes *out
);

#include "types/math/intersect_watertight.gen.inc.h"

//types/math/intersect_watertight.lane.hlsli (excerpt)
T u = cx * by - cy * bx;

//What it becomes at width 8, and in the precise HLSL form
const F32x8 u = F32x8_sub(F32x8_mul(cx, by), F32x8_mul(cy, bx));
const T u = lane_sub(lane_mul(cx, by), lane_mul(cy, bx));
```

- C and C++ call the same functions (through `extern "C"`), and a debugger and a compile error both point at a real
  line of the generated form.
- The public header writes an explicit prototype for every width before including the definitions, so grep and
  go-to-definition find `F32x8_intersectWatertight`, and a signature drift is a compile error.
- The language holds what the BRDF needs. The intersection kernel needs masks, loads from a row pointer and more than
  one output (section 4); each comes into the language with its form at every width and a generator test.
- C++ gets hand-written forwarders over the C functions in the `.hpp`, as `brdf.hpp` has: the terms overload on the lane
  type, and a color term is named by its form, since an rgba color and a lane are both an `F32x4`. No algorithm lives in
  C++.

**Built:** `types/math/brdf.lane.hlsli` is the first source, with forms for C at width 1 and 4 and for HLSL. Each operation
becomes a call, since C has no operators on vectors and HLSL no overloads of the C names:

| Source | C width 1 | C width 4 | HLSL |
|---|---|---|---|
| `T` | `F32` | `F32x4` | `T` |
| `V` (color or direction) | `F32x4` rgba or xyz | `F32x4` one channel | `V` |
| A kernel `x` on `T`, and on `V` | `F32_x`, `F32x4_x` | `F32x4_x`, `F32x4_xLanes` | `x` or `xPrecise` |
| `+ - * /`, a leading `-` (negate), `<` (lt; `>` is lt with its operands swapped), pow2, max, min, sqrt, select, sinTurn, cosTurn | `F32x1_op` | `F32x4_op` | `laneFast_op` or `lane_op` |
| The same on `V` | `F32x4_op` | `F32x4_op` | as on `T` |
| A constant, as `T` | `(F32) c` | `F32x4_xxxx4(c)` | `(T) c` |
| A math constant, `INV_PI` | `(F32) F32_INV_PI` | `F32x4_xxxx4(F32_INV_PI)` | `(T) F32_INV_PI` |
| `V(t)` | `F32x4_xxxx4(t)` | `t` | `(V) t` |
| `v * t` | `F32x4_mul(v, F32x4_xxxx4(t))` | `F32x4_mul(v, t)` | `laneFast_scale(v, t)` or `lane_scale(v, t)` |

- `F32x1` is `F32` with its own add, sub, mul, div, negate, pow2, max, min, sqrt, lt, select, sinTurn and cosTurn in
  `types/math/lane.h`; the `F32x4` sinTurn and cosTurn are those of `types/math/vec4f.h`. `lt` gives 1 or 0 and
  `select` takes its first operand as not 0, as the `F32x4` compares and select do; the masks come with `M32x1` and P0.
  sinTurn and cosTurn are sin and cos of 2 pi t for any t: t less its nearest integer, then an odd polynomial of add,
  multiply, min and max, so every side can evaluate it identically; the hot HLSL family uses the GPU's sin and cos instead.
- HLSL has two forms of a kernel. The hot family (`laneFast_*`, plain operators, which the GPU may fuse) is what shaders
  ship. The precise family (`lane_*`, each operation a `precise` local) is the twin, in which no two operations fuse. Both
  are templates in `@lane.hlsli`.
- The precise family is a build time guarantee, since no GPU run can tell a dropped `precise`: `check_style.py` rejects a
  `lane_*` without one, and the pinned `brdf_kernel` and `brdf_sampling_kernel` goldens hold the compiled operations.

Rejected:

| Option | Why not |
|---|---|
| Function-like macros holding the bodies | The body expands onto one line: no stepping, errors land on the call, every line needs a backslash. |
| C11 `_Generic` | Only selects between functions that already exist, generates nothing, and C++ can't use it. |
| One text that C and HLSL both compile, over a macro per operation | Built first for the BRDF, and unreadable: every operation and every constant was a macro call. |
| C++ templates | Lock out C callers, and the math in this tree isn't written that way. |

## 2. Algorithm: the watertight ray space shear test

Woop, Benthin and Wald, "Watertight Ray/Triangle Intersection" (JCGT 2(1), 2013), one ray against a block of 8
triangles.

**Per ray**, once (`RayWatertight_create`):

- kz is the axis where |d| is largest (ties go to the lowest axis); kx and ky are the next two cyclically, swapped
  when d[kz] < 0 so facing keeps its sign.
- **Decided:** the default ray stores the reciprocal shear, Sx = d[kx] / d[kz], Sy = d[ky] / d[kz], Sz = 1 / d[kz],
  so each test saves about six multiplies.
- **Decided:** `RayWatertight_createPrecise` multiplies through instead of dividing (it stores s = d[kz], d[kx] and
  d[ky]). A ray built this way on the GPU matches one built on the CPU bit for bit, which the reciprocals can't
  guarantee because a GPU division may be off by 2.5 ulp. Both forms feed the same edge function core.
- Returns false for a zero, infinite or NaN direction.

**Per triangle lane:**

1. Translate: A, B, C = vertex - origin.
2. Project into ray space: Ax = A[kx] - Sx * A[kz], Ay = A[ky] - Sy * A[kz], and the same for B and C.
3. Edge functions, each the difference of two rounded products: U = Cx * By - Cy * Bx, V = Ax * Cy - Ay * Cx,
   W = Bx * Ay - By * Ax.
4. det = (U + V) + W in that order, and T = U * Az' + V * Bz' + W * Cz' with the scaled z components.
5. Hit: U, V and W each strictly on det's side of zero or a zero the tie rule assigns to this triangle,
   `det > 0 || det < 0` (`det != 0` would accept a NaN), and tMin * |det| <= T * sign(det) < tMax * |det|, using
   ordered compares only, so a NaN is a miss.

That is about 40 operations per test (about 46 for the precise ray): no dot products, nothing across lanes and no
division in the hit decision. In a block the axis permutation costs nothing, since it only selects which of the
block's rows are loaded.

**Why it's watertight.** A vertex shared by two triangles is translated and projected by identical operations in both,
so it gets identical bits. An edge function is exactly antisymmetric: the triangle across the shared edge computes the
exact negation of the same two rounded products. Rounding to nearest is monotone, so it can collapse a sign to zero
but never flip it: a nonzero edge function has the true sign, and only a zero needs the tie rule below. The pairing
holds only while both triangles run the same operations on the same bits, so it breaks under any contraction (an FMA
fuses a product that its neighbour rounds), x87 excess precision, a neighbour tested through a different formulation,
or one vertex projected two ways (the reciprocal and the precise ray mixed in one traversal).

**The tie path.** A ray through a shared edge or vertex gives exactly 0 in every incident triangle, and an edge
function that merely rounds to 0 has lost its sign. Counting zero as inside, as the paper does, leaves no holes beyond
det == 0 but hits every incident triangle (2 to 8 at a shared vertex). DXR forbids that: "A single ray striking an
edge in a scene must report an intersection with only one of the incident triangles", and the same for a vertex.
Vulkan says implementations "should not double-hit or miss when a ray intersects a shared edge, or a shared vertex of
a closed fan". So the zeros go through a top-left rule, for each edge P->Q in the cyclic form (U: B->C, V: C->A,
W: A->B):

- g = (Qy > Py) || (Qy == Py && Qx < Px), ordered compares on the projected coordinates themselves, never on their
  differences: a GPU that flushes a subnormal difference to 0 would decide differently from the CPU.
- own = g XOR (det < 0), so ownership follows the side of the edge the triangle lies on, not its winding.
- inside = (det > 0 ? E > 0 : E < 0) || (E == 0 && own). Zero is tested with ==, never with a sign bit, since
  neighbours can get +0 and -0 for the same edge.

For a true zero this is the exact sign at an infinitesimally moved ray (Simulation of Simplicity), so exactly one
triangle owns an edge or a closed vertex fan, for any fan size and mixed winding. A triangle with several zero edges
hits only if it owns every one (DXR's "if both edges are top or left"). A folded or silhouette edge gives both
triangles or neither, which keeps parity, and a non manifold edge gives all triangles on one side, as DXR states.

Two modes decide which zeros reach the rule, selected by ONE compile time switch that the C and the HLSL twin both
read, so the CPU and GPU always decide alike:

| | Exact | Fast |
|---|---|---|
| Zeros the rule sees | Only true zeros: an edge `a * d - b * c` that rounds to 0 is first recomputed as `err(a * d) - err(b * c)` from the exact rounding errors of its products (TwoProduct, `productError`), which gives its true sign; det and T are formed from the patched values | Every rounded zero |
| Guarantee | No holes, no double hits: one hit per crossing of a closed mesh | Exactly one hit on exact ties (vertices, edges, edges with dy == 0) and along ordinary edges |
| Fails | Only outside the stated domain: error terms that underflow (products below about 2^-102) | Holes or double hits beside triangles thinner in projection than about 2^-23 of their distance from the ray, including rays within about 1e-7 rad of a surface's plane; a det == 0 triangle misses and can leave a hole |
| CPU | With FMA, 2 FMAs and a subtract per tied edge, about 9 to 15 ops for three; WASM as the GPU; plus the rule | About 20 to 25 compares and logic ops |
| GPU | About 63 ops for three edges under `precise` with a bit mask split (`hi = asfloat(asuint(a) & 0xFFFFF000)`, `lo = a - hi`, each projected coordinate split once; about 69 with shared Veltkamp splits), plus the rule; about 8 to 12 extra peak VGPRs | About 20 to 25 ops, 1 to 3 VGPRs (masks only) |

Both modes put the tie work in a branch on `any(E == 0)`, taken about once per million tests in the paper's scenes:
- **CPU:** one branch for the whole block, with selects inside, so only the lanes that tied change.
- **GPU:** each thread is one lane, so it's a plain `[branch] if` per thread. A wave only runs the body when one of
  its threads ties.
- Fast mode is compares only, so it can also run branch free on every lane, which removes the divergence at about
  60% more per test; P2 measures both placements.

Registers are allocated for the worst path, so Exact mode's temporaries raise the kernel's peak VGPR count even when
the branch is never taken, and on the CPU they can force spills in the x8 kernel, which has only 16 AVX2 registers.
The check sits right after the edge functions, while their operands are live anyway. The costs above are estimates;
P2 measures both modes with VGPR counts from `OxC3 isa` and `cpu_raytri`. **Decided:** Fast is the default, and
Exact the opt in for callers to whom a sliver's leak or double hit costs more than the VGPRs.

The paper counts zero as inside, which it calls watertight, and takes det == 0 as a miss that a neighbour catches.
Its double precision recompute of zero edges targets false positives that tiny triangles far from the origin report
far outside themselves, not holes; Exact mode gets the same exact sign from TwoProduct, without double precision,
which the Adreno doesn't have.

**Outputs.** Only once a block has a hit, and once per block: t = T / det, the barycentrics of v1 and v2 as V / det and
W / det (the existing convention, `RayTriangleHit` in `intersect.h`), and the facing from det's sign, pinned to the
existing convention by a test against Moller-Trumbore.

**Closest hit.** Misses get +inf. A hit replaces the best one only on a strictly smaller t, and among equal t the lowest
lane wins, so every width picks the same triangle as a width 1 loop.

**Layout.** `TriangleBlock8 { alignas(32) F32 v[3][3][8]; }`, ordered [vertex][axis][lane]: 288 bytes, no
primitive ids (the index is block * 8 + lane, which the BVH maps). The same block serves x4 (two passes), x8 (one
pass), x16 (two blocks per register) and the GPU. Blocks are filled from an indexed mesh by copying vertex bits; an
edge form (v0, e1, e2) would break watertightness.

**Compressed blocks.** At 36 bytes a triangle, `TriangleBlock8` is about twice an indexed mesh before the BVH counts,
which matters most where bandwidth is scarce: mobile, without ray tracing hardware. Watertightness only needs a shared
vertex to reach the edge functions as identical bits in every triangle that uses it. So a compressed format must store
integers in ONE grid per mesh and derive every position from those integers alone. Quantizing each block in its own
AABB space opens cracks: the same vertex in two blocks goes through two different `min + q * scale` roundings.

- **The grid** is the one the mesh reader already writes under `EMeshFlags_QuantizePositions`: snorm16 per axis over
  the mesh bounds, `center + s / 32767 * halfExtent` (`MeshPositions_finish`, `src/types/mesh/mesh_internal.c`). It is
  also what the GPU's acceleration structures are built from (RGBA16 snorm), so CPU blocks see the same geometry as
  hardware ray tracing.
- **Intersect in grid space instead of dequantizing.** The ray is transformed once per mesh, `o' = (o - center) * inv`
  and `d' = d * inv`, with `inv = 32767 / halfExtent` per axis (1 on a flat axis, where every vertex is the center).
  - An affine map leaves t and the barycentrics unchanged, and a positive scale per axis keeps facing.
  - The vertices are then the stored integers converted to F32, exactly (|s| <= 32767), at two instructions per
    component instead of four.
  - Every block of the mesh sees the same transformed ray, so watertightness holds across blocks.
  - The per mesh constants are computed once on the CPU and handed to the GPU, so both sides transform the ray with
    the same subtract and multiply and stay bit identical.
- **F16 is the weaker choice for positions.** Its 11 bit mantissa gives precision relative to the coordinate's
  magnitude, coarse at the mesh's far edges, where snorm16 is uniform over the bounds. F16 is watertight safe only when
  each vertex is converted once, and its one advantage, hardware conversion, is matched by I16's two-instruction
  convert.

| Format | Bytes per triangle | Precision | Kernel cost over F32 |
|---|---|---|---|
| `TriangleBlock8` (F32) | 36 | Exact | |
| `TriangleBlock8S16`: three snorm16 vertices per triangle, [vertex][axis][lane] | 18 | The mesh grid (bounds / 65534) | Convert: about 9 per lane, plus the ray transform once per mesh |
| `TriangleTable8S16`: up to 16 unique snorm16 vertices and 3 x U8 local indices per triangle | about 15 (10.5 with up to 10 vertices, as strips and fans have) | The mesh grid | Convert the table once per block, then fetch each lane's vertices with in-register permutes: AVX2 `vpermps` (8 entries per axis, two with a blend for 16), AVX-512 `vpermps` (16), NEON `tbl` over up to 64 bytes. No memory gathers. |
| `TriangleTable8D8`: an S16 base per block and I8 deltas, with the same local index table | about 7.5 to 10 | The mesh grid, only for blocks within 127 grid steps of their base | As the table, plus the integer base add (exact). A block that doesn't fit falls back to `TriangleTable8S16`, chosen per block by a format tag. |

The integer forms stay exact as long as the integer is formed first: `base + delta` in I32, then converted. Every
format decodes to the same grid coordinates, so blocks of different formats can mix in one mesh without cracks. The
quantization moves a vertex by up to half a grid step. That is acceptable for most rendering and is the same error the
hardware path already has, but exact geometry keeps `TriangleBlock8`.

**Shapes.** One ray against a block is the primary shape: incoherent rays, no gathers, one kz per call. Packets (W rays
against one triangle) need a kz per lane and come later (phase 6).

**Gathers.** AVX2 (`vgatherdps`) and AVX-512 (16 wide, masked) load lanes from one base address with per lane offsets.
They don't replace the block's contiguous loads: 9 aligned loads beat 9 gathers wherever both exist, gathers are
microcoded and slow on AMD before Zen 4, and the Gather Data Sampling ("Downfall") mitigation made them much slower on
Intel Skylake through Tiger Lake. They are worth measuring for:
- an indexed entry point that tests 8 or 16 triangles straight from an index and vertex buffer, for dynamic geometry or
  one off tests where building blocks doesn't pay off;
- the per lane axis permutation of packets, against the select chain;
- AVX-512 masked loads (`maskz_loadu`) for a block tail without padding.

NEON and WASM have no gather, so there these paths load lane by lane, and they live in the dispatched AVX2 and AVX-512
translation units of phase 4, since the baseline builds with `-mavx -mfma` but not `-mavx2`.

**Other kernels.**

| Kernel | Verdict |
|---|---|
| Moller-Trumbore (today's pair) | Kept as the independent reference and as `gpu_raytri`'s kernel. |
| A fast non-watertight kernel (Moller-Trumbore with a precomputed normal, roughly 1.3 to 1.6 times faster per test) | **Decided: optional, never the default**, phase 6 behind profile evidence. Leaks through shared edges show up as light leaking into closed meshes and fireflies in path tracing, and as speckled holes in shadows. Hardware ray tracing is watertight (DXR requires it, Vulkan expects and tests it), and a traversal's time is mostly box tests, so the end-to-end gain is small. |
| Dropping `precise` or the unfused edge products for speed | **Open**: perhaps 10% faster, which is a lot on mobile, but FMA fusion that differs between inlined copies is exactly what breaks shared edges. Measured when the kernel exists, with only the edge function's products kept unfused. |
| Baldwin and Weber | Not watertight, a division per triangle, and precision loss far from the origin. |
| Plucker | Memory heavy and cancels badly. |

## 3. Types

- **`M32x4`**, a real all-ones lane mask: `__m128` on SSE, `uint32x4_t` on NEON, `v128_t` on WASM, `struct { U32 v[4]; }`
  on the scalar fallback. Masks are their own type rather than `F32xN` because the registers differ (AVX-512 keeps
  them in k registers as `__mmask16`, NEON compares give `uint32x4_t`), and so that float arithmetic can't be applied
  to an all-ones lane, which reads as a NaN. Kernels return an `M32xN` hit mask and write their float results through
  an output struct of `F32xN`. The existing `F32x4` compares return 1.0f lanes (`vec4f_sse.inc.h`) and stay as they are;
  the kernels need masks, so new mask compares (`ltMask`, `leqMask`, `gtMask`, `geqMask`, `eqMask`, `neqMask`),
  `selectMask`, mask `and`, `or`, `andNot`, `any`, `all` and `bits` are added on every backend, plus `signBit`,
  `xorBits` and `broadcast`. Exact tie mode (section 2) also needs `productError`, `a * b` minus its rounded value:
  an FMA where the backend guarantees one, the bit mask split elsewhere (WASM, the scalar fallback without FMA,
  HLSL).
- **The existing `vec8i_sse.h` and `vec16i_sse.h` grow into full types.** They hold `I32x8` (`__m256i`) and `I32x16`
  (`__m512i`), which the AVX GHASH paths in `buffer_encrypt_avx256.c` and `buffer_encrypt_avx512.c` use. They gain the
  float lanes and masks beside the integer ones. The AES only operations (`aesEnc`, `clmul64`, the element shifts) stay
  SSE family only.
- **`F32x8` / `M32x8`**: `__m256` on x64. These are AVX1 float operations, and gcc and clang already build with
  `-mavx -mfma` (`cmake/build_options.cmake`).
- **`F32x16` / `M32x16`**: `__m512` / `__mmask16`, only in translation units where `__AVX512F__` is defined, the way
  `buffer_encrypt_avx512.c` is built. Absent from baseline x64 translation units, so one name never has two layouts in
  one program (which would break the C++ wrapper classes).
- **Decided: no public `F32x8` / `F32x16` on NEON, WASM or the scalar fallback.** One x4 pass of this test is latency
  bound (about 40 operations behind a dependency chain of about 15). Big out-of-order cores (Oryon, Cortex-X, desktop)
  overlap consecutive blocks on their own, but in-order little cores (Cortex-A5x, which phones run most work on) can't,
  and there processing two x4 halves interleaved can come close to doubling throughput. So the NEON and WASM block
  kernels may use an internal interleaved x4 x 2 instantiation, kept only if `cpu_raytri` shows the gain on both kinds
  of core. The scalar fallback gets nothing from pairs and loops at width 1.
- **F16 lane types**, each its own type:
  - **`F16x8` on NEON**: FP16 arithmetic (FEAT_FP16, ARMv8.2 and later, which the Snapdragon X has), 8 lanes per q
    register. Behind runtime CPU detection, tolerance tested against the F32 twin.
  - **`F16x32` on x64**: AVX-512 FP16, 32 lanes per zmm, Intel from Sapphire Rapids. Behind runtime CPU detection in its own
    translation unit as F32x16 is, tolerance tested against the F32 twin.
- **`F32x1` / `M32x1`**: typedefs of `F32` and `Bool` with their own prefix, for the width 1 instance. `F32x1` is in
  `types/math/lane.h`; `M32x1` comes with the masks.

- **Integer lanes** `I32xW` / `U32xW` (truncating convert from F32, convert to F32, add, and, or, unsigned compare, shift
  by an immediate) on all four `F32x4` backends and AVX2's `I32x8`, plus U8 widen and narrow. Phase 7's octahedral packs,
  HDR codec and snorm quantize need them; the ray and BRDF kernels don't. At x4 the unsigned convert is
  `F32x4_fromI32x4Unsigned` (on SSE two exact 16 bit halves added once) and `I32x4_select` blends integer lanes. Integer
  lanes have their mask compares already, `I32x4_ltMask` through `I32x4_geqUnsignedMask` and `I32x4_selectMask`, as `I32x4`
  masks, since an all ones lane is a valid I32 that the fixed point code uses in arithmetic. The `pack.h` packers shift a
  lane left by multiplying it with a power of two, and extract a field by masking it in place and scaling its exact float
  by a power of two. Still to come: the x8 set, U8 widen and narrow, and an inline shift by an immediate on SSE, where
  `I32x4_lsh32` / `rsh32` are calls into `sse_vec.c`.
- **A round to even lane op**: `F32x4_round` on every backend (roundps, vrndnq and nearest, `F32_round` on the scalar
  fallback), stated in `vec4f.h` and tested equal to `I32_packRoundEven` in `test_types_math_pack_lanes.c`.
- **Lane memory helpers**: a 3 x W deinterleave load from AoS `F32[3]` streams, a 4 x W transpose for RGBA rows
  (`F32x4_transpose4` is the x4 building block) and an indexed corner gather. `TriangleBlock8_set` from an indexed mesh
  and the mesh face normal kernel share the gather.
- **Packers in SoA.** The `pack.h` and `fixed_point_pack.h` packers take one value per call, its components across
  the lanes of an `F32x4`, so an octahedral pack fills two of the four lanes. Their SoA forms take a plane per
  component and pack one value per lane, tested against the per call ones, which stay the reference, to the bit or to
  the tolerance `pack.h` states where it states one:
  - Per lane cores carry over unchanged: `I32x4_packUF21` / `F32x4_unpackUF21` already convert every lane on its own,
    so a wider form is the same code over a wider type, a lane source once section 1's language has integer lanes.
  - What crosses lanes per call becomes vertical: RGB9E5's largest channel is two `max` between planes, the octahedral
    L1 norm two adds in the per call order `(|x| + |y|) + |z|`, and its fold a `selectMask` on z's sign where the per
    call form branches. RGB9E5's exponent comes from the largest channel's exponent bits, since the lanes have no
    log2, and its re-derive, now a mask, makes that agree with the per call form.
  - A power of two per component becomes one per plane: a plane shifts by an immediate, where the per call form
    multiplies each lane by its own. FP37f4x3's carries go into the high word's plane directly instead of through a
    horizontal sum.
  - A field across a word boundary stays split: UF21x3's y spans both words of the RG32u texel, so the SoA pack writes
    a low and a high plane and interleaves them once per store.
  - Built only for a bulk caller: `packOct18` / `packOct32` for the mesh passes and `packRGB9E5` / `packRGB10A2` for
    texture format spans, both P7. UF21x3, FP37f4x3, `packUnorm4x8`, `packNormal17`, `packOct12` and `packOctUnorm16`
    have no bulk CPU caller yet; the last two share `F32x4_octAxes` with the Oct18 and Oct32 packs, so their SoA form is
    that core's.

Rules: wide and mask types never cross a non-inline function boundary (exported functions take memory and return
scalars or bits). The lane vocabulary has no pow or fma, whose accuracy and fusion differ between backends and GPUs;
`productError` may use an FMA because its result is exact either way. min and max exist only as a compare plus
`selectMask`, which fixes their NaN rule by definition instead of inheriting each backend's.

## 4. API

The scalar `F32x4_intersectRayTriangle` / `...Edges` pair stays unchanged. New in
`include/types/math/intersect_watertight.h`:

```c
Bool RayWatertight_create(F32x4 origin, F32x4 dir, RayWatertight *ray);           //Reciprocal shear (default)
Bool RayWatertight_createPrecise(F32x4 origin, F32x4 dir, RayWatertight *ray);    //Division free, matches the GPU

//Width 1 reference, and the CPU twin of the HLSL function
Bool RayWatertight_intersectTriangle(
	const RayWatertight *ray, F32x4 v0, F32x4 v1, F32x4 v2, F32 tMin, F32 tMax, RayTriangleHit *hit
);

//Per width W in {4, 8 where native, 16 where native}: one ray against W triangles of rows[vertex * 3 + axis]
static inline M32xW F32xW_intersectWatertight(
	const RayWatertight *ray, const F32 *rows, U64 rowStride, F32 tMin, F32 tMax, F32xW_RayTriangleLanes *out
);

static inline void F32xW_resolveWatertight(const F32xW_RayTriangleLanes*, F32xW *t, F32xW *b1, F32xW *b2, M32xW *front);

void TriangleBlock8_set(TriangleBlock8 *block, U8 lane, F32x4 v0, F32x4 v1, F32x4 v2);
void TriangleBlock8_pad(TriangleBlock8 *block, U8 count);

//Compressed blocks (section 2): the ray goes into the mesh's snorm16 grid once, then the same closest and any
// queries run on TriangleBlock8S16, TriangleTable8S16 and TriangleTable8D8.
Bool RayWatertight_toMeshGrid(const RayWatertight *ray, const MeshInfo *mesh, RayWatertight *gridRay);

static inline Bool TriangleBlock8_closest(
	const RayWatertight *ray, const TriangleBlock8 *block, U8 count, F32 tMin, F32 tMax, RayTriangleHit *hit, U8 *lane
);

static inline Bool TriangleBlock8_any(
	const RayWatertight *ray, const TriangleBlock8 *block, U8 count, F32 tMin, F32 tMax
);

//Out of line in src/types/math/intersect_watertight.c, dispatched once per process to the widest native width
Bool TriangleBlocks_closest(
	const RayWatertight *ray, const TriangleBlock8 *blocks, U64 triangleCount, F32 tMin, F32 tMax,
	RayTriangleHit *hit, U64 *triangle
);

Bool TriangleBlocks_any(const RayWatertight *ray, const TriangleBlock8 *blocks, U64 triangleCount, F32 tMin, F32 tMax);
```

tMin and tMax are parameters, so a closest hit loop narrows tMax as it goes. No `Error*`, as in the rest of
`types/math`.

**C++**: hand-written `vec8f.hpp` and `vec16f.hpp` classes in the style of `vec4f.hpp` (with separate mask classes),
`intersect_watertight.hpp` with `oxc::RayWatertight` (`create`, `createPrecise`, `intersect`, `closest`, `any`), and
the `Lanes<W>` forwarders.

**HLSL** (`@intersect.hlsli`, beside Moller-Trumbore): `RayWatertight`, `createRayWatertight`,
`createRayWatertightPrecise`, `intersectRayTriangleWatertight`, `productError` (Exact mode), and later
`loadTriangleBlock8`. On a GPU every thread is already a lane, so the twin is the width 1 kernel; SoA on the GPU means
reading the shared block layout. `loadTriangleBlock8` puts kx, ky and kz into the row address,
`(vertex * 3 + axis) * 32 + lane * 4`, as the CPU does; a select chain (rather than dynamic vector indexing) is only
used on the ray's own three components, once per ray. Selecting per block would cost about 144 extra ALU operations per
block.

## 5. Precision

**Conditions**:
- The edge functions' products round on their own, since a fused multiply add rounds once where its neighbour rounds
  twice, which silently breaks shared edges. OxC3 sets no contraction flag, so the kernel keeps them apart itself under
  whatever contraction the consumer picks; how, and at what cost, is measured when it is built.
- The kernel header refuses `__FAST_MATH__` with an `#error`.
- No x87 excess precision (`FLT_EVAL_METHOD` 0).
- The only FMA in shared kernels is `productError` in Exact tie mode (section 3); Fast mode has none. AoS code
  that uses `F32x4_fma` today (the tonemap curves, `F32x4x4_transform`) can't have bit identical lane versions
  without a lane FMA, which WASM doesn't guarantee, so lane versions of those are tolerance tested batch APIs or out
  of scope.
- `precise` on every GPU decision value (`pack.hlsli` already uses it).

**Promised**:
- Across every CPU width and backend, all outputs are identical bit for bit, t and barycentrics included: CPU
  division and square root are correctly rounded. A seeded digest constant proves it in every CI configuration.
- Between CPU and GPU, the hit mask, the facing and the numerators are identical bit for bit when both see the same
  ray data and are built in the same tie mode. That holds when the ray was built on one side and handed to the
  other, or built on both with `createPrecise`. It covers finite inputs without subnormal intermediates, a coordinate
  domain the header states.
- **Decided**: t and the barycentrics agree between CPU and GPU within the GPU division bound, starting from the
  existing 2^-16 harness bound and tightened if measured. Bit exact division emulation (about 40 flops per accepted
  hit) isn't worth its cost.
- The closest triangle can only differ between hits whose t lie within that bound of each other.

**Not promised**:
- NaN behaviour on the GPU (a miss on the CPU).
- The sign of an exact zero t.
- Results under `/fp:fast` or `-ffast-math`.

**Behaviour to document**:
- A ray through a shared edge or vertex hits exactly one incident triangle (all on one side of a non manifold edge,
  both or neither at a fold), and which one depends on the ray, as DXR allows.
- Fast mode only: a ray can leak through or double hit beside projected slivers (section 2), and a det == 0 triangle
  can leave a hole.
- A divided t can round onto tMax.

## 6. Shading

**Decided:** the plain scalar BRDF twin pair comes first and stays as the simple cross platform version: `brdf.h` and
`@brdf.hlsli` with GGX (Trowbridge-Reitz) D, height correlated Smith GGX visibility, Schlick Fresnel with an F90
variant, Lambert and the windowed light falloff, tested on the CPU against F64 references and against the GPU. It is
built ahead of this proposal's phases, and `pipelineShade` in the `gpu_pipeline` workload calls `@brdf.hlsli`, so the
GPU workload and the CPU pair are the same code. For the pair to agree, the twin uses no `rsqrt` and no `pow(x, 5)`
(three multiplies instead). The minimum roughness and the falloff's window clamp with `max`, whose NaN result `F32_max`
and D3D12 share (a NaN is a caller error). The two sides are made from one source, `types/math/brdf.lane.hlsli`, so they take
the same operations in the same order, and `brdf.hpp` forwards to the C terms. The HLSL terms, plain and `Precise`, agree
to the tolerances `brdf.h` states: a GPU only promises a few ulp for divisions and roots, and the CPU may fuse what the
`Precise` terms keep apart. The terms take alpha rather than alpha squared: D is
(alpha / base)^2 / pi with base = (1 - noh) (1 + noh) + (noh alpha)^2, which avoids the cancellation of
noh^2 (alpha^2 - 1) + 1 near noh = 1 and keeps the peak within F16's range.

The terms are `types/math/brdf.lane.hlsli`, the source of section 1, whose C forms for F32 (one sample) and F32x4 (four samples
in SoA form) `brdf.h` includes, and whose HLSL forms, hot and precise, `@brdf.hlsli` does:
- **Boundary and sampling**: `brdfFresnelDielectric(cosI, eta)` is the exact unpolarized reflectance of a dielectric
  boundary, the s and p amplitudes squared and averaged, with eta the index of the side the light enters over that of the
  side it leaves, exactly 1 for total internal reflection and for cosI of 0. `brdfRefractCosine` is Snell's cosine, 0
  where no ray exists, computed as (cosI^2 + (eta - 1) (eta + 1)) / eta^2 under the root so eta near 1 keeps cosI's low
  bits. `brdfRefract(wi, n, cosI, eta)` is the refracted direction, the mirror direction where there is none, one channel per
  call like the color terms. `brdfCosineHemisphereX`, `Y` and `Z` are Malley's cosine weighted direction in the surface's
  frame from u1 and u2 (the angle is 2 pi (u2 - 1/2), the usual 2 pi u2 turned half a turn), `brdfCosineHemispherePdf`
  is cos / pi, and `brdfBasis*` are the components of the branchless orthonormal basis of Duff et al. (JCGT 2017).
  The vector results are components or channels because a kernel has no out parameters and no struct to return, and an
  AoS rgba lane and an SoA lane cannot share one vector return type. For one sample, `brdfCosineHemisphere` and
  `brdfBasis` assemble them by hand into the direction and the frame.
- **Names**: a lane term is named after its lane type, `F32x4_brdfDistanceGgx(noh, alpha)`. A color term takes one channel
  per call, `F32x4_brdfFresnelSchlickLanes`, since the F32 color terms already hold the `F32x4_brdf` names, on an rgba
  color.
- **Forms**: each operation is a call of the form's own function (`F32x1_add`, `F32x4_add`, `laneFast_add`, `lane_add`).
  A lane type with add, sub, mul, div, negate, sqrt, max, min, pow2, lt, select, sinTurn, cosTurn and a broadcast is one
  more form in `lane_gen.py` and a block of prototypes: F32x8 and F32x16 once P1 provides them, the F16 lanes of section
  3 once they have the operations. HLSL needs no wider lane, since a thread is a lane.
- **Clamps**: `F32x4_max` is a compare plus a select on every backend, which gives the second operand for a NaN as
  `F32_max` does and differs from it only between two zeros of opposite sign, which a square follows in every term.
- **Checks**: every lane of every term against the F32 term, to `brdf.h`'s lane tolerance over the scalar test's grid, on
  the native backend (`test_types_math_brdf_lanes.c`); the forwarders' argument order and overload choice (`brdfHpp`); the
  GPU against the scalar terms, plain and `Precise` alike within `brdf.h`'s tolerance (`brdfAgrees`); the other widths
  when they exist. The boundary, sampling and basis terms have the same checks (`test_brdf_sampling.hlsl`), with the
  polynomial sinTurn and cosTurn within 4 ulps in the precise family and the GPU's own sin and cos held to 2^-16 in the
  hot one.

Still to come:
- **Inputs**: NdotL, NdotV, NdotH, VdotH and alpha lanes, plus F0 and albedo, from a batch.
- **`fromLdotV`**: derives NdotH and VdotH without a half vector, using an exact division and square root, never
  `rsqrtFast`.
- **Culling**: lanes facing away are zeroed by select.
- **Batch API**: `Brdf_evaluateGgxLambert(const BrdfSamples*, U64 count, F32 *r, F32 *g, F32 *b)`.

## 7. Testing and benchmarks

CPU (`test_types_math_lanes.c` and the existing `test_types_math_intersect.c`):
1. **Lane operations**: every operation at every width against the width 1 version per lane, bit for bit, including
   NaN, -0, infinities, subnormals and the order of `bits`.
2. **Contraction canary**: the edge function's `sub(mul(a, b), mul(c, d))` with a = b = c = d = 1 + 2^-12 has to give
   exactly 0 in a test built with contraction forced on (`OXC3_CONTRACT_FLAGS`), where a plain `a * b - c * d` fuses,
   as the "F32 contraction" module in `test_types_math_flp_f32.c` checks; each lane width adds its own.
3. **Kernel widths**: x4, x8 and x16 against width 1, bit for bit, over seeded random blocks, plus the digest constant.
4. **Watertightness**:
   - Meshes: an icosphere, a 64 x 64 grid with random diagonals and a fan of 3 to 32 slivers, also translated far
     from the origin.
   - Rays: aimed at vertices, at edge midpoints and one ulp to either side of edges, with zero leaks and zero double
     hits allowed (Fast mode excepts the slivers, with its counts asserted).
   - Ties, each in both modes and against both twins:
     - exact vertex fans with k = 3 to 8 and mixed winding, exact edge rays, and edges with dy == 0: exactly one hit;
     - neighbours that get +0 and -0 for one edge: exactly one hit;
     - folded edges: 0 or 2 hits, never 1, so parity holds;
     - the T junction: top (a, b, c) over a cap (a, P, b) with botL (a, d, P) and botR (P, d, b), at
       a = (-0x1.9b34p+0, -0x1.315ep-3), b = (0x1.e0b85p+4, 0x1.64fdep+1), c = (0x1.296p+3, 0x1.e8b11cp+3),
       d = (0x1.179d6p+4, -0x1.7e99c8p+3), P = (0x1.3b21ap+4, 0x1.d40b8p+0) in ray space, the ray at the origin.
       W of top rounds to 0 although the ray is inside top. Exact mode must hit top only; Fast mode gives 0 hits,
       asserted as its documented leak.
   - Seen to fail: an FMA in one edge function, zero counted as inside (double hits on the fans), Exact mode without
     its error term (the T junction), and Moller-Trumbore on the same rays.
5. **Adversarial cases**:
   - parallel rays in the plane and beside it;
   - coincident and collinear vertices, and padding lanes;
   - zero direction components and kz ties, and d[kz] < 0 (facing);
   - t exactly at tMin and tMax, and tMax = inf;
   - equal t within and across blocks;
   - a NaN in each input, and create refusing a zero direction.
6. **Against Moller-Trumbore**: the same hit and facing on non-grazing rays, with t and barycentrics within tolerance.
7. **Block API**:
   - counts 0, 1, 7, 8, 9 and 1000;
   - exact size buffers under `-compiler clang -asan True -ubsan True`;
   - every dispatch path forced through a hook, each reproducing the digest.
8. **Toolchains**: msvc, clang-cl, gcc, clang and a `-simd False` build.

GPU (`OxC3_graphics_interface_test`, a new entry registered as CLAUDE.md describes):
- Random and adversarial cases against CPU width 1: masks, facing and numerators bit for bit, t and barycentrics
  within the bound.
- The GPU contraction canary.
- A watertight fan and grid, and the tie cases above, in both modes.

Benchmarks:
- `OxC3 profile cpu_raytri`, documented beside `gpu_raytri`: tests per second for scalar Moller-Trumbore and
  watertight x1, x4, x8 and x16, on cache-resident and streamed sets, at 10% and 90% hit rates, single and
  multithreaded, on the same seeded scene as `gpu_raytri`.
- `gpu_raytri` gains a watertight row. Both its rows then read triangles from the same source, a `TriangleBlock8`
  buffer: today's row builds and moves edge form triangles in registers, which the watertight row can't use, since
  edges break watertightness.
- A `cpu_brdf` profile comes later.

The numbers decide the default width per platform (x8 against x16 with AVX-512 frequency effects; NEON x4 against
the interleaved x4 x 2) and nothing is promised before they're measured.

## 8. Phases

Each phase ships its code, tests and docs together.

| Phase | Ships |
|---|---|
| P0 Ground rules | `M32x4` and the mask vocabulary on all four `F32x4` backends, `F32x1` / `M32x1`, `productError` (Exact tie mode), the lane operation tests, a full gcc run since contraction may move existing results, and a "Lanes and twins" section in `docs/types.md`. The math tests build with contraction forced on (`OXC3_CONTRACT_FLAGS`), which the `F32 contraction` module checks. |
| P1 Wide types | The expanded `vec8` / `vec16` headers (`F32x8` with AVX, `F32x16` in AVX-512 translation units only), their forms in `lane_gen.py`, the `.hpp` forwarders, and per width tests. |
| P2 Reference and twin | `RayWatertight` with both create forms, the core with both tie modes and their switch, the width 1 reference and its HLSL twin, the behaviour, adversarial and watertightness suites, the GPU entry and the GPU canary, and the rules written once in `intersect.h`. |
| P3 Widths and blocks | x4 and x8, `TriangleBlock8`, the inline closest and any, `intersect_watertight.hpp`, the width equality tests and digest, `cpu_raytri` with the x1, x4 and x8 rows, the watertight `gpu_raytri` row, and `docs/OxC3_tool.md`. |
| P4 Batch and dispatch | `TriangleBlocks_*` in its own translation unit (MSVC `/arch:AVX2` there, to avoid VEX/SSE transition stalls), an AVX-512 translation unit gated on `ECPUFeatures_Vec16i`, the interleaved NEON x4 x 2 variant if it measures faster, ASan runs, forced dispatch paths, and the x16 and threaded profile rows. x16 is checked locally or under Intel SDE. |
| P5 BRDF lanes | The F32x4 lanes are in (`brdf.lane.hlsli`, `brdf.h`, `test_types_math_brdf_lanes.c`), with the dielectric Fresnel, refraction, cosine hemisphere sampling and basis terms. Left: the wider and F16 forms as P1 provides them, `fromLdotV`, the batch API and a GPU entry, and `cpu_brdf`. |
| P6 Optional | Packets, the fast non-watertight kernel, a wave cooperative HLSL block test, the gather based indexed entry point and masked tails, all only with profile evidence. |
| P8 Compressed blocks | After P3: `TriangleBlock8S16` first (the mesh grid, the ray transform, the convert), then the vertex table formats with in-register permutes, and `TriangleTable8D8` with its per block fallback. Tests: watertightness across blocks of different formats in one mesh, bit equality with `TriangleBlock8` on meshes whose vertices already lie on the grid, and the GPU twin. Profiles: bytes per triangle and tests per second for each format in `cpu_raytri`, and the GPU's compute traversal on mobile. |
| P7 Optional, mesh and codec lanes | After P1 and independent of P2 to P4: SoA lane `packOct18` / `packOct32` tested bit for bit against the per call ones in `pack.h` (which already run on x4 lanes), a lane face normal and octahedral kernel for `MeshFlat_computeWords` and the `MeshFlat_computeNormals` passes, a planar HDR scanline with a lane widen and encode, and SoA `packRGB9E5` / `packRGB10A2` for the texture format spans (section 3). Only after `ETextureFormatId_decode` / `encode` are hoisted to one format switch per span; without that, the mesh passes gain only 1.3 to 1.5 times. |

## 9. Open decisions

1. **HLSL twin**: **decided**, built for the BRDF. A lane source has HLSL forms at width 1, each operation a one line
   helper, plain for the hot family and `precise` for the twin, so the twin agrees by construction. The precise family
   has no fast flag in its DXIL and every operation `NoContraction` in its SPIR-V. Arithmetic the lane language can't
   express is mirrored by hand, statement for statement, tied together by the GPU test.
2. **Contraction**: **decided**, no flag on OxC3 or its consumers, since turning contraction off slows every app that
   links OxC3, most on mobile, where FMA is baseline. How the kernels keep their edge products unfused is decided with
   a measurement when they are built, and the kernel header refuses `__FAST_MATH__`.
3. **Mask names**: `M32x4` / `M32x8` / `M32x16`, because `Boolx4` already means an HLSL bool vector in `types.hlsli`.
   Recommended.
4. **Block storage**: 8 wide on every target, zero padded, with no primitive ids in the block (288 bytes). The
   alternatives are 16 wide, or ids stored in the block (320 bytes). Recommended: 8 wide without ids.
5. **AVX-512 dispatch**: reuse `ECPUFeatures_Vec16i` (F, BW, DQ and VL), or add a float only AVX512F bit.
   Recommended: reuse it.
6. **MSVC**: the out-of-line block translation unit builds with `/arch:AVX2`. Also decide whether inline `F32x8`
   users are told to build with `/arch:AVX`.
7. **Moller-Trumbore**: keep it beside the watertight pair, for `gpu_raytri` and as the reference, or retire it once
   the watertight pair is measured. Recommended: keep it.

## 10. Other AoS sites in the tree

A read only audit (2026-11-13) checked every subsystem for AoS layouts and horizontal vector math that lanes would
serve better. Gains are operation count estimates; nothing was measured.

| Site | Verdict |
|---|---|
| `loadTriangleBlock8` (planned) | Convert: the axis permutation goes into the row address (section 4), not a per block select chain. |
| `pipelineShade` in `shader_sources/profile_gpu_pipeline.hlsl` | Calls the scalar BRDF twin (section 6); P5's lanes next: about 5 to 8 times at x8 against an AoS `F32x4` loop. |
| `HDR_decodeAdaptive` and `HDR_widen` (`src/formats/hdr/hdr_read.c`) | Convert: the RLE scanline is already planar, but it's scattered into interleaved RGBE and reread per texel. Decoding planar gains about 1.3 to 2 times end to end; the lane widen needs integer lanes. |
| `MeshFlat_computeWords` and `MeshFlat_computeNormals` (`src/types/mesh/mesh_derive.c`), `U32_packOct18` / `U32_packOct32` (`pack.h`) | Later (P7): load time only, and bound by the per channel format decode until that is hoisted. `computeNormals` also computes the length twice, which is worth fixing on its own. The per call `pack.h` packers already run on x4 lanes. |
| `HDR_encodeTexel` (`hdr_write.c`) | Later (P7): needs the compare and select max, integer lanes and a transpose. |
| `F32x4_tonemap` and its curves (`tonemap.h`, called per pixel by the CLI's image conversion) | Later at most: tool only, and lane versions need lane pow and log2 (a non-goal) and can't be bit identical, since the curves use FMA. |
| `F32x4x4_transform` and friends (`mat.h`) | Keep: one vector per call with no batch caller. |
| `MeshTriangles_emit`, the positions quantize, the PLY vertex decode, WAV conversion, the CLI's auto exposure | Keep: bound by per element calls (`MeshSink_write`, `StreamCursor`, the format switch), which want block I/O rather than SoA. |
| The Moller-Trumbore pair and its CPU reference loop | Keep: this proposal's reference. |
| `TLASTransform` / `TLASInstance`, BLAS geometry, clear and marker colours, interleaved RGBA in `mip_map.hlsl`'s LDS, `fixed_point.hlsli`'s packed `U32x4` | Keep: API or format mandated layouts the CPU does no math on, or (LDS) where four planes would quadruple the LDS instructions. |

Non-goals: lane transcendentals (pow, log2, exp2, but not sinTurn and cosTurn, whose polynomial agrees to 4 ulps on every
side) and F64 lanes. The tonemap batch, WAV conversion and auto exposure would need them, and none is hot enough to
justify them.

## 11. Applying the include-template elsewhere

The pattern pays off where a macro body holds real logic: branches, error paths, numerics. It does not pay off where
the body is a one-line forwarder, and it can't replace an X-macro that enumerates combinations.

**Precedent.** The `vec4*.inc.h` files are backend-select fragments. Each is included once per translation unit under
`#if _SIMD`, and most carry `#pragma once`. The multi-instantiation precedent is
`types/container/simd/buffer_simd_sha.inc.h`. It `#error`s on a missing binding, takes its names from
`SIMD_SHA256_SUFFIX(x)`, and picks linkage with `SIMD_SHA256_LINKING`. The matrix and quaternion functions follow it:
`types/math/mat.inc.h` and `quat.inc.h` are bound and included by `mat.h` and `quat.h`, their out of line halves
`mat_impl.inc.h` and `quat_impl.inc.h` by `mat.c` and `quat.c`, so far for F32 only. Lane kernels are generated instead
(section 1), since HLSL can only share a text that spells every operation as a macro.

**Rules for a fragment included many times:**
- No `#pragma once` in the fragment. `check_style.py` exempts `.inc.h`.
- One owning site per instantiation. That is the `#pragma once` header that owns the type, or the one `.c` that
  defines it, exactly as `TList`/`TListImpl` work today.
- An `#error` for every missing binding, and an `#undef` of every binding at the end of the fragment.
- `static inline` for bodies included from headers. Out-of-line bodies go in a separate `*_impl.inc.h`, included from
  exactly one `.c` per instantiation.
- No per-type `#ifndef X` / `#define X` guards. Nothing needs them, and rule 9 flags them in any header.
- The explicit-prototype-per-instantiation rule holds for small families like the lane kernels. Generated containers
  (`TList`, `THashSet`) are exempt, because it would mean thousands of lines.

**Where else it applies:**
- The `TList` impl side (`list_impl.inc.h`), only once per-type options are wanted, starting with the by-value
  accessor problem for `DescriptorTableBinding`.
- An X-list fragment for index-coupled tables such as `EOptExtensions`/`optExtensionsName[]`. There the fragment is
  included twice on purpose, under a different row macro each time.

**Where it doesn't:**
- `THashSet`: type-erase it over `ListVoid` instead, so one copy of the logic exists.
- `type_cast_safe.c` and `CharString_createNum`: plain helpers.
- `BUFFER_OP_IMPL`, the scalar math families, swizzles, enum generators, and `DX_WRAP_FUNC`/`VK_WRAP_FUNC`.
- Statement macros that declare caller locals or jump to the caller's `clean:` label.
