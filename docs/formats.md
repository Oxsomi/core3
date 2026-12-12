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

## Decoding

`formats/decode` picks the decoder for a media format rather than hard-coding one at the call site. It covers the
formats whose samples the application plays (audio now, video later), and it is separate from the readers above:
those parse one format both ways, this one chooses between implementations of many.

- **Probing** (`formats/decode/decode_format.h`): `DecodeFormat_probe` identifies a format from its leading bytes
  and `DecodeFormat_probeStream` reads what it needs from a `StreamRef`. It reads magics only, and an ID3v2 tag is
  skipped so a tagged MP3 and a tagged FLAC get different answers. Identification is not validation: `EDecodeFormat_Unknown`
  is a result, and a recognized format is still fully parsed when it opens.
- **Preference order**: formats with decoders of our own (WAV, MP3, FLAC, PNG, JPEG) use our own code first on
  every platform, so output and behaviour are the same everywhere, and the OS decoder is only a fallback. Formats
  we do not own prefer the OS decoder first, then an extension. `DecodeFormat_backendOrder` spells the order out;
  `DecodeAudio_findBackend` applies it.
- **Audio** (`formats/decode/decode_audio.h`): `DecodeAudio_open` opens a stream (probing it when its format is
  not known) with the backend the order picks, and reports sample rate, channels, duration and frame count.
  Every backend produces interleaved F32 in [-1, 1], read forward with `DecodeAudio_readFrames` (0 frames is the
  end), with `DecodeAudio_seekFrame` where the backend can seek. The WAV backend reads any PCM or float layout
  `WAV_read` accepts and converts per sample with `WAVFile_cvt`. A decoder reports its channel count and does not
  downmix; downmixing to what an audio device takes happens at the audio boundary.
- **Backends** are small const C ABI tables (`DecodeAudioBackend`) with an interface version and a capability
  query. The built-ins are a compile-time table; extension backends will join it through the core3 extension
  registry.

WAV is the only backend so far. MP3, FLAC, PNG, JPEG, MP4 and Matroska are only probed today: the probe already
recognizes them, but opening a recognized format without a backend fails with a clear error.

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
