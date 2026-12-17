# OxC3 formats (id: 0x1C33)

OxC3 formats reads and writes files: the third party formats an application meets (images, meshes, audio) and
OxC3's own binary formats, which the runtime, the shader compiler and the CLI are built on.

This page is a map, not a reference. The API of a format is its header under `include/formats/<format>/` (plus the
C++ wrappers `bmp.hpp`, `hdr.hpp`, `obj.hpp`, `ply.hpp` and `oiSH.hpp`), and the byte layout of OxC3's own formats is
its spec under [file/](file/). How complete each format is (read, write, encryption, known gaps) is kept in one place,
the [Formats table in STATUS.md](../STATUS.md#formats).

## How the formats behave

- **Streams in, streams out.** The codecs take a stream and produce one, rather than a whole file in memory. A
  reader that has to unpack (HDR's RLE scanlines, a mesh's faces) hands the result on in pieces, so a large file
  is never held whole twice. A convenience wrapper that does materialize a buffer says so.
- **Refused, not repaired.** A file outside what a reader supports fails with an error naming why, rather than
  loading as something close to it.
- **Limits are checked before allocating.** Headers claiming sizes no real file has are rejected up front.
- **Offsets move only on success.** A writer that takes its offset by pointer advances it only when the whole write
  succeeds, the size-only call without a stream included, so a caller can retry or report from where it started.

## Third party formats

| Area | Formats | What they are for |
| --- | --- | --- |
| Images | BMP, DDS, HDR, JPEG | BMP for 8-bit BGRA dumps; DDS for GPU ready textures in the modern DXGI formats, block compressed BC4 to BC7 included; HDR (Radiance RGBE) for environment captures in linear radiance; JPEG for photographs: baseline T.81 decode with 1x to 8x scaling, see the JPEG section below |
| Meshes | OBJ, PLY | Both read into and write out of the flat mesh form in `types/mesh`: a position, a packed normal and a uv per vertex, and a triangle list. PLY is ASCII or binary in either byte order. A binary PLY with a fixed stride vertex element can also be read on a `JobQueue` (`Ply_readParallel`), splitting the vertex and face records into chunks that decode in parallel and merge into the same bytes `Ply_read` would have produced; ascii, `ComputeNormals`, `QuantizePositions` and a few header shapes a BLAS source rarely has stay on the single pass |
| Audio | WAV | Wave audio, its chunks found by walking the file through a stream rather than loading it whole |

A mesh file may carry more per vertex properties than the flat form holds. Those are parsed past and dropped, so
reading and writing a file back gives its geometry, not the file.

## JPEG

`formats/jpeg` decodes baseline JPEG (ITU-T T.81 / ISO/IEC 10918-1 baseline system: sequential DCT, 8-bit
precision, 8x8 blocks) into texture ready pixel buffers: gray and YCbCr, sampling factors 1 through 4 (4:4:4,
4:2:2, 4:2:0 and everything else the sampling factors express), restart intervals, FF00 stuffing and JFIF
density. Progressive and extended sequential streams, 12-bit precision and more than three components are
refused rather than approximated.

- **Entry points** (`formats/jpeg/jpeg.h`): `Jpeg_readInfo` walks the markers only as far as the frame header
  and returns dimensions, component count, the texture format the decode will produce and the JFIF density
  converted to pixels per metre; `Jpeg_decode` returns the whole image in one row-packed buffer, RGBA8
  (alpha 255) or R8 for gray, top row first. `Jpeg_decode` refuses a non-empty `pixelsOut`: the caller must
  hand over an empty or null Buffer.
- **Scaled decode** accepts denominators 1, 2, 4 or 8. Reduced transforms still read the entire scan.
  `JpegInfo` reports both the scaled size `ceil(full/scale)` and the full size.
- **Color semantics**: chroma is nearest-neighbor replicated (plain, non-fancy upsampling) and YCbCr to RGB
  uses the spec's integer equations, matching the libjpeg-turbo configuration the goldens come from.
- **Coverage**: 7 generated fixtures (gray, 4:4:4, 4:2:2, 4:2:0, 4:4:0, 4:1:1, restart interval, quality
  30..95) decode at all four scales and compare bit for bit against CRC32C digests taken from the system
  libjpeg-turbo at authoring time, independent of this decoder; hand-built streams pin DC prediction, restart
  reset, DC clamping and the reduced kernels; malformed and unsupported streams are refused with an error
  naming why, and a deterministic mutation pass over the scan bytes is the sanitizer-build tripwire.

## OxC3's own formats

All of them are [oiXX](file/oiXX.md) formats and share its header conventions: a magic number, a version, sized
fields that take the smallest width their values fit, AES-256-GCM encryption where a format allows it, and a
compression field that is reserved but not yet implemented.

| Format | What it holds |
| --- | --- |
| [oiCA](file/oiCA.md) | An archive of files and folders, like a zip. Also what the virtual file system mounts, so an application's resources can ship inside its binary |
| [oiDL](file/oiDL.md) | A list of data entries, strings or buffers. The building block other formats use for their name tables |
| [oiSH](file/oiSH.md) | Compiled shaders: SPIR-V and DXIL binaries per entrypoint, with the reflection a runtime needs to bind and validate them |
| [oiSB](file/oiSB.md) | The layout of a shader buffer (structs, members, offsets), usually embedded in an oiSH |
| [oiSR](file/oiSR.md) | A shader's source level symbols (functions, types, resources, locations), for editor tooling |
| [oiPL](file/oiPL.md) | A pipeline layout without a device: bindings, the push constant range and baked samplers |
| [oiSP](file/oiSP.md) | Pipelines: the state around a shader, recording for each field whether it was proven, supplied or assumed |
| [oiPC](file/oiPC.md) | A device's pipeline cache: the driver's compiled pipelines and their code sizes, for the application to store between runs |
| [oiBC](file/oiBC_chimera.md) | Chimera, a compiled intermediate format. Specification only, not implemented |

`gfx_util` holds the graphics vocabulary several of these store (register types, spaces, bindings), so no format
has to include another to name a value.

Texture formats (the channel layout of a texture's texels) are types rather than a file format, see
[types.md](types.md).

## Trust model

The checksums of the oiXX formats detect corruption, not tampering. oiSH carries a CRC32C over its
contents and a read rejects a mismatch. oiDL reserves a CRC32C or SHA256 hash for compressed and
unencrypted files, but writes and checks none yet, since oiDL has no compression. oiSB serializes no
checksum. All of them are unkeyed, so an edit can recompute them.

Only AES-256-GCM encryption authenticates. An encrypted oiCA authenticates its header as additional data,
and its file table and contents under keys derived from the archive key. Every chunk of an encrypted
oiDL carries its own tag. Outside such encryption nothing is authenticated, and an untrusted oiSH is
never safe to load.

Readers still treat every input as untrusted and bounds check before allocating, because a matching
checksum says nothing about what a file was made to do.
