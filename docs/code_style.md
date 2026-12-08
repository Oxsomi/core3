# Code standard

## Project structure

The following project structure should be used:

```cmake
src/<module>/*.c 	# Source files, per module (types, platforms, formats, graphics, ...)
src/<module>/test/*.c	# (Unit) Test files, next to the module they test
include/<module>/*.h	# Public headers, mirroring src/<module>
docs/*.md			# Documentation markdown files
tools/*.h,*.c		# Tools used to build the project
*.h.in				# Configurable project files (prebuild)
CMakeLists.txt 		# CMake
README.md			# GitHub project description
LICENSE				# How the project may be used
.github				# Things like GitHub CI pipeline
.gitignore			# Things like builds files to ignore
```

the files should be lower_snake_case and of course src, include, docs, tools can all have subdirectories, named the same way.

## Forward declaring / includes

All types that aren't used in struct definitions should be forward declared instead of included. This reduces compile time and keeps all direct dependencies clear (all typedeffed structs should be at the top of the file). If these functionality is needed, the include should be added in the source file. Enums can be typedeffed as following: `typedef enum E<x> E<x>; ` and struct as `typedef struct <x> <x>;`.

Only big types (more than ~32 functions) should have their own include file. Smaller helper functions can be included in other files, but can also have their own include file if future functionality might push it over this limit, or if it has no other include file it could logically belong to.

Use `#pragma once` unless there is a clear reason not to do so (such as unsupported in tooling for .hlsli, or a specific compiler path). If #pragma once can't be used, use clear and consistent names (e.g. PROJECT_HEADER_NAME_H) and don't mix the two.

## Types

Structs/types should be PascalCase, while enums should be EPascalCase (e.g. EMyValues).

Our standard types such as `Bool, U<x>, I<x>, F<x>` should be used instead of C types (e.g. U32 = unsigned 32 bit int, I32 = signed 32-bit int, F32 = IEEE754 single precision float). With exclusion of library code that is required to use custom typedefs/C types. This is because the sizes of C datatypes aren't standardized; a long is 32-bit on windows but isn't on certain platforms. Even though Bool works the same on the various platforms, it is named to be in line with the rest of the project. This is of course also true for all other types, since they might have platform specific optimizations (such as custom hash functions per platform, etc.).

Structs should use the syntax `typedef struct T { } T;` to ensure clean code.

`void*` should be avoided if possible; but sometimes they are needed.

_malloc_ and _free_ shouldn't be used if the goal is a cross platform application. There might be a custom allocator that's required for the platform to run properly. And using the same allocator as our STL can make debugging tools (in the future) easier.

## Functions

Empty parameter lists are written `f()`, never `f(void)`.


No inline should be used; aside from short two/four liners. This is useful to provide a clean overview of the functionality and reduce compile time.

C "Member functions" should be using ClassName_functionName. This makes it clear that it's either a helper function or a member function. Using direct structs `T t` instead of `const T *t` is recommended only if the struct isn't too big (16+ bytes) to be copied, though the compiler might inline. Data passed that is const should be marked as such. The only exception is for example string (24-byte or <=32 bytes) where extremely simple helper functions are allowed to pass by value.

If a function has more than 4 parameters (excluding Error/Allocator), consider if it should have a struct as initializer. If not, make sure to reserve a newline per parameter to make the function easier to read:

```c++
void myFunction(U8 x, U16 y, U32 z, U32 w);     // Correct

void myFunction(                                // Incorrect, prefer a custom struct for U8,U16,U32,U64
	U8 x,
	U16 y,
	U32 z,
	U64 w,
	U8 x0,
	U16 y0,
	U32 z0,
	U64 w0
);

Bool myFunction(                                //Correct, easily readable.
	MyClass test1,
	U64 value,
	U32 otherValue,
	Allocator alloc,
	T *myOutput,
	Error *e_rr
);
```

If a function allocates; it should be a) suffixed with an x or b) include an allocator and a pointer to the result at the end of the parameters. An x suffix indicates that it uses the Platform_instance's allocator will be used to allocate. If a function can fail, it returns `Bool` (true on success) and takes `Error *e_rr` as its last parameter, after the outputs. `e_rr` may be NULL.

Don't expose internal helper functions in the header file. Only use them in the source file. If this helper function is needed by multiple dependencies, document who is allowed to use it.

Early returns should be preferred over nested ifs. Functions should use the checks & execution patterns; validate first and then execute.

If a function is swapped out based on architecture or platform, it should be marked as `impl`. This indicates that if a new architecture or platform is implemented, it requires a new version of this function.

