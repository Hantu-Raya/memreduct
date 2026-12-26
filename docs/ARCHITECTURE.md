# Architecture

## What the app does

Mem Reduct++ monitors memory in the tray and cleans it through NT native APIs: working sets, system file cache, standby and modified lists, registry cache, and memory combining.

The fork adds:

- a worker-thread clean, so the UI no longer freezes;
- commit charge, memory-list and per-pagefile rows;
- File → Pagefile report;
- a pagefile guard, "wipe pagefile at shutdown", ISLC-style smart standby purge, and working-set exclusions;
- updates from this fork, with a self-installing release exe.

## Data flow

```text
wWinMain (src/main.c)
  -> _app_selfupdate()       "/u /S /D=<dir>": install this exe over <dir>, relaunch, exit
  -> _r_app_initialize()     routine: mutex "memreduct", config, -clean/-help args (_app_parseargs)
  -> _r_app_createwindow()   IDD_MAIN dialog, DlgProc; routine wraps it (_r_app_maindlgproc)
  -> _r_wnd_message_callback()

DlgProc
  WM_INITDIALOG   privileges, SetTimer(UID, 1000 ms) -> _app_timercallback
  timer           _app_getmemoryinfo/_ex -> auto clean / smart standby -> tray icon -> listview rows
  WM_COMMAND      menus, Clean button, tray menu (via _r_menu_popup(..., TRUE)), IDM_CLEAN_* per cleaning area
  RM_TRAYICON     WM_APP+11; click actions TrayActionDc/TrayActionMc; WM_CONTEXTMENU builds the tray menu
  RM_CLEANDONE    WM_APP+0x100; worker hands its context back to the UI thread
```

## Cleaning

```text
_app_memoryclean (UI)  -> APP_CLEAN_CONTEXT snapshot (mask, flags, exclusions, guard %)
                       -> CreateThread(_app_memoryclean_thread) -> _app_memoryclean_perform (native calls only)
                       -> PostMessage(RM_CLEANDONE) -> _app_memoryclean_finish (UI: stats, popup, log, free)
```

- `config.is_cleaning` is a `volatile LONG`. `InterlockedCompareExchange` is the real claim; a plain read is only an early-out. With no HWND (command-line clean) or a failed `CreateThread`, the clean runs perform + finish inline.
- The worker must not touch UI or config. Settings are captured into the context first. The only exception is the guard note's `_r_locale_getstring`.
- `StatisticLastReduct` (ini) drives interval/usage auto-clean. Non-smart cleans write it at start and finish. `SOURCE_SMART` never writes it.
- `IDM_CLEAN_*` dropdown items use `SOURCE_CMDLINE` on purpose: no confirmation, and command-line style result reporting.

## Updates and self-install

The updater is routine's `rapp.c`.

