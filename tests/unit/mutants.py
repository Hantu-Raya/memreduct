"""Do the unit tests really catch the bugs they are named after?

Puts one past bug back at a time, in a copy of the repository, and runs the tests. Every bug must make
its rule fail. Usage: python tests/unit/mutants.py [msvc folder] [bug]
"""
import concurrent.futures, pathlib, re, shutil, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
MSVC = sys.argv[1] if len(sys.argv) > 1 else str(ROOT / "tools" / "msvc")
ONLY = sys.argv[2] if len(sys.argv) > 2 else ""

# bug, file, text now, text with the bug
MUTANTS = [
    ("F02", "src/policy.c", "if (percent >= danger)", "if (percent > danger)"),
    ("F03", "src/clean.c", "if (result.source != CleanSmart)", "if (TRUE)"),
    ("F04", "src/clean.c", "_app_memory_query (&memory, MEMORY_PAGEFILES);", "_app_memory_query (&memory, 0);"),
    ("F05", "src/tray.c", "for (ULONG value = 1; value <= max_value && count < TRAY_MENU_VALUES; value++)", "for (ULONG value = max_value; value && count < TRAY_MENU_VALUES; value--)"),
    ("F06", "src/tray.c", "(value + 2 >= current && value <= current + 2)", "(value >= 5 && value + 2 >= current && value <= current + 2)"),
    ("F07", "src/memory.c", "#define MEMORY_BUFFER_MAX 0x100000UL", "#define MEMORY_BUFFER_MAX 0x2000UL"),
    ("F08", "src/report.c", "top[position - 1].bytes < consumer->bytes", "top[position - 1].bytes > consumer->bytes"),
    ("F10", "src/update.c", "length + UPDATE_NAME_LENGTH > RTL_NUMBER_OF (request->directory)", "length >= RTL_NUMBER_OF (request->directory)"),
    ("F11", "src/update.c", "if (!CopyFileW (source, new_path, FALSE))", "if (!CopyFileW (source, target, FALSE))"),
    ("F14", "src/update.c", "	if (ptr > directory)", "	if (FALSE)"),
    ("F15", "src/update.c", "if (length != UPDATE_HASH_LENGTH || ptr[length] != L' ')", "if (FALSE)"),
    ("F15", "routine/src/rapp.c", "status = BCryptVerifySignature (hkey, NULL, (PUCHAR)hash->buffer, (ULONG)hash->length, signature, sizeof (signature), 0);", "status = STATUS_SUCCESS;"),
    ("F17", "src/update.c", "hfile = CreateFileW (path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);", "hfile = CreateFileW (path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);"),
    ("F18", "routine/src/rapp.c", "	if (position != length)\n		return STATUS_INVALID_SIGNATURE;\n\n	// signed bytes", "	// signed bytes"),
    ("F19", "routine/src/routine.c", "		if (status == STATUS_END_OF_FILE || (NT_SUCCESS (status) && readed == 0))", "		if (!NT_SUCCESS (status) || readed == 0)"),
    ("F20", "routine/src/routine.c", "		*out_buffer = NULL;\n\n		if (hfile_new)\n			NtClose (hfile_new);\n\n		return status;", "		*out_buffer = NULL;\n\n		return status;"),
    ("F24", "src/memory.c", "usage->percent = total ? min ((DOUBLE)usage->used_bytes * 100.0 / (DOUBLE)total, 100.0) : 0.0;", "usage->percent = (DOUBLE)usage->used_bytes / (DOUBLE)total * 100.0;"),
    ("F25", "src/clean.c", "		hthread = CreateThread (NULL, 0, &_app_clean_thread, job, 0, NULL);", "		hthread = NULL;"),
    ("F26", "src/clean.c", "FILE_REMOVABLE_MEDIA | FILE_READ_ONLY_DEVICE | FILE_FLOPPY_DISKETTE | FILE_REMOTE_DEVICE", "FILE_READ_ONLY_DEVICE | FILE_FLOPPY_DISKETTE"),
    ("N01", "src/policy.c", "last < 0 || now < last || now - last >= seconds", "now - last >= seconds"),
    ("N02", "src/policy.c", "state->limit_wait = min (state->limit_wait * 2, POLICY_WAIT_MAX);", "state->limit_wait = POLICY_WAIT_MIN;"),
    ("N05", "src/clean.c", "if (!is_shown || !_app_clean_isdesktopvisible ())", "if (!_app_clean_isdesktopvisible ())"),
    ("N06", "src/clean.c", "if (_r_str_getlength (buffer) + _r_str_getlength (name) + 10 > length)", "if (FALSE)"),
    ("N08", "src/process.c", "if (length + 4 == image_length && ", "if (FALSE && "),
    ("N09", "src/clean.c", "if ((job->mask & REDUCT_STANDBYLIST) && before", "if (FALSE && before"),
    ("N11", "src/text.c", "while (used < count)", "while (FALSE)"),
    ("N11", "bin/memreduct.lng", "\u062a\u062d\u0631\u064a\u0631 %s.", "\u062a\u062d\u0631\u064a\u0631\u066a s."),
    ("N14", "src/options.c", "			return options[option].default_value;\n\n		// anything", "			break;\n\n		// anything"),
    ("N15", "src/policy.c", "if (input->auto_mask)", "if (TRUE)"),
    ("N16", "src/update.c", "if (length < 2 ||", "if (length < 3 ||"),
    ("F04", "src/clean.c", "!memory.is_pagefile_valid || ", ""),
    ("N14", "src/options.c", "		return (ULONG)value & REDUCT_MASK_ALL;", "		value = value;"),
    ("F02", "src/policy.c", " && _app_policy_getlevel (percent, warning, danger) <= state->level)", ")"),
    ("F11", "src/update.c", "	SetFileAttributesW (path, FILE_ATTRIBUTE_NORMAL);\n	DeleteFileW (path);", "	SetFileAttributesW (path, FILE_ATTRIBUTE_NORMAL);\n	if (!DeleteFileW (path)) MoveFileExW (path, NULL, 4);"),
    ("N21", "routine/src/rapp.c", "_r_obj_movereference (&hash_string, _r_format_string (L\"%s\\\\%03d\", app_global.locale.resource_name->buffer, uid));", "hash_string = _r_format_string (L\"%s\\\\%03d\", app_global.locale.resource_name->buffer, uid);"),
    ("N22", "routine/src/rapp.c", "	if (!update_component->hash)\n		return STATUS_INVALID_IMAGE_HASH;", "	if (!update_component->hash)\n		return (update_component->flags & PR_UPDATE_FLAG_INSTALLER) ? STATUS_INVALID_IMAGE_HASH : STATUS_SUCCESS;"),
    ("N23", "routine/src/rapp.c", "	if (update_info->is_cancelled)\n		return FALSE;\n", ""),
    ("N23", "routine/src/rapp.c", "	if (update_info->is_cancelled)\n		return STATUS_CANCELLED;\n", ""),
    ("N23", "routine/src/rapp.c", "		NtResumeThread (update_info->hthread, NULL);\n		NtClose (update_info->hthread);\n\n		update_info->hthread = NULL;\n	}\n}", "		NtTerminateThread (update_info->hthread, STATUS_CANCELLED);\n		NtClose (update_info->hthread);\n\n		update_info->hthread = NULL;\n	}\n}"),
    ("N24", "src/pagefile.c", "	if (shutdown == (is_second ? -before : before))\n		return;\n\n", ""),
    ("N24", "src/pagefile.c", "if (_app_pagefile_getboot () < shutdown)", "if (FALSE)"),
    ("N24", "src/pagefile.c", "		_r_config_setlong64 (PAGEFILE_SWITCH, is_second ? -shutdown : shutdown); // fast startup: wait for the next one\n", ""),
    ("N24", "src/pagefile.c", "	if (!is_second)\n", "	if (FALSE)\n"),
    ("N24", "src/pagefile.c", "	if (!_app_pagefile_get (PAGEFILE_ENCRYPT_KEY, PAGEFILE_ENCRYPT) || !_app_pagefile_get (PAGEFILE_WIPE_KEY, PAGEFILE_WIPE))", "	if (FALSE)"),
    ("N24", "src/pagefile.c", " || _app_pagefile_get (PAGEFILE_WIPE_KEY, PAGEFILE_WIPE));", ");"),
    ("N24", "src/pagefile.c", "		if (status == ERROR_SUCCESS)\n			status = _app_pagefile_set (PAGEFILE_WIPE_KEY, PAGEFILE_WIPE, FALSE);\n\n", ""),
]


