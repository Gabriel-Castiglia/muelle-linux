"""
Muelle -- audits the source tree before it is published.
Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
Date: November 30, 2026
SPDX-License-Identifier: GPL-2.0-only

    python3 tools/audit_sources.py [root]

  1. every source file carries the copyright and licence header (GPL-2.0-only, SPDX)
     (folders whose name starts with a dot, and any .md other than the READMEs and the changelogs,
     are not part of the program and are not audited);
  2. comments are in English: outside the translated files (ui_strings.h, make_guide.py, the
     READMEs, the changelogs, the desktop entry and the AppStream data), no Japanese
     characters and no Spanish accented letters;
  3. line endings: LF only;
  4. no word of the Windows build (Muelle.exe, %APPDATA%, the setup program, the Start menu...);
  5. the version is written only in src/version.h (the self-test's example data is exempt, and
     so are the earlier releases listed in the AppStream data, whose first release must be the
     current one, @VERSION@);
  6. every string id of the enum has a text in all three languages;
  7. no dead code: every function defined in src/ is used somewhere else (called, handed
     over as a callback, or named by a G_DEFINE_TYPE), every function declared in src/muelle.h
     is defined, and every global it declares is used. The check calibrates itself first on
     made-up files, with used functions and an unused one.
Exit 0 = clean.
"""

import re
import sys
from pathlib import Path

ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent
TEXT = {".c", ".h", ".py", ".sh", ".xml", ".in", ".desktop", ".svg", ".md", ""}
NEEDS_AUTHOR = {".c", ".h", ".py", ".sh", ".in", ".desktop", ".svg"}   # and Makefile, .gitignore
WINDOWS = re.compile(r"Muelle\.exe|%APPDATA%|%TEMP%|muelle-setup|muelle\.msi|File Explorer|Start menu|Task Scheduler|"
                     r"Run as administrator|Narrator|SmartScreen|\.exe")
TRANSLATED = {"ui_strings.h", "make_guide.py", "README.md", "README.es.md", "README.ja.md",
              "CHANGELOG.md", "CHANGELOG.es.md", "CHANGELOG.ja.md",
              "io.github.gabriel_castiglia.Muelle.desktop",
              "io.github.gabriel_castiglia.Muelle.metainfo.xml.in"}   # text in three languages
VERSION_EXEMPT = {"version.h", "selftest.c"}

JAPANESE = "[" + chr(0x3040) + "-" + chr(0x30FF) + chr(0x4E00) + "-" + chr(0x9FFF) + "]"
SPANISH = "[" + "".join(chr(c) for c in (0xE1, 0xE9, 0xED, 0xF3, 0xFA, 0xF1, 0xC1, 0xC9, 0xCD, 0xD3, 0xDA, 0xD1, 0xBF, 0xA1)) + "]"

problems = []


def fail(msg):
    problems.append(msg)


files = [p for p in ROOT.rglob("*") if p.is_file() and p.suffix.lower() in TEXT
         and not any(part in {"build", "out", "vendor"} or part.startswith(".") for part in p.relative_to(ROOT).parts[:-1])
         and (p.suffix or p.name in {"Makefile", ".gitignore"})
         and (p.suffix.lower() != ".md" or p.name.startswith(("README", "CHANGELOG")))]
for p in files:
    rel = p.relative_to(ROOT)
    raw = p.read_bytes()
    text = raw.decode("utf-8")

    if (p.suffix.lower() in NEEDS_AUTHOR or p.name in {"Makefile", ".gitignore"}):
        # the AppStream data is CC0, as AppStream asks; everything else GPL-2.0-only
        spdx = "SPDX-License-Identifier: CC0-1.0" if p.name.endswith(".metainfo.xml.in") else "SPDX-License-Identifier: GPL-2.0-only"
        if not ("Copyright (C) 2026 Gabriel Castiglia" in text and spdx in text):
            fail(f"{rel}: no copyright and licence header")

    if p.name != "audit_sources.py":
        for n, line in enumerate(text.splitlines(), 1):
            if WINDOWS.search(line):
                fail(f"{rel}:{n}: a word of the Windows build: {WINDOWS.search(line).group(0)}")

    if b"\r" in raw:
        fail(f"{rel}: CR in a text file")

    if p.name not in TRANSLATED and p.suffix.lower() != ".xml":
        for n, line in enumerate(text.splitlines(), 1):
            if re.search(JAPANESE, line):
                fail(f"{rel}:{n}: Japanese text outside the translated files")
            if re.search(SPANISH, line):
                fail(f"{rel}:{n}: Spanish text outside the translated files")

# versions
src = ROOT / "src"
vh = (src / "version.h").read_text(encoding="utf-8")
if not re.search(r'#define MUELLE_VERSION_STR\s+"\d+\.\d+\.\d+"', vh):
    fail("version.h: no MUELLE_VERSION_STR")
for f in [p for p in files if p.name not in VERSION_EXEMPT and p.suffix in {".c", ".h", ".in", ".desktop", ".sh"}]:
    text = f.read_text(encoding="utf-8")
    if f.name.endswith(".metainfo.xml.in"):
        # the history of releases: each earlier one keeps its own number; the newest is the current one
        releases = re.findall(r'<release version="([^"]+)"', text)
        if not releases or releases[0] != "@VERSION@":
            fail(f"{f.relative_to(ROOT)}: the first release is not @VERSION@")
        text = re.sub(r'<release version="\d+\.\d+\.\d+" date="\d{4}-\d\d-\d\d">', "", text)
    if re.search(r'\b\d+\.\d+\.\d+\b', text):
        fail(f"{f.relative_to(ROOT)}: a version written by hand (it belongs in src/version.h)")

