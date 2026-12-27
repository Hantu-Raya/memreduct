"""Prove rules about the real source files with CBMC (https://github.com/diffblue/cbmc), for all inputs.

Usage: python tests/proofs/run.py <cbmc.exe>

Every function in *.c here that has no parameters and returns void is one proof. Each proof in BROKEN is
also run on source with a known bug: it must then find a counterexample, or the proof proves nothing.
"""
import concurrent.futures, pathlib, re, subprocess, sys, tempfile, time

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parents[1] / "src"
CBMC = sys.argv[1] if len(sys.argv) > 1 else "cbmc"

# proof, options. The number of loop rounds is checked to be enough (--unwinding-assertions).
PROOFS = {
    "limit_clean_always_comes": ("policy.c", []),
    "automatic_cleans_keep_distance": ("policy.c", []),
    "state_stays_in_range": ("policy.c", []),
    "percent_is_a_percent": ("policy.c", ["--unwind", "9"]),
    "mask_respects_freezes": ("policy.c", []),
    "tray_is_right": ("policy.c", []),
    "pagefile_list_is_read_safely": ("memory.c", ["--unwind", "5"]),
    "text_stays_in_buffer": ("memory.c", ["--unwind", "10"]),
    "top_list_stays_sorted": ("memory.c", ["--unwind", "14"]),
    "a_complete_copy_is_always_left": ("update.c", ["--unwind", "3"]),
    "the_next_update_repairs": ("update.c", ["--unwind", "3"]),
}
CHECKS = ["--winx64", "--bounds-check", "--pointer-check", "--pointer-overflow-check", "--signed-overflow-check",
          "--div-by-zero-check", "--unwinding-assertions", "--slice-formula"]

# proof, file, text now, text with a bug
BROKEN = [
    ("limit_clean_always_comes", "policy.c", "last < 0 || now < last || now - last >= seconds", "now - last >= seconds"),
    ("automatic_cleans_keep_distance", "policy.c", "input->used_percent >= input->limit_percent && _app_policy_iselapsed (input->now, input->last_clean, state->limit_wait)", "input->used_percent >= input->limit_percent"),
    ("percent_is_a_percent", "policy.c", "while (total > MAXULONG64 / 100)", "while (FALSE)"),
    ("tray_is_right", "policy.c", "if (state->is_valid && level == state->level)", "if (state->is_valid)"),
    ("pagefile_list_is_read_safely", "memory.c", "record->NextEntryOffset > length - offset)", "FALSE)"),
    ("pagefile_list_is_read_safely", "memory.c", "record->PageFileName.Length <= length - name_offset", "TRUE"),
    ("text_stays_in_buffer", "text.c", "while (*text && position + 1 < length)", "while (*text && position < length)"),
    ("top_list_stays_sorted", "report.c", "if (position < REPORT_TOP_COUNT)\n			top[position] = top[position - 1];", "top[position] = top[position - 1];"),
    ("tray_is_right", "policy.c", " && _app_policy_getlevel (percent, warning, danger) <= state->level)", ")"),
    ("the_next_update_repairs", "update.c", "	_app_update_delete (old_path);\n\n	return UpdateInstalled;", "	return UpdateInstalled;"),
    ("a_complete_copy_is_always_left", "update.c", "CopyFileW (source, new_path, FALSE)", "CopyFileW (source, target, FALSE)"),
]


def function(text, name):
    """One function of a source file, with its return type."""
    at = re.search(rf"^[^\n;]*\b{name} \(\n", text, re.M).start()
    return text[at:text.index("\n}\n", at) + 3]


