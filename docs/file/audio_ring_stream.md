# Audio ring stream

An audio ring stream lets one consumer read decoded bytes while a worker fills a buffer ahead of it.
The consumer can read more than the ring holds in one call. Each piece it consumes frees room for the next.

## Creating and releasing a stream

Use `AudioRingStream_makeType` with the same allocator passed to `AudioRingStream_create`.
Supply a decoder, its context, the total decoded byte count and an empty stream output.
A zero chunk size selects 64 KiB. A zero capacity selects four chunks. An explicit capacity must hold
at least two chunks, and a chunk above `U32_MAX / 4` bytes needs one. Reads beyond the decoded length
fail before touching the ring.

The caller owns the decoder context and must keep it alive until the last reference is released.
Releasing that reference stops and joins the worker, including when a decode has failed.

## Decoding and seeking

The worker calls the decoder with a byte offset and a writable span. It may request any position,
so the decoder must be able to start at that offset. Report how many bytes were written, up to the
span length. Returning zero bytes before the declared end fails reads that need further data.
If the decoder reports an error, the consumer can still read bytes that were already produced.
Reads that need missing bytes receive the stored error.

A read outside the buffered range starts a new range at the requested offset and clears any stored error.
The worker discards a pending result from the previous range. Use one reader at a time.
When it needs data the reader releases the lock, sleeps for one millisecond and checks again.
Reads have no timeout, so the decoder must return.
