#!/usr/bin/env python3
"""Accepted and rejected examples for the mechanical C/C++ spacing checks."""

import json
import os
import re
import subprocess
import sys
import tempfile
import unittest
import uuid

import check_style


class SpacingTests(unittest.TestCase):

    def assertAccepted(self, source):
        self.assertEqual(check_style.check_spacing(source), [])

    def assertRejected(self, rule, source, line=None):
        issues = [issue for issue in check_style.check_spacing(source) if issue.rule == rule]
        self.assertTrue(issues, "Expected {} for:\n{}".format(rule, source))
        self.assertTrue(all(issue.line > 0 and issue.message for issue in issues))
        if line is not None:
            self.assertIn(line, [issue.line for issue in issues])

    def test_cast_requires_space(self):
        self.assertRejected("cast-spacing", "U64 value = (U64)input;\n", 1)

    def test_nested_cast_requires_space(self):
        self.assertRejected("cast-spacing", "F32 value = (F32) ((U64)input);\n", 1)

    def test_pointer_cast_requires_space(self):
        self.assertRejected("cast-spacing", "C8 *text = (C8*)ptr;\n", 1)

    def test_qualified_pointer_cast_requires_space(self):
        self.assertRejected("cast-spacing", "const C8 *text = (const C8*)ptr;\n", 1)

    def test_cast_spacing_accepts_scalar_pointer_and_compound_literal(self):
        self.assertAccepted(
            "U64 value = (U64) input;\n"
            "C8 *text = (C8*) ptr;\n"
            "F32 *values = (F32[]) { 1, 2 };\n"
        )

    def test_parentheses_and_type_queries_are_not_casts(self):
        self.assertAccepted(
            "U64 size = sizeof(U64)*count;\n"
            "U64 align = _Alignof(U64)*count;\n"
            "U64 other = alignof(U64)*count;\n"
            "U64 value = (count)*scale;\n"
            "U64 rounded = (count + 1);\n"
        )

    def test_function_and_callback_declarations_are_not_casts(self):
        self.assertAccepted(
            "U64 readValue(U64 value);\n"
            "void registerCallback(void (*callback)(U64));\n"
            "void invoke(\n"
            "\tvoid (*callback)(U64),\n"
            "\tU64 value\n"
            ");\n"
        )

    def test_function_declarations_are_not_checked_as_call_layout(self):
        self.assertAccepted("void consume(\nU64 value);\n")

    def test_comment_and_string_contents_are_not_code(self):
        self.assertAccepted(
            "//U64 value = (U64)input;\n"
            "/* Call(\n"
            "bad); */\n"
            'const C8 *text = "(U64)input; Call(\\\"bad\\\")";\n'
            "C8 marker = ')';\n"
        )

    def test_raw_string_contents_are_not_code(self):
        self.assertAccepted(
            'const char *text = R"fixture(\n'
            "U64 value = (U64)input;\n"
            "if(value)\n"
            "Call(\n"
            "bad);\n"
            ')fixture";\n'
        )

    def test_comment_does_not_hide_following_cast(self):
        self.assertRejected("cast-spacing", "/* prefix */ U64 value = (U64)input;\n", 1)

    def test_continued_line_comment_contents_are_not_code(self):
        self.assertAccepted(
            "//Continued comment \\\n"
            "U64 ignored = (U64)input;\n"
            "U64 value = (U64) input;\n"
        )

    def test_macro_continuations_are_exempt(self):
        self.assertAccepted(
            "#define CONVERT(value) \\\n"
            "\t((U64)value)\n"
            "#define CHECK(value) do { \\\n"
            "\tU64 count = value; \\\n"
            "\tif(count) Call( \\\n"
            "bad); \\\n"
            "} while(0)\n"
        )

    def test_comment_before_preprocessor_directive_is_whitespace(self):
        self.assertAccepted("/*Macro body*/ #define CONVERT(value) ((U64)value)\n")

    def test_multiline_comment_before_preprocessor_directive_is_whitespace(self):
        self.assertAccepted(
            "/*Macro body\n"
            "*/ #define CONVERT(value) \\\n"
            "\t((U64)value)\n"
            "U64 value = (U64) input;\n"
        )

    def test_multiline_comment_inside_preprocessor_directive_is_whitespace(self):
        self.assertAccepted(
            "#define CONVERT(value) /*Macro comment\n"
            "ends here*/ ((U64)value)\n"
            "CONVERT(input)\n"
        )

    def test_quoted_comment_marker_in_directive_does_not_hide_following_code(self):
        self.assertRejected(
            "cast-spacing",
            '#define COMMENT_MARKER "/*"\n'
            "U64 value = (U64)input;\n",
            2,
        )

    def test_checks_resume_after_macro_continuation(self):
        self.assertRejected(
            "cast-spacing",
            "#define CONVERT(value) \\\n"
            "\t((U64)value)\n"
            "U64 value = (U64)input;\n",
            3,
        )

    def test_declaration_requires_blank_before_control_statement(self):
        for statement in ("if(value)", "for(U64 i = 0; i < value; ++i)", "while(value)"):
            with self.subTest(statement=statement):
                self.assertRejected(
                    "declaration-spacing",
                    "void run() {\n"
                    "\tU64 value = readValue();\n"
                    "\t" + statement + "\n"
                    "\t\tconsume(value);\n"
                    "}\n",
                    3,
                )

    def test_declaration_group_has_one_blank_before_check(self):
        self.assertAccepted(
            "void run() {\n"
            "\tU64 value = readValue();\n"
            "\tconst U64 limit = 2;\n"
            "\n"
            "\tif(value < limit)\n"
            "\t\tconsume(value);\n"
            "}\n"
        )

    def test_array_declarations_require_blank_before_loop(self):
        self.assertRejected(
            "declaration-spacing",
            "void run() {\n"
            "\tconst U64 values[] = { 1, 2, 3 };\n"
            "\tconst I64 expected[] = { 1, 2, 3 };\n"
            "\tfor(U64 i = 0; i < 3; ++i)\n"
            "\t\tconsume(values[i]);\n"
            "}\n",
            4,
        )

    def test_multiline_declaration_requires_blank_before_check(self):
        self.assertRejected(
            "declaration-spacing",
            "void run() {\n"
            "\tconst U64 value = readValue(\n"
            "\t\tinput\n"
            "\t);\n"
            "\tif(value)\n"
            "\t\tconsume(value);\n"
            "}\n",
            5,
        )

    def test_for_header_declaration_is_not_a_declaration_statement(self):
        self.assertAccepted(
            "void run() {\n"
            "\tfor(U64 i = 0; i < count; ++i)\n"
            "\t\tif(values[i])\n"
            "\t\t\tconsume(values[i]);\n"
            "}\n"
        )

    def test_preprocessor_boundary_does_not_join_statements(self):
        self.assertAccepted(
            "void run() {\n"
            "\tU64 value = readValue();\n"
            "\t#if ENABLED\n"
            "\tif(value)\n"
            "\t\tconsume(value);\n"
            "\t#endif\n"
            "}\n"
        )

    def test_compact_do_body_is_allowed(self):
        self.assertAccepted(
            "void run() {\n"
            "\tdo {\n"
            "\t\tdigits[count++] = (C8) ('0' + exponent % 10);\n"
            "\t\texponent /= 10;\n"
            "\t} while(exponent);\n"
            "}\n"
        )

    def test_single_line_calls_and_conditions_are_allowed(self):
        self.assertAccepted(
            "void run() {\n"
            "\tif(ready)\n"
            "\t\tconsume(readValue(input));\n"
            "}\n"
        )

    def test_wrapped_call(self):
        self.assertAccepted(
            "void run() {\n"
            "\tconsume(\n"
            "\t\tfirst, second,\n"
            "\t\tthird\n"
            "\t);\n"
            "}\n"
        )

    def test_wrapped_call_argument_expression_may_indent_continuation(self):
        self.assertAccepted(
            "void run() {\n"
            "\tconsume(\n"
            "\t\tfirst ==\n"
            "\t\t\tsecond\n"
            "\t);\n"
            "}\n"
        )

    def test_wrapped_call_closer_cannot_trail_argument(self):
        self.assertRejected(
            "call-layout",
            "void run() {\n"
            "\tconsume(\n"
            "\t\tfirst, second);\n"
            "}\n",
        )

    def test_wrapped_call_arguments_are_indented(self):
        self.assertRejected(
            "call-layout",
            "void run() {\n"
            "\tconsume(\n"
            "\tfirst, second\n"
            "\t);\n"
            "}\n",
        )

    def test_wrapped_call_closer_aligns_with_opening_line(self):
        self.assertRejected(
            "call-layout",
            "void run() {\n"
            "\tconsume(\n"
            "\t\tfirst, second\n"
            "\t\t);\n"
            "}\n",
        )

    def test_nested_calls_with_grouped_closers(self):
        self.assertAccepted(
            "void run() {\n"
            "\tgotoIfError3(clean, createBuffer(\n"
            "\t\tdevice, size, e_rr\n"
            "\t));\n"
            "}\n"
        )

    def test_nested_call_closer_may_continue_the_outer_argument_expression(self):
        self.assertAccepted(
            "void run() {\n"
            '\tTest_assert(test, "mat ortho maps depth", F32_abs(\n'
            "\t\tF32x4_z(projected) - 1\n"
            "\t) < 1e-5f);\n"
            "}\n"
        )

    def test_nested_call_closer_may_continue_with_outer_arguments(self):
        self.assertAccepted(
            "void run() {\n"
            "\tconsume(readValue(\n"
            "\t\tinput\n"
            "\t), other);\n"
            "}\n"
        )

    def test_nested_call_closer_may_finish_error_check_wrappers(self):
        self.assertAccepted(
            "void run() {\n"
            "\tgotoIfError3(clean, dxCheck(deviceExt->residencyFence->lpVtbl->SetEventOnCompletion(\n"
            "\t\tdeviceExt->residencyFence, value, NULL\n"
            "\t), e_rr));\n"
            "}\n"
        )

    def test_nested_calls_with_different_opening_lines(self):
        self.assertAccepted(
            "void run() {\n"
            "\tconsume(\n"
            "\t\treadValue(\n"
            "\t\t\tinput\n"
            "\t\t),\n"
            "\t\tother\n"
            "\t);\n"
            "}\n"
        )

    def test_aggregate_initializer_in_call_is_not_an_argument_indent(self):
        self.assertAccepted(
            "void run() {\n"
            "\tconsume((Value) {\n"
            "\t\t.count = 1,\n"
            "\t\t.values = { 2, 3 }\n"
            "\t});\n"
            "}\n"
        )

    def test_wrapped_condition(self):
        self.assertAccepted(
            "void run() {\n"
            "\tif (\n"
            "\t\tfirst &&\n"
            "\t\tsecond\n"
            "\t)\n"
            "\t\tconsume(input);\n"
            "}\n"
        )

    def test_condition_may_wrap_only_positive_call_arguments(self):
        self.assertAccepted(
            "void run() {\n"
            "\tif(MemoryStream_createFromBufferRegion(\n"
            "\t\tbuffer, 0, length, &stream, e_rr\n"
            "\t))\n"
            "\t\tconsume(stream);\n"
            "}\n"
        )

    def test_condition_may_wrap_only_negated_call_arguments(self):
        self.assertAccepted(
            "void run() {\n"
            "\tif(!MemoryStream_createFromBufferRegion(\n"
            "\t\tbuffer, 0, length, &stream, e_rr\n"
            "\t))\n"
            "\t\treturn;\n"
            "}\n"
        )

    def test_condition_may_wrap_only_qualified_call_arguments(self):
        for name in ("c::JobQueue_push", "oxc::c::JobQueue_push", "::JobQueue_push"):
            with self.subTest(name=name):
                self.assertAccepted(
                    "void run() {\n"
                    "\tif(!" + name + "(\n"
                    "\t\t&queue, callback, e_rr\n"
                    "\t))\n"
                    "\t\treturn;\n"
                    "}\n"
                )

    def test_condition_may_compare_on_nested_call_closing_line(self):
        self.assertAccepted(
            "void run() {\n"
            "\tif(F32_abs(\n"
            "\t\tvalue\n"
            "\t) < tolerance)\n"
            "\t\tconsume(value);\n"
            "}\n"
        )

    def test_condition_may_wrap_only_logical_prefix_call_arguments(self):
        for prefix in ("Buffer_length(r->attributes)", "(ready || available)"):
            with self.subTest(prefix=prefix):
                self.assertAccepted(
                    "void run() {\n"
                    "\tif(" + prefix + " && !MemoryStream_createFromBufferRegion(\n"
                    "\t\tr->attributes, 0, length, &stream, e_rr\n"
                    "\t))\n"
                    "\t\treturn;\n"
                    "}\n"
                )

    def test_wrapped_call_does_not_hide_a_wrapped_condition_operand(self):
        self.assertRejected(
            "condition-layout",
            "void run() {\n"
            "\tif(create(\n"
            "\t\tbuffer, length\n"
            "\t) &&\n"
            "\t\tready\n"
            "\t)\n"
            "\t\tconsume(buffer);\n"
            "}\n",
        )

    def test_condition_of_one_wrapped_call_keeps_the_call_on_the_if_line(self):
        self.assertRejected(
            "condition-layout",
            "void run() {\n"
            "\tif (\n"
            "\t\t!check(a, make(\n"
            "\t\t\tfirst, second\n"
            "\t\t))\n"
            "\t)\n"
            "\t\treturn;\n"
            "}\n"
        )

    def test_wrapped_condition_opener_has_no_operand(self):
        self.assertRejected(
            "condition-layout",
            "void run() {\n"
            "\tif(first &&\n"
            "\t\tsecond\n"
            "\t)\n"
            "\t\tconsume(input);\n"
            "}\n",
        )

    def test_wrapped_condition_closer_cannot_trail_operand(self):
        self.assertRejected(
            "condition-layout",
            "void run() {\n"
            "\tif (\n"
            "\t\tfirst && second)\n"
            "\t\tconsume(input);\n"
            "}\n",
        )

    def test_wrapped_condition_operands_are_indented(self):
        self.assertRejected(
            "condition-layout",
            "void run() {\n"
            "\tif (\n"
            "\tfirst && second\n"
            "\t)\n"
            "\t\tconsume(input);\n"
            "}\n",
        )

    def test_wrapped_condition_closer_aligns_with_if(self):
        self.assertRejected(
            "condition-layout",
            "void run() {\n"
            "\tif (\n"
            "\t\tfirst && second\n"
            "\t\t)\n"
            "\t\tconsume(input);\n"
            "}\n",
        )

    def test_nested_call_in_wrapped_condition(self):
        self.assertAccepted(
            "void run() {\n"
            "\tif (\n"
            "\t\tTest_assert(test, \"create\", create(\n"
            "\t\t\tfirst, second, e_rr\n"
            "\t\t)) &&\n"
            "\t\tready\n"
            "\t)\n"
            "\t\tconsume(input);\n"
            "}\n"
        )

    def test_command_line_reports_spacing_violation(self):
        license_text = "/*\n" + "\n".join(check_style.LICENSE_LINES) + "\n*/\n\n//spacing_fixture.c\n\n"
        command = [sys.executable, check_style.__file__]

        # Inherit directory permissions for Windows build runners and child checker processes.
        directory = os.path.join(tempfile.gettempdir(), "oxc3_style_test_" + uuid.uuid4().hex)
        os.mkdir(directory)
        path = os.path.join(directory, "spacing_fixture.c")

        try:
            for cast, expected_code in (("(U64) input", 0), ("(U64)input", 1)):
                with self.subTest(cast=cast):
                    with open(path, "w", encoding="ascii", newline="\n") as source:
                        source.write(license_text + "U64 value = " + cast + ";\n")

                    result = subprocess.run(
                        command + [directory, "--no-todo-report"],
                        stdout=subprocess.PIPE,
                        stderr=subprocess.STDOUT,
                        universal_newlines=True,
                        check=False,
                    )
                    self.assertEqual(result.returncode, expected_code, result.stdout)
                    if expected_code:
                        self.assertIn("[cast-spacing]", result.stdout)

        finally:
            if os.path.exists(path):
                os.remove(path)
            os.rmdir(directory)



