# TLC Loads — native desktop board

Native Qt Quick 6 desktop client for the public TLC Loads board. One CMake
project builds Linux and Windows from the same QML/GEO/code; only storage and
theme adapters differ by platform.

Version 0.4.1 fixes Rate Check observed-rates equipment handling across the board
(all board equipment values) with a safe fallback for older rate endpoints.
Version 0.4.0 added Post a Load and Request dispatch. Writes use the native
`QNetworkAccessManager` with no embedded browser engine, no cookies, and no
auth tokens. The one-time Turnstile challenge runs through a loopback-only
`QTcpServer` on `127.0.0.1` at `/turnstile` and opens `challengeUrl` in the
system browser. Escrow stays off (`escrowReady:false`); no card or wallet is
needed in the app. Every dispatched load still needs dispatch-desk approval
and rate confirmation; C.H. Robinson loads follow a separate approval route.

## Build

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
QT_QPA_PLATFORM=offscreen ./build/tlc-loads --self-check
```

## Scope

- `GET /api/posts?limit=5000` and non-fatal `GET /api/config` on the selected server origin.
- Read-only `GET /api/route` and `GET /api/rates` for the selected load, with a
  15-second timeout, an 8 MiB response cap, and a 64-entry / 30-minute in-memory
  cache.
- Route card: miles/time, truck profile, mode/fallback, toll flag and
  finite-only `Canvas` map, OSM attribution. Toll copy never shows a dollar
  cost. Route labels use the approved route wording.
- Rate Check shows observed-lane counts/median/range and the API disclaimer;
  it is not a quoted rate.
- SAFER/FMCSA opens an allowlisted `https://safer.fmcsa.dot.gov` query only;
  no scraping or API call. DOT, then MC, then sanitized name, then generic
  lookup. Calo factoring opens only the allowlisted
  `https://app.calocapital.io/#/funding` URL when `net30` is true.
- `factoringUrl` is parsed from `/api/config` with host/path/hash/no-query
  validation; `escrowCopyState` is ignored for display copy and the approved
  not-live sentence remains.
- Local JSON cache at `$XDG_CACHE_HOME/tlc-loads-linux/posts.json` (or
  `~/.cache/tlc-loads-linux/posts.json`) on Linux; on Windows
  `%LOCALAPPDATA%\Trackwell\tlc-loads\posts.json`.
  `TLC_CACHE_DIR` overrides the cache directory. Linux uses private `0700`
  directory and `0600` file modes and atomic writes.
- Search over lane, equipment, company, commodity, truck length, status, and
  ID; ten equipment chips matching the web board (all eight live types plus Cargo Van and Sprinter Van), load-size and pickup-window filters,
  max-length/max-weight/min-RPM filters with blank-hidden counts, rated-only,
  unpriced-only, saved, and five stable sorts over the live open-load board.
- Saved loads at `$XDG_STATE_HOME/tlc-loads/saved.json` (or
  `~/.local/state/tlc-loads/saved.json`) on Linux; on Windows
  `%LOCALAPPDATA%\Trackwell\tlc-loads\saved.json`. `TLC_STATE_DIR`
  overrides the state directory. Local-only, capped at 100.
- Local backhaul matching and a two-line, copy-only load summary. Backhaul
  matching uses board data only and is a local estimate; no coordinate radius
  is claimed when the board has no coordinates.
- Theme colors read live from
  `~/.local/state/omarchy/current/theme/colors.toml` with a dark fallback on
  Linux. Windows uses the deterministic dark fallback palette; both use the
  Basic Qt Quick Controls style.
- Write endpoints are allowlisted in `src/api_client.cpp`: `POST /api/posts`,
  `POST /api/dispatch-requests`, `GET /api/dispatch-requests/<positive-int>`
  with `x-request-token`, and `GET /api/config`. `terms` is always `net30`.
  Wallet, escrow, agent, admin, and third-party endpoints are refused
  before any request is created; no message, call, email, account, signing, or
  telemetry.
- Posted rates are information only. The dispatch desk approves every load;
  C.H. Robinson loads follow a separate approval route.

## Server origin

The default origin is `https://tlcloads.com`. A different compatible HTTPS
origin can be saved in the Settings panel (`QSettings` key `server/baseUrl`);
`Reset to default` removes that key and restores the default. The app revalidates
the origin before every request and does not fall back to the default when a
custom origin is selected. Debug-only localhost cleartext is limited to
`localhost`, `127.0.0.1`, and `[::1]`; release builds are HTTPS-only.

## License

This project is licensed under the Apache License, Version 2.0. See `LICENSE`.

Packaging assets are staged in `packaging/`; they are not installed by this
repository's build.

## Same-user storage boundary

Local cache and saved files use directory-fd `openat`/`O_NOFOLLOW` traversal,
`fstat` regular-file checks, pre-write `fchmod(0600)`, `renameat`, and directory
`fsync`; there is no post-rename chmod. This prevents symlink swaps in the
traversed parent path. It is same-user hardening, not a boundary against a
process already running as the same user with write access to the private
directory.

## Windows build and packaging

One repo / one CMake project. `WIN32` builds a no-console GUI executable with
`packaging/windows/tlc-loads.rc` version/icon resources and a Win32 storage
adapter (`QSaveFile`, reparse-point rejection, best-effort ACL permissions).
Windows paths use `QStandardPaths::AppLocalDataLocation`/`CacheLocation` under
`%LOCALAPPDATA%\Trackwell\tlc-loads`; `TLC_STATE_DIR` and `TLC_CACHE_DIR`
override them for tests. Linux keeps its XDG paths and POSIX directory-fd
storage hardening.

On a Windows host with Qt 6.5+ MSVC 2022 x64, CMake 3.21+, and PowerShell:

```powershell
.\packaging\windows\build-windows.ps1 -QtDir C:\Qt\6.8.3\msvc2022_64
```

This configures/builds Release, runs CTest, runs `windeployqt --release --qmldir
src --compiler-runtime`, requires `tls\qschannelbackend.dll`, and produces
`dist\tlc-loads-windows-x64-0.4.1-unsigned.zip` plus `dist\SHA256SUMS.txt`.
The build is unsigned; SmartScreen will warn. Verify hashes before running.
CI equivalent: `.github/workflows/windows-portable-zip.yml` on a hosted
`windows-latest` runner, triggered manually or by `windows-*` branches/tags.
The Linux host has no Windows toolchain, so Windows compilation, CTest,
windeployqt, D3D11/software RHI, and SmartScreen behavior are NOT VERIFIED here.

#
## Support

Built in public. The build log is a six-minute podcast: https://tlcloads.com/podcast/
Send sats directly: https://tlcloads.com/podcast/#send-sats — tips/boosts only, not a dispatch fee or escrow.
Lightning Address: podcast@tlcloads.com
Lightning node (keysend): 0229bdcd00af49f5f8467fb16f5cd1c85c2cd50a3913744e7f17fb5d3834a167ca
The show's Podcasting 2.0 value block splits to the same node, so a boost is the tip jar.
No sponsorship, no paid tier — the software stays free.
