# Testing

There is no unit-test framework and no CI. Evidence comes from the `/WX` [build](BUILD.md) plus driving the real app with the scripts in `tests/`.

## Safety

**Some of these scripts overwrite your settings or the installed exe. Back up before you run any of them.**

| At risk | Script | What happens |
|---|---|---|
| Installed exe | `tests\live\deploy.ps1`, `tests\live\selfupdate_test.ps1` | Replaced and left replaced. No backup is taken. |
| Settings (ini) | `tests\updater\remaining.py`, `rollback_probe.py`, `ui_verify.py` | Overwritten with the copy saved by the last `regression.py` run |
| Settings (ini) | `tests\live\audit_fix_tests.ps1`, `tests\signed-update\` | Another build runs against your ini. Nothing restores it. |

The files a backup covers:

- ini: `%APPDATA%\Henry++\Mem Reduct\memreduct.ini`
- autorun: the HKCU Run value `Mem Reduct`
- installed exe: `C:\Program Files\Mem Reduct\memreduct.exe`

Back up, from an elevated PowerShell of your own account, in the repo root:

```powershell
& {
  $ErrorActionPreference = 'Stop'
  $bak = "local\test-backup\$(Get-Date -Format yyyyMMdd-HHmmss)"
  New-Item -ItemType Directory -Force $bak | Out-Null
  Copy-Item "$env:APPDATA\Henry++\Mem Reduct\memreduct.ini" $bak
  Copy-Item 'C:\Program Files\Mem Reduct\memreduct.exe' $bak
  (Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run').'Mem Reduct' | Set-Content "$bak\autorun.txt"
  "backup: $bak"
}
```

Restore, with the folder the backup printed. It stops the app and overwrites all three with the backup:

```powershell
& {
  $ErrorActionPreference = 'Stop'
  $bak = 'local\test-backup\<folder>'
  $value = Get-Content "$bak\autorun.txt"   # fails here, before any change, if the folder is wrong
  Stop-Process -Name memreduct -Force -ErrorAction SilentlyContinue
  Start-Sleep 1
  Copy-Item "$bak\memreduct.exe" 'C:\Program Files\Mem Reduct\memreduct.exe' -Force
  Copy-Item "$bak\memreduct.ini" "$env:APPDATA\Henry++\Mem Reduct\memreduct.ini" -Force
  $run = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
  if ($value) { Set-ItemProperty $run 'Mem Reduct' $value }
  else { Remove-ItemProperty $run 'Mem Reduct' -ErrorAction SilentlyContinue }
  Start-Process 'C:\Program Files\Mem Reduct\memreduct.exe'
}
```

Also:

- Remove temporary instrumentation before committing.
- The probes use Python 3 (stdlib `ctypes` only) and Windows PowerShell 5. Run them from an elevated shell when the app is elevated.
- The probes act on the first `memreduct.exe` they find, so run only the copy you mean to test.

## Change to check

Run from the repo root. Script names below are in `tests\live\`.

| Change | Check |
|---|---|
| Tray/menu dispatch | `python tests\live\tray_menu_probe.py` then `python tests\live\tray_menu_select.py 165`, and confirm the clean; `StatisticLastReduct` in the ini must change. Control: `python tests\live\mr_ctl.py 103`. Posting 165 directly bypasses the popup and proves nothing. |
| Menu contents/order | `python tests\live\tray_menu_dump.py` |
| Cleaning/threading | `python tests\live\clean_probe.py 180 8` (standby/modified/working-set deltas); `python tests\live\ui_latency.py 25` (worst UI stall; measured: fork 7 ms vs 3.5.2 299 ms) |
| Smart standby / pagefile guard | Back up. Quit the app, set the ini thresholds (`SmartStandbyEnable`, `SmartStandbyListMB`, `SmartStandbyFreeMB`, `PagefileGuardPercent`) so they trigger, and start it: it reads the ini at startup. Smart standby purge must not change `StatisticLastReduct`. Guard: `clean_probe.py 183`, skipped vs flushed. Afterwards quit the app, restore the ini byte-for-byte and start it. |
| Update dialog | `python tests\live\update_probe.py` (the dialog must stay open) |
| Self-update | Back up, then the [self-update test](#replacing-the-installed-exe) |
| Update signature or hash checks | [Signed-update harness](#signed-update-harness) |
| Row colours, report, About | Screenshot the real window. Colour checks are visual only. |

## Command IDs

| ID | Command |
|---|---|
| 103 | Clean button |
| 162 | Check for updates |
| 163 | About |
| 164 | Show/hide window |
| 165 | Tray Clean |
| 171 | Tray Exit |
| 180–187 | Clean one cleaning area, without confirmation (180 working set, 183 modified page list, 184 standby list) |
| 188 | Pagefile report |

103 and 165, and so `ui_latency.py`, first ask for confirmation unless `IsShowReductConfirmation` is `false`. Nothing is cleaned, and no timing means anything, until you answer Yes. Ticking "Do not ask again" changes the ini.

## Live probes (`tests\live\`)

None of these replaces the installed exe or restores anything.

| Script | Purpose | Changes |
|---|---|---|
| `mr_ctl.py <id>` | Posts a command to the main window; other probes import it | Whatever the command does; menu toggles write the ini |
| `clean_probe.py <id> [wait_s]` | Memory counters before and after a command | Cleans; updates `StatisticLastReduct` in the ini |
| `ui_latency.py [seconds]` | Clicks Clean and measures the worst UI stall | Cleans; updates the ini |
| `tray_menu_probe.py` | Opens the tray menu as Explorer does | Nothing by itself |
| `tray_menu_select.py <id>` | Picks a top-level item in the open menu by keyboard | Whatever the item does |
| `tray_menu_dump.py` | Prints the tray submenus (cleaning areas, limit, interval) with check states | Nothing |
| `update_probe.py` | Checks for updates and logs the app's windows for 10 s | Shows the window; leaves the dialog open |

## Replacing the installed exe

> **Warning.** All three commands here stop the running app. The first two leave the installed exe replaced; the third runs the original 3.5.2 against your ini. None takes a backup: [back up first](#safety).

Run them from an elevated shell.

**`deploy.ps1`** copies `bin\64\memreduct.exe` over the installed copy, hash-checks and restarts it. It stops the app before copying, so build first.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tests\live\deploy.ps1
```

**`selfupdate_test.ps1 -NewExe <exe> [-InstallDir <dir>]`** runs `<exe> /u /S /D=<dir>`, where `<dir>` is the installed copy's folder unless you give another. It checks 7 points: old instance exited, hash, single instance, path, no `.old`, ini unchanged, autorun unchanged. It only compares the ini and autorun; it does not restore them. It passes no `/H=`, so it covers the path used by callers before 3.5.3.2, not the hash re-check. With another `-InstallDir`, quit other copies first.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tests\live\selfupdate_test.ps1 -NewExe <exe>
```

**`audit_fix_tests.ps1`** checks that a malformed `/D=` changes nothing, and that starting the fork shows a running original 3.5.2. It needs the installed copy running, a build in `bin\64` and the 3.5.2 backup in `local\backup\` (this PC only). It restarts the installed copy at the end. If it stops on an error partway, the original may still be running: quit it first.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tests\live\audit_fix_tests.ps1
```

## Signed-update harness

`tests\signed-update\` tests the app's signature and hash checks against a local server. Working files go to its `out\` folder. Past results: `local/evidence/audit-3-signing/test3.md` (this PC only).

**Current state: written for 3.5.3.2.** `build_variants.sh` lowers the version only where `src/app.h` says `3.5.3.2`. At a later version the test copy keeps that version (only its update URL changes), `make_manifest.py` still offers `3.5.3.2`, and no app update is offered. `valid`, `crlf` and `badhash` cannot be exercised until the version strings in both scripts are updated.

> **Warning.** [Back up first](#safety). The test copy uses your real ini. `build_variants.sh` and `race.ps1` kill running copies, and nothing restarts the installed one. `state.ps1` deletes `E:\u.exe`.

| Script | Purpose | Kills / replaces / changes |
|---|---|---|
| `build_variants.sh` (Git Bash) | Builds the served exe into `out/www` and a test copy, meant to be 3.5.3.0, that checks `http://127.0.0.1:8765/VERSION` into `out/app` | **Kills copies running from the repo**, overwrites `bin\64`, edits `src/app.h` and restores it on exit |
| `make_manifest.py <case>` | Writes `out/www/VERSION`: `valid`, `tampered`, `unsigned`, `badhash`, `lonecr`, `crlf`. Needs the `cryptography` package and `MEMREDUCT_SIGNING_KEY` set to the [private key](RELEASING.md#signing) | Signs with the real release key: never publish its output |
| `slow_server.py` | Serves `out/www` on port 8765, sending the exe slowly like a real download | Nothing |
| `race.ps1 -Exe <test copy>` | Starts the test copy pinned to one CPU to race the download thread's exit | **Kills every running copy** |
| `poke.py <pid>` | Sends messages that make the update dialog re-read its page, and reports survival | Nothing |
| `state.ps1` | Reports the test copy's version, whether it equals the served exe, leftover `.old` and running instances | **Deletes `E:\u.exe`** |

To run a case:

1. Build the variants in Git Bash: `bash tests/signed-update/build_variants.sh`. A failed build does not stop the script, so check for three `built` lines. If the script is interrupted, check `git diff src/app.h`.
2. Set `MEMREDUCT_SIGNING_KEY`, then `python tests\signed-update\make_manifest.py <case>`.
3. In a second shell: `python tests\signed-update\slow_server.py`.
4. Quit every running copy. They share one mutex, so the test copy would otherwise only bring up the installed one, and the probes would drive that.
5. From an elevated shell, start `tests\signed-update\out\app\memreduct.exe`, post 164 and 162 with `mr_ctl.py`, and answer the dialogs.
6. Quit the test copy and restore.

A successful install replaces `out\app\memreduct.exe` with the served build, which checks GitHub again. Rebuild before the next case.

## Updater suite (`tests\updater\`)

> **Warning.** [Back up first](#safety). `remaining.py`, `rollback_probe.py` and `ui_verify.py` **overwrite your ini** with `tests\updater\out\ini-before.ini`, saved by the last `regression.py` run. Settings changed since that run are lost. Run them only straight after `regression.py`, with no settings changes in between.

Run `regression.py` first; the other three reuse its helpers and its saved baseline in `out\`.

```powershell
python tests\updater\regression.py
python tests\updater\remaining.py
python tests\updater\rollback_probe.py
python tests\updater\ui_verify.py
```

| Script | Purpose |
|---|---|
| `regression.py` | Builds, then runs `/u /S /D=` against copies in `out\`: folder with spaces, trailing slash, no running target, another instance running; also locked and read-only targets, stale `.old`, `/u` without `/D=`, About, update dialog, tray Show/Hide |
| `remaining.py` | Locked and read-only targets; repeats the stale `.old`, `/u` without `/D=`, About, update dialog and tray checks |
| `rollback_probe.py` | Forces a copy failure and checks the original is restored |
| `ui_verify.py` | About text through UI Automation; the update dialog stays open for ten seconds |

The suite **kills every running copy**, replaces exes only under `out\`, writes the saved ini back if it changed (`regression.py` also the Run values), and restarts the installed copy. A run that is killed outright restores nothing. `out\` holds a copy of your ini and your HKCU Run values, so don't share it.

**Current state:** `regression.py`, `remaining.py` and `ui_verify.py` expect version `3.5.3.1`, so their version and About checks fail on later builds. Past results: `local/evidence/audit-2-updater/test2.md` (this PC only).

## Untested

Tested only on Windows 11 Enterprise 25H2 (26200) with two pagefiles. Windows 10, many-pagefile machines and real taskbar mouse clicks are untested.
