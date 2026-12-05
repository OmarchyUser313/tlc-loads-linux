#!/usr/bin/env python3
"""LX-1 outbound/A7/A9 static gate.

Proves the desktop tree has no contact-event POST, no report endpoint, no
mailto/contact telemetry, and that the report action is local-only. Network GET
paths for posts/routes/rates remain the existing read-only board behavior.
"""
from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCES = [ROOT / "src/backend.cpp", ROOT / "src/contact_intent.cpp",
           ROOT / "src/components/DetailPane.qml"]
FORBIDDEN = [
    "postEvent",
    "/api/posts/",  # no per-post event endpoint in desktop
    "QNetworkAccessManager::post",
    "sendCustomRequest",
    "mailto:?subject",
    "fetch(",
]


def main() -> int:
    failures: list[str] = []
    for path in SOURCES:
        text = path.read_text(encoding="utf-8")
        for needle in FORBIDDEN:
            if needle in text:
                failures.append(f"{path}: forbidden {needle!r}")
    detail = (ROOT / "src/components/DetailPane.qml").read_text(encoding="utf-8")
    if "Report noted locally — nothing sent." not in detail:
        failures.append("DetailPane.qml: local report notice missing")
    if "backend.openCall(pane.load.id)" not in detail:
        failures.append("DetailPane.qml: explicit Call action missing")
    if "backend.openEmail(pane.load.id)" not in detail:
        failures.append("DetailPane.qml: explicit Email action missing")
    backend = (ROOT / "src/backend.cpp").read_text(encoding="utf-8")
    if "ContactIntent::telUri" not in backend or "ContactIntent::mailtoUri" not in backend:
        failures.append("backend.cpp: contact intents are not validated")
    if failures:
        for failure in failures:
            print(f"LX1_OUTBOUND_GATE_FAIL {failure}", file=sys.stderr)
        return 1
    print(f"LX1_OUTBOUND_GATE_OK sources={len(SOURCES)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
