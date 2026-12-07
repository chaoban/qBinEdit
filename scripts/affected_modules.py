#!/usr/bin/env python3
"""qBinEdit - which modules does a change touch, and what has to be re-checked?

    python scripts/affected_modules.py                 # files changed in git (vs HEAD, incl. untracked)
    python scripts/affected_modules.py src/hexview.cpp # explicit files
    python scripts/affected_modules.py --run build     # also run the automated tests in build/

Prints: the modules owning the changed files, the modules that depend on them
(directly or indirectly), the automated ctest entries to run, and the manual checks
from docs/TESTING.md section E. The module table below is the source of truth;
docs/MODULES.md describes each module in prose.
"""
import argparse
import fnmatch
import os
import subprocess
import sys

# id: (name, file patterns, modules it depends on, ctest entries, manual checks in TESTING.md E)
MODULES = {
    "formats":     ("Core: firmware formats (Intel HEX / S-Record / detect)",
                    ["src/core/formats.*"], [],
                    ["formats", "document_hexview", "ui_mainwindow"], ["E-4", "E-9"]),
    "checksums":   ("Core: checksums / CRC",
                    ["src/core/checksums.*"], [],
                    ["checksums", "ui_checksumdlg"], ["E-6", "E-13"]),
    "search":      ("Core: byte search",
                    ["src/core/search.*"], [],
                    ["search", "ui_mainwindow"], ["E-8", "E-12"]),
    "textutil":    ("Text helpers: parseNumber / parseHexBytes / copy-as text",
                    ["src/dialogs.*"], [],
                    ["ui_textutil", "document_hexview"], ["E-16"]),
    "document":    ("Document: data, load/save, undo, change tracking, gap mask",
                    ["src/document.*"], ["formats"],
                    ["document_hexview", "ui_mainwindow"], ["E-7", "E-9", "E-11", "E-12"]),
    "hexview":     ("HexView: display, cursor, selection, typing",
                    ["src/hexview.*"], ["document"],
                    ["document_hexview", "ui_mainwindow"], ["E-1", "E-2", "E-3", "E-4", "E-7", "E-11"]),
    "dialogs":     ("Small dialogs: Go To, Insert / Fill bytes",
                    ["src/dialogs.*"], ["textutil"],
                    ["ui_dialogs"], ["Go To (Ctrl+G)", "Insert (Ins) / Fill (Ctrl+Shift+L)"]),
    "find":        ("Find / Replace dialog (pattern encoding)",
                    ["src/finddialog.*"], ["textutil"],
                    ["ui_find", "ui_mainwindow"], ["E-8", "E-12"]),
    "inspector":   ("Data inspector dock",
                    ["src/datainspector.*"], ["document"],
                    ["ui_inspector"], ["Data inspector (Ctrl+I), toggle Big endian"]),
    "checksumdlg": ("Checksum dialog (background calculation)",
                    ["src/checksumdialog.*"], ["checksums", "document", "textutil"],
                    ["ui_checksumdlg"], ["E-6", "E-13"]),
    "compare":     ("Tab pages: editor page, two-file compare",
                    ["src/tabpages.*"], ["document", "hexview", "formats"],
                    ["ui_compare", "ui_mainwindow"], ["E-5"]),
    "settings":    ("Settings (registry / portable INI), startup, language selection",
                    ["src/appsettings.*", "src/main.cpp"], [],
                    ["ui_settings"], ["Portable INI mode", "Language switch + restart", "Command-line options"]),
    "about":       ("About / license dialogs, publisher info",
                    ["src/aboutdialog.*", "src/appinfo.h", "resources/brand/*"], [],
                    [], ["Help > About (light + dark theme)", "License viewer"]),
    "mainwindow":  ("MainWindow: menus, actions, tabs, file/edit/search flows",
                    ["src/mainwindow.*"],
                    ["formats", "checksums", "search", "textutil", "document", "hexview", "dialogs",
                     "find", "inspector", "checksumdlg", "compare", "settings", "about"],
                    ["ui_mainwindow"], ["E-1", "E-2", "E-10", "E-14", "E-15", "E-16"]),
    "i18n":        ("Translations (zh_TW)",
                    ["resources/i18n/*", "tools/fill_zh_tw.py"], [],
                    [], ["Switch to 繁體中文, check new / changed strings"]),
    "build":       ("Build, resources and packaging",
                    ["CMakeLists.txt", "resources/*.qrc", "resources/*.rc.in", "resources/*.manifest",
                     "resources/icons/*", "packaging/*", "tools/package_portable.sh", "scripts/build_windows.ps1"],
                    [], ["ALL"], ["TESTING A (portable ZIP)", "TESTING B/C (MSIX install)", "TESTING D (WACK)"]),
    "tests":       ("Test code and samples",
                    ["tests/*"], [], ["ALL"], []),
}

