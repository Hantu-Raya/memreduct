# Never write into another process's memory to reclaim pagefile space

A memory cleaner is expected to "clean the pagefile", and the fork deliberately does not. In a test on Windows 11 25H2 (build 26200), 1 GB of one program's memory forced out to the pagefile gave its space back only when that program freed it, wrote to it or exited; reading it back, prefetching it or reading it from another process freed nothing, and the native call tried for changing its page state from outside was refused.

That leaves writing to the other program's memory from outside, which we reject. Suspending the program does not stop its pending I/O, drivers or other writers, so writing back the bytes just read can silently restore stale data, and the access pattern is what anti-cheat and security software treat as tampering. The gain would also be temporary, because rewritten memory occupies RAM until it is paged out again.

The cost is that pagefile use stays where Windows puts it, although a write would release space. The app instead reports real usage, has the pagefile guard to avoid adding to it, and can wipe the pagefile at shutdown.

## Considered options

- An opt-in "experimental" reclaim that suspends each process and rewrites its paged-out memory: rejected, because opting in does not remove the lost-update risk.
- Reclaim in cooperation with the owning program, which gives up its own disposable memory: safe, but needs every such program to take part.
