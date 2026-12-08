# OxC3 types (id: 0x1C30)

OxC3 types is the STL of OxC3: the scalar and vector types, strings, containers, streams, errors, threading,
cryptography and the math everything else is written in.

This page is a map, not a reference: the API is the headers under `include/types/`, with C++ wrappers (`*.hpp`)
beside the C headers they wrap.

In a C++ translation unit using the wrappers, include the `.hpp` headers and access the underlying C API
through `oxc::c`.
Do not also include OxC3 `.h` headers at global scope in that translation unit, including through another header.
The wrappers include those declarations inside `oxc::c`; header guards preserve the scope of their first inclusion.
System headers are included outside that namespace by the wrappers.
C translation units and C++ translation units that use only the raw C API may include `.h` headers normally.

The C headers require C11 and the C++ wrappers require C++20. CMake targets publish these requirements together
with the header compiler options, ABI definitions and SIMD instruction requirements. Link the appropriate target
instead of copying flags into the consumer; project warnings and optimization policy remain private to OxC3.

## Conventions

- **Types are PascalCase and sized by name.** `U8` to `U64` and `I8` to `I64`, `F32` and `F64`, `C8` for a char,
  `Bool`, and `Ns` / `DNs` for a timestamp and a signed duration in nanoseconds. `U128` and `BigInt` go past 64 bits.
  `F16`, `BF16`, `TF19`, `PXR24`, `FP24` and `F8` exist for conversion only, as their bits in an unsigned integer.
- **A function is `Type_verb`**, `Buffer_createCopy`, `CharString_parseDec`, and an `x` suffix marks the form that
  uses the platform's allocator instead of taking one (see [platforms.md](platforms.md)).
- **Limits and units are named constants** (`U32_MAX`, `KIBI`, `MIBI`, `SECOND`, `MS`) in `types/base/constants.h`.
- **`impl`** marks a function a platform or graphics backend defines, rather than the generic code.
- **Build defines** in `types/base/platform_types.h` say what is being targeted: `_PLATFORM_TYPE` (Windows, Linux,
  OS X, iOS, Android, web), `_ARCH` (x64, arm64), `_SIMD` (SSE, NEON, wasm, or none, the scalar fallback) and
  `_COMPILER` (MSVC, clang-cl, clang, gcc, emscripten). Code compares against `_COMPILER` rather than the compilers'
  own predefines, which overlap: clang-cl defines `_MSC_VER` and emscripten defines `__GNUC__`.
  `_FORCE_FLOAT_FALLBACK` simulates every float conversion in software.

## Errors

A function that can fail returns `Bool` and takes `Error *e_rr` as its last parameter, which may always be NULL:
an error carries a stack trace and is too large to return by value everywhere. It records a generic kind
(`outOfBounds`, `invalidParameter`, `notFound`, ...), a message naming the function and parameter, and up to two
values it failed on.

Inside such a function `Bool s_uccess = true` and a `clean:` label carry the flow: `retError(clean, Error_x(...))`
fails with a new error and `gotoIfError3(clean, call(..., e_rr))` propagates one, both jumping to the cleanup. The
unusual names keep the macros from colliding with a caller's. [code_style.md](code_style.md) shows them in use.

`ErrorSmall` is an `Error` without its stack trace (the generic kind, sub id, param id, param values and message), for a
failure kept past the call that raised it, such as a command list remembering why it became invalid. `ErrorSmall_fromError`
keeps an `Error` and `ErrorSmall_toError` fills one back in with an empty trace; the `Error` side may be NULL, and the
message pointer is not copied.

`Error_captureStackTrace` records the calling thread's frames. Windows walks them with the unwinder the OS uses for
exceptions, which also gets past the CRT frames whose return address is signed on ARM64.
`Error_captureStackTraceFromContext` starts at a fault instead, a call through NULL included: from a Windows `CONTEXT`, or
the `ucontext_t` of the `SA_SIGINFO` handler it is called from. On macOS and iOS the trace is the handler's.
`Error_symbolizeFrame` turns a Windows frame into module, symbol and source line; the logger and the test library's
crash report both print through it.

