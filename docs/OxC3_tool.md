# OxC3 tool

The OxC3 tool is intended to handle all operations required for Oxsomi core3. This includes:

- Calculating hashes.
- Generating random numbers or keys.
- Conversions between file formats.
- Packaging a project.
- Compiling shaders.
- Viewing device-specific shader assembly (AMD ISA via RGA).
- Showing CPU, GPU and audio device info.
- Inspecting a file (printing the header and other important information).
- Encryption.
- Compression *(planned, not supported yet; data is currently always stored uncompressed)*.

And might include more functionality in the future.

To get info about a certain category or operation you can type `-? or ?` or any unrecognized command after it. Example; `OxC3 ?` will show all categories. `OxC3 file ?` will show all file operations. `OxC3 file to ?` will show either all formats (if the operation supports formats) or all supported flags/arguments. If the operation supports formats then `OxC3 file to -format <format> ?` could be used.

## Calculating hashes

A hash can be calculated as following:

`OxC3 hash file -format SHA256 -input myDialog.txt`

Where the format can either be `CRC32C`, `MD5`, `FNV1A64` or `SHA256`.

A hash from a string can be calculated like so:

`OxC3 hash string -format CRC32C -input "This is my input string"`

## Random

Random number generation is handy for multiple things. CSPRNG (cryptographically secure PRNG) is chosen by default. To generate multiple entries; use `-count <count>`. To output to a file use `-output <file>`.

`OxC3 rand key`

Generates a CSPRNG key that can be used for AES256 encryption. You can use `-length <lengthInBytes>` to customize byte count; defaulted to 32.

`OxC3 rand char`

Generates random chars; 32 by default. `-length <charCount>` can be used to customize length. The included characters by default are viable ASCII characters (<0x20, 0x7F>). In the future --utf8 will be an option, but not for now (**TODO**:). `-chars <chars>` can be used to pick between characters; ex. `-chars 0123456789` will create a random number. This also allows picking the same character multiple times (e.g. -chars 011 will have 2x more chance to pick 1 instead of 0). Some helpful flags: --alpha (A-Za-z), --numbers (0-9), --alphanumeric (0-9A-Za-z), --lowercase (a-z), --uppercase (A-Z), --symbols (everything excluding alphanumeric that's ASCII). If either of these flags are specified, it'll not use the valid ascii range but rather combine it (so -chars ABC --numbers would be ABC0123456789). E.g. --uppercase --numbers can be used to generate 0-9A-Z. If for example --alphanumeric --alpha is used, it will cancel out.

`OxC3 rand num`

Is just shorthand for `OxC3 rand char -chars <numberKeyset>`. If --hex is used, it'll use 0-9A-F, if --nyto is used it'll use 0-9a-zA-Z_$, if --oct is used it'll use 0-7, if --bin is used it'll use 0-1. Decimal is the default (0-9). `-length <charCount>` can be used to set a limit by character count and `-bits <bitCount>` can be used to limit how many bits the number can have (for decimal output this can only be used with 64-bit numbers and below).

`OxC3 rand data -length 16 -output myFile.bin`

Allows to output random bytes to the binary. Alias to `OxC3 rand key` but to a binary file. -length can be used to tweak number of bytes. -count will added multiple generations appended in the same file. Without -output it will output a hexdump.

## File

`OxC3 file` is the category that is used to convert between file formats. The keywords `from` and `to` can be used to convert between native and non native files. For example:

`OxC3 file to -format oiDL -input myDialog.txt -output myDialog.oiDL --ascii`

Will convert the enter separated string in myDialog into a DL file (where each entry is a separate string). This can also combine multiple files into one DL file:

`OxC3 file to -format oiDL -input myFolder -output myFolder.oiDL`

This will package all files from myFolder into a nameless archive file. These files can be accessed by file id.

To unpackage this (losing the file names of course):

`OxC3 file from -format oiDL -input myFolder.oiDL -output myFolder`

### Convert (images)

`OxC3 file convert -input render.hdr -output render.bmp -tonemap agx -exposure -1` converts between `.hdr`, `.bmp` and `.dds`, each picked by its extension. A DDS is read and written uncompressed: RGBA32f, RGBA8 or BGRA8, the first mip of the first layer; block compressed formats are refused rather than decoded.

An image is linear RGBA32f (HDR, a float DDS) or sRGB encoded 8 bit (BMP, an 8 bit DDS). Converting linear to 8 bit applies an exposure and then `-tonemap`, the display transform. The exposure is, in order:

- `-exposure <stops>`, absolute (`-1` halves the image).
- A `.hdr`'s `EXPOSURE=` header. In Radiance it records a multiplier already applied to the samples, so a file carrying one is shown as stored: that is how a renderer that metered its own image hands the exposure over. Converting to `.hdr` keeps the header.
- Otherwise automatic: the log average luminance lands on mid grey (0.18), so a capture displays sensibly at whatever scale it was stored, and the chosen stops are printed. Metering on pixels alone can't tell a white room from a brightly lit grey one, so treat it as a preview; a renderer knows the light and can do better.

- `neutral` (the default): Khronos PBR Neutral. Base colors below its compression start are left where they were authored, so a material reads as it was made.
- `agx`: AgX's base look. Brights desaturate toward white without their hue skewing.
- `aces`: Stephen Hill's fit of the ACES film look. Filmic contrast, with hue shifts in saturated brights.
- `reinhard`: `x / (1 + x)` per channel. Never clips, and flattens contrast.
- `none`: a clamp, for images already in range.

Converting 8 bit to linear decodes sRGB. A DDS keeps the form it was read in, float as float and 8 bit as 8 bit. The curves are `types/math/tonemap.h`, with HLSL twins in `@tonemap.hlsli`.

### Common arguments

The following flags are commonly used in any format:

- `--sha256`: Includes 256-bit hashes instead of 32-bit ones into file if applicable.
  - If a file is encrypted (or, in the future, compressed), a hash is used to detect if it hasn't been corrupted or tampered with. A CRC32 (if this option is turned off) is insufficient if dealing with smart intermediates instead of decryption errors. 256-bit hash is sufficient at minimizing this risk (possible issue with quantum computers in the future).
- `--uncompressed`: Store the data uncompressed (currently the default, and always applied).
  - Compression is a work in progress and isn't supported yet, so the native formats always store data uncompressed for now (readers reject compressed files).
- `--not-recursive`: If folder is selected, blocks recursive file searching. Can be handy if only the direct directory should be included.
- `--verbose`: Print full information to the console. Used by `file data`, `shader entrypoints`, `graphics devices` and `devices gpu`.
- `--measure`: Used by `devices gpu` to also measure each device's speed briefly.
- `--includes`: Display includes. Used by `file data` to request the include list of an oiSH.
- `--aes-stdin`: Read the 32-byte AES key (hex) from one line of stdin instead of a plaintext argument.

The following parameters are commonly used in any format:

- `-format <fileFormat>`: File format
  - Specifies the file format that has to be converted from / to. It doesn't detect this from file because this allows you to supply .bin files or other custom extensions.
- `-input <inputPath>`: Input file/folder (relative)
  - Specifies the input path. This is relative to the current working directory. You can provide an absolute path, but this will have to be located inside the current working directory. Otherwise you'll get an unauthorized error. Depending on the format, this can be either a file or a folder. Which will have to be one of the supported types. This format is detected based on the magic number or file extension (if magic number isn't applicable).
- `-input2 <inputPath>`: Second input; useful when only two input arguments are needed.
- `-output <outputPath`>: Output file/folder (relative)
  - See -input.
- `-aes <key>`: Encryption key (32-byte hex)
  - A key should be generated using a good key generator. This key could for example be specified as: `0x00000000 00000000 00000000 00000000 00000000 00000000 00000000 00000000` in hex (64 characters). Can include spaces or tabs, as long as after that it's a valid hex number.
  - Passing the key on the command line leaks it into shell history, `ps` / `/proc/<pid>/cmdline` and CI logs, so prefer `-aes-file` or `--aes-stdin` for anything sensitive.
- `-aes-file <path>`: Read the 32-byte AES key from a file instead of a plaintext argument. The file may hold the same hex form as `-aes` (64/66 characters, optional `0x`), or a raw 32-byte binary key (detected by a file length of exactly 32 bytes).
  - `-aes`, `-aes-file` and `--aes-stdin` are mutually exclusive; supply exactly one wherever a key is needed (`file encr`/`decr`, `file gmac`, `file data`, `file to`/`from` oiCA/oiDL, `combine`, `package`, and the `file` operations on an encrypted archive).
- `-oiCA <archive>`: Operate inside the given oiCA archive instead of the working directory.
  - Used by `file list`/`tree`/`stat`/`count`/`copy`/`del`, so several file utilities can browse or modify entries inside an oiCA (encrypted archives also need the key).
- `-type <type>`: Numeric type (e.g. a float format: F8, F16, F32, F64, BF16, TF19, PXR24, FP24).

### oiDL format

Since a DL (Data List) file can include either binary files or strings, you'll have to specify what.

- `--ascii`: Indicates the input files should be threated as ascii. If a file; splits by enter, otherwise 1 entry/file.
- `--utf8`: Indicates the input files should be threated as UTF8. If a file; splits by enter, otherwise 1 entry/file.
- `-split <string>`: If the input is a string, allows you to split the file by a different string than an endline character / string.

If these are absent; it'll use binary format by default. When either ascii or utf8 is used, file(s) should be encoded using the proper format that is requested. If only one file is used, multiple strings will be created by splitting by the newline character(s) or the split string if overriden. Recombining an ascii oiDL will resolve to a .txt if split is available or the final destination ends with .txt.

*Example usage:*

`OxC3 file to -format oiDL -input myDialog0.txt -output myDialog.oiDL --ascii`

