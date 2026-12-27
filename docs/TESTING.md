# Testing

Three layers, from fast to slow. There is no CI.

| Layer | Command (repo root) | Time | Needs |
|---|---|---|---|
| Property tests | `tests\unit\run.bat` | 25 s | nothing else |
| Proofs | `tests\proofs\run.bat <cbmc.exe>` | 5 min | [CBMC](https://github.com/diffblue/cbmc/releases) 6.11, Python |
| The real app | [Live probes](#live-probes-testslive) | minutes | an elevated prompt |

Run the property tests after every change to `src/`. They clean nothing and write only to `x64\Tests`.

## Property tests (`tests\unit\`)

Each rule is checked on many random inputs, with fake Windows calls where the real ones would change the PC. The first column of the output names the bug the rule would have caught: `F..` and `U..` are bugs found before (fork, upstream), `N..` were found while writing the rules.

- A failure prints its seed. `tests\unit\run.bat tools\msvc <seed> "<part of the rule>"` repeats it.
- **Fixing a bug:** write the rule first and see it fail. Then add the bug to the list in `mutants.py`.
- `python tests\unit\mutants.py` puts every known bug back, one at a time, and requires its rule to fail (5 minutes). A rule that never failed proves nothing.

18 of the fork's 26 known bugs have a rule. Of the 59 older bugs in Henry++'s history only three do (#191, #262, #312). These fork bugs have none:

| Bug | Check |
|---|---|
| F01 tray menu did nothing, F12 second start, F13 restart as the user, F22 and F23 update dialog | the live probes and [`selfupdate_test.ps1`](#replacing-the-installed-exe) |
| F09 `VERSION` named a file that did not exist | [RELEASING](RELEASING.md) |
| F16 a manifest over 4 GB, F21 `sign_version.py` and the app disagree about a manifest | Code review; a test would need the signing key |

## Proofs (`tests\proofs\`)

CBMC reads the real functions from `src/` and tries **every** input, or shows one that breaks the rule. `run.py` also plants a bug for most proofs and requires a counterexample.

What a proof does not cover: `stub/routine.h` stands in for Windows, the buffers have the sizes written in the proof, and the rest of the module around the proven functions is only tested.

## Safety

**Some of these scripts stop the app, and two can replace the installed exe. The probes drive your running copy, so what they change goes into your settings.**

"Installed copy" means what `python tests\live\installed.py path` prints: a copy running from outside the repo, else the one in the HKCU Run value `Mem Reduct`, else `C:\Program Files\Mem Reduct\memreduct.exe`.

| Script | Installed exe | Your settings (ini) | Running app |
|---|---|---|---|
| `tests\live\deploy.ps1` | **Replaced**; the old one is saved in `tests\live\out\` | The new build uses it | Stopped, then the target is started |
| `tests\live\selfupdate_test.ps1` | Untouched | Read | Stopped, restarted |
| The same with `-InstallDir` | **Replaced** if it is in that folder; no backup | The updated copy uses it; a change is reported, not undone | Stopped, restarted |
| `tests\live\audit_fix_tests.ps1` | Untouched | Read | Stopped, restarted |
| `tests\updater\` | Untouched | Read | Stopped, restarted |
| `tests\signed-update\` | Untouched | Read | `race.ps1` stops it and does not restart it; `dialog_test.py` restarts it |
| [Live probes](#live-probes-testslive) | Untouched | The running copy saves what they change | Must be running |

"Read" means a test copy gets its own copy of your ini, under an `out\` folder. Don't share those folders.

`deploy.ps1` and `selfupdate_test.ps1` without `-InstallDir` need no backup. Back up before `-InstallDir`, or before you change settings for a test. From an elevated PowerShell of your own account, in the repo root:

```powershell
& {
  $ErrorActionPreference = 'Stop'
  [Console]::OutputEncoding = [Text.Encoding]::UTF8
  $exe = python tests\live\installed.py path
  if ($LASTEXITCODE) { throw 'installed copy not found' }
  $bak = "local\test-backup\$(Get-Date -Format yyyyMMdd-HHmmss)"
  New-Item -ItemType Directory -Force $bak | Out-Null
  $exe | Set-Content "$bak\exe-path.txt" -Encoding UTF8
  Copy-Item -LiteralPath $exe "$bak\memreduct.exe"
  Copy-Item "$env:APPDATA\Henry++\Mem Reduct\memreduct.ini" $bak
  (Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run').'Mem Reduct' | Set-Content "$bak\autorun.txt" -Encoding UTF8
  "backup: $bak"
}
```

Restore, with the folder the backup printed. It stops the app, overwrites the exe, ini and Run value with the backup, and starts the app again if it was running:

```powershell
& {
  $ErrorActionPreference = 'Stop'
  $bak = 'local\test-backup\<folder>'
  $exe = Get-Content "$bak\exe-path.txt" -Encoding UTF8   # fails here, before any change, if the folder is wrong
  $value = Get-Content "$bak\autorun.txt" -Encoding UTF8
  python tests\live\installed.py stop
  if ($LASTEXITCODE) { throw 'could not stop the app' }
  Copy-Item "$bak\memreduct.exe" -Destination $exe -Force
  Copy-Item "$bak\memreduct.ini" "$env:APPDATA\Henry++\Mem Reduct\memreduct.ini" -Force
  $run = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
  if ($value) { Set-ItemProperty $run 'Mem Reduct' $value }
  else { Remove-ItemProperty $run 'Mem Reduct' -ErrorAction SilentlyContinue }
  python tests\live\installed.py start
}
```

Also:

- Remove temporary instrumentation before committing.
- The scripts use Python 3 (stdlib only) and Windows PowerShell 5. Run them from an elevated shell when the app is elevated.
- The probes need exactly one running copy, under any name (`memreduct.exe` or `memreduct-plusplus-*.exe`). With none or several they stop and list what they found. All copies share one mutex, so run `python tests\live\installed.py stop` before you start the copy you mean to test.

## Change to check

Run from the repo root. Script names below are in `tests\live\`.

| Change | Check |
|---|---|
| Tray/menu dispatch | `python tests\live\tray_menu_probe.py` then `python tests\live\tray_menu_select.py 165`, and confirm the clean; `StatisticLastReduct` in the ini must change. Control: `python tests\live\mr_ctl.py 103`. Posting 165 directly bypasses the popup and proves nothing. |
| Menu contents/order | `python tests\live\tray_menu_dump.py` |
| Cleaning/threading | `python tests\live\clean_probe.py 180 8` (standby/modified/working-set deltas); `python tests\live\ui_latency.py 25` (worst UI stall; measured: fork 7 ms vs 3.5.2 299 ms) |
| Smart standby / pagefile guard | Back up. `python tests\live\installed.py stop`, set the ini thresholds (`SmartStandbyEnable`, `SmartStandbyListMB`, `SmartStandbyFreeMB`, `PagefileGuardPercent`) so they trigger, then `python tests\live\installed.py start`: the app reads the ini at startup. Smart standby purge must not change `StatisticLastReduct`. Guard: `clean_probe.py 183`, skipped vs flushed. Afterwards `stop`, restore the ini byte-for-byte and `start`. |
| Update dialog | `python tests\live\update_probe.py` (the dialog must stay open) |
| Self-update | [`selfupdate_test.ps1`](#replacing-the-installed-exe); for `/D=` handling or showing a running original, `audit_fix_tests.ps1` |
| Update signature or hash checks | [Signed-update harness](#signed-update-harness) |
| `policy`, `text`, `options`, `memory`, `process`, `update` | [Property tests](#property-tests-testsunit) and [proofs](#proofs-testsproofs) |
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
| 2000 + n | Clean when above n percent, 1–99 |
| 3000 + n | Clean every n minutes, 1–1440 |

103 and 165, and so `ui_latency.py`, first ask for confirmation unless `IsShowReductConfirmation` is `false`. Nothing is cleaned, and no timing means anything, until you answer Yes. Ticking "Do not ask again" changes the ini.

## Live probes (`tests\live\`)

None of these replaces an exe or undoes what it changes.

| Script | Purpose | Changes |
|---|---|---|
| `installed.py path\|version\|list\|stop\|start` | Finds, stops and restarts the installed copy; `version` prints `APP_VERSION` from the source; the other scripts use it | `stop` and `start` only, see below |
| `mr_ctl.py <id>` | Posts a command to the main window; other probes import it | Whatever the command does; menu toggles write the ini |
| `clean_probe.py <id> [wait_s]` | Memory counters before and after a command | Cleans; updates `StatisticLastReduct` in the ini |
| `ui_latency.py [seconds]` | Clicks Clean and measures the worst UI stall | Cleans; updates the ini |
| `tray_menu_probe.py` | Opens the tray menu as Explorer does | Nothing by itself |
| `tray_menu_select.py <id>` | Picks a top-level item in the open menu by keyboard | Whatever the item does |
| `tray_menu_dump.py` | Prints the tray submenus (cleaning areas, limit, interval) with check states | Nothing |
| `update_probe.py` | Checks for updates and logs the app's windows for 10 s | Shows the window; leaves the dialog open |

```powershell
python tests\live\installed.py stop    # quit every copy, remembering the installed one if it was running
python tests\live\installed.py start   # start the remembered copy in the tray
```

`stop` sends Tray Exit (171) and ends any copy still there after 5 seconds. `start` does nothing if `stop` remembered nothing, so an app that was not running stays off. The memory is `tests\live\out\installed.txt`, kept until a start succeeds; the `.ps1` scripts in `tests\live\` also start a copy it still holds when they finish.

## Replacing the installed exe

> **Warning.** `deploy.ps1`, and `selfupdate_test.ps1` with `-InstallDir`, leave an exe replaced. All three scripts here stop the running app and start it again when they finish.

Run them from an elevated shell in the repo root.

**`deploy.ps1 [-Target <exe>]`** replaces the installed copy, or `-Target`, with `bin\64\memreduct.exe`. The target keeps its file name. It checks that both exist before it stops anything, saves the old exe as `tests\live\out\deploy-backup-<time>-<name>` and prints both paths, then stops the app, copies, compares hashes and starts the target in the tray. If something fails after the stop, it puts the old exe back and restarts the app if it was running.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tests\live\deploy.ps1
```

To go back after a successful deploy, with the two paths it printed:

```powershell
python tests\live\installed.py stop
Copy-Item '<backup>' '<target>' -Force
python tests\live\installed.py start
```

**`selfupdate_test.ps1 -NewExe <exe> [-InstallDir <dir>]`** runs `<exe> /u /S /D=<dir>` against a running copy in `<dir>`. Without `-InstallDir`, that is a fresh portable copy in `tests\live\out\selfupdate\`: `<exe>` plus a few marker bytes, so a replacement shows. It checks 7 points: old instance exited, hash, single instance, path, no `.old`, ini unchanged, autorun unchanged. The ini check is on your real ini; a copy from before the test is saved in `tests\live\out\`, and nothing is restored. It passes no `/H=`, so it covers the path used by callers before 3.5.3.2, not the hash re-check.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tests\live\selfupdate_test.ps1 -NewExe <exe>
```

With `-InstallDir <dir>` it updates the real copy there (the running exe in `<dir>`, else `memreduct.exe`) and leaves it replaced: [back up first](#safety).

**`audit_fix_tests.ps1`** checks that a malformed `/D=` changes nothing, and that starting the fork shows a running original 3.5.2. It runs only portable copies under `tests\live\out\audit\` and checks that your real ini did not change. It needs a build in `bin\64` and the 3.5.2 backup in `local\backup\` (this PC only). That 3.5.2 has the fork's portable mode is inferred from the strings in its exe (`portable`, `dat`, `ini`); the ini check would catch it writing your settings.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tests\live\audit_fix_tests.ps1
```

## Signed-update harness

`tests\signed-update\` tests the app's signature and hash checks against a local server. It needs Git Bash, the [build toolchain](BUILD.md) and the Python `cryptography` package, but not the release key. Working files go to its `out\` folder. Past results: `local/evidence/audit-3-signing/test3.md` (this PC only).

`build_variants.sh` makes two builds:

| Build | File | What it is |
|---|---|---|
| Served | `tests\signed-update\out\www\memreduct-plusplus-<version>-x64.exe` | The unmodified source, at the version in `src/app.h` |
| Test client | `tests\signed-update\out\app\memreduct.exe` | Version 3.5.3.0, so the served build is always newer. Portable (its own ini, not yours). Checks `http://127.0.0.1:8765/VERSION` and trusts only the throwaway key `out\test-key.pem` |

| Script | Purpose | Kills / replaces / changes |
|---|---|---|
| `build_variants.sh` (Git Bash) | Makes both builds, and the throwaway key if there is none | **Kills copies running from the repo** (never the installed one), overwrites `bin\64` and leaves the unmodified build there, edits `src/app.h` and restores it on every exit, removes served exes of other versions from `out\www` |
| `make_manifest.py <case>` | Writes `out\www\VERSION`, signed with `out\test-key.pem` | Nothing else |
| `slow_server.py` | Serves `out\www` on port 8765, sending the exe slowly like a real download | Nothing |
| `race.ps1 -Exe <test client>` | Starts the test client pinned to one CPU to race the download thread's exit | **Stops every running copy** with `installed.py stop`; restarts none |
| `poke.py <pid>` | Sends messages that make the update dialog re-read its page, and reports survival | Nothing |
| `dialog_test.py` | Cancel (during the download, with a silent server, during the check) and the language file (right, wrong and no hash), in the real dialog. Has its own server; needs only step 1 | Stops the running copy, starts the installed one again |
| `state.ps1` | Reports the test client's version, whether it equals the served exe, leftover `.old` and running instances | Nothing |

| Case | Manifest | Expected |
|---|---|---|
| `valid` | Signed | Update offered and installed |
| `crlf` | Signed, with CRLF line endings | Update offered and installed |
| `tampered` | Version raised after signing | "Update information could not be verified." |
| `unsigned` | No signature | "Update information could not be verified." |
| `lonecr` | A stray CR inserted after signing | "Update information could not be verified." |
| `badhash` | Signed, with a hash that does not match the served exe | Update offered, download rejected, nothing replaced |

To run a case, from the repo root in PowerShell:

1. Build: `& "$env:ProgramFiles\Git\bin\bash.exe" tests/signed-update/build_variants.sh` (in Git Bash: `bash tests/signed-update/build_variants.sh`). It stops at the first failure.
2. Write the manifest: `python tests\signed-update\make_manifest.py <case>`.
3. In a second shell: `python tests\signed-update\slow_server.py`.
4. `python tests\live\installed.py stop`. All copies share one mutex, so the test client would otherwise only bring up the running one, and the probes would drive that.
5. From an elevated shell, start the client and drive it, then answer the dialogs:

   ```powershell
   Start-Process tests\signed-update\out\app\memreduct.exe
   python tests\live\mr_ctl.py 164   # show the window
   python tests\live\mr_ctl.py 162   # check for updates
   ```

   For the race, replace `Start-Process` with `powershell -NoProfile -ExecutionPolicy Bypass -File tests\signed-update\race.ps1 -Exe tests\signed-update\out\app\memreduct.exe`. `powershell -NoProfile -ExecutionPolicy Bypass -File tests\signed-update\state.ps1` reports the result.
6. Quit the test client (tray menu, Exit), then `python tests\live\installed.py start`.

A successful install replaces `out\app\memreduct.exe` with the served build, which checks GitHub again. Rebuild before the next case.

## Updater suite (`tests\updater\`)

Each script runs on its own, in any order, from an elevated shell in the repo root. All but `regression.py` need a build in `bin\64` already.

```powershell
python tests\updater\regression.py
python tests\updater\remaining.py
python tests\updater\rollback_probe.py
python tests\updater\ui_verify.py
```

| Script | Purpose |
|---|---|
| `regression.py` | Builds and checks the version resource, runs `/u /S /D=` against copies in `out\` (folder with spaces, trailing slash, no running target, another instance running), then does everything `remaining.py` does |
| `remaining.py` | Locked and read-only targets, stale `.old`, `/u` without `/D=`, About, update dialog, tray Show/Hide |
| `rollback_probe.py` | Forces a copy failure and checks the original is restored |
| `ui_verify.py` | About text; the update dialog holds the offer unchanged for ten seconds |

`harness.py` holds the shared helpers; finding, stopping and restarting copies come from `tests\live\installed.py`.

**What a run touches.** It **stops every running copy**, the installed one included, and starts that one again at the end if it was running. Every test copy is portable: its `memreduct.ini` under `out\` is a copy of yours with the startup update check and automatic installs turned off, so your ini and the HKCU Run key are only read. `out\` therefore holds your settings; don't share it. The final `machine restoration` record checks that the ini, the Run values, the installed exe and the status of the app and routine repos are as they were when the run started; it reports a difference and writes nothing back. So leave both repos and your settings alone during a run. A run that is killed outright does not restart the installed copy; `python tests\live\installed.py start` does.

`installed.py` decides which copy is the installed one. It is restarted with `-minimized`, and saves its own settings (window position) when it is stopped, before the baseline is taken.

**Results.** A script exits nonzero when one of its checks fails or it stops on an error. `out\results.json` keeps the latest record of each check name, with the script that wrote it, so it can hold results of earlier runs.

**Versions and the update dialog.** The expected version is `APP_VERSION` in `src\app.h`. The dialog checks fetch the live `VERSION` file, so they need network access. They check that the answer stays on screen, whichever it is: a test copy has no `memreduct.lng`, so the language file is offered once the live record has a hash, and `No updates available.` is shown until then. `Yes` is never clicked, so no update is downloaded.

**Current state:** the expected version follows the source. Past results, from before these scripts were reworked: `local/evidence/audit-2-updater/test2.md` (this PC only).

## Untested

Tested only on Windows 11 Enterprise 25H2 (26200) with two pagefiles. Windows 10, many-pagefile machines and real taskbar mouse clicks are untested. The tray rules were measured with a taskbar replacement; that the tooltip is refreshed on hover in Explorer's own taskbar is not tested.
