# Audio ring stream (audio)

A `StreamRef` that turns a byte producer into a random-access stream: a worker thread calls the
caller's decode callback to fill a ring buffer ahead of the reads, and consumer reads are served
from the ring. The point is that reading (and decoding) the real source — a file, a pipe, a codec
— happens off the consuming thread, at production pace, while the consumer (the audio update
loop pulling WAV frames, for instance) reads at its own pace without ever touching the source
itself.

`include/audio/audio_ring_stream.h`, `src/audio/audio_ring_stream.c`.

## Life cycle

`AudioRingStream_create(decode, context, dataLength, chunkBytes, ringBytes, ...)` validates its
arguments, allocates the ring and starts the worker. The returned stream's `size` is
`dataLength`; reads past it fail out of bounds. Releasing the stream (`RefPtr_dec`) stops and joins
the worker — that is the only way the worker ends; it never exits on its own, not even when
production is done or has failed, because a later read (a seek) must be able to restart it.
`context` stays owned by the caller and must outlive the stream.

## The decode callback

`decode(context, offset, out, &written, alloc, e_rr)` must fill `out` starting at byte `offset` of
the stream's data space. It can be asked for **any** offset: every consumer seek restarts
production there, so the callback must be able to start cold (no "continue from last call" state).
`written` between 1 and `out.length` is normal; 0 ends the data early (reads needing more than was
produced fail); returning false stops production with that error, which every subsequent read that
needs those bytes reports, until a seek retries. The callback runs only on the worker thread. It
must return — consumer reads wait for production and have no timeout.

## Reads, seeks and the window

The ring holds one window `[readEnd, haveEnd)` of produced bytes. A read at the frontier waits
(unlock, sleep 1 ms, relock — the wait is a poll, not a spin) until the worker produces the bytes.
A read outside the window — a seek forward or back, a loop wrap — resets the window to the read's
offset and restarts production from there; a generation counter makes the worker discard the result
of a decode that was in flight when the seek happened, so stale bytes never enter the new window.
A read longer than the ring is served in ring-sized pieces: each piece copied advances `readEnd`,
which frees the space behind it, and production slides after the read.

One consumer at a time. Reads serialize on the spin lock, and two concurrent readers would each
reset the other's window.

## Errors and end of data

A decode error is stored in the ring and handed to every read that needs the missing bytes (the
error object is copied out verbatim). After a seek the stored error is cleared and production
retries — a transient source failure can succeed on the retry. When production ends early
(`written == 0`) reads past the produced end fail with an invalid-state error distinct from a decode
error, and out-of-bounds reads fail before touching the ring.

## Testing

`src/audio/test/interface/test_audio_ring_stream.cpp` runs in the audio interface suite; the ring
tests need no device at all. The test file's header lists every row it covers.