# OxC3(Oxsomi core 3), a general framework and toolset for cross-platform applications.
# Copyright (C) 2023 - 2026 Oxsomi / Nielsbishere (Niels Brunekreef)
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.	See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program. If not, see https://github.com/Oxsomi/core3/blob/main/LICENSE.
# Be aware that GPL3 requires closed source products to be GPL3 too if released to the public.
# To prevent this a separate license will have to be requested at contact@osomi.net for a premium;
# This is called dual licensing.

"""Optional limits on source size and module dependencies."""

from __future__ import annotations

import os
import posixpath
import re

from style_spacing import SpacingIssue, spacing_tokens, token_pairs


def load_layers(path: str, root: str) -> dict[str, set[str]]:
    """Module dependencies are transitive. External include roots belong to one module."""
    dependencies, roots, allowed = {}, {}, {}
    with open(path, encoding="utf-8") as source:
        for line, row in enumerate(source, 1):
            row = row.partition("#")[0].strip()
            if not row:
                continue
            match = re.fullmatch(r"([\w-]+)\s*:\s*([\w\s-]*)\|([\w\s-]*)", row)
            if not match:
                raise ValueError(f"{path}:{line}: expected module: dependencies | include roots")
            name, deps, external = match.groups()
            if name in dependencies:
                raise ValueError(f"{path}:{line}: duplicate module '{name}'")
            if not os.path.isdir(os.path.join(root, "src", name)):
                raise ValueError(f"{path}:{line}: missing directory src/{name}")
            dependencies[name] = deps.split()
            roots[name] = set(external.split())

    def visit(name, active):
        if name in active:
            raise ValueError(f"{path}: dependency cycle at '{name}'")
        if name not in allowed:
            reachable = {name}
            for dep in dependencies[name]:
                if dep not in dependencies:
                    raise ValueError(f"{path}: unknown dependency '{dep}' of '{name}'")
                reachable.update(visit(dep, active | {name}))
            allowed[name] = reachable
        return allowed[name]

    return {name: visit(name, set()) | roots[name] for name in dependencies}


def _includes(rel, tokens, layers):
    parts = rel.split("/")
    if len(parts) < 3 or parts[0] not in ("src", "include"):
        return
    module = parts[1]
    if module not in layers:
        yield SpacingIssue(1, "layers", f"undeclared module '{module}'")
        return
    for token in tokens:
        if token.kind != "barrier":
            continue
        match = re.match(r'#\s*include\s*"([^"]+)"', token.text.replace("\\\n", ""))
        if not match:
            continue
        name = match.group(1).replace("\\", "/")
        if "/" not in name:
            continue
        target = posixpath.normpath(name)
        if target.startswith("../") or name.startswith("./"):
            target = posixpath.normpath(posixpath.join(posixpath.dirname(rel), name))
            if target.startswith(("src/", "include/")):
                target = target.split("/", 1)[1]
            else:
                target = ".."
        if target.split("/", 1)[0] not in layers[module]:
            yield SpacingIssue(token.line, "layers", f"'{name}' is not declared for module '{module}'")


def _count_declarators(words, ignore=()):
    count = depth = 0
    declaration = []
    for word in words + [","]:
        if word == "<":
            depth += 1
        elif word in (">", ">>"):
            depth -= len(word)
            if depth < 0:
                return 0
        elif not depth:
            if word == ",":
                if declaration and declaration != ["void"] and not any(name in ignore for name in declaration):
                    count += 1
                declaration = []
            elif "=" not in declaration:
                declaration.append(word)
    return count if not depth else 0


def _count_parameters(tokens, pairs, start, ignore):
    words = []
    at = start + 1
    while at < pairs[start]:
        words.append(tokens[at].text)
        at = max(at, pairs.get(at, at)) + 1
    return _count_declarators(words, ignore)


def _excess(limits, rule, value, line):
    if rule in limits and value > limits[rule]:
        yield SpacingIssue(line, rule, f"{value} exceeds limit {limits[rule]}")


def _members(statement):
    if not statement or statement[0] in ("using", "typedef", "static", "friend", "enum", "class", "struct", "union"):
        return 0
    if "(" in statement and ("=" not in statement or statement.index("(") < statement.index("=")):
        return 0
    return _count_declarators(statement)


def _declarations(tokens, pairs, start, end, limits, brace_semicolon, in_class=False):
    at = start
    statement = []
    template_depth = 0
    members = 0
    parameters = None
    while at < end:
        token = tokens[at]
        word = token.text
        close = pairs.get(at)
        access = word == ":" and in_class and statement in (["public"], ["private"], ["protected"])
        if token.kind == "barrier" or word == ";" or access:
            if word == ";" and in_class:
                members += _members(statement)
            statement = []
            parameters = None
            template_depth = 0
        elif word == "<" and statement == ["template"]:
            template_depth = 1
            statement = []
        elif template_depth:
            if word == "<":
                template_depth += 1
            elif word in (">", ">>"):
                template_depth = max(0, template_depth - len(word))
        elif word == "{" and close is not None:
            if "namespace" in statement or statement in (["extern", '"C"'], ["extern", '"C++"']):
                yield from _declarations(tokens, pairs, at + 1, close, limits, brace_semicolon)
            elif statement[:1] in (["class"], ["struct"], ["union"], ["typedef"]) and "(" not in statement:
                yield from _declarations(tokens, pairs, at + 1, close, limits, brace_semicolon, True)
            elif parameters is not None and not (":" in statement and tokens[at - 1].kind == "identifier"):
                lines = tokens[close].line - token.line + 1
                yield from _excess(limits, "functionLines", lines, token.line)
                if "parameters" in limits:
                    count = _count_parameters(tokens, pairs, parameters, limits.get("parametersIgnore", ()))
                    yield from _excess(limits, "parameters", count, tokens[parameters].line)
                if brace_semicolon and not in_class and close + 1 < end and tokens[close + 1].text == ";":
                    yield SpacingIssue(tokens[close + 1].line, "braceSemicolon", "semicolon after function body")
            else:
                at = close + 1
                continue
            statement = []
            parameters = None
        else:
            if (word == "(" and close is not None and statement and tokens[at - 1].kind == "identifier"
                    and "=" not in statement and parameters is None and statement[-1] != "requires"):
                parameters = at
            statement.append(word)
        at = close + 1 if close is not None and close > at else at + 1
    if in_class:
        yield from _excess(limits, "classMembers", members, tokens[start - 1].line)


def source_issues(rel, text, limits=None, layers=None, brace_semicolon=False, tokens=None):
    limits = limits or {}
    ext = os.path.splitext(rel)[1].lower()
    rule = "headerLines" if ext in (".h", ".hpp") and "headerLines" in limits else "fileLines"
    if rule in limits:
        yield from _excess(limits, rule, len(text.splitlines()), 1)
    if ext not in (".c", ".cpp", ".h", ".hpp"):
        return
    structural = brace_semicolon or any(key in limits for key in ("functionLines", "classMembers", "parameters"))
    if layers is not None or structural:
        if tokens is None:
            tokens = spacing_tokens(text)
        if layers is not None:
            yield from _includes(rel, tokens, layers)
        if structural:
            yield from _declarations(tokens, token_pairs(tokens), 0, len(tokens), limits, brace_semicolon)
