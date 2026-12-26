"""Write out/www/VERSION for one signature test case.

usage: python make_manifest.py valid|tampered|unsigned|badhash|lonecr|crlf
needs MEMREDUCT_SIGNING_KEY = path of the update signing private key
"""
import hashlib, os, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2]))
import sign_version as sv

WWW = pathlib.Path(__file__).resolve().parent / "out" / "www"
WWW.mkdir(parents=True, exist_ok=True)
EXE = WWW / "memreduct-plusplus-3.5.3.2-x64.exe"
KEY_PATH = os.environ.get("MEMREDUCT_SIGNING_KEY")
if not KEY_PATH:
    sys.exit("MEMREDUCT_SIGNING_KEY is not set; set it to the path of the update signing private key (.pem)")
KEY = sv.load_key(KEY_PATH)
URL = "http://127.0.0.1:8765/memreduct-plusplus-3.5.3.2-x64.exe"

case = sys.argv[1]
sha = hashlib.sha256(EXE.read_bytes()).hexdigest()
if case == "badhash":
    sha = "0" * 64  # signed, but does not match the served exe
body = f"memreduct=3.5.3.2|{URL}|{sha};\n"
text = sv.sign(KEY, body)
if case == "tampered":
    text = text.replace("3.5.3.2|", "3.5.3.9|", 1)  # edited after signing
if case == "unsigned":
    text = body
if case == "lonecr":
    text = text.replace("memreduct=", "memre\rduct=", 1)  # signature still matches; app must reject
if case == "crlf":
    text = text.replace("\n", "\r\n")  # git checkout style; app must accept
(WWW / "VERSION").write_bytes(text.encode("ascii"))
print(case, "->", text.replace("\n", "\\n")[:110], "...")