`OxC3 file from -format oiDL -output myDialog1.txt -input myDialog.oiDL --ascii`

### oiCA format

A CA (Compressed Archive) file can include either no, partial or full timestamps, you'll have to specify if you want that:

- `--full-date`: Includes full file timestamp (Ns).
  - Creates a full 64-bit timestamp in nanoseconds of the file (in the resolution that the underlying filesystem supports).
- `--date`: Includes MS-DOS timestamp (YYYY-MM-dd HH-mm-ss (each two seconds)).
  - Creates a 2x 16-bit (32-bit) timestamp with 2s accuracy. This is nice for optimization, but keep in mind that the resolution is limited. This date will run out in 2107 and can only support 1980 and up. Full 64-bit has up to nanosecond precision and can support 1970-2553.

These are left out by default, because often, file timestamps aren't very important when dealing with things like packaging for apps. The option is still left there for specific use cases.

*Example usage:*

`OxC3 file to -format oiCA -input myFolder -output myFolder.oiCA --full-date`

### oiSH format

An oiSH (Oxsomi SHader) file holds compiled shader binaries by entrypoint and metadata. oiSH files come from the shader compiler (see `shader compile` / `compile shaders`); `file to` / `file from` don't convert them. The file operations that do accept one are `combine` and `split` below, plus the inspection ones (`file header`, `file data`).

### Combine

`OxC3 file combine -format oiSH -input a.oiSH -input2 b.oiSH -output c.oiSH` can be used to combine two oiXX files into one if supported.

This is only supported if it can logically be merged:

- For oiSH, this means that it has to be compiled from the same source(s), so matching relative includes should have the same hash, the source hash needs to be the same and the compiler settings. This allows combining two lean files into a single one.
- **TODO**: For oiCA, this would mean combining two archives into one. This can only succeed if the two have similar settings and if the archive files don't overlap (archiveA/a.txt and archiveB/a.txt would conflict, unless the crc is the same).
- **TODO**: For oiDL, this simply means the second entries are appended to the other, provided the two oiDL settings are the same (UTF8, ascii, data).

### Split

`OxC3 file split -format oiSH -input c.oiSH -output c` is the opposite of combine: it takes one oiSH apart into one file per binary type. `-output` names the pair rather than a single file, so the example above writes `c.spv.oiSH` and `c.dxil.oiSH`; a trailing `.oiSH` is dropped first, and the names match what `shader compile --split` produces. `-compile-output spv` (or `dxil`, `all`, or a list such as `spv,dxil`) restricts which halves are written. Without it, every type the file actually carries is written, so splitting an oiSH that only ever compiled to SPIRV (an `AtomicF32` shader, for example) writes the one half it has instead of failing; naming a type the file doesn't carry is an error.

Only oiSH is supported, since it is the only oiXX format whose contents are per binary type.

A split is not a lossless inverse of a combine. Binaries without code for the requested type are dropped, entrypoints left pointing at nothing go with them (which is how a `[[oxc::binary()]]` annotation naming only the other type disappears), and so do registers the other type had on its own. Everything that survives is carried over as it was found, including the reflection that was only gained by merging the two, so both halves keep agreeing with eachother. See "Quirks between DXIL and SPIRV" in [oiSH.md](file/oiSH.md) for what that means per register.

A reflection-only oiSH (from `shader reflect`) can be split too, but only per register. Which backend a binary was for is recorded as which of its buffers carry code, and stripping a file to reflection takes that with it, so every binary and entrypoint is kept and both halves are always written. The registers still know which backend bound them, so each half is the reflection that backend would have had on its own.

### File utilities

Several lightweight, format-less file operations are available directly. They act on the working directory by default, and many of them can also operate inside an oiCA archive via `-oiCA` (see the parameter list above; encrypted archives need the key):

- `OxC3 file list -input <dir>`: List the entries of a directory (defaults to the working directory).
- `OxC3 file tree -input <dir>`: List the entries of a directory recursively (defaults to the working directory).
- `OxC3 file stat -input <path>`: Show type, size, access and modified time of a file or folder.
- `OxC3 file count -input <dir>`: Count the files and folders under a path (defaults to the working directory). Use `--not-recursive` to count only the direct directory.
- `OxC3 file copy -input <src> -output <dst>`: Copy a file to a new location.
- `OxC3 file move -input <src> -output <dir>`: Move a file into a destination directory.
- `OxC3 file del -input <path>`: Delete a file or folder (recursive for folders).
- `OxC3 file mkdir -input <dir>`: Create a folder (creating parent folders as needed).
- `OxC3 file touch -input <file>`: Create an empty file.
- `OxC3 file cmp -input <a> -input2 <b>`: Byte-compare two files and report the first difference.
- `OxC3 file diff -input <a> -input2 <b>`: Structurally compare two archives (oiCA or oiDL): added / removed / modified entries.
- `OxC3 file wipe -input <file>`: Overwrite a file's contents with zeros.
- `OxC3 file hexdump -input <file>`: Print a hex + ASCII dump of a file or region (`-start` / `-length` select the region).

## Packaging a project

`OxC3 package -input myFolder -output myFolder.oiCA` is used to package a folder into Oxsomi formats. This means that it will standardize all files it detects and converts them to our standard file. For example a .fbx file could be automatically converted to a scene and/or model file, a texture could be converted to a standardized image file, etc. This is basically a baking process to ensure all shaders, textures, models and other resources are the correct format for target architectures. -aes argument is allowed to encrypt the modules.

These are generally attached to the exe, apk or other executable file to ensure these resources can be found and aren't as easily accidentally modified on disk, as well as making them more portable. See the README.

The current file types that will be preprocessed include the following:

- .hlsl -> .oiSH by using the system from "Compiling shaders". By default it will package to all binary types, but this can be overridden by `-compile-output dxil` to build for dxil only for example. It also combines the oiSH files, which can be turned off by using `--split` (generating x.dxil.oiSH and x.spv.oiSH in this case). The include dir can also be modified by using `-include-dir`. `-compile-type` is automatically set to `compile` in this case.

`-threads` can be overriden to change how many threads are spun up during baking process (default is 1 to avoid interfering with other build processes). Other extra warnings (using commandline arguments) regarding shader compilation are also accessible through OxC3 file package.

### OxC3_package

OxC3_package is an executable which allows it to be used by OxC3 graphics itself. Since OxC3CLI has a (potential) dependency on OxC3 graphics, it can't be used to bake shaders and other data that is essential to OxC3 graphics (default fonts, LUTs, placeholder images). Including a hardcoded binary file is not great for maintainability, so OxC3 graphics uses OxC3_package instead. It is also optimized to build only for the current graphics API target (e.g. Vulkan or D3D12) to minimize compile times when possible. To be inline with this, encryption is disabled to save compile time (and because these packages generally are used by other dependencies that would need the same key). To simplify, OxC3_package is essentially the following command (to avoid having to use the CLI system):

`OxC3_package input/ output/ <optional: include-dir/>` = `OxC3 package -input input/ -output output/ -compile-output <depends on build settings> <-include-dir if not empty> -threads 100%`.

The compile-output is automatically `dxil` if D3D12 is statically linked, while `spv` is available in Vulkan is statically linked. In the case of dynamic linking, dxil is only included if D3D12 is available. This ensures the minimum amount of compiles for the target system, minimizing storage and compile time. In the case of WIndows both dxil and spv are included if dynamic linking is used.

## Compiling shaders

`OxC3 compile shaders` is used to compile text shaders to application ready shaders. This could mean preprocessing text shaders to inline all includes for graphics APIs/platforms that take text only or compiling to an actual binary (DXIL or SPIRV).

When operating on a folder, it will attempt to find `.hlsl` files and then processes them in parallel into the output folder.

`-threads` can be used to limit thread count. Such as `-threads 0` = default , `-threads 50%` = 50% of all threads, `-threads 4` = 4 threads. Default behavior is that all cores will be used for threading.