# string table completeness
ui = (src / "ui_strings.h").read_text(encoding="utf-8")
enum_body = re.search(r"enum \{\s*(S_[A-Z0-9_]+) = 0,(.*?)S_COUNT", ui, re.S)
ids = [enum_body.group(1)] + re.findall(r"S_[A-Z0-9_]+", enum_body.group(2))
columns = ui.split("/* ------------------------------------------------------------------ ")[1:]
if len(columns) != 3:
    fail(f"string table: {len(columns)} language columns, expected 3")
for col in columns:
    name = col.split()[0]
    have = set(re.findall(r"\[(S_[A-Z0-9_]+)\]\s*=", col))
    missing = [i for i in ids if i not in have]
    extra = sorted(have - set(ids))
    if missing:
        fail(f"string table {name}: missing {missing}")
    if extra:
        fail(f"string table {name}: not in the enum {extra}")

# dead code


def code_only(text: str) -> str:
    """C source without comments, string literals and character literals, which may name a
    function without using it."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith("/*", i):
            i = text.index("*/", i + 2) + 2
        elif text.startswith("//", i):
            i = text.find("\n", i)
            i = n if i < 0 else i
        elif c in "\"'":
            j = i + 1
            while text[j] != c:
                j += 2 if text[j] == "\\" else 1
            out.append(c + c)
            i = j + 1
        else:
            out.append(c)
            i += 1
    return "".join(out)


DEFINITION = re.compile(r"^[A-Za-z_][\w \t\*]*?\b([A-Za-z_]\w*)\s*\(([^;{}]*)\)\s*\{", re.M)
PROTOTYPE = re.compile(r"^(?!extern)(?!#)[A-Za-z_][^;{}\n]*\([^;{}]*\);", re.M)


def unused(sources: dict) -> list:
    """Functions defined in "sources" (name -> C text) that nothing else names. A header's
    prototypes are not uses; its macros are (TR calls trv)."""
    code = {k: PROTOTYPE.sub("", code_only(v)) if k.endswith(".h") else code_only(v) for k, v in sources.items()}
    everything = "\n".join(code.values())
    # a G_DEFINE_..._TYPE(Name, prefix, ...) uses prefix_init and prefix_class_init
    for prefix in re.findall(r"G_DEFINE_\w*TYPE\s*\(\s*\w+\s*,\s*(\w+)", everything):
        everything += f"\n{prefix}_init {prefix}_class_init"
    defined = [m.group(1) for c in code.values() for m in DEFINITION.finditer(c)]
    return [d for d in defined if d != "main" and len(re.findall(rf"\b{d}\b", everything)) < 2]


# calibration: a known answer first, or the check proves nothing
_probe = {"a.c": 'int used(void) { return 1; }\nint idle(void)\n{\n\treturn "used()"[0];\n}\n'
                 'int viaMacro(int x)\n{\n\treturn x;\n}\nint main(void)\n{\n\treturn USE(); /* idle() */\n}\n'
                 'G_DEFINE_FINAL_TYPE(Thing, thing, G_TYPE_OBJECT)\nstatic void thing_init(Thing* t)\n{\n}\n',
          "a.h": "int used(void);\nint idle(void);\nint viaMacro(int x);\n#define USE() viaMacro(used())\n"}
if unused(_probe) != ["idle"]:
    fail(f"dead-code check is not calibrated: {unused(_probe)} instead of ['idle']")
else:
    c_files = {p.name: p.read_text(encoding="utf-8") for p in sorted(src.glob("*.c"))}
    header_text = (src / "muelle.h").read_text(encoding="utf-8")
    # the header's macros count as uses (TR calls trv); it defines no function itself
    for name in unused({**c_files, "muelle.h": header_text}):
        fail(f"src: function {name} is defined but never used")
    header = code_only(header_text)
    body = "\n".join(code_only(t) for t in c_files.values())
    defined = {m.group(1) for t in c_files.values() for m in DEFINITION.finditer(code_only(t))}
    for name in re.findall(r"^(?!extern)[A-Za-z_][\w \t\*]*?\b([A-Za-z_]\w*)\s*\([^;{}()]*\);", header, re.M):
        if name not in defined:
            fail(f"src/muelle.h: {name} is declared but not defined")
    globals_ = re.findall(r"^extern [^;(]*?\b(\w+)\s*(?:\[[^\]]*\])?;", header, re.M)
    globals_ += re.findall(r"^extern [^;(]*\(\s*\*\s*(\w+)\s*\)", header, re.M)     # pointers to functions
    for name in globals_:
        if len(re.findall(rf"\b{name}\b", body)) < 2:
            fail(f"src/muelle.h: global {name} is not used")

print(f"audited {len(files)} files under {ROOT}")
for p in problems:
    print("  FAIL", p)
print("  CLEAN" if not problems else f"  {len(problems)} problem(s)")
sys.exit(1 if problems else 0)
