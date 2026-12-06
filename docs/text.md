# OxC3 text (id: 0x1C36)

OxC3 text draws glyphs on the CPU: a TrueType (sfnt) parser, a quadratic outline rasterizer with
exact area coverage, and a glyph atlas that caches rasterized coverage for reuse. Everything here
is deterministic integer math: the same input renders bit-identically on every platform and
compiler.

This page is a map, not a reference. The API of a part is its header under `include/text/`, plus
the C++ wrappers `truetype.hpp`, `raster.hpp` and `atlas.hpp`. Maturity and known gaps live in
the [Text table in STATUS.md](../STATUS.md#text).

## How the parts behave

- **Refused, not repaired.** A font outside what the parser supports (CFF flavored, a cmap it
  cannot use, lying table offsets, unsupported component attachment) fails with an error naming
  why, rather than rendering something close. Glyph ids that fall outside the font map to
  .notdef.
- **No floats anywhere.** Raster coordinates are 16.16 fixed point (I64 math); quadratic curves
  are stepped by an exact integer conic DDA to a deviation bound of 1/64 px. Results are
  therefore bit-exact across platforms.
- **Limits are checked before allocating.** Raster sizes and coordinates are bounded
  (`RASTER_COORD_LIMIT`); font parsing reads nothing outside the sfnt image it was given.
- **No hinting.** Coverage and metrics are unhinted; grid-fitting is out of scope. Kerning is
  format 0 pairs only; there is no GPOS/GSUB shaping.
- **The atlas never evicts.** Pages grow up to `maxPages`; a full atlas reports failure and the
  caller resets or grows it.

## The parts

| Part | Header | What it is for |
| --- | --- | --- |
| TrueType parser | `text/truetype.h` | sfnt table directory, cmap formats 4 and 12, hmtx advance and left side bearing, glyf simple and composite glyphs into a `RasterPath`, kern format 0 pairs |
| Rasterizer | `text/raster.h` | lines and quadratic beziers into R8 coverage (0..255); a pixel's coverage is the absolute value of the path's net signed area inside it, row 0 at the top |
| Glyph atlas | `text/atlas.h` | square R8 pages with shelf packing and padding between slots, plus a key -> placement hash set; `GlyphAtlas_key(fontId, glyphId, sizePx)` builds cache keys |

## Testing

The suite builds a fully synthetic TrueType font in memory (`src/text/test/test_font.cpp` is a
real sfnt writer), so no licensed font bytes are anywhere in the tree. The render tests pin the
pixels the rasterizer must produce with analytic rows derived by hand from the path geometry -
exact areas of the square, circle and quad-square glyphs - rather than with tables read back from
the renderer, so re-rendering cannot quietly redefine what is expected.