class SourceLimitsTests(unittest.TestCase):

    def check(self, source, **options):
        return [(issue.rule, issue.line) for issue in check_style.source_issues(
            options.pop("path", "src/app/main.cpp"), source, **options
        )]

    def test_limit_boundaries(self):
        params = ", ".join("U32 p%d" % i for i in range(6))
        for rule, limit, content in (
            ("fileLines", 400, lambda n: "//line\n" * n),
            ("headerLines", 200, lambda n: "//line\n" * n),
            ("functionLines", 60, lambda n: "void run() {\n" + "\tstep();\n" * (n - 2) + "}\n"),
            ("parameters", 6, lambda n: "Bool f(%s%s, Allocator alloc, Error *e_rr) {}" % (
                params, ", U32 extra" if n > 6 else ""
            )),
            ("classMembers", 16, lambda n: "class T {\n" + "U32 field{};\n" * n + "};"),
        ):
            for count in (limit, limit + 1):
                with self.subTest(rule=rule, count=count):
                    limits = {rule: limit, "parametersIgnore": ["Allocator", "Error"]}
                    path = "src/a.h" if rule == "headerLines" else "src/a.cpp"
                    self.assertEqual(self.check(content(count), limits=limits, path=path),
                                     [(rule, 1)] if count > limit else [])

    def test_declaration_context(self):
        limits = {"functionLines": 2, "classMembers": 2, "parameters": 1}
        for source, expected in (
            ("struct T { U32 a, b; void f() {} using Index = U32; };", []),
            ("struct T { U32 a, b, c; };", [("classMembers", 1)]),
            ("template<typename T> struct X { U32 a, b, c; };", [("classMembers", 1)]),
            ("template<typename T> struct X { void f() {\n1;\n2;\n} };", [("functionLines", 1)]),
            ("union U { U32 a; F32 b; U16 c; };", [("classMembers", 1)]),
            ("template<typename T = int> void f() {\n1;\n2;\n}", [("functionLines", 1)]),
            ("template<class T = Pair<int, int>> void f(T a, T b) {}", [("parameters", 1)]),
            ("template<int N = (1 << 2)> struct X { U32 a, b; };", []),
            ("class T {\nBool run() const noexcept {\nreturn true;\n}\n};", [("functionLines", 2)]),
            ("struct X { Pair<int, int> p; U32 v; };", []),
            ("void f(Pair<int, int> p) {}", []),
            ("void f(U32 a, U32 b = make(Allocator())) {}", [("parameters", 1)]),
            ("auto ambiguous = make() ? X{} : X{};", []),
            ("struct alignas(16) S { U32 a, b, c; };", [("classMembers", 1)]),
            ("struct S { _Alignas(16) U32 a, b, c; };", [("classMembers", 1)]),
            ("__declspec(noinline) void f(int a, int b) {}", [("parameters", 1)]),
            ("struct S { void operator()(int a, int b) {} };", [("parameters", 1)]),
            ("struct S { Bool operator==(const S &o) {\nreturn true;\n} };", [("functionLines", 1)]),
            ("struct S { U32 a, b; S &operator=(const S &o) = default; };", []),
            ('extern "C" void f() {};', [("braceSemicolon", 1)]),
            ("struct A { void run() {}; };", []),
            ("extern int f(int a, int b) {}", [("parameters", 1)]),
            ("void run(void (*callback)(int, int)) { auto f = [](int a, int b) {}; }", []),
            ("void run() {\n\tauto f = []() { return 1; };\n}", [("functionLines", 1)]),
            ("#define F(a,b) { a; b; }\n//void f() {\n", []),
            ("struct X {}; auto f = []() {}; namespace N { void run() {}; }", [("braceSemicolon", 1)]),
            ("namespace N { void run() { const char *s = \"};\"; } }", []),
        ):
            with self.subTest(source=source):
                self.assertEqual(self.check(source, limits={**limits, "parametersIgnore": ["Allocator"]},
                                            brace_semicolon=True), expected)
        self.assertEqual(self.check("void run() {};"), [])

    def test_layer_graph(self):
        with tempfile.TemporaryDirectory() as root:
            for name in ("app", "base", "gpu", "view"):
                os.makedirs(os.path.join(root, "src", name))
            path = os.path.join(root, "modules.txt")
            with open(path, "w", encoding="ascii") as output:
                output.write("app: view | types\nview: base | graphics\nbase: | types\ngpu: base | graphics\n")
            layers = check_style.load_layers(path, root)
            for name, allowed in (
                ("app/a.h", True), ("view/v.h", True), ("base/b.h", True), ("types/t.h", True),
                ("local.h", True), ("gpu/g.h", False), ("graphics/g.h", False), ("../gpu/g.h", False),
                ("..\\gpu\\g.h", False), ("../base/b.h", True), ("./nested/local.h", True), ("nested/local.h", False)
            ):
                source = '/*\n#include "gpu/g.h"\n*/\n#include "%s"\n' % name
                for file in ("src/app/main.cpp", "include/app/app.hpp"):
                    with self.subTest(name=name, file=file):
                        self.assertEqual(self.check(source, path=file, layers=layers), [] if allowed else [("layers", 4)])
            self.assertEqual(self.check("", path="src/absent/a.cpp", layers=layers), [("layers", 1)])
            for row, error in (
                ("app: absent |", "unknown dependency 'absent' of 'app'"), ("app: app |", "dependency cycle at 'app'"),
                ("app: view |\nview: app |", "dependency cycle at 'app'"), ("app: |\napp: |", ":2: duplicate module 'app'"),
                ("absent: |", ":1: missing directory src/absent"), ("app: base", ":1: expected module: dependencies")
            ):
                with self.subTest(row=row):
                    with open(path, "w", encoding="ascii") as output:
                        output.write(row)
                    with self.assertRaisesRegex(ValueError, error):
                        check_style.load_layers(path, root)


