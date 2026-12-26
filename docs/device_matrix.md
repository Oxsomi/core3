# Device matrix

What OxC3 supports on every device, driver and api that CI tested. `device_matrix.yml` makes this page out of what
the graphics suites report, so don't edit it by hand: the next one replaces it.

✅ supported, 🧪 supported as a preview that can still change, ❌ not supported.

## Devices

| # | Device | Api | Platform | Driver | Jobs |
| --- | :-: | :-: | :-: | :-: | :-: |
| 1 | AMD Radeon RX 480 Graphics (RADV POLARIS10) | Vulkan | Linux x64 | Mesa 26.3.2 - kisak-mesa PPA | Linux-x64-gpu-polaris |
| 2 | AMD Radeon RX 5700 XT | D3D12 | Windows x64 | 26.12.1 | Windows-x64-gpu-rdna1 |
| 3 | AMD Radeon RX 5700 XT | Vulkan | Windows x64 | 26.12.1 (AMD proprietary shader compiler) | Windows-x64-gpu-rdna1 |
| 4 | AMD Radeon RX 5700 XT (RADV NAVI10) | Vulkan | Linux x64 | Mesa 26.3.2 - kisak-mesa PPA | Linux-x64-gpu-rdna1 |
| 5 | AMD Radeon RX 6500 XT | D3D12 | Windows x64 | 26.12.1 | Windows-x64-gpu-rdna2 |
| 6 | AMD Radeon RX 6500 XT | Vulkan | Windows x64 | 26.12.1 (AMD proprietary shader compiler) | Windows-x64-gpu-rdna2 |
| 7 | AMD Radeon RX 6500 XT (RADV NAVI24) | Vulkan | Linux x64 | Mesa 26.3.2 - kisak-mesa PPA | Linux-x64-gpu-rdna2 |
| 8 | AMD Radeon RX 7600 | D3D12 | Windows x64 | 26.12.1 | Windows-x64-gpu-rdna3 |
| 9 | AMD Radeon RX 7600 | Vulkan | Windows x64 | 26.12.1 (LLPC) | Windows-x64-gpu-rdna3 |
| 10 | AMD Radeon RX 7600 (RADV NAVI33) | Vulkan | Linux x64 | Mesa 26.3.2 - kisak-mesa PPA | Linux-x64-gpu-rdna3 |
| 11 | AMD Radeon RX 9060 XT | D3D12 | Windows x64 | 26.12.1 | Windows-x64-gpu-rdna4 |
| 12 | AMD Radeon RX 9060 XT | Vulkan | Windows x64 | 26.12.1 (LLPC) | Windows-x64-gpu-rdna4 |
| 13 | AMD Radeon RX 9060 XT (RADV GFX1200) | Vulkan | Linux x64 | Mesa 26.3.2 - kisak-mesa PPA | Linux-x64-gpu-rdna4 |
| 14 | llvmpipe (LLVM 20.1.2, 128 bits) | Vulkan | Linux arm64 | Mesa 25.2.8-0ubuntu0.24.04.5 (LLVM 20.1.2) | Linux-arm64-static |
| 15 | llvmpipe (LLVM 22.1.2, 256 bits) | Vulkan | Linux x64 | Mesa 26.2.4-1ubuntu1~26.04.1 (LLVM 22.1.2) | Linux-x64-static |
| 16 | Microsoft Basic Render Driver | D3D12 | Windows arm64 | 20.0 | Windows-arm64-d3d12-static, Windows-arm64-d3d12-static-clang, Windows-arm64-dynamic, Windows-arm64-dynamic-clang |
| 17 | Microsoft Basic Render Driver | D3D12 | Windows x64 | 20.0 | Windows-x64-d3d12-static, Windows-x64-d3d12-static-clang, Windows-x64-dynamic, Windows-x64-dynamic-clang |

## Features