def run(number, mutant):
    bug, name, now, then = mutant
    with tempfile.TemporaryDirectory(prefix="mutant-", ignore_cleanup_errors=True) as folder:
        tree = pathlib.Path(folder)
        for part in ("src", "tests/unit", "routine/src"):
            source = ROOT / part if (ROOT / part).exists() else ROOT.parent / part
            shutil.copytree(source, tree / part)
        shutil.copy2(ROOT / "VERSION", tree)
        (tree / "bin").mkdir()
        shutil.copy2(ROOT / "bin/memreduct.lng", tree / "bin")
        path = tree / name
        encoding = "utf-16" if name.endswith(".lng") else "utf-8"
        text = path.read_bytes().decode(encoding)
        newline = "\r\n" if "\r\n" in text else "\n"
        now, then = now.replace("\n", newline), then.replace("\n", newline)
        if text.count(now) != 1:
            return number, bug, f"TEXT FOUND {text.count(now)} TIMES in {name}: update this list"
        path.write_bytes(text.replace(now, then).encode(encoding))
        try:
            result = subprocess.run(["cmd", "/c", r"tests\unit\run.bat", MSVC, "12345"], cwd=tree, capture_output=True, text=True, errors="replace", timeout=240)
            output = result.stdout
        except subprocess.TimeoutExpired:
            return number, bug, "caught (the tests hang)"
        failed = re.findall(r"^FAIL\s+(.{16}) (.*?) \(", output, re.M)
        if any(bug in ids.split() for ids, _ in failed):
            return number, bug, "caught by: " + "; ".join(rule for ids, rule in failed if bug in ids.split())
        if "CRASH" in output:
            return number, bug, "caught (the tests crash)"
        if "passed" not in output:
            return number, bug, "DOES NOT BUILD: " + " ".join(re.findall(r"error.*", output)[:2])[:200]
        return number, bug, "MISSED" + (", but failed: " + "; ".join(rule for _, rule in failed) if failed else "")


jobs = [(i, m) for i, m in enumerate(MUTANTS) if ONLY in m[0]]
with concurrent.futures.ThreadPoolExecutor(4) as pool:
    results = sorted(pool.map(lambda job: run(*job), jobs))
for _, bug, result in results:
    print(f"{bug:4} {result}")
missed = [r for r in results if not r[2].startswith("caught")]
print(f"{len(results) - len(missed)} of {len(results)} bugs caught")
sys.exit(1 if missed else 0)
