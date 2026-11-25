# CLAUDE.md

Operational knowledge for AI contributors to OxC3. The human-facing rules live in
[docs/code_style.md](docs/code_style.md), [FOR_CONTRIBUTORS.md](FOR_CONTRIBUTORS.md) (its PR checklist
applies to every change, not only PRs) and [docs/graphics_api.md](docs/graphics_api.md); this file only
adds what those don't say and what is easy to get wrong.

## What this is

OxC3: a C11 cross-platform framework (types, platforms, formats, shader compiler, graphics over Vulkan
and D3D12). The `oxc::`/`gfx::` C++ layers in `include/**/*.hpp` are hand-written wrappers, committed,
and updated together with the C headers they wrap.

## Review your own diff before handing it over

A human review cycle spent on a stale comment or a formatting slip is a wasted one. Read the whole diff
back, as a reviewer would, before presenting it. Both halves matter; the second is the one that gets
skipped.

A change also has to carry what belongs with it:

- A test wherever the behaviour can be tested, in the same change. A rule nothing exercises is one that
  gets broken silently later. See "Graphics features" for what a graphics feature ships as a set.
- A test requires no more than the behaviour it checks, so it runs wherever that behaviour exists: gate it on
  what it needs (an API only some platforms declare, a capability), never on the platform its bug turned up
  on, and use nothing it does not check. A platform `#if` around a portable check, or bindless handles where
  registers would do, silently drops the platforms and devices where the same bug shows up next.
- The documentation that describes it, updated in the same change, including the places that described the
  behaviour you just replaced. Changelog.md is NOT currently maintained and is years behind; leave it alone
  rather than adding one entry that implies the rest is current.
- docs/roadmap.md lists only what is still open: delete what the change completes, in the same change,
  rather than marking it done, dating it or describing the fix.

Against the standards:

- Every comment you added OR that sits above code you changed. A comment does not go stale loudly, so
  changing behaviour and leaving its comment is the default failure. Delete comments for things that no
  longer exist; a doc block for a renamed or removed function is worse than none.
- No history in comments: they state the rule the code follows now, never what it used to do or why the
  previous attempt was wrong. That belongs in a design record.
- Comments in headers state the rule; the reasoning goes at the site that breaks if it is got wrong. Say
  it in ONE place, and check the other places do not already say it.
- Length: a comment past about five lines, or past the code it explains, gets reread and cut (code_style.md,
  Comments). Agents pad comments by default, so this is the check that most often finds something.
- Formatting: wrapping, 128 columns, tabs, `()` not `(void)`, no dash punctuation. See docs/code_style.md.
- Nothing in the diff that is unrelated to the change, and no downstream project referenced from core3.

For logic:

- Every error path. A failure between two writes that must both land is the classic one: reserve or
  validate first so the committing part cannot fail halfway.
- Both backends kept in step. Changing a shared rule and converting only the backend you can run leaves
  the other quietly wrong, and the tests you run will not say so.
- Shared state: what lock covers it, at every site that touches it, and whether two locks can nest.
- Docs and identifiers: names in prose still exist, and the described behaviour is the current one.

And run the suite, not just the build:

- `python build.py -mode Release -tests True` builds and runs it. A build alone proves nothing about the
  tests, and a build with tests DISABLED (the option set a consumer package is built with) does not even
  compile them, so "it built clean" is not a result.
- Sanitizers where the change could touch memory or lifetime, which is most C in this tree:
  `-compiler clang -asan True -ubsan True`. clang and gcc only; MSVC has no ASan here, so a Windows-only
  change is checked by the other compilers instead. This is what CI runs, so a leak or a stale pointer
  that only ASan sees fails there rather than locally. Where ASan cannot run at all (Windows ARM64), run the Debug
  suite with `OXC3_GUARD_ALLOC=1` in the environment: every allocation then sits against an inaccessible page, so an
  overrun or use after free faults, and a faulting suite prints its module, last assert and stack.
- More than one toolchain where the change is compiler sensitive: macros, alignment, intrinsics, C and C++
  interop, or anything the ABI reaches. `-compiler gcc|clang` on Linux, msvc and clang-cl on Windows.
  A tree that builds under one toolchain says nothing about the other two.