Library code prints through `Log`, never the printf family. Below `types/container`, where `Log` is out of reach, that is `Log_write` and `Log_writeFormat` (`types/base/log_write.h`), which never allocate. Formatting into a stack array is `CharString_formatFixed` (`types/base/string_base.h`) and into an allocation `CharString_format`. check_style allows the printf family only in `types/base/string_base.c`, which every other formatter builds on, and in the web test runner, whose stdout protocol has to stay undecorated.

## Variables

Both struct and local variables should use lowerCamelCase. Constants/externs and statics should use UPPER_SNAKE_CASE (though if it belongs to a type (enum or struct) it can have the typename prefixed before the constant name (e.g. EMyEnum_A).

## Error handling

Always validate inputs to a function if that function is going to be generic or you're dealing with user input.

Error is the standard struct that holds the error code and optionally callstack. A fallible function returns `Bool` and fills the trailing `Error *e_rr` on failure (see ARCHITECTURE.md, "The error-handling idiom"). The caller can pass NULL when it only cares about success. It also allows easy "rethrowing" by propagating the failure of a callee, whose `e_rr` is already filled, without touching it.

In the C++ wrappers (`include/**/*.hpp`) a Bool parameter of a wrapper function is declared `BoolArg` (`types/base/bool_arg.hpp`) rather than `c::Bool` or `bool`; only callback signatures that the C side invokes keep `c::Bool`. A pointer converts to bool silently, so with a plain Bool directly before a defaulted `e_rr`, a call that leaves the Bool out binds `e_rr` to it, flips the flag and loses the error. `BoolArg` only accepts a bool, so that call fails to compile; check_style rejects a Bool parameter directly before an `Error *` in a C++ header.

To handle cleanup code, use the following:

```c
Bool MyThing_frobnicate(MyThing *t, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;                           //Exact name, the macros use it
	MyResult myResult = MyResult_createNull();      //Init everything that clean frees to NULL or empty struct

	if(!t)
		retError(clean, Error_nullPointer(0, "MyThing_frobnicate()::t is required"));

	gotoIfError3(clean, MyResult_createx(x, &myResult, e_rr));

	... //Other code

clean:
	MyResult_freex(&myResult);
	return s_uccess;
}
```

`retError(label, Error_x(...))` records the error, sets `s_uccess = false` and jumps; `gotoIfError3(label, call)` jumps when a callee returned false. Both go to the one `clean:` label, which runs on success and failure alike, so it has to be safe on everything that was never created. Never `return` early after something was allocated, and never dereference `e_rr` (it can be NULL; a failed callee already filled it). If you hand ownership of a result to the caller on success, move it out (set your local back to null) before clean, so the free in clean is a no-op, or free it conditionally on `!s_uccess`.

Feel free to cleanup the variables that you don't need at any point throughout the function. These structs/types should be automatically reset on free (to prevent use after free), so freeing the same variable (provided it isn't restored to an invalid object) is perfectly fine. If an error can occur between the free and create, it should be freed by the clean label.

If a function cannot report an error (no `e_rr`) but can still fail, document clearly what value it returns on fail.

## Formatting

Lines should be a maximum of 128.

Width is measured in COLUMNS, not characters: a tab advances to the next multiple of the tab width, so a
line indented with two tabs is already at column 8. Any tool that enforces or emits within the limit has to
measure the same way; `len(line)` understates an indented line by three columns per leading tab and lets it
past. This has bitten twice, first in check_style itself and then in generate_hpp.py, which emitted wrapped
signatures that check_style then rejected and that no edit to the generated file could fix.

Curly braces align to the end of a line.

Pointers align to the right (unfortunately C declares they belong to the variable to the right, not the type itself). The only exception being casts, where it does belong to the type.

C casts have a space after the type: `(U64) value`, `(MyType*) ptr` and `(MyType) { 0 }`.

There should be spaces between operators. E.g. `x + y` and not `x+y`.

Use brackets around operators that aren't in PEMDAS such as bitwise operators.

Switch cases are indented.

Preprocessor blocks indent what they hold: every line inside an `#if`, `#ifdef` or `#ifndef` block, in each branch of an
`#else` or `#elif` and including the directives nested in it, is deeper than the block's directive. A guard without
`#else` or `#elif` that runs to the end of the file leaves the file flush, since it is the file's own condition.

A label sits one indent left of the code it labels, so a `clean:` inside a preprocessor block can sit at the block's
directive.

Using tabs instead of space; spaces are only for formatting if the alignment is slighly off (a few characters). Line width is 4 by default, but could be configured manually.