`-compile-output` is the outputs that are enabled. If this mode is multiple and `--split` is enabled then it will rename to .spv.hlsl and .dxil.hlsl for example (if preprocessing) or .txt for includes. The following modes are supported: `spv` and `dxil`. To use spv and dxil, you can use `dxil,spv` or `all` (will include others in the future). By default (if the argument isn't present) it compiles as `all`, so the shader is usable by all backends. Without --split, it will include the output modes as specified into a single oiSH file.

`-compile-type` is the compile type. Can currently only be `compile`.

`-include-dir` can be used to add only a single include directory to search for includes (aside from relative includes).

`@myFile.hlsl` specifies builtin shaders, such as `@types.hlsl` and `@resources.hlsl` which are bindings to be compatible with OxC3. This can also access NV specific HLSL extensions when DXIL is used as a target and the `extension` annotation is used.

Next to the bindings, builtin headers hold helpers that have a CPU twin in `types/math` (see types.md) computing the same thing: `@mat.hlsli` (scale, translate, rotations, transformSRT and the checked 4x4 inverse), `@camera.hlsli` (view and projection matrices and jitter), `@frustum.hlsli` (frustum planes and frustum tests), `@pack.hlsli` (narrow float and normal packing), `@tonemap.hlsli` (display transforms and luminance), `@intersect.hlsli` (ray triangle intersection and the ray origin offset), `@rand.hlsli` (the PCG hash), `@brdf.hlsli` (microfacet shading terms, a light's falloff, the reflectance and refraction of a dielectric boundary, and cosine hemisphere sampling with its basis, also C++ through `types/math/brdf.hpp`) and `@fixed_point.hlsli` (fixed point world positions and their camera relative F32).

### Compile

Compile mode (default) will turn the text into shaders ready for consumption by a graphics API. This could be DXIL, SPIRV or even text representations (MSL, WGSL or even GLSL in the future). These are then stored in an oiSH file, which contains information about the defines, inputs/outputs, basic reflection info and entrypoint binary/name as well as other metadata. These oiSH files can be either bulky (works for every backend) or lean (works only for the target(s)).

#### Include limits
Includes use OxC3 file paths, as such, escaping out of the working directory is prohibited. Any resolved file path that doesn't start with the working directory is illegal. And any tool that may read these includes (such as a file watcher) should have a similar protection mechanism.
This gives a logical limit to how far back an include can go. Such a limit is also very useful to prevent any tooling from reading into files that weren't intentional or don't exist within the scope of the program (such as embedding a fictional include file which could read any file the program has access to). It will also enforce relative files, rather than allowing absolute files in the includes for some reason.

#### Built-in defines

The following defines are set by OxC3 during compilation or preprocess:

- `__OXC` to indicate that OxC3 is compiling or parsing the shader.
- `__OXC_PREPROCESS` to indicate that OxC3 is parsing the entrypoints (useful for ensuring OxC3 sees all entrypoints even if some get hidden in other compilations).
  - When this happens, all extensions are turned on but no uniforms or defines are set. This means that your shader should gracefully handle a uniform or define not being present. As well as too many extensions being available while `__OXC_PREPROCESS` is used; these extensions won't make it into the final binary. For example, defines should check `#ifdef $$UNIFORM` before using them, just like normal defines.

- `__OXC_MAJOR`, `__OXC_MINOR` and `__OXC_PATCH` to indicate OxC3 version. For 0.2.0 these would be 0, 2 and 0 respectively.
- `__OXC_VERSION` same layout as `OXC3_MAKE_VERSION` aka (major << 22) | (minor << 12) | patch.
- `__OXC_EXT_<X>` foreach extension that's enabled by the current compilation. For example: `__OXC_EXT_F16`, `__OXC_EXT_F64`, `__OXC_EXT_RAYQUERY`, etc.
  - `__OXC_EXT_RAYTRACING` is set when raytracing shaders are used.
- `__OXC_VENDOR_<X>` foreach vendor of `[[oxc::vendor(...)]]` that the binary is restricted to (`__OXC_VENDOR_NV`, `__OXC_VENDOR_AMD`, `__OXC_VENDOR_QCOM`, ...). A binary for any vendor, which is every binary without the annotation, defines none, so a shader uses them to pick vendor specific instructions and keeps a path without them. A combined mask (`[[oxc::vendor("AMD", "NV")]]`) defines each of its vendors, which suits code that only needs to know it runs on one of them.

#### Semantics

Semantics for input(s) and output(s) for shaders get parsed and have the following restrictions:

- SV_ is reserved for HLSL semantic values.
- Other semantic values should follow TEXCOORD[n], for optimal compatibility and storage. These can be bound through Vulkan as binding n or in D3D12 as TEXCOORD with id n. Semantics for input/output layouts are compatible with the OxC3 shader compiler, but are stored less efficiently and could experience less compatibility for non DirectX pipelines.

#### Entrypoint annotations

Each entrypoint can have annotations on top of the ones used by DXC (have to be before the DXC annotations). The ones introduced in OxC3's pre-processor are the following:

- `[[oxc::stage("vertex")]]` similar to DXC's `[shader("vertex")]` but instead of implying a library compilation (for use in StateObjects), it signals a standalone compilation for this entrypoint. Essentially allowing pixel and vertex shaders to be compiled and packaged as a single oiSH file.
  - Defining stages is only allowed for stages that have to be separately compiled. For raytracing shaders, the shader annotation should still be used.
  - Type must be one of vertex, pixel, compute, geometry, hull, domain, mesh, task.
  - Do keep in mind that each stage needs a full compile. It might be beneficial to bundle them as a single lib using the "shader" type.
  - If not defined, the compiler will ignore the functions if they don't have either a `stage` or `shader` annotation.
  - Note: Please prefer the use of `[shader("type")]` since stage is deprecated. It's there to support backwards compatibility, but introduces extra compile time compared to the 'shader' annotation. This is required for oxc::uniforms.
- `[[oxc::vendor("NV", "AMD", "QCOM")]]` which vendors are allowed to run this entrypoint. There could be a reason to restrict this, for example when NV specific instructions are used (specifically together with DXIL). Must be one of: NV, AMD, ARM, QCOM, INTC, IMGT, MSFT, APPL, SMSG, HWEI, GOGL, MESA. If not defined, will assume all vendors are applicable. Multiple annotations for vendor is illegal to clarify that it won't induce a new compile for each vendor: the listed vendors combine into the vendor mask of one binary, which compiles once with `__OXC_VENDOR_<X>` defined for each of them. Only an extension with vendor intrinsics (ShaderClock) splits it, and not by a define: its DXIL links one row of the reserved uniform `_oxcVendor` per vendor with a path, limited to the vendors of this annotation, each binary with a single vendor mask.
- `[[oxc::extension("16BitTypes")]]` which extensions to enable. For example 16BitTypes will enable 16-bit types for that entrypoint.
  - Do keep in mind that extensions might introduce another recompile for entrypoints that don't have the same extensions. For example with raytracing shaders. In their case, it will introduce two compiles if one entrypoint doesn't support 16-bit ints and another does.
  - `__OXC_EXT_<X>` can be used to see which extension is enabled. For example `__OXC_EXT_ATOMICI64`.
  - Extension must be one of F64, I64, 16BitTypes, AtomicI64, AtomicF32, AtomicF64, SubgroupArithmetic, SubgroupShuffle, RayQuery, RayMicromapOpacity, RayTriPosition, Barycentrics, RayReorder, Multiview, ComputeDeriv, PAQ, MeshTaskTexDeriv, WriteMSTexture, SubgroupOperations, CoopVec, CoopMat, CoopFP8, CoopVecTraining, DescriptorHeap, SubgroupQuad, DynamicSamplers, UnsafeExperimentExecution, UnsafeExtensionExecution, ExperimentTier1, ExperimentTier2, IntegerDot4x8, ShaderClockSubgroup, ShaderClockDevice.
    - **Note**: RayReorder is currently only available for raygeneration shaders.
    - **Note**: UnsafeExperimentExecution marks a binary its author vouches for rather than one OxC3 checks: it compiles to SPIR-V only and unvalidated, and only runs on a device created with `EGraphicsDeviceFlags_AllowUnsafeExperimentExecution` (see "Unsafe experiment execution" in graphics_api.md).
    - **Note**: UnsafeExtensionExecution lets in extensions oiSH doesn't recognize, on both backends: SPIR-V capabilities and DXIL requirement flags it has no extension for, and any SPIR-V extension DXC knows. It only runs on a device created with `EGraphicsDeviceFlags_AllowUnsafeExtensionExecution` (see "Unsafe extension execution" in graphics_api.md).
    - **Note**: ExperimentTier1 and ExperimentTier2 (ESHExtension2) declare an experiment tier the device's driver has to claim (`EGraphicsFeatures2_ExperimentTier1`), which every binary declaring one is held to, an UnsafeExperimentExecution binary included. The compile sees `__OXC_EXT_EXPERIMENTTIER1` or `__OXC_EXT_EXPERIMENTTIER2`. OxC3 gives the tiers no meaning.
    - **Note**: IntegerDot4x8 (ESHExtension2) declares the packed 4 x 8 bit integer dot products (`dot4add_i8packed`, `dot4add_u8packed`), which need `EGraphicsFeatures2_IntegerDot4x8`; the compile sees `__OXC_EXT_INTEGERDOT4X8`. A SPIR-V compile refuses a shader that uses them without declaring it.
    - **Note**: ShaderClockSubgroup and ShaderClockDevice (ESHExtension2) declare reading the shader clock at that scope, which needs `EGraphicsFeatures2_ShaderClockSubgroup` or `EGraphicsFeatures2_ShaderClockDevice`; the compile sees `__OXC_EXT_SHADERCLOCKSUBGROUP` or `__OXC_EXT_SHADERCLOCKDEVICE`. `oxc::ReadClockSubgroup()` and `oxc::ReadClockDevice()` from `extensions.hlsli` read the clock as a low then high U32. SPIR-V uses `OpReadClockKHR`, once for every vendor. DXIL has no vendor neutral form (AMD intrinsics for both scopes, NVIDIA's global timer for the device scope), so its source compiles once holding both paths and each vendor with a path is a link row of the uniform `_oxcVendor` (an ESHVendor, reserved by OxC3 and not one of the entrypoint's uniforms), which folds the other vendor's intrinsics away. Each row is a binary whose vendor mask is that single vendor; the compile fails if a linked binary still declares another vendor's intrinsic UAV (`AmdExtD3DShaderIntrinsicsUAV`, `g_NvidiaExt`), and removes its own from the reflection. The entrypoint has to be `[shader(...)]` annotated, as only libraries link. Declaring the subgroup scope leaves NVIDIA without a DXIL binary, and a D3D12 device of such a vendor refuses the entrypoint. The DXIL compile passes `-Ges`, which AMD's intrinsics need.
    - **Note**: Multiple extension annotations will indicate there will be a separate compile with each. For example: `[[extension()]]` and `[[extension("16BitTypes")]]` in front of the same function will indicate the function will be compiled with 16-bit types on and off. 16-bit off would for example run on <=Pascal (GTX 10xx). This will allow the same entrypoint to be ran with different functionality. This could aid for example in unpacking vertex/texture data with native support (rather than manual f16tof32).
      - Another good example could be RayReorder, which could give substantial boosts in path tracing workloads. Lovelace would need `[[extension("RayReorder")]]` while the rest such as non NV and Pascal, Turing, Ampere would need `[[extension()]]`. This will force a recompile.
      - If multiple extensions are available, it will pick from top to bottom if they're all available. So `[[extension("16BitTypes")]]` and `[[extension("RayReorder")]]` would for example only pick the second one if the first one isn't available.
- `[[oxc::uniforms(U32 x = 45, F32 y = 90.f)]]` Creates either 2 spec constants (spv) or 2 library exports (dxil) that contain these values. These are only accessible as functions and not as static const at compile time, but they will be fossilized in a subsequent linking step internally to reduce compile time (but keep runtime performance).
  - Please try to use uniforms if possible and avoid defines, since defines cause a full HLSL compile, while uniforms will only cause DXIL/SPV to be fossilized into the right shader. Each unique uniform combo will cause DXIL/SPV linking to happen.
  - The types are scalars: `(U/I)(8/16/32/64)`, `F(16/32/64)` and `B1`. Vectors and matrices are refused, since SPIR-V has no spec constant of either; make one out of several scalars. Each is stored at its width (a B1 as one bit).
    - In HLSL `$$X` has the type the binary's extensions give it, as with any declaration: `uint16_t` for a U16 with 16-bit types and `uint` without, a U8 widening to the same, an F16 being `float16_t` or `float` alike, and 64-bit types needing I64 or F64. On SPIR-V an 8 or 16-bit uniform is a 32-bit spec constant underneath (DXC has none narrower) that `$$X` casts back, so its value is the same on both backends: signed ones sign extended, a half the float of its value.
    - A value is exact: the binary holds the value's bits (`asfloat(0x3DFCD6EAu)` in DXIL's export for `F32 f = 0.123456789`), not a decimal rounded on the way.
  - Reserved syntax for defining vectors is `(1, 2, 3, 4)` for example and matrices are `((1, 2, 3), (4, 5, 6), (7, 8, 9))`, for when they're supported.
  - Since the uniform becomes a function or variable, it must not include symbols or spaces (excluding _). 
  - The application is in charge of picking the uniform & define combo for the entire lib or each entrypoint. So it is possible to switch between defines based on what the app wants, unlike models which is handled by the runtime; though extensions can be explicitly required or disabled at runtime.
  - Uniforms types, ordering and names must stay the same for the same compilation unit (source file). This ensures consistent behavior between compiles and clearly defines values of uniforms (rather than assuming they'd be defined as zero). For example: `[[oxc::uniforms(B1 value = true)]] [[oxc::uniforms()]]` this would be invalid, as the first one defines B1 value but the 2nd doesn't. Another invalid would be if the uniform is defined, but the type mismatches; only the value can change. Another would be if the order isn't consistent between others.
  - Uniforms require the use of the DXC `[shader("type")]` intrinsics (lib compilation), whereafter this will be turned into a specialized shader afterwards. Every stage takes them this way: ray tracing stages link one library a row, and a mesh or amplification entry is written `[shader("mesh")]` or `[shader("amplification")]`, DXC's name for the task stage (`[[oxc::stage("task")]]` still spells it task).
  - If a compilation unit has uniforms that are used by only one entrypoint, it still has to be available and they can't change types. This is because every compilation unit is only compiled once per combination (defines, shader models, extensions).
  - Each entrypoint has rows of its own: two entrypoints of one file may give the same uniform different values, and each gets a binary a row of its own (one compile of the file serves both).
  - An extension line may declare what only some of the rows use: each row's binary keeps dormant the extensions its specialized code doesn't use, so it runs on a device without them, and the file compiles once rather than once per extension line. Reflection decides it, so an extension DXIL can't detect (SubgroupArithmetic, IntegerDot4x8) stays active in every DXIL binary that declares it, and SubgroupOperations stays active in every SPIR-V row compiled alongside code that uses a ballot (`WaveReadLaneFirst`, `WavePrefixCountBits`), as SPIR-V Tools can't trim GroupNonUniformBallot. Where a row has to run without such an extension, give it an extension line of its own and drop the other rows there (see "Disabling combinations").
  - The app finds a binary by its uniforms' values (`GraphicsDeviceRef_getFirstShaderEntry`'s `uniforms`, name and value pairs): each value is read as the uniform's type and compared as a value, so `3` and `+3`, or `1.5` and `1.50`, find the same binary, and a float written with more digits than it holds finds the binary its annotation rounded to the same value.
- `[[oxc::defines("X" = "F32x3(1, 0, 0)", "Y" = "F32x3(0, 1, 0)")]]` Introduces one subtype of the stage that has the defines `$X` and `$Y` set to the relevant values of `(F32x3(1, 0, 0))` and `(F32x3(0, 1, 0))`.
  - Try to avoid defines in favor of uniforms to reduce compilation time (each unique define combo will cause an additional full HLSL compile).
  - This attribute can be used multiple times to compile the same entrypoint with different defines. It will try to bundle compiles wherever possible (try to keep defines similar).
  - Only defining the define but no assign will just see it as a define that can be checked with #ifdef.
  - Define name must not indicate symbols or spaces (excluding _).
- The application is in charge of picking the define combo for the entire lib or each entrypoint. So it is possible to switch between defines based on what the app wants, unlike models and extensions which are handled by the runtime.
- `[[oxc::model("6.8")]]`
  - Which shader model to use. If this annotation is present multiple times, it indicates multiple compiles with different shader models.
    - Minimum must be 6.5+ since that's the minimum OxC3 supports (the maximum is 6.10).
    - AtomicI64, ComputeDeriv and PAQ (Payload Access Qualifiers) require SM6.6.
    - WaveSize requires SM6.6.
    - WaveSize with 2 or 3 arguments (min, max, preferred) requires SM6.8.
    - WaveSize is read off the source with the entry (through the HLSL reflector, which hands it over as a builtin annotation), so the entry carries it for every binary type: SPIR-V can't hold a wave size, and a Vulkan pipeline asks for it instead (graphics_api.md, Wave size). A DXIL compile's reflected size has to be the same one, and WaveSize is for compute entries only.
    - WriteMSTexture (writable multisampled textures) requires SM6.7.
    - RayReorder (Shader Execution Reordering / SER) and RayMicromapOpacity (Opacity Micromaps / OMM) require SM6.9.
    - DescriptorHeap requires SM6.6 (dynamic resources).
    - CoopVec, CoopMat, CoopFP8, CoopVecTraining and RayTriPosition require SM6.10.
    - Stage type always has to be compatible with specified models.
    - If extensions are defined, one of the pair of extensions/models has to be compatible with the minimum requirement. If this is the case, that one is used as fallback.
      - Example: `[[model("6.2")]]` and `[[model("6.0")]]` is possible with `[[extensions("16BitTypes")]]` only if there's another `[[extensions()]]` available. Otherwise it knows that model 6.0 can't be compatible with I16 and F16. In this case, there would only be 3 binaries: 6.0 16-bit off, 6.2 16-bit off, 6.2 16-bit on. Without model specified, it would determine minimum featureset for those extensions and push them. So specifying the two extensions separately (without models) will just make two binaries (6.0 16-bit off, 6.2 16-bit on). Do note that OxC3's minimum is 6.5, so 6.0 and 6.2 are unsupported.
    - If multiple models are available, the runtime will choose from highest shader model to lowest shader model available.
  - If not defined, will use minimum for the detected feature set.
  - `__SHADER_TARGET_MAJOR` and `__SHADER_TARGET_MINOR` can be used to distinguish which one is being compiled.
- `[[oxc::binary("spv", "dxil")]]`
  - Restricts which binary backends this entrypoint is emitted for. Accepts `spv` (or `spirv`) and `dxil` (case insensitive). Unlike models/defines/extensions this does **not** introduce extra compiles; it only narrows which of the already-requested backends this entrypoint ends up in.
  - If not defined, the entrypoint is emitted for every requested backend its stage + extensions can actually be expressed on.
  - The effective set is an AND of three things: the backends passed to `-compile-output`, this annotation (or all backends if it's absent), and the backends the entrypoint's stage + extensions support. Example: compiling with `all` a shader whose entrypoint can only be expressed in SPIRV will only emit SPIRV for it.
  - Stage / extension support is auto-restricted even without the annotation: AtomicF32/F64 are SPIRV-only, since DXIL has no float atomic intrinsic; MeshTaskTexDeriv, PAQ and WriteMSTexture are DXIL-only, since DXC's SPIR-V backend refuses them. Everything else compiles on both, including RayMicromapOpacity and RayReorder (SPIR-V reaches them through inline SPIR-V). Listing a backend the stage/extension can't target simply drops it (that's the AND) rather than erroring; when that leaves no entrypoint at all, no oiSH is written and a warning says so.
  - A single annotation lists the full set (e.g. `[[oxc::binary("spv", "dxil")]]`); duplicate binary types within one annotation are rejected.
  - **NOTE** (current limitation): this only filters the oiSH *reflection*, an excluded entrypoint is not reported for that backend, but when it shares a library compile with a kept entrypoint the emitted DXIL/SPIRV blob can still physically contain its code. Explicitly stripping the entrypoint and re-running DCE per backend is planned, after which reflection and the binary will fully agree.

**NOTE**: Since multiple models, defines and extensions can cause multiple compiles, be very careful that you don't use too many of these decorations (2 different sets of defines + 2 different extensions + 2 models = 2^3 or 8 compiles). Even though the compiler will do everything in parallel, it will still be slower to do multiple configurations that will never be used. So keep duplicate annotations in check wherever possible. The compiler will also try to combine compiles if it notices that they can be shared (for example with lib compiles where one compile might expose multiple entrypoints). Please prefer uniforms rather than defines to keep compile times low, this is because uniforms are specialization constants under the hood (or libraries in DXIL) and this in turn means that they get fossilized after HLSL has been compiled to DXIL/SPIRV, which is way cheaper than processing the entire file.

#### Disabling combinations

An entry's binaries are the full cross product of its models, extension lines, define lines and uniform rows. Where some of those combinations can't or shouldn't exist (a define set meaningless under one extension line, a uniform row one family of entries never uses), `@variants.hlsli` drops them while the annotations stay a cross product, in two ways that work alike on SPIR-V and DXIL:

- `OXC_DISABLE_COMBINATION`, written under an `#if` on what a combination is made of (its defines, `$NAME`, its extensions, `__OXC_EXT_NAME`, or `__spirv__`), drops the combination. The marker expands to a type DXC doesn't know, so a combination that reaches it fails its compile with that name in the error, which OxC3 takes as the combination being disabled instead of a failure: nothing is compiled for it, every uniform row of it included. It has to be written at global scope, and in the discovery pass, which only reads the entrypoints, it expands to nothing.
  ```hlsl
  #include "@variants.hlsli"

  #if defined(__OXC_EXT_EXPERIMENTTIER1) && $FAMILY == 0
  	OXC_DISABLE_COMBINATION        //The experiment line only means something to the other family
  #endif
  ```
- `oxcDisableBinary()`, called on a path only a uniform (or a define) decides, drops each binary whose specialized code still reaches it, decided after the link. It writes to a marker resource (`_oxcDisableBinary`, in register space and descriptor set 196, `OXC3_DISABLE_SPACE`), which survives in a binary exactly where the call does: OxC3 drops the binaries whose reflection uses it and removes the register from the rest, `--keep-registers` included, so no binary it writes declares it.
  ```hlsl
  #ifdef $$FORMAT
  	if($$FORMAT == 2 && $FAMILY == 1)
  		oxcDisableBinary();        //Format 2 has nothing to write in family 1
  #endif
  ```
  Only call it under a condition the specialization folds: under one it can't, such as a value read at run time, every binary keeps the call and every one is dropped.

Each dropped combination and binary is logged ("Disabled at compile", "Disabled after link"). An entry keeps the binaries left, and the oiSH format doesn't change: its entries list their binaries, so a lookup naming a disabled combination moves on to the next extension line, as it does where a binary isn't supported. An entry with none left isn't written, and a file with none writes nothing, with a warning.

#### Special flags

- `--debug` is used to toggle debug info in the binary.
- `--ignore-empty-files` is used to hide the error when no entrypoints are found to compile. This is off by default because include files should be named as .hlsli, but to support both use cases, this can be used to silence the error.
- `--split` is used to split up every oiSH file into its own file. This is very useful when building for 1 dedicated target. By default this is turned off, to make sure every shader can be ran with every backend.
- `--keep-registers` keeps declared but unused resources bound and reflected (DXIL `-fhlsl-unused-resource-bindings=keep-all`, SPIRV additionally `-fspv-preserve-bindings`). Useful for stable register layouts across shader variants; off by default so unused resources are stripped (their slots are still reserved via reserve-all).
- `--warn-unused-registers` registers that were unused spawn a compile warning. Off by default because techniques like bindless might expose lots of registers that are unused.
- `--warn-unused-constants` variables that are unused in a constant buffer cause a compile warning. Off by default because constant buffers might be re-used and might require a specific buffer layout to be compatible. Only goes 1 level deep (doesn't go inside of structs, unless it's a structured buffer).
- `--warn-buffer-padding`  warns about padding being introduced between variables that the user might not be expecting. Useful when debugging mismatching buffer layouts between C/C++ and HLSL or other languages.

## Shader category

Alongside the older `OxC3 compile shaders` operation (which still exists and is documented above), a dedicated `shader` category groups per-shader compile, reflect, inspect and (dis)assemble operations. All are format-less; where a source is compiled, the source format is detected from the input extension.

- `OxC3 shader compile -input <src> -output <file.oiSH>`: Compile a shader to an oiSH; the source format is detected from the input extension (.hlsl). Accepts `-threads`, `-include-dir`, `-compile-type` and `-compile-output`.
- `OxC3 shader reflect -input <src> -output <file.oiSH>`: Produce a reflection-only oiSH from a shader source (no compiled binary; not usable for a pipeline). Accepts `-threads` and `-include-dir`.
- `OxC3 shader entrypoints -input <file.oiSH>`: List the entrypoints (name + stage) declared in an oiSH shader. `--verbose` prints full details.
- `OxC3 shader includes -input <file.oiSH>`: List the include files (relative path + CRC32C) an oiSH shader was compiled from.
- `OxC3 shader feature_set -input <file.oiSH>`: Show the extensions, shader models and binary types used across an oiSH shader's binaries, with the SPIR-V version of each binary that has SPIR-V.
- `OxC3 shader disassemble -input <file.spv|.dxil>`: Disassemble a standalone .spv or .dxil binary to text (stdout, or `-output <file>`).
- `OxC3 shader assemble -input <file.spv.txt> -output <file.spv>`: Assemble SPIR-V text (.spv.txt) into a .spv binary. DXIL assembly isn't supported yet.

## Show GPU/graphics device info


It can also be used to print GPU info regarding devices that support OxC3 and what their features are. It uses the currently active graphics API if statically linked (be it Direct3D12 or Vulkan) or shows all available APIs and their devices when dynamically linked.

`OxC3 graphics devices` will show all OxC3 compatible devices with minimal info (such as VRAM, LUID/UUID).

`graphics devices -entry 0 -count 0` can be used to show detailed info about all OxC3 devices. Not mentioning `-count` with `-entry` is the same as `-count 1` (0 means 'remainder').

`--verbose` can be used to show the full details of all GPU devices.

When dynamically linked, `-graphics-api X` can be used to show only the devices for a certain api, for example `vulkan` or `d3d12`. It can also be combined for example `vulkan,d3d12` or `all`. `native` can also be used to specify the one that's native on the current system (Windows = d3d12, otherwise vulkan).

### Create graphics device

For testing purposes, it is also possible to create a device on the specified device to be able to test if there's any problem with device creation on the system (for example due to a driver bug).

`OxC3 graphics create` where `-graphics-api` is the same as with the `devices` command, though both `-count` and `-entry` are available too.

On success, it will print success, otherwise it might not print anything at all or print that it failed to create a device. This is also useful to see if the graphics device has any leaks (as such, it is a debug device if on debug mode).

## Audio

### List devices

`OxC3 audio devices` will print how many devices it found, then list the devices and their capabilities.

### Convert

`OxC3 audio convert -format WAV -input test.wav -output test.wav -bits 16 -split average` can for example be used to convert a IEEE754 float wav file to a 16 bit PCM wav file and convert it from stereo to mono by averaging the two audio channels. This mode is only if the source doesn't make much use of the two different channels and to for example allow spatial audio to work on it.

`-input` can specify a folder; in which case it fetches all *.wav files and outputs them into the folder at `-output`. If it's a file then the output should be a file location too.

`-format` determines the output format, the input format is auto detected from the file contents. It is not detected by file extension to allow writing it to a bin file or some other extension (though you are advised to use the standard file format extension such as .wav for wav files). Currently only `WAV` is supported.

`-split` can use `left/right/average`, to output either the left/right or average of the two channels. If used on a mono source, it will give a warning but will be effectively a no-op. Not specifying this will leave the channels unchanged.

`-bits` has to be 8, 16, 24, 32 or 64. Where 32 and 64 specify an IEEE754 float, while 8-24 specify PCM. As long as the output format supports this. This bit count always has to be less than or equal to the input bit count, because it can't magically generate data that doesn't exist, but it can truncate it. To avoid this from erroring, the user could specify multiple and it will fallback to the first bit count it is compatible with: `16,8` would specify "try to truncate to 16 bit, but try 8 bit if it's an 8 bit source". A more advanced one could be `32,16,8` which means a double/float turns into a 32-bit float and PCM turns into 16 or 8 bit (rather than 24-bit).

`-bits` or `-split` has to be specified unless the format is a different type than the input.

## File inspect

Two operations constitute as file inspection: `file header` and `file data`.

Header is useful to know what the header says. It also allows to inspect the header of certain subsections of the data. This only works on Oxsomi formats.

Data allows you to actually inspect the data section of certain parts of the file.

`file header -input test.oiCA` would print the information about the file header.

`file data -input test.oiCA` would tell about the file table for example. File data also needs a key (`-aes` / `-aes-file` / `--aes-stdin`) if the source is encrypted. If entry is absent, it will provide a general view of the file.

With `-entry <offset or path>` a specific entry can be viewed. If an entry is specified, the `-output` can be used to extract that one entry into a single file (or folder). If this is not specified, it will show the file as either a hexdump or plain text (if it's ascii) or the folder's subdirectories.

`file data` also allows the `-length` specifier for how many entries are shown. Normally in the log it limits to 64 lines (so for data that'd mean 64 * 64 / 2 (hex) = 2KiB per view). The `-start` argument can be used to set an offset of what it should show. An example: we have an oiCA with 128 entries but want to show the last 32; `file data -input our.oiCA -start 96 -length 32`. For a file entry, it would specify the byte offset and length (length is defaulted to 2KiB). If `-output` is used, it will binary dump the entire remainder of the file if `-length` is not specified (the remainder is the entire file size if `-start` is not specified).

For oiSH files, it is possible to supply `--bin` can be used  to fetch the binary instead of the entrypoints. Since an oiSH file can have more than one binary embedded in it. Not supplying an entry offset will behave as usual; showing all binaries. Supplying an entry offset and --bin will show that specific binary. To see the actual compiled binary, `-compile-output` can be used to obtain the specific information (for example DXIL or SPV binary). Example: `file data -input test.oiSH --bin -compile-output DXIL -entry 0` will show the DXIL binary at compiled entry 0 if available. This can still be used with `-start`, `-length` and `-output` to easily read & export binaries from an oiSH file.

For oiSP files, `file header` shows the pipeline/stage/specialization counts and `file data` prints every pipeline: the stages it binds (each naming the oiSH and entrypoint it came from, with that shader's source hash), followed by the full pipeline state with each field's provenance. A field marked *assumed* is one nobody chose, so a stored pipeline never hides which of its values were guessed. See [oiSP](file/oiSP.md).

For oiPL files (a standalone pipeline layout, see [oiPL](file/oiPL.md)), `file data` prints every binding row with its type, space, binding, count, visibility and data, the push constant range and the sampler count.

On a build with RGA (see the ISA section), `-asic <asic>` views an oiSH binary's SPIR-V as AMD ISA instead of the raw/disassembled binary: `file data -input test.oiSH -asic gfx1100`. `-asic` implies `--bin` + SPIR-V, so `-compile-output` isn't needed. `-entry <index>` picks the binary; it may be omitted when there's a single binary (and without it on a multi-binary oiSH the binaries are listed so you can choose an index). `-asic ?` lists devices, and a DXIL-only binary warns and falls back to DXIL disassembly.

## ISA (device-specific assembly)

Some vendors allow viewing the intermediate shader as device-dependent assembly. This can help spot bottlenecks that DXIL/SPIRV hide, since those are device-independent.

OxC3 drives the AMD offline compiler that [Radeon GPU Analyzer](https://github.com/GPUOpen-Tools/radeon_gpu_analyzer) (RGA) vendors, `amdllpc`, exposed under the `isa` category; RGA itself isn't built or shipped. They are only available when OxC3 is built with the shader compiler and on a platform where AMD prebuilds them (currently Windows/Linux x64). They are discovered next to OxC3 (an `rga/utils` folder placed there by the build) or on `PATH`, so a normal build needs no separate install step beyond `git-lfs`, which the package uses to fetch them.

- `OxC3 isa devices`: list the AMD ASICs RGA knows about, grouped by architecture (each `gfxNNNN (Arch)` line is followed by its marketing names). Either form can be used as an `-asic`.
- `OxC3 isa disassemble -input <file.spv|.oiSH> -asic <asic>`: disassemble a shader to AMD ISA for `asic`, prepended with a register/resource-usage summary (VGPRs, SGPRs, LDS, scratch, spills, ISA size) parsed from RGA's analysis. Without `-output` the result is printed; with `-output <file>` it is written there.
  - `-input` is a standalone SPIR-V (`.spv`) or an oiSH (its SPIR-V binary is extracted). When the oiSH holds more than one binary, pass `-entry <index>` to pick one; with a single SPIR-V binary `-entry` may be omitted. `-entry` is a **binary index**, not an entrypoint name — a name alone is ambiguous because the same name can occur several times with different uniforms/defines/extensions. List the indices with `OxC3 file data -input <oiSH> --bin`.
  - `-asic` takes a gfx target or a `major.minor.step` (e.g. `gfx1100` or `11.0.0`). Pass `-asic ?` (or run `isa devices`) to list them; a missing or unrecognized ASIC also prints the list so you can pick a valid one.
  - DXIL has no offline path here: the bundled amdllpc lowers SPIR-V only, so offline AMD ISA is derived from SPIR-V. DXIL is handled by `-asic live` instead, which runs it on a real device through D3D12 (see below).

`-asic live` (or `live:<index>`) takes a different route from the offline amdllpc path: it creates a real device, builds the pipeline the oiSH describes and reads back whatever the driver exposes about the compiled shader. This is device- and driver-dependent, so it isn't reproducible the way the offline path is. `live` targets device 0; `live:<index>` targets a specific GPU (the command lists them first). It needs a graphics-enabled build.

**Which binary runs decides the backend**, since only that backend can compile it: SPIR-V goes to Vulkan and DXIL to D3D12. With both present the SPIR-V is used, because it's the only one a driver disassembles today; `-compile-output spv|dxil` picks explicitly. Naming a type the file doesn't carry is refused up front, naming what it does hold, since a layout is derived from the stage's binary and a binary of the other type describes none of this one's registers. That is what makes DXIL inspectable at all, as the offline path can't lower it.

What comes back differs by backend, and the run says which it got:

- **Vulkan** implements `VK_KHR_pipeline_executable_properties`, so statistics come from any driver that supports it and disassembly text from AMD's own driver and the open-source Mesa drivers.
- **Another ASIC can be targeted by name.** The D3D12 driver compiles for its whole generation and `isa devices` lists those targets; `-asic NAVI48:gfx1201 -compile-output dxil` disassembles for that one instead of the installed adapter. The driver takes the choice through a setting it reads while initializing the adapter, so it cannot be made by a process that already has a device, while resolving the name needs one: the run therefore resolves the name, hands it to the driver, and runs itself again to do the work, which is why two device listings appear. The second run has the D3D12 debug layer left off (the driver faults with one selected) and skips the video memory requirement (an emulated ASIC reports its own memory, not the machine's). The driver fail-fasts while tearing a virtual GPU down, after the disassembly is printed or written; that is reported rather than treated as a failed run. Use plain `live` for the adapter itself, which keeps validation on.
- **D3D12** has no equivalent API, so ISA there comes from AMD's own driver extension (`IAmdExtD3DShaderAnalyzer`, exported by the AMD user mode driver `amdxc64.dll`). Where that driver is present, a graphics or compute pipeline created with ISA capture hands back per-stage disassembly plus VGPR/SGPR, LDS, scratch and ISA size, in the same shape Vulkan returns. **Ray tracing works there too**, through version 2 of the same extension: the state object's shaders are enumerated by index, so each export comes back with its own ISA, registers and stack size without having to be named. That is the one case where D3D12 beats Vulkan, since some Vulkan drivers return nothing at all for ray tracing pipelines. A shader the driver folded into an uber shader reports `Inlined` and has no ISA of its own, so the pipeline-wide disassembly is added once instead.
- On any **other** D3D12 driver there is nothing to read back, so the run still creates the pipeline (a real check that the binary and the state are accepted by the driver) and prints the state with its provenance, then says so rather than returning an empty disassembly.

- On Vulkan, what comes back still depends on the driver: register/VGPR/SGPR statistics come from any driver implementing the extension, but the disassembly **text** only comes from AMD's own driver and the open-source Mesa drivers (RADV/ANV/Turnip/NVK/PanVK, i.e. Linux); other proprietary drivers return statistics only, and some additionally return nothing at all for ray tracing pipelines.
- The **descriptor layout** is derived alongside the state, as the oiSP's embedded oiPL. A shader that declares nothing of its own (everything it reads is the runtime's bindless set and per frame globals) runs on the device's default layout; one that declares push constants or registers of its own gets the layout its derivation describes, composed with the device's own so the bindless handles and `_frameId`/`_time` stay reachable. The layout is part of what the shader compiled into, so `-pso-output` carries it and `-pso-input` replays it.
- The pipeline state is **derived from the oiSH first**, and every field records where its value came from: *derived* (proven by the shader's reflection), *supplied* (you gave it) or *assumed*. The state prints above the disassembly with that provenance, so an assumed value is never mistaken for something the shader itself declared. The report **mirrors `PipelineGraphicsInfo` field for field** (rasterizer, full depth/stencil, per-target blend factors and write masks, sample-rate shading, patch control points, and the ray tracing flags), so supplying everything it lists gives a whole pipeline rather than a partially specified one, and every field it reports is lowered into the pipeline that gets compiled.
- **Compute** derives completely, so its state is exact and it just runs. **Ray tracing** derives its stages and hit group from the lib, leaving only `rt.maxRecursionDepth` (a pipeline limit no shader declares) and `rt.flags` (assumed as the engine default, skip AABBs) to supply, both through `-pso-set`. **Graphics** needs state that no shader signature can carry: a render target's storage format (the signature only proves `float4` vs `uint4`), blending, MSAA, the depth attachment, topology, and how vertex locations pack into buffers.
- Rather than invent those, the command **refuses and lists exactly what to specialize**, each with why it can't be derived and which values are legal. Inventing them would compile a real but unrelated shader, which is worse than no answer. `--assume-defaults` proceeds anyway for a quick look, with every assumption printed.
- Before the driver sees the pipeline, the state is **structurally validated** against the shader (a pixel stage writing more targets than the state declares, a declared target with no format, depth state with no depth attachment, a vertex location the state has no format for), so a mismatch names itself instead of surfacing as an opaque driver error.
- **One oiSH can hold several pipelines.** Compute, graphics and ray tracing stages sitting in the same file are separate pipelines, so one is compiled (compute first, then graphics, then ray tracing) and the command says which, instead of quietly picking one and dropping the rest. Two entries of the same stage kind (say two vertex shaders) are refused rather than guessed between; use `-entry` to pick.
- **Every graphics stage the shader declares is bound**, and only the missing ends of the chain are generated. A pixel-only shader gets a vertex stand-in whose outputs mirror the pixel inputs (matching type, semantic and flat-vs-interpolated), reading its values from the app data buffer so the driver can't fold them into the pixel stage. A vertex-only shader gets a pixel stand-in that consumes every input it receives, so the vertex stage's output writes aren't eliminated as dead. A geometry-only shader gets both. Each generated stage is stated with the state, and only the shader's own stages mean anything. A lone hull or domain stage is refused, since generating the other half of a tessellation pair isn't supported yet, and a shader built against its own bindless layout can't be inspected live until a custom descriptor layout can be supplied.
- The same holds for ray tracing: **every stage in the lib is bound**, not just the raygen/miss/closest-hit trio a minimal pipeline needs, so any-hit, intersection and callable shaders are measured too. Hit shaders are paired into groups by order; with more than one of a kind that pairing is inferred and said so. The number of stages the pipeline was built from is always printed, since a driver that exposes no executables (as some do for ray tracing) would otherwise give no sign of what was compiled.
- **Tessellation and mesh/task stages aren't inspectable yet.** They compile and reflect correctly (the compiler's per-stage tests cover them), but no pipeline can be built from them here: `ETopologyMode` has no patch-list topology, which Vulkan requires whenever tessellation stages are present. A lone hull or domain stage is refused with that reason rather than attempted, and mesh/task stages aren't wired.
- `-pso-set "<path>=<value>,..."` supplies **any** field the report lists, by exactly the path it prints (it is the only override; there are no per-field flags, so there's one vocabulary and no precedence to remember): `-pso-set "blend.enable=1,blend.targetMask=1,blend.src[0]=2,rtv.format[0]=rgba16f,raster.depthBiasClamp=0.5,topology=1"`. `rtv.format` takes a texture format name (or an id), the three F32 fields (`raster.depthBiasClamp`, `raster.depthBiasSlope`, `msaa.minSampleShading`) and the three F16 sampler fields (`layout.sampler.mipBias/minLod/maxLod`) take a float literal, everything else an integer; an unknown path or an index past the field's range is refused by name rather than landing on another field. With every assumed field supplied the refusal goes away without `--assume-defaults`, and that's the intended way to see what a single PSO change does to the ISA.
- `-pso-input <file.oiSP>` replays a stored pipeline (one a previous `-pso-output` wrote, possibly edited through the oiSP tooling) over the derived one; every value it carries counts as supplied. The stored pipeline has to be the same kind (compute, graphics or ray tracing) as the one the shader forms. `-pso-set` applies after it, so a replayed run can still be tweaked.
- `-pso-output <file>` writes the pipeline the disassembly was taken from as an [oiSP](file/oiSP.md), so the exact state that produced it can be inspected (`file data`) or loaded again later. This is what makes a live ISA run reproducible: the oiSH plus the oiSP fully describe the pipeline that was compiled.
- The **descriptor layout** rides the same mechanism: it is derived from the oiSH's reflection (runtime owned registers stay the device's), every row is listed by the report as a settable path (`layout.binding.spaceSpirv[2]`, `layout.pushConstant.size`, `layout.sampler.filter[0]`), and a stored oiSP's layout (its own [oiPL](file/oiPL.md), also writable standalone) replaces the derived one wholesale on `-pso-input`, since new rows and sampler values are structure rather than a field. A pipeline whose report says `NOTE: the pipeline uses the device's default layout` derived nothing custom, and that is the exact state every OxC3 default shader is compiled against. The layout changes the ISA (descriptor sets and push constants occupy user SGPRs and root signature space), which is why a derived one that "merely" differs from the shipping one is worth overriding.

The same ISA view is available inline from `file data` on an oiSH (see below): `file data -input <file.oiSH> -asic <asic>` shows a binary's SPIR-V as AMD ISA. Because `-asic` implies viewing SPIR-V, `--bin`/`-compile-output` aren't needed; with a single binary `-entry` is optional, otherwise pass `-entry <index>`. `-asic ?` lists devices; a DXIL-only binary warns and falls back to DXIL disassembly.

Other vendors' offline compilers aren't integrated yet (view them manually for now):

- (spv or DXIL) + Qualcomm: [Qualcomm Adreno GPU Offline Compiler](https://qpm.qualcomm.com/#/main/tools/details/Adreno_GPU_Offline_Compiler).
- spv + Mali: [Mali Offline Compiler](https://developer.arm.com/documentation/101863/0804/Using-Mali-Offline-Compiler/Compiling-Vulkan-shaders).
- A vendor's shader compiler that doesn't support SM6+ isn't supported; that vendor's profiler itself does have a view for the new assembly.

## Encrypt

`OxC3 file encr -input <file> (-aes <key> | -aes-file <path> | --aes-stdin) (optional: -output <output>)`

`OxC3 file decr -input <file> -output <file> (-aes <key> | -aes-file <path> | --aes-stdin)`

Generates an encrypted oiCA file (`encr`) or restores the original (`decr`). Works on files and folders. oiCA doesn't support AES128GCM, so AES256GCM is used by default. A key is required and may come from any one of `-aes` / `-aes-file` / `--aes-stdin` (see the parameter list above); if none is given the command fails rather than writing an unencrypted file.

`OxC3 file gmac -input <file> (-aes <key> | -aes-file <path> | --aes-stdin)` computes an AES-GMAC authentication tag over the input (zero IV) without producing an encrypted file.

## Devices

The `devices` category reports this machine's hardware (distinct from the `graphics` category, which enumerates graphics APIs and adapters):

- `OxC3 devices cpu`: Shows this machine's CPU: logical cores, physical memory, how it is powered and hardware capability
  flags. On a hybrid CPU also its performance and efficiency cores, and on Windows, Linux and Android the CPUs each class's
  job queue workers are placed on. `Power` is battery or AC, and on Windows the power mode and whether energy saver is on.
- `OxC3 devices gpu`: Shows every GPU once, however many graphics APIs expose it. A value the APIs report alike is shown once,
  and one that differs or that only one API reports is marked `[Vulkan]` or `[D3D12]`. `APIs` lists the GPU's device index
  under each API, which is what `-entry` takes in `graphics devices` and the `profile gpu_` operations.
  `-graphics-api vulkan` or `-graphics-api d3d12` keeps one API.
  - Each GPU shows its name, vendor and type, driver, memory, wave sizes, highest D3D12 shader model and SPIR-V version, and
    ray tracing support. Its native group limits are informational: OxC3 shaders stay within limits every GPU supports, and
    on D3D12 they are the values D3D12 fixes for every device.
  - `--verbose` adds the LUID, the largest buffer and allocation, the buffer view alignment, and every capability by name,
    marked with its API where only one API has it and `(experimental)` where it is a preview.
  - `--measure` adds rough F32, packed F16 and F64 FMA throughput in FLOPS, the read bandwidth of memory beyond the caches
    in B/s and the cache sizes, per API, measured as the `profile gpu_` operations below do but with fewer runs.
    `unsupported on this device` means the GPU can't run that test, and `failed` names the profile that shows the error.
    It needs a build with the shader compiler.
- `OxC3 devices all`: Dumps CPU + graphics devices + audio devices in one go (handy for support / bug reports). The graphics devices are listed as `devices gpu --verbose` lists them.

## Float

Float format conversion and inspection:

- `OxC3 float convert -input <value>`: Convert a decimal value to a float format (`-type F8/F16/F32/F64/BF16/TF19/PXR24/FP24`) or, with `--fixed`, emit a fixed-point value instead of a float format.
- `OxC3 float dissect -input <value>`: Show sign/exponent/mantissa/class of a value (decimal or 0x bits) in a float format (`-type`).

## Time

Time conversion (epoch nanoseconds <-> ISO 8601):

- `OxC3 time now`: Print the current UTC time as ISO 8601 and Unix-epoch nanoseconds.
- `OxC3 time convert -input <value>`: Convert between Unix-epoch nanoseconds and ISO 8601 (auto-detected from `-input`).

## Profile

Profiles the speed of important operations that might be happening a lot or operations that might take long.

Each result is a row, `<label>: <rate> (<ms> ms)`, or `<label>: <time> each, <rate> (<ms> ms)` where what one operation costs
is the point. Rates use decimal prefixes (1 GB/s is 10^9 bytes a second) and sizes in labels binary ones (MiB, KiB). A line
that starts with two tabs is a detail rather than a result: the ratio of a GPU row to the row it names, as in `2.101x F32`,
or the sink a CPU profile prints after its rows so the compiler can't drop the work it times. `cpu_all` and `gpu_all` print
`Profile <name>` before each profile, and a `gpu_` profile prints the device before its rows.

- `OxC3 profile cast`: profiles how long casts take between F64, F32, F16 and a smaller or bigger float type. This doesn't include any additional floating point formats (only half, float and double). It does tests with normal numbers, denormalized numbers, NaNs and Infs.
- `OxC3 profile rng`: profiles how expensive Buffer_CSPRNG is (cryptographically secure random).
- `OxC3 profile crc32c`: profiles how much time a Buffer CRC32C is.
- `OxC3 profile md5`: profiles how much time a Buffer MD5 is.
- `OxC3 profile fnv1a64`: profiles how much time a Buffer FNV1A64 is.
- `OxC3 profile sha256`: profiles how fast a Buffer SHA256 is.
- `OxC3 profile aes256/aes128`: how fast AES encryption is. AES256 should be preferred though for legacy reasons the other might be used (It's about the same speed). The encryption mode is always GCM.
- `OxC3 profile memcpy`: Profiles memory copy bandwidth (Buffer_memcpy).
- `OxC3 profile memset`: Profiles memory clear bandwidth (Buffer_unsetAllBits).
- `OxC3 profile vec`: 128 bit vector throughput in operations a second: vec4f arithmetic, dot products, min and max, both
  rsqrt forms, lane extracts and transposes, a 4x4 matrix product, vec4i adds and byte swaps, and an fma streamed over the
  whole buffer.
- `OxC3 profile atomics`: the `AtomicI64` operations of `types/base/atomic.h` (`load`, `store` (an exchange), `add`, `or`,
  `and`, `xor` and `cmpStore`) in operations a second, a row for each at 1, 2, 4, and so on up to `-threads` threads (default
  every hardware thread), `-length` operations per thread (default 1048576). `contended` has every thread on one counter,
  `uncontended` one counter per thread on a cache line of its own. The atomics are the ones the build compiled. Run it on an
  idle machine.

The `gpu_` profiles measure the GPU on every device under every graphics API, so a GPU that Vulkan and D3D12 both expose is
measured through each. `-graphics-api vulkan` or `-graphics-api d3d12` keeps one API, and `-entry <index>` the device with
that index under each API, as `OxC3 devices gpu` lists them; an index no device has is an error. They need a build with
graphics and the shader compiler.

Every number is an estimate from a few short timed runs, so it varies a little between invocations. Lines are timed with
GPU timestamps, except the compile, pipeline and dispatch lines of gpu_pipeline and gpu_rtpipeline, and lines marked
`wall clock` or `(CPU)`, which are timed on the CPU's clock and so include the CPU's work and the wait for the GPU.
`unsupported on this device` means the device lacks something the line needs, named in parentheses where the profile
knows it, and `failed` is an error, printed after it, which makes the profile exit with a failure once every device has run.
On a CPU device such as WARP the numbers show how fast it emulates a GPU, so its memory and cache lines say little about
memory or caches.

- `OxC3 profile gpu_f64vf32`: F64 against F32 math throughput in FLOPS, counting two per fused multiply add as GPU vendors do.
- `OxC3 profile gpu_f32vf16`: F32 against F16 math throughput in FLOPS, where a pair of packed halves counts as two. On D3D12,
  DXC emits the halves as scalar operations, so there the row also measures how well the driver pairs them.
- `OxC3 profile gpu_int`: 32, 64 and packed 16 bit integer add, multiply, multiply add and bit operations, in operations per
  second (OPS). A packed pair and a multiply add count as two and `and, xor, shift` as three, so fused ones can beat an add.
- `OxC3 profile gpu_atomics`: summing a value from every thread, in additions per second, through atomics on a buffer
  (`global`) or groupshared memory (`group`), wave sums (`wave`) and combinations of these, which need subgroup arithmetic
  once a wave sum is involved. `wave then group then global` and `wave tree then global` are two ways to reduce a group
  before its one global add: the first waits for a group word, the second sums the wave sums with further wave sums, 2 to 4
  levels for a 256 thread group, so the wave lines compare GPUs of different wave sizes only loosely. `contended` sums
  into one address and `uncontended` into one per thread, wave or group; a GPU that merges a wave's atomics to one address
  can be faster contended. Each kernel then runs once more untimed, and its line fails unless the buffer grew by the sum of
  every thread's values.
- `OxC3 profile gpu_fixedpoint`: world positions made camera relative per second, stored as doubles, as 64 bit fixed point
  and as the packed fixed point of `@fixed_point.hlsli`, which needs neither doubles nor 64 bit integers.
- `OxC3 profile gpu_raytri`: ray triangle intersection tests per second, computed in a shader without ray tracing hardware.
- `OxC3 profile gpu_rayquery`: hardware ray queries against about 33 million triangles (one 32768 triangle mesh, instanced):
  the mesh's acceleration structure size, the BLAS and TLAS build times, then rays per second.
- `OxC3 profile gpu_texture`: texels sampled per second from a small 256 x 256 texture, in RGBA8, RGBA16f and RGBA32f
  with point and bilinear filtering (one texel per sample, as vendors count) and as gathers of the red channel (four texels
  per gather), then pixels written per second to an RGBA8 render target, plain and alpha blended.
- `OxC3 profile gpu_bandwidth`: device memory read, write and copy speed in B/s on a buffer beyond the caches, counting every
  byte read and written, then reads of 64 MiB, 4 MiB and 256 KiB, where a rise in rate shows a cache holding the working set.
- `OxC3 profile gpu_cache`: the latency of one dependent load in ns as the working set grows from 4 KiB to 128 MiB, or
  512 MiB on a dedicated GPU, and the cache sizes where latency steps up. The sizes are rough: a cache with a latency close
  to the next level's can be missed, and a step past the last cache can be address translation rather than a cache.
- `OxC3 profile gpu_sharedmem`: groupshared memory bandwidth in B/s at strides of 1, 2, 4 and 8 words between neighboring
  threads; stride 1 has no bank conflicts, so the ratios show what conflicts cost. Only a wave's lanes conflict, so narrower
  waves lose less: at 16 lanes each stride costs half, at 8 only stride 8 conflicts and at 4 none does.
- `OxC3 profile gpu_transfer`: moving data between the CPU and the GPU through OxC3's buffers, in B/s for the large rows and
  as the time each for the 4 KiB ones, a transfer's fixed cost. A copy counts each byte once, where gpu_bandwidth counts
  its read and its write, and the `CPU copy` row does no GPU work. On an integrated GPU, host and device memory are one
  memory, so the rows measure the copies rather than a bus.
- `OxC3 profile gpu_pipeline`: the median and range in milliseconds, over several compute shaders no cache can help with, of
  compiling one with OxC3's shader compiler, creating its pipeline (mostly the driver's compile) and running it twice. A
  first dispatch clearly slower than the second is compile work the driver left until first use. Then the lighting pass of
  that pipeline over a 1024 x 1024 screen with uniform inputs, timed with GPU timestamps: its time per pass in ns and its
  throughput in megapixels per second (MP/s), each the median and range over several batches of about 20 ms of passes. The
  passes of a batch are not ordered between themselves, so a GPU that overlaps them shows less time per pass.
- `OxC3 profile gpu_rtpipeline`: the same for a ray tracing pipeline and its shader binding table, without the dispatches,
  so compile work a driver leaves until first use isn't counted.
- `OxC3 profile gpu_overhead`: what an empty dispatch, a dispatch waiting on the one before and a draw without area cost
  the GPU, and what an empty command list costs the CPU: submitting it and waiting, or recording and submitting it without
  waiting, which the slower of CPU and GPU limits. The GPU lines are the least a command costs; the CPU lines include
  OxC3's own work, more in a debug build.
- `OxC3 profile gpu_raster`: a depth only shadow map pass of 1, 8, 128 and 8192 pixel triangles covering the same pixels,
  in triangles and depth samples per second; the 1 pixel rate is the primitive rate, the 8192 pixel depth rate the depth
  fill rate.
- `OxC3 profile cpu_all`: runs every CPU profile in sequence (cast, rng, hashes, aes, memcpy, memset, vec, atomics) and prints which one runs before each. It needs no GPU.
- `OxC3 profile gpu_all`: runs every `gpu_` profile above in sequence, in the order listed, with the `-entry` and `-graphics-api` it is given, and prints which one runs before each. A profile that prints `failed` on any device doesn't stop the rest; the run ends by naming the failed ones. It can take long, so narrow it with `-entry`.
- `OxC3 profile all`: runs `cpu_all` and then `gpu_all`, each as its own section, with the arguments each accepts: `-threads` and `-length` for the CPU part, `-entry` and `-graphics-api` for the GPU part. A build without graphics or a machine without a device skips the GPU part and says why, which isn't a failure; a GPU profile that fails is.

Every profile operation except the `gpu_` ones accepts `-threads` (thread count) and `-length` (work size per run; for `atomics` operations per thread, and `-threads` is its largest thread count). With more than one thread, each thread prints its own rows, then an `Aggregate over N threads` line with the bytes the threads moved together over the wall clock. That line is the number for how the machine sustains a load of all its cores; a thread's own rate is what one core does while the others are busy.

- `OxC3 profile openssl`: runs `sha256`, `md5`, `aes256` and `aes128` as above, then `openssl speed` for the same algorithms at a 16 KiB block, so one report shows whether a machine gets realistic numbers. With `-threads N`, OpenSSL runs N copies of `openssl speed` at once and its rates are summed, the same way OxC3's threads are. OpenSSL is found on the PATH; without it the OpenSSL part is skipped, which isn't a failure. Its rates are at 16 KiB blocks, and OxC3's are over the whole `-length`, so the two measure slightly different things.

### Records

`OxC3 profile record` keeps one record of `OxC3 profile all` per machine in `perf/records`, named after its OS family, its
CPU and the GPUs that aren't software, so the git log of a record is that machine's history. Run it from the root of the
checkout: the records are there, and git there names the commit.

```bat
OxC3 profile record
OxC3 profile check
```

`record` runs `profile all` five times (`-runs`) with its defaults, printing what it prints, takes each row's median and
writes the record: the OxC3 version and build, the commit (marked dirty when the tree has changes outside `perf/records`,
`unknown` without git), the OS, the CPU (`unknown CPU` where the platform can't name it, as on ARM Linux), each GPU with its
driver, the power state as `devices cpu` shows it, the runs and a note (`-note`) on why rows moved, for a change that
slows one on purpose. It first lists how the runs compare with the record it replaces, and marks a row whose runs differ by
more than the tolerance with how far apart they were. A record is only committed when its result is worth keeping.
`-records` takes another folder of records.

`check` fails at once when this machine has no record, and otherwise runs the profile the same way and compares it with the
record. When the build, OS, CPU, GPU drivers and power state
are the record's, a row that is missing or more than 5% worse (`-tolerance 0.05`) fails the check, since the same machine in
the same state should give the same numbers; a row the record marks is held to its marked spread instead, where that is more.
When any of them changed it only lists the rows that moved: a new driver or OS can be slower without OxC3 being at fault, and
whether that is worth chasing is the reviewer's call.

## Helper functions

The following helper functions provide more information about the tool and commands that are available:

```bat
OxC3 info license
OxC3 info about
OxC3 info version
OxC3 help
OxC3 help categories
OxC3 help operations -input category
OxC3 help operation -input category:operation
OxC3 help format -input category:operation:format
```

`info version` prints one line: the version, then the configuration, compiler, architecture and SIMD path of the build, such as `OxC3 3.2.108 (Release, MSVC 19.43.34810.0, arm64, NEON)`.