|  | #1 | #2 | #3 | #4 | #5 | #6 | #7 | #8 | #9 | #10 | #11 | #12 | #13 | #14 | #15 | #16 | #17 |
| --- | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: |
| DirectRendering | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| VariableRateShading | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ❌ | ❌ | ✅ | ✅ |
| MultiDrawIndirectCount | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| MeshShader | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| GeometryShader | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| SubgroupArithmetic | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| SubgroupShuffle | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| Multiview | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| Raytracing | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ❌ | ✅ | ✅ | ✅ |
| RayPipeline | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ❌ | ✅ | ✅ | ✅ |
| RayQuery | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ❌ | ✅ | ✅ | ✅ |
| RayMicromapOpacity | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ |
| RayTriPosition | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ✅ | ❌ | ❌ | ✅ | ❌ | ❌ | ✅ | ❌ | ✅ | 🧪 | 🧪 |
| RayReorder | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ✅ | ❌ | ❌ | ✅ | ❌ | ❌ | ❌ | 🧪 | 🧪 |
| RayValidation | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ |
| LUID | ❌ | ✅ | ✅ | ❌ | ✅ | ✅ | ❌ | ✅ | ✅ | ❌ | ✅ | ✅ | ❌ | ❌ | ❌ | ✅ | ✅ |
| Wireframe | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| LogicOp | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| DualSrcBlend | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| Barycentrics | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ❌ | ❌ | ✅ | ✅ |
| SwapchainCompute | ✅ | ❌ | ✅ | ✅ | ❌ | ✅ | ✅ | ❌ | ✅ | ✅ | ❌ | ✅ | ✅ | ✅ | ✅ | ❌ | ❌ |
| ComputeDeriv | ✅ | ✅ | ❌ | ✅ | ✅ | ❌ | ✅ | ✅ | ❌ | ✅ | ✅ | ❌ | ✅ | ❌ | ❌ | ✅ | ✅ |
| MeshTaskTexDeriv | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ |
| WriteMSTexture | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| Bindless | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| SubgroupOperations | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| CoopVec | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | 🧪 | 🧪 |
| CoopMat | ❌ | ❌ | ✅ | ❌ | ❌ | ✅ | ❌ | ❌ | ✅ | ✅ | ❌ | ✅ | ✅ | ❌ | ✅ | ❌ | ❌ |
| CoopFP8 | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ | ❌ | ❌ | 🧪 | 🧪 |
| CoopVecTraining | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | 🧪 | 🧪 |
| SubgroupQuad | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |

## More features

|  | #1 | #2 | #3 | #4 | #5 | #6 | #7 | #8 | #9 | #10 | #11 | #12 | #13 | #14 | #15 | #16 | #17 |
| --- | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: |
| RayReorderActual | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ |
| DescriptorHeap | ✅ | ✅ | ❌ | ✅ | ✅ | ❌ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ❌ | ✅ | ✅ | ✅ |
| RayClusterAS | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ |
| RayPartitionedTLAS | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ |
| RayIndirectASBuild | ❌ | ❌ | ❌ | ❌ | ❌ | ✅ | ❌ | ❌ | ✅ | ❌ | ❌ | ✅ | ❌ | ❌ | ❌ | ❌ | ❌ |
| RayMicromapOpacityActual | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ |
| Timestamps | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| Predication | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| PipelineExecutableInfo | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ❌ | ❌ | ❌ | ❌ |
| RaySoftware | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ |
| DeviceFault | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ❌ | ❌ | ✅ | ✅ |
| WriteBufferImmediate | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ❌ | ❌ | ✅ | ✅ |
| ExperimentTier1 | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ |
| ExperimentTier2 | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ |
| IntegerDot4x8 | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |

## Data types and formats

|  | #1 | #2 | #3 | #4 | #5 | #6 | #7 | #8 | #9 | #10 | #11 | #12 | #13 | #14 | #15 | #16 | #17 |
| --- | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: |
| F64 | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| I64 | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| F16 | ❌ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| I16 | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| AtomicI64 | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| AtomicF32 | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ | ❌ | ✅ | ✅ | ✅ | ✅ | ❌ | ❌ |
| AtomicF64 | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ |
| ASTC | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ |
| BCn | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| MSAA2x | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ❌ | ❌ | ✅ | ✅ |
| MSAA8x | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ❌ | ✅ | ✅ | ✅ |
| RGB32f | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ |
| RGB32i | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ |
| RGB32u | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ |
| D24S8 | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ | ✅ | ✅ |
| S8 | ✅ | ❌ | ✅ | ✅ | ❌ | ✅ | ✅ | ❌ | ✅ | ✅ | ❌ | ✅ | ✅ | ✅ | ✅ | ❌ | ❌ |
| D32S8 | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| LinearFilter16Norm | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| LinearFilter32f | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| WriteRGB9E5 | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ❌ | ❌ | ✅ | ✅ |

