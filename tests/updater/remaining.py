"""The locked, read-only and basic checks of regression.py, against the build already in bin/64."""
from harness import check_locked_and_readonly, check_normal_start_about_update_tray, run


def body():
    check_locked_and_readonly(' remaining')
    check_normal_start_about_update_tray()


if __name__ == '__main__':
    run(body)
