# Roadmap

Living document: open problems, backlog and hard-won debugging knowledge that should survive any one
person's (or agent's) memory. Update it when an item lands or a new one appears; the per-feature details
belong in graphics_api.md / graphics_spec.md, not here.

Only what is still open belongs here. When an item, or part of one, lands, delete it in the same change rather
than marking it done, dating it or describing the fix; a lesson worth keeping moves to Debugging lore.

Last full revision: 2026-09-02.

## Open issues

- **lavapipe 25.1 and later read every push constant at offset 0 in llvmpipe's linear path, so CI runs with
  `LP_PERF=no_rast_linear`.** It is a Mesa bug, and the fix is not upstream yet. Shaders/draw's indexed, instanced
  draw is two half screen quads, which llvmpipe rasterizes as rectangles through its linear (AoS) shaders, and it
  wrote (0,0,0,0) instead of the pushed color (335/336). Mesa d9db40208dd (lavapipe: Lower push constants in
  NIR) turned push constants into a `load_ubo` of buffer 0, which the linear path accepts, but that path builds
  every NIR constant as a unorm8 color, the UBO's byte offset included, so the offset becomes 0
  (lp_bld_nir_aos.c, visit_load_ubo). Bisected from 24.2 to 26.0 with this test; main still had it on
  2026-10-30. A two file fix (take the offset from `nir_src_as_uint`, and have lp_state_fs_analysis.c require a
  constant offset) passes the whole suite on 26.0.8 and main. Once it is upstream and the runner's Mesa has it,
  drop `LP_PERF` from the lavapipe step in _build.yml.

- **A buffer with a bindless handle can be bigger than its descriptor may span.** Creating one writes a descriptor
  for the whole buffer, and nothing checks that against maxStorageBufferRange (128 MiB on lavapipe), so a bigger
  buffer writes an invalid descriptor. It should be refused at creation, which needs that limit in the device's
  capabilities first.

- **Linux mesa: Shaders/draw (entryFound) fails on arm64 and x64 static Vulkan.** Deterministic on both
  arches, so it is code or driver capability, not flake. Eliminated already: the DynamicSamplers refusal
  (none of that module's ten shaders declares a sampler, and checkShaderFeatures reads active-only
  extensions), stale entry names, and the union-aliasing class. Next step: the CI log contains a Debug line
  `GraphicsDeviceRef_getFirstShaderEntry(): skipped entry N binary M: <reason>` right above the failure
  (pipeline.c). If no such line exists the binary fell through a silent filter (no SPIRV blob,
  require/disallow, uniforms/defines matching), which points at packaging of the multi-entry files
  (test_draw_mrt_ps / test_logicop_ps / test_draw_dualsrc_ps). Confirmed on isa_and_sr_file: several graphics
  stages in one file DO compile to a single SPIR-V module carrying several OpEntryPoints, so the multi-entry
  premise is no longer a guess.
- **The D3D12 driver fail-fasts tearing a virtual GPU down.** Targeting another ASIC for DXIL ISA works
  (`-asic <name>` resolves the name, hands it to the driver and re-runs itself so the adapter initializes as
  the target), but the second process dies with STATUS_STACK_BUFFER_OVERRUN on the way out, after the
  disassembly is produced. A fail-fast bypasses the child's own reporting, so the parent can only say which
  half of the run the driver reached. Two other quirks are already handled and worth not rediscovering: the
  D3D12 debug layer faults in the same driver as soon as a virtual GPU is selected, and an emulated ASIC
  reports that ASIC's memory rather than the machine's, which the 512 MiB device requirement rejected it
  over. All three want a discrete card to check whether they are specific to an integrated adapter.
- **Some drivers return 1:1 nondeterministically.** The same geometry compacts to ~35-70% on most
  runs and reports no saving on others. The compaction test's staleness asserts are gated on the
  structure actually having moved for exactly this reason; any assert downstream of "compaction shrank" is
  a coin flip without that gate.
- **Command scopes: every command has to register its own accesses.** A scope derives its barriers from the
  transitions declared for it and from what its commands add (a clear adds its image). Acceleration structure
  builds, compaction copies and the compacted size query did NOT, on either backend: the BLAS's tracked state
  never saw the build, so the next barrier on it waited for nothing. It cost two device losses to find (2026-10,
  see the lore below) and was patched in the backends' flush and compact paths, not in the scope system. The
  design fix: each command registers what it reads and writes when recorded, so a backend never has to remember;
  reads the recorder cannot see per buffer (a TLAS build reads every BLAS its instances name, bindless access) get
  one explicit, documented rule (a global barrier) instead of being left out.
- **Command scopes: a dependency must synchronize, or not exist.** `ECommandScopeDependencyType_Unconditional`
  declares "scope B after scope A", and callers read it as an execution and memory dependency (a TLAS update
  declared after a compaction copy is expected not to start before the copy lands). Nothing turns it into a barrier,
  which is exactly the race behind the 2026-10 Vulkan fault. Either a dependency emits the barrier between
  the two scopes' accesses, or it is removed so it cannot promise what it does not do.
- **-fvk-invert-y double flip (latent).** The compiler applies the y flip to vertex AND domain AND geometry
  AND lib compiles, so a VS->GS Vulkan pipeline flips twice. Only decidable at PSO create time (whichever
  stage feeds the rasterizer flips once). Latent until GS/tessellation content exists.
- **Compiler_linkSPIRV entrypoint strip (TODO in code).** Lifting it removes the one-entrypoint-per-file
  constraint on non-RT test/package shaders (multi-entry SPIR-V below 1.4 trips validation, multi-entry
  DXIL lib-linking renumbers implicit cbuffer registers).
- **The platform's crash handler loses the stack after a call through NULL on POSIX.** `Platform_create` installs it
  with `signal()`, so it has no context; with `SA_SIGINFO` it can print `Error_captureStackTraceFromContext` as the test
  crash report does. Needs a test that crashes on purpose and matches the printed frames.

## Feature backlog

Roughly ordered by how often the gap bites.

- **Command scopes: handles instead of caller ids, and names kept on the CPU.** Callers pick U32 scope ids and
  refer to earlier scopes by id arithmetic, which is easy to get wrong (`scope(..., ++id, { id - 1 })` reads `id`
  in unspecified order), and timings and breadcrumbs report bare ids only an app's own
  conventions decode. `scope()` returning a handle that later scopes depend on, ids assigned by the recorder, and
  a name kept in OxC3's memory whether or not the device is a debug one (never handed to the API) fix both.