## Vulkan only

|  | #1 | #3 | #4 | #6 | #7 | #9 | #10 | #12 | #13 | #14 | #15 |
| --- | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: |
| PerfQuery | ❌ | ❌ | ❌ | ❌ | ✅ | ❌ | ✅ | ❌ | ✅ | ❌ | ❌ |
| Maintenance4 | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| BufferDeviceAddress | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| DriverProperties | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| MemoryBudget | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| PerformantPushDescriptor | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| NoCompactionQuery | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ |
| AddressBindingReport | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ❌ | ❌ |
| ExternalHostMemory | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| MemoryPriority | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| PageableMemory | ❌ | ✅ | ❌ | ✅ | ❌ | ✅ | ❌ | ✅ | ❌ | ✅ | ✅ |
| SubgroupSizeControl | ❌ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |

## Direct3D12 only

|  | #2 | #5 | #8 | #11 | #16 | #17 |
| --- | :-: | :-: | :-: | :-: | :-: | :-: |
| ReBAR | ✅ | ✅ | ✅ | ✅ | ✅ | ❌ |
| HardwareCopyQueue | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ |
| WaveSize | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| WaveSizeMinMax | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| PAQ | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| ReportReBARWrites | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ |
| TightAlignment | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| AllowCombineHeaps | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| RGBX32fMSAA | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| IndependentDevices | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| BatchedAsyncCommandList | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ |
| CacheCoherentUMA | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ |
| AllowTearing | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| SM6_6 | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| SM6_7 | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| SM6_8 | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| SM6_9 | ❌ | ❌ | ✅ | ✅ | ✅ | ✅ |
| SM6_10 | ❌ | ❌ | ❌ | ❌ | ✅ | ✅ |

## Limits

|  | #1 | #2 | #3 | #4 | #5 | #6 | #7 | #8 | #9 | #10 | #11 | #12 | #13 | #14 | #15 | #16 | #17 |
| --- | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: |
| waveSizeMin | 64 | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 4 | 8 | 4 | 4 |
| waveSizeMax | 64 | 64 | 64 | 64 | 64 | 64 | 64 | 64 | 64 | 64 | 64 | 64 | 64 | 4 | 8 | 128 | 128 |
| waveSizeDefault | 64 | 0 | 64 | 64 | 0 | 64 | 64 | 0 | 64 | 64 | 0 | 64 | 64 | 4 | 8 | 0 | 0 |
| maxBufferSize | 4.0 GiB | 2 GiB | 2 GiB | 4.0 GiB | 2 GiB | 2 GiB | 4.0 GiB | 2 GiB | 2 GiB | 4.0 GiB | 2 GiB | 2 GiB | 4.0 GiB | 4.0 GiB | 4.0 GiB | 2 GiB | 2 GiB |
| maxAllocationSize | 4.0 GiB | 2 GiB | 2 GiB | 4.0 GiB | 2 GiB | 2 GiB | 4.0 GiB | 2 GiB | 2 GiB | 4.0 GiB | 2 GiB | 2 GiB | 4.0 GiB | 2 GiB | 2 GiB | 3.9 GiB | 3.9 GiB |
| maxBufferDescriptorRange | 4.0 GiB | 2 GiB | 4.0 GiB | 4.0 GiB | 2 GiB | 4.0 GiB | 4.0 GiB | 2 GiB | 4.0 GiB | 4.0 GiB | 2 GiB | 4.0 GiB | 4.0 GiB | 128 MiB | 128 MiB | 2 GiB | 2 GiB |
| minBufferViewOffsetAlignment | 4 | 4 | 4 | 4 | 4 | 4 | 4 | 4 | 4 | 4 | 4 | 4 | 4 | 16 | 16 | 4 | 4 |
