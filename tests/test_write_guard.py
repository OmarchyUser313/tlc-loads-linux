#!/usr/bin/env python3
"""Brief 326 static guard: strict write allowlist, no forbidden UI copy, version/workflow."""
from __future__ import annotations
import re, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"

def main() -> int:
    failures: list[str] = []
    api = (SRC / "api_client.cpp").read_text(encoding="utf-8")
    api_h = (SRC / "api_client.h").read_text(encoding="utf-8")
    challenge = (SRC / "challenge_server.cpp").read_text(encoding="utf-8")
    challenge_h = (SRC / "challenge_server.h").read_text(encoding="utf-8")
    # Endpoint allowlist: every /api/ literal in api_client.cpp must be one of the allowed set.
    paths = set(re.findall(r'"(/api/[^"]*)"', api))
    allowed = {"/api/posts", "/api/dispatch-requests", "/api/dispatch-requests/%1", "/api/config"}
    extra = paths - allowed
    if extra:
        failures.append(f"api_client.cpp unexpected /api literal(s): {sorted(extra)}")
    forbidden_path_re = re.compile(r"/api/(escrow|btc|deposit|usdc|ads|agent|admin|report|carriers|funnel|podcast)")
    for match in re.finditer(r'"(/api/[^"]*)"', api):
        if forbidden_path_re.search(match.group(1)):
            failures.append(f"api_client.cpp forbidden API path literal: {match.group(1)}")
    if 'payload.insert(QStringLiteral("terms"), QStringLiteral("net30"))' not in api:
        failures.append("api_client.cpp must hardcode terms=net30")
    if re.search(r'payload\.insert\([^\n]*(card|cvv|bank|routing|account|iban|swift|ssn|ein|tax|w9|ach|escrow|payment|wallet|invoice)', api, re.I):
        failures.append("api_client.cpp inserts a forbidden financial payload key")
    if re.search(r'https?://(?!127\.0\.0\.1)', api):
        failures.append("api_client.cpp must not contain external URLs")
    if "TLC-Loads-Desktop/0.4.1" not in api:
        failures.append("api_client.cpp User-Agent must be TLC-Loads-Desktop/0.4.1")
    # Challenge server localhost-only + /turnstile + validation + timeout.
    if "QHostAddress::LocalHost" not in challenge or "QHostAddress::Any" in challenge or "QHostAddress::AnyIPv4" in challenge:
        failures.append("challenge_server.cpp must bind LocalHost only")
    for needle in ("/turnstile", "m_state", "m_action", "DefaultTimeoutMs", "Access-Control-Allow-Private-Network", "Access-Control-Allow-Origin"):
        if needle not in challenge and needle not in challenge_h:
            failures.append(f"challenge_server missing required control: {needle}")
    if "post(" in challenge or "sendCustomRequest" in challenge:
        failures.append("challenge_server.cpp must not perform outbound HTTP")
    if "QDesktopServices::openUrl" not in challenge:
        failures.append("challenge_server.cpp must open challenge via system browser")
    if "WebEngine" in api or "WebEngine" in challenge or "WebEngine" in (ROOT / "CMakeLists.txt").read_text(encoding="utf-8"):
        failures.append("Qt WebEngine must not be used")
    # Version bump.
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    if "project(TlcLoads VERSION 0.4.1" not in cmake:
        failures.append("CMake version must be 0.4.1")
    if '"0.4.1"' not in (SRC / "main.cpp").read_text(encoding="utf-8"):
        failures.append("main.cpp version must be 0.4.1")
    rc = (ROOT / "packaging/windows/tlc-loads.rc").read_text(encoding="utf-8")
    if "FILEVERSION 0,4,1,0" not in rc or "0.4.1" not in rc:
        failures.append("tlc-loads.rc must be 0.4.1 numeric+string")
    # Workflow stays untouched.
    workflow = ROOT / ".github/workflows/windows-portable-zip.yml"
    import hashlib
    if hashlib.sha256(workflow.read_bytes()).hexdigest() != "c73d4a2fd4c1777c3fa0720ad65036dcdfd00d0ccdd3d2c7356534c67db6856c":
        failures.append("windows-portable-zip.yml hash changed")
    # Forbidden terms in user-visible string literals / QML copy (excluding parser regex code).
    forbidden = re.compile(r"\b(broker|llc|guarantee|guaranteed|promise|payment|payout|miley|cocoa|auto-book)\b", re.I)
    for qml in sorted((SRC).rglob("*.qml")):
        text = qml.read_text(encoding="utf-8")
        for ln, line in enumerate(text.splitlines(), 1):
            if re.search(r'\b(?:text|placeholderText|accessibleName|title)\s*:', line) or "QStringLiteral" in line:
                if forbidden.search(line) and "kUserAgent" not in line:
                    failures.append(f"{qml.relative_to(ROOT)}:{ln}: forbidden copy term in visible string")
    for cpp in [SRC / "api_client.cpp", SRC / "backend.cpp", SRC / "main.cpp"]:
        text = cpp.read_text(encoding="utf-8")
        for ln, line in enumerate(text.splitlines(), 1):
            if "QStringLiteral(" not in line and "return QStringLiteral" not in line:
                continue
            if any(skip in line for skip in ("QRegularExpression", "forbiddenFinancialKey", "isForbiddenKey", "fieldCopy", "test", "kUserAgent")):
                continue
            if forbidden.search(line):
                failures.append(f"{cpp.relative_to(ROOT)}:{ln}: forbidden term in copy literal")
    if failures:
        for f in failures:
            print(f"WRITE_GUARD_FAIL {f}", file=sys.stderr)
        return 1
    print(f"WRITE_GUARD_OK endpoints={len(paths)} forbidden_copy_hits=0 version=0.4.1 workflow_pinned=true")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
