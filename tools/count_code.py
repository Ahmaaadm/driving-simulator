#!/usr/bin/env python3
"""Counts the project's real lines of code: no blank lines, no comments, no docstrings, and no
lines that are only punctuation (a lone "}" or "};").

    python3 tools/count_code.py            # summary by language and folder
    python3 tools/count_code.py --files    # also every file

Counted: our own C++ (src/), GDScript and Python. Not counted: godot-cpp (third-party), Godot's
generated files (.tscn scenes, .import, .uid), assets and docs.
"""
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
SKIP_DIRS = {"godot-cpp", ".git", ".godot", ".venv", "bin", "__pycache__", "models", "audio", "textures"}
LANGUAGES = {".cpp": "C++", ".h": "C++", ".hpp": "C++", ".gd": "GDScript", ".py": "Python"}
ONLY_PUNCTUATION = re.compile(r"^[{}()\[\];,]*$")


def strip_c_comments(text):
    """Removes // and /* */ comments, leaving string and character literals alone."""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c in "\"'":
            # A literal: copy it through, honouring escapes.
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
        elif text.startswith("//", i):
            j = text.find("\n", i)
            i = n if j < 0 else j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            block = text[i:n if j < 0 else j + 2]
            out.append("\n" * block.count("\n"))  # keep line numbers
            i = n if j < 0 else j + 2
        else:
            out.append(c)
            i += 1
    return "".join(out)


def strip_hash_comments(text, python):
    """Removes # comments (outside strings) and, for Python, docstrings (bare string statements)."""
    lines = []
    in_docstring = None
    for line in text.split("\n"):
        stripped = line.strip()
        if python:
            if in_docstring:
                if in_docstring in stripped:
                    in_docstring = None
                lines.append("")
                continue
            for quote in ('"""', "'''"):
                if stripped.startswith(quote):
                    # A string on its own line is a docstring, not code.
                    if stripped.count(quote) == 1:
                        in_docstring = quote
                    lines.append("")
                    break
            else:
                lines.append(_drop_hash(line))
            continue
        lines.append(_drop_hash(line))
    return "\n".join(lines)


def _drop_hash(line):
    quote = None
    for i, c in enumerate(line):
        if quote:
            if c == quote and line[i - 1] != "\\":
                quote = None
        elif c in "\"'":
            quote = c
        elif c == "#":
            return line[:i]
    return line


def count(path):
    text = open(path, encoding="utf-8", errors="ignore").read()
    ext = os.path.splitext(path)[1]
    if LANGUAGES[ext] == "C++":
        code = strip_c_comments(text)
    else:
        code = strip_hash_comments(text, python=ext == ".py")
    total = text.count("\n") + 1
    real = 0
    for line in code.split("\n"):
        stripped = line.strip()
        if not stripped or ONLY_PUNCTUATION.match(stripped):
            continue
        if LANGUAGES[ext] == "C++" and stripped.startswith("#include"):
            continue  # includes are bookkeeping, not logic
        real += 1
    return real, total


def main():
    show_files = "--files" in sys.argv
    by_language, by_folder, files = {}, {}, []
    for directory, dirs, names in os.walk(ROOT):
        dirs[:] = sorted(d for d in dirs if d not in SKIP_DIRS)
        for name in sorted(names):
            ext = os.path.splitext(name)[1]
            if ext not in LANGUAGES:
                continue
            path = os.path.join(directory, name)
            real, total = count(path)
            rel = os.path.relpath(path, ROOT)
            folder = os.path.dirname(rel) or "."
            files.append((rel, real, total))
            for table, key in ((by_language, LANGUAGES[ext]), (by_folder, folder)):
                r, t, f = table.get(key, (0, 0, 0))
                table[key] = (r + real, t + total, f + 1)

    def show(title, table):
        print(f"\n{title:<26}{'files':>7}{'code':>9}{'all lines':>11}")
        for key, (r, t, f) in sorted(table.items(), key=lambda kv: -kv[1][0]):
            print(f"  {key:<24}{f:>7}{r:>9}{t:>11}")

    show("By language", by_language)
    show("By folder", by_folder)
    if show_files:
        print(f"\n{'File':<52}{'code':>7}{'all':>7}")
        for rel, real, total in sorted(files, key=lambda f: -f[1]):
            print(f"  {rel:<50}{real:>7}{total:>7}")
    real = sum(f[1] for f in files)
    total = sum(f[2] for f in files)
    print(f"\nTotal: {real} lines of real code in {len(files)} files ({total} lines including comments and blanks)")


if __name__ == "__main__":
    main()
