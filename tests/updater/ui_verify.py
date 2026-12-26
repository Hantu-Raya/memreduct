"""About text, and the update dialog holding an offer unchanged for ten seconds.

The dialog used to close itself as soon as an update was found. A build of the current source
has nothing newer to find for itself, but a copy without memreduct.lng counts as having no
language pack, so the language record in the live VERSION is offered in the same dialog. Needs
network access and that record. Yes is never clicked, so nothing is downloaded.
"""
import time

from harness import (check_about, close_dialog, dialogs_of, main_window, record, run, start_normal_copy, u,
                     uia_names, update_offered)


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
            if update_offered(before):
                dialog = h
    if dialog:
        time.sleep(10)
    after = uia_names(dialog) if dialog and u.IsWindow(dialog) else []
    lng = (target.parent / 'memreduct.lng').exists()
    record('available-update dialog ten-second persistence',
           dialog is not None and before == after and not lng,
           {'uia_names_at_offer': before, 'uia_names_ten_seconds_later': after, 'lng_downloaded': lng})
    for h in dialogs_of(process['Id'], main):
        close_dialog(h)


if __name__ == '__main__':
    run(body)
