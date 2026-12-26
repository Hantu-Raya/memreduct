"""Build, then run the updater's /u /S /D= cases and the basic checks on portable test copies."""
import json, subprocess, time
from pathlib import Path

from harness import (BIN, REPO, ROOT, cache_copy, check_locked_and_readonly,
                     check_normal_start_about_update_tray, file_version, finish_update, processes, ps, quoted,
                     record, run, scratch, sha, source_version, start, stop_all, update_args, wait_app)


def build():
    # run() has stopped every copy, so nothing holds bin/64/memreduct.exe
    result = subprocess.run(['powershell', '-NoProfile', '-c', 'cmd /c .\\build_portable.bat'], cwd=str(REPO),
                            capture_output=True, text=True, errors='replace')
    output = result.stdout + result.stderr
    (ROOT / 'build.log').write_text(output)
    record('release x64 build', result.returncode == 0,
           {'exit': result.returncode, 'last_lines': output.splitlines()[-5:]})
    if result.returncode:
        raise RuntimeError('build failed')
    resource = json.loads(ps('(Get-Item -LiteralPath ' + quoted(BIN) + ').VersionInfo | Select-Object '
                             'ProductVersion,ProductName,FileDescription,Comments | ConvertTo-Json -Compress'))
    resource['FileVersion'] = file_version(BIN)
    record('version resource',
           resource['FileVersion'] == source_version() and 'Mem Reduct++' in str(resource),
           dict(resource, source_version=source_version()))


def body():
    build()
    for name, suffix, running in [('spaces', '', True), ('trailing slash', '\\', True),
                                  ('no target instance', '', False)]:
        target = scratch(name)
        # tell the installed bytes from the source without changing the PE
        with target.open('ab') as f:
            f.write(b'codex-installed-sentinel')
        old = None
        if running:
            start(target)
            old = wait_app(target)
            if not old:
                raise RuntimeError('target did not initialize')
        cache = cache_copy(name.replace(' ', '-'))
        began = time.time()
        code, dialogs = finish_update(start(cache, update_args(target.parent) + suffix))
        new = wait_app(target)
        current = processes()
        ok = (code == 0 and not dialogs and sha(target) == sha(BIN)
              and not Path(str(target) + '.old').exists() and new is not None and len(current) == 1
              and (old is None or old['Id'] not in [x['Id'] for x in current]))
        record(name, ok, {'exit': code, 'seconds': round(time.time() - began, 2),
                          'old_pid': old and old['Id'], 'new': new, 'hash_equal': sha(target) == sha(BIN),
                          'dialogs': dialogs})
        stop_all()

    target = scratch('different target')
    other = scratch('other instance')
    start(other)
    before = wait_app(other)
    code, dialogs = finish_update(start(cache_copy('different'), update_args(target.parent)))
    # the copy the updater starts finds the mutex taken and exits; give it time before stop_all()
    time.sleep(2)
    current = processes()
    record('different-directory instance survives',
           before is not None and before['Id'] in [x['Id'] for x in current] and sha(target) == sha(BIN)
           and not dialogs,
           {'before': before, 'after': current, 'exit': code, 'dialogs': dialogs})
    stop_all()

    check_locked_and_readonly()
    check_normal_start_about_update_tray()


if __name__ == '__main__':
    run(body)
