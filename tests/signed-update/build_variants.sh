#!/usr/bin/env bash
# Build the two variants for the signed-update tests:
#   out/www/memreduct-plusplus-<version>-x64.exe  served: the unmodified source at its current version
#   out/app/memreduct.exe                         test client: version $CLIENT_VERSION, portable,
#                                                 update URL http://127.0.0.1:8765/VERSION, trusts out/test-key.pem
# src/app.h is restored on every exit, and bin/64 is left with the unmodified build.
set -euo pipefail

CLIENT_VERSION=3.5.3.0 # lower than every later release, so the served build is always an update
die() { echo "build_variants: $*" >&2; exit 1; }

# cygpath turns the script's location into Windows-form paths for the Windows programs below
HERE=$(cygpath -m "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)")
ROOT=$(cygpath -m "$(cd "$HERE/../.." && pwd)")
T=$HERE/out
KEY=$T/test-key.pem
INSTALLED=$ROOT/tests/live/installed.py
mkdir -p "$T/app" "$T/www"
cd "$ROOT"

VERSION=$(python "$INSTALLED" version | tr -d '\r')
SERVED=memreduct-plusplus-$VERSION-x64.exe
[[ $VERSION != "$CLIENT_VERSION" && $(printf '%s\n' "$CLIENT_VERSION" "$VERSION" | sort -V | head -n 1) == "$CLIENT_VERSION" ]] ||
	die "src/app.h says $VERSION, which is not above the test client's $CLIENT_VERSION (left patched by a killed run?)"
! grep -q '127\.0\.0\.1' src/app.h ||
	die "src/app.h points at the test server (left patched by a killed run?). Restore it first; $T/app.h.orig may hold the original"

# a throwaway key, so the release key is never needed
[[ -f $KEY ]] || python "$ROOT/sign_version.py" genkey "$KEY" >/dev/null

# stop only the copies running from this repo; they lock the files that are rebuilt
REPO_WIN=$(cygpath -w "$ROOT") powershell -NoProfile -c '
	Get-Process memreduct -ErrorAction SilentlyContinue |
		Where-Object { $_.Path -and $_.Path.StartsWith($env:REPO_WIN.TrimEnd("\") + "\", [StringComparison]::OrdinalIgnoreCase) } |
		ForEach-Object { Stop-Process -InputObject $_ -Force -ErrorAction Stop; $_.WaitForExit(5000) | Out-Null }
	exit 0'

cp src/app.h "$T/app.h.orig"
bin_has_client=0
restore() {
	local status=0
	if ! { cp "$T/app.h.orig" src/app.h && cmp -s "$T/app.h.orig" src/app.h; }; then
		echo "build_variants: src/app.h NOT restored, copy $T/app.h.orig over it" >&2
		status=1
	fi
	if ((bin_has_client)); then
		if cp "$T/www/$SERVED" bin/64/memreduct.exe && cp "$T/served.pdb" bin/64/memreduct.pdb; then
			bin_has_client=0
		else
			echo "build_variants: bin/64 still holds the test client, rebuild it" >&2
			status=1
		fi
	fi
	return "$status"
}
trap 'trap "" INT TERM HUP; restore' EXIT # a second Ctrl+C must not cut the restore short
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM

build() { # $1 = what is being built
	if ! powershell -NoProfile -c 'cmd /c .\build_portable.bat; exit $LASTEXITCODE' >"$T/build.log" 2>&1; then
		cat "$T/build.log" >&2
		die "build failed: $1"
	fi
	echo "built $1"
}

build "served $VERSION"
for old in "$T/www"/memreduct-plusplus-*-x64.exe; do
	[[ ! -f $old || ${old##*/} == "$SERVED" ]] || rm "$old"
done
cp bin/64/memreduct.exe "$T/www/$SERVED"
cp bin/64/memreduct.pdb "$T/served.pdb"

# patch src/app.h for the test client; every replacement must take effect
python - src/app.h "$CLIENT_VERSION" "$KEY" "$ROOT" <<'PY'
import pathlib, re, sys
header, version, key, root = sys.argv[1:]
sys.path.insert(0, root)
import sign_version as sv

path = pathlib.Path(header)
text = path.read_bytes().decode("utf-8")
eol = "\r\n" if "\r\n" in text else "\n"
for name, pattern, new in (
    ("APP_VERSION", r'^#define APP_VERSION L"[^"\r\n]*"', f'#define APP_VERSION L"{version}"'),
    ("APP_VERSION_RES", r"^#define APP_VERSION_RES [0-9, ]*[0-9]", "#define APP_VERSION_RES " + version.replace(".", ",")),
    ("APP_UPDATE_URL", r'^#define APP_UPDATE_URL L"[^"\r\n]*"', '#define APP_UPDATE_URL L"http://127.0.0.1:8765/VERSION"'),
    # the whole multi-line macro, up to its closing brace
    ("APP_UPDATE_PUBKEY", r"^#define APP_UPDATE_PUBKEY\s*\{[^{}]*\}", sv.c_pubkey(sv.load_key(key)).replace("\n", eol)),
):
    text, count = re.subn(pattern, lambda _: new, text, flags=re.M)
    if count != 1:
        sys.exit(f"build_variants: could not replace {name} in {header} ({count} matches)")
path.write_bytes(text.encode("utf-8"))
PY

bin_has_client=1
build "test client $CLIENT_VERSION"
rm -f "$T/app/memreduct.exe.old"
cp bin/64/memreduct.exe "$T/app/memreduct.exe"
restore
python - "$T/app" "$ROOT/tests/live" <<'PY'
import sys
sys.path.insert(0, sys.argv[2])
from installed import portable_ini
portable_ini(sys.argv[1])
PY

file_version() {
	EXE=$(cygpath -w "$1") powershell -NoProfile -c '(Get-Item -LiteralPath $env:EXE).VersionInfo.FileVersion' | tr -d '\r'
}
served_version=$(file_version "$T/www/$SERVED")
client_version=$(file_version "$T/app/memreduct.exe")
echo "served: $served_version  client: $client_version"
[[ $served_version == "$VERSION" && $client_version == "$CLIENT_VERSION" ]] ||
	die "expected served $VERSION and client $CLIENT_VERSION"
