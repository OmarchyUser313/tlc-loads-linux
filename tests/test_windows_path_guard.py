#!/usr/bin/env python3
"""Linux-runnable regression for the build-windows.ps1 path guard.

This does not execute PowerShell. It checks the containment order in the
script and mirrors the exact normalization rules with ntpath so the dangerous
inputs are deterministically rejected on a host without Windows.
"""
from __future__ import annotations

import ntpath
import re
import sys
from pathlib import Path

REPO = r"C:\repo"
SEP_RE = re.compile(r"(^|[\\/])\.\.([\\/]|$)")
DOT_SEP_RE = re.compile(r"(^|[\\/])\.([\\/]|$)")


def normalize_or_reject(raw: str, repo: str = REPO) -> str:
    if raw is None or not raw.strip():
        raise ValueError("empty path")
    if SEP_RE.search(raw):
        raise ValueError("dot-dot traversal")
    if DOT_SEP_RE.search(raw):
        raise ValueError("dot segment")
    candidate = raw if ntpath.isabs(raw) else ntpath.join(repo, raw)
    full = ntpath.normpath(candidate)
    drive, tail = ntpath.splitdrive(full)
    root = drive + (ntpath.sep if tail.startswith((ntpath.sep, "/")) else "")
    if not root or full.lower() == root.lower():
        raise ValueError("filesystem root")
    full = full.rstrip("\\/")
    if not full:
        raise ValueError("normalized empty")
    repo_clean = repo.rstrip("\\/")
    if full.lower() == repo_clean.lower():
        raise ValueError("repo root")
    prefix = repo_clean + "\\"
    if not full.lower().startswith(prefix.lower()):
        raise ValueError("outside repo")
    return full


def check_script_order(script: str) -> None:
    body = script[script.index("function Resolve-SafeRepoPath"):]
    get_full = body.index("$full = [IO.Path]::GetFullPath")
    get_root = body.index("$root = [IO.Path]::GetPathRoot")
    trim = body.index("$full = $full.TrimEnd")
    repo_equal = body.index("$full.Equals($Repo")
    prefix = body.index("$full.StartsWith($RepoPrefix")
    dot_guard = body.index("'.' segments are not allowed")
    traversal = body.index("'..' traversal is not allowed")
    assert traversal < get_full, "dot-dot guard must precede GetFullPath"
    assert dot_guard < get_full, "dot guard must precede GetFullPath"
    assert get_full < get_root < trim < repo_equal < prefix, (
        "normalization order must be GetFullPath -> GetPathRoot -> TrimEnd -> "
        "repo equality -> repo prefix"
    )


def main() -> int:
    script_path = (Path(sys.argv[1]) if len(sys.argv) > 1
                   else Path(__file__).resolve().parent.parent
                   / "packaging/windows/build-windows.ps1")
    script = script_path.read_text(encoding="utf-8")
    check_script_order(script)

    repo_with_sep = REPO + "\\"
    repo_with_dot = REPO + "\\."
    cases = [
        ("repo with trailing sep", repo_with_sep, False),
        ("repo with trailing slash", REPO + "/", False),
        ("repo with dot", repo_with_dot, False),
        ("repo with slash-dot", REPO + "/.", False),
        ("dot", ".", False),
        ("drive root", "C:\\", False),
        ("drive root slash", "C:/", False),
        ("unc share root", "\\\\server\\share\\", False),
        ("dot-dot escape", "..\\evil", False),
        ("nested dot-dot", "C:\\repo\\..\\evil", False),
        ("sibling prefix", REPO + "-evil", False),
        ("absolute sibling", "C:\\repo-evil\\dist", False),
        ("repo itself", REPO, False),
        ("valid relative dist", "dist\\", True),
        ("valid relative build", "build-win", True),
        ("valid absolute", "C:\\repo\\dist", True),
        ("valid with trailing sep", "C:\\repo\\dist\\", True),
        ("valid dist slash", "dist/", True),
    ]
    accepted = []
    for label, raw, should_accept in cases:
        try:
            value = normalize_or_reject(raw)
            ok = should_accept
        except ValueError:
            value = "<rejected>"
            ok = not should_accept
        if not ok:
            raise AssertionError(f"{label}: raw={raw!r} result={value!r}")
        accepted.append((label, value))

    # N-88-1: a trailing-separator OutDir must normalize to the same parent as
    # the generated zip path, not be falsely rejected by the parent check.
    out_dir = normalize_or_reject("dist\\")
    zip_path = ntpath.join(out_dir, "tlc-loads-windows-x64-0.3.0-unsigned.zip")
    assert ntpath.dirname(zip_path).lower() == out_dir.lower()

    print(f"WIN_PATH_GUARD_OK cases={len(cases)} accepted={len(accepted)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
