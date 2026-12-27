# Mem Reduct++: working here

Mem Reduct++ is an unofficial Windows 11 (24H2/25H2) fork of [Mem Reduct](https://github.com/henrypp/memreduct) by Henry++: a Win32 tray app in C that monitors memory and cleans it through NT native APIs. The original work is Henry++'s.

| Before you | Read |
| --- | --- |
| name something | [GLOSSARY](GLOSSARY.md) |
| change code, ini keys, UI text or the updater | [ARCHITECTURE](docs/ARCHITECTURE.md), [ADRs](docs/adr/) |
| set up a checkout or build | [BUILD](docs/BUILD.md) |
| test, or run anything in `tests/` | [TESTING](docs/TESTING.md) |
| sign, push, tag or release | [RELEASING](docs/RELEASING.md) |
| need the fork's history, audits or measurements | [fork context](local/fork-context.md) (this PC only) |

## Commands

From the repo root, in PowerShell.

```powershell
powershell -NoProfile -c "cmd /c .\build_portable.bat"   # build
python sign_version.py verify <key.pem>                  # check VERSION's signature
tests\unit\run.bat                                      # property tests, after every change to src/
bin\64\memreduct.exe                                     # run in the tray
bin\64\memreduct.exe -clean                              # clean the default areas and exit; -clean:full for all
omp -p --no-session --model openai-codex/gpt-6.1-sol --thinking medium --tools=read,grep,glob,find "<question>"   # second opinion
```

Consult the second model (gpt-6.1-sol, medium) with the `omp` line above. Without `--no-session` it resumes the caller's session.

## Rules that break the app

- `VERSION` on branch `fork/win11-pagefile` is live: a push publishes an update immediately. [RELEASING](docs/RELEASING.md#version-is-live)
- Never push to `origin`; it is Henry++'s upstream. [RELEASING](docs/RELEASING.md#remotes-and-permission)
- Push, tag and release only when the user asks. [RELEASING](docs/RELEASING.md#remotes-and-permission)
- Never commit a `.pem`. [RELEASING](docs/RELEASING.md#signing)
- Never run `git clean` with `-x` or `-X`: `-fdx` deletes `tools/`, `local/` and `.scratch/`, and `-ffdx` deletes `routine/` too. [BUILD](docs/BUILD.md#get-the-sources)
- Only the timer may start an automatic clean, and the clean worker touches only its job: no UI, config or text. [ARCHITECTURE](docs/ARCHITECTURE.md#cleaning)
- Pass `TRUE` as the last argument of `_r_menu_popup`, or no `WM_COMMAND` is sent. [ARCHITECTURE](docs/ARCHITECTURE.md#routine-api-traps)
- Update dialog pages never live on the stack. [ARCHITECTURE](docs/ARCHITECTURE.md#routine-api-traps)
- Keep `APP_STORAGE_NAME`, or users lose settings and autorun. [ARCHITECTURE](docs/ARCHITECTURE.md#identity-and-attribution)
- Keep the updater path without `/H=` working. [ARCHITECTURE](docs/ARCHITECTURE.md#update-authentication)
- Keep the Henry++ attribution. [ARCHITECTURE](docs/ARCHITECTURE.md#identity-and-attribution)
- Back up and restore the ini, autorun entry and installed exe around live tests. [TESTING](docs/TESTING.md#safety)
- Never write into another process's memory. [ARCHITECTURE](docs/ARCHITECTURE.md#pagefile-limits)

## Agent skills

### Issue tracker

Issues live as local markdown files under `.scratch/<feature>/`. Public bug reports arrive in GitHub Issues on `Hantu-Raya/memreduct`. See `docs/agents/issue-tracker.md`.

### Triage labels

The five default triage roles, each label equal to its role name. See `docs/agents/triage-labels.md`.

### Domain docs

Single-context: `GLOSSARY.md` and `docs/adr/` at the repo root. See `docs/agents/domain.md`.