- A new check is worth nothing until it has been seen to fail. Break the thing it guards once, confirm the
  suite catches it on exactly that assert, and put it back.
- Say which suite ran and what it reported. "Tests pass" without the count is not a report.

## Build, test, and the consumer trap

- `python build.py -mode Debug -tests True` (and `Release`). The style check
  (`src/tools/check_style.py`, cmake target `check_style`) runs on every build and fails it.
- Graphics interface tests: `OxC3_graphics_interface_test`. A new graphics feature adds a test under
  `src/graphics/test/interface/` and registers it in `test_graphics_shared.h` plus
  `test_graphics_interface.cpp`.
- The debug build's tracked allocator reports leaks with stacktraces at shutdown; tests stay clean,
  also under ASan.
- The tree needs CMake 4.0 (README, CMakePresets.json and the `cmake_minimum_required` of the tree's own projects agree):
  `MSVC_RUNTIME_CHECKS` and its policy CMP0184 are what let one target drop `/RTC1`.
- Debug is unoptimized (`/Od /RTC1`) except the hot sources: the hash, crypto and texture codec sources and the SIMD backend
  (`OxC3_types_container_optimized`), the math library's matrix, quaternion, float conversion, checked cast and SIMD backend
  sources (`OxC3_types_math_optimized`), the mesh sources (`OxC3_types_mesh_optimized`) and the scalar math source
  (`OxC3_types_base_optimized`). Each is an OBJECT library in its parent's `CMakeLists.txt` that the library takes in with
  `$<TARGET_OBJECTS:...>`, made optimized by `oxc3_optimize_debug_target()` (cmake/build_options.cmake): `/O2` with that
  target's runtime checks emptied, since MSVC refuses `/O2` with `/RTC1`, or `-O2`. The vector wrappers are static inline,
  so unoptimized they run 4 to 100 times slower (SHA-256 about 100 times). A new source with hot loops is added to the
  `types*OptimizedSources` list in its library's `CMakeLists.txt`.
- Keep `conanfile.py` and `conandata.yml` usable as a standalone pair copied into another project.
  `conan create` fetches the source checkout specified in `conandata.yml`; it does not build local edits.
  Use `conan build` followed by `conan export-pkg` to package changes from this working tree.
  Headers and binaries must come from the same source tree.

## Error handling traps

- `Error *e_rr` is the last parameter; use `retError`/`gotoIfError3` with the `clean:` label, error
  strings as `"Function()::param reason"`.
- C++ wrapper parameters that take a bool are `BoolArg` (`include/types/base/bool_arg.hpp`), never
  `Bool`/`bool`: a plain bool silently accepts a misplaced `Error *` (pointer to bool is a standard
  conversion) and drops the error channel. `BoolArg` refuses pointers, ints and enums at compile time,
  and style rule 17 flags a `Bool` directly before an `Error *` in a header. Callbacks the C side
  invokes keep `c::Bool`.
- Overflow-safe bounds checks: write `offset > size || size - offset < needed`, never `offset + needed`.
- `e_rr` may always be NULL (probe calls pass NULL deliberately). Never dereference it: a failed callee
  already filled it, so propagate with `gotoIfError3`, or `s_uccess = false; goto clean;` when cleanup
  has to happen first. `retError(clean, *e_rr)` is both a NULL dereference and a double-set.

## Style beyond code_style.md

- Comments state rules and reasons, never incidents: no session narration, no "changed X to Y", no line
  numbers, no dashes as punctuation. Continuation lines start with `//` and break at sentence
  boundaries.
- Empty parameter lists are `()`, not `(void)`, matching the tree.
- Docs describe a driver or tool defect without naming the vendor, product or driver version: the behaviour,
  how to recognise it and the workaround.
- Wrapped call arguments close on an aligned line; nested closers, a surrounding expression tail and
  remaining outer arguments can share that line. Keep `if(call(...))` compact when only the call's
  arguments wrap. Conditions that wrap across operands put `if (` alone, operands one level deeper,
  `)` back at the `if`'s indent.
  See docs/code_style.md for examples.
- When in doubt, grep a neighbouring file and mirror it; consistency with the tree beats external
  convention.

## Graphics features

- A feature lands in `graphics/generic` with validation, plus BOTH backends, or gates itself behind a
  capability bit with graceful degradation.
- Every feature ships as a set: validation, both backends, an interface test, and a section in
  `docs/graphics_api.md`.
- Adding an optional Vulkan extension touches four index-coupled sites, append-only:
  `optExtensionsName[]` (vk_instance.c), `EOptExtensions` (vk_instance.h), the `getDeviceFeatures`
  query + capability consume (vk_instance.c), and the extension-enable switch case (vk_device.c). A
  static_assert fails the build when the name table and `EOptExtensions_Count` differ, and so does a
  switch with no default that misses an enumerator (-Wswitch on clang and gcc, C4062 as an error on MSVC).
- All shader permutations of one entrypoint must reflect identical inputs; an entry whose signature
  changes is a new entry, not a permutation.
- A test shader binds its resources as registers (`gfxtest::bindfulCompute`) unless it tests bindless
  itself; older and mobile devices lack bindless. The config module runs the bindful modules again on a
  device created with Bindless off.

## Numerics and shared helpers

- `F32x4_normalize3` and relatives divide by the square-root length. The explicitly named
  `normalizeFast` / `rsqrtFast` variants may use approximate reciprocal square roots.
- OxC3 passes no contraction flag, to its own code or a consumer's, so both fuse multiply adds as their compiler
  does. A result that must not depend on that writes the fused multiply add out (`F32x4_fma`), as the `F32x4` radian
  sin and cos do. The math tests and the graphics pair test build with `OXC3_CONTRACT_FLAGS` (contraction forced on), and
  both consumer tests (`types/math/test/consumer`, `test_package`) force it on and fail when the library undoes it.
- CPU twins of shader helpers (packing, math) live in `types/math/` (e.g. `pack.h`) and are added as a
  PAIR with their HLSL counterpart. They are bit-identical where their arithmetic is exact either way (a power of
  two scale, the packers' floor(x * s + 0.5)); elsewhere the header states a tolerance, which the CPU tests and the
  GPU test check. Keeping products apart to stay bit-identical costs every consumer speed, so it needs a
  correctness reason, such as the edges watertight intersection shares.
- The BRDF terms are one lane source, `include/types/math/brdf.lane.hlsli`. Edit it and build: CMake
  reruns `src/tools/lane_gen.py` on a change. Its `.gen` outputs are committed, and style rule 22 fails
  the build when one is not what the source makes, hand edits included.
- Codecs are stream-to-stream on both sides; a convenience wrapper that materializes a whole buffer
  must say so in its comment.

## Structures built once

- A structure nothing writes after construction is protected with `Buffer_protectDbg(.., EGuardAccess_Read)`
  (or `ListX_protectDbg`, `CharString_protectDbg`), after its last write and its last failure point, so a failed
  build frees what is still writable. Free needs no unprotect; whatever writes before it does
  (`Buffer_clearAllSecure`, a test that corrupts on purpose), and a list that grows ends its protection silently.
  Only a Debug run with `OXC3_GUARD_ALLOC=1` sees any of it (hence `Dbg`), so a new adopter is run there before it
  is handed over.

## Structs in a file format

- A struct the formats write as bytes has no implicit padding (explicit padding members, written as zero) and pins its
  size beside it with `static_assert(sizeof(X) == N, "X size is part of oiXX")`. A member added later then fails the
  build until its padding and the format doc are revisited; without the assert, implicit padding sits in the file and
  in its hash with whatever value C leaves there.

## GPU testing on the Linux/NVIDIA dev box

- If validation layers flag bindless descriptors at index >= 1, suspect the VVL version before the
  code; some SDK releases false-positive there where upstream main is fixed.
- Functional tests that present to a physical swapchain are run by a human, never automated; measured
  or headless runs go through a nested compositor, not the desktop session.