- **Command scopes: splitting a frame across submits.** A submit has to stay under the OS's timeout (a TDR is
  per submit, measured 2026-10), so a slow device needs a recorded frame cut into several submits; scope
  boundaries are where that can happen, and nothing can split a list there today. Wanted by anything that has to keep a submit under the OS timeout.
- **Command scopes: more than one queue.** Async compute needs a queue per scope and dependencies across queues,
  which assumes the dependency issue above is settled first.
- **Mesh/task shaders have no runtime path** while the feature bit reads true: stages compile and reflect,
  the VK extension is enabled, but there is no dispatchMesh on either backend (explicit TODO in
  graphics_pipeline.c). Widely adopted, both APIs, deprecated by nobody: a gap to fill, not weight to cut.
- **Frame capture/replay, v1.** A debugging/replay layer on top of OxC3's own abstractions: virtual command
  lists are already API-neutral opcodes plus a resource table, scopes declare their transitions, and oiSH
  ships DXIL+SPIRV so a capture on VK replays on D3D12 (something no below-API tool can do). v1 sequence:
  oiXX serialization (commands, resource descs + contents, pipeline descs), headless replay runner,
  scope-prefix stepping ("jump to scope N" = replay 0..N then pull), then captured golden frames as CI
  regression tests. Known fiddly parts: bindless handles baked into captured data (needs stable table
  allocation order or remapping), GPU-written inputs (indirect args, AS builds), swapchain images
  substituted with RenderTextures. Not a profiler; PIX keeps ISA/waves/timing.
- **Gaps behind green feature bits** (detected and reported but not implemented): PerfQuery
  (Vulkan-only, should generalize cross-API), VRS, BatchedAsyncCommandList, BDA not exposed in oiSH.
- **Our DXC fork writes an invalid shader flag into standalone DXIL stages.** The fork stores
  `-fhlsl-unused-resource-bindings` in `ShaderFlags::m_UnusedResourceBinding` (bits 41-43), so it is
  serialized into the entry's DXIL shader flags; OxC3 passes `reserve-all`, so every `[[oxc::stage]]` binary
  carries bit 41. Some drivers reject any flag bit at 41 or above with E_OUTOFMEMORY (WARP ignores it),
  and the official validator rejects the module ("Flags must match usage"). Library entries escape because
  IDxcLinker recomputes the flags. Fix in the fork: keep the setting out of the serialized flags (its own
  metadata for reflection). Graphics stages declared with `[[oxc::stage]]` are affected too.
- **DXC attaches `vk::ext_execution_mode_id` from a helper function to the wrong entry point** of a library
  (seen with DXC 1.9.5399); named in the entry's own body it lands right, which is why
  `OXC_ENABLE_OPACITY_MICROMAP()` is a macro. Worth reporting upstream.
- **Readback follow-ups:** pulls for mips/arrays/stencil; decide whether CPUReadBit becomes publicly
  creatable.
- **Copy shader multi-region batching** (mainMultiple in image_copy.hlsl is a stubbed TODO): deliberately
  deferred until a real workload passes more than one region; the single-region path is strictly faster at
  one region and dispatches already overlap (no barrier between them).
- **Owned<T> generalization:** the OwnedList free-trait in graphics.hpp could move to the types layer for
  reuse; needs a decision on where a hand-written .hpp lives relative to generate_hpp.py ownership.
- **Per-type descriptor accounting on table create:** Vulkan's pool enforces per descriptor type at
  allocation while D3D12's CBV/SRV/UAV heap is flat, so a type-mismatched reservedDescriptors "works" on
  D3D12 and fails on Vulkan at table create. Generic per-type tracking would make both refuse identically
  at record time.
- **Nothing reads the .mtl an obj names.** `Obj_read` numbers materials by first use of `usemtl` and puts
  the index in the triangle word, and that is the whole of it: `mtllib` is skipped and the names are dropped,
  so a consumer can tell the runs apart and cannot tell what any of them is. What a renderer would actually
  shade with lives in the .mtl: `Kd`, `Ks`, `Ns`, `Ni`, `d`, `illum` and the `map_*` texture references. The
  gap is a second parser plus a list of named material records the indices point into, which is also what
  makes keeping the names worth anything. Textures can lag behind the scalars. The scalars alone are the
  difference between a consumer inventing a material and the file stating one.
- **A reader does not sort triangles into material runs.** A mesh with several materials therefore cannot go
  straight into a BLAS. One geometry per run is what `GeometryIndex()` resolves against, and a BLAS now takes
  a list of geometries each carrying its own flags, so the consuming half is in place. The producing half is
  not: triangles come out in file order, a run is contiguous only where the file happened to be written that
  way, and the material stays hidden in the per-triangle word. What is missing is a stable sort by material
  index with the index stream permuted to match, and a first/count per material that a consumer hands
  straight to the BLAS geometry list. It belongs in the reader, since it is the same work for every consumer
  and the cache-order pass below has to run after it. The ranges have nowhere to live in the flat form today,
  so the form grows a submesh table before the sort has anywhere to put its result.
- **The mesh readers still pay per record where they could pay per block.** The binary PLY path now decodes
  in place out of the cursor's window against a plan resolved once per element, and the sink stages records
  into a block rather than handing each one to the cursor. What is left is measured rather than assumed:
  on a 28M triangle mesh a read of positions and indices alone is 1.39 s, attributes add 0.35 s, and both of
  the expensive parts have moved OUT of the reader, since `MeshFlat_computeWords` and `MeshFlat_computeNormals`
  let a caller derive them afterwards (1.19 s and 1.23 s of reader time respectively, and 117 ms together on a
  3070). What remains inside is the parse itself.
  Ascii is untouched and cannot use any of this, since a text value has no width until it is parsed.
- **A device resource's upload source is a BUFFER, so every upload materializes on the host first.**
  `DeviceBuffer` and `DeviceTexture` both hold a `cpuData` Buffer, and a flush copies out of it into mapped
  memory. So the bytes exist twice on the host before they exist on the device, and a resource cannot be
  larger than what the host is willing to hold. Measured on a 533 MB mesh: the flush runs at 7.2 GB/s on a
  link that does 24, because what it is timing is a single threaded `Buffer_memcpy`, not a transfer.
