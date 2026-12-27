# Encrypt the pagefile instead of wiping it

Wiping the pagefile at shutdown was asked to be at least twice as fast. The app cannot do that: it only sets `ClearPageFileAtShutdown`, and the Windows kernel does the wiping. It writes zeros over the unused part of each pagefile, 64 KB at a time, and waits for each write (`MiZeroPageFile`, build 26100). The time is the size of the file divided by the speed of the drive. For a 16 GB pagefile, measured with the same writes to a test file: 54 to 143 seconds on a cheap NVMe drive, 11 on a fast one. Larger writes were not faster. A real restart with the wipe took 75 seconds from shutdown to start, against 14 without.

So the app uses a Windows setting that writes nothing at shutdown: `NtfsEncryptPagingFile`. Windows encrypts the pagefile with a key that is gone when the PC is off. Microsoft documents the setting but not the key. In `ntfs.sys` and `cng.sys` of build 26100 the key is derived from random numbers made at each start, and nothing was found that stores it.

What is in the pagefile before encryption starts stays readable, so switching it on also wipes the pagefile, at the next two clean shutdowns. One is not enough: Windows does not wipe the pages that are in use when it shuts down. After one wipe of a 16 GB pagefile, 297 MB on the drive was neither zero nor encrypted, and all of it was from before the restart. At the second shutdown the pages in use are encrypted ones; after it the same scan found no readable page. The app ends the wiping only after it has seen two clean shutdowns, each followed by a real restart. If in doubt it keeps wiping.

There is one menu item, "Protect pagefile when the PC is off". For a short time there were two, for wiping and for encrypting, and that was confusing: they do the same job, and wiping is the slower way and leaves the pages in use. The item is ticked when either setting is on, whoever switched it on, and unticking it switches off both. So a wipe from 3.5.3.4 or from a security policy is not changed without a click, but is not hidden either.

The price: each page is encrypted on its way out and decrypted on its way in, about 5 and 2 microseconds per 4 KB with this kind of encryption on the PC it was measured on. With fast startup or hibernation the memory, and the key in it, is saved to `hiberfil.sys`; then neither way hides the contents from somebody who has the drive. BitLocker covers both.

## Considered options

- Write in larger blocks or from several threads. The kernel does the writing, and an app cannot open a pagefile that is in use.
- Tell the user to make the pagefile smaller or to move it to a faster drive. This does make wiping faster, and each pagefile is wiped by its own thread, but it changes how the PC runs under load.
- Keep the wipe as a second menu item, for rules that demand zeros on the drive. Windows has its own setting for them, the security policy "Shutdown: Clear virtual memory pagefile".
- Change a wipe that is on to encryption by itself. That would make the next two restarts change what the user chose without a word.