class CmakeCommentSpaceTests(unittest.TestCase):
    """Accepted and rejected examples for the CMake comment-space check (rule 22)."""

    def assertAccepted(self, lines):
        viols = check_style.check_cmake_comment_space(lines)
        self.assertEqual(viols, [], "expected no violation for:\n" + "\n".join(lines))

    def assertFlagged(self, lines, expected_lines):
        viols = check_style.check_cmake_comment_space(lines)
        got = [int(re.match(r"\s*line (\d+):", v).group(1)) for v in viols]
        self.assertEqual(got, expected_lines, "for:\n" + "\n".join(lines))

    def test_accepted_shapes(self):
        self.assertAccepted([
            "# Text", "#  aligned", "#\tTabbed", "#", "##", "## Section ##", "#!shebang",
            "#[[ bracket ]]", "#[=[ bracket ]=]", "\t# Indented", "set(X 1)  # note",
            'set(X "a#b")', "set(X ${A#B})", "set(X $<A#B>)",
        ])

    def test_license_block(self):
        self.assertAccepted(["# MIT License", "#", "# Permission is hereby granted", "set(X 1)"])

    def test_flagged_whole_line(self):
        self.assertFlagged(["set(X 1)", "#Text"], [2])

    def test_flagged_indented_tab(self):
        self.assertFlagged(["if(X)", "\t#Text", "endif()"], [2])

    def test_flagged_trailing_comment(self):
        self.assertFlagged(["set(X 1)  #note"], [1])

    def test_cmake_file_is_checked(self):
        command = [sys.executable, check_style.__file__]
        directory = os.path.join(tempfile.gettempdir(), "oxc3_style_test_" + uuid.uuid4().hex)
        os.mkdir(directory)
        path = os.path.join(directory, "space_fixture.cmake")
        try:
            with open(path, "w", encoding="ascii", newline="\n") as source:
                source.write("set(FOO OFF)\n"
                             "# Fine\n"
                             "#Missing space\n")
            result = subprocess.run(
                command + [directory, "--no-todo-report"],
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                universal_newlines=True, check=False,
            )
            self.assertEqual(result.returncode, 1, result.stdout)
            self.assertIn("needs a space after '#'", result.stdout)
            self.assertIn("line 3", result.stdout)
        finally:
            if os.path.exists(path):
                os.remove(path)
            os.rmdir(directory)

    def test_c_file_is_not_checked_by_this_rule(self):
        # A .c file gets the C rules only; the CMake comment rule must not run on it.
        license_text = "/*\n" + "\n".join(check_style.LICENSE_LINES) + "\n*/\n\n//space_fixture.c\n\n"
        content = (license_text
                   + "#Text\n"
                   + "\nint main(void)\n{\n\treturn 0;\n}\n")
        # Sanity: the rule WOULD flag the '#Text' line if it were ever run on this file.
        self.assertTrue(check_style.check_cmake_comment_space(content.splitlines()))
        command = [sys.executable, check_style.__file__]
        directory = os.path.join(tempfile.gettempdir(), "oxc3_style_test_" + uuid.uuid4().hex)
        os.mkdir(directory)
        path = os.path.join(directory, "space_fixture.c")
        try:
            with open(path, "w", encoding="ascii", newline="\n") as source:
                source.write(content)
            result = subprocess.run(
                command + [directory, "--no-todo-report"],
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                universal_newlines=True, check=False,
            )
            self.assertNotIn("needs a space after '#'", result.stdout)
        finally:
            if os.path.exists(path):
                os.remove(path)
            os.rmdir(directory)


