# Architecture

## What the app does

Mem Reduct++ monitors memory in the tray and cleans it through NT native APIs: working sets, system file cache, standby and modified lists, registry cache, and memory combining.

The fork adds:

- a worker-thread clean, so the UI no longer freezes;
- commit charge, memory-list and per-pagefile rows;
- File → Pagefile report;
- a pagefile guard, "protect pagefile when the PC is off", ISLC-style smart standby purge, and working-set exclusions;
- updates from this fork, with a self-installing release exe.

## Modules

`src/` is one module per file. The header says what a caller needs to know; the `.c` file hides the rest.

| Module | What it hides |
| --- | --- |
| `main` | Start-up and the three roles: update, command-line clean, tray app |
| `policy` | **When** to clean and when to update the tray icon. Pure: no clock, settings or Windows calls |
| `clean` | **How** to clean: the worker thread, the Windows calls, the result |
| `areas` | The table of memory areas: ini bit, name, suffix, log name, order |
| `options` | The table of settings: ini key, default, allowed range |
| `memory` | One measurement of the PC's memory; reads only what the caller asks for |
| `pagefile` | Protecting the pagefile: the Windows settings for encrypting and wiping it, and the steps until only encryption is left |
| `process` | The process list, the exclusion list, the per-process trim |
| `tray` | Icon, tooltip, balloons, tray menu |
| `window` | Main window, list, timer, menu bar and all commands |
| `settings` | The settings pages, from tables of control and option |
| `report` | The pagefile report |
| `update` | Self-update: command line, check, file replacement with rollback |
| `shell` | Starting a program as the signed-in user |
| `text` | Filling values into translated texts |

To add a memory area, add a row in `areas.c`, a case in `_app_clean_area` and the menu ids. To add a setting, add a row in `options.c`, and one in `settings.c` or `window.c` to show it.

## Data flow

```text
wWinMain (main.c)
  -> _app_update_run()       "/u /S /D=<dir>": install this exe over <dir>, relaunch, exit
  -> _r_app_initialize()     routine: mutex "memreduct", config, -clean/-help (_app_parseargs)
  -> _r_app_createwindow()   IDD_MAIN dialog, _app_window_proc; routine wraps it (_r_app_maindlgproc)
  -> _r_wnd_message_callback()

timer (window.c)             1 s while the window is open, 5 s while it is hidden
  -> _app_memory_query()     only what is needed now
  -> _app_policy_getclean()  -> _app_clean_start()
  -> _app_tray_update()      -> _app_policy_gettrayupdate() -> Shell_NotifyIcon, only when needed
  -> list rows               only values that changed are drawn
```

- Only the timer can start an automatic clean. `_app_window_refresh` (colours, font, DPI, language) never does.
- **Tray updates are expensive for the taskbar, not for us.** Each one cost the taskbar about 20 million cycles where it was measured, so the icon is sent only when its number or colour changes. The tooltip is refreshed while the pointer is on the icon. Explorer reports that with a message; for a taskbar replacement (`Shell_TrayWnd` belongs to another process than the desktop) the app looks whether the pointer is on the taskbar.
- The list draws its own changed values (`_app_window_drawchanges`), because Windows draws every group heading again whenever it draws one row.
- `IDM_TRAY_EXIT` (171) is sent by the updater of a newer version. Never renumber it.
- Menu ids of "Clean when above" and "Clean every" are `IDX_TRAY_POPUP_1` / `_2` + the value itself.

## Cleaning

```text
_app_clean_start (window thread)  -> APP_CLEAN_JOB: areas, exclusions, guard percent
                                  -> worker thread: _app_clean_perform (Windows calls only)
                                  -> PostMessage(RM_CLEANDONE) -> _app_clean_finish: stats, balloon, log
```

- One job has one owner at a time. The worker reads and writes only its job: no window, settings, text or log.
- `is_busy` is claimed with `InterlockedCompareExchange` and released before the result is shown, so an open message box does not block the next clean. Without a window (command line), or when no thread can be started, the clean runs in place.
- `StatisticLastReduct` (ini) is the time of the last clean, written when it finishes. `CleanSmart` never writes it, or it would postpone the scheduled clean.
- A saved time later than now means the clock was set back; it counts as long ago.
- When cleaning does not get below the limit, the wait doubles from 30 seconds to 10 minutes.

## Updates and self-install

The updater is routine's `rapp.c`.