Using LF instead of CRLF.

Separate a group of local declarations from a following `if`, `for` or `while` in the same block with a blank line.
Related declarations can stay together:

```c
const U64 count = List_length(values);
const U64 capacity = List_capacity(values);

if(count == capacity)
	return false;
```

A `for` or `while` whose header and single statement share one line is a short body, not a check, and can follow the
declarations directly:

```c
MAT_TYPE m = MAT_NAME(zero)();
for(U8 i = 0; i < 4; ++i) m.v[i] = MAT_NAME(transform)(b, a.v[i]);
return m;
```

Blank lines between logical steps depend on the surrounding code. Short bodies can stay compact; braces do not
require blank lines immediately inside them:

```c
do {
	digits[count++] = (C8) ('0' + exponent % 10);
	exponent /= 10;
} while(exponent);
```

A function body with no blank line inside it opens right after its `{`. A body that has blank lines inside keeps the
blank line under its brace:

```c
static Bool Buffer_isAligned(const Buffer *buf) {
	return buf && ((buf->lengthAndRefBits >> 61) & 1);
}

static U64 Slots_count(const Slots *slots, U64 stream) {

	U64 count = 0;

	for (U64 i = 0; i < slots->length; ++i)
		count += slots->arr[i].stream == stream;

	return count;
}
```

A comment inside a body follows a blank line, since it describes the code after it and not the code before it. No blank
line is needed where one would split a construct: right under an opening brace or an `#if`, `#elif` or `#else` line, under
a `case` or label, between the items of a wrapped call, condition, enum or initializer, when the comment continues the
trailing comment above it, and for a fallthrough marker, the TODO or last comment under a stub's `(void)` casts,
commented out code, the first line of an unbraced body and anywhere in a preprocessor branch that holds no blank line:

```c
U64 count = readCount(stream);

//Skipped children keep their slot, so the table is never shorter than the stream
for (U64 i = 0; i < count; ++i) {
	//No blank line under the brace
	slots[i] = readSlot(stream, i);
}
```

When a call's arguments wrap, the closing `)` starts a line at the indent of the line that opened it.
The arguments sit one level deeper. Nested closing parentheses can share that line:

```c
gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
	deviceRef, EDeviceBufferUsage_ASExt, EGraphicsResourceFlag_None, NULL,
	&blas->base.name, compactedSize, &blas->base.pendingCompactBuffer, e_rr
));
```

A nested call's closing line can also finish the surrounding expression or carry the remaining outer
arguments and closing parentheses:

```c
Test_assert(test, "mat ortho near maps to 1", F32_abs(
	F32x4_z(F32x4x4_transformPoint(ortho, F32x4_create4(0, 0, 0, 1))) - 1
) < 1e-5f);

gotoIfError3(clean, dxCheck(deviceExt->residencyFence->lpVtbl->SetEventOnCompletion(
	deviceExt->residencyFence, value, NULL
), e_rr));
```

When only a nested call's arguments wrap, keep the condition on the call's opening line and group the
closing parentheses. This also applies when the opening line includes a logical prefix:

```c
if(Buffer_length(r->attributes) && !MemoryStream_createFromBufferRegion(
	Buffer_createRefConst(r->attributes.ptr, Buffer_length(r->attributes)), 0, Buffer_length(r->attributes),
	EMemoryStreamFlags_None, &type, &attributes, &t->err
))
	goto clean;
```

When the condition itself wraps across operands, put `if (` alone on its line, each operand one level
deeper, and the `)` back at the `if`'s indent. A call nested in an operand closes on its own line as well,
which keeps the operand and its `&&` on one line.

```c
if (
	Test_assert(t, "createTlas", dev.createTlas(
		ERTASBuildFlags_DefaultTLAS, &inst, 1, "Test TLAS", tlas, true, e_rr
	)) &&
	compactAndRun(t, dev, blas, "compact")
)
	return false;
```

`src/tools/check_style.py` checks cast spacing for recognized types, declaration/control-flow separation, wrapped
call/condition layout, the preprocessor block indentation, the blank line before a comment paragraph and the opening of a
function body. Shaders (`.hlsl`, `.hlsli`, `.hlsl.disabled`) are held to every rule except the C only ones (the file path
comment, the platform headers, the banned symbols, the C++ rules and the duplicate name check), `#pragma once` applying to a
`.hlsli` only, plus three of their own: no mixed line endings, no dash used as punctuation in a comment (`word - word`,
write a colon, comma or parentheses) and no `(void)` parameter list. The spacing checks ignore comments, strings and
preprocessor directives, including continued macros, and leave ambiguous syntax for review. They do not choose logical
groups or add padding inside braces. The accepted and rejected examples in `src/tools/test_check_style.py` run with the
style build target and as `OxC3_style_test` in CTest.