class ProjectConfigTests(unittest.TestCase):
    """--config and --report: a project built on OxC3 checks its own folders."""

    ACME = ["Copyright (C) 2026 ACME", "No warranty; see the project license."]
    CONFIG = json.dumps({"extensions": [".c", ".py", ".hlsl"], "banner": {"file": "acme_banner.txt"},
                         "pathComment": {"strip": ["src/"]}})

    def write_tree(self, directory, files):
        """Write {relative path: text} under directory."""
        for rel, text in files.items():
            path = os.path.join(directory, rel)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "w", encoding="ascii", newline="\n") as f:
                f.write(text)

    def run_checker(self, directory, *extra):
        """Run the checker over directory and return (exit code, combined output)."""
        command = [sys.executable, check_style.__file__, directory, "--no-todo-report"] + list(extra)
        result = subprocess.run(command, cwd=directory, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                universal_newlines=True, check=False)
        return result.returncode, result.stdout

    def clean(self, rel, banner=None, body=None):
        """A file that passes every rule: banner, blank line, path comment, tab body, single EOF newline."""
        banner = banner or check_style.LICENSE_LINES
        marker = "# " if rel.endswith(".py") else "//"
        path = rel[len("src/"):] if rel.startswith("src/") else rel
        if body is None:
            body = "def main():\n\tpass\n" if rel.endswith(".py") else "int main(void)\n{\n\treturn 0;\n}\n"
        return "".join(marker + line + "\n" for line in banner) + "\n" + marker + path + "\n\n" + body

    def assertFixture(self, files, code, rules, needle=None, config=None):
        """Run the ACME config over a fixture tree; check exit code, the fired rules and one message."""
        with tempfile.TemporaryDirectory() as d:
            self.write_tree(d, dict({"acme_banner.txt": "\n".join(self.ACME) + "\n",
                                     "style.json": config or self.CONFIG}, **files))
            result = self.run_checker(d, "--config", "style.json", "--report", "report.json")
            self.assertEqual(result[0], code, result[1])
            with open(os.path.join(d, "report.json"), encoding="ascii") as f:
                report = json.load(f)
            self.assertEqual(sorted(report), rules)
            if needle:
                self.assertIn(needle, result[1])
            return report

    def test_limit_options(self):
        with tempfile.TemporaryDirectory() as root:
            def run(config, layers="app: | types"):
                self.write_tree(root, {"style.json": json.dumps(config), "modules.txt": layers})
                return self.run_checker(root, "--config", "style.json", "--layers", "modules.txt",
                                        "--report", "report.json")

            path = "src/app/main.cpp"
            header = "src/app/model.hpp"
            self.write_tree(root, {
                path: self.clean(path, self.ACME, '#include "gpu/gpu.hpp"\n\nvoid f(int a, int b) {\n};\n'),
                header: self.clean(header, self.ACME, "#pragma once\n\nstruct X { int a, b; };\n"),
                "acme_banner.txt": "\n".join(self.ACME)
            })
            for options, key in (
                ({"limits": []}, "limits"), ({"limits": {"fileLines": True}}, "limits.fileLines"),
                ({"limits": {"parameters": 0}}, "limits.parameters"), ({"limits": {"typo": 1}}, "limits.typo"),
                ({"limits": {"parametersIgnore": "Error"}}, "limits.parametersIgnore"),
                ({"braceSemicolon": 1}, "braceSemicolon")
            ):
                with self.subTest(key=key):
                    code, output = run(options)
                    self.assertEqual((code, key in output), (2, True))
            code, output = run({}, "app: missing |")
            self.assertEqual((code, "unknown dependency 'missing' of 'app'" in output), (2, True))
            limits = {"fileLines": 5, "headerLines": 5, "functionLines": 1, "parameters": 1, "classMembers": 1}
            config = {"banner": {"file": "acme_banner.txt"}, "limits": limits, "braceSemicolon": True}
            code, output = run(config)
            self.assertEqual((code, "line 6: [layers]" in output), (1, True))
            config["severity"] = {key: "report" for key in (*limits, "layers", "braceSemicolon")}
            code, output = run(config)
            self.assertEqual(code, 0, output)
            with open(os.path.join(root, "report.json"), encoding="ascii") as report:
                cpp_rules = ("fileLines", "layers", "functionLines", "parameters", "braceSemicolon")
                expected = {key: {path: 1} for key in cpp_rules}
                expected.update({key: {header: 1} for key in ("headerLines", "classMembers")})
                self.assertEqual(json.load(report), expected)

    def test_default_output_unchanged(self):
        """Without --config the output is the default run: same header, same rules, same wording."""
        with tempfile.TemporaryDirectory() as d:
            self.write_tree(d, {"src/app/main.c": self.clean("src/app/main.c")})
            code, out = self.run_checker(d)
            self.assertEqual(code, 0)
            expected = ("Scanning <root>\n  extensions     : .c, .cpp, .h, .hpp, .inc\n"
                        "  max line length: 128\n  warn cap/file  : 20\n\nStyle check passed.\n")
            self.assertEqual(out.replace(d, "<root>"), expected)

    def test_config_refusals(self):
        rows = [
            ("unknown key", '{"pathComment": {"strip": []}, "colour": "blue"}', "unknown key 'colour'"),
            ("missing banner file", '{"banner": {"file": "absent.txt"}}',
             "missing file for key 'banner.file': 'absent.txt'"),
            ("outside banner", '{"banner": {"file": "../outside.txt"}}', "inside the scanned root"),
            ("bad regex", '{"banned": [{"name": "getenv", "pattern": "(", "message": "no"}]}',
             "banned row 'getenv' has a bad regex"),
            ("message not a string", '{"banned": [{"name": "getenv", "pattern": "getenv", "message": 5}]}',
             "'banned[0].message' must be a string"),
            ("message named field", '{"banned": [{"name": "getenv", "pattern": "getenv", "message": "use {x}"}]}',
             "'banned[0].message' has an invalid placeholder"),
            ("message unpaired brace", '{"banned": [{"name": "getenv", "pattern": "getenv", "message": "{"}]}',
             "'banned[0].message' has an invalid placeholder"),
            ("message two empty fields", '{"banned": [{"name": "getenv", "pattern": "getenv", "message": "{} {}"}]}',
             "'banned[0].message' has an invalid placeholder"),
            ("message mixed field forms", '{"banned": [{"name": "getenv", "pattern": "getenv", "message": "{} {0}"}]}',
             "'banned[0].message' has an invalid placeholder"),
            ("message field with spec", '{"banned": [{"name": "getenv", "pattern": "getenv", "message": "{0:4}"}]}',
             "'banned[0].message' has an invalid placeholder"),
            ("message empty spec", '{"banned": [{"name": "getenv", "pattern": "getenv", "message": "{0:}"}]}',
             "'banned[0].message' has an invalid placeholder"),
            ("message bare empty spec", '{"banned": [{"name": "getenv", "pattern": "getenv", "message": "{:}"}]}',
             "'banned[0].message' has an invalid placeholder"),
            ("bannedBuiltin not an object", '{"bannedBuiltin": []}',
             "'bannedBuiltin' must be an object of built-in row id to true or false"),
            ("bannedBuiltin unknown id", '{"bannedBuiltin": {"B99": false}}', "unknown key 'bannedBuiltin.B99'"),
            ("bannedBuiltin not a bool", '{"bannedBuiltin": {"B1": 1}}', "'bannedBuiltin.B1' must be true or false"),
            ("severity unknown rule", '{"severity": {"typo": "report"}}', "unknown rule 'severity.typo'"),
            ("severity unknown level", '{"severity": {"B1": "warn"}}', "'severity.B1' must be 'error' or 'report'"),
            ("pathComment unknown key", '{"pathComment": {"prefix": []}}', "unknown key 'pathComment.prefix'"),
            ("banned row without a name", '{"banned": [{"pattern": "x"}]}', "banned row 0 needs a 'name'"),
            ("banned row without a pattern", '{"banned": [{"name": "x"}]}', "banned row 'x' needs a 'pattern'"),
            ("empty banner file", '{"banner": {"file": "empty.txt"}}', "empty file for key 'banner.file': 'empty.txt'"),
            ("banned name of a built-in rule", '{"banned": [{"name": "B1", "pattern": "x"}]}',
             "banned row 'B1' reuses the name of another rule"),
        ]
        for name, config, message in rows:
            with self.subTest(name):
                with tempfile.TemporaryDirectory() as d:
                    files = {"style.json": config, "empty.txt": "", "src/app/main.c": self.clean("src/app/main.c")}
                    self.write_tree(d, files)
                    code, out = self.run_checker(d, "--config", "style.json")
                    self.assertEqual(code, 2, out)
                    self.assertIn(message, out)

    def test_fix_indentation_refuses_config(self):
        with tempfile.TemporaryDirectory() as d:
            self.write_tree(d, {"style.json": "{}"})
            code, out = self.run_checker(d, "--config", "style.json", "--fix-indentation")
            self.assertEqual(code, 2, out)
            self.assertIn("--fix-indentation runs over the default extensions only", out)

    def test_banner(self):
        changed = self.clean("src/app/changed.c", banner=self.ACME).replace("license", "licence")
        rows = [
            ("match", {"src/app/main.c": self.clean("src/app/main.c", banner=self.ACME)}, 0, [], None),
            ("changed line", {"src/app/changed.c": changed}, 1, ["banner"], "mismatch at expected line 2"),
            ("hash banner for .py", {"src/app/main.py": self.clean("src/app/main.py", banner=self.ACME)}, 0, [], None),
        ]
        for name, files, code, rules, needle in rows:
            with self.subTest(name):
                self.assertFixture(files, code, rules, needle)

    def test_path_comment(self):
        wrong = self.clean("src/app/wrong.c", banner=self.ACME).replace("//app/wrong.c", "//wrong.c")
        tight = self.clean("src/app/tight.py", banner=self.ACME).replace("# app/tight.py", "#app/tight.py")
        rows = [
            ("right", {"src/app/main.c": self.clean("src/app/main.c", banner=self.ACME)}, 0, [], None),
            ("wrong", {"src/app/wrong.c": wrong}, 1, ["pathComment"], "file-path comment mismatch"),
            ("python", {"src/app/main.py": self.clean("src/app/main.py", banner=self.ACME)}, 0, [], None),
            ("python without a space", {"src/app/tight.py": tight}, 1, ["pathComment"], "'# app/tight.py'"),
        ]
        for name, files, code, rules, needle in rows:
            with self.subTest(name):
                self.assertFixture(files, code, rules, needle)

    def test_banned_rows(self):
        getenv = {"name": "getenv", "pattern": "\\bgetenv\\s*\\(",
                  "message": "use the platform env API, not {}", "allowedIn": ["src/platform/"]}
        config = json.dumps({**json.loads(self.CONFIG), "banned": [getenv]})
        body = 'int main(void)\n{\n\tchar *path = getenv("HOME");\n\treturn path != 0;\n}\n'
        python = "def main():\n\treturn 7 // 2, {}\n"
        called = python.format('getenv("HOME")')
        mentioned = python.format("0  # not getenv(name)")
        rows = [
            ("python after a division", {"src/app/main.py": self.clean("src/app/main.py", self.ACME, called)},
             1, ["getenv"], "platform env API"),
            ("python comment", {"src/app/main.py": self.clean("src/app/main.py", self.ACME, mentioned)}, 0, [], None),
            ("outside allowedIn", {"src/app/main.c": self.clean("src/app/main.c", banner=self.ACME, body=body)},
             1, ["getenv"], "platform env API"),
            ("inside allowedIn", {"src/platform/env.c": self.clean("src/platform/env.c", banner=self.ACME, body=body)},
             0, [], None),
        ]
        for name, files, code, rules, needle in rows:
            with self.subTest(name):
                self.assertFixture(files, code, rules, needle, config)
        braces = json.dumps({**json.loads(self.CONFIG), "banned": [{**getenv, "message": "{{{0}}} {0}"}]})
        self.assertFixture({"src/app/main.c": self.clean("src/app/main.c", banner=self.ACME, body=body)},
                           1, ["getenv"], "{getenv} getenv", braces)

    def test_banned_builtin_off(self):
        body = 'int main(void)\n{\n\tvoid *p = malloc(4);\n\treturn p != 0;\n}\n'
        files = {"src/app/heap.c": self.clean("src/app/heap.c", banner=self.ACME, body=body)}
        self.assertFixture(files, 1, ["B1"], "raw allocator")
        config = json.dumps({**json.loads(self.CONFIG), "bannedBuiltin": {"B1": False}})
        self.assertFixture(files, 0, [], None, config)

    def test_hlsl_gets_text_rules_not_spacing(self):
        body = "float4 shade(float2 uv)\n{\n\treturn (float)uv.x; \n}\n"   # a cast-spacing hit and a trailing space
        self.assertFixture({"src/shade/main.hlsl": self.clean("src/shade/main.hlsl", banner=self.ACME, body=body)},
                           1, ["trailingWhitespace"], "trailing space")

    def test_severity_report_only(self):
        body = "int main(void)\n{\n\treturn 0;  \n}\n"   # one trailing whitespace, no other violation
        files = {"src/app/main.c": self.clean("src/app/main.c", banner=self.ACME, body=body)}
        self.assertFixture(files, 1, ["trailingWhitespace"], "trailing space")
        config = json.dumps({**json.loads(self.CONFIG), "severity": {"trailingWhitespace": "report"}})
        report = self.assertFixture(files, 0, ["trailingWhitespace"], "Style check passed", config)
        self.assertEqual(report, {"trailingWhitespace": {"src/app/main.c": 1}})
        capped = {"src/app/main.c": self.clean("src/app/main.c", banner=self.ACME, body="int x;  \n" * 25)}
        report = self.assertFixture(capped, 0, ["trailingWhitespace"], "warning limit reached", config)
        self.assertEqual(report["trailingWhitespace"]["src/app/main.c"], 25)
        capped["src/app/main.c"] += "void *p = malloc(4);\n"
        self.assertFixture(capped, 1, ["B1", "trailingWhitespace"], "raw allocator", config)

    def test_ignore_cmake_file(self):
        config = json.dumps({**json.loads(self.CONFIG), "ignore": ["generated.cmake"]})
        self.assertFixture({"generated.cmake": "#missing space\n"}, 0, [], config=config)

    def test_long_banner(self):
        banner = ["Line " + str(i) for i in range(31)]
        files = {"acme_banner.txt": "\n".join(banner), "src/app/main.c": self.clean("src/app/main.c", banner)}
        self.assertFixture(files, 0, [])


if __name__ == "__main__":
    unittest.main()