## types/base

What everything else needs and nothing else provides: the scalar types and their limits, `Error`, the `Allocator`
interface, characters and read only string operations, UTF-8 and UTF-16 code points (`buffer_unicode.h`, and a UTF-16
to UTF-8 conversion into a caller's buffer that never allocates), formatting into a caller's buffer, atomics, spin locks,
threads, time (clocks, dates, formatting), endianness, integer and float math that does not need vectors, sorting, fixed
point positions (a 37.4 format for world scale coordinates), bit field packing (`bit_pack.h`: 21 and 20 bit fields in a U64,
single bit get and set), and type ids.

`CharString_formatFixed` (`string_base.h`) formats into a caller's buffer, such as a stack array, without allocating. The
result is always null terminated and a result that doesn't fit is cut at the last whole UTF-8 code point, which is not an
error. It reports the length the whole result needs, so a caller can tell it was cut, and an empty buffer measures. It is
the one place in library code that calls the printf family: `CharString_format` and `CharString_appendFormat` in
types/container measure with it, allocate and format with it, and `oxc::SmallStringN::format` is the C++ form.

`Log_write` and `Log_writeFormat` (`log_write.h`) write a line to stdout, the debugger and logcat without allocating or
needing a `Platform`, so they work inside an allocator and in a crash handler, and `Log` prints through them. A Windows
console gets colored UTF-16 and a redirected stdout the UTF-8 as it is, and `ELogOptions_NoColor` leaves the escapes out
of a line another program parses. `Log_writeFormat` formats through a 1 KiB stack buffer, so a longer result is cut at a
whole code point. `Log_flush` empties stdout's buffer, for before `abort` or any path that skips stdio's flush at exit.
This is stdio on POSIX, so not async signal safe.

The guard allocator (`guard_alloc.h`, a debug build with `OXC3_GUARD_ALLOC` set, see [platforms](platforms.md)) gives each
block its own pages. `GuardAlloc_protect` makes a block read only (`EGuardAccess_Read`, and `EGuardAccess_ReadWrite` undoes
it), so a write into a structure nothing writes after it is built faults at the writer while reads and the free carry
on. `EGuardAccess_NoAccess` faults reads too, for a block nothing may read until it is protected again, and free and
protect still work on it. `Buffer_protectDbg` declines it for an aligned buffer, whose free reads the byte in front of it.
An allocator opts in through the optional `protect` field of `Allocator`: the platform allocator and the test allocator
set it, any other leaves it NULL, and a request then does nothing, as it does in a release build and on web.

Timed spin-lock waits use a monotonic clock, so wall-clock adjustments do not change their timeout.
`Time_format` and `Time_parseFormat` use a `Z` suffix for UTC and no suffix for local timestamps.
Local parsing uses the system timezone and daylight saving rules; a repeated local time remains ambiguous.

## types/container

- **Buffer** and **CharString**: a byte range and a string, each either owned, a mutable reference or a const
  reference, which the C++ wrappers make explicit (`oxc::Buffer`, `oxc::String`, `oxc::StringView`). Strings are
  not null terminated unless they say so. UTF-8, UTF-16 and UTF-32 convert through `string_unicode.h`, which allocates.
- **Lists**: `TList(T)` declares a typed dynamic array, `list_basic_types.h` has the common ones, and a generic list
  underneath holds any stride.
- **Hash sets**: `THashSet(T)` is a list that owns a hash index over its entries: find, get or add and swap erase by
  key, iterated as the list. `THashSetImplKey` / `THashSetImplKeyField` derive the hash and compare for a U32 or U64
  key; any other key passes a `HashIndexInfo`. The generated functions forward to `HashSetVoid` (`hash_set.c`),
  which holds the logic and its error paths once, over a `ListVoid` and the entry stride, the way a `TList` forwards
  to the generic list.
- **Streams**: a readable or writable source with a block size and a relative read cost, so a consumer can decide
  whether splitting a read pays. Memory streams, file streams, encrypting streams, and read only windows onto
  another stream all share the interface; the codecs in formats read and write through it.
  Resizable owned memory streams grow capacity geometrically for writes and reservations. Their readable length
  remains the logical stream size; reserving capacity does not extend it, and moving the buffer out returns exactly
  those logical bytes. Streams over caller-owned reference buffers retain their fixed capacity.
- **Protecting built structures**: `Buffer_protectDbg`, `CharString_protectDbg` and the `ListX_protectDbg` of every `TList`
  make the allocation behind an owned buffer, string or list read only under the guard allocator, given the allocator
  it came from. Protect only what no longer grows: a list that grows copies into a new block and frees the old one,
  which ends its protection without a message. A ref, an empty value or an allocator without `protect` does nothing.
- **RefPtr**: a reference counted handle with a type, which the graphics and file objects are.
- **JobQueue**: a pool running jobs over a fixed set of threads, each with a stable id for per thread resources.
  Jobs go into a lane (Critical, Normal, Background), and the workers can be placed by core class: reserved
  performance workers never take Background work, and efficiency workers never take Critical work and run at
  Background priority. `Thread_setPriority` and `Thread_setAffinity` are the per thread calls underneath, and
  `Platform_instance->cpuInfo.performance` and `.efficiency` say where a hybrid CPU's cores are and how many.
- **AllocationBuffer**: a ring buffer that falls back to a block allocator when it cannot allocate in order.
- **Cryptography**: AES-256-GCM, SHA-256, CRC32C and a CSPRNG, on the CPU's instructions where it has them (a
  scalar fallback where not), and routed to the host's crypto on the web, where wasm has no AES or SHA.
  A key's expanded schedule and hash powers can be made once as a key context (`Buffer_aesExpertCreateKey`), which any
  number of messages on any number of threads then share, through the expert functions or the Advanced ones.
  The first AES use runs an AES-128 and AES-256 GCM known answer test through every kernel width and batch size the
  CPU runs, forged tags included, and disables AES when it fails (`Buffer_aesEnabled` reports it, and the refused
  call's error says why), so a kernel or an emulator computing the wrong result refuses to start an encryption or
  decryption instead of writing data nothing can read back. `Platform_create` with `EPlatformCreateFlags_PrepareAES`
  runs it at startup instead, and logs a failure, for an application that times its first encryption. Each module
  that links the types library keeps its own result.
- **Big integers** (`BigInt`, `U128`), **logging** with stack traces (`Log`, over the writer in types/base), and
  **texture formats**: the channel layout, bit depth and block compression of a texel, packed into one enum with a
  compact id beside it, which is what graphics, DDS and the shader compiler agree on.

## types/math

Vectors (`F32x2`, `F32x4`, `I32x2`, `I32x4`, and wider integer ones on SSE) with one implementation per SIMD target
and a scalar one for targets without; matrices and quaternions; conversions between float formats
(`flp.h`), including the cast only ones above; checked and unchecked integer casts; a small non cryptographic PRNG
(`rand.h`, below); and `pack.h`, the CPU twins of the packing functions shaders use (F16 pairs, unorm8, RGB9E5, RGB10A2,
oct normals of 12, 18 and 32 bits and as two floats for an R16G16_UNORM target, a 17 bit normal, F21 triples that also
round stochastically on the caller's random bits), the same as `@pack.hlsli`'s bit for bit, so data packed on either side
reads back the same on the other, except where a GPU's divide, root or `f32tof16`, or a multiply and add either side fuses
(the OctUnorm16 map, the Normal17 unpack), leaves a tolerance the header states. The graphics interface test
(`test_graphics_caps_exec.cpp`) runs every pair on each device and holds it to that tolerance.
OxC3 passes no contraction flag, so its code and its consumers' code fuse multiply adds as their compilers do. A twin is
bit identical only where its arithmetic is exact either way, as the packers' is; the rest agree to the tolerances their
headers state, which the math tests and the graphics pair test check with contraction forced on.
`F32_sin`, `F32_cos`, `F32_sincos`, `F32_tan` and the `F32x4` versions of them are one evaluation on every backend, not the
C library's (and not SVML's on MSVC x64): a radian less its nearest multiple of pi/2, with fused multiply adds against
pi/2 in three parts, is in [-pi/4, pi/4], where a short sin and a short cos polynomial both run and the quadrant picks one
and its sign, so a lane gives the same bits on any target, and the scalar function, whose reduction a compiler may fuse,
agrees with it to 4 ulps, tan to 8. sin and cos are within 8e-8 and 1.6 ulp of the exact value for |x| below 2^19 and
never outside [-1, 1], tan is their quotient within 4 ulp, sin and tan are x and cos is 1 below 2^-12, and a non finite
input gives the NaN 0x7FC00000. From 2^19 on, where the reduction stops being accurate, each lane is `sinf`, `cosf` or
`tanf`, so a huge argument is correct but platform dependent. As both polynomials run either way, `sincos` costs 1.1 to
1.3 times one of them, and the `F64` forms are the C library's.
`F32_sinTurn`, `F32_cosTurn` and `F32_sincosTurn`, with `F32x2` and `F32x4` forms, take a turn per unit: sin(2 pi t). t less
its whole turns is exact, so they keep the polynomial's 2^-22 at every magnitude with no fallback and are exact at whole,
half and quarter turns; the `F32x4` sinTurn and cosTurn cost about 60% of the radian ones, and sincosTurn about as much as
sincos. An angle kept in turns, or degrees over 360, skips the radian reduction, as `QuatF32_fromEuler` does.
`lane_sinTurn` and `lane_cosTurn` are their HLSL twins, to 4 ulps. On a GPU the native sin and cos (`laneFast_`) stay
about twice as fast as the twin.
`fixed_point_pack.h` twins `@fixed_point.hlsli` the same way: three FP37f4 positions packed in an `I32x4` (the low 32
bits of each, with the 10 above them in the fourth word), their addition and subtraction wrapping at 42 bits, and their
conversion from F32 (truncating, in the shader's steps on all three positions at once) and to F32 (rounding as the
shader does, which can be one ulp off a single rounding).
`tonemap.h` holds the display transforms (Reinhard, ACES, AgX, PBR Neutral), the sRGB transfer function and the relative
luminance of linear Rec.709 (0.2126, 0.7152, 0.0722), with twins in `@tonemap.hlsli`. The GPU's dot product may fuse and
reorder the luminance's sum, so for a non negative color it agrees to 2 ulps, which the GPU test holds a device to.
`intersect.h` holds ray triangle intersection (Moller-Trumbore, both faces, edges inclusive, with the face it hit), with its
twin in `@intersect.hlsli`; its header states how it treats parallel rays, degenerate triangles and the t range.
Unlike the packing pair, the two are not bit identical: the face and the edge test agree exactly where their products
are exact, while t and the barycentrics go through a GPU's reciprocal and agree to 8 ulp.
`frustum.h` holds the box and sphere tests against the planes of `F32x4x4_frustumPlanes`, conservative, with twins in
`@frustum.hlsli`; the GPU test holds them to the same answers on shapes clear of a plane.
`F32x4_offsetRayOrigin` moves a hit point along its geometric normal so the next ray doesn't hit the surface it left
(Waechter and Binder, Ray Tracing Gems 6): by integer ulps of each coordinate, and by a fixed step scaled with the
largest coordinate where one is within 1/32 of zero. It is integer or exact on both sides, so the GPU test holds
`offsetRayOrigin` to the same bits.
`rand.h` holds the LCG of `Random_nextFloat` and `Random_nextInt`, whose low bits repeat, so they take the high ones, and the
PCG hash (Jarzynski and Olano, JCGT 2020), which is stateless and mixes every bit: a stream starts from
`Random_pcgSeed(pixel, sample, bounce)`, feeds each `Random_pcgHash` result back in and takes `Random_pcgFloat` ([0, 1)).
The hash is integer only, so `pcgHash`, `pcgSeed` and `pcgFloat` in `@rand.hlsli` return the same bits on every device,
which the GPU test checks.
`brdf.h` holds the terms of a microfacet BRDF (GGX distribution, height correlated Smith GGX visibility, Schlick Fresnel
with an optional f90, Lambert) and a point light's windowed falloff, taking the cosines a shader has. It also holds
the exact unpolarized reflectance of a dielectric boundary (`brdfFresnelDielectric`: the s and p amplitudes averaged,
exactly 1 for total internal reflection), the refracted direction (`brdfRefract`: Snell's law, the mirror direction where
there is no refracted ray), cosine weighted hemisphere sampling (`brdfCosineHemisphereX`, `Y` and `Z` from two numbers in
[0, 1], with the density `brdfCosineHemispherePdf`) and the branchless orthonormal basis of a unit normal by Duff et al.
(`brdfBasis*`, a component per term); one sample's direction and frame also come whole, as `brdfCosineHemisphere` and
`brdfBasis` (rows tangent, bitangent and n). The terms are written once, in `types/math/brdf.lane.hlsli`, from which
`src/tools/lane_gen.py` makes the C terms (`brdf.gen.inc.h`, which `brdf.h` includes) and the HLSL terms
(`@brdf.gen.hlsli`, which `@brdf.hlsli` includes), every operation in the order the source writes it. Either side may
fuse a multiply and an add, and a GPU rounds a division its own way, so the C and HLSL terms agree to the tolerance each
term has in the header, which the GPU test holds a device to.
`types/math/brdf.hpp` forwards to the C terms for `oxc::F32x4`.

A lane source is HLSL over `T`, a float lane, and `V`, a color or direction, cut down to kernels of locals and a return:
`+ - * /`, a leading `-`, `<` and `>`, and the operations pow2, sqrt, max, min, select, sinTurn and cosTurn. The
generator's docstring has the whole language. Each operation becomes a call of the form's own function (`F32x1_add`,
`F32x4_add` or `laneFast_add`), since C has no operators on vectors and HLSL no overloads of the C names. The generated
files are committed; a build with Python makes them again when a source changes, and `check_style.py` refuses one that
is not what the generator makes of its source. A comparison gives 1 or 0, as the `F32x4` compares, select takes its
first operand as not 0, and sinTurn and cosTurn are, in C, the `F32_sinTurn` and `F32_cosTurn` above: an odd polynomial
of `shared/sin_turn_const.h` after an exact reduction (a fold by clamp and max, then Horner, no division), and in HLSL
the GPU's own sin and cos (`laneFast_sinTurn`), as accurate as the device makes them. The sampled angle is 2 pi
(u2 - 1/2), the usual one turned half a turn. F32 is one sample, with the `F32_brdf*` terms and the
`F32x4_brdf*` color terms on an rgba `F32x4`. F32x4 is four samples in SoA form, one per lane, with `F32x4_brdf*` terms
and `F32x4_brdf*Lanes` color terms that take one channel per call. Each lane agrees with the F32 term on that sample to
8 ulps, or 2^-21 where a sum cancels, which the lanes test checks over a grid of each term's range. A new lane type adds
a form to `lane_gen.py` and the operations it calls, its prototypes to `brdf.h`, and a lanes test against the F32 terms.
Constants both sides read (`F32_PI`, `BRDF_MIN_ROUGHNESS`) are `static const F32` lines in `shared/f32_const.h` and
`shared/brdf_const.h`; a lane source writes a math constant without its precision (`INV_PI`), and each form names its
own. The compiler embeds every file of `types/shared/` next to the shader headers, so HLSL reaches them as
`@f32_const.h`, and C by path.

`F32x4_clamp`, `F32x2_clamp` and the scalar `F32_clamp` take the maximum with the lower bound first, as HLSL's `clamp`, so a
NaN becomes the lower bound. `F32x4_saturate` clamps lanes to [0, 1], mapping NaN and negative zero to positive zero.
The RGB8 and sRGB8 packers use it before conversion. `F32x4_dot4` sums adjacent pairs on every backend,
so its rounding follows `(x + y) + (z + w)`. Integer vector modulo follows the divisor's sign;
exact multiples produce zero, including `I32_MIN` modulo -1. A zero divisor is undefined.
`F32x4_round` rounds to nearest with ties to even on every backend, giving the integer `I32_packRoundEven` gives, and keeps the
sign of its input: -0.4 and -0.5 give -0.
`F32x4_fromI32x4Unsigned` converts lanes read as unsigned and rounds like `F32x4_fromI32x4`; the HLSL `F32x4_fromU32x4`
of the same shape is a bit cast instead. `I32x4_fromF32x4Unsigned` is its counterpart, truncating lanes in (-1, 2^32):
NEON and WASM convert natively, and SSE, which converts signed lanes only, converts a lane from 2^31 up 2^31 lower and
puts its top bit back (6 instructions). `I32x4_select` blends integer lanes as `F32x4_select` blends float ones.
`I32x4_ltUnsigned`, `I32x4_gtUnsigned`, `I32x4_leqUnsigned` and `I32x4_geqUnsigned` compare lanes read as unsigned and
give 1 or 0 like the signed compares; SSE builds them on SSE4.1's unsigned max or a flip of the sign bit, as it has no
unsigned compare. The compares above give 1 or 0 for ease of use. Their `Mask` forms (`I32x4_eqMask`, `neqMask`,
`ltMask`, `gtMask`, `leqMask`, `geqMask` and the four `Unsigned` ones) give all ones or zero straight from the
hardware's compare, and `I32x4_selectMask(mask, a, b)` blends by it in a single instruction (`pblendvb`, `bsl`,
`bitselect`). SSE has no native ge, le or ne, so those cost one instruction more there, and a compare against a constant
is one instruction in the strict form with the constant moved by one: `a >= c` is `a > c - 1`. Each backend header
counts the instructions per compare.