Python files (`*.py`) get two rules of their own. A comment takes a space after its `#`, except the shebang and an empty
`#` (rule 31). In a body of four or more statements, a block, a comment paragraph and a statement after a block have a blank
line above them (rule 32), and a body of three or fewer statements stays compact. `check_style.py --fix-python` makes both
changes in place and changes nothing else.

A Markdown code block tagged `c`, `h`, `c++`, `cpp`, `hpp`, `hlsl` or `hlsli` is held to the rules of that language, less
the ones that need a whole file (the license, the path comment, `#pragma once`, includes, banned symbols and the file's
ending). `check_style.py --fix-indentation` rewrites the indentation of those blocks as it does in sources.

Outside the default run, `check_style.py --include-order` holds the includes before a file's first code to an order: local
first, then highest layer first by the module graph the headers' own includes make, then by path, with the system includes
after all of them in C and before all of them in C++. Blocks a blank line parts stay whole, nothing moves across a comment
or preprocessor line, a trailing comment pins an include and a namespace block keeps its order. `--fix-include-order`
rewrites the files into that order.

## Defines & Macros

Constants as defines should only be used if required; e.g. An array is typedeffed and needs it to be constexpr. But since C doesn't have constexpr, a define should be used. If it's just a constant that's not used for that purpose, it should just be defined as extern.

Prefixing with _ is reserved for defines and macros.

Defines should use `_UPPER_CASE` (e.g. `_SIMD`) while macros can use `_<function>`. For example in error you have `_Error_base` which instantiates the base Error struct for different types. These macros follow naming style of functions, except they're prefixed with `_`. It can be used to create multiple functions more easily (e.g. vector swizzle), create enums that use multiple flags/values stored in the enum's value (`_EType`) or to create a function body multiple times that'd take a lot of copy pasting for no reason.

Functions should be preferred over macros, unless macros greatly reduce copy + paste and even then, a function should be preferred when possible. Sometimes this is not possible though.

Macros should try to align the `\` required to do multi-line macros on the same column.

## Comments

American English throughout (color, not colour), in comments, identifiers and docs alike. Docs use real
punctuation rather than em dashes.


If using code snippets from other places, make sure to reference the link to ensure the original source can be compared or an explanation can be found if needed in the future and to provide credits to the original author.

`//` should be preferred when dealing with small comments, unless a large section is commented out or for documentation; in that case `/*` and `*/` should be used. Another reason for `/**/` is if the current formatting doesn't support it or if in a macro definition (since these don't support normal comments).

Comments are laid out one sentence per line. A line that starts a new sentence begins flush (`//Word`), while a line that continues an unfinished sentence from the line above begins with a single space (`// word`). This keeps a paragraph diffable per sentence: changing one word rewraps one line instead of every line after it. A sentence that fits within the line limit stays on one line; only wrap when it doesn't. The 128 character limit is a ceiling and not a target: break at a natural clause boundary well before it, because a comment is read as prose rather than as a filled paragraph.

```c
//Callbacks always receive fully qualified paths: absolute for physical entries, //-prefixed for virtual ones.
//Either form is itself a valid input for the other File_* functions,
// so foreach output can be fed straight back in (read, getInfo, ...) without the caller re-rooting anything.
```

`#` comments in CMake and python follow the same one sentence per line rule, but have no continuation marker; a sentence too long for one line is broken at a clause boundary and every line starts with `# `.

```cmake
# Android has no exec, so the per-suite executables ctest runs elsewhere are useless here.
# This target compiles the same test sources a second time with _OXC3_TEST_BUNDLED,
# which turns each suite's main() into a named entry (see OXC3_TEST_MAIN / OXC3_TEST_ENTRY in types/test/test.h)
# that atest_main.c calls in turn.
```

Comments belong above the thing they explain, never inside an argument list; a `target_link_options` call keeps its rationale in one block above the command rather than interleaved between the flags.

Keep comments short enough to read. A comment that grows past about five lines, or past the code it explains, gets reread for length: cut what the name, the code or another comment already says, and derivations or measurements nobody needs to use the code. A reader faced with a wall of text skips it, and the one line that mattered goes unread with it.

Generated headers are exempt from the sentence-per-line rule: `src/tools/generate_hpp.py` emits doc lines as `\t//{docLine}` with no continuation form, and the `check_generated_hpp` target rejects hand edits to them.
