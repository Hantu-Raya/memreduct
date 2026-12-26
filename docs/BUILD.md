# Build

Fork builds are x64 only. The toolchain is a portable MSVC inside the repo: don't install Visual Studio or anything else globally. The steps below assume Git and Python 3 are already there.

## Get the sources

The app needs the fork's `routine` library on branch `fork/win11-pagefile`, cloned inside the repo as `routine/`. `-o fork` keeps the remote names this repo's docs use.

```powershell
git clone -o fork -b fork/win11-pagefile https://github.com/Hantu-Raya/memreduct.git
cd memreduct
git clone -o fork -b fork/win11-pagefile https://github.com/Hantu-Raya/routine.git routine
```

- `fork` is `github.com/Hantu-Raya/{memreduct,routine}`; its default branch is `fork/win11-pagefile`.
- `origin`, where configured, is Henry++'s upstream ([never push there](RELEASING.md#remotes-and-permission)).
- `.gitmodules` still names upstream `routine` and `builder` as sibling folders. Use the clone above instead.

`routine/`, `tools/`, `local/` and `.scratch/` are ignored by this repo. **Never run `git clean` with `-x` or `-X`**: both make it delete ignored files.

- `git clean -fdx` (or `-fdX`) deletes `tools/`, `local/` and `.scratch/`: the toolchain, tickets, evidence and backups.
- A second `-f` (`-ffdx`, `-ffdX`) also deletes the `routine/` clone, with anything unpushed in it. A single `-f` skips it because it is a nested Git repository.
- Without `-d` those folders stay, but ignored files elsewhere (for example a `*.log` or `*.pem` at the root) are still deleted.

## Get the toolchain

`tools/` is not in git. On a fresh clone, create it and download [mmozeiko's `portable-msvc.py`](https://gist.github.com/mmozeiko/7f3162ec2988e81e56d5c4e22cde9977) into it. The script writes `msvc\` and `downloads\` into the current directory, so run it from `tools\`:

```powershell
mkdir tools
Invoke-WebRequest https://gist.githubusercontent.com/mmozeiko/7f3162ec2988e81e56d5c4e22cde9977/raw/portable-msvc.py -OutFile tools\portable-msvc.py
cd tools
python portable-msvc.py --msvc-version 14.51 --sdk-version 28000
cd ..
```

This PC has MSVC 14.51 and Windows SDK 10.0.28000. Other options:

| Option | Effect |
| --- | --- |
| `--show-versions` | list available MSVC and SDK versions, then exit |
| `--accept-license` | accept the Visual Studio license without being asked |
| `--vs 2019\|2022\|2026\|latest` | release channel (default `latest`) |
| `--insiders` | use the insiders channel |
| `--preview` | allow preview MSVC versions |
| `--host`, `--target` | architectures (both default `x64`) |

Without the two version options it takes the newest of each.

## Build

From the repo root:

```powershell
powershell -NoProfile -c "cmd /c .\build_portable.bat"   # -> bin\64\memreduct.exe (+ .pdb)
```

- The script looks for the toolchain in `tools\msvc`, then `..\tools\msvc` (or takes a path as its argument), and for routine in `routine\src`, then `..\routine\src`.
- It defines `APP_HAVE_AUTORUN`, `APP_HAVE_SKIPUAC`, `APP_HAVE_TRAY` and `APP_HAVE_UPDATES`.
- Stop any `memreduct.exe` running from `bin\64` before building, or linking fails with `LNK1104`.
- `[WARNING!] Undefined: …` and `Config already defined: …` lines are `#pragma message` output and are expected. Real warnings fail the build (`/W3 /WX`).

## What does not work here

- `build.bat` and `build_locale.bat` need Henry++'s `..\builder`; `build_vc.bat` needs Visual Studio 2026. None works in this setup.
- `memreduct.vcxproj` is not the working build. It expects routine at `..\routine\src` (a sibling, not `routine/`) and toolset v145. Keep its `APP_HAVE_*` defines in step with `build_portable.bat`.

Next: [TESTING](TESTING.md).