The `pack.h` and `fixed_point_pack.h` packers work on all four lanes at once, with the bits of computing each channel on
its own as their shader twins do. A NaN, which a scalar conversion to an integer leaves undefined, packs as a zero
channel in RGB10A2, unorm8 and RGB9E5, as `saturate` makes it on the GPU, and as an axis of zero in an octahedral normal,
selected explicitly on both sides so a zero or non-finite direction packs as +z on every API.
`QuatS16`, in `quat.h`, stays scalar: it decodes in F64, which no vector type here holds.

The CPU `F32x4x4_inverse` uses F64 intermediates and reports failure for singular matrices or unrepresentable results.
The HLSL `F32x4x4_inverse(m, result)` takes the same twelve 2x2 minors and order of terms in F32, with the same failure
contract: false with `result` untouched. The two agree to the tolerance `mat.h` states for well conditioned matrices, which
the GPU test holds a device to.
`mat.h` holds the F32x4x4 algebra and the rotations, `camera.h` the view and projection matrices and the jitter, and
`frustum.h` the frustum planes. Their HLSL helpers are in `@mat.hlsli`, `@camera.hlsli` and `@frustum.hlsli`, so a shader
pays for the ones it includes. The CPU `F32x4x4` functions and the HLSL helpers share these conventions, with different
numerical precision and failure handling: row major with the translation in row 3, row vectors (`p' = p M`), `mul(a, b)` applies `a`
first, left handed with +Z forward and reverse Z, and `rotate` applies X first. The Euler angles of `rotate` and `view`
are the rotation of the world, so a positive yaw makes the camera look toward -X. `transformSRT(scale, rotation, translate)`
scales, rotates and then translates, and `view` maps its position to the origin. The HLSL helpers are tested against the
CPU ones on the GPU, to the tolerance `mat.h` and `camera.h` state.
`F32x4x4_frustumPlanes` turns a matrix that maps to clip space into the six planes of its volume, in the space the matrix
takes (world for a view projection), with inward unit normals so `dot3(plane, p) + plane.w >= 0` is inside; reverse Z makes
z = 0 the far plane, and an infinite far plane comes back as `(0, 0, 0, 1)`, which holds every point.
`F32x4x4_jitter` moves the image by an offset in NDC for temporal anti aliasing, which is `mul(m, translate(x, y, 0))`
and so works on a projection or a view projection, leaves z and w (so reverse Z) alone, and takes pixels in
`jitterPixels`. The conventions are documented with the functions in `camera.h` and `frustum.h`.
C++ wraps each C header in its own `.hpp`: `mat.hpp` the `oxc::F32x4x4` class, `camera.hpp` the `oxc::camera::` free
functions (`view`, `perspective`, `ortho`, `lookAt`, `jitter`, ...) and `frustum.hpp` the `oxc::FrustumF32` value, built from a
matrix, with `intersectAABB`, `intersectSphere` and `plane(i)`.
The shader compiler is row major everywhere, so a C `F32x4x4` copied as is into a cbuffer, a struct, a structured buffer or a
`ByteAddressBuffer` (`Load<float4x4>`) is the same matrix in HLSL on every API, applied as `mul(v, M)`; the GPU tests check
this exactly for a cbuffer, a structured buffer and a `ByteAddressBuffer`.