1. `_r_update_check` fetches `APP_UPDATE_URL`, which is this repo's `VERSION`.
2. It compares versions with `_r_str_versioncompare` (4 parts, so `3.5.3.1 < 3.5.3.2`).
3. It downloads the app entry to `<cache>\update-memreduct-*.exe`, checks it (see [Update authentication](#update-authentication)), and runs it elevated as `/u /S /H=<sha256> /D=<install dir>` (`/H=` since 3.5.3.2; `/D=` stays last).
4. `_app_update_run` then:
   - takes the last ` /D=` and requires an existing absolute folder short enough to add a file name; anything else shows an error and exits;
   - posts `IDM_TRAY_EXIT` to the copy whose image is in that dir (window prop = `APP_NAME` or `APP_STORAGE_NAME`), terminating it if it is still running after 15 s;
   - copies itself to `.new`, renames the installed exe to `.old` and `.new` to the exe, and rolls back on failure; if the rollback fails too it keeps `.old`, says where, and doesn't relaunch. A complete copy exists at every moment, which `tests/proofs/update.c` proves;
   - relaunches through the desktop shell (`IShellDispatch2::ShellExecute`), so the app runs as the signed-in user and re-elevates through its skip-UAC task. It falls back to a direct `ShellExecuteW`.

Activating a running instance also matches the `APP_STORAGE_NAME` title/prop (routine `_r_app_initialize`), so starting Mem Reduct++ while the original Mem Reduct runs shows that window.

## Update authentication

Implemented in routine, enabled by `APP_UPDATE_PUBKEY` in `app.h` (raw P-256 X||Y). Signing is in [RELEASING](RELEASING.md#signing).

- `VERSION` must end with `signature=<r||s hex>`, an ECDSA P-256/SHA-256 signature over the ASCII text before it (the CR of each CRLF removed). `_r_update_verifymanifest` rejects anything else: no signature, a lone CR, non-ASCII, text after the signature (other than its `;` and whitespace), or more than 64 KiB. Unsigned manifests (all before 3.5.3.2) are ignored.
- Each record is `name=version|url|sha256`; every file needs the hash. A `language` record without one (3.5.3.3 and older manifests) is not offered; an installer record without one is refused.
- `_r_update_verifyfile` hashes the download through a handle that denies write/delete/rename. `_r_update_install` holds that handle until the elevated process starts and passes the hash as `/H=`. A mismatch deletes the file and shows `STATUS_INVALID_IMAGE_HASH`.
- `_app_update_run` with `/H=` pins its own file the same way and re-checks it before closing the old copy, keeping the pin through the copy. Without `/H=` (callers before 3.5.3.2) it uses the old path; keep that working. A `/H=` that is not 64 hex digits is refused.
- `_r_crypt_getfilehash` returns a hash only after a clean end of file.
- Closing the update dialog calls `_r_update_cancel`, which sets `is_cancelled`; the threads see it after each piece of data and end by themselves. Never terminate them: that leaves the file, the connection and `lock` behind. `lock` counts the running threads, and no new check starts until it is 0. A server that sends nothing at all can hold it until the WinHTTP timeout.

## Platform and elevation

Windows 11 x64. Cleaning needs admin; the manifest is `asInvoker`, and elevation comes via UAC or the skip-UAC task.

## Key directories and files

- `src/`: the app.
  - One module per file, see [Modules](#modules).
  - `app.h` holds the identity and fork overrides: version (`APP_VERSION` + `APP_VERSION_RES`), names, fork URLs.
  - `compat.h` holds what the SDK and routine lack (memory-list structs, device flags).
  - Also `resource.h`, `resource.rc` and `res/manifest.xml`.
- `routine/src/`: the helper library, compiled into the exe. It provides `routine.c/.h` (strings, objects, memory, NT wrappers, listview/menu helpers), `rapp.c/.h` (app lifecycle, config and config paths, locale, autorun, updater `_r_update_*`), `rconfig.h` (feature switches, defaults) and `ntapi.h`. It holds only what this app uses ([ADR 0006](adr/0006-routine-holds-only-what-the-app-uses.md)).
- `bin/i18n/*.ini` + `bin/memreduct.lng`: localization (`.ini`: UTF-8, LF; `.lng`: UTF-16LE, CRLF). `.lng` is generated by Henry++'s `builder`, which is absent here. If a text must be corrected, make the same change in the `.ini` and the `.lng`. New strings fall back to the English in `resource.rc`.
- `README.md`: attribution header, fork-additions list, ini key table, download/update docs.
- `images/`: README screenshots.
- `tests/`: property tests, proofs, probe, deploy and end-to-end scripts ([TESTING](TESTING.md)).
- `local/evidence/` (ignored by git, this PC only): audit reports and pagefile experiments.

## Identity and attribution

Henry++ owns the original work. Keep the attribution, copyright (`APP_AUTHOR`, `APP_COPYRIGHT`) and the Henry++ donation links prominent. Fork problems go to `Hantu-Raya/memreduct` issues, never upstream.

Identity macros in `src/app.h`:

- `APP_NAME` "Mem Reduct++" is display only.
- `APP_STORAGE_NAME` "Mem Reduct" names the `%APPDATA%\Henry++\Mem Reduct` folder and the HKCU Run value. Don't change it, or users lose their settings and autorun.
- `APP_NAME_SHORT` "memreduct" names the mutex, the ini section, the skip-UAC task and the `VERSION` key.
- `APP_WEBSITE_URL`, `APP_UPDATE_URL` and `APP_VERSION_TYPE` are honoured by routine's `rapp.h`.
- `APP_COMMENT` and `APP_STORAGE_NAME` `#undef` routine's defaults because `resource.rc` includes `rconfig.h` before `app.h`.

## Routine API traps

Each has caused a real bug here.

- `_r_menu_popup (menu, hwnd, pt, is_sendmessage)` uses `TPM_RETURNCMD`. It only sends `WM_COMMAND` when the last argument is `TRUE`.
- `_r_listview_setitem` applies image, group and lParam only for subitem 0. `I_DEFAULT` (-8) means unchanged; lParam 0 is a real value.
- `_r_update_navigate (info, buttons, flags, icon, title, content, …)`: the icon comes before the title. Swapping them makes `TaskDialogIndirect` fail with 0x80070715 and the dialog closes itself.
- Update dialog pages (`_r_update_navigate`) live in `R_UPDATE_INFO.page_config`/`page_content` (two alternating slots), never on the stack. The task dialog re-reads a page's `TASKDIALOGCONFIG` after `TDM_NAVIGATE_PAGE` returns. Pages sent from the check/download threads crashed 3.5.3.1 once those threads had exited (dump: UI thread reading `dwFlags` from a freed stack). Copy any caller text into the slot.
- `_r_sys_setprocessprivilege (…, FALSE)` removes a privilege for good; use `RtlAdjustPrivilege` to switch one on and off.
- `_r_show_confirmmessage` returns TRUE without asking once its config key is FALSE.

## Code conventions

There is no linter or formatter. Match the surrounding style by hand.

- C (`/std:clatest`), not C++. Tabs, a space before `(` in calls and control statements, braces on their own lines, SAL-annotated multi-line parameter lists.
- Names: `_app_*` for app functions, `_r_*` for routine. `APP_*`/`PAPP_*` for app structs, `R_*`/`PR_*` for routine types. `IDM_*` menu, `IDC_*` controls, `IDS_*` strings, `RM_*` private messages.
- Errors: `NTSTATUS` + `NT_SUCCESS`. A failed cleaning call logs `_r_log (LOG_LEVEL_ERROR, NULL, L"NtSetSystemInformation", status, L"<op>")` and continues. Query helpers free their buffers and return status or NULL, and show no UI.
- Memory and strings:
  - `_r_mem_allocate` zero-fills and raises on failure, so it never returns NULL. Free with `_r_mem_free`.
  - `PR_STRING` from `_r_config_getstring_ex` and similar is reference-counted; release it with `_r_obj_dereference`.
  - `_r_locale_getstring` returns a borrowed `LPWSTR`; never free it.
  - `_r_str_*` capacities are in WCHARs (`RTL_NUMBER_OF`), while `R_STRING.length` and `UNICODE_STRING.Length` are in bytes.
- Settings: `_app_option_get/_set/_toggle` for numbers, colours and yes/no. Never read such a key with `_r_config_*` directly: routine remembers the default of the first call. Setters write the ini immediately. New ini keys belong in the README table.
- Translated texts with `%s` or `%u` go through `_app_text_format`, never through a `printf` function: anyone can edit a language file.
- UI text: add an `IDS_*` to `resource.h` and an English string to `resource.rc`, then call `_r_locale_getstring (IDS_*)`.
- NT definitions missing from the SDK or routine go in `src/compat.h`.

## Pagefile limits

- Never write into other processes' memory to "reclaim" pagefile space. Measured: only the owner freeing, writing or exiting releases slots, and remote page-state changes fail. Foreign writes race pending I/O and trip anti-cheat/EDR (`local/evidence/pagefile/codex_r1.md`, `codex_r2.md`).
- The pagefile report's per-process figure (private commit − private working set) is an upper bound, not pagefile contents.
