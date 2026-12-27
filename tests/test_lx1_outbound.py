#!/usr/bin/env python3
"""Brief 326 strict outbound / LX-1 allowlist guard (static, zero network).

- Local-only Report/Call/Email behavior preserved.
- QNetworkAccessManager post() permitted ONLY in src/api_client.cpp.
- Write endpoints restricted to /api/posts, /api/dispatch-requests,
  /api/dispatch-requests/<positive-int> (GET only), /api/config.
- No payment/escrow/agent/admin/third-party write paths; terms hardcoded net30.
- ChallengeServer is localhost-only, /turnstile-only, state/action/token checked, timed out.
- --self-check remains network-free (no api.loadConfig/refresh in self-check path).
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
FORBIDDEN_PATH_RE = re.compile(
    r"/api/(escrow|btc|deposit|usdc|ads|agent|admin|report|carriers|funnel|podcast)")


def main() -> int:
    failures: list[str] = []
    src_files = sorted(p for p in SRC.rglob("*") if p.is_file() and p.suffix in {".cpp", ".h", ".qml", ".js"})
    for path in src_files:
        text = path.read_text(encoding="utf-8")
        rel = path.relative_to(ROOT)
        if rel.as_posix() != "src/api_client.cpp":
            for needle in ("sendCustomRequest", "QNetworkAccessManager::post"):
                if needle in text:
                    failures.append(f"{rel}: {needle!r} permitted only in src/api_client.cpp")
            if re.search(r"\.\s*post\s*\(", text):
                failures.append(f"{rel}: native post() permitted only in src/api_client.cpp")
            if "WebEngine" in text:
                failures.append(f"{rel}: forbidden WebEngine reference")
        for m in re.finditer(r'"(/api/[^"]*)"', text):
            if FORBIDDEN_PATH_RE.search(m.group(1)):
                failures.append(f"{rel}: forbidden API endpoint literal {m.group(1)!r}")

    api = (SRC / "api_client.cpp").read_text(encoding="utf-8")
    paths = set(re.findall(r'"(/api/[^"]*)"', api))
    allowed = {"/api/posts", "/api/dispatch-requests", "/api/dispatch-requests/%1", "/api/config"}
    if paths - allowed:
        failures.append(f"api_client.cpp unexpected /api literals: {sorted(paths - allowed)}")
    if 'QStringLiteral("terms"), QStringLiteral("net30")' not in api:
        failures.append("api_client.cpp must hardcode terms=net30")
    if 'terms", QStringLiteral("btc")' in api:
        failures.append("api_client.cpp must never send terms=btc")
    if re.search(r'payload\.insert\([^\n]*(card|cvv|cvc|bank|routing|account|iban|swift|ssn|ein|tax|w9|ach|escrow|payment|wallet|invoice)', api, re.I):
        failures.append("api_client.cpp inserts a forbidden financial payload key")
    for required in ("TLC-Loads-Desktop/0.4.0", "x-request-token", "configReadyForWrite",
                     "Human check unavailable. Try again later.", "Human check failed. Try again."):
        if required not in api:
            failures.append(f"api_client.cpp missing required guard/copy: {required}")
    if "m_network.post(" not in api:
        failures.append("api_client.cpp native POST missing")

    challenge = (SRC / "challenge_server.cpp").read_text(encoding="utf-8")
    if "QHostAddress::LocalHost" not in challenge:
        failures.append("challenge_server.cpp must bind LocalHost")
    if "QHostAddress::Any" in challenge or "QHostAddress::AnyIPv4" in challenge:
        failures.append("challenge_server.cpp must never bind Any")
    if "/turnstile" not in challenge:
        failures.append("challenge_server.cpp must accept only /turnstile")
    for needle in ("m_state", "m_action", "DefaultTimeoutMs", "Access-Control-Allow-Private-Network",
                   "Access-Control-Allow-Origin"):
        if needle not in challenge:
            failures.append(f"challenge_server.cpp missing {needle}")
    if "post(" in challenge or "sendCustomRequest" in challenge or "QNetworkAccessManager" in challenge:
        failures.append("challenge_server.cpp must not perform outbound HTTP")

    detail = (SRC / "components/DetailPane.qml").read_text(encoding="utf-8")
    if "Report noted locally — nothing sent." not in detail:
        failures.append("DetailPane.qml: local report notice missing")
    if "backend.openCall(pane.load.id)" not in detail:
        failures.append("DetailPane.qml: explicit Call action missing")
    if "backend.openEmail(pane.load.id)" not in detail:
        failures.append("DetailPane.qml: explicit Email action missing")
    backend = (SRC / "backend.cpp").read_text(encoding="utf-8")
    if "ContactIntent::telUri" not in backend or "ContactIntent::mailtoUri" not in backend:
        failures.append("backend.cpp: contact intents are not validated")
    maincpp = (SRC / "main.cpp").read_text(encoding="utf-8")
    if "if (selfCheckMode)" not in maincpp:
        failures.append("main.cpp: self-check branch missing")
    selfcheck_i = maincpp.find("if (selfCheckMode)")
    if selfcheck_i >= 0:
        branch = maincpp[selfcheck_i:]
        head = branch.split("} else {")[0]
        if "api.loadConfig" in head or "backend.refresh" in head:
            failures.append("main.cpp: self-check must stay network-free")

    if failures:
        for failure in failures:
            print(f"LX1_WRITE_ALLOWLIST_GATE_FAIL {failure}", file=sys.stderr)
        return 1
    print(f"LX1_WRITE_ALLOWLIST_GATE_OK endpoints={len(paths)} sources={len(src_files)} self_check_network_free=true")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
