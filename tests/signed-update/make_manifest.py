"""Write out/www/VERSION for one signature test case.

usage: python make_manifest.py valid|tampered|unsigned|badhash|lonecr|crlf
signs with the throwaway key out/test-key.pem; run build_variants.sh first
"""
import hashlib, pathlib, sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parents[1]), str(HERE.parent / "live")]
import sign_version as sv
from installed import source_version

CASES = ("valid", "tampered", "unsigned", "badhash", "lonecr", "crlf")
if len(sys.argv) != 2 or sys.argv[1] not in CASES:
    sys.exit(__doc__)
case = sys.argv[1]

version = source_version()
WWW = HERE / "out" / "www"
NAME = f"memreduct-plusplus-{version}-x64.exe"
EXE = WWW / NAME
KEY_PATH = HERE / "out" / "test-key.pem"
for needed in (EXE, KEY_PATH):
    if not needed.is_file():
        sys.exit(f"{needed} is missing; run build_variants.sh first")
KEY = sv.load_key(KEY_PATH)

sha = hashlib.sha256(EXE.read_bytes()).hexdigest()
if case == "badhash":
    sha = "0" * 64  # signed, but does not match the served exe
body = f"memreduct={version}|http://127.0.0.1:8765/{NAME}|{sha};\n"
text = sv.sign(KEY, body)
if case == "tampered":
    parts = version.split(".")
    higher = ".".join(parts[:-1] + [str(int(parts[-1]) + 1)])
    text = text.replace(f"memreduct={version}|", f"memreduct={higher}|", 1)  # edited after signing
if case == "unsigned":
    text = body
if case == "lonecr":
    text = text.replace("memreduct=", "memre\rduct=", 1)  # signature still matches; app must reject
if case == "crlf":
    text = text.replace("\n", "\r\n")  # git checkout style; app must accept
(WWW / "VERSION").write_bytes(text.encode("ascii"))
print(case, "->", text.replace("\r", "\\r").replace("\n", "\\n")[:110], "...")
