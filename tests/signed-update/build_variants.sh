#!/usr/bin/env bash
# Build the localhost test variant (version 3.5.3.0, update URL http://127.0.0.1:8765/VERSION) into
# out/app and out/www's served copy from the real 3.5.3.2 build. src/app.h is restored.
set -e
# cygpath turns the script's location into Windows-form paths for the Windows programs below
HERE=$(cygpath -m "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)")
ROOT=$(cygpath -m "$(cd "$HERE/../.." && pwd)")
ROOT_WIN=$(cygpath -w "$ROOT")
T=$HERE/out
mkdir -p "$T/app" "$T/www"
cd "$ROOT"
powershell -NoProfile -c "Get-Process memreduct -ea 0 | ? { \$_.Path -like '$ROOT_WIN\*' } | Stop-Process -Force"
sleep 2
cp src/app.h "$T/app.h.orig"
trap 'cp "$T/app.h.orig" src/app.h' EXIT
powershell -NoProfile -c "cmd /c .\build_portable.bat" 2>&1 | grep -iE "error|built"
cp bin/64/memreduct.exe "$T/www/memreduct-plusplus-3.5.3.2-x64.exe"
sed -i 's#L"3.5.3.2"#L"3.5.3.0"#; s#3,5,3,2#3,5,3,0#; s#^\#define APP_UPDATE_URL L".*"#\#define APP_UPDATE_URL L"http://127.0.0.1:8765/VERSION"#' src/app.h
powershell -NoProfile -c "cmd /c .\build_portable.bat" 2>&1 | grep -iE "error|built"
cp bin/64/memreduct.exe "$T/app/memreduct.exe"
cp "$T/app.h.orig" src/app.h
powershell -NoProfile -c "cmd /c .\build_portable.bat" 2>&1 | grep -iE "error|built"
echo "served: $(powershell -NoProfile -c "(Get-Item '$T/www/memreduct-plusplus-3.5.3.2-x64.exe').VersionInfo.FileVersion")  app: $(powershell -NoProfile -c "(Get-Item '$T/app/memreduct.exe').VersionInfo.FileVersion")"
