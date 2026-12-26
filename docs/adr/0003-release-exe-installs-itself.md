# The release exe installs itself instead of shipping an NSIS installer

The updater in `routine` was written for an NSIS installer: it runs the download elevated as `<exe> /u /S /D=<install folder>`. The fork publishes one plain exe instead, so the app handles that command line itself: it closes the running copy, moves the old exe aside, copies itself in, rolls back on failure and restarts as the signed-in user. The same file can be downloaded and run directly.

The trade-off is that the fork owns install logic that runs with admin rights, and the updater audit found real bugs in it (truncated long paths, a failed rollback that could lose the only good copy, a restart under the wrong account). It is also hard to undo: installed copies pass these switches to whatever they download next, so every future release asset, installer or not, must honour them.
