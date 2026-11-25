# Proposal: shader references, oiSR pruning and test impact

Status: design proposal (2026-11-22). Nothing in the tree is built yet; a walker prototype for C and C++ exists outside
the tree and its numbers are in section 4. Decisions taken are marked **decided**.

## Problem

- oiSR records every symbol of every header a shader includes: each corpus shader through `types.hlsli` carries all of
  `mat.hlsli`, and any header edit changes every including shader's oiSR golden.
- oiSR is a declaration tree from the DXC fork's `IHLSLReflectionData`. It has no references between declarations and
  no expressions, so it can't say what a function calls or reads, nor whether a changed expression changed the shader.
- Every run executes every suite; nothing selects tests by what changed.

## 1. References and symbol hashes in the DXC fork (**decided**: extend the fork)

- The existing reflection walk records, per node, the nodes it references: calls, references to functions, statics,
  groupshared variables, cbuffer members, resources and enum values, and type uses. They come from the full AST,
  expressions included; only the edges are kept.
- Per node, a hash over the tokens the parser consumed for the whole definition, body included. That is after
  preprocessing: an inactive `#if` branch drops out and a macro counts as what it expands to, wherever it was defined
  (in the file, before an include, as a compile define or as a permutation's `__OXC_*` define). Comments and whitespace
  never reach it. The range covers initializers, attributes such as `[numthreads]` and `[shader(...)]`, `[[oxc::...]]`
  annotations, register and space bindings and semantics.
- Each binary is reflected with its own defines, since they decide what code is active.
- A macro definition is a symbol too, referenced by every node that expands it or sits under a conditional testing it.
  The hash doesn't need those edges; IntelliSense and the report naming a cause do.
- Both come out of `IHLSLReflectionData` beside the declaration tree, from the one parse it already does, so the
  IntelliSense branch can use the same data.

## 2. oiSR pruning

- Roots, chosen by a compile setting and a CLI option: the entrypoints for compiled shader sources (**decided**), the full
  tree for includes and IntelliSense (**decided**: pruning is a mode, never baked in), or an explicit symbol list.
- Kept: the roots and what they reference transitively, the containers of kept nodes, the types of kept variables and
  parameters, and the strings, types, annotations and enum values those use, with ids renumbered densely.
- All registers stay (**decided**). The references are used at compile time and stored in neither oiSR nor oiSH
  (**decided**), so pruning doesn't change the oiSR format.

## 3. oiST, the shader tree cache (**decided**: kept out of oiSH)

- An oiXX file per compiled shader in a cache directory, never packaged: per binary, its reachable symbols with their
  hashes and the edges between them; its source and include CRCs, and the compiler identity (a hash of the shader
  compiler's code, the DXC version, the compile settings). The tests and a normal compile (section 6) both use it.
- A shader is affected when a reachable symbol's hash changed, or when its reachable set or edges changed, since a new
  overload can redirect a call whose tokens didn't change.
- The CRCs come first: an input whose bytes didn't change is never reflected again; a changed one is reflected again
  (a parse, no codegen) and compared.
- HLSL statics are private to an invocation and groupshared memory is touched only by the entry's own code, so reach
  from the entry is enough within one dispatch. State that crosses dispatches belongs to the test, which depends on every
  pipeline it creates.

## 4. Test impact

The prototype reads a Ninja `compile_commands.json` of the Windows arm64 clang-cl Debug configuration with libclang.

- 512 translation units, about 27k entities and 256k edges. A cold graph build took 530 s on a quiet machine with 2
  workers; an unchanged tree refreshes in 4.4 s, one changed .c file in 7.6 s, a header with 194 includers in 171 s. A
  selection takes milliseconds.
- Edges: calls, address-taken functions, global reads and writes, types, fields, enum constants and macro expansions.
  An indirect call links to every address-taken function of its type, which over-selects across backends sharing a
  signature. Hashes are over spelled tokens; a configuration's inactive code is covered by another configuration.
- Hidden state: per test module, conservative read and write sets, keyed by struct field for a member access
  (`Platform.alloc`, not `Platform_instance`) and by variable otherwise. A write through any pointer of the type counts,
  which covers aliases; one the tool can't place (a cast, `memcpy`, a whole struct copy) writes every field of the type.
  A module depends on modules that may write what it reads, and a suite that passes one device through all its modules
  ties them together.
- Hubs are found, not listed: an entity whose change would select at least half the modules. A hub only shortens the
  report to one line naming it; a change selects its whole closure either way. The prototype finds `Platform_instance`,
  the allocator and `SHBinaryInfo` this way.
- Changes: a token diff against HEAD, so a comment-only edit selects nothing. Harness files rerun the owning suites and
  build files rerun everything.
- Selection never waits for a graph refresh, which for a header with 194 includers takes as long as the whole suite
  here. Changed tokens map onto the last graph: an edit inside a definition's body selects that entity's dependents, and
  any other edit, which may add a name or change what includers resolve to, selects every module reaching the file. The
  graph refreshes afterwards.
- Examples, of 1,050 modules: `F32_sin` selects 50 in 4 executables, `SHFile_addBinary` 253 in 5, a Vulkan backend function
  reached only through a dispatch table 98 in 2.
- The graph doubles as an index of what exists, for tools and later for retrieval by an LLM: each entity keeps its
  signature, doc comment and location, in the formats of section 5 rather than one private to the tool.

To bring it into the tree:

1. Graphs for every CI configuration, merged; one configuration misses other platforms' sources and inactive `#if` code.
2. Macros tested by `#if`, `#ifdef` and `defined()` as edges from every entity in or around the conditional block.
   libclang reports only expansions, so the tool lexes the directives itself; without them the prototype selects
   nothing for a `#define` that only a conditional reads.
3. Hidden state keyed by struct field. The prototype keys it by variable, so writing one field of `*Platform_instance`
   counts as writing all of it, and a write through another pointer isn't seen.
4. An `OXC3_TEST_MODULES` filter in the test runner that still runs each suite's setup, so selection works per module.
5. Indirect calls keyed by dispatch table field instead of by type alone.
6. Shaders through oiST once section 1 lands; until then shader files go by token diff and the corpus by bytes.

## 5. The graph's formats (**decided**: oiSR and oiST for every language)

- oiSR holds C and C++ declarations as well, with a header field naming what produced it: C, C++, HLSL or procedural.
  Registers, resources and semantics stay empty outside HLSL.
- It gains a Macro node, which HLSL uses too once the fork records macros; a pointer type class beside the spelled type
  name; and an optional doc comment tier, strippable like source locations, which HLSL hover can use as well.
- The relations, hashes, roots and input hashes go in oiST, keyed by a stable symbol key: clang's USR for C and C++,
  and the same from the fork for HLSL. oiSR node indices renumber whenever a declaration is added, so they can't
  compare old with new.
- One writer and reader, in the formats library. The walker stays Python, since libclang ships as a wheel, and hands
  its result to an `OxC3` command that writes both files; the selector moves into the CLI with them, and `OxC3 inspect`
  dumps both, which is what an index export reads.
- Once HLSL compiles with clang's own frontend, the same walker reads HLSL and the fork's additions (section 1) retire.
  libclang exposes semantics and register bindings only as unexposed attributes, so those may still need clang's own
  reflection.

## 6. Incremental compiles

A compile given a cache directory (a compile setting and a CLI option), such as a baker's or the corpus test's, keeps
each input's oiST and last oiSH there.

- An input whose source and include CRCs and compiler identity match reuses its oiSH without a parse.
- Otherwise it is reflected again, once per binary's defines. A binary whose reachable symbols, hashes and edges match,
  in declaration order, keeps its previous binary; the others compile. A library compile reruns when any binary linked
  from it is affected. oiSR and the oiSH header are always written again, since they hold source locations and CRCs.
- Debug binaries embed the source and its line tables, so they go by CRC: any byte change in a file they include
  recompiles them.

C and C++ stay with Ninja: it already skips translation units whose inputs didn't change, and the parse that would tell
a changed header's includers apart costs about what their Debug compile does. Their graph is for selecting tests.

## 7. Nightly checks

Every cache here goes stale silently: a missed edge, an unrecorded include or a stale graph gives a plausible answer
that is wrong. So each one lands with a nightly check against a clean run of the same commits, and any difference fails
the nightly, naming what was stale.

- Test selection: the full suites against the selection, plus coverage compared with the static reach set, reporting
  every missed edge.
- Incremental compiles: the corpus compiled clean against incrementally, reporting every binary that differs. An include
  the compiler didn't record shows up here, as the binaries linked from a `[shader(...)]` entry once did.
- Graphs: a cold rebuild against the refreshed C graph and every oiST, reporting each entity, hash or edge that differs.

## 8. Tests

- Fork: a comment-only edit keeps a hash; a token edit, a macro edit and a define that flips an `#if` (in the file,
  before an include or per permutation) change it; the references are right for calls, globals, statics, groupshared
  variables and types.
- oiSR: pruning keeps exactly the closure (one used and one unused header function), go-to-definition still resolves,
  and full mode matches today's output.
- oiST: an expression change, a new overload, a changed static initializer and a changed `[numthreads]` each mark the
  shader affected; a comment does not.
- Goldens regenerate once, checked with a dump that the kept symbols are a subset carrying identical data.
- Test impact: a `#define` that only an `#if` reads selects the modules reaching the code under it.
- oiSR from C: a header's declarations round-trip with their source field, macros, pointer types and doc comments.
- Incremental: a header edit recompiles only the binaries reaching the edited code, a comment edit recompiles none, a
  debug compile recompiles on any byte change, and the result equals a clean compile.

## 9. Order

1. The fork change and a DXC package bump.
2. oiSR pruning, with the goldens.
3. oiST and incremental compiles, the corpus first, with their nightly checks.
4. The oiSR additions and the oiST graph for C, then the test impact tool and the module filter, with its nightly
   check.