ALL_TESTS = ["checksums", "search", "formats", "document_hexview"] + [
    "ui_" + m for m in ("textutil", "dialogs", "find", "inspector", "checksumdlg", "compare", "settings", "mainwindow")]

UI_SOURCE = ("src/",)   # a change here may add or change tr() strings


def changed_files():
    try:
        out = subprocess.run(["git", "diff", "--name-only", "HEAD"], capture_output=True, text=True, check=True).stdout
        new = subprocess.run(["git", "ls-files", "--others", "--exclude-standard"],
                             capture_output=True, text=True, check=True).stdout
    except (OSError, subprocess.CalledProcessError) as e:
        sys.exit(f"git failed ({e}); pass the changed files explicitly")
    return [f for f in (out + new).splitlines() if f.strip()]


def owners(path):
    p = path.replace("\\", "/")
    return [m for m, (_, pats, *_rest) in MODULES.items() if any(fnmatch.fnmatch(p, pat) for pat in pats)]


def dependents_of(changed):
    """Modules that depend on any changed module, directly or indirectly."""
    result = set(changed)
    grew = True
    while grew:
        grew = False
        for m, (_, _, deps, _, _) in MODULES.items():
            if m not in result and any(d in result for d in deps):
                result.add(m)
                grew = True
    return result


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("files", nargs="*", help="changed files (default: git diff vs HEAD + untracked)")
    ap.add_argument("--run", metavar="BUILD_DIR", help="run the automated tests with ctest in BUILD_DIR")
    args = ap.parse_args()

    files = args.files or changed_files()
    if not files:
        print("No changed files.")
        return 0

    direct, unknown = set(), []
    for f in files:
        o = owners(f)
        direct.update(o)
        if not o:
            unknown.append(f)
    affected = dependents_of(direct)

    print("Changed files:")
    for f in files:
        print(f"  {f}  ->  {', '.join(owners(f)) or '(no module: docs / other)'}")
    print("\nModules changed directly:")
    for m in sorted(direct):
        print(f"  {m:12s} {MODULES[m][0]}")
    indirect = sorted(affected - direct)
    print("\nModules affected through dependencies:")
    print("  " + (", ".join(indirect) if indirect else "(none)"))

    tests = set()
    for m in affected:
        tests.update(MODULES[m][3])
    if "ALL" in tests:
        tests = set(ALL_TESTS)
    manual = []
    for m in sorted(affected):
        for item in MODULES[m][4]:
            if item not in manual:
                manual.append(item)
    # TESTING.md E items first, in numeric order, then the extra checks
    manual.sort(key=lambda x: (0, int(x[2:])) if x.startswith("E-") and x[2:].isdigit() else (1, 0))
    if any(f.replace("\\", "/").startswith(UI_SOURCE) for f in files):
        manual.append("If UI strings changed: lupdate -> tools/fill_zh_tw.py -> lrelease")

    print("\nAutomated tests for the affected modules:")
    print("  " + (", ".join(t for t in ALL_TESTS if t in tests) or "(none)"))
    print("  Rule: always run the FULL suite before a commit (ctest, about 3 s) - it is what catches")
    print("        a change in one module breaking another.")
    print("\nManual checks (docs/TESTING.md section E unless noted):")
    for item in manual:
        print(f"  [ ] {item}")
    if unknown:
        print("\nNot mapped to a module (add a pattern to MODULES if this is code):")
        for f in unknown:
            print(f"  {f}")

    if args.run:
        env = dict(os.environ, QT_QPA_PLATFORM="offscreen")
        print(f"\nRunning ctest in {args.run} ...")
        return subprocess.run(["ctest", "--output-on-failure", "-C", "Release"], cwd=args.run, env=env).returncode
    return 0


if __name__ == "__main__":
    sys.exit(main())