- **oiDL compresses its data as one stream, so no entry can be read alone.** The spec compresses (and hashes)
  every entry together, and its own text marks chunking as a TODO; no compression is implemented at all yet.
  Wanted: each entry compressed on its own in fixed blocks (at most 256 KiB, which DirectStorage's GPU zstd
  shader is tuned for), a per block table of stored sizes and CRC32Cs of the uncompressed bytes, AES256-GCM
  per block with the tables as additional data, and an entry alignment option (up to 4 KiB, for unbuffered
  reads straight into a device buffer). Zstandard as the method, a new `EXXCompressionType` value: Brotli,
  which oiXX names, decodes slower on the CPU, and its GPU form (AMD's Brotli-G) is a separate format that
  DirectStorage doesn't decode. oiCA gains random access compressed files from this
  for free, its content being an oiDL, and oiRM (docs/file/oiRM.md, a draft) stores its payload as one.

  The fix is to make the SOURCE a stream rather than a buffer, and it needs no change to `OxStream` at all:
  `StreamFunc` is already `(stream, offset, length, Buffer dst)`, so a flush can read a dirty range straight
  out of the source into mapped memory, and `EStreamType_DisableSeek` already marks the sources that cannot
  serve a range. Dirty marking does not change either: `markDirty(offset, count)` keeps its meaning, its
  interval merge and its 256 byte rounding, and only what it pulls from changes.

  What that buys, in order:

  - **Nothing materializes.** A file backed source reads the range it needs into GPU visible memory and the
    resource never exists on the host. The same holds for an archive entry or an encryption stream, which
    then decompress or decrypt into mapped memory rather than into a buffer that is then copied.
  - **An update stops being a recreate.** Mark the range that changed and only those bytes are read and
    transferred. Today a not CPU backed resource only accepts a first frame whole resource mark, which is
    what forces a recreate.
  - **`CPUBacked` becomes one case of the general one**, a source that happens to be a MemoryStream, rather
    than a separate path through the same function.

  Three things it has to be honest about:

  - **The read moves onto the submit path.** Today the I/O has already happened by the time a flush runs; with
    a stream source it happens during it, so a slow source stalls where it used to stall at create. That makes
    an async or prefetching variant the follow up rather than an optional extra, and it is the reason to do
    the buffer case before the texture one.
  - **Textures keep their staging copy, until host image copy lands.** An optimally tiled image has a layout
    the driver owns, so a source cannot be read into it directly today; the stream fills the staging buffer
    and the copy does the tiling. `VK_EXT_host_image_copy`, core in Vulkan 1.4, is the feature that removes
    even that: `vkCopyMemoryToImageEXT` writes host memory into an optimally tiled image with the driver
    swizzling on the CPU, it reports whether doing so is actually a good idea on the device
    (`optimalDeviceAccess`) and which layouts it will take, and D3D12's `WriteToSubresource` is the UMA twin.
    Neither is wired in core3 yet. Wiring it makes the texture path symmetric with the buffer one and turns
    the tiling into CPU work, which is the next entry's problem rather than this one's.
  - **A compressed or encrypted source has its own block size**, so a dirty range has to round out to it the
    way it already rounds out to 256 bytes. That is a property the stream should report rather than something
    the graphics layer should guess, and `encryption_stream` already chunks.

  Readback is unaffected and still needs `CPUBacked`: a stream source describes the upload direction only.

- **A submit that reads its sources on the host has no way to use more than one core.** Once the source is a
  stream, a flush stops being a memcpy and becomes whatever the source costs: an encryption stream is a block
  cipher per chunk, a compressed entry is a decode, and a host image copy is a swizzle the driver runs on the
  CPU. All of it is per block and independent, and all of it currently happens on one thread inside submit.

  So submit should TAKE a `JobQueue *`, optional, and fan the pending ranges across it when the work is worth
  it. Passing it to the submit rather than holding it on the device is the right end for two reasons: the work
  begins and ends inside that call, so a borrowed queue needs no ownership and cannot outlive anything, and an
  engine that already runs a job system hands over the SAME one, so core3's threads interleave with its rather
  than competing with a second pool for the same cores. `JobQueue_push` and `JobQueue_wait` in
  types/container are already the whole API this needs.

  Four things it has to get right:

  - **The threshold is not bytes.** A MemoryStream flush is a memcpy and wants a high one; an encryption
    stream costs tens of times more per byte and wants a much lower one. So the STREAM reports a cost hint
    beside the block size the entry above already wants from it, and the rule is bytes times cost, which
    stops the graphics layer guessing about sources it does not understand.
  - **Splitting across pending ranges is not enough.** The common case is ONE range, a whole resource on its
    first frame, so a range has to split into block aligned pieces or the parallelism never applies to the
    upload that actually hurts.
  - **Concurrent reads have to be DECLARED, not assumed.** `StreamFunc` takes an explicit offset, so the
    interface is positional and an implementation can be safe; whether one is depends on whether it seeks
    before it reads. A stream without the flag is serialized against itself and still runs in parallel with
    other streams. Getting this wrong tears a read, and a torn read looks like data rather than like a crash.
  - **The join is before the command lists go.** Fan out, wait, then submit. That is a sync point where one
    already exists, so it costs nothing structurally.

- **The derived passes have no GPU twin in core3, by design, and no test proves the two agree.**
  `MeshFlat_computeNormals` and `MeshFlat_computeWords` are the reference: a device
  runs its own compute version of each, because a big mesh wants the parallel one and OxC3 gfx ships a shader
  only when the shader implements an OxC3 command. What is missing is the bridge that makes the pair
  trustworthy: a test fixture that takes a mesh, both results and reports where they differ, so an engine can
  check its shader against this without writing the comparison itself. Without one, a caller can only compare
  what the two passes RENDER to, which averages a per vertex disagreement away and is the weaker statement.

- **`MeshFlat` is resident where three of its four streams do not need to be.** A reader's output is streams
  throughout, and then the derive layer takes `Buffer`s, so a caller that wants `computeNormals` or
  `computeWords` has to materialize the whole mesh. That is not inherent. Of the four, only POSITIONS are
  random access, and only because a triangle names three arbitrary vertices; indices are read in order and the
  attribute and triangle outputs are written in order.

  Even the positions are seekable where the body is FIXED STRIDE, which a binary PLY's is and a text PLY's or
  an OBJ's is not, so the split is by source rather than by pass. `StreamFunc` already takes an explicit
  offset and `StreamCursor` already holds a window, so a seeking read of a position is a cursor read and not a
  new mechanism; what is missing is the header that reports the stride, which is the same prerequisite the
  range read below wants.

  So: the two sequential outputs become `StreamRef` like every other reader output, the indices become a
  cursor read, and the positions take a cursor whose window is large enough that a coherent index list hits it
  (which is what the cache-order pass below is for). A source that cannot seek materializes positions alone
  and says so, rather than the caller materializing all four. The win is that a 28M triangle mesh can have its
  normals and words derived without 670 MB of host residency, on the path where the device is not doing it.

- **Cache-order the flat mesh.** A pass over a reader's flat output, in types/mesh beside the readers, that
  reorders triangles for the post-transform reuse cache and then renumbers vertices in first-use order. The
  cache is a small FIFO on both vendors, AMD's the narrower, so the order is found by simulating one: Forsyth's
  linear-time scoring (a vertex scores high near the front of the simulated cache and high when few of its
  triangles remain, the three newest slots score flat so the greedy pick does not degenerate into a strip) or
  Tipsify; meshoptimizer's optimizeVertexCache followed by optimizeVertexFetch is the reference. A random order
  transforms two to three vertices per triangle, an ordered one about 0.65, and a vertex-bound pass
  follows that ratio. The order also decides how coherent per-triangle data is for coherent rays and
  how well AMD's BLAS builder pairs edge-sharing triangles. Sort into material runs first, stably, so a raster
  twin's one draw per run keeps its ranges. Needs the whole index list, so it is a pass after the read and not
  a read flag. Ships with a test that reports the simulated miss ratio before and after on a known mesh and has
  been seen to fail on an unordered input.

- **Multi thread command recording.** Scope recording is thread independent but encoding is not: the thread id is
  hardcoded to 0 and every list is encoded into one API command buffer per submit (`//TODO: Multi thread command
  recording` in dx_device.c / vk_device.c). Walk the scopes and their barriers first to resolve state, then encode
  the scopes whose dependencies are met as jobs (needs the dependency item above settled).

- **Shader requirements recorded rather than mapped, and Vulkan device extras** (agreed 11 Oct 2026).
  oiSH records what each binary needs as emitted: SPIR-V capabilities and extensions, DXIL feature flags and
  shader model. A table generated from vk.xml's enable rules gives what a device enabled, and pipeline creation
  refuses a binary that needs more, naming it. Unknown capabilities become checked instead of refused.
  Vulkan device creation takes extra extensions and a feature chain from the app, checked for support, duplicates
  and missing dependencies. A query publishes what OxC3 itself requests, for deduping now and device import later.
  The format gets variable length extension masks and optional tagged sections.

- **Cache the device's own pipelines.** The device builds its internal pipelines (the image copy shaders) while it is
  created, before `GraphicsDeviceRef_setPipelineCache` can hand it a cache, so they compile on every start. Wanted: a
  pipeline cache given at device creation that they load from. On D3D12 that also stops the device's table of
  pipeline sizes naming internal keys that an application's `ID3D12PipelineLibrary` may not hold.

- **`Error` holding an `ErrorSmall`.** With the stack trace beside an `ErrorSmall` member, `ErrorSmall_fromError` and
  `ErrorSmall_toError` become plain copies and the small half passes by value as it is. Every access to an error's
  fields changes with it, a change across most of the tree, so not soon.

- **A capture from a signal's context on macOS and iOS is the handler's trace.** Their frame pointer walk never reaches
  the interrupted pc. Walking from the context's pc, lr and fp (`arm_thread_state64_get_pc` and siblings, arm64e
  included) would start at the fault as elsewhere; needs a macOS run.

