TLC LOADS — WINDOWS PORTABLE ZIP (UNSIGNED)

Version: 0.4.1
Build: unsigned x64 portable zip
This is an internal test build. It is not code-signed. Do not distribute it
publicly. No download page or public link exists.

WHAT IS IN THE ZIP
  tlc-loads.exe
  Qt runtime + QML imports (including tls\qschannelbackend.dll)
  MSVC runtime DLLs
  NOTICE-GEO.txt
  README-WINDOWS.txt
  (SHA256SUMS.txt is supplied alongside the zip, not inside it.)

VERIFY BEFORE RUNNING
  1. Verify the zip hash from the separate message that delivered the zip:
       Get-FileHash .\tlc-loads-windows-x64-0.4.1-unsigned.zip -Algorithm SHA256
     It must match the hash in that message.
  2. Extract the zip to a new folder.
  3. Verify the executable against the accompanying manifest:
       Get-FileHash .\tlc-loads.exe -Algorithm SHA256
       Get-Content .\SHA256SUMS.txt
     The tlc-loads.exe line must match.
  4. Only after both hashes match: right-click tlc-loads.exe and choose Run.
     If Windows SmartScreen appears, use "More info" then "Run anyway" only
     after the hash match. Never disable SmartScreen globally.

FIRST-RUN SMOKE CHECKLIST (operator)
  1. Launch: no console window; title and icon are correct.
  2. Board loads current /api/posts over HTTPS with no TLS or firewall error.
  3. Board map: state outlines, lakes, load pins, and radius ring render.
  4. Route view: route basemap and green route/endpoints render; toll/rate rows
     are readable.
  5. Search, equipment, load size, pickup, max length/weight, rated, saved and
     radius/deadhead controls all respond without overlap.
  6. SAFER opens safer.fmcsa.dot.gov; Calo appears only for net30; copy/save
     work. No automatic call, email, text, or form submission occurs.
  7. Try 100%, 125%, and 150% display scaling and maximize/restore. No clipped
     buttons; if a control clips, report the exact resolution/scaling.
  8. Close and reopen. Saved IDs/cache live under
     %LOCALAPPDATA%\Trackwell\tlc-loads (no .local or .cache folder is created
     on Windows). No admin prompt and no crash log containing secrets.

NOT VERIFIED BY THE LINUX BUILDER
  MSVC compile, Windows CTest, windeployqt, D3D11/software RHI, SmartScreen,
  mixed-DPI behavior, and this smoke checklist require an actual Windows host.
  Report exact failures; do not assume parity from the Linux build.

Standing business rules unchanged: Trackwell is an independent US freight
dispatch agency. Loads stay in the carrier's name under the carrier's MC. The dispatch
desk approves every booked/dispatched load; C.H. Robinson loads follow a separate approval route.
Rates and loads are subject to confirmation.
