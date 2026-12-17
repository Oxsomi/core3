# Text index (formats/store)

An in-memory inverted index over U64-keyed documents: token, phrase and prefix search with
positions. The docIds are whatever the caller uses; the index copies the text it needs (the
folded tokens) during add and keeps no reference to the documents. It is not persisted: it is
fast enough to rebuild from the documents at open. The index is not thread-safe and is owned by
whoever calls.

## Life cycle

`TextIndex_init`, then `TextIndex_add` per document, then `TextIndex_build` once, then queries.
Adding after build is refused (the index is frozen; a document whose content changes needs a new
index, there is no remove), querying before build is refused, and building twice is a no-op. An
absent or empty text adds nothing, which is not an error. Adding is also refused when a size
would pass U32_MAX. A query that matches nothing succeeds with an empty result list. A failed add
leaves the index exactly as it was, so the same add can be retried; a failed build is repeatable:
the next build clears whatever the failed one left behind.

## Tokens and positions

A token is a maximal run of token characters: the ASCII alphanumerics and every code point
>= U+0080. unicode.h offers no letter or digit predicate, so every non-ASCII code point counts
as a token character. ASCII punctuation and whitespace separate, and an invalid UTF-8 byte
separates too: it can fold to nothing, so it cannot join a token. Every code point of a token is
folded with UnicodeCodePoint_caseFold at add and at query, so a token's length is the folded one
and can differ from the input's.

A position is the token's index within its document, starting at 0. A docId may be added more
than once: both texts land on one document and the position count continues across them, so a
phrase can match across two adds. The caller that owns the ids indexes changed content into a
fresh index.

## Structure and queries

The dictionary is sorted byte-lexicographically by folded token, postings ascend by docId, and
positions ascend strictly inside a posting; all three are invariants the tests assert.

- `TextIndex_findToken`: the query is tokenized like a document; a query of more than one token
  is refused with an invalid parameter, and an empty or NULL query matches no document. One
  binary search, then the posting run.
- `TextIndex_findPhrase`: the query is tokenized the same way as indexed text; every term must
  exist, the rarest posting list is walked, and a document matches only where the terms sit at
  consecutive positions (a document holding all the words in the wrong order does not match).
  A single-word phrase is a token search; a phrase without tokens matches nothing.
- `TextIndex_findPrefix`: a lexicographic range in the dictionary; an empty prefix matches every
  document that holds any token. Documents come back unique and ascending.

All queries fold their text exactly like indexed text (a NULL query counts as an empty one). On
success the caller-owned `outDocIds` holds exactly the result ids, ascending, previous content
replaced; an empty result is success, not "missing", and the caller frees the list. A refusal
leaves `outDocIds` exactly as it was; a NULL `outDocIds` is refused.