### Usability (review 2 Oct 2026, detail in `docs/proposals/gfx_usability_review.md`)

- **Dynamic graphics linking as the default**, static as an opt-in (performance, Android). Document which
  backends the static path carries per platform; CI keeps both link modes.
- **Integration papercuts:** a missing `//OxC3_graphics` virtual dependency fails only at runtime (make it a
  configure error or implicit); `find_program(OxC3)` is case sensitive; an editable / local path conan mode so
  local core3 edits reach consumers without a push.
- **C++ wrapper gaps:** missing wrappers (static/immutable samplers and the default bindless layout,
  `pullRegionStream`, `supports*Format`, pipeline serialization, `getPipelineExecutables`, AS from cache, shader
  targets, `GraphicsDeviceRef_findResourceByAddress`); weaker than C (`getFirstShaderEntry` without defines and
  uniforms, `createSwapchain` and `createDepthStencil` options, the 16 list / 16 swapchain cap on submit); a stale
  header comment listing wrapped things as unwrapped.
- **Accessors so applications stop reaching into internals:** `Device::submitId()` / `completedSubmitId()`,
  `Blas::bufferSize()` / `Tlas::bufferSize()`, a typed DeviceBuffer with `cpuData()` in pull callbacks, a
  skip-null option on `scope()`; and stop exposing `Handle::data()` publicly.
- **Hot reload:** reload changed pipelines from a package in the background and swap them at a frame boundary,
  old ones freed through refcounting; pairs with the disk pipeline cache.
- **Samples:** a `samples/` folder of small CI-built programs (clear, triangle, compute plus readback, BLAS/TLAS
  plus dispatchRays, headless render to file, bindful plus static sampler), each with its own CMake and conan
  integration, one per link mode at least; doc snippets pulled from them.

### Memory and resources

- **Placed and aliased (transient) resources; fixed block sizes** (`blockSizeCpu` / `blockSizeGpu` in device.c ~1130).
- **Textures: mips, cube and 3D.** texture.c refuses levels > 1 and non 2D, and caps at 16384. BC texture
  streaming depends on this.
- **Residency management.** `//TODO` in dx_command_list.c / vk_command_list.c; there is no MakeResident/Evict
  anywhere, while graphics_api.md promises a resource in flight is not evicted. Blocks do carry a residency
  priority now (SetResidencyPriority, VK_EXT_memory_priority), so the OS pages staging out first.
- **Allocator: empty blocks are freed at once** (device_allocator.c ~57-66). A resource created and freed per frame
  or per resize allocates and releases a whole block each time. Keep one spare block per memory type / heap kind,
  as VMA does, or free with hysteresis.