def spell_out(text):
    """CBMC 6.11 gets the size of L"..." wrong on Windows, so every such text becomes an array."""
    arrays = []

    def array(match):
        value = match[1].encode().decode("unicode_escape")
        arrays.append("static const WCHAR text_%d[] = {%s};\n" % (len(arrays), ", ".join([str(ord(c)) for c in value] + ["0"])))
        return "text_%d" % (len(arrays) - 1)

    text = re.sub(r'L"((?:[^"\\]|\\.)*)"(?! TEXT)', array, text)
    head = re.match(r"(?:\s*(?://.*|#include.*)?\n)*", text).end()
    return text[:head] + "".join(arrays) + text[head:]


def prepare(folder, sources):
    """Files that contain Windows or window code cannot be read whole: take the proven functions out of them."""
    memory, report, update = sources["memory.c"], sources["report.c"], sources["update.c"]
    (folder / "memory_read.h").write_text('#include "%s"\n' % (SRC / "memory.h").as_posix() + function(memory, "_app_memory_setusage") + function(memory, "_app_memory_readpagefiles"))
    (folder / "report_insert.h").write_text(function(report, "_app_report_insert"))
    (folder / "update_replace.h").write_text('#include "%s"\n' % (SRC / "update.h").as_posix() + spell_out("".join(function(update, n) for n in ("_app_update_isexists", "_app_update_delete", "_app_update_replace"))))


def prove(name, broken=None):
    file, options = PROOFS[name]
    sources = {f.name: f.read_text(encoding="utf-8") for f in SRC.glob("*.c")}
    if broken:
        _, source, now, then = broken
        if sources[source].count(now) != 1:
            return "ERROR", f"text to break not found in {source}", 0
        sources[source] = sources[source].replace(now, then)
    with tempfile.TemporaryDirectory(prefix="proof-") as folder:
        folder = pathlib.Path(folder)
        prepare(folder, sources)
        harness = (HERE / file).read_text(encoding="utf-8")
        # the source under test, changed or not, and its headers next to it
        for source, text in sources.items():
            if f'"../../src/{source}"' in harness:
                (folder / f"tested_{source}").write_text(spell_out(text))
                harness = harness.replace(f'"../../src/{source}"', f'"tested_{source}"')
        harness = harness.replace("../../src/", SRC.as_posix() + "/")
        (folder / file).write_text(harness)
        command = [CBMC, str(folder / file), "--function", name, *CHECKS, *options, "-I", str(folder), "-I", str(HERE / "stub"), "-I", str(SRC)]
        start = time.time()
        try:
            result = subprocess.run(command, capture_output=True, text=True, errors="replace", timeout=1500)
        except subprocess.TimeoutExpired:
            return "TIMEOUT", "", time.time() - start
        output = result.stdout + result.stderr
        failed = re.findall(r"^\[.*?\] (?:line \d+ )?(.*): FAILURE$", output, re.M)
        if "VERIFICATION SUCCESSFUL" in output:
            checks = re.search(r"\*\* 0 of (\d+) failed", output)
            return "PROVEN", f"{checks[1]} checks" if checks else "", time.time() - start
        if "VERIFICATION FAILED" in output:
            return "REFUTED", "; ".join(failed[:3]), time.time() - start
        return "ERROR", "; ".join(l for l in output.splitlines() if "error" in l.lower())[-500:], time.time() - start


jobs = [(name, None) for name in PROOFS] + [(b[0], b) for b in BROKEN]
only = sys.argv[2] if len(sys.argv) > 2 else ""
jobs = [j for j in jobs if only in j[0]]
bad = 0
with concurrent.futures.ThreadPoolExecutor(3) as pool:
    futures = {pool.submit(prove, *j): j for j in jobs}
    for future in concurrent.futures.as_completed(futures):
        (name, broken), (status, detail, seconds) = futures[future], future.result()
        expected = "REFUTED" if broken else "PROVEN"
        bad += status != expected
        print(f"{'ok  ' if status == expected else 'FAIL'} {status:8} {name}{' with a bug put in' if broken else ''} ({detail}, {seconds:.0f} s)", flush=True)
print("all as expected" if not bad else f"{bad} not as expected")
sys.exit(1 if bad else 0)
