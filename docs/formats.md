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

## Tags

`formats/tags` reads the metadata tags of the media formats: the common text fields, track and disc numbers,
and embedded cover art. It reads only; writing tags is a rewrite in place rather than a parse and is not covered.

- **Entry points** (`formats/tags/tags.h`): `Tags_read` reads the tags of a stream region, probing the format
  when it is not known; `Tags_readMp3` and `Tags_readFlac` skip the probe. A region with no tag at all is a
  success with an empty `Tags`, so "untagged" is not an error callers have to handle. Fields the format cannot
  carry stay NULL or 0, and the ID3v1 genre table is exposed for pickers (`Tags_id3v1Genre`).
- **MP3**: an ID3v2.3 or ID3v2.4 tag at the start, then ID3v1 at the region end filling only the fields ID3v2
  left unset. ID3v2.2 is refused rather than guessed at. A tag that is present but corrupt (version, sizes past
  the region, truncation) fails, while a single malformed frame is skipped so the rest of the tag survives. A
  v2.4 frame whose synchsafe size has the top bit set ends the frame walk there, keeping the fields read so far.
  The four ID3 text encodings (Latin-1, UTF-16 with either BOM, UTF-16BE, UTF-8) all decode to UTF-8; a
  multi-valued v2.4 field yields its first value. When the 128 ID3v1 trailer bytes overlap an ID3v2 tag, the
  trailer is skipped as corrupt: the ID3v2 result stands alone.
- **FLAC**: the metadata blocks after the `fLaC` magic. `VORBIS_COMMENT` fields map onto the same fields (keys
  case-insensitive, the first entry for a key wins), `PICTURE` blocks fill the picture array, and
  `FlacStreamInfo` optionally reports what `STREAMINFO` says. Other blocks are skipped. A leading ID3v2 tag is
  skipped and the FLAC stream after it is read; its ID3 frames are not merged into the result. `FlacStreamInfo`
  is written only on success: a failed read zeroes it.
- **Text rule**: one rule for all four ID3 encodings and for every text frame, comment and APIC description: the
  same characters are kept whatever the encoding byte says. Kept: printable ASCII plus tab, LF and CR; 0x80-0xFF
  as the Latin-1 code points they name; and every valid Unicode code point above that. Refused, and the frame
  skipped while the read continues: a control character in text, an unpaired surrogate, an odd length in UTF-16,
  invalid UTF-8, and an unknown encoding byte (4 and above). A NUL ends an ID3 text field structurally; a NUL
  inside a Vorbis comment value or FLAC picture description is invalid and refuses that comment or picture. Only
  an allocation failure fails the read.
- **Caps**: 16 MiB per ID3v2 frame or FLAC block, 32 MiB per ID3v2 tag, and `TAGS_MAX_PICTURES` (64) pictures
  per tag. Past a cap: a frame over 16 MiB inside a walkable tag is skipped like a refused frame; a tag over
  32 MiB fails the read; a tag carrying more pictures than the cap keeps the first 64 and the walk goes on.
  A FLAC block length is 24 bits wide, so it cannot pass the block cap.
- **Lifetime**: every string and picture the reader returns was allocated with the caller's allocator and is
  tracked inside the `Tags` struct; `Tags_clear` releases all of it, and a `Tags` that was read may only be
  passed to `Tags_clear`. An absent field is NULL; an absent description inside a present picture is `""`,
  which is static.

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