- **Allocator: the spinlock is held across vkAllocateMemory / vkMapMemory / CreateHeap**, which can take
  milliseconds, so every other allocating thread spins meanwhile. Create the block outside the lock and insert it
  under the lock (another thread may have made room meanwhile, so search again before inserting).
- **Allocator: linear sub-allocation.** AllocationBuffer is first fit over a sorted array: allocate scans,
  insert/erase memmove and free searches linearly, and the "take the whole range if the request is >= 75% of it"
  rule wastes up to 25%. Fine at hundreds of resources, not at the thousands a large scene brings. TLSF (what VMA
  and D3D12MA moved to) gives O(1) allocate and free with less fragmentation.
- **Upload batching.** One barrier + one copy (+ one flush on incoherent memory) per pending resource
  (vk_device_buffer.c ~560-640, textures likewise): merge per submit.
- **Read to read buffer transitions still emit barriers** (vk_device_buffer.c ~55); state is tracked per whole
  buffer, not per range.
- **TLAS scratch is per TLAS** (vk_tlas.c ~272-286): follow-up to a caller provided BLAS scratch.
- **Defrag, promotion and demotion of GFX memory** (GitHub #155).
- **Guard allocator: more structures protected.** Still open for `Buffer_protectDbg`: the loaded
  archives (`DLFile_free` wipes plaintext before freeing, so it unprotects first), a command list's `data`, `commandOps`
  and `transitions` after `end` (two page calls per list), the shader compile fan out's source text and the oiSB, oiPL,
  oiSP and oiSR parse results. A protected list that grows ends its protection silently; refusing the growth needs a protected
  flag in the block header.
- **Protected memory in release builds, on the CPU and the GPU.** The guard allocator's protection is a debug check and
  does nothing in a release build or on web. Key material wants memory protected in every build: its own pages between
  guard pages, locked in RAM so it never reaches the page file, left out of crash dumps where the OS allows it, wiped on
  free and readable only while in use. That helps only once a key has one home: `U32 encryptionKey[8]` is copied into
  the oiCA settings, `BCFile`, `DLFile` and `EncryptionStream`, and the keys derived from it sit elsewhere too. On the
  GPU, Vulkan's protected memory and queues and D3D12's protected resource sessions keep a resource out of reach of the
  CPU and of unprotected work: a resource flag and a capability bit on both backends.
- **Fewer allocations, a full investigation.** Many paths allocate and free per call where a modest stack buffer would
  do, or free a list or string only to build the same one again. Reserving on the stack where it isn't wasteful,
  reusing lists and strings across calls and bundling what is built and freed together into one allocation should make
  much of the code simpler to build on, and a bundled structure is protected by one call over its block instead of one
  per part. The catch is the output check: about 50 functions refuse an output that already holds memory ("result
  wasn't empty, might indicate memleak") by its pointer, so reuse needs them to check its length instead and keep the
  capacity they are handed.

### Locking, threads and robustness

- **One device wide SpinLock** guards submit, wait (fence waits included), create/free, markDirty and the registry.
  About 70 acquires spin with U64_MAX and no timeout. The lock order (command list, swapchain, pending resources
  under the device lock; markDirty takes buffer then device) is undocumented: document it and consider a blocking
  lock for long holds.
- **Submit orchestration is duplicated per backend** (~400 lines each in dx_device.c / vk_device.c, and
  getCommandAllocator diverges). Proposal: [proposals/submit_skeleton.md](proposals/submit_skeleton.md).
- **An idle JobQueue polls.** A worker with nothing to run sleeps `JobQueue_idleSleep` (100 us) and looks again, and
  `JobQueue_wait` waits the same way, so a queue kept past its burst wakes every worker about ten thousand times a
  second and a push waits up to 100 us for one to notice. Blocking needs a wait primitive the platform layer doesn't
  have yet (a futex on Linux, `WaitOnAddress` on Windows, `__ulock_wait` or a condition variable on Apple): idle
  workers wait on a counter `JobQueue_push` bumps and wakes, and the waiter on `pending` the same way.
- **D3D12 / Vulkan surface loss:** `VK_ERROR_OUT_OF_DATE_KHR` and monitor reconnects have no recreate logic
  (vulkan.c ~71 maps it to Error_invalidState; GitHub #167). Vulkan flicker when dragging a window on Windows (#168).
  #171: wwindow_manager.c ~123 still sets CS_HREDRAW | CS_VREDRAW.

### CPU instruction set features

- **F16: bulk conversions and F16 lanes.** Every ARMv8 converts F16 and F32 in bulk (`FCVTL`, `FCVTN`), as does x64
  with F16C (`ECPUFeatures_F16C`), yet `U32_packF16x2` and the mesh attribute packing convert one value at a time.
  F16 arithmetic lanes double the lanes of F32 for shading and BRDF work: NEON FP16 (FEAT_FP16, 8 lanes a register,
  ARMv8.2 and later, which current ARM64 laptop CPUs have, `ECPUFeatures_F16Arith`) and AVX-512 FP16 (32 lanes, on few
  x64 CPUs so far), tested within a tolerance of the F32 twin. Lane types:
  [proposals/lane_kernels.md](proposals/lane_kernels.md) section 3.
- **Int8 dot products.** ARM DotProd (FEAT_DotProd, ARMv8.2: `SDOT` / `UDOT` sum four int8 products into each int32
  lane) and x64 VNNI. `ECPUFeatures_Int8Dot` names them and ARM detects DotProd, but nothing uses it. For
  the snorm8 and I8 delta forms in [proposals/lane_kernels.md](proposals/lane_kernels.md) (compressed triangle
  blocks, octahedral normals) and quantized data generally.
- **SHA-256 optimization pass.** AES-GCM is already tuned (`buffer_encrypt_x8.c`, `buffer_encrypt_avx512.c`) and
  SHA-256 is not: on an ARM64 laptop CPU in Release it hashes about 400 MB/s, where AES-256-GCM runs at 5.2 GB/s
  (`OxC3 profile sha256`, gcc). An MSVC build hashes about 170 MB/s, under half that: check whether whole program
  optimization leaves helpers as calls in the round loop. Both SIMD paths share `buffer_simd_sha.inc.h`, ported from
  x86 SHA-NI code that keeps the state as ABEF / CDGH, so `neon_buffer_hash.c` rebuilds ARM's ABCD / EFGH from it and
  splits it back around every four rounds, on the dependency chain the rounds already serialize on. ARM wants its own
  round loop in its native layout. On x64 the SHA-NI path is in its native layout and needs measuring on real hardware,
  and CPUs without SHA-NI take the scalar fallback, where a vector message schedule would help.

### Tracked upstream, not yet local (Oxsomi/core3)

- #129 printf in shaders. #165 device thermals and clock speeds (NVAPI) so benches can be interpreted. #146 DXIL PDB
  output (compiler_dxil.cpp ~695 only strips DXC_PART_PDB). #172 compile time error levels.
- Stale issue candidates for the owner to close: #4, #11, #17, #18, #37, #40, #113, #115,
  #116, #124, #128, #88, #90.

## Test and CI state

- **Coverage groups A-D are done** (shader execution, formats, capability execution, config variants) and
  the suite is validation-clean on VK + D3D12; per-device teardown asserts zero validation errors AND
  warnings, so regressions fail the suite itself.
- **VK validation layers on CI: run nightly** by the Linux x64 lavapipe validation job, pinned near the header version
  the conanfile pins; the workflow comment says to bump both together, and that policy is what makes a
  specVersion gate for the newest pNext feature structs unnecessary (a layer can only warn "validation is
  undefined" for structs it predates when it is allowed to lag the headers).
- **Hardware rig (planned):** 7 NVIDIA (one per generation, Maxwell through Blackwell), 3 AMD, 1 Intel Pro,
  dual boot Linux/Windows. The all-adapter loop already runs every enumerated device, so the suite is
  rig-ready; per-format and per-capability modules benefit most.
- **Adding a test file needs a CMake reconfigure**: test/interface globs *.c(pp), so a new file without
  reconfiguring fails the link on missing symbols.

## Testing

- **Parser corpus / fuzzing** beyond oiCA/oiDL/oiSH/DDS: PLY, OBJ, WAV, oiSP (sp_file.c, 1922 lines), oiPL, oiBC.
  oiSP and oiPL have a single thin test file each.
- **Sanitizers and analysis:** a ThreadSanitizer job (JobQueue, SpinLock, atomics, the graphics locking contracts),
  a coverage report, static analysis (clang-tidy / MSVC /analyze). LeakSanitizer is off (detect_leaks=0), so paths
  that bypass Platform_instance->alloc (process/argv code in uprocess.c ~54,108, wplatform.c ~221) are unchecked.
- **Header cost per platform.** The nightly preprocesses each public header alone with every leg's flags and keeps its
  lines and the system headers it reaches against a committed baseline per platform. A header that grows past a
  threshold, reaches a new system header or costs far more on one platform than the others (a platform SDK header
  leaking into a public one) warns, and a baseline updated in the same change is the override. A textual pass over the
  include graph is cheap enough to run on every build.
- **Graphics tests missing:** VRS, dispatchMesh on either backend. Multi queue is only lightly covered, and a real
  Vulkan device loss is never provoked (the loss report is tested against a D3D12 removal, a Vulkan loss simulated at
  the backend's result check and injected data, so what a driver answers through `VK_EXT_device_fault` never runs). The
  MoltenVK pass rate has never been measured.
- **Unit tests for the command recorder / validator** (API independent, so testable without a device).
- **Integrity:** oiSH/oiSB use CRC32C (corruption, not tampering) and have no encryption. State the trust boundary:
  a shader loaded from disk is unauthenticated unless it sits inside an encrypted oiCA.

## Documentation TODO

- **graphics_api.md drift and structure** (`docs/proposals/gfx_usability_review.md` §6): about 20 signature errors in examples (device create,
  startScope, TLAS, names by value, getFirstShaderEntry, startRenderExt, PipelineRaytracingInfo /
  PipelineGraphicsInfo / PipelineStage fields, flag names); stale claims (MSL/WGSL, compile.bat, include paths,
  "resources require bindless", buffering, Unconditional dependencies, the sampler array); placeholder examples.
  Split into a C++-first user guide and a maintainer reference, and generate function listings from the headers.
  Missing topics: graphics.hpp, the HLSL side, scope rules and why reads and writes split, the readback
  lifecycle, a full frame loop, virtual windows, CMake/conan integration, a device lost guide.

Outlines only; each becomes a section in graphics_api.md (or its own page).

- **Scopes and barriers:** transitions and what a scope may contain; dependencies (they do not synchronize yet, see
  Open issues); predicate scopes; BLAS and TLAS builds needing separate scopes; how breadcrumb ids relate to scope ids.
- **Adding a backend feature end to end:** the EGraphicsFeatures bit; capability derivation and spec minimums; the
  Ext/Impl pairs; the graphics.hpp wrapper; registering the interface test.
- **Memory model:** blocks and the 2000 block limit; dedicated vs shared; staging; mappedMemoryExt; the memory
  budget API; the freed resource ring.
- **Thread safety:** a table of which calls are thread safe (to be written, from the locking item above).

## Debugging lore (expensive lessons, do not relearn)

- **Nondeterministic-across-identical-runs graphics bugs: suspect indeterminate padding or uninitialized
  overlap before drivers or layers.** The 2026-08 flake/hang was tail padding after `UnifiedTexture base`
  (alignas(64) SpinLock) being scribbled by compound-literal copies; the fix pattern is an explicit pad
  member plus `static_assert(sizeof(T) == offsetof(T, base) + sizeof(UnifiedTexture))`, already present in
  device_texture.h and swapchain.h. Any future wrapper embedding UnifiedTexture needs the same assert.
- **Build skew after graphics header changes is real:** the generic lib is statically linked into the exe
  AND each backend DLL, so an incremental build after changing a shared graphics struct can mix layouts and
  produce a deterministic bogus crash. Clean-build OxC3_graphics + both backends + the test before trusting
  such a crash.
- **clang-cl ASan can fail to start at all on a new Windows build, and it surfaces as a build error.** On
  Windows 11 26200 every ASan instrumented binary segfaults before main, printing
  `interception_win: unhandled instruction at <addr>: 44 0f b6 1a 4c 8b d2 48` first: the runtime cannot
  decode the prologue of a system function it wants to hook, gives up, and faults. What is seen first is
  not that, it is `MSB8066 ... exited with code -1073741819` on the packaging rules, because those run a
  freshly built host tool as part of the build. Confirm in one command rather than reading the build log:
  run any instrumented test binary with no arguments, and if it faults too, nothing in the tree is
  implicated. The `windows_hook_rtl_allocators=0` and `windows_hook_legacy_allocators=0` ASAN_OPTIONS do
  not help. A newer LLVM is the fix; meanwhile clang-cl without `-asan` still gives the compiler coverage
  that is the reason to run it on Windows, and the sanitizer legs are Linux's anyway. Where nothing sanitizes
  (Windows ARM64), `OXC3_GUARD_ALLOC=1` in a debug build faults overruns and use after free at the access.
- **A work item the scope system does not see gets no barrier, and a forgiving driver hides it.** Acceleration structure
  builds, compaction copies and the compacted size query left their buffers' tracked barrier state alone, so the
  next barrier went out with no source stage (D3D12 SyncBefore NONE, debug layer error 1417; Vulkan srcStage 0)
  and waited for nothing. Some drivers serialize acceleration structure work anyway, so nothing showed there; on one
  Windows Vulkan driver a TLAS refit raced the compaction copy and traversal later read through garbage: a GPU
  page fault at an address in nothing OxC3 allocated, about one run in three, only with compaction on. What found
  it: `VK_EXT_device_fault` saying fault rather than timeout, breadcrumbs putting it in the frame after
  compaction, and turning compaction off isolating it in one run. Lesson: a fault "in driver memory" that only one
  vendor shows is a missing barrier until proven otherwise, and every command that touches a resource outside a
  scope's declared transitions needs one (see the command scope items above).
- **A lost device makes GPU-AV report nonsense, and the nonsense looks like the bug.** An unaligned shader
  binding table (the SBT base was not aligned to shaderGroupBaseAlignment) lost the device mid-suite on
  one driver. What the log showed was not that: it was GPU-AV claiming `(set = 1, binding = 4) Descriptor index
  0 is uninitialized` for `_rwBuffer`, bindless dispatches reading back wrong values, and thirty-odd
  unrelated modules failing on submit afterwards. Turning the layer off made the suite pass, which reads as
  "the layer is at fault" and is exactly the wrong conclusion: it only removed the instrumentation that made
  the misalignment fatal. Suspect a real fault before the layer whenever a device is lost, and confirm a
  layer verdict by fixing the fault rather than by silencing the layer.
- **The D3D12 info-queue drain prints stored messages late** (at the next failure), so message position in
  a log can lie about when the message occurred. Win11's live callback does not have this problem.
- **A fail-fast (stack cookie, heap corruption, debug-layer break with no debugger) kills the process
  before sigFunc, the test summary or the sanitizers see anything.** cdb catches these:
  `cdb -g -G -o -c ".lines; sxd av; g; k 40; q" <exe>` (skip ASan's benign first-chance AV during init).
- **Silent CPU/GPU readback races look like driver behavior.** Distinguish them structurally: make
  impossible values hard errors instead of folding them into a legitimate neighboring case. Worked example:
  a compacted size readback of 0 is never a conformant driver answer (declining to compact returns the
  original size 1:1), so both backends hard-error on it; if that ever fires, the command buffer ordering
  and both completion gate legs are already audited clean.
- **A DXC object that misbehaves only on its SECOND use in a process is an allocator mismatch, and an ASan
  build cannot see it.** DXC overrides global operator new/delete to route through a thread-local IMalloc, so
  every entry point that allocates must open with `DxcThreadMalloc TM(m_pMalloc)`. The reflector's `FromBlob`
  did not, so the reflection object and all its tables were allocated against whichever allocator the calling
  thread happened to carry and freed against another; symptoms were `DLFile_addEntryString: not a valid string`
  and a fault reading a `std::string` through an index `Deserialize` had provably validated. The trap:
  packages/dxc sets `DXC_DISABLE_ALLOCATOR_OVERRIDES` when enableASAN, so ASan turns the broken mechanism OFF
  and comes back clean. A clean ASan run next to an MSVC-Release crash is evidence FOR this bug, not against
  it. Fixed in the fork @044649868 (dxc/2026.08.23). Third instance of this class after 5fed79f4 and the
  DxcCreateInstance2 custom-IMalloc attempt.
- **Wiping conan packages leaves .dep_hashes.json lying, and the error names the wrong culprit.**
  build_common's conanCreateIfChanged skips a package whose hash is unchanged, so after a manual cache clean
  you get `ERROR: Package 'X/version' not resolved` together with `-- Skipping packages/X, unchanged` in the
  same log. Delete that package's entries from .dep_hashes.json (or the whole file after a full clean) rather
  than reaching for --force_deps, which rebuilds everything including DXC.
- **oiSH extension bits are append-only and Count-sized tables live in sh_binaries.c**: adding a bit means
  bumping ESHExtension_Count and BOTH the names and defines tables, in bit order; a merge that lands two
  new bits needs them renumbered sequentially (this collided once already: SubgroupQuad and DynamicSamplers
  both claimed bit 26, and both sides wrote Count = 27, which auto-merged silently wrong).
- **Deleting an ESHExtension bit silently re-points anything that mirrored the bit VALUE.** Addition
  collides loudly (previous point); removal does not. RayMotionBlur was deleted and Barycentrics took bit
  11, so spirv2isa, which mirrored ESHExtension values into its own gate, began rejecting every
  barycentrics shader as "ray motion blur is not supported"; nothing failed to build and every test stayed
  green, because a mirrored constant cannot notice that it went stale. Consumers outside this repo now own
  their vocabulary (mesa/src/spirv2isa_features.h) and we translate into it, naming each ESHExtension_* in
  the translation so a deletion is a compile error there, with a Count static_assert beside it so an
  addition is one too.
- **Do not gate a feature you have not observed to fail.** Marking a spirv2isa feature unsupported off a
  single crashing shader was wrong three times running: bindless, ray-tri-position and descriptor-heap all
  compiled fine once the gate was bypassed, and 6 of the 7 bindless shaders had been passing the whole
  time. A gate is a claim about the backend, so check it with the gate off before adding it, and re-check
  the existing ones whenever a stage or lowering lands, because wiring the Intel RT stages made two
  verdicts stale the moment they started working.
- **The same read appearing in three places will diverge, and the odd one out fails quietly.** Reading an
  oiCA entry has to handle both shapes an archive holds data in, loaded buffer or still stream-backed.
  file_util.c and convert_oiCA.c each grew their own correct copy; inspect_data.c grew neither and just
  called CAFile_getDataConst, ignoring the isValid it wrote into, so `file data -entry N -output` wrote a
  0-byte file and exited 0 for any stream-backed entry (found on a 1.25 MB oiSH; every smaller
  entry in the same archive extracted fine). Now one CLI_openArchiveEntry in cli.h, used by all of them,
  handing back a stream for both shapes rather than a materialized copy.

- **A RefPtr stores a POINTER to its RefPtrType, so a type made as a local dies before the object does.**
  `MemoryStream_makeType`/`FileStream_makeType`/`FileHandle_makeType` return a RefPtrType BY VALUE and
  RefPtr_create stores `&` it, so the type has to outlive every RefPtr built from it. A helper that builds
  the type on its stack and RETURNS the stream leaves `ptr->refPtrType` dangling, and the fault lands in
  RefPtr_dec on a later, innocent looking line rather than anywhere near the helper. This is why
  File_openStream takes fileHandleType and streamType as parameters instead of making them itself: any
  function that hands a RefPtr back to its caller has to take the type from the caller too. Making the type
  locally is only correct when the RefPtr is also released before that function returns.
  Release tolerated the dangling read and passed the whole CLI suite; the Debug build faulted immediately,
  which is the difference between the two worth remembering before calling a lifetime change verified.

- **Wrapping a long string inside an array initializer is a clang -Werror, and MSVC never says a word.**
  `-Wstring-concatenation` reads two adjacent string literals in a brace initializer as a probably missing
  comma. The rule is indentation, confirmed against clang 16: it fires when the continuation line is
  indented DEEPER than the element it belongs to, and stays quiet when the continuation sits at the same
  indent as the element (which is why the multi-line HLSL sources in test_shader_compiler_driver.c are
  fine). Wrap the element in parentheses to say the concatenation is deliberate, which is also what the
  compiler's own note suggests. Splitting a string to satisfy the 128 column limit is what walks into this,
  so it only shows up on the clang leg of CI, long after the MSVC build looked clean.
- **Re-signalling a D3D12 fence value that already completed makes every wait on it pass at once.** A submit split by a
  flush signalled the flush's value again at its end, so waits ran ahead of the last chunk and some drivers lost data.

## Upstream / external

- **DescriptorHeap doesn't compile to SPIR-V until DXC strides the heap array.** With
  `-fspv-use-descriptor-heap`, DXC accesses the heap through a runtime array of descriptors that has neither
  ArrayStride nor ArrayStrideIdEXT, and SPIRV-Tools refuses that since its explicit layout validation
  (KhronosGroup/SPIRV-Tools#6792). Older pins emitted the same SPIR-V; their validator just didn't check it.
  Upstream tracks it as microsoft/DirectXShaderCompiler#8740, with the codegen rewrite in the open #8517 series.
  Until that lands, DescriptorHeap is in ESHExtension_NoSpirvCompile. Re-enabling it means removing it there and
  restoring the SPIR-V cases of the descriptor heap block in test_shader_compiler_features_bindless.c (in git history). One
  of them is that an unused heap stays active on SPIR-V, because heap mode declares the capability regardless.
- **amdgpu-dis is redundant: amdllpc disassembles itself.** `--filetype=asm --show-encoding` emits the ISA as
  text with per instruction encodings, from which the addresses and code size are derivable, so the ELF plus
  second tool are unnecessary for what OxC3 needs. Both are LLVM with the AMDGPU backend, vendored in the RGA
  tree from separate directories (external/vulkan_offline and external/lc).
- **The LLPC repository is archived (2025-09-15), so building amdllpc from source is not a practical route
  for us.** Its own docs build it as part of AMDVLK (`repo init -m build_with_tools.xml`, then llpc + xgl +
  pal + an LLVM fork + glslang + SPIRV-Tools) and say it "pretty much has the same requirements as an LLVM
  build"; macOS is never mentioned. The shipped binary is 114 MB and accepts the gfx11xx/gfx12xx targets,
  which is narrower than the range the offline corpus wants to cover. RGA is where we obtain it, which is why
  packages/radeon_gpu_analyzer exists at all even though none of RGA itself is built or shipped.
- **A portable (macOS/Android/wasm) AMD ISA path needs two halves, and the disassembler half is the one that
  cannot be avoided.** Compile is SPIR-V -> machine code, print is machine code -> text. ACO (Mesa, MIT,
  actively maintained, GFX6-GFX12) is the only viable portable compiler half, but it ships no disassembler:
  aco_print_asm.cpp either calls LLVM's `LLVMDisasmInstruction` under AMD_LLVM_AVAILABLE or shells out to
  clrxdisasm, and CLRX stops at GCN/Vega so it cannot do gfx11/gfx12. So ISA text always needs LLVM's AMDGPU
  MC disassembler (~20 MB, builds fine on macOS/Android) whichever compiler produced the code. The two halves
  are one project: the disassembler alone disassembles nothing, and today's src/amd/spirv2isa folds into RADV
  and pulls libdrm_amdgpu, LLVM and Vulkan WSI, so carving ACO free is real work rather than packaging.
- **F16 below the F32 rate on D3D12 can be the driver, not the kernel.** DXC emits a `half2` multiply add as
  scalar `half` FMad in DXIL. A D3D12 driver that doesn't pair scalar halves runs them below the F32 rate
  (0.4x measured), while the same GPU's Vulkan driver pairs scalar halves itself and reaches 2x.
  `dot2add(half2, half2, float)` still reaches the packed path through D3D12, and a standalone D3D12 harness
  rules out OxC3's runner.
- **ARMv8.1 LSE atomics lose to the default build's exclusive load and store loops; do not measure them again.**
  `OxC3 profile atomics` on an 8 core ARM64 laptop CPU (Release, MSVC and clang-cl agree): uncontended, LSE (`LDADD`,
  `CAS`, `SWP`) runs 99 million operations a second per thread against 119, about 16% slower. With 8 threads on one
  counter it is faster only for `add` and `store` (28 against 18) and slightly for the bit operations (21 against 18),
  while a `cmpStore` retry loop is 2 to 3 times slower (4 against 11 to 16); at 2 and 4 threads they overlap. ARM builds
  stay at ARMv8.0 with no LSE baseline and no outline atomics, and the CPU features carry no LSE bit.