1. `_r_update_check` fetches `APP_UPDATE_URL`, which is this repo's `VERSION`.
2. It compares versions with `_r_str_versioncompare` (4 parts, so `3.5.3.1 < 3.5.3.2`).
3. It downloads the app entry to `<cache>\update-memreduct-*.exe`, checks it (see [Update authentication](#update-authentication)), and runs it elevated as `/u /S /H=<sha256> /D=<install dir>` (`/H=` since 3.5.3.2; `/D=` stays last).
4. `_app_selfupdate` then:
   - takes the last ` /D=` and requires an existing absolute folder short enough for `<dir>\memreduct.exe.old`; anything else is a no-op that still exits;
   - posts `IDM_TRAY_EXIT` to the copy whose image is in that dir (window prop = `APP_NAME` or `APP_STORAGE_NAME`), terminating it if it is still running after 15 s;
   - renames the installed exe to `.old`, copies itself in, and rolls back on failure; if the rollback fails too it keeps `.old`, says where, and doesn't relaunch;
   - relaunches through the desktop shell (`IShellDispatch2::ShellExecute`), so the app runs as the signed-in user and re-elevates through its skip-UAC task. It falls back to a direct `ShellExecuteW`.

Activating a running instance also matches the `APP_STORAGE_NAME` title/prop (routine `_r_app_initialize`), so starting Mem Reduct++ while the original Mem Reduct runs shows that window.

## Update authentication

Implemented in routine, enabled by `APP_UPDATE_PUBKEY` in `app.h` (raw P-256 X||Y). Signing is in [RELEASING](RELEASING.md#signing).

- `VERSION` must end with `signature=<r||s hex>`, an ECDSA P-256/SHA-256 signature over the ASCII text before it (the CR of each CRLF removed). `_r_update_verifymanifest` rejects anything else: no signature, a lone CR, non-ASCII, text after the signature (other than its `;` and whitespace), or more than 64 KiB. Unsigned manifests (all before 3.5.3.2) are ignored.
- Each record is `name=version|url|sha256`; only data files may omit the hash (the `language` record does). Installer records without a hash are refused.
- `_r_update_verifyfile` hashes the download through a handle that denies write/delete/rename. `_r_update_install` holds that handle until the elevated process starts and passes the hash as `/H=`. A mismatch deletes the file and shows `STATUS_INVALID_IMAGE_HASH`.
- `_app_selfupdate` with `/H=` pins its own file the same way and re-checks it before closing the old copy, keeping the pin through the copy. Without `/H=` (callers before 3.5.3.2) it uses the old path; keep that working.
- `_r_crypt_getfilehash` returns a hash only after a clean end of file.

## Platform and elevation

Windows 11 x64. Cleaning needs admin; the manifest is `asInvoker`, and elevation comes via UAC or the skip-UAC task.

## Key directories and files

- `src/`: the app.
  - `main.c` holds everything (UI, timer, cleaning, memory queries, report, self-update): `wWinMain`, `_app_selfupdate`, `DlgProc`, `_app_timercallback`, `_app_memoryclean*`, `_app_getmemoryinfo_ex`, `_app_showpagefilereport`.
  - `main.h` holds masks, row/group indices and contexts.
  - `app.h` holds the identity and fork overrides: version (`APP_VERSION` + `APP_VERSION_RES`), names, fork URLs.
  - `compat.h` holds SDK/routine gaps (mount manager, memory-list structs).
  - Also `resource.h`, `resource.rc` and `res/manifest.xml`.
- `routine/src/`: the helper library, compiled into the exe. It provides `routine.c/.h` (strings, objects, memory, NT wrappers, listview/menu helpers), `rapp.c/.h` (app lifecycle, config and config paths, locale, autorun, updater `_r_update_*`), `rconfig.h` (feature switches, defaults) and `ntapi.h`.
- `bin/i18n/*.ini` + `bin/memreduct.lng`: localization (UTF-16LE, CRLF). `.lng` is generated by Henry++'s `builder`, which is absent here, so don't hand-edit it. New strings fall back to the English in `resource.rc`.
- `README.md`: attribution header, fork-additions list, ini key table, download/update docs.
- `images/`: README screenshots.
- `tests/`: probe, deploy and end-to-end scripts ([TESTING](TESTING.md)).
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
- `_r_listview_setitem` applies image, group and lParam only for subitem 0. `I_DEFAULT` (-8) means unchanged; lParam 0 is a real value. Row colours read the subitem-0 lParam (see `_app_setrow`).
- `_r_update_navigate (info, buttons, flags, icon, title, content, …)`: the icon comes before the title. Swapping them makes `TaskDialogIndirect` fail with 0x80070715 and the dialog closes itself.
- Update dialog pages (`_r_update_navigate`) live in `R_UPDATE_INFO.page_config`/`page_content` (two alternating slots), never on the stack. The task dialog re-reads a page's `TASKDIALOGCONFIG` after `TDM_NAVIGATE_PAGE` returns. Pages sent from the check/download threads crashed 3.5.3.1 once those threads had exited (dump: UI thread reading `dwFlags` from a freed stack). Copy any caller text into the slot.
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
- Config: `_r_config_get*_ex (key, default, NULL)` / `_r_config_set*_ex (key, value, NULL)`, in section `[memreduct]`. Setters write the ini immediately. New ini keys belong in the README table.
- UI text: add an `IDS_*` to `resource.h` and an English string to `resource.rc`, then call `_r_locale_getstring (IDS_*)`.
- NT definitions missing from the SDK or routine go in `src/compat.h`.

## Pagefile limits

- Never write into other processes' memory to "reclaim" pagefile space. Measured: only the owner freeing, writing or exiting releases slots, and remote page-state changes fail. Foreign writes race pending I/O and trip anti-cheat/EDR (`local/evidence/pagefile/codex_r1.md`, `codex_r2.md`).
- The pagefile report's per-process figure (private commit − private working set) is an upper bound, not pagefile contents.
