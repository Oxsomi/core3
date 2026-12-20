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
| Images | BMP, DDS, HDR | BMP for 8-bit BGRA dumps; DDS for GPU ready textures in the modern DXGI formats, block compressed BC4 to BC7 included; HDR (Radiance RGBE) for environment captures in linear radiance |
| Meshes | OBJ, PLY | Both read into and write out of the flat mesh form in `types/mesh`: a position, a packed normal and a uv per vertex, and a triangle list. PLY is ASCII or binary in either byte order. A binary PLY with a fixed stride vertex element can also be read on a `JobQueue` (`Ply_readParallel`), splitting the vertex and face records into chunks that decode in parallel and merge into the same bytes `Ply_read` would have produced; ascii, `ComputeNormals`, `QuantizePositions` and a few header shapes a BLAS source rarely has stay on the single pass |
| Audio | WAV | Wave audio, its chunks found by walking the file through a stream rather than loading it whole |

A mesh file may carry more per vertex properties than the flat form holds. Those are parsed past and dropped, so
reading and writing a file back gives its geometry, not the file.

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

## Inflate

`formats/inflate` is the DEFLATE/zlib decompressor (RFC 1951 and 1950). It is allocation-free: the
caller sizes and owns the output buffer.

- **Entry points** (`formats/inflate/inflate.h`): `Inflate_inflate` takes a raw DEFLATE stream;
  `Inflate_zlib` wraps it with the 2-byte zlib header (method, window, FCHECK, preset dictionary
  refused) and the Adler-32 trailer check.
- **Coverage**: stored, fixed-Huffman and dynamic-Huffman blocks, all code-length encodings (repeat
  16/17/18), canonical table builds with the oversubscribed and incomplete-table rules of the spec
  enforced; a truncated stream, a bad block type, a bad Huffman table or an output that would
  overflow the caller's buffer is an error, not a partial success.
- **Shape**: a 64-bit bit buffer feeds a 9-bit primary Huffman table, with a second lookup for the
  10..15-bit codes; one table build per dynamic block, the fixed tables once per stream. Matches at
  distance >= 8 copy eight bytes at a time, the whole copy bound-checked once.
- **Checksums**: Adler-32 is verified against the trailer; the check covers the whole output,
  matching zlib's own behaviour. It runs through `Buffer_adler32`, on `I32x4` on SIMD builds and
  portable scalar code elsewhere.

## PNG

`formats/png` is the PNG decoder (RFC 2083 / ISO/IEC 15948). It decodes to a row-packed pixel
buffer in the `ETextureFormatId` the header names, allocated by the passed allocator and freed by
the caller.

- **Entry points** (`formats/png/png.h`): `Png_readInfo` returns dimensions, bit depth, color type,
  interlace, gamma, pHYs and the texture format the decode will produce, from the signature and IHDR
  alone (plus gAMA/pHYs when they precede the first IDAT); it does not decode pixels. `Png_decode`
  returns the whole image in one buffer in that format (`ETextureFormat_R8/RG8/RGBA8` or the 16-bit
  twins, indexed resolved through PLTE), and refuses a `pixelsOut` that already holds data: it must
  be empty or null on entry.
- **Validation**: signature, chunk CRCs, chunk ordering (IHDR first and once, PLTE before the first
  IDAT and never for gray types, tRNS after PLTE for indexed and never for gray-alpha/RGBA, IDAT
  chunks consecutive, IEND last with length 0 and nothing after it), length and value bounds on IHDR
  fields, the legal depth/color-type combinations of the spec, exact tRNS lengths (2 bytes for gray,
  6 for truecolor) with a second tRNS refused, PLTE no longer than 2^bitDepth entries, the inflate
  output size against the expected filtered size, and the zlib stream must use every IDAT byte
  (`Inflate_zlibConsumed`), so data after it is refused. At decode time a palette index at or past
  the PLTE entry count is refused. Unknown critical chunks are an error; unknown ancillary chunks are skipped.
- **Limits**: the filtered image may never exceed 1032 times the total IDAT bytes, since DEFLATE
  expands at most about 1032:1; a tiny hostile file cannot make the decoder request gigabytes of
  pixel and intermediate buffers up front. Larger declarations are refused before any large
  allocation.
- **Coverage**: color types 0/2/3/4/6 at bit depths 1/2/4/8/16, non-interlaced and Adam7 (the seven
  passes are decoded and scattered per the spec's interlace pattern), all five filter types, tRNS
  mapped into the output alpha (gray to R/RG, indexed resolved against the palette, raw-value compare
  for sub-8-bit depths), 16-bit inputs kept 16-bit and sub-byte grays scaled up with the spec's
  0->0 / max->255 replication.
- **Bit-exactness**: 33 generated fixtures (a matrix over depth and color type, plus filter,
  interlace, palette, tRNS, multi-IDAT and ancillary-chunk cases) are compared against the expected
  bytes computed in the committed generator; 48 corrupt files must be refused and 4 header-only
  fixtures pin `Png_readInfo`. A deterministic mutation fuzz pass (single-byte XORs with repaired
  chunk CRCs, over both the compressed IDAT bytes and the filtered stream re-wrapped as stored
  blocks) sends every fixture through the accept and reject paths; it is the tripwire for
  memory-safety regressions under sanitizer builds.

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
