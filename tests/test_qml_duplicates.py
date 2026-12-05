#!/usr/bin/env python3
"""Static QML duplicate-handler gate for Linux/Omarchy source.

Qt rejects a second Component.onCompleted, or a duplicate signal handler, on
one QML object. qmllint does not reliably catch it, so this gate tracks object
scopes through braces. It is static; the separate smoke targets exercise the
actual QML engine.
"""
from __future__ import annotations

import argparse
import re
import sys
import tempfile
from dataclasses import dataclass, field
from pathlib import Path

HANDLER_RE = re.compile(r"^\s*(Component\.onCompleted|on[A-Z][A-Za-z0-9_]*)\s*:")
PROPERTY_RE = re.compile(r"^\s*(?:readonly\s+)?property\s+[A-Za-z0-9_.<>]+\s+([A-Za-z_][A-Za-z0-9_]*)\s*:")
OBJECT_RE = re.compile(r"^\s*([A-Z][A-Za-z0-9_.]*)\s*\{")
OBJECT_PROP_RE = re.compile(r"^\s*[A-Za-z_][A-Za-z0-9_.]*\s*:\s*([A-Z][A-Za-z0-9_.]*)\s*\{")
EXCLUDE_TYPES = {"Component"}


def sanitize_line(line: str, in_block: bool) -> tuple[str, bool]:
    out: list[str] = []
    i = 0
    quote = None
    while i < len(line):
        c = line[i]
        if in_block:
            end = line.find("*/", i)
            if end < 0:
                return "".join(out), True
            i = end + 2
            in_block = False
            continue
        if quote:
            if c == "\\":
                i += 2
                continue
            if c == quote:
                quote = None
            i += 1
            continue
        if c == "/" and i + 1 < len(line) and line[i + 1] == "/":
            break
        if c == "/" and i + 1 < len(line) and line[i + 1] == "*":
            in_block = True
            i += 2
            continue
        if c in "'\"":
            quote = c
            i += 1
            continue
        out.append(c)
        i += 1
    return "".join(out), in_block


@dataclass
class Scope:
    path: str
    line: int
    depth_after: int
    handlers: dict[str, int] = field(default_factory=dict)
    properties: dict[str, int] = field(default_factory=dict)


def scan_file(path: Path) -> list[str]:
    errors: list[str] = []
    stack: list[Scope] = []
    depth = 0
    in_block = False
    for line_no, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line, in_block = sanitize_line(raw, in_block)
        if not line.strip():
            continue
        handler = HANDLER_RE.match(line)
        prop = PROPERTY_RE.match(line)
        current = stack[-1] if stack else None
        if handler and current:
            name = handler.group(1)
            if name in current.handlers:
                errors.append(f"{path}:{line_no}: duplicate {name} on {current.path} "
                              f"(first at line {current.handlers[name]})")
            else:
                current.handlers[name] = line_no
        if prop and current:
            name = prop.group(1)
            if name in current.properties:
                errors.append(f"{path}:{line_no}: duplicate property '{name}' on {current.path} "
                              f"(first at line {current.properties[name]})")
            else:
                current.properties[name] = line_no
        opens = line.count("{")
        closes = line.count("}")
        obj = OBJECT_RE.match(line) or OBJECT_PROP_RE.match(line)
        if obj and obj.group(1) not in EXCLUDE_TYPES and opens > closes:
            parent = stack[-1].path if stack else path.stem
            stack.append(Scope(f"{parent}/{obj.group(1)}", line_no, depth + opens - closes))
        depth += opens - closes
        while stack and depth < stack[-1].depth_after:
            stack.pop()
    return errors


def self_test() -> int:
    """Prove both root-level and nested duplicate handlers are rejected."""
    fixtures = {
        "root": """import QtQuick
Item {
  id: root
  Component.onCompleted: { }
  Component.onCompleted: { }
}
""",
        "nested": """import QtQuick
Item {
  Rectangle {
    Component.onCompleted: { }
    Component.onCompleted: { }
  }
}
""",
    }
    with tempfile.TemporaryDirectory() as tmp:
        for name, body in fixtures.items():
            path = Path(tmp) / f"{name}.qml"
            path.write_text(body, encoding="utf-8")
            errors = scan_file(path)
            if not errors or "duplicate Component.onCompleted" not in errors[0]:
                print(f"QML_DUPLICATE_SELFTEST_FAIL {name}: {errors}", file=sys.stderr)
                return 1
    print("QML_DUPLICATE_SELFTEST_OK root=1 nested=1")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("root", nargs="?", default=None)
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    root = Path(args.root) if args.root else Path(__file__).resolve().parent.parent / "src"
    files = sorted(root.rglob("*.qml")) if root.is_dir() else [root]
    errors: list[str] = []
    for path in files:
        errors.extend(scan_file(path))
    if errors:
        for error in errors:
            print(f"QML_DUPLICATE_HANDLER_FAIL {error}", file=sys.stderr)
        return 1
    print(f"QML_HANDLER_GATE_OK files={len(files)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
