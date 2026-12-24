# Continuous integration

What builds and tests OxC3, and where. The badges for the usual toolchain of every platform are in the
[README](../README.md).

## Toolchains

The table in the [README](../README.md) builds each platform with its usual toolchain (MSVC on Windows, AppleClang on
OS X, GCC on Linux, NDK clang on Android). A second toolchain is covered where it's a genuinely different compiler on the
same platform code, since that's what catches portability problems rather than OS differences:

| Platform | Default | Alternate |
| -------- | ------- | --------- |
| Windows  | MSVC | clang-cl |
| Linux    | GCC | clang |
| OS X     | AppleClang | N/A, gcc there is a clang symlink and would retest the same compiler |
| Android  | NDK clang | N/A |

The alternate toolchain is built across the same axes as the default one rather than in a single
configuration, since a compiler difference tends to show up in one corner (arm64 intrinsics, a dynamic
link's symbol visibility) rather than everywhere at once:

| Alternate | x64 -> Vulkan | x64 -> Native API | x64 dynamic (Vk + Native) | ARM -> Vulkan | ARM -> Native API | ARM dynamic (Vk + Native) |
| --------- | ------------- | ----------------- | ------------------------- | ------------- | ----------------- | ------------------------- |
| Windows (clang-cl) | ![vulkan](https://github.com/Oxsomi/core3/actions/workflows/windows_clang.yml/badge.svg) | **D3D12**: ![d3d12](https://github.com/Oxsomi/core3/actions/workflows/windows_d3d12_clang.yml/badge.svg) | ![dynamic](https://github.com/Oxsomi/core3/actions/workflows/windows_dynamic_clang.yml/badge.svg) | ![vulkan](https://github.com/Oxsomi/core3/actions/workflows/windows_arm_clang.yml/badge.svg) | **D3D12**: ![d3d12](https://github.com/Oxsomi/core3/actions/workflows/windows_d3d12_arm_clang.yml/badge.svg) | ![dynamic](https://github.com/Oxsomi/core3/actions/workflows/windows_arm_dynamic_clang.yml/badge.svg) |
| Linux (clang) | ![vulkan](https://github.com/Oxsomi/core3/actions/workflows/linux_clang.yml/badge.svg) | N/A | ![dynamic](https://github.com/Oxsomi/core3/actions/workflows/linux_dynamic_clang.yml/badge.svg) | ![vulkan](https://github.com/Oxsomi/core3/actions/workflows/linux_arm_clang.yml/badge.svg) | N/A | ![dynamic](https://github.com/Oxsomi/core3/actions/workflows/linux_arm_dynamic_clang.yml/badge.svg) |

MinGW GCC isn't supported on Windows: it's a different CRT and ABI, so it would be a new target rather than
a new compiler, and the prebuilt dependencies (DXC among them) are MSVC.

## Nightly sanitizer builds (ASan + UBSan)

These run once a night rather than per push, all started together by `nightly.yml`,
and instrument OxC3, the spirv_reflect fork and DXC.
A green badge means that configuration built and ran the suite clean under the sanitizers.

| Nightly (ASan + UBSan) | x64 | ARM64 |
| ---------------------- | --- | ----- |
| Windows (clang-cl) | ![windows sanitizers](https://github.com/Oxsomi/core3/actions/workflows/windows_clang_sanitizers.yml/badge.svg) | N/A, the runner's LLVM ships no aarch64 sanitizer runtime |
| Linux (clang) | ![linux sanitizers](https://github.com/Oxsomi/core3/actions/workflows/linux_clang_sanitizers.yml/badge.svg) | ![linux arm sanitizers](https://github.com/Oxsomi/core3/actions/workflows/linux_arm_clang_sanitizers.yml/badge.svg) |
| Linux (gcc) | ![linux gcc sanitizers](https://github.com/Oxsomi/core3/actions/workflows/linux_gcc_sanitizers.yml/badge.svg) | N/A yet |
| Mac OS X (clang) | ![osx sanitizers](https://github.com/Oxsomi/core3/actions/workflows/osx_clang_sanitizers.yml/badge.svg) | ![osx arm sanitizers](https://github.com/Oxsomi/core3/actions/workflows/osx_arm_sanitizers.yml/badge.svg) |
| Android (NDK clang) | ![android sanitizers](https://github.com/Oxsomi/core3/actions/workflows/android_sanitizers.yml/badge.svg) | N/A, an arm64 emulator image on an x86_64 runner is software emulated and never finishes |
| Web (wasm64) | *wasm64:* ![web sanitizers](https://github.com/Oxsomi/core3/actions/workflows/web_sanitizers.yml/badge.svg) | N/A |

Both compilers are sanitized on Linux, not just the alternate one: their ASan sees only what that compiler
kept after inlining, and their UBSan differs in which checks `-fsanitize=undefined` turns on, so each finds
defects the other doesn't. MSVC stays excluded, since an unreliable sanitizer is worse than none.

Windows is x64 only. DXC's UBSan has `enum` excluded everywhere: its reflection uses an out-of-range
`_D3D_SHADER_VARIABLE_TYPE` sentinel that `-fsanitize=enum` flags, which is DXC's design rather than our
bug; the rest of UBSan stays on.

These run against a software driver where one exists (lavapipe on Linux, MoltenVK on macOS, the emulator on
Android), so the graphics suites actually execute rather than self-skipping: a sanitizer run that finds no
adapter goes green having tested none of the allocators or descriptor tables. Vulkan on Windows has no
software driver here, so it is built but never run under a sanitizer.

## Local GPU runners (Radeon)

GitHub's hosted runners have no GPU, so the jobs above run the graphics suites on a software driver or skip them. Real
GPUs come from our own machine, which has one Radeon card per runner and tests each of them on both systems, with
validation on:

| Card | Architecture | Linux (RADV) | Windows (AMD's driver) |
| ---- | ------------ | ------------ | ---------------------- |
| RX 480 | GCN 4 (Polaris) | Vulkan | Not yet, and then only Vulkan: the card is below the Direct3D12 minimum spec |
| RX 5700 XT | RDNA 1 | Vulkan | Vulkan + Direct3D12 |
| RX 6500 XT | RDNA 2 | Vulkan | Vulkan + Direct3D12 |
| RX 7600 | RDNA 3 | Vulkan | Vulkan + Direct3D12 |
| RX 9060 XT | RDNA 4 | Vulkan | Vulkan + Direct3D12 |

| System | Workflow | Status | Runs | Builds the same as |
| ------ | -------- | ------ | ---- | ------------------ |
| Linux | `linux_gpu.yml` | ![linux radeon](https://github.com/Oxsomi/core3/actions/workflows/linux_gpu.yml/badge.svg) | on every push to main, in full every night | `linux.yml` |
| Windows | `windows_gpu.yml` | ![windows radeon](https://github.com/Oxsomi/core3/actions/workflows/windows_gpu.yml/badge.svg) | on every push to main, in full every night | `windows_dynamic.yml` |

Each workflow builds once, on a machine without a GPU, and then runs the suites that need a device in one job per card.
The cards run Debug and Release; the SIMD fallback only changes code on the CPU, so the hosted workflow with the same
build covers it. Each card's job runs from the build's hand off rather than building anything (`-ctest_stage run` and
`-handoff`, see [build.py's flags](../README.md#getting-started)), which keeps a card busy only while its suites run.

A push does as little as it can here, because the hosted workflow in the last column builds the same commit from scratch
and runs all of its suites:

- The suites that don't need a device only run at night.
- Windows continues from its last build and compiles what changed. It starts over by itself if the flags, the compiler,
  the profiles or `_build.yml` changed, or if the last build was cancelled.

A newer push doesn't cancel what is already running here, unlike on the hosted runners. Per build and per card, the run
that started finishes and only the newest of the waiting ones follows, so on a busy day some commits are skipped but the
cards always finish testing one.

`nightly.yml` starts both workflows as a full run: from scratch, with every suite. Start one by hand with `full` ticked if
an incremental build is ever suspected of something.

Two more boxes are for checking the build runner itself, such as after it got other cores or memory. `fresh` empties its
Conan cache first, so DXC and the other dependencies build from source, and `measure_memory` puts the peak memory of both
builds in the run's summary (`tools/build_memory.py`).

## Device matrix

[device_matrix.md](device_matrix.md) is one table of what OxC3 supports on every device, driver and api that CI tested,
made from the report each graphics suite leaves behind. `device_matrix.yml` makes it: start that by hand on main, once
the workflows of the newest commit are done. The table is in the run's summary, and if it differs from the one in the
repository, the run opens a pull request with the new one (or updates the one that's still open).

That pull request is marked `[skip ci]`, since a table changes nothing that CI builds. GitHub then skips every workflow
for the merged commit, including a release: tag the commit before it, or the next one.