Quaternion application uses this angle convention: for unit `q`, `applyToNormal(q, p)`
computes `conjugate(q) * p * q`. A positive 90-degree quaternion rotation around +Z maps +X to -Y, while
`F32x4x4_rotateZ(pi/2)` maps +X to +Y. `F32x4x4_rotateQuat(q)` preserves the quaternion's rotation exactly;
conjugating a unit quaternion reverses its rotation. `angleAxis` takes radians, quaternion Euler helpers use
degrees, and matrix Euler helpers use radians. `applyToNormal` returns the `w` of its vector as is.

`F32x4x4` and `QuatF32` are instantiated from include-templates bound to one float type: `mat.inc.h` and `quat.inc.h`
hold the `static inline` functions and are included by `mat.h` and `quat.h`, while `mat_impl.inc.h` and
`quat_impl.inc.h` hold the out of line ones and are included by `mat.c` and `quat.c`. Only F32 is instantiated.
An F64 instantiation, under the same conventions, needs `F64x4` first; it then adds its own type, prototypes and
bindings to `mat.h`, `quat.h`, `mat.c` and `quat.c`, and no function bodies.

`QuatS16` stores three 20-bit components and reconstructs the largest quaternion component, retaining precision
near half turns. Bits 60..61 identify the omitted component, bit 62 stores its sign, and bit 63 is reserved as zero.

## types/mesh

The flat mesh every mesh reader fills and every writer takes: positions, one packed normal and a uv per vertex, and
a triangle list, plus the derived data a file leaves out (normals from the faces). A consumer building vertex
buffers and an acceleration structure never needs to know which format the bytes came from.

## types/test

The test framework every suite uses: modules, named asserts, a summary with counts, and one entry point that runs
as its own executable on desktop and inside the bundled test app on Android and the web.
`Test_readFaults` and `Test_writeFaults` say whether touching a byte takes an access fault, for memory the guard
allocator made read only or freed; a write stores the byte's own value, so one that lands changes nothing.

## Nytodecimal

A base 64 encoding of `[0-9A-Za-z_$]` as 0 to 63, cheap to encode and decode, used where OxC3 wants a compact
printable id. It is also the character set virtual file libraries and sections are restricted to.
