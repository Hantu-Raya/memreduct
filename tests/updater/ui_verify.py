"""About text, and the update dialog holding its answer unchanged for ten seconds.

The dialog used to close itself as soon as an update was found. A copy without memreduct.lng is
offered the language pack when the record in the live VERSION has a hash; otherwise the answer
is that there are no updates. Needs network access. Yes is never clicked, so nothing is downloaded.
"""
import time

from harness import (check_about, close_dialog, dialogs_of, main_window, record, run, start_normal_copy, u,
                     uia_names, update_answered)


def body():
    target, process = start_normal_copy()
    if process is None:
        raise RuntimeError('the test copy did not start')
    main = main_window(process['Id'])
    check_about(process['Id'], main)

    u.PostMessageW(main, 0x111, 162, 0)
    before, dialog = [], None
    end = time.time() + 20
    while dialog is None and time.time() < end:
        time.sleep(.3)
        for h in dialogs_of(process['Id'], main):
            before = uia_names(h)
            if update_answered(before):
                dialog = h
    if dialog:
        time.sleep(10)
    after = uia_names(dialog) if dialog and u.IsWindow(dialog) else []
    lng = (target.parent / 'memreduct.lng').exists()
    record('update dialog ten-second persistence',
           dialog is not None and before == after and not lng,
           {'uia_names_at_first': before, 'uia_names_ten_seconds_later': after, 'lng_downloaded': lng})
    for h in dialogs_of(process['Id'], main):
        close_dialog(h)


if __name__ == '__main__':
    run(body)